// ChaosWatch - audio engine implementation.
//
// Signal flow (mono, float, 32 kHz):
//
//   live Performer ─┐
//   loop layers x4 ─┼─> synth bus ─┐
//                   │              ├─> mix ─> tempo delay ─> punch-in FX ─> softclip ─> int16
//   drum voices x10 ─> drum bus ───┘                (history buffer feeds STUTTER/REVERSE/...)
//
// Timing: 12 ticks per 16th step, 192 ticks per bar. render() splits each
// block into control chunks of <= 32 samples that always end on a tick
// boundary, so drums/arps/loops are sample-accurate to the tick.
#include "engine/Engine.h"

#include <atomic>
#include <new>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "engine/DefaultSample.h"
#include "engine/SamplePresets.h"
#include "engine/Dsp.h"
#include "engine/PlayVoices.h"
#include "engine/Programs.h"

#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

namespace cw {

namespace dsp {
float gSin[kSinSize + 1];
void initTables() {
  for (int i = 0; i <= kSinSize; ++i) gSin[i] = sinf(kTwoPi * i / kSinSize);
}
}  // namespace dsp

using namespace dsp;

namespace {

// Hot, small buffers go to internal RAM on the ESP32 (PSRAM is shared with the
// 434 KB frame canvas); large rarely-read buffers may live in PSRAM.
void* allocFast(size_t n) {
#if defined(ESP_PLATFORM)
  void* p = heap_caps_calloc(1, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (p) return p;
#endif
  return calloc(1, n);
}

constexpr float kSR = (float)kSampleRate;
constexpr float kInvSR = 1.f / kSR;
constexpr int kTicksPerStep = 12;
constexpr int kTicksPerBar = kTicksPerStep * 16;
constexpr int kChunk = 32;
constexpr int kKsLen = 1024;          // Karplus-Strong delay line (min ~31 Hz)
constexpr int kHist = 32768;          // FX history (~1 s)
constexpr int kStut = 16384;          // stutter freeze buffer
constexpr int kDelayLen = 16384;      // tempo delay (~0.5 s)
constexpr int kFxDelayLen = 16384;
constexpr int kNumDrumVoices = 10;
constexpr int kSoftVoicesShed = 3;    // the same while the audio task is behind real time (shed level >= 1)
constexpr int kSoftVoices = 6;        // above this many sounding PIANO / GRID voices the ringing-out ones are shortened
constexpr int kNumLayers = 4;

struct SampleRef {
  const int16_t* data = nullptr;
  int len = 0;
  float ratio = 1.f;  // sampleRate / engineRate
  inline float at(float pos) const {
    if (!data || len < 2) return 0.f;
    int i = (int)pos;
    if (i < 0) i = 0;
    if (i >= len - 1) return data[len - 1] * (1.f / 32768.f);
    float fr = pos - i;
    return (data[i] + (data[i + 1] - data[i]) * fr) * (1.f / 32768.f);
  }
};

// Everything a voice needs to know about the world, refreshed per chunk.
struct Ctx {
  SampleRef sample;
  float stepSamples = 4000;  // samples per 16th
  float tiltX = 0, tiltY = 0;
  bool tiltOn = false;
  float time = 0;  // seconds
};

// ============================================================================
// Synth voice: one monophonic voice that can be any KAOS program or any
// SAMPLE-mode algorithm.
// ============================================================================
struct SynthVoice {
  bool sampleMode = false;
  int prog = 0;   // index in kSynthProgs (sampleMode == false)
  int sprog = 0;  // SampleAlgo (sampleMode == true)

  bool gate = false;
  float note = 60, cur = 60, refNote = 60;
  float x = 0.5f, y = 0.5f, ys = 0.5f;
  int chord[2] = {4, 7};

  float env = 0, fenv = 0;
  float ph[6] = {};
  float lfo = 0, lfoB = 0, vib = 0;
  float pe = 0;        // fast pitch envelope of the struck drum-like programs (BOOM / SYNTOM / ...)
  float cPe = 1;
  Svf f, f2, f3;
  float crushHold = 0;
  int crushCnt = 0;
  float chipT = 0;
  int chipIdx = 0;
  float* ks = nullptr;
  int ksLen = 100, ksPos = 0;
  float ksPrev = 0;
  float spos = 0, spos2 = 0, spos3 = 0;
  float gpos[2] = {0, 0}, gph[2] = {0, 0.5f};
  float stutPos = 0;
  Rng rng;

  // control-rate values
  float cAtk = 1, cRel = 1, cFdec = 1, cGlide = 1;
  // The four expf() envelope coefficients below only depend on the program and the chunk length, yet were recomputed every chunk
  // (expf is a software routine on the ESP32-S3). Cached by (program, chunk length): identical values, computed once.
  int ctlKey = -1;
  float cFdecBase = 1;
  float cutoff = 1000;
  float yparam = 0;

  void init(bool withKs = true) {
    if (withKs) ks = (float*)allocFast(kKsLen * sizeof(float));
    rng.s ^= (uint32_t)(uintptr_t)this;
  }
  void ensureKs() { if (!ks) ks = (float*)allocFast(kKsLen * sizeof(float)); }

  void setProgram(bool smode, int p) {
    sampleMode = smode;
    if (smode) sprog = p; else prog = p;
    f.reset(); f2.reset(); f3.reset();
  }

  const SynthProg& P() const { return kSynthProgs[sampleMode ? kSampleSynthProg : prog]; }

  // Gate/note events from the performer.
  void noteOn(float n, bool retrig, const Ctx& c) {
    bool wasOff = !gate;
    note = n;
    gate = true;
    if (wasOff) {
      if (P().glide <= 0 || env < 0.01f) cur = n;
    }
    if (wasOff || retrig) {
      fenv = 1.f;
      pe = 1.f;
      if (!sampleMode && P().osc == O_PLUCK) excite(n);
      if (!sampleMode && (P().osc == O_BOOM || P().osc == O_TOM)) ph[0] = ph[1] = 0.f;
      if (sampleMode || P().osc == O_SAMPLE) {
        if (wasOff || sprog == S_STUTTER) { spos = spos2 = spos3 = 0; stutPos = 0; }
        if (sampleMode && sprog == S_REVERSE && wasOff) spos = c.sample.len - 1;
      }
    }
  }
  void noteOff() { gate = false; }

  void excite(float n) {
    if (!ks) return;
    float fr = mtof(n);
    ksLen = (int)clampf(kSR / fr, 8.f, (float)(kKsLen - 1));
    for (int i = 0; i < ksLen; ++i) ks[i] = rng.bi() * 0.9f;
    ksPos = 0;
  }

  bool silent() const { return !gate && env < 0.0005f; }

  void control(const Ctx& c, int n) {
    const SynthProg& p = P();
    int key = ((sampleMode ? 1 : 0) | ((sampleMode ? sprog : prog) << 1)) * 4096 + n;
    if (key != ctlKey) {
      ctlKey = key;
      cAtk = expCoef(p.atk, kSR);
      cRel = expCoef(sampleMode ? 0.08f : p.rel, kSR);
      cFdecBase = expCoef(p.fDecay, kSR);
      cGlide = p.glide > 0 ? expCoef(p.glide, kSR / n) : 1.f;
    }
    cFdec = cFdecBase;
    ys += (y - ys) * 0.25f;
    cur += (note - cur) * cGlide;
    float yy = ys;
    float co = p.cutoff > 0 ? p.cutoff * powf(p.cutoffTop / p.cutoff, yy) : 8000.f;
    if (!sampleMode) {
      switch (p.osc) {
        case O_ACID: co = p.cutoff * powf(p.cutoffTop / p.cutoff, yy) * exp2f(fenv * p.envAmt * (0.3f + yy)); break;
        case O_SAW: case O_SQR: case O_SUPER: case O_PWMPAD: case O_REESE: case O_CLAV: co *= exp2f(fenv * p.envAmt); break;
        case O_BRASS: co *= exp2f(p.envAmt * (1.f - fenv)); break;  // swells open, then settles
        case O_DRONE: lfo += 0.11f * n * kInvSR; lfo -= floorf(lfo); co *= exp2f(0.9f * sinLookup(lfo)); break;
        case O_WIND: {  // a resonant band that wanders around the note; Y = how fast
          lfo += (0.15f + yy * 3.f) * n * kInvSR; lfo -= floorf(lfo);
          lfoB += (0.23f + yy * 1.7f) * n * kInvSR; lfoB -= floorf(lfoB);
          float w = 0.6f * sinLookup(lfo) + 0.4f * sinLookup(lfoB + 0.3f);
          co = clampf(mtof(cur) * 1.5f * exp2f(1.3f * w), 200.f, 9000.f);
          break;
        }
        case O_WOBBLE: {
          static const float rates[] = {0.5f, 1, 2, 3, 4, 6, 8};  // cycles per beat
          int ri = (int)clampf(yy * 7.f, 0, 6.99f);
          float beat = c.stepSamples * 4.f;
          lfo += rates[ri] * n / beat;
          lfo -= floorf(lfo);
          float l = 0.5f + 0.5f * sinLookup(lfo);
          co = p.cutoff * powf(p.cutoffTop / p.cutoff, l * l);
          break;
        }
        case O_NOISE: co = mtof(cur) * 2.f; break;
        default: break;
      }
    } else {
      co = 300.f * powf(40.f, (sprog == S_LOFI || sprog == S_OCTAVE || sprog == S_SCRUB || sprog == S_GRAIN) ? 1.f : yy);
    }
    if (c.tiltOn) co *= exp2f(c.tiltX * 1.5f);
    cutoff = co;
    float q = p.res;
    if (!sampleMode && p.osc == O_NOISE) q = 1.f + yy * 24.f;
    f.set(co, q, kSR);
    if (!sampleMode && (p.osc == O_FORMANT || p.osc == O_WHISPER || p.osc == O_CHOIR)) {
      // vowel morph along Y: VOX / WHISPER = A-E-I-O-U, CHOIR = AH - OH - OO
      static const float F[5][3] = {{730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
      static const float FC[3][3] = {{730, 1090, 2440}, {570, 840, 2410}, {300, 870, 2240}};
      bool choir = p.osc == O_CHOIR;
      float v = yy * (choir ? 1.999f : 3.999f);
      int i = (int)v; float t = v - i;
      const float (*T)[3] = choir ? FC : F;
      float q1 = p.osc == O_WHISPER ? 5.f : (choir ? 8.f : 9.f);
      f.set(lerpf(T[i][0], T[i + 1][0], t), q1, kSR);
      f2.set(lerpf(T[i][1], T[i + 1][1], t), q1 + 2.f, kSR);
      f3.set(lerpf(T[i][2], T[i + 1][2], t), q1 + 3.f, kSR);
    }
    cPe = 1.f;
    if (!sampleMode && p.osc == O_BOOM) { cFdec = expCoef(0.12f + yy * 1.6f, kSR); cPe = expCoef(0.045f, kSR); }
    if (!sampleMode && p.osc == O_TOM) { cFdec = expCoef(0.08f + yy * 0.5f, kSR); cPe = expCoef(0.030f, kSR); }
    // vibrato from tilt
    vib += 5.5f * n * kInvSR; vib -= floorf(vib);
    yparam = yy;
  }

  inline float sampleRate(float nn, const Ctx& c) const {
    return c.sample.ratio * exp2f((nn - refNote) * (1.f / 12.f));
  }

  // Render n samples, ADDING into out (scaled by program gain).
  void render(float* out, int n, const Ctx& c, float* delaySend) {
    if (silent()) return;
    const SynthProg& p = P();
    float vibAmt = c.tiltOn ? fabsf(c.tiltY) * 0.6f * sinLookup(vib) : 0.f;
    float nn = clampf(cur + vibAmt, 12.f, 108.f);
    float freq = mtof(nn);
    float dt = freq * kInvSR;
    float g = p.gain;
    float send = p.delay;
    int osc = sampleMode ? (int)O_SAMPLE : (int)p.osc;
    float yy = yparam;
    for (int i = 0; i < n; ++i) {
      // envelopes
      if (gate) env += (1.f - env) * cAtk; else env -= env * cRel;
      fenv -= fenv * cFdec;
      pe -= pe * cPe;
      if (fenv < 1e-5f) fenv = 0.f;
      if (pe < 1e-5f) pe = 0.f;      // same for the pitch envelope of BOOM / SYNTOM (pe * pe): CI 4.7x / 6.8x before  // no denormals: powers of fenv (e^4 in MARIMBA / GAMELAN) would otherwise crawl
      if (pe < 1e-5f) pe = 0.f;
      float s = 0;
      switch (osc) {
        case O_SAW: case O_ACID: {
          float t = ph[0]; s = 2.f * t - 1.f - polyblep(t, dt);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          s = f.lp(s * p.drive);
          break;
        }
        case O_SQR: {
          float pw = 0.5f - yy * 0.4f;
          float t = ph[0];
          s = (t < pw ? 1.f : -1.f) + polyblep(t, dt) - polyblep(t + 1.f - pw >= 1.f ? t - pw : t + 1.f - pw, dt);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          // sub osc one octave down
          float sub = ph[1] < 0.5f ? 0.5f : -0.5f;
          ph[1] += dt * 0.5f; if (ph[1] >= 1.f) ph[1] -= 1.f;
          s = f.lp((s + sub) * p.drive * 0.7f);
          break;
        }
        case O_FM: {
          float idx = 0.3f + yy * 7.f * (0.3f + 0.7f * env);
          float m = sinLookup(ph[1]);
          s = sinLookup(ph[0] + idx * m * 0.159f);
          ph[0] += dt; ph[1] += dt * 3.5f;
          if (ph[0] >= 1.f) ph[0] -= 1.f;
          if (ph[1] >= 1.f) ph[1] -= 1.f;
          break;
        }
        case O_SUPER: {
          static const float det[5] = {0.f, -1.f, 1.f, -0.4f, 0.4f};
          float spread = 0.02f + yy * 0.6f;  // semitones
          s = 0;
          for (int k = 0; k < 5; ++k) {
            float d = dt * (1.f + det[k] * spread * 0.0578f);
            float t = ph[k];
            s += 2.f * t - 1.f - polyblep(t, d);
            ph[k] += d; if (ph[k] >= 1.f) ph[k] -= 1.f;
          }
          s = f.lp(s * 0.35f);
          break;
        }
        case O_WOBBLE: {
          float t = ph[0]; float a = 2.f * t - 1.f - polyblep(t, dt);
          float t2 = ph[1]; float d2 = dt * 1.006f; float b = 2.f * t2 - 1.f - polyblep(t2, d2);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          ph[1] += d2; if (ph[1] >= 1.f) ph[1] -= 1.f;
          s = f.lp((a + b) * 0.6f * p.drive);
          break;
        }
        case O_CHIP: {
          // fast 1/32 arpeggio over a triad + selectable duty, 4-bit-ish
          chipT += kInvSR;
          float spd = c.stepSamples * 0.5f * kInvSR * (yy > 0.66f ? 0.5f : 1.f);
          if (chipT >= spd) { chipT -= spd; chipIdx = (chipIdx + 1) % 3; }
          float semis = chipIdx == 0 ? 0.f : (chipIdx == 1 ? (float)chord[0] : (float)chord[1]);
          float d = dt * exp2f(semis / 12.f);
          static const float duty[3] = {0.125f, 0.25f, 0.5f};
          float pw = duty[(int)clampf(yy * 3.f, 0, 2.99f)];
          s = ph[0] < pw ? 0.8f : -0.8f;
          ph[0] += d; if (ph[0] >= 1.f) ph[0] -= 1.f;
          s = floorf(s * 7.f) / 7.f;
          break;
        }
        case O_PLUCK: {
          if (!ks) break;
          int j = ksPos;
          int j1 = j + 1 >= ksLen ? 0 : j + 1;
          float damp = 0.35f + yy * 0.6f;  // brightness
          float v = ks[j];
          float nv = (v * damp + ks[j1] * (1.f - damp)) * 0.996f;
          ks[j] = nv;
          ksPos = j1;
          s = v;
          break;
        }
        case O_FORMANT: {
          float t = ph[0]; float a = 2.f * t - 1.f - polyblep(t, dt);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          s = f.bp(a) * 1.0f + f2.bp(a) * 0.6f + f3.bp(a) * 0.35f;
          break;
        }
        case O_PWMPAD: {
          ph[3] += 0.4f * kInvSR; if (ph[3] >= 1.f) ph[3] -= 1.f;
          float pw = 0.5f + 0.35f * sinLookup(ph[3]);
          float a = ph[0] < pw ? 1.f : -1.f;
          float d2 = dt * 1.004f;
          float b = ph[1] < (1.f - pw) ? 1.f : -1.f;
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          ph[1] += d2; if (ph[1] >= 1.f) ph[1] -= 1.f;
          s = f.lp((a + b) * 0.4f);
          break;
        }
        case O_RING: {
          float ratio = 0.5f + yy * 3.5f;
          s = sinLookup(ph[0]) * sinLookup(ph[1]);
          ph[0] += dt; ph[1] += dt * ratio;
          if (ph[0] >= 1.f) ph[0] -= 1.f;
          if (ph[1] >= 1.f) ph[1] -= 1.f;
          s *= 1.4f;
          break;
        }
        case O_GLITCH: {
          float t = ph[0];
          float a = (2.f * t - 1.f) * 0.6f + (t < 0.5f ? 0.4f : -0.4f);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          int hold = 1 + (int)(yy * yy * 40.f);
          if (++crushCnt >= hold) { crushCnt = 0; float lv = 2.f + (1.f - yy) * 30.f; crushHold = floorf(a * lv) / lv; }
          s = crushHold;
          break;
        }
        case O_NOISE: {
          s = f.bp(rng.bi()) * 2.5f;
          break;
        }
        case O_ORGAN: {
          static const float hm[5] = {1, 2, 3, 4, 6};
          float w0[5] = {1.f, 0.8f, 0.2f, 0.1f, 0.0f};
          float w1[5] = {0.7f, 0.2f, 0.8f, 0.6f, 0.5f};
          s = 0;
          for (int k = 0; k < 5; ++k) {
            s += sinLookup(ph[k]) * lerpf(w0[k], w1[k], yy);
            ph[k] += dt * hm[k]; if (ph[k] >= 1.f) ph[k] -= 1.f;
          }
          s = softclip(s * p.drive * 0.6f);
          break;
        }
        case O_SYNC: {
          float ratio = 1.f + yy * 4.f * (0.55f + 0.45f * fenv);
          float d2 = dt * ratio;
          ph[0] += dt;
          ph[1] += d2;
          if (ph[0] >= 1.f) { ph[0] -= 1.f; ph[1] = ph[0] * ratio; }  // hard sync keeps the fractional phase
          ph[1] -= floorf(ph[1]);
          s = f.lp((2.f * ph[1] - 1.f - polyblep(ph[1], fminf(d2, 0.45f))) * 0.8f * p.drive);
          break;
        }
        case O_SUB: {
          s = softclip(sinLookup(ph[0]) * (1.f + yy * 6.f)) * (1.f / (1.f + yy * 0.4f));
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          break;
        }
        case O_REESE: {
          float d = 0.002f + yy * 0.012f;
          static const float mul[3] = {-1.f, 1.f, 0.4f};
          float a = 0;
          for (int k = 0; k < 3; ++k) {
            float dk = dt * (1.f + mul[k] * d);
            a += 2.f * ph[k] - 1.f - polyblep(ph[k], dk);
            ph[k] += dk; if (ph[k] >= 1.f) ph[k] -= 1.f;
          }
          float sub = sinLookup(ph[3]); ph[3] += dt * 0.5f; if (ph[3] >= 1.f) ph[3] -= 1.f;
          s = f.lp(a * 0.4f * p.drive) + sub * 0.35f;
          break;
        }
        case O_FMBASS: {
          float idx = 0.3f + yy * 5.f * fenv;
          s = sinLookup(ph[0] + idx * 0.159f * sinLookup(ph[1])) + 0.4f * sinLookup(ph[2]);
          ph[0] += dt; ph[1] += dt; ph[2] += dt * 0.5f;
          if (ph[0] >= 1.f) ph[0] -= 1.f;
          if (ph[1] >= 1.f) ph[1] -= 1.f;
          if (ph[2] >= 1.f) ph[2] -= 1.f;
          s *= 0.7f;
          break;
        }
        case O_STRINGS: {  // 3 saws, each drifting on its own slow LFO (ensemble)
          float a = 0;
          for (int k = 0; k < 3; ++k) {
            float dk = dt * (1.f + (k - 1) * 0.005f + sinLookup(ph[3 + k]) * 0.0035f);
            a += 2.f * ph[k] - 1.f - polyblep(ph[k], dk);
            ph[k] += dk; if (ph[k] >= 1.f) ph[k] -= 1.f;
            ph[3 + k] += (0.31f + 0.17f * k) * kInvSR; if (ph[3 + k] >= 1.f) ph[3 + k] -= 1.f;
          }
          s = f.lp(a * 0.4f);
          break;
        }
        case O_DRONE: {
          float a = 2.f * ph[0] - 1.f - polyblep(ph[0], dt);
          float d1 = dt * 1.004f;
          float b = 2.f * ph[1] - 1.f - polyblep(ph[1], d1);
          float d2 = dt * 1.4983f;
          float c5 = 2.f * ph[2] - 1.f - polyblep(ph[2], d2);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          ph[1] += d1; if (ph[1] >= 1.f) ph[1] -= 1.f;
          ph[2] += d2; if (ph[2] >= 1.f) ph[2] -= 1.f;
          float sub = sinLookup(ph[3]); ph[3] += dt * 0.5f; if (ph[3] >= 1.f) ph[3] -= 1.f;
          s = f.lp((a + b + c5 * yy * 0.8f) * 0.4f) + sub * 0.3f;
          break;
        }
        case O_SHIMMER: {
          static const float hm[4] = {1.f, 2.f, 3.f, 4.f};
          float w[4] = {1.f, yy, yy * 0.6f, yy * 0.8f};
          float tA = 0.65f + 0.35f * sinLookup(ph[4]), tB = 0.65f + 0.35f * sinLookup(ph[5] + 0.3f);
          ph[4] += 0.31f * kInvSR; if (ph[4] >= 1.f) ph[4] -= 1.f;
          ph[5] += 0.43f * kInvSR; if (ph[5] >= 1.f) ph[5] -= 1.f;
          s = 0;
          for (int k = 0; k < 4; ++k) {
            if (dt * hm[k] < 0.45f) s += sinLookup(ph[k]) * w[k] * ((k & 1) ? tB : tA);
            ph[k] += dt * hm[k]; if (ph[k] >= 1.f) ph[k] -= 1.f;
          }
          s *= 0.45f;
          break;
        }
        case O_WIND: {
          s = f.bp(rng.bi()) * 1.8f;
          break;
        }
        case O_TINES: {
          float idx = 0.25f + yy * 2.2f * fenv;
          float body = sinLookup(ph[0] + idx * 0.159f * sinLookup(ph[1]));
          float tine = dt * 14.f < 0.4f ? sinLookup(ph[2]) * yy * fenv * fenv * 0.35f : 0.f;
          ph[0] += dt; ph[1] += dt; ph[2] += dt * 14.f;
          if (ph[0] >= 1.f) ph[0] -= 1.f;
          if (ph[1] >= 1.f) ph[1] -= 1.f;
          if (ph[2] >= 1.f) ph[2] -= 1.f;
          s = (body + tine) * (0.45f + 0.55f * fenv);
          break;
        }
        case O_CLAV: {
          float pw = 0.08f + yy * 0.42f;
          float t1 = ph[0] + pw; if (t1 >= 1.f) t1 -= 1.f;
          float a = 2.f * ph[0] - 1.f - polyblep(ph[0], dt);
          float b = 2.f * t1 - 1.f - polyblep(t1, dt);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          s = f.lp((a - b) * 0.7f * p.drive) * (0.25f + 0.75f * fenv);
          break;
        }
        case O_MALLET: {  // 1 : 4 : 10 partials (tuned bar); harder mallet = more upper partials, which die faster
          float hard = 0.1f + yy * 0.7f, e2 = fenv * fenv, e3 = e2 * e2;
          s = sinLookup(ph[0]) * (0.4f + 0.6f * fenv);
          if (dt * 4.f < 0.45f) s += sinLookup(ph[1]) * hard * e2 * 0.6f;
          if (dt * 10.f < 0.45f) s += sinLookup(ph[2]) * hard * e3 * 0.5f;
          ph[0] += dt; ph[1] += dt * 4.f; ph[2] += dt * 10.f;
          if (ph[0] >= 1.f) ph[0] -= 1.f;
          ph[1] -= floorf(ph[1]); ph[2] -= floorf(ph[2]);
          break;
        }
        case O_GAMELAN: {  // free-bar partials 1 : 2.76 : 5.40 : 8.93 and a slightly detuned twin (slow beating)
          static const float r[5] = {1.f, 2.76f, 5.40f, 8.93f, 1.011f};
          float b = 0.25f + 0.75f * yy, e2 = fenv * fenv, e3 = e2 * fenv;
          float w[5] = {0.55f * (0.35f + 0.65f * fenv), 0.5f * b * e2, 0.35f * b * e3, 0.25f * b * e3, 0.38f * (0.35f + 0.65f * fenv)};
          s = 0;
          for (int k = 0; k < 5; ++k) {
            if (dt * r[k] < 0.45f) s += sinLookup(ph[k]) * w[k];
            ph[k] += dt * r[k]; ph[k] -= floorf(ph[k]);
          }
          break;
        }
        case O_BRASS: {
          float db = dt * (1.f - 0.0243f * fenv);  // a quarter-tone scoop into the note
          float d2 = db * 1.004f;
          float a = 2.f * ph[0] - 1.f - polyblep(ph[0], db);
          float b = 2.f * ph[1] - 1.f - polyblep(ph[1], d2);
          ph[0] += db; if (ph[0] >= 1.f) ph[0] -= 1.f;
          ph[1] += d2; if (ph[1] >= 1.f) ph[1] -= 1.f;
          s = f.lp((a + b) * 0.5f * p.drive);
          break;
        }
        case O_WHISPER: {
          float a = 2.f * ph[0] - 1.f - polyblep(ph[0], dt);
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          float src = rng.bi() * 0.9f + a * 0.15f;
          s = (f.bp(src) + f2.bp(src) * 0.6f + f3.bp(src) * 0.35f) * 0.5f;
          break;
        }
        case O_CHOIR: {  // 3 detuned saws + 5 Hz vibrato through three vowel formants
          float vb = 1.f + 0.003f * sinLookup(vib);
          float a = 0;
          for (int k = 0; k < 3; ++k) {
            float dk = dt * vb * (1.f + (k - 1) * 0.005f);
            a += 2.f * ph[k] - 1.f - polyblep(ph[k], dk);
            ph[k] += dk; if (ph[k] >= 1.f) ph[k] -= 1.f;
          }
          float src = a * 0.33f + rng.bi() * 0.03f;
          s = (f.bp(src) + f2.bp(src) * 0.7f + f3.bp(src) * 0.4f) * 0.8f;
          break;
        }
        case O_LASER: {
          float dive = 1.f + yy * 14.f * fenv * fenv;
          float d2 = fminf(dt * dive, 0.45f);
          s = f.lp(sinLookup(ph[0]) * 0.65f + (2.f * ph[0] - 1.f) * 0.35f);
          ph[0] += d2; if (ph[0] >= 1.f) ph[0] -= 1.f;
          break;
        }
        case O_BOOM: {
          s = softclip(sinLookup(ph[0]) * 1.6f * p.drive * 0.55f) * fenv;
          ph[0] += dt * (1.f + 3.5f * pe); ph[0] -= floorf(ph[0]);
          break;
        }
        case O_TOM: {
          float click = rng.bi() * pe * pe * 0.5f;
          s = softclip((sinLookup(ph[0]) * fenv + 0.3f * sinLookup(ph[1]) * fenv * fenv + click) * 1.3f);
          ph[0] += dt * (1.f + 1.2f * pe); ph[1] += dt * 1.59f * (1.f + 1.2f * pe);
          ph[0] -= floorf(ph[0]); ph[1] -= floorf(ph[1]);
          break;
        }
        case O_BITWAVE: {
          int pcm = (int)(ph[0] * 256.f) & 255;
          int k = 1 + (int)(yy * 14.9f);
          int v = ((pcm * k) ^ (pcm >> 1) ^ ((pcm * (k + 3)) >> 4)) & 255;
          s = (v - 128) * (1.f / 128.f) * 0.6f;
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          break;
        }
        case O_STEPTRI: {
          float tri = 4.f * fabsf(ph[0] - 0.5f) - 1.f;
          float lv = 3.f + yy * 13.f;
          s = floorf(tri * lv + 0.5f) / lv * 0.8f;
          ph[0] += dt; if (ph[0] >= 1.f) ph[0] -= 1.f;
          break;
        }
        case O_SAMPLE: s = renderSample(nn, c); break;
        default: break;
      }
      float o = s * env * g;
      out[i] += o;
      delaySend[i] += o * send;
    }
  }

  float rateCache = 1.f, rateNote = -999.f;
  float renderSample(float nn, const Ctx& c) {
    const SampleRef& sm = c.sample;
    if (!sm.data || sm.len < 64) return 0.f;
    float L = (float)sm.len;
    int algo = sampleMode ? sprog : S_MELODY;
    if (nn != rateNote) { rateNote = nn; rateCache = sampleRate(nn, c); }
    float r = rateCache;
    float s = 0;
    switch (algo) {
      case S_MELODY: case S_LOFI: {
        s = sm.at(spos); spos += r; if (spos >= L - 1) spos -= (L - 1);
        if (algo == S_LOFI) {
          int hold = 1 + (int)(yparam * 24.f);
          if (++crushCnt >= hold) { crushCnt = 0; float lv = 4.f + (1.f - yparam) * 60.f; crushHold = floorf(s * lv) / lv; }
          s = crushHold * 1.2f;
        } else {
          s = f.lp(s);
        }
        break;
      }
      case S_REVERSE: {
        s = f.lp(sm.at(spos)); spos -= r; if (spos < 0) spos += (L - 1);
        break;
      }
      case S_GRAIN: case S_SCRUB: {
        float glen = 0.09f * kSR;  // grain length in output samples
        float center, rr;
        if (algo == S_GRAIN) { center = yparam * (L - glen * r - 2); rr = r; }
        else { center = x * (L - glen * 2 - 2); rr = sm.ratio * exp2f((yparam - 0.5f) * 2.f); }
        if (center < 0) center = 0;
        for (int k = 0; k < 2; ++k) {
          float w = 0.5f - 0.5f * sinLookup(gph[k] + 0.25f);  // Hann
          s += sm.at(gpos[k]) * w;
          gpos[k] += rr;
          gph[k] += 1.f / glen;
          if (gph[k] >= 1.f) {
            gph[k] -= 1.f;
            gpos[k] = center + rng.uni() * glen * 0.3f;
          }
        }
        break;
      }
      case S_STUTTER: {
        float seg = c.stepSamples * (yparam > 0.5f ? 0.5f : 1.f) * sm.ratio;
        float start = x * (L - seg - 2);
        if (start < 0) start = 0;
        s = sm.at(start + stutPos);
        stutPos += r;
        if (stutPos >= seg) stutPos -= seg;
        break;
      }
      case S_CHORD: {
        static const float kSemi[25] = {1.f, 1.0595f, 1.1225f, 1.1892f, 1.2599f, 1.3348f, 1.4142f, 1.4983f, 1.5874f, 1.6818f, 1.7818f, 1.8877f, 2.f,
                                        2.1189f, 2.2449f, 2.3784f, 2.5198f, 2.6697f, 2.8284f, 2.9966f, 3.1748f, 3.3636f, 3.5636f, 3.7755f, 4.f};
        float r2 = r * kSemi[chord[0] < 0 ? 0 : (chord[0] > 24 ? 24 : chord[0])];
        float r3 = r * kSemi[chord[1] < 0 ? 0 : (chord[1] > 24 ? 24 : chord[1])];
        s = (sm.at(spos) + sm.at(spos2) * 0.8f + sm.at(spos3) * 0.7f) * 0.55f;
        spos += r; spos2 += r2; spos3 += r3;
        if (spos >= L - 1) spos -= (L - 1);
        if (spos2 >= L - 1) spos2 -= (L - 1);
        if (spos3 >= L - 1) spos3 -= (L - 1);
        s = f.lp(s);
        break;
      }
      case S_OCTAVE: {
        float mix = yparam;
        s = sm.at(spos) + (sm.at(spos2) * 0.8f + sm.at(spos3) * 0.6f) * mix;
        spos += r; spos2 += r * 0.5f; spos3 += r * 2.f;
        if (spos >= L - 1) spos -= (L - 1);
        if (spos2 >= L - 1) spos2 -= (L - 1);
        if (spos3 >= L - 1) spos3 -= (L - 1);
        s *= 0.7f;
        break;
      }
    }
    return s;
  }

  float playhead(const Ctx& c) const {
    if (silent() || !c.sample.data || c.sample.len < 2) return -1.f;
    if (!sampleMode && P().osc != O_SAMPLE) return -1.f;
    float L = (float)c.sample.len;
    if (sampleMode && (sprog == S_GRAIN || sprog == S_SCRUB)) return clampf(gpos[0] / L, 0, 1);
    if (sampleMode && sprog == S_STUTTER) return x;
    return clampf(spos / L, 0, 1);
  }
};

// ============================================================================
// Drum voice
// ============================================================================
struct DrumVoice {
  bool active = false;
  int pad = -1;
  uint8_t type = D_NONE;
  bool crush = false;
  float level = 1, env = 0, dcoef = 0, penv = 0, pcoef = 0, aux = 0, auxc = 0;
  float pitch = 0, t = 0;
  float ph[6] = {};
  Svf f, f2;
  Rng rng;
  float hold = 0; int holdCnt = 0; int ctlCnt = 0;
  int sStart = 0, sLen = 0; float spos = 0;

  void trigger(int padIdx, const DrumPad& dp, bool kitCrush, float vel, int key, const SampleRef& sm) {
    active = true; pad = padIdx; type = dp.type; crush = kitCrush;
    level = dp.level * vel; env = 1; t = 0; penv = 1; aux = 1;
    for (float& p : ph) p = 0;
    f.reset(); f2.reset();
    float dec = dp.decay > 0 ? dp.decay : 0.2f;
    dcoef = expf(-6.9f / (dec * kSR));  // -60 dB at `decay`
    pitch = dp.pitch;
    switch (type) {
      case D_KICK: pcoef = expf(-1.f / (0.025f * kSR)); auxc = expf(-1.f / (0.004f * kSR)); break;
      case D_TOM: pcoef = expf(-1.f / (0.05f * kSR)); break;
      case D_SNARE: f.set(3200, 0.8f, kSR); auxc = expf(-6.9f / (dec * 0.5f * kSR)); break;
      case D_CLAP: f.set(dp.pitch, 1.6f, kSR); break;
      case D_HAT: case D_OHAT: f.set(7500, 0.9f, kSR); f2.set(10000, 1.2f, kSR); break;
      case D_CYMBAL: f.set(5200, 0.8f, kSR); break;
      case D_RIM: f.set(dp.pitch, 6.f, kSR); break;
      case D_COWBELL: f.set(dp.pitch * 1.5f, 3.f, kSR); break;
      case D_ZAP: pcoef = expf(-1.f / (0.03f * kSR)); break;
      case D_SHAKER: f.set(6500, 1.0f, kSR); auxc = expf(-1.f / (0.012f * kSR)); aux = 0; break;
      case D_BLIP: pitch = mtof(60 + key + dp.pitch); break;
      case D_STAB: pitch = mtof(48 + key + dp.pitch); f.set(2500, 2.f, kSR); pcoef = expf(-1.f / (0.12f * kSR)); break;
      case D_SLICE: {
        if (!sm.data || sm.len < 32) { active = false; break; }
        sLen = sm.len / 16; sStart = padIdx * sLen; spos = 0; pitch = sm.ratio;
        dcoef = 1.f;
        break;
      }
      default: break;
    }
  }

  inline float metal(float base) {
    static const float fr[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.f, 800.f};
    float s = 0;
    for (int k = 0; k < 6; ++k) {
      ph[k] += fr[k] * base * kInvSR;
      if (ph[k] >= 1.f) ph[k] -= 1.f;
      s += ph[k] < 0.5f ? 1.f : -1.f;
    }
    return s * (1.f / 6.f);
  }

  inline float tick(const SampleRef& sm) {
    float s = 0;
    switch (type) {
      case D_KICK: {
        float fr = pitch * (1.f + 3.5f * penv);
        ph[0] += fr * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        s = sinLookup(ph[0]) * env * 1.3f + rng.bi() * aux * 0.25f;
        penv *= pcoef; aux *= auxc;
        s = softclip(s * 1.4f);
        break;
      }
      case D_TOM: {
        float fr = pitch * (1.f + 0.7f * penv);
        ph[0] += fr * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        s = sinLookup(ph[0]) * env; penv *= pcoef;
        break;
      }
      case D_SNARE: {
        ph[0] += pitch * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        float tone = (ph[0] < 0.5f ? 4.f * ph[0] - 1.f : 3.f - 4.f * ph[0]) * aux;
        aux *= auxc;
        s = tone * 0.6f + f.bp(rng.bi()) * env * 1.4f;
        s *= (0.4f + 0.6f * env);
        break;
      }
      case D_CLAP: {
        float bt = t * 1000.f;
        float burst = (bt < 30.f) ? (1.f - fmodf(bt, 10.f) / 10.f) : env;
        s = f.bp(rng.bi()) * burst * 2.2f;
        break;
      }
      case D_HAT: case D_OHAT: s = f2.hp(f.bp(metal(1.f) + rng.bi() * 0.3f)) * env * 2.f; break;
      case D_CYMBAL: s = f.hp(metal(1.37f) + rng.bi() * 0.5f) * env * 1.2f; break;
      case D_RIM: {
        ph[0] += pitch * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        s = (f.bp(rng.bi()) * 2.f + sinLookup(ph[0]) * 0.6f) * env;
        break;
      }
      case D_COWBELL: {
        ph[0] += pitch * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        ph[1] += pitch * 1.48f * kInvSR; if (ph[1] >= 1.f) ph[1] -= 1.f;
        float a = (ph[0] < 0.5f ? 1.f : -1.f) + (ph[1] < 0.5f ? 1.f : -1.f);
        s = f.bp(a) * env * 1.4f;
        break;
      }
      case D_ZAP: {
        float fr = 40.f + pitch * penv;
        ph[0] += fr * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        s = sinLookup(ph[0]) * env; penv *= pcoef;
        break;
      }
      case D_SHAKER: {
        aux = aux + (1.f - aux) * (1.f - auxc);
        s = f.hp(rng.bi()) * env * aux * 1.2f;
        break;
      }
      case D_BLIP: {
        ph[0] += pitch * kInvSR; if (ph[0] >= 1.f) ph[0] -= 1.f;
        s = (ph[0] < 0.5f ? 0.7f : -0.7f) * env;
        break;
      }
      case D_STAB: {
        static const float st[3] = {1.f, 1.1892f, 1.4983f};  // minor triad
        for (int k = 0; k < 3; ++k) {
          ph[k] += pitch * st[k] * kInvSR; if (ph[k] >= 1.f) ph[k] -= 1.f;
          s += 2.f * ph[k] - 1.f;
        }
        if ((ctlCnt++ & 31) == 0) f.set(400.f + 4000.f * penv, 2.f, kSR);  // control rate
        penv *= pcoef;
        s = f.lp(s * 0.4f) * env;
        break;
      }
      case D_SLICE: {
        if (spos >= sLen - 1) { active = false; return 0.f; }
        float fade = 1.f;
        float rem = sLen - spos;
        if (spos < 64) fade = spos / 64.f;
        if (rem < 256) fade = rem / 256.f;
        s = sm.at(sStart + spos) * fade;
        spos += pitch;
        break;
      }
      default: active = false; return 0.f;
    }
    if (crush) {
      if (++holdCnt >= 4) { holdCnt = 0; hold = floorf(s * 8.f) / 8.f; }
      s = hold;
    }
    env *= dcoef;
    t += kInvSR;
    if (type != D_SLICE && env < 0.0005f) active = false;
    return s * level;
  }
};

// ============================================================================
// Performer: turns (touch, x, y) into note/gate events for one voice,
// applying scale quantization, gate arpeggiator, hold and DRUMKAOS.
// ============================================================================
struct Performer {
  SynthVoice v;
  int mode = 0, prog = 0;
  bool arp = false, hold = false;
  bool down = false, latched = false;
  float x = 0.5f, y = 0.5f;
  int deg = 0;
  int arpIdx = 0, gateTicks = 0;
  bool arpGate = false;

  bool isDrums() const { return mode == 0 && kSynthProgs[prog].osc == O_DRUMS; }
  bool active() const { return down || latched; }
};

struct Layer {
  bool used = false;
  uint8_t x[kTicksPerBar];
  uint8_t y[kTicksPerBar];
  uint8_t down[kTicksPerBar / 8];
  Performer perf;
};

// GRID clip: either a list of note events over one bar (16 steps) or a recorded gesture loop.
// Event notes are scale DEGREES (so the clips follow the key / scale), except DRUMS / SAMPLE where
// the note is the pad / slice index. flag: bit0 = add the 7th (CHORD), high nibble = signed octave.
struct Ev { uint8_t step; int8_t note; uint8_t len; uint8_t vel; uint8_t flag; };
constexpr int kMaxEv = 32;
constexpr int kGestureSlots = 4;
struct Clip {
  uint8_t kind = 0;  // GridClipKind
  uint8_t n = 0;
  int8_t slot = -1;  // gesture slot
  uint8_t prog = 0, arp = 0, mode = 0;
  Ev ev[kMaxEv];
};

enum CmdType : uint8_t {
  C_MODE, C_PROG, C_TOUCH, C_PAD, C_SCALE, C_BPM, C_ARP, C_HOLD, C_FX, C_FXTYPE, C_TILT, C_TILTON,
  C_SEQPLAY, C_SEQREC, C_SEQCLEAR, C_LOOP, C_SAMPLE, C_VOL, C_SEED, C_SPACE,
  C_KEYON, C_KEYOFF, C_KEYSTOP, C_KEYSUS, C_GPLUCK, C_GDAMP, C_GTONE,
  C_GTOGGLE, C_GSCENE, C_GSTOP, C_GREC, C_GRECCANCEL, C_GCLEAR, C_GRESET, C_GAUTO, C_GLOAD,
  C_STEPSET, C_STEPPLAY, C_STEPLEN, C_STEPNOTE, C_HPLUCK, C_HDAMP
};
struct Cmd {
  uint8_t type;
  int a, b, c;
  float x, y;
  const void* p;
};

}  // namespace

// ============================================================================
struct Engine::Impl {
  // command queue (SPSC)
  static constexpr int kQ = 256;
  Cmd q[kQ];
  std::atomic<uint32_t> qHead{0}, qTail{0};
  void push(const Cmd& c) {
    uint32_t h = qHead.load(std::memory_order_relaxed);
    uint32_t nh = (h + 1) & (kQ - 1);
    if (nh == qTail.load(std::memory_order_acquire)) return;  // full: drop
    q[h] = c;
    qHead.store(nh, std::memory_order_release);
  }

  Ctx ctx;
  int mode = 0;
  int synthProg = 0, kit = 0, sampleProg = 0;
  int scale = 0, key = 0, octaves = 2;
  float bpm = 120;
  float vol = 0.8f;
  // output limiter state + counters (read by limiterReport())
  static constexpr float kLimThr = 0.8f;
  static constexpr float kMixTrim = 0.6f;  // the summed voices peak at 2..3.5 x full scale: trim before the limiter so it only rarely has to act
#if defined(CW_HEADROOM_METER)
  double sumSqOld = 0, sumSqNew = 0;
#endif
  float limEnv = 0, limG = 1.f, limRel = 0.9999305f;  // limRel = exp(-1 / (0.12 s * 32 kHz))
  float preMax = 0, outMax = 0;
  uint32_t overFs = 0, kneeSamples = 0, totalSamples = 0;
  float space = 0.5f;  // 0..1 tempo-delay feedback/return amount (0.5 = original behaviour)

  Performer live;
  Layer layers[kNumLayers];
  int recLayer = -1, recCount = 0;
  bool loopPlay = true;
  // PARTY is prepared at boot but stays silent until the user does something (touch, pad, key, string,
  // LOOP, GRID cell): the loop layers start then.
  bool partyWait = false;

  // ---- PIANO / GUITAR ----
  KeyVoice keys[kNumKeyVoices];
  int shed = 0;  // load shedding level 0..2, set by the audio task (Engine::setShed) when render() runs behind real time
  uint32_t keySeq = 0;
  bool pedal = false;
  GtrString strs[kNumStrings];
  float* strBuf = nullptr;
  int gtrTone = 0;
  Svf gtrBody, gtrCab;

  // ---- HARP: 12 Karplus-Strong strings (same loop as the guitar, brighter pluck, long decay) ----
  GtrString harp[kNumHarpStrings];
  float* harpBuf = nullptr;

  // ---- STEP: circular 16-step melodic sequencer on the shared clock. The voice is a copy of the KAOS program that is selected
  // now (DRUMKAOS plays the pads of the current kit instead). stepPat: 0 = rest, 1..6 = row + 1 (a scale step, see stepToNote).
  uint8_t stepPat[16] = {};
  int stepLen = 16;
  bool stepOn = false;
  SynthVoice sstep;
  int sstepOff = 0;

  // ---- GRID ----
  Clip clips[kGridTracks][kGridScenes];
  uint8_t gst[kGridTracks][kGridScenes] = {};   // GridCellState
  uint32_t presetMask = 0;                      // cells the PARTY scenes filled
  Layer gslots[kGestureSlots];                  // recorded gesture clips
  bool slotUsed[kGestureSlots] = {};
  SynthVoice gbass;
  int gbassOff = 0;
  int gScene = -1;
  bool gAuto = false;
  int gAutoBars = 0;
  bool gAny = false;     // some cell is playing / queued: pauses the KAOS loop layers
  int recT = -1, recS = -1, recPhase = 0, gRecCount = 0, recSlot = -1;
  uint8_t stage[kGridMaxSave];
  int stageLen = 0;

  DrumVoice drums[kNumDrumVoices];
  int drumRR = 0;
  uint16_t seq[16];
  bool seqPlaying = false, seqRec = false;
  uint8_t skipStep[16];  // pads already fired early by live-record quantize
  float drumCut = 20000, drumCutS = 20000;
  Svf drumF;

  // clock
  float tickAcc = 0;
  int tick = 0;      // 0..11 within step
  int step = 0;      // 0..15
  int bar = 0;       // 0..3
  int tickInBar = 0;

  // buses / buffers
  float synthBus[kChunk], drumBus[kChunk], sendBus[kChunk];
  int16_t* hist = nullptr; int histW = 0;
  int16_t* delayBuf = nullptr; int delayW = 0; float delayLp = 0;
  int16_t* fxDelay = nullptr; int fxDelayW = 0;
  int16_t* stut = nullptr;

  // FX
  int fxType = 0;
  bool fxOn = false, fxWas = false;
  float fxX = 0.5f, fxY = 0.5f, fxXs = 0.5f, fxYs = 0.5f;
  float fxMix = 0;
  Svf fxF;
  float fxRead = 0, fxSpeed = 1, fxPh = 0, fxEnv = 1;
  int fxSeg = 0, fxCnt = 0;
  float crushHold = 0; int crushCnt = 0;

  // meters
  float level = 0;
  Svf bands[8];
  float bandEnv[8] = {};
  float padFlash[16] = {};
  float time = 0;

  // built-in default sample
  int16_t* defSample = nullptr;   // the buffer currently served as "the built-in sample"
  int defLen = 0;
  int16_t* defBuf[2] = {nullptr, nullptr};  // two buffers: a new set is built in the idle one, then swapped in
  int defIdx = 0, defPreset = 0;

  // ------------------------------------------------------------------------
  void init() {
    initTables();
    for (auto& l : layers) { l.perf.v.init(); }
    live.v.init();
    for (auto& l : gslots) l.perf.v.init(false);
    gbass.init(false);
    gbass.setProgram(false, progByOsc(O_SQR));
    gbass.y = 0.5f;
    strBuf = (float*)allocFast(kNumStrings * kStringBuf * sizeof(float));
    for (int i = 0; i < kNumStrings; ++i) { strs[i].buf = strBuf + i * kStringBuf; strs[i].rng.s ^= 0x1234567u * (i + 1); }
    gtrBody.set(210.f, 2.5f, kSR);
    setGtrTone(0);
    harpBuf = (float*)allocFast(kNumHarpStrings * kStringBuf * sizeof(float));
    for (int i = 0; i < kNumHarpStrings; ++i) { harp[i].buf = harpBuf + i * kStringBuf; harp[i].rng.s ^= 0x7654321u * (i + 3); }
    sstep.init();
    stepSync();
    buildPartyGrid();
    // the FX history is written EVERY sample: keep it in internal RAM (a PSRAM write can stall for ms while the display push owns the bus)
#ifndef CW_HIST_INTERNAL
#define CW_HIST_INTERNAL 0
#endif
#if CW_HIST_INTERNAL
    hist = (int16_t*)allocFast(kHist * sizeof(int16_t));
#else
    hist = (int16_t*)calloc(kHist, sizeof(int16_t));  // PSRAM (64 KB of internal RAM saved)
#endif
    delayBuf = (int16_t*)allocFast(kDelayLen * sizeof(int16_t));
    fxDelay = (int16_t*)calloc(kFxDelayLen, sizeof(int16_t));
    stut = (int16_t*)calloc(kStut, sizeof(int16_t));
    static const float bf[8] = {70, 150, 300, 600, 1200, 2400, 4800, 9000};
    for (int i = 0; i < 8; ++i) bands[i].set(bf[i], 2.f, kSR * 0.5f);
    // default demo pattern (not playing until PLAY)
    memset(seq, 0, sizeof(seq));
    seq[0] = 0x1111; seq[2] = 0x1010; seq[4] = 0x5555; seq[5] = 0x8888 & ~0x1111;
    memset(skipStep, 0, sizeof(skipStep));
    makeDefaultSample();
    setSample(nullptr, 0, 0);
    updateTempo();
    applyLiveProgram();
  }

  void makeDefaultSample() {
    // 4 s @ 16 kHz synthesized sample set (slot 0 = the PARTY kit: vocal chops, chord stabs, brass hits, FX),
    // built here at boot so SAMPLE mode and the MIC kit are fun before anything is recorded. Other sets
    // (SMP SET in the settings) are built only when selected.
    defLen = kDefaultSampleLen;
    defBuf[0] = allocSampleBuf();
    if (!defBuf[0]) { defLen = 0; return; }
    defSample = defBuf[0];
    defIdx = 0; defPreset = 0;
    generateSamplePreset(0, defSample);
  }
  static int16_t* allocSampleBuf() {
    int16_t* p = nullptr;
#if defined(ESP_PLATFORM)
    p = (int16_t*)heap_caps_calloc(kDefaultSampleLen, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
    if (!p) p = (int16_t*)calloc(kDefaultSampleLen, sizeof(int16_t));
    return p;
  }
  // UI task: build set `p` into the idle buffer, swap it in, and let the audio task pick it up.
  void setSamplePreset(int p) {
    if (!defBuf[0] || p < 0 || p >= kNumSamplePresets || p == defPreset) return;
    int ni = 1 - defIdx;
    if (!defBuf[ni]) defBuf[ni] = allocSampleBuf();
    if (!defBuf[ni]) { generateSamplePreset(p, defBuf[defIdx]); defPreset = p; return; }  // no RAM: rebuild in place
    generateSamplePreset(p, defBuf[ni]);
    defSample = defBuf[ni];
    defIdx = ni; defPreset = p;
    setSampleCmd();
  }
  void setSampleCmd();

  // Load the PARTY loop: layer 0 = house drums (DRUMKAOS gesture), layer 1 = bass riff.
  // Replaces every existing layer. Uses the current scale / key, so call after setScale.
  int progByOsc(int osc) const {
    for (int i = 0; i < kNumSynthProgs; ++i) if (kSynthProgs[i].osc == osc) return i;
    return 0;
  }
  void seedParty() {
    recLayer = -1;
    for (auto& l : layers) { l.used = false; l.perf.v.noteOff(); l.perf.down = false; l.perf.latched = false; }
    loopPlay = false;
    partyWait = true;
    // layer 0: four-on-the-floor. DRUMKAOS picks the groove from X: x=0.19 -> pattern 1
    // (kick on every beat, snare on 2 and 4, off-beat hats), last beat x=0.30 -> pattern 2 (open-hat lift).
    {
      Layer& L = layers[0];
      configurePerformer(L.perf, 0, progByOsc(O_DRUMS));
      L.perf.arp = false; L.perf.hold = false;
      memset(L.down, 0xFF, sizeof(L.down));
      for (int t = 0; t < kTicksPerBar; ++t) {
        L.x[t] = (uint8_t)((t < 12 * 12 ? 0.19f : 0.30f) * 255.f);
        L.y[t] = 255;
      }
      L.used = true;
    }
    // layer 1: bouncing off-beat bass riff on SQRBASS (scale degrees, so it stays in key)
    {
      static const struct { int step, deg; } riff[] = {{0, 0}, {2, 7}, {3, 0}, {5, 4}, {6, 0}, {8, 3}, {10, 10}, {11, 3}, {12, 4}, {14, 7}};
      Layer& L = layers[1];
      configurePerformer(L.perf, 0, progByOsc(O_SQR));
      L.perf.arp = false; L.perf.hold = false;
      memset(L.down, 0, sizeof(L.down));
      memset(L.x, 0, sizeof(L.x));
      memset(L.y, 0, sizeof(L.y));
      int dc = degCount();
      for (const auto& nt : riff) {
        int d = nt.deg < dc ? nt.deg : dc - 1;
        uint8_t xv = (uint8_t)clampf((d + 0.5f) / dc * 255.f, 0.f, 255.f);
        for (int k = 0; k < 8; ++k) {
          int t = nt.step * kTicksPerStep + k;
          L.x[t] = xv;
          L.y[t] = (uint8_t)(90 + 110 * (1.f - k / 8.f));  // filter "pluck" on every note
          L.down[t >> 3] |= (uint8_t)(1u << (t & 7));
        }
      }
      L.used = true;
    }
  }

  void setSample(const int16_t* d, int n, int sr) {
    if (!d || n < 64 || sr <= 0) { d = defSample; n = defLen; sr = 16000; }
    ctx.sample.data = d;
    ctx.sample.len = n;
    ctx.sample.ratio = (float)sr / kSR;
  }

  void updateTempo() { ctx.stepSamples = kSR * 60.f / (bpm * 4.f); }

  float baseNote(const Performer& pf) const {
    const SynthProg& p = kSynthProgs[pf.mode == 2 ? kSampleSynthProg : pf.prog];
    return 48.f + key + 12.f * (pf.mode == 2 ? 0 : p.octave);
  }
  int degCount() const { return kScales[scale].n * octaves + 1; }
  float degToNote(const Performer& pf, int d) const {
    const Scale& s = kScales[scale];
    int o = d >= 0 ? d / s.n : -((-d + s.n - 1) / s.n);
    int i = d - o * s.n;
    return baseNote(pf) + 12.f * o + s.iv[i];
  }
  void chordFor(Performer& pf, int d) {
    float n0 = degToNote(pf, d);
    pf.v.chord[0] = (int)(degToNote(pf, d + 2) - n0);
    pf.v.chord[1] = (int)(degToNote(pf, d + 4) - n0);
  }

  void configurePerformer(Performer& pf, int m, int p) {
    pf.mode = m; pf.prog = p;
    pf.v.setProgram(m == 2, p);
    pf.v.gate = false; pf.v.env = 0; pf.v.fenv = 0;
    pf.down = pf.latched = false; pf.gateTicks = 0;
    pf.v.refNote = 48.f + key + 6.f * octaves;
  }
  // STEP voice follows the KAOS program and the scale
  void stepSync() {
    sstep.setProgram(false, synthProg);
    sstep.refNote = 48.f + key + 6.f * octaves;
  }
  bool stepIsDrums() const { return kSynthProgs[synthProg].osc == O_DRUMS; }
  float stepToNote(int row) const {
    const Scale& s = kScales[scale];
    int r = row < 0 ? 0 : (row > 5 ? 5 : row);
    // 6 rows. A 7-note scale: root 2nd 3rd 5th 6th octave (the 4th and the 7th, the two tense degrees, are left out, so any
    // touch sounds consonant and the circle ends on the octave). A pentatonic / smaller scale: its notes, root up to the octave.
    static const uint8_t deg7[6] = {0, 1, 2, 4, 5, 7}, degS[6] = {0, 1, 2, 3, 4, 5};
    int d = (s.n >= 7 ? deg7 : degS)[r];
    return clampf(48.f + key + 12.f * kSynthProgs[synthProg].octave + 12.f * (d / s.n) + s.iv[d % s.n], 12.f, 108.f);
  }
  void stepFire(int row, float vel) {
    if (stepIsDrums()) {  // DRUMKAOS: the 6 rows are 6 pads of the kit: kick, snare, clap, closed hat, open hat, cowbell
      static const uint8_t pads[6] = {0, 2, 3, 4, 5, 10};
      triggerPad(pads[row < 0 ? 0 : (row > 5 ? 5 : row)], vel);
      return;
    }
    sstep.noteOff();
    sstep.y = 0.55f;
    sstep.noteOn(stepToNote(row), true, ctx);
    sstepOff = kTicksPerStep * 5 / 6;
  }
  void applyLiveProgram() {
    int p = mode == 0 ? synthProg : (mode == 2 ? sampleProg : synthProg);
    configurePerformer(live, mode == 1 ? 0 : mode, p);
  }

  // ---------------- drums ----------------
  void triggerPad(int pad, float vel) { triggerPadKit(kit, pad, vel); }
  void triggerPadKit(int kitIdx, int pad, float vel) {
    if (pad < 0 || pad > 15) return;
    const DrumKit& k = kKits[kitIdx];
    const DrumPad& dp = k.pads[pad];
    if (dp.type == D_HAT) {  // closed hat chokes open hat
      for (auto& d : drums) if (d.active && d.type == D_OHAT) d.dcoef = 0.99f;
    }
    // re-use a voice already playing this pad (mono per pad), else round robin
    DrumVoice* v = nullptr;
    for (auto& d : drums) if (d.active && d.pad == pad && d.type == dp.type) { v = &d; break; }
    if (!v) { v = &drums[drumRR]; drumRR = (drumRR + 1) % kNumDrumVoices; }
    v->trigger(pad, dp, k.crush, vel, key, ctx.sample);
    padFlash[pad] = 1.f;
  }

  // ======================================================================== PIANO / GUITAR
  KeyVoice* allocKey() {
    KeyVoice* best = nullptr;
    for (auto& k : keys) if (!k.active) return &k;
    for (auto& k : keys)  // oldest released voice first, then the oldest of all
      if (!k.held && !k.sustained && (!best || k.age < best->age)) best = &k;
    if (best) return best;
    best = &keys[0];
    for (auto& k : keys) if (k.age < best->age) best = &k;
    return best;
  }
  KeyVoice* keyStart(int note, float vel, int timbre, uint8_t src, bool longRing = false) {
    if (note < 0 || note > 127) return nullptr;
    KeyVoice* v = nullptr;
    if (src == 0) for (auto& k : keys) if (k.active && k.src == 0 && k.note == note) { v = &k; break; }
    if (!v) v = allocKey();
    v->on(note, vel, timbre, ++keySeq, kSR, longRing ? 2.6f : 1.f);
    v->src = src;
    if (shed >= 1 && (timbre == KT_STAB || timbre == KT_BELL)) v->offEnv = 0.01f;  // -40 dB: GRID tails end sooner when the CPU is short
    // CPU guard: every sounding voice costs a few table reads per sample. When more than kSoftVoices are active, the voices that are
    // only ringing out (key already released) get a 10 ms release instead of their own, so fast playing never piles up release tails
    // (device: a block that runs past 4 ms is an audible dropout).
    int act = 0;
    for (auto& k : keys) act += k.active ? 1 : 0;
    if (act > (shed >= 1 ? kSoftVoicesShed : kSoftVoices)) {
      const float fast = expf(-6.9f / (0.010f * kSR));
      for (auto& k : keys)
        if (k.active && !k.held && !k.sustained && &k != v && k.rel > fast) k.rel = fast;
    }
    return v;
  }
  void keyRelease(int note) {
    for (auto& k : keys)
      if (k.active && k.src == 0 && k.held && k.note == note) { k.release(); if (pedal) k.sustained = true; }
  }
  void setPedal(bool on) {
    pedal = on;
    if (!on) for (auto& k : keys) if (k.src == 0) k.sustained = false;
  }
  void keysOff() { for (auto& k : keys) if (k.src == 0) { k.release(); k.sustained = false; } }
  void releaseTrack(int t) {
    if (t == 1) { gbass.noteOff(); gbassOff = 0; }
    for (auto& k : keys) if (k.active && k.src == t + 1) { k.release(); k.sustained = false; k.offTicks = 0; }
  }

  void setGtrTone(int t) {
    gtrTone = ((t % GT_COUNT) + GT_COUNT) % GT_COUNT;
    gtrCab.set(gtrTone == GT_ELEC ? 3400.f : 6000.f, 0.7f, kSR);
  }
  void pluck(int s, int midi, float vel, int delayMs, int flags) {
    if (s < 0 || s >= kNumStrings) return;
    GtrString& g = strs[s];
    g.pMidi = midi; g.pVel = vel; g.pFlags = (uint8_t)flags; g.pTone = (uint8_t)gtrTone;
    g.wait = delayMs <= 0 ? 0 : delayMs * kSampleRate / 1000;
    g.pending = true;
  }
  void harpPluck(int s, int midi, float vel, int delayMs, bool sus) {
    if (s < 0 || s >= kNumHarpStrings) return;
    GtrString& h = harp[s];
    h.pMidi = midi; h.pVel = vel; h.pFlags = sus ? 1 : 0;
    h.wait = delayMs <= 0 ? 0 : delayMs * kSampleRate / 1000;
    h.pending = true;
  }
  void gtrDampAll() {
    for (auto& g : strs) { g.pending = false; if (g.active) g.damp(); }
  }

  // ======================================================================== GRID
  float gridNote(int track, int deg, int flag) const {
    static const int base[kGridTracks] = {0, 36, 48, 72, 0};
    const Scale& sc = kScales[scale];
    int o = deg >= 0 ? deg / sc.n : -((-deg + sc.n - 1) / sc.n);
    int i = deg - o * sc.n;
    float n = (float)(base[track] + key + 12 * o + sc.iv[i] + 12 * ((int8_t)flag >> 4));
    return clampf(n, 24.f, 104.f);
  }
  void evFire(int t, const Ev& e) {
    float vel = e.vel * (1.f / 127.f);
    switch (t) {
      case 0: triggerPadKit(kit, e.note, vel); break;
      case 4: triggerPadKit(kNumKits - 1, e.note, vel); break;
      case 1: {
        gbass.noteOff();
        gbass.y = 0.35f + 0.5f * vel;
        gbass.noteOn(gridNote(1, e.note, e.flag), true, ctx);
        gbassOff = e.len * kTicksPerStep;
        break;
      }
      case 2: {
        int cnt = (e.flag & 1) ? 4 : 3;
        if (shed >= 2) cnt = 2;  // overloaded: root + fifth only (k = 0 and 2 below)
        for (int j = 0; j < cnt; ++j) {
          int k = shed >= 2 ? 2 * j : j;
          KeyVoice* v = keyStart((int)gridNote(2, e.note + 2 * k, e.flag & 0xF0), vel, KT_STAB, 3);
          if (v) v->offTicks = e.len * kTicksPerStep;
        }
        break;
      }
      case 3: {
        if (shed >= 2) {  // overloaded: no new bell while three GRID voices are already sounding
          int g = 0;
          for (auto& k : keys) g += (k.active && k.src) ? 1 : 0;
          if (g >= 3) break;
        }
        KeyVoice* v = keyStart((int)gridNote(3, e.note, e.flag), vel, KT_BELL, 4);
        if (v) v->offTicks = e.len * kTicksPerStep;
        break;
      }
    }
  }

  void gridRecompute() {
    gAny = false;
    for (int t = 0; t < kGridTracks; ++t)
      for (int s = 0; s < kGridScenes; ++s) {
        if (clips[t][s].kind == GK_NONE) gst[t][s] = GC_EMPTY;
        else if (gst[t][s] == GC_EMPTY) gst[t][s] = GC_STOP;
        if (gst[t][s] == GC_PLAY || gst[t][s] == GC_QSTOP) gAny = true;
      }
  }
  void stopCell(int t, int s) {
    const Clip& c = clips[t][s];
    if (c.kind == GK_GESTURE && c.slot >= 0) {
      Performer& pf = gslots[c.slot].perf;
      pf.down = false; pf.latched = false; pf.v.noteOff();
    } else {
      releaseTrack(t);
    }
  }
  void sceneLaunch(int sc) {
    sc = sc < 0 ? 0 : (sc >= kGridScenes ? kGridScenes - 1 : sc);
    gScene = sc;
    for (int t = 0; t < kGridTracks; ++t) {
      if (clips[t][sc].kind != GK_NONE) {
        for (int s = 0; s < kGridScenes; ++s) if (s != sc && gst[t][s] == GC_QSTART) gst[t][s] = GC_STOP;
        if (gst[t][sc] != GC_PLAY) gst[t][sc] = GC_QSTART;
        else for (int s = 0; s < kGridScenes; ++s) if (gst[t][s] == GC_QSTOP) gst[t][s] = GC_PLAY;
      } else {
        for (int s = 0; s < kGridScenes; ++s) {
          if (gst[t][s] == GC_PLAY) gst[t][s] = GC_QSTOP;
          else if (gst[t][s] == GC_QSTART) gst[t][s] = GC_STOP;
        }
      }
    }
  }
  // Called on the first tick of every bar, before the events of that bar.
  void gridBoundary() {
    if (gAuto && gAny) {
      if (++gAutoBars >= 4) { gAutoBars = 0; sceneLaunch((gScene + 1) % kGridScenes); }
    } else if (!gAny) {
      gAutoBars = 0;
    }
    for (int t = 0; t < kGridTracks; ++t) {
      for (int s = 0; s < kGridScenes; ++s) {
        if (gst[t][s] != GC_QSTART) continue;
        for (int o = 0; o < kGridScenes; ++o)
          if (o != s && (gst[t][o] == GC_PLAY || gst[t][o] == GC_QSTOP)) { stopCell(t, o); gst[t][o] = GC_STOP; }
        gst[t][s] = GC_PLAY;
      }
      for (int s = 0; s < kGridScenes; ++s)
        if (gst[t][s] == GC_QSTOP) { stopCell(t, s); gst[t][s] = GC_STOP; }
    }
    if (recPhase == 1) { recPhase = 2; gRecCount = 0; }
    gridRecompute();
  }
  void gridTick() {
    if (tick == 0 && step == 0) gridBoundary();
    // keys / bass gates
    for (auto& k : keys) if (k.active && k.offTicks > 0 && --k.offTicks == 0) k.release();
    if (gbassOff > 0 && --gbassOff == 0) gbass.noteOff();
    // record one bar of the live gesture into a slot
    if (recPhase == 2 && recSlot >= 0) {
      Layer& L = gslots[recSlot];
      L.x[tickInBar] = (uint8_t)(live.x * 255.f);
      L.y[tickInBar] = (uint8_t)(live.y * 255.f);
      if (live.active()) L.down[tickInBar >> 3] |= (uint8_t)(1u << (tickInBar & 7));
      else L.down[tickInBar >> 3] &= (uint8_t)~(1u << (tickInBar & 7));
      if (++gRecCount >= kTicksPerBar) {
        Clip& c = clips[recT][recS];
        c.kind = GK_GESTURE; c.slot = (int8_t)recSlot; c.prog = (uint8_t)live.prog; c.arp = live.arp ? 1 : 0; c.mode = (uint8_t)live.mode;
        slotUsed[recSlot] = true;
        gst[recT][recS] = GC_QSTART;  // plays from the next bar
        recPhase = 0; recT = recS = recSlot = -1;
        live.down = false;
      }
    }
    if (!gAny) return;
    for (int t = 0; t < kGridTracks; ++t) {
      for (int s = 0; s < kGridScenes; ++s) {
        if (gst[t][s] != GC_PLAY && gst[t][s] != GC_QSTOP) continue;
        const Clip& c = clips[t][s];
        if (c.kind == GK_NOTES) {
          if (tick == 0)
            for (int i = 0; i < c.n; ++i) if (c.ev[i].step == step) evFire(t, c.ev[i]);
        } else if (c.kind == GK_GESTURE && c.slot >= 0) {
          Layer& L = gslots[c.slot];
          Performer& pf = L.perf;
          pf.down = (L.down[tickInBar >> 3] >> (tickInBar & 7)) & 1;
          pf.x = L.x[tickInBar] * (1.f / 255.f);
          pf.y = L.y[tickInBar] * (1.f / 255.f);
          pf.hold = false;
          perfControl(pf);
          perfTick(pf, tick, step);
        }
      }
    }
  }

  // ---- preset ("PARTY") scenes ----
  static void addEv(Clip& c, int step, int note, int len = 1, int vel = 100, int flag = 0) {
    if (c.n >= kMaxEv) return;
    c.ev[c.n++] = {(uint8_t)step, (int8_t)note, (uint8_t)len, (uint8_t)vel, (uint8_t)flag};
    c.kind = GK_NOTES;
  }
  static uint8_t oct(int o) { return (uint8_t)((o & 15) << 4); }
  void buildPartyGrid() {
    for (auto& r : clips) for (auto& c : r) c = Clip();
    for (auto& r : gst) for (auto& v : r) v = GC_EMPTY;
    for (int i = 0; i < kGestureSlots; ++i) { slotUsed[i] = false; gslots[i].used = false; }
    // pads of the HOUSE-style kits: 0 kick, 2 snare, 3 clap, 4 closed hat, 5 open hat, 9 rim, 13 shaker
    { Clip& c = clips[0][0];  // A: four on the floor, open hats on the off-beat, claps on 2 and 4
      for (int st = 0; st < 16; st += 4) addEv(c, st, 0, 1, 127);
      for (int st = 2; st < 16; st += 4) addEv(c, st, 5, 1, 90);
      addEv(c, 4, 3, 1, 105); addEv(c, 12, 3, 1, 105); }
    { Clip& c = clips[0][1];  // B: + 16th hats, snare roll in the last beat
      for (int st = 0; st < 16; st += 4) addEv(c, st, 0, 1, 127);
      for (int st = 2; st < 16; st += 4) addEv(c, st, 5, 1, 90);
      for (int st = 1; st < 16; st += 2) addEv(c, st, 4, 1, 60);
      addEv(c, 4, 3, 1, 105); addEv(c, 12, 2, 1, 90);
      for (int st = 13; st < 16; ++st) addEv(c, st, 2, 1, 70 + 18 * (st - 13)); }
    { Clip& c = clips[0][2];  // C: drop - everything
      for (int st = 0; st < 16; st += 4) addEv(c, st, 0, 1, 127);
      for (int st = 2; st < 16; st += 4) addEv(c, st, 5, 1, 95);
      for (int st = 0; st < 16; st += 2) addEv(c, st, 4, 1, 75);
      for (int st = 3; st < 16; st += 4) addEv(c, st, 13, 1, 70);
      addEv(c, 4, 3, 1, 115); addEv(c, 12, 3, 1, 115); }
    { Clip& c = clips[0][3];  // D: break - no kick, rim and shaker
      addEv(c, 0, 9, 1, 80); addEv(c, 6, 9, 1, 70); addEv(c, 10, 9, 1, 80);
      for (int st = 1; st < 16; st += 2) addEv(c, st, 13, 1, 55); }
    { Clip& c = clips[1][0];  // bass A: off-beat root
      addEv(c, 2, 0, 2, 110); addEv(c, 6, 0, 2, 110); addEv(c, 10, 0, 2, 110); addEv(c, 14, 4, 2, 105); }
    { Clip& c = clips[1][1];  // bass B: rolling 16ths with octave accents
      for (int st = 0; st < 16; ++st) addEv(c, st, 0, 1, (st & 3) == 3 ? 125 : 95, (st & 3) == 3 ? oct(1) : 0); }
    { Clip& c = clips[1][2];  // bass C: bouncing riff
      static const int8_t r[][2] = {{0, 0}, {2, 0}, {3, 0}, {5, 4}, {6, 0}, {8, 2}, {10, 4}, {11, 2}, {12, 0}, {14, 4}};
      for (auto& e : r) addEv(c, e[0], e[1], 1, 115, e[0] == 2 ? oct(1) : 0); }
    { Clip& c = clips[1][3];  // bass D: long notes
      addEv(c, 0, 0, 8, 105); addEv(c, 8, 4, 8, 100); }
    { Clip& c = clips[2][0];  // chord A: I stabs on the off-beat
      for (int st = 2; st < 16; st += 4) addEv(c, st, 0, 1, 100); }
    { Clip& c = clips[2][1];  // chord B: vi then IV
      addEv(c, 2, 5, 1, 100); addEv(c, 6, 5, 1, 100); addEv(c, 10, 3, 1, 100); addEv(c, 14, 3, 1, 100); }
    { Clip& c = clips[2][2];  // chord C: syncopated I - V - vi - IV
      static const int8_t r[][2] = {{0, 0}, {3, 0}, {4, 4}, {7, 4}, {8, 5}, {11, 5}, {12, 3}, {14, 3}};
      for (auto& e : r) addEv(c, e[0], e[1], 2, 105, 1); }
    { Clip& c = clips[2][3];  // chord D: one long IV
      addEv(c, 0, 3, 16, 85, 1); }
    // melody: sparkling bell arpeggios (scale degrees, octave nibble = +1 octave)
    { Clip& c = clips[3][0];
      static const int8_t d[8] = {0, 2, 4, 0, 4, 2, 4, 2};
      for (int i = 0; i < 8; ++i) addEv(c, i * 2, d[i], 2, 90, i == 3 ? oct(1) : 0); }
    { Clip& c = clips[3][1];
      static const int8_t d[16] = {0, 2, 4, 2, 0, 2, 4, 6, 4, 2, 4, 6, 8, 6, 4, 2};
      for (int i = 0; i < 16; ++i) addEv(c, i, d[i], 1, 80 + (i & 3) * 8); }
    { Clip& c = clips[3][2];  // up and down over two octaves
      static const int8_t d[16] = {0, 2, 4, 0, 2, 4, 2, 0, 4, 2, 0, 4, 2, 0, 2, 4};
      for (int i = 0; i < 16; ++i) addEv(c, i, d[i], 1, 95, oct(i % 6 < 3 ? 1 : 2)); }
    { Clip& c = clips[3][3];
      addEv(c, 0, 4, 8, 85); addEv(c, 8, 2, 8, 80, oct(1)); }
    // sample chops from the built-in sample (slices: 0-3 vocal, 4-7 stabs, 8-11 brass, 12-15 FX)
    { Clip& c = clips[4][0]; addEv(c, 6, 1, 1, 110); addEv(c, 14, 0, 1, 110); }
    { Clip& c = clips[4][1]; addEv(c, 0, 0, 1, 105); addEv(c, 6, 2, 1, 105); addEv(c, 11, 1, 1, 105); addEv(c, 14, 0, 1, 105); }
    { Clip& c = clips[4][2]; addEv(c, 0, 8, 1, 115); addEv(c, 3, 9, 1, 105); addEv(c, 6, 10, 1, 105); addEv(c, 10, 8, 1, 115); addEv(c, 14, 11, 1, 105); }
    { Clip& c = clips[4][3]; addEv(c, 0, 13, 1, 100); addEv(c, 12, 15, 1, 100); }
    presetMask = 0;
    for (int t = 0; t < kGridTracks; ++t)
      for (int s = 0; s < kGridScenes; ++s) {
        if (clips[t][s].kind != GK_NONE) { presetMask |= 1u << (t * kGridScenes + s); gst[t][s] = GC_STOP; }
      }
    gScene = -1; gAny = false; recPhase = 0; recT = recS = recSlot = -1;
  }
  void gridStopHard() {
    for (int t = 0; t < kGridTracks; ++t) {
      for (int s = 0; s < kGridScenes; ++s) {
        if (gst[t][s] == GC_PLAY || gst[t][s] == GC_QSTOP) stopCell(t, s);
        if (gst[t][s] != GC_EMPTY) gst[t][s] = GC_STOP;
      }
      releaseTrack(t);
    }
    gridRecompute();
  }
  void gridResetAll() {
    gridStopHard();
    for (auto& k : keys) if (k.src) k.hardStop();
    buildPartyGrid();
  }
  void gridClearCell(int t, int s) {
    if (t < 0 || t >= kGridTracks || s < 0 || s >= kGridScenes) return;
    if (gst[t][s] == GC_PLAY || gst[t][s] == GC_QSTOP) stopCell(t, s);
    Clip& c = clips[t][s];
    if (c.kind == GK_GESTURE && c.slot >= 0) slotUsed[c.slot] = false;
    c = Clip();
    gst[t][s] = GC_EMPTY;
    gridRecompute();
  }
  void gridRecStart(int t, int s) {
    if (t < 0 || t >= kGridTracks || s < 0 || s >= kGridScenes || clips[t][s].kind != GK_NONE || recPhase) return;
    int slot = -1;
    for (int i = 0; i < kGestureSlots; ++i) if (!slotUsed[i]) { slot = i; break; }
    if (slot < 0) return;
    Layer& L = gslots[slot];
    memset(L.down, 0, sizeof(L.down));
    configurePerformer(L.perf, live.mode, live.prog);
    if (!(live.mode == 2) && kSynthProgs[live.prog].osc == O_PLUCK) L.perf.v.ensureKs();
    L.perf.arp = live.arp;
    recT = t; recS = s; recSlot = slot; recPhase = 1;
  }

  int gridSaveTo(uint8_t* out, int maxLen) const {
    if (maxLen < 8) return 0;
    uint32_t cleared = 0;
    int cnt = 0;
    for (int i = 0; i < kGridCells; ++i) {
      const Clip& c = clips[i / kGridScenes][i % kGridScenes];
      if ((presetMask >> i & 1) && c.kind != GK_NOTES) cleared |= 1u << i;
      if (c.kind == GK_GESTURE && c.slot >= 0) ++cnt;
    }
    int need = 8 + cnt * 411;
    if (need > maxLen) return 0;
    out[0] = 'C'; out[1] = 'W'; out[2] = 'G'; out[3] = 1;
    out[4] = (uint8_t)cleared; out[5] = (uint8_t)(cleared >> 8); out[6] = (uint8_t)(cleared >> 16);
    out[7] = (uint8_t)cnt;
    int p = 8;
    for (int i = 0; i < kGridCells; ++i) {
      const Clip& c = clips[i / kGridScenes][i % kGridScenes];
      if (c.kind != GK_GESTURE || c.slot < 0) continue;
      const Layer& L = gslots[c.slot];
      out[p++] = (uint8_t)i; out[p++] = c.prog; out[p++] = (uint8_t)(c.arp | (c.mode << 1));
      memcpy(out + p, L.x, kTicksPerBar); p += kTicksPerBar;
      memcpy(out + p, L.y, kTicksPerBar); p += kTicksPerBar;
      memcpy(out + p, L.down, kTicksPerBar / 8); p += kTicksPerBar / 8;
    }
    return p;
  }
  void gridLoadFrom(const uint8_t* d, int len) {
    gridResetAll();
    if (!d || len < 8 || d[0] != 'C' || d[1] != 'W' || d[2] != 'G' || d[3] != 1) return;
    uint32_t cleared = d[4] | (d[5] << 8) | (d[6] << 16);
    int cnt = d[7];
    if (cnt > kGestureSlots || len < 8 + cnt * 411) cnt = 0;
    for (int i = 0; i < kGridCells; ++i) if (cleared >> i & 1) gridClearCell(i / kGridScenes, i % kGridScenes);
    int p = 8;
    for (int n = 0; n < cnt; ++n) {
      int idx = d[p]; uint8_t prog = d[p + 1], fl = d[p + 2]; p += 3;
      int t = idx / kGridScenes, s = idx % kGridScenes;
      bool ok = idx < kGridCells && prog < kNumSynthProgs;
      if (ok) gridClearCell(t, s);
      int slot = -1;
      for (int i = 0; i < kGestureSlots; ++i) if (!slotUsed[i]) { slot = i; break; }
      if (ok && slot >= 0) {
        Layer& L = gslots[slot];
        memcpy(L.x, d + p, kTicksPerBar); memcpy(L.y, d + p + kTicksPerBar, kTicksPerBar);
        memcpy(L.down, d + p + 2 * kTicksPerBar, kTicksPerBar / 8);
        configurePerformer(L.perf, (fl >> 1) & 1 ? 2 : 0, prog);
        if (kSynthProgs[prog].osc == O_PLUCK) L.perf.v.ensureKs();
        L.perf.arp = fl & 1;
        Clip& c = clips[t][s];
        c.kind = GK_GESTURE; c.slot = (int8_t)slot; c.prog = prog; c.arp = fl & 1; c.mode = (fl >> 1) & 1 ? 2 : 0;
        slotUsed[slot] = true;
        gst[t][s] = GC_STOP;
      }
      p += 2 * kTicksPerBar + kTicksPerBar / 8;
    }
    gridRecompute();
  }

  // ---------------- performer logic ----------------
  void perfControl(Performer& pf) {
    // non-arp: follow X continuously
    if (pf.isDrums()) { if (&pf == &live || pf.active()) drumCut = 200.f * powf(100.f, pf.y); return; }
    pf.v.x = pf.x; pf.v.y = pf.y;
    if (pf.down) pf.latched = pf.hold;
    if (!pf.hold && !pf.down) pf.latched = false;
    int d = (int)clampf(pf.x * degCount(), 0, (float)degCount() - 0.001f);
    pf.deg = d;
    if (!pf.arp) {
      if (pf.active()) {
        float n = degToNote(pf, d);
        bool changed = fabsf(n - pf.v.note) > 0.01f || !pf.v.gate;
        if (changed) {
          chordFor(pf, d);
          int osc = pf.v.sampleMode ? -1 : kSynthProgs[pf.prog].osc;
          pf.v.noteOn(n, osc >= 0 && isStruckOsc(osc), ctx);
        }
      } else if (pf.v.gate) {
        pf.v.noteOff();
      }
    }
  }

  void perfTick(Performer& pf, int tk, int st) {
    if (pf.isDrums()) {
      if (tk == 0 && pf.active()) {
        const DrumPat& dp = kDrumPats[(int)clampf(pf.x * kNumDrumPats, 0, kNumDrumPats - 0.001f)];
        uint16_t bit = 1u << st;
        if (dp.kick & bit) triggerPad(0, 1.f);
        if (dp.snare & bit) triggerPad(2, 0.9f);
        if (dp.hat & bit) triggerPad(4, (st & 1) ? 0.6f : 0.85f);
        if (dp.ohat & bit) triggerPad(5, 0.8f);
      }
      return;
    }
    if (!pf.arp) return;
    const ArpPat& ap = kArps[pf.v.sampleMode ? 3 : kSynthProgs[pf.prog].arpPat];
    if (pf.gateTicks > 0 && --pf.gateTicks == 0) pf.v.noteOff();
    if (tk == 0 && (st % ap.div) == 0) {
      if (!pf.active()) { pf.arpIdx = 0; if (pf.v.gate) pf.v.noteOff(); return; }
      int i = (st / ap.div) & 7;
      int g = ap.gate[i];
      if (g == 0) { pf.v.noteOff(); pf.gateTicks = 0; return; }
      int d = pf.deg + ap.deg[i];
      float n = degToNote(pf, d);
      chordFor(pf, d);
      pf.v.noteOn(n, true, ctx);
      pf.gateTicks = g >= 4 ? kTicksPerStep * ap.div : 3 * g * ap.div;
    }
  }

  // ---------------- clock tick ----------------
  void onTick() {
    // sequencer
    if (tick == 0 && seqPlaying) {
      for (int p = 0; p < 16; ++p) {
        if (seq[p] & (1u << step)) {
          if (skipStep[p] == step + 1) { skipStep[p] = 0; continue; }
          triggerPad(p, (step % 4 == 0) ? 1.f : 0.8f);
        }
      }
    }
    // loop recording
    if (recLayer >= 0) {
      Layer& L = layers[recLayer];
      L.x[tickInBar] = (uint8_t)(live.x * 255.f);
      L.y[tickInBar] = (uint8_t)(live.y * 255.f);
      bool dn = live.active();
      if (dn) L.down[tickInBar >> 3] |= (uint8_t)(1u << (tickInBar & 7));
      else L.down[tickInBar >> 3] &= (uint8_t)~(1u << (tickInBar & 7));
      if (++recCount >= kTicksPerBar) {
        L.used = true;
        L.perf.down = false; L.perf.latched = false;
        recLayer = -1;
      }
    }
    // loop playback
    for (int i = 0; i < kNumLayers; ++i) {
      Layer& L = layers[i];
      if (!L.used || i == recLayer) continue;
      Performer& pf = L.perf;
      if (!loopPlay || gAny) { pf.down = false; if (pf.v.gate) pf.v.noteOff(); continue; }
      pf.down = (L.down[tickInBar >> 3] >> (tickInBar & 7)) & 1;
      pf.x = L.x[tickInBar] * (1.f / 255.f);
      pf.y = L.y[tickInBar] * (1.f / 255.f);
      pf.hold = false;
      perfControl(pf);
      perfTick(pf, tick, step);
    }
    perfTick(live, tick, step);
    gridTick();
    // STEP sequencer
    if (sstepOff > 0 && --sstepOff == 0) sstep.noteOff();
    if (stepOn && tick == 0) {
      int r = stepPat[step % stepLen];
      if (r > 0) stepFire(r - 1, (step & 3) == 0 ? 1.f : 0.82f);
    }

    // advance
    if (++tick >= kTicksPerStep) {
      tick = 0;
      if (++step >= 16) { step = 0; bar = (bar + 1) & 3; }
    }
    tickInBar = step * kTicksPerStep + tick;
  }

  // ---------------- commands ----------------
  void drain() {
    uint32_t t = qTail.load(std::memory_order_relaxed);
    uint32_t h = qHead.load(std::memory_order_acquire);
    while (t != h) {
      const Cmd& c = q[t];
      if (partyWait) {
        bool wake = (c.type == C_TOUCH && c.a != 0) || c.type == C_PAD || c.type == C_KEYON || c.type == C_GPLUCK || c.type == C_HPLUCK ||
                    c.type == C_STEPNOTE || (c.type == C_STEPPLAY && c.a != 0) ||
                    c.type == C_GTOGGLE || c.type == C_GSCENE || c.type == C_GREC || (c.type == C_LOOP && c.a <= 1);
        if (wake) { partyWait = false; loopPlay = true; if (c.type == C_LOOP && c.a == 1) { t = (t + 1) & (kQ - 1); continue; } }
        else if (c.type == C_LOOP) partyWait = false;  // CLEAR: nothing left to wait for
      }
      switch (c.type) {
        case C_MODE: mode = c.a; applyLiveProgram(); live.down = false; live.latched = false; live.v.noteOff(); break;
        case C_PROG:
          if (c.a == 0) synthProg = c.b; else if (c.a == 1) kit = c.b; else sampleProg = c.b;
          if (c.a == mode || (c.a == 0 && mode == 1)) applyLiveProgram();
          if (c.a == 0) stepSync();
          break;
        case C_TOUCH: live.down = c.a != 0; live.x = c.x; live.y = c.y; break;
        case C_PAD: {
          triggerPad(c.a, c.x);
          if (seqRec && seqPlaying) {
            float frac = (float)(tick) / kTicksPerStep;
            int s = step;
            if (frac >= 0.5f) { s = (step + 1) & 15; skipStep[c.a] = (uint8_t)(s + 1); }
            seq[c.a] |= (uint16_t)(1u << s);
          }
          break;
        }
        case C_SCALE: scale = c.a; key = c.b; octaves = c.c; applyLiveProgram();
          for (auto& l : layers) l.perf.v.refNote = 48.f + key + 6.f * octaves;
          stepSync();
          break;
        case C_BPM: bpm = clampf(c.x, 40, 240); updateTempo(); break;
        case C_ARP: live.arp = c.a != 0; if (!live.arp) live.gateTicks = 0; break;
        case C_HOLD: live.hold = c.a != 0; if (!live.hold) live.latched = false; break;
        case C_FX: fxOn = c.a != 0; fxX = c.x; fxY = c.y; break;
        case C_FXTYPE: fxType = c.a; break;
        case C_TILT: ctx.tiltX = c.x; ctx.tiltY = c.y; break;
        case C_TILTON: ctx.tiltOn = c.a != 0; break;
        case C_SEQPLAY: seqPlaying = c.a != 0; if (seqPlaying) { tick = 0; step = 0; tickInBar = 0; tickAcc = 0; } break;
        case C_SEQREC: seqRec = c.a != 0; break;
        case C_SEQCLEAR:
          memset(seq, 0, sizeof(seq));
          if (c.a) { seq[0] = 0x1111; seq[2] = 0x1010; seq[4] = 0x5555; seq[5] = 0x8888 & ~0x1111; }
          break;
        case C_LOOP:
          if (c.a == 0) {  // record one bar into a new (or the oldest) layer
            if (recLayer < 0) {
              int slot = -1;
              for (int i = 0; i < kNumLayers; ++i) if (!layers[i].used) { slot = i; break; }
              if (slot < 0) {  // rotate: drop the oldest layer, keep each voice's own KS buffer
                float* k0 = layers[0].perf.v.ks;
                for (int i = 1; i < kNumLayers; ++i) layers[i - 1] = layers[i];
                layers[kNumLayers - 1].perf.v.ks = k0;
                slot = kNumLayers - 1;
              }
              Layer& L = layers[slot];
              L.used = false;
              memset(L.down, 0, sizeof(L.down));
              configurePerformer(L.perf, live.mode, live.prog);
              L.perf.arp = live.arp;
              recLayer = slot; recCount = 0;
            } else {
              recLayer = -1;  // cancel
            }
          } else if (c.a == 1) {
            loopPlay = !loopPlay;
          } else {
            recLayer = -1;
            for (auto& l : layers) { l.used = false; l.perf.v.noteOff(); l.perf.down = false; }
          }
          break;
        case C_SAMPLE: setSample((const int16_t*)c.p, c.a, c.b); break;
        case C_VOL: vol = clampf(c.x, 0, 1.f); break;
        case C_SEED: seedParty(); break;
        case C_SPACE: space = clampf(c.x, 0, 1); break;
        case C_KEYON: keyStart(c.a, c.x, c.b, 0, c.c != 0); break;
        case C_KEYOFF: keyRelease(c.a); break;
        case C_KEYSTOP: keysOff(); break;
        case C_KEYSUS: setPedal(c.a != 0); break;
        case C_GPLUCK: pluck(c.a, c.b, c.x, c.c & 0xFFFF, c.c >> 16); break;
        case C_GDAMP: gtrDampAll(); break;
        case C_GTONE: setGtrTone(c.a); break;
        case C_GTOGGLE: {
          int t = c.a, s2 = c.b;
          if (t < 0 || t >= kGridTracks || s2 < 0 || s2 >= kGridScenes) break;
          uint8_t& st = gst[t][s2];
          if (clips[t][s2].kind == GK_NONE) break;
          st = st == GC_STOP ? GC_QSTART : (st == GC_PLAY ? GC_QSTOP : (st == GC_QSTART ? GC_STOP : GC_PLAY));
          break;
        }
        case C_GSCENE: sceneLaunch(c.a); break;
        case C_GSTOP: gridStopHard(); recPhase = 0; recT = recS = recSlot = -1; break;
        case C_GREC: gridRecStart(c.a, c.b); break;
        case C_GRECCANCEL: recPhase = 0; recT = recS = recSlot = -1; break;
        case C_GCLEAR: gridClearCell(c.a, c.b); break;
        case C_GRESET: gridResetAll(); break;
        case C_GAUTO: gAuto = c.a != 0; gAutoBars = 0; break;
        case C_GLOAD: gridLoadFrom(stage, stageLen); break;
        case C_STEPSET: if (c.a >= 0 && c.a < 16) stepPat[c.a] = (uint8_t)(c.b < 0 ? 0 : (c.b > 6 ? 6 : c.b)); break;
        case C_STEPPLAY:
          stepOn = c.a != 0;
          if (!stepOn) { sstep.noteOff(); sstepOff = 0; }
          break;
        case C_STEPLEN: stepLen = c.a == 8 ? 8 : 16; break;
        case C_STEPNOTE: stepFire(c.a, c.x); break;
        case C_HPLUCK: harpPluck(c.a, c.b, c.x, c.c & 0xFFFF, (c.c >> 16) & 1); break;
        case C_HDAMP: for (auto& h : harp) { h.pending = false; if (h.active) h.damp(); } break;
      }
      t = (t + 1) & (kQ - 1);
    }
    qTail.store(t, std::memory_order_release);
  }

  // ---------------- FX ----------------
  // Read the history `lag` samples behind the write head (lag >= 1).
  inline float histAt(float lag) const {
    float pos = (float)histW - lag;
    int i = (int)floorf(pos);
    float fr = pos - i;
    float a = hist[i & (kHist - 1)], b = hist[(i + 1) & (kHist - 1)];
    return (a + (b - a) * fr) * (1.f / 32768.f);
  }

  void fxStart() {
    fxRead = 1.f;  // lag behind the write head
    fxSpeed = 1.f; fxPh = 0; fxCnt = 0; fxEnv = 1;
    fxF.reset();
    if (fxType == FX_STUTTER) {
      for (int i = 0; i < kStut; ++i) stut[i] = hist[(histW - kStut + i) & (kHist - 1)];
      fxPh = 0;
    }
    if (fxType == FX_REVERSE) fxCnt = 0;
  }

  float fxProcess(float in, float stepS) {
    float x = fxXs, y = fxYs;
    switch (fxType) {
      case FX_FILTER: return in;  // handled per chunk with SVF below
      case FX_STUTTER: {
        static const float lens[5] = {4, 2, 1, 0.5f, 0.25f};
        float seg = clampf(stepS * lens[(int)clampf(x * 5.f, 0, 4.99f)], 64, (float)kStut - 2);
        float rate = exp2f((y - 0.5f) * 2.f);
        if (fxPh >= seg) fxPh = fmodf(fxPh, seg);  // X may shrink the segment while held
        float start = kStut - seg - 1;
        float pos = start + fxPh;
        int i = (int)pos; float fr = pos - i;
        if (i > kStut - 2) { i = kStut - 2; fr = 0; }
        if (i < 0) { i = 0; fr = 0; }
        float s = (stut[i] + (stut[i + 1] - stut[i]) * fr) * (1.f / 32768.f);
        float fade = 1.f;
        if (fxPh < 48) fade = fxPh / 48.f; else if (seg - fxPh < 48) fade = (seg - fxPh) / 48.f;
        fxPh += rate; if (fxPh >= seg) fxPh -= seg;
        return s * fade;
      }
      case FX_CRUSH: {
        int hold = 1 + (int)(y * 31.f);
        if (++crushCnt >= hold) { crushCnt = 0; float lv = exp2f(12.f - x * 10.f); crushHold = floorf(in * lv) / lv; }
        return crushHold;
      }
      case FX_TAPESTOP: {
        float target = 1.f - x;
        fxSpeed += (target - fxSpeed) * (1.f / (0.25f * kSR));
        fxRead += 1.f - fxSpeed;  // lag grows as the tape slows
        if (fxRead > kHist - 64) fxRead = kHist - 64;
        return histAt(fxRead) * clampf(fxSpeed * 3.f, 0, 1);
      }
      case FX_DELAY: {
        static const float dl[5] = {1, 2, 3, 4, 6};  // in 16ths
        float d = clampf(stepS * dl[(int)clampf(x * 5.f, 0, 4.99f)], 32, kFxDelayLen - 2);
        int rd = (fxDelayW - (int)d) & (kFxDelayLen - 1);
        float dv = fxDelay[rd] * (1.f / 32768.f);
        float w = clampf(in + dv * y * 0.92f, -1.f, 1.f);
        fxDelay[fxDelayW] = (int16_t)(w * 32767.f);
        fxDelayW = (fxDelayW + 1) & (kFxDelayLen - 1);
        return in + dv * 0.8f;
      }
      case FX_REVERSE: {
        static const float lens[4] = {8, 4, 2, 1};
        int L = (int)clampf(stepS * lens[(int)clampf(x * 4.f, 0, 3.99f)], 256, 16000);
        if (fxCnt == 0) fxRead = 1.f;
        float s = histAt(fxRead);
        fxRead += 2.f;  // write head moves +1, read head moves -1
        float fade = 1.f;
        if (fxCnt < 64) fade = fxCnt / 64.f; else if (L - fxCnt < 64) fade = (L - fxCnt) / 64.f;
        if (++fxCnt >= L) fxCnt = 0;
        return lerpf(in, s * fade, 0.5f + 0.5f * y);
      }
      case FX_PITCH: {
        const float W = 2048.f;
        float shift = roundf((x - 0.5f) * 24.f);
        float ratio = exp2f(shift / 12.f);
        fxPh += (1.f - ratio) / W;
        fxPh -= floorf(fxPh);
        float d1 = fxPh * W + 2.f, d2 = fmodf(fxPh + 0.5f, 1.f) * W + 2.f;
        float w1 = 1.f - fabsf(2.f * fxPh - 1.f);
        float w2 = 1.f - w1;
        float s = histAt(d1) * w1 + histAt(d2) * w2;
        return lerpf(in, s, 0.4f + 0.6f * y);
      }
      case FX_GATE: {
        static const float rt[3] = {2, 1, 0.5f};
        float per = stepS * rt[(int)clampf(x * 3.f, 0, 2.99f)];
        fxPh += 1.f / per; if (fxPh >= 1.f) fxPh -= 1.f;
        float target = fxPh < 0.5f ? 1.f : 1.f - (0.3f + 0.7f * y);
        fxEnv += (target - fxEnv) * 0.02f;
        return in * fxEnv;
      }
    }
    return in;
  }

  // ---------------- render ----------------
  void renderChunk(float* out, int n) {
    ctx.time = time;
    // control rate updates
    fxXs += (fxX - fxXs) * 0.2f;
    fxYs += (fxY - fxYs) * 0.2f;
    perfControl(live);
    // control-rate maths (exp / pow / tan per voice) only for voices that can make sound: a paused loop layer or an
    // idle live voice costs nothing
    if (!live.v.silent()) live.v.control(ctx, n);
    for (auto& L : layers) if (L.used && !L.perf.v.silent()) L.perf.v.control(ctx, n);
    drumCutS += (drumCut - drumCutS) * 0.2f;
    bool drumKaosLive = live.isDrums() && live.active();
    float dc = drumKaosLive ? drumCutS : 20000.f;
    for (auto& L : layers) if (L.used && L.perf.isDrums() && L.perf.down) dc = drumCutS;
    drumF.set(dc, 1.2f, kSR);
    if (fxType == FX_FILTER) {
      float x = fxXs;
      float fc = x < 0.5f ? 150.f * powf(130.f, x * 2.f) : 30.f * powf(200.f, (x - 0.5f) * 2.f);
      fxF.set(fc, 0.7f + fxYs * 9.f, kSR);
    }
    bool fxActiveNow = fxOn;
    if (fxActiveNow && !fxWas) fxStart();
    fxWas = fxActiveNow;

    for (int i = 0; i < n; ++i) { synthBus[i] = 0; drumBus[i] = 0; sendBus[i] = 0; }
    live.v.render(synthBus, n, ctx, sendBus);
    for (auto& L : layers) if (L.used) L.perf.v.render(synthBus, n, ctx, sendBus);
    // PIANO keys / GRID chords + melody
    for (auto& k : keys) if (k.active) { k.control(kSR, n); k.render(synthBus, sendBus, n, kSR); }
    // GRID bass + recorded gesture clips
    if (!gbass.silent()) { gbass.control(ctx, n); gbass.render(synthBus, n, ctx, sendBus); }
    if (!sstep.silent()) { sstep.control(ctx, n); sstep.render(synthBus, n, ctx, sendBus); }
    for (int i = 0; i < kGestureSlots; ++i)
      if (slotUsed[i] && !gslots[i].perf.v.silent()) {
        gslots[i].perf.v.control(ctx, n);
        gslots[i].perf.v.render(synthBus, n, ctx, sendBus);
      }
    // GUITAR strings
    {
      bool any = false;
      for (auto& g : strs) {
        if (g.pending) {
          g.wait -= n;
          if (g.wait <= 0) {
            g.pending = false;
            g.excite(g.pMidi, g.pVel, g.pTone, (g.pFlags & 1) != 0, (g.pFlags & 2) != 0, kSR);
          }
        }
        any |= g.active;
      }
      if (any) {
        float gb[kChunk];
        for (int i = 0; i < n; ++i) gb[i] = 0;
        for (auto& g : strs) g.render(gb, n);
        for (int i = 0; i < n; ++i) {
          float x = gb[i], o;
          if (gtrTone == GT_ELEC) o = gtrCab.lp(softclip(x * 3.2f)) * 0.42f;
          else o = (x + 0.55f * gtrBody.bp(x)) * 0.62f;
          synthBus[i] += o;
          sendBus[i] += o * 0.12f;
        }
      }
    }
    // HARP strings
    {
      bool any = false;
      for (auto& h : harp) {
        if (h.pending) {
          h.wait -= n;
          if (h.wait <= 0) { h.pending = false; h.exciteHarp(h.pMidi, h.pVel, (h.pFlags & 1) ? kHarpT60Sus : kHarpT60, kSR); }
        }
        any |= h.active;
      }
      if (any) {
        float hb[kChunk];
        for (int i = 0; i < n; ++i) hb[i] = 0;
        for (auto& h : harp) h.render(hb, n);
        for (int i = 0; i < n; ++i) { float o = hb[i] * 0.9f; synthBus[i] += o; sendBus[i] += o * 0.2f; }
      }
    }
    for (auto& d : drums) {
      if (!d.active) continue;
      for (int i = 0; i < n && d.active; ++i) drumBus[i] += d.tick(ctx.sample);
    }

    // spectrum meter rate: every 2nd sample, every 4th while load shedding (the decay per step is squared to keep the fall time)
    const int meterMask = shed >= 1 ? 3 : 1;
    const float meterDecay = shed >= 1 ? 0.9993f * 0.9993f : 0.9993f;
    float stepS = ctx.stepSamples;
    float dl = stepS * 3.f;  // dotted 8th
    if (dl > kDelayLen - 2) dl = stepS * 1.5f;  // slow tempo: dotted 16th
    int dly = (int)clampf(dl, 64, kDelayLen - 2);
    for (int i = 0; i < n; ++i) {
      float d = dc < 19000.f ? drumF.lp(drumBus[i]) : drumBus[i];
      float mix = synthBus[i] + d * 0.8f;
      // tempo delay
      int rd = (delayW - dly) & (kDelayLen - 1);
      float dv = delayBuf[rd] * (1.f / 32768.f);
      delayLp += (dv - delayLp) * 0.35f;
      float w = clampf(sendBus[i] + d * 0.05f + delayLp * 0.42f * (0.5f + space), -1.f, 1.f);
      delayBuf[delayW] = (int16_t)(w * 32767.f);
      delayW = (delayW + 1) & (kDelayLen - 1);
      mix += dv * 0.55f * (0.5f + space);
      // history for FX
      float hc = clampf(mix, -1.f, 1.f);
      hist[histW & (kHist - 1)] = (int16_t)(hc * 32767.f);
      histW = (histW + 1) & (kHist - 1);
      // punch-in FX with click-free wet crossfade
      float target = fxActiveNow ? 1.f : 0.f;
      fxMix += (target - fxMix) * 0.004f;
      if (fxMix > 0.001f) {
        float wet = fxType == FX_FILTER ? (fxXs < 0.5f ? fxF.lp(mix) : fxF.hp(mix)) : fxProcess(mix, stepS);
        mix = lerpf(mix, wet, fxMix);
      }
      // Output stage: a peak limiter (fast attack, 120 ms release, smoothed) that keeps the mix below ~0.8 full scale, then a soft knee
      // that is exactly linear up to 0.7 and rounds off to 1.0. The old stage was softclip(mix * 1.1), which bends from 0.4 on and
      // flattens every busy mix (loop layers + KAOS + FX return) into audible distortion.
#if defined(CW_HEADROOM_METER)
      { float oldo = softclip(mix * 1.1f); sumSqOld += (double)oldo * oldo; sumSqNew += 0; }
#endif
      mix *= kMixTrim;
      float am = fabsf(mix);
      if (am > preMax) preMax = am;
      if (am > 1.f) ++overFs;
      limEnv = am > limEnv ? am : limEnv * limRel;
      float lg = limEnv > kLimThr ? kLimThr / limEnv : 1.f;
      limG += (lg - limG) * (lg < limG ? 0.25f : 0.0015f);
      float y = mix * limG, ay = fabsf(y);
      if (ay > 0.7f) {
        ++kneeSamples;
        y = (y < 0.f ? -1.f : 1.f) * (0.7f + 0.3f * softclip((ay - 0.7f) * (1.f / 0.3f)));
      }
      ++totalSamples;
      float o = y * vol;
#if defined(CW_HEADROOM_METER)
      sumSqNew += (double)(y / 1.f) * y;
#endif
      if (fabsf(o) > outMax) outMax = fabsf(o);
      out[i] = o;
      // meters
      level += (o * o - level) * 0.0008f;
      if ((i & meterMask) == 0) {  // the 8 spectrum filters are 4 of ~10 filter ticks per sample: only the display reads them
        for (int b = 0; b < 8; ++b) {
          float v = fabsf(bands[b].bp(o));
          bandEnv[b] = v > bandEnv[b] ? v : bandEnv[b] * meterDecay;
        }
      }
    }
    for (float& pf : padFlash) { pf -= n * (1.f / (0.35f * kSR)); if (pf < 0) pf = 0; }
    time += n * kInvSR;
  }

  void render(int16_t* out, int n) {
    drain();
    float buf[kChunk];
    int done = 0;
    while (done < n) {
      int toTick = (int)ceilf(tickAcc);
      if (toTick <= 0) {
        onTick();
        tickAcc += ctx.stepSamples / kTicksPerStep;
        continue;
      }
      int c = n - done;
      if (c > kChunk) c = kChunk;
      if (c > toTick) c = toTick;
      renderChunk(buf, c);
      for (int i = 0; i < c; ++i) {
        float v = clampf(buf[i], -1.f, 1.f);
        out[done + i] = (int16_t)(v * 32767.f);
      }
      done += c;
      tickAcc -= c;
    }
  }
};

// ============================================================================
// public API
// ============================================================================
void Engine::init() {
  if (!impl_) {
    void* mem = allocFast(sizeof(Impl));
    impl_ = new (mem) Impl();
  }
  impl_->init();
}

#define PUSH(...) do { Cmd c_ = {__VA_ARGS__}; impl_->push(c_); } while (0)
void Engine::setMode(int mode) { if (mode < 0 || mode > 2) return; PUSH(C_MODE, mode, 0, 0, 0, 0, nullptr); }
void Engine::setProgram(int mode, int program) {
  if (mode < 0 || mode > 2) return;
  int n = numPrograms(mode);
  program = ((program % n) + n) % n;
  PUSH(C_PROG, mode, program, 0, 0, 0, nullptr); }
void Engine::touch(bool down, float x, float y) { PUSH(C_TOUCH, down ? 1 : 0, 0, 0, clampf(x, 0, 1), clampf(y, 0, 1), nullptr); }
void Engine::padHit(int pad, float vel) { if (pad < 0 || pad > 15) return; PUSH(C_PAD, pad, 0, 0, vel, 0, nullptr); }
void Engine::setScale(int s, int k, int o) { PUSH(C_SCALE, s % kNumScales, ((k % 12) + 12) % 12, o < 1 ? 1 : (o > 4 ? 4 : o), 0, 0, nullptr); }
void Engine::setBpm(float bpm) { PUSH(C_BPM, 0, 0, 0, bpm, 0, nullptr); }
void Engine::setArp(bool on) { PUSH(C_ARP, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::setHold(bool on) { PUSH(C_HOLD, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::fx(bool active, float x, float y) { PUSH(C_FX, active ? 1 : 0, 0, 0, clampf(x, 0, 1), clampf(y, 0, 1), nullptr); }
void Engine::setFxType(int t) { PUSH(C_FXTYPE, ((t % kNumFx) + kNumFx) % kNumFx, 0, 0, 0, 0, nullptr); }
void Engine::tilt(float x, float y) { PUSH(C_TILT, 0, 0, 0, clampf(x, -1, 1), clampf(y, -1, 1), nullptr); }
void Engine::setTiltEnabled(bool on) { PUSH(C_TILTON, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::seqPlay(bool on) { PUSH(C_SEQPLAY, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::seqRecord(bool on) { PUSH(C_SEQREC, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::seqClear() { PUSH(C_SEQCLEAR, 0, 0, 0, 0, 0, nullptr); }
void Engine::seqReset() { PUSH(C_SEQCLEAR, 1, 0, 0, 0, 0, nullptr); }
void Engine::loopCmd(int cmd) { PUSH(C_LOOP, cmd, 0, 0, 0, 0, nullptr); }
void Engine::setSample(const int16_t* d, int n, int sr) { PUSH(C_SAMPLE, n, sr, 0, 0, 0, d); }
void Engine::Impl::setSampleCmd() { Cmd c_ = {C_SAMPLE, 0, 0, 0, 0, 0, nullptr}; push(c_); }
void Engine::setSamplePreset(int p) { impl_->setSamplePreset(p); }
int Engine::numSamplePresets() { return kNumSamplePresets; }
const char* Engine::samplePresetName(int p) { return cw::samplePresetName(p < 0 || p >= kNumSamplePresets ? 0 : p); }
#if defined(CW_HEADROOM_METER)
double gRmsOld = 0, gRmsNew = 0;
#endif
namespace cw {}
void Engine::limiterReport(float& maxPre, float& maxOut, float& overFsPct, float& kneePct) {
  Impl& I = *impl_;
  uint32_t n = I.totalSamples ? I.totalSamples : 1;
  maxPre = I.preMax; maxOut = I.outMax;
  overFsPct = 100.f * (float)I.overFs / (float)n;
  kneePct = 100.f * (float)I.kneeSamples / (float)n;
#if defined(CW_HEADROOM_METER)
  gRmsOld = sqrt(I.sumSqOld / n); gRmsNew = sqrt(I.sumSqNew / n); I.sumSqOld = I.sumSqNew = 0;
#endif
  I.preMax = I.outMax = 0; I.overFs = I.kneeSamples = I.totalSamples = 0;
}
void Engine::setShed(int level) { impl_->shed = level < 0 ? 0 : (level > 2 ? 2 : level); }
int Engine::shedLevel() const { return impl_->shed; }
int Engine::keyVoicesActive() const { int n = 0; for (auto& k : impl_->keys) n += k.active ? 1 : 0; return n; }
int Engine::samplePresetIndex() const { return impl_->defPreset; }
void Engine::setMasterVolume(float v) { PUSH(C_VOL, 0, 0, 0, v, 0, nullptr); }
void Engine::seedPartyLoop() { PUSH(C_SEED, 0, 0, 0, 0, 0, nullptr); }
void Engine::setSpace(float s) { PUSH(C_SPACE, 0, 0, 0, s, 0, nullptr); }
const int16_t* Engine::defaultSample(int& samples, int& sampleRate) const {
  samples = impl_->defLen; sampleRate = kDefaultSampleRate;
  return impl_->defSample;
}
void Engine::keyOn(int note, float v, int timbre, bool longRing) { PUSH(C_KEYON, note, timbre < 0 || timbre >= KT_COUNT ? 0 : timbre, longRing ? 1 : 0, clampf(v, 0, 1), 0, nullptr); }
void Engine::harpPluck(int s, int midi, float v, int delayMs, bool sus) {
  PUSH(C_HPLUCK, s, midi, (delayMs < 0 ? 0 : (delayMs > 2000 ? 2000 : delayMs)) | ((sus ? 1 : 0) << 16), clampf(v, 0, 1), 0, nullptr);
}
void Engine::harpDamp() { PUSH(C_HDAMP, 0, 0, 0, 0, 0, nullptr); }
void Engine::stepSet(int idx, int row1) { PUSH(C_STEPSET, idx, row1, 0, 0, 0, nullptr); }
void Engine::stepPlay(bool on) { PUSH(C_STEPPLAY, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::stepLen(int len) { PUSH(C_STEPLEN, len, 0, 0, 0, 0, nullptr); }
void Engine::stepNote(int row, float v) { PUSH(C_STEPNOTE, row, 0, 0, clampf(v, 0, 1), 0, nullptr); }
void Engine::keyOff(int note) { PUSH(C_KEYOFF, note, 0, 0, 0, 0, nullptr); }
void Engine::keysAllOff() { PUSH(C_KEYSTOP, 0, 0, 0, 0, 0, nullptr); }
void Engine::keysSustain(bool on) { PUSH(C_KEYSUS, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::gtrPluck(int s, int midi, float v, int delayMs, int flags) {
  PUSH(C_GPLUCK, s, midi, (delayMs < 0 ? 0 : (delayMs > 2000 ? 2000 : delayMs)) | (flags << 16), clampf(v, 0, 1), 0, nullptr);
}
void Engine::gtrDamp() { PUSH(C_GDAMP, 0, 0, 0, 0, 0, nullptr); }
void Engine::gtrSetTone(int t) { PUSH(C_GTONE, t, 0, 0, 0, 0, nullptr); }
void Engine::gridToggle(int t, int s) { PUSH(C_GTOGGLE, t, s, 0, 0, 0, nullptr); }
void Engine::gridScene(int s) { PUSH(C_GSCENE, s, 0, 0, 0, 0, nullptr); }
void Engine::gridStopAll() { PUSH(C_GSTOP, 0, 0, 0, 0, 0, nullptr); }
void Engine::gridRecord(int t, int s) { PUSH(C_GREC, t, s, 0, 0, 0, nullptr); }
void Engine::gridCancelRecord() { PUSH(C_GRECCANCEL, 0, 0, 0, 0, 0, nullptr); }
void Engine::gridClear(int t, int s) { PUSH(C_GCLEAR, t, s, 0, 0, 0, nullptr); }
void Engine::gridReset() { PUSH(C_GRESET, 0, 0, 0, 0, 0, nullptr); }
void Engine::gridAuto(bool on) { PUSH(C_GAUTO, on ? 1 : 0, 0, 0, 0, 0, nullptr); }
void Engine::gridLoad(const uint8_t* d, int n) {
  if (!d || n < 8 || n > (int)sizeof(impl_->stage)) { PUSH(C_GRESET, 0, 0, 0, 0, 0, nullptr); return; }
  memcpy(impl_->stage, d, (size_t)n);
  impl_->stageLen = n;
  PUSH(C_GLOAD, 0, 0, 0, 0, 0, nullptr);
}
int Engine::gridSave(uint8_t* out, int maxLen) const { return impl_->gridSaveTo(out, maxLen); }
void Engine::gridView(GridView& v) const {
  const Impl& I = *impl_;
  for (int t = 0; t < kGridTracks; ++t)
    for (int s = 0; s < kGridScenes; ++s) { v.state[t][s] = I.gst[t][s]; v.kind[t][s] = I.clips[t][s].kind; }
  v.scene = I.gScene; v.recTrack = I.recT; v.recScene = I.recS; v.recPhase = I.recPhase;
  int fr = 0;
  for (int i = 0; i < kGestureSlots; ++i) if (!I.slotUsed[i]) ++fr;
  v.freeSlots = fr; v.autoOn = I.gAuto; v.anyPlaying = I.gAny;
  v.barPos = I.tickInBar / (float)kTicksPerBar;
}
void Engine::memoryReport(int out[3]) {
  Impl* I = nullptr;
  out[0] = (int)sizeof(Impl);
  out[1] = (int)(sizeof(I->keys) + sizeof(I->strs) + sizeof(I->harp)) + (kNumStrings + kNumHarpStrings) * kStringBuf * (int)sizeof(float);
  out[2] = (int)(sizeof(I->clips) + sizeof(I->gslots) + sizeof(I->stage) + sizeof(I->gbass));
}
uint16_t Engine::scaleMask(int scale) {
  const Scale& s = kScales[((scale % kNumScales) + kNumScales) % kNumScales];
  uint16_t m = 0;
  for (int i = 0; i < s.n; ++i) m |= (uint16_t)(1u << s.iv[i]);
  return m;
}
int Engine::chordNotes(int scale, int note, int key, int count, int* out) {
  const Scale& s = kScales[((scale % kNumScales) + kNumScales) % kNumScales];
  int rel = (((note - key) % 12) + 12) % 12;
  int d = -1;
  for (int i = 0; i < s.n; ++i) if (s.iv[i] == rel) d = i;
  out[0] = note;
  if (count < 2) return 1;
  if (d < 0 || s.n < 5 || s.n > 8) {  // outside the scale / odd scale: plain major triad, dominant 7th
    static const int st[4] = {0, 4, 7, 10};
    for (int i = 1; i < count && i < 4; ++i) out[i] = note + st[i];
    return count < 4 ? count : 4;
  }
  for (int i = 1; i < count && i < 4; ++i) {
    int dd = d + 2 * i;
    out[i] = note + (s.iv[dd % s.n] + 12 * (dd / s.n)) - s.iv[d];
  }
  return count < 4 ? count : 4;
}
#undef PUSH

void Engine::render(int16_t* out, int n) { impl_->render(out, n); }

void Engine::meters(EngineMeters& m) const {
  const Impl& I = *impl_;
  m.level = clampf(sqrtf(I.level) * 2.2f, 0, 1);
  for (int b = 0; b < 8; ++b) m.spectrum[b] = clampf(I.bandEnv[b] * 3.f, 0, 1);
  m.step = I.step;
  m.bar = I.bar;
  m.beatPhase = ((I.step & 3) * kTicksPerStep + I.tick) / (4.f * kTicksPerStep);
  m.note = I.live.v.gate ? (int)lroundf(I.live.v.note) : -1;
  for (int i = 0; i < 16; ++i) m.padFlash[i] = (uint8_t)(clampf(I.padFlash[i], 0, 1) * 255.f);
  m.loopPos = I.tickInBar / (float)kTicksPerBar;
  int layers = 0;
  for (const auto& l : I.layers) if (l.used) ++layers;
  m.loopLayers = layers;
  m.loopRec = I.recLayer >= 0;
  m.loopPlay = I.loopPlay && layers > 0 && !I.gAny;  // GRID playback pauses the KAOS loop layers
  m.playhead = I.live.v.playhead(I.ctx);
}

uint16_t Engine::seqRow(int pad) const { return (pad >= 0 && pad < 16) ? impl_->seq[pad] : 0; }
bool Engine::seqPlaying() const { return impl_->seqPlaying; }
int Engine::numPrograms(int mode) { return mode == 0 ? kNumSynthProgs : (mode == 1 ? kNumKits : kNumSampleProgs); }
const char* Engine::programName(int mode, int p) {
  if (mode == 0) return kSynthProgs[((p % kNumSynthProgs) + kNumSynthProgs) % kNumSynthProgs].name;
  if (mode == 1) return kKits[((p % kNumKits) + kNumKits) % kNumKits].name;
  return kSampleProgNames[((p % kNumSampleProgs) + kNumSampleProgs) % kNumSampleProgs];
}
int Engine::numScales() { return kNumScales; }
const char* Engine::scaleName(int s) { return kScales[((s % kNumScales) + kNumScales) % kNumScales].name; }
int Engine::numFx() { return kNumFx; }
const char* Engine::fxName(int t) { return kFxNames[((t % kNumFx) + kNumFx) % kNumFx]; }
const char* Engine::noteName(int k) {
  static const char* const n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return n[((k % 12) + 12) % 12];
}

}  // namespace cw
