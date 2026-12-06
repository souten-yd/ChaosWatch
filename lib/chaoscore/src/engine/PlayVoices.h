// ChaosWatch - voices for the PIANO / GUITAR / GRID modes (header-only, float, no allocations
// except the guitar delay lines which the engine hands in).
//
//  * KeyVoice   : polyphonic keyboard voice, 5 timbres (EPIANO, GRAND, ORGAN for PIANO mode;
//                 STAB and BELL are used by the GRID chord / melody tracks).
//  * GtrString  : one Karplus-Strong string (fractional-delay all-pass tuning, damped loop,
//                 palm-mute / dead-mute / damp), 6 of them make the GUITAR.
// Everything is synthesized from oscillators and noise - no samples.
#pragma once
#include <math.h>
#include <stdint.h>

#include "engine/Dsp.h"

namespace cw {

enum KeyTimbre : uint8_t { KT_EPIANO = 0, KT_GRAND, KT_ORGAN, KT_STAB, KT_BELL, KT_COUNT };
constexpr int kNumPianoTimbres = 3;  // the ones yellow-tap cycles through in PIANO mode
constexpr int kNumKeyVoices = 10;

struct KeyVoice {
  bool active = false, held = false, sustained = false;
  int note = -1;
  uint8_t timbre = KT_EPIANO;
  uint32_t age = 0;
  uint8_t src = 0;   // 0 = played live (PIANO), 1.. = GRID track + 1
  int offTicks = 0;  // GRID: engine ticks until the note is released (0 = not scheduled)
  float vel = 0, f = 440.f;
  float env = 0, att = 0, dec = 1.f, rel = 0.9995f;
  float t = 0, idx = 0, idxDec = 1.f;
  float ph[6] = {};
  float pe[6] = {};  // GRAND: per-partial envelope
  float pd[6] = {};  // GRAND: per-partial decay
  float click = 0;   // hammer / key click noise envelope
  dsp::Svf lp;
  dsp::Rng rng;
  float cutoff = 2000.f;

  void on(int n, float v, int tb, uint32_t seq, float sr) {
    using namespace dsp;
    active = true; held = true; sustained = false;
    note = n; timbre = (uint8_t)tb; age = seq; offTicks = 0; src = 0;
    vel = clampf(v, 0.05f, 1.f);
    f = mtof((float)n);
    env = 1.f; att = 0.f; t = 0; click = 1.f;
    for (float& p : ph) p = 0;
    lp.reset();
    rng.s ^= (uint32_t)n * 2654435761u + seq;
    float lowHigh = clampf((n - 36) / 60.f, 0.f, 1.f);  // 0 = low note, 1 = high
    switch (tb) {
      case KT_EPIANO: {  // DX-ish tine: ratio 1 FM + a short bright "bell" partial
        float T = 3.2f - 1.8f * lowHigh;  // -60 dB time
        dec = expf(-6.9f / (T * sr));
        rel = expf(-6.9f / (0.35f * sr));
        idx = (0.6f + 1.6f * vel) * (1.f - 0.4f * lowHigh);
        idxDec = expf(-1.f / (0.45f * sr));
        break;
      }
      case KT_GRAND: {  // additive, slightly inharmonic, higher partials die faster
        float T = 4.5f - 3.0f * lowHigh;
        rel = expf(-6.9f / (0.25f * sr));
        for (int k = 0; k < 6; ++k) {
          pe[k] = 1.f;
          float Tk = T / (1.f + 0.9f * k);
          pd[k] = expf(-6.9f / (Tk * sr));
        }
        dec = 1.f;
        break;
      }
      case KT_ORGAN: dec = 1.f; rel = expf(-6.9f / (0.07f * sr)); break;
      case KT_STAB: dec = expf(-6.9f / (0.55f * sr)); rel = expf(-6.9f / (0.12f * sr)); break;
      case KT_BELL: {
        dec = expf(-6.9f / (1.1f * sr)); rel = expf(-6.9f / (0.5f * sr));
        idx = 2.2f * vel + 0.4f; idxDec = expf(-1.f / (0.28f * sr));
        break;
      }
      default: dec = 1.f; rel = 0.999f; break;
    }
  }

  void release() { held = false; }
  void hardStop() { active = false; held = false; env = 0; }

  // Control-rate update (once per chunk): filter sweeps.
  void control(float sr) {
    if (!active) return;
    if (timbre == KT_STAB) {
      float c = 500.f + 5200.f * vel * expf(-t * 11.f);
      lp.set(c, 1.1f, sr);
    }
  }

  // Add n samples into out[]; send[] receives the delay send.
  void render(float* out, float* send, int n, float sr) {
    using namespace dsp;
    if (!active) return;
    const float inv = 1.f / sr;
    const float dt = f * inv;
    const float trem = 1.f + 0.06f * sinLookup(t * 6.1f);  // tiny rotary tremolo, once per chunk (<= 1 ms steps)
    for (int i = 0; i < n; ++i) {
      // amp attack ramp (just enough to avoid a click)
      att += (1.f - att) * 0.25f;  // 0.12 ms time constant: the key sounds on its first samples
      float s = 0, g = 0;
      switch (timbre) {
        case KT_EPIANO: {
          float m = sinLookup(ph[1]);
          s = sinLookup(ph[0] + idx * m * 0.16f);
          s += 0.22f * vel * sinLookup(ph[2]) * click;  // tine "ping"
          ph[0] += dt; ph[1] += dt; ph[2] += dt * 14.f;
          idx *= idxDec;
          env *= held || sustained ? dec : rel;
          g = 0.30f;
          break;
        }
        case KT_GRAND: {
          static const float amp[6] = {1.f, 0.62f, 0.42f, 0.27f, 0.17f, 0.10f};
          float bright = 0.55f + 0.45f * vel;
          s = 0;
          for (int k = 0; k < 6; ++k) {
            float stretch = 1.f + 0.00022f * (float)((k + 1) * (k + 1));
            s += sinLookup(ph[k]) * amp[k] * pe[k] * (k ? bright : 1.f);
            ph[k] += dt * (float)(k + 1) * stretch;
            pe[k] *= pd[k];
          }
          s += rng.bi() * 0.35f * vel * click * click;  // felt hammer thump
          env *= held || sustained ? 1.f : rel;
          g = 0.22f;
          break;
        }
        case KT_ORGAN: {
          // 6 drawbars (16' 8' 4' 2-2/3' 2' 1-3/5' as 0.5 1 2 3 4 6 x f), all phase locked: only the 0.5 x phase is
          // accumulated and the other five sines come from angle identities (2 table reads instead of 6).
          float a = ph[0];
          float sh = sinLookup(a), ch = sinLookup(a + 0.25f);
          float s1 = 2.f * sh * ch, c1 = 1.f - 2.f * sh * sh;                  // sin / cos of the fundamental
          float s2 = 2.f * s1 * c1, c2 = 1.f - 2.f * s1 * s1;                  // 2 x
          float s3 = s1 * (3.f - 4.f * s1 * s1), c3 = c1 * (4.f * c1 * c1 - 3.f);  // 3 x
          float s4 = 2.f * s2 * c2, s6 = 2.f * s3 * c3;
          s = 0.40f * sh + 0.90f * s1 + 0.55f * s2 + 0.35f * s3 + 0.25f * s4 + 0.14f * s6;
          ph[0] += dt * 0.5f;
          s *= trem;
          if (click > 0.02f) s += rng.bi() * 0.18f * click * click;
          env *= held || sustained ? 1.f : rel;
          g = 0.15f;
          break;
        }
        case KT_STAB: {
          float a = 0;
          for (int k = 0; k < 3; ++k) {
            float d = dt * (1.f + (k - 1) * 0.0065f);
            float p = ph[k];
            a += 2.f * p - 1.f - polyblep(p, d);
            ph[k] += d; if (ph[k] >= 1.f) ph[k] -= 1.f;
          }
          s = lp.lp(a * 0.42f);
          env *= held || sustained ? dec : rel;
          g = 0.30f;
          break;
        }
        case KT_BELL: {
          float m = sinLookup(ph[1]);
          s = sinLookup(ph[0] + idx * m * 0.16f) + 0.35f * sinLookup(ph[2]);
          ph[0] += dt; ph[1] += dt * 3.5f; ph[2] += dt * 2.f;
          idx *= idxDec;
          env *= held || sustained ? dec : rel;
          g = 0.26f;
          break;
        }
        default: break;
      }
      for (float& p : ph) { if (p >= 1.f) p -= floorf(p); }
      click *= 0.9975f;
      t += inv;
      float o = s * env * att * g * (0.45f + 0.55f * vel);
      out[i] += o;
      send[i] += o * 0.18f;
    }
    if (env < 0.0006f) active = false;
    if (timbre == KT_GRAND) {  // note has rung out
      float m = 0;
      for (int k = 0; k < 6; ++k) m += pe[k];
      if (m < 0.002f) active = false;
    }
  }
};

// ----------------------------------------------------------------------------------------
// Guitar
// ----------------------------------------------------------------------------------------
constexpr int kNumStrings = 6;
constexpr int kStringBuf = 512;                       // delay-line floats per string (covers E2 @ 32 kHz)
constexpr int kGtrOpen[kNumStrings] = {40, 45, 50, 55, 59, 64};  // E2 A2 D3 G3 B3 E4

enum GtrTone : uint8_t { GT_STEEL = 0, GT_NYLON, GT_ELEC, GT_COUNT };

struct GtrString {
  float* buf = nullptr;  // kStringBuf floats (owned by the engine)
  int N = 100, pos = 0;
  float a = 0, apx = 0, apy = 0, prevx = 0;
  float g = 0.99f;       // per-trip loop gain
  float level = 0;       // peak follower (for going idle)
  bool active = false;
  int midi = 40;
  // pluck scheduled `wait` samples from now
  int wait = 0;
  int pMidi = 40;
  float pVel = 0.8f;
  uint8_t pFlags = 0;    // bit0 palm mute, bit1 dead (percussive) mute
  uint8_t pTone = 0;
  bool pending = false;
  dsp::Rng rng;

  static float t60(int tone, bool pm, bool dead) {
    if (dead) return 0.05f;
    if (pm) return 0.28f;
    return tone == GT_NYLON ? 1.7f : (tone == GT_ELEC ? 3.6f : 2.6f);
  }

  void excite(int note, float vel, int tone, bool pm, bool dead, float sr) {
    using namespace dsp;
    midi = note;
    float fr = mtof((float)note);
    float D = sr / fr - 0.5f;  // minus the half sample of the loop average
    int n = (int)D - 1;
    if (n < 6) n = 6;
    if (n > kStringBuf - 1) n = kStringBuf - 1;
    N = n;
    float frac = D - (float)n;
    frac = clampf(frac, 0.2f, 2.f);
    a = (1.f - frac) / (1.f + frac);
    apx = apy = prevx = 0; pos = 0;
    // loop gain from the wanted -60 dB time
    float T = t60(tone, pm, dead);
    g = expf(-6.9f / (T * fr));
    // excitation: noise burst, low-passed by tone / force; pick-position comb
    float k = tone == GT_NYLON ? 0.20f : (tone == GT_ELEC ? 0.45f : 0.6f);
    k *= 0.55f + 0.45f * vel;
    if (pm) k *= 0.6f;
    if (dead) k = 0.95f;
    float norm = sqrtf((2.f - k) / k) * 0.62f * (0.35f + 0.65f * vel);
    float e = 0;
    for (int i = 0; i < n; ++i) { e += (rng.bi() - e) * k; buf[i] = e * norm; }
    int pp = (int)(n * 0.16f);
    if (pp > 0 && !dead) for (int i = n - 1; i >= pp; --i) buf[i] -= 0.85f * buf[i - pp];
    float mean = 0;
    for (int i = 0; i < n; ++i) mean += buf[i];
    mean /= (float)n;
    for (int i = 0; i < n; ++i) buf[i] -= mean;
    active = true; level = 1.f;
  }

  void damp() {  // finger laid on the string: -60 dB in 60 ms
    g = expf(-6.9f / (0.06f * dsp::mtof((float)midi)));
  }

  // Add n samples into out[].
  void render(float* out, int n) {
    if (!active) return;
    float lv = level;
    for (int i = 0; i < n; ++i) {
      float x = buf[pos];
      float lp = 0.5f * (x + prevx);
      prevx = x;
      float y = a * (lp - apy) + apx;
      apx = lp; apy = y;
      buf[pos] = y * g;
      if (++pos >= N) pos = 0;
      out[i] += x;
      float ax = x < 0 ? -x : x;
      lv = ax > lv ? ax : lv * 0.99985f;
    }
    level = lv;
    if (lv < 0.0004f) active = false;
  }
};

}  // namespace cw
