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
#include "engine/Dsp.h"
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
  float lfo = 0, vib = 0;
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
  float cutoff = 1000;
  float yparam = 0;

  void init() {
    ks = (float*)allocFast(kKsLen * sizeof(float));
    rng.s ^= (uint32_t)(uintptr_t)this;
  }

  void setProgram(bool smode, int p) {
    sampleMode = smode;
    if (smode) sprog = p; else prog = p;
    f.reset(); f2.reset(); f3.reset();
  }

  const SynthProg& P() const { return kSynthProgs[sampleMode ? kNumSynthProgs - 1 : prog]; }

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
      if (!sampleMode && P().osc == O_PLUCK) excite(n);
      if (sampleMode || P().osc == O_SAMPLE) {
        if (wasOff || sprog == S_STUTTER) { spos = spos2 = spos3 = 0; stutPos = 0; }
        if (sampleMode && sprog == S_REVERSE && wasOff) spos = c.sample.len - 1;
      }
    }
  }
  void noteOff() { gate = false; }

  void excite(float n) {
    float fr = mtof(n);
    ksLen = (int)clampf(kSR / fr, 8.f, (float)(kKsLen - 1));
    for (int i = 0; i < ksLen; ++i) ks[i] = rng.bi() * 0.9f;
    ksPos = 0;
  }

  bool silent() const { return !gate && env < 0.0005f; }

  void control(const Ctx& c, int n) {
    const SynthProg& p = P();
    cAtk = expCoef(p.atk, kSR);
    cRel = expCoef(sampleMode ? 0.08f : p.rel, kSR);
    cFdec = expCoef(p.fDecay, kSR);
    cGlide = p.glide > 0 ? expCoef(p.glide, kSR / n) : 1.f;
    ys += (y - ys) * 0.25f;
    cur += (note - cur) * cGlide;
    float yy = ys;
    float co = p.cutoff > 0 ? p.cutoff * powf(p.cutoffTop / p.cutoff, yy) : 8000.f;
    if (!sampleMode) {
      switch (p.osc) {
        case O_ACID: co = p.cutoff * powf(p.cutoffTop / p.cutoff, yy) * exp2f(fenv * p.envAmt * (0.3f + yy)); break;
        case O_SAW: case O_SQR: case O_SUPER: case O_PWMPAD: co *= exp2f(fenv * p.envAmt); break;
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
    if (!sampleMode && p.osc == O_FORMANT) {
      // vowel morph A-E-I-O-U along Y
      static const float F[5][3] = {{730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
      float v = yy * 3.999f;
      int i = (int)v; float t = v - i;
      f.set(lerpf(F[i][0], F[i + 1][0], t), 9.f, kSR);
      f2.set(lerpf(F[i][1], F[i + 1][1], t), 11.f, kSR);
      f3.set(lerpf(F[i][2], F[i + 1][2], t), 12.f, kSR);
    }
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

enum CmdType : uint8_t {
  C_MODE, C_PROG, C_TOUCH, C_PAD, C_SCALE, C_BPM, C_ARP, C_HOLD, C_FX, C_FXTYPE, C_TILT, C_TILTON,
  C_SEQPLAY, C_SEQREC, C_SEQCLEAR, C_LOOP, C_SAMPLE, C_VOL, C_SEED, C_SPACE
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
  float space = 0.5f;  // 0..1 tempo-delay feedback/return amount (0.5 = original behaviour)

  Performer live;
  Layer layers[kNumLayers];
  int recLayer = -1, recCount = 0;
  bool loopPlay = true;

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
  int16_t* defSample = nullptr;
  int defLen = 0;

  // ------------------------------------------------------------------------
  void init() {
    initTables();
    for (auto& l : layers) { l.perf.v.init(); }
    live.v.init();
    hist = (int16_t*)calloc(kHist, sizeof(int16_t));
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
    // 4 s @ 16 kHz "party kit" (vocal chops, chord stabs, brass hits, FX), synthesized
    // here at boot so SAMPLE mode and the MIC kit are fun before anything is recorded.
    defLen = kDefaultSampleLen;
#if defined(ESP_PLATFORM)
    defSample = (int16_t*)heap_caps_calloc(defLen, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!defSample)
#endif
      defSample = (int16_t*)calloc(defLen, sizeof(int16_t));
    if (!defSample) { defLen = 0; return; }
    generateDefaultSample(defSample);
  }

  // Load the PARTY loop: layer 0 = house drums (DRUMKAOS gesture), layer 1 = bass riff.
  // Replaces every existing layer. Uses the current scale / key, so call after setScale.
  int progByOsc(int osc) const {
    for (int i = 0; i < kNumSynthProgs; ++i) if (kSynthProgs[i].osc == osc) return i;
    return 0;
  }
  void seedParty() {
    recLayer = -1;
    for (auto& l : layers) { l.used = false; l.perf.v.noteOff(); l.perf.down = false; l.perf.latched = false; }
    loopPlay = true;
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
    const SynthProg& p = kSynthProgs[pf.mode == 2 ? kNumSynthProgs - 1 : pf.prog];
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
  void applyLiveProgram() {
    int p = mode == 0 ? synthProg : (mode == 2 ? sampleProg : synthProg);
    configurePerformer(live, mode == 1 ? 0 : mode, p);
  }

  // ---------------- drums ----------------
  void triggerPad(int pad, float vel) {
    if (pad < 0 || pad > 15) return;
    const DrumKit& k = kKits[kit];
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
          pf.v.noteOn(n, osc == O_PLUCK || osc == O_ACID || osc == O_FM, ctx);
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
      if (!loopPlay) { pf.down = false; if (pf.v.gate) pf.v.noteOff(); continue; }
      pf.down = (L.down[tickInBar >> 3] >> (tickInBar & 7)) & 1;
      pf.x = L.x[tickInBar] * (1.f / 255.f);
      pf.y = L.y[tickInBar] * (1.f / 255.f);
      pf.hold = false;
      perfControl(pf);
      perfTick(pf, tick, step);
    }
    perfTick(live, tick, step);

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
      switch (c.type) {
        case C_MODE: mode = c.a; applyLiveProgram(); live.down = false; live.latched = false; live.v.noteOff(); break;
        case C_PROG:
          if (c.a == 0) synthProg = c.b; else if (c.a == 1) kit = c.b; else sampleProg = c.b;
          if (c.a == mode || (c.a == 0 && mode == 1)) applyLiveProgram();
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
        case C_VOL: vol = clampf(c.x, 0, 1.5f); break;
        case C_SEED: seedParty(); break;
        case C_SPACE: space = clampf(c.x, 0, 1); break;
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
    live.v.control(ctx, n);
    for (auto& L : layers) if (L.used) L.perf.v.control(ctx, n);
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
    for (auto& d : drums) {
      if (!d.active) continue;
      for (int i = 0; i < n && d.active; ++i) drumBus[i] += d.tick(ctx.sample);
    }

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
      float o = softclip(mix * 1.1f) * vol;
      out[i] = o;
      // meters
      level += (o * o - level) * 0.0008f;
      if ((i & 1) == 0) {
        for (int b = 0; b < 8; ++b) {
          float v = fabsf(bands[b].bp(o));
          bandEnv[b] = v > bandEnv[b] ? v : bandEnv[b] * 0.9993f;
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
void Engine::setMasterVolume(float v) { PUSH(C_VOL, 0, 0, 0, v, 0, nullptr); }
void Engine::seedPartyLoop() { PUSH(C_SEED, 0, 0, 0, 0, 0, nullptr); }
void Engine::setSpace(float s) { PUSH(C_SPACE, 0, 0, 0, s, 0, nullptr); }
const int16_t* Engine::defaultSample(int& samples, int& sampleRate) const {
  samples = impl_->defLen; sampleRate = kDefaultSampleRate;
  return impl_->defSample;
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
  m.loopPlay = I.loopPlay && layers > 0;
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
