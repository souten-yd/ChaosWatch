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

// KT_MARIMBA / KT_KALIMBA: struck, they ring out whatever the finger does (KALIMBA / MARIMBA modes).
enum KeyTimbre : uint8_t { KT_EPIANO = 0, KT_GRAND, KT_ORGAN, KT_STAB, KT_BELL, KT_MARIMBA, KT_KALIMBA, KT_COUNT };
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
  float offEnv = 0.0006f;  // the voice ends when env falls below this
  int ctlAcc = 0;    // samples rendered since the last filter-coefficient update (STAB)

  // `ring` stretches the decay of the struck timbres (MARIMBA / KALIMBA: SUS button); the others ignore it.
  void on(int n, float v, int tb, uint32_t seq, float sr, float ring = 1.f) {
    using namespace dsp;
    active = true; held = true; sustained = false;
    note = n; timbre = (uint8_t)tb; age = seq; offTicks = 0; src = 0;
    vel = clampf(v, 0.05f, 1.f);
    f = mtof((float)n);
    env = 1.f; att = 0.f; t = 0; click = 1.f;
    for (float& p : ph) p = 0;
    lp.reset();
    offEnv = (tb == KT_STAB || tb == KT_BELL) ? 0.002f : 0.0006f;
    ctlAcc = 1 << 20;  // STAB: set the cutoff on the first chunk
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
      case KT_MARIMBA: {  // tuned wooden bar: partials 1 : 4 : 10, the upper ones die much faster, a soft mallet knock
        held = false;
        float T = (1.5f - 0.9f * lowHigh) * ring;
        dec = expf(-6.9f / (T * sr)); rel = dec;
        pe[1] = pe[2] = 1.f;
        pd[1] = expf(-6.9f / (T * 0.20f * sr)); pd[2] = expf(-6.9f / (T * 0.06f * sr));
        idx = 0.25f + 0.6f * vel;  // mallet hardness: more upper partials
        break;
      }
      case KT_KALIMBA: {  // clamped steel tine: 1 : 6.27 : 17.55 (the 2nd partial is the "plink" and dies in ~0.15 s), a detuned
                          // twin of the fundamental gives the slow metallic shimmer, a short thumb knock on the box
        held = false;
        float T = (2.3f - 1.2f * lowHigh) * ring;
        dec = expf(-6.9f / (T * sr)); rel = dec;
        pe[1] = pe[2] = 1.f;
        pd[1] = expf(-6.9f / (0.16f * ring * sr)); pd[2] = expf(-6.9f / (0.045f * sr));
        idx = 0.3f + 0.5f * vel;
        lp.set(1900.f, 0.8f, sr);
        break;
      }
      default: dec = 1.f; rel = 0.999f; break;
    }
  }

  void release() { held = false; }
  void hardStop() { active = false; held = false; env = 0; }

  // Control-rate update: filter sweeps. The STAB cutoff needs expf + tanf + a divide (software routines on the ESP32-S3), which used to run
  // every 32-sample chunk (4 to 5 times per block per voice). It now runs once per 128 samples (4 ms): the sweep has a 90 ms time constant,
  // so a 4 ms step is a change of under 5 % of the sweep between updates and not audible.
  void control(float sr, int n = 32) {
    if (!active) return;
    if (timbre == KT_STAB) {
      ctlAcc += n;
      if (ctlAcc < 128) return;
      ctlAcc = 0;
      float c = 500.f + 5200.f * vel * expf(-t * 11.f);
      lp.set(c, 1.1f, sr);
    }
  }

  // Add n samples into out[]; send[] receives the delay send.
  // One instantiation of run() per timbre: the timbre switch used to sit INSIDE the per-sample loop (an indirect jump per sample), and every
  // state variable was read and written through `this` because out[] / send[] could alias it. Now the state lives in locals for the chunk.
  // The arithmetic is unchanged (same operations in the same order), so the output is bit-identical.
  void render(float* out, float* send, int n, float sr) {
    using namespace dsp;
    if (!active) return;
    const float inv = 1.f / sr;
    const float dt = f * inv;
    const float trem = timbre == KT_ORGAN ? 1.f + 0.06f * sinLookup(t * 6.1f) : 1.f;  // tiny rotary tremolo, once per chunk (<= 1 ms steps)
    const float velGain = 0.45f + 0.55f * vel;
    switch (timbre) {
      case KT_EPIANO: run<KT_EPIANO>(out, send, n, inv, dt, trem, velGain); break;
      case KT_GRAND: run<KT_GRAND>(out, send, n, inv, dt, trem, velGain); break;
      case KT_ORGAN: run<KT_ORGAN>(out, send, n, inv, dt, trem, velGain); break;
      case KT_STAB: run<KT_STAB>(out, send, n, inv, dt, trem, velGain); break;
      case KT_BELL: run<KT_BELL>(out, send, n, inv, dt, trem, velGain); break;
      case KT_MARIMBA: run<KT_MARIMBA>(out, send, n, inv, dt, trem, velGain); break;
      case KT_KALIMBA: run<KT_KALIMBA>(out, send, n, inv, dt, trem, velGain); break;
      default: run<KT_COUNT>(out, send, n, inv, dt, trem, velGain); break;
    }
    // Ring-out: STAB / BELL (the GRID voices) stop at env 0.002 (-54 dB of a voice that tops out at 0.3: about -64 dBFS, far below the
    // drums / bass playing under it); the PIANO timbres keep 0.0006 so a lone piano note still rings out as before.
    if (env < offEnv) active = false;
    if (timbre == KT_GRAND) {  // note has rung out
      float m = 0;
      for (int k = 0; k < 6; ++k) m += pe[k];
      if (m < 0.002f) active = false;
    }
  }

 private:
  template <int TB>
  inline void run(float* __restrict out, float* __restrict send, int n, float inv, float dt, float trem, float velGain) {
    using namespace dsp;
    constexpr int nph = TB == KT_GRAND ? 6 : (TB == KT_ORGAN ? 1 : (TB == KT_COUNT ? 0 : (TB == KT_KALIMBA ? 4 : 3)));
    float lenv = env, latt = att, lclick = click, lt = t, lidx = idx;
    float lph[6];
    for (int k = 0; k < 6; ++k) lph[k] = ph[k];
    const bool sus = held || sustained;
    const float ldec = dec, lrel = rel, lidxDec = idxDec;
    for (int i = 0; i < n; ++i) {
      // amp attack ramp (just enough to avoid a click); once it is exactly 1.0 the update would be a no-op
      if (latt < 1.f) latt += (1.f - latt) * 0.25f;  // 0.12 ms time constant: the key sounds on its first samples
      float s = 0, g = 0;
      if constexpr (TB == KT_EPIANO) {  // DX-ish tine: ratio 1 FM + a short bright "bell" partial
        float m = sinLookup(lph[1]);
        s = sinLookup(lph[0] + lidx * m * 0.16f);
        s += 0.22f * vel * sinLookup(lph[2]) * lclick;  // tine "ping"
        lph[0] += dt; lph[1] += dt; lph[2] += dt * 14.f;
        lidx *= lidxDec;
        lenv *= sus ? ldec : lrel;
        g = 0.30f;
      } else if constexpr (TB == KT_GRAND) {
        static const float amp[6] = {1.f, 0.62f, 0.42f, 0.27f, 0.17f, 0.10f};
        float bright = 0.55f + 0.45f * vel;
        s = 0;
        for (int k = 0; k < 6; ++k) {
          float stretch = 1.f + 0.00022f * (float)((k + 1) * (k + 1));
          s += sinLookup(lph[k]) * amp[k] * pe[k] * (k ? bright : 1.f);
          lph[k] += dt * (float)(k + 1) * stretch;
          pe[k] *= pd[k];
        }
        s += rng.bi() * 0.35f * vel * lclick * lclick;  // felt hammer thump
        lenv *= sus ? 1.f : lrel;
        g = 0.22f;
      } else if constexpr (TB == KT_ORGAN) {
        // 6 drawbars (16' 8' 4' 2-2/3' 2' 1-3/5' as 0.5 1 2 3 4 6 x f), all phase locked: only the 0.5 x phase is
        // accumulated and the other five sines come from angle identities (2 table reads instead of 6).
        float a = lph[0];
        float sh = sinLookup(a), ch = sinLookup(a + 0.25f);
        float s1 = 2.f * sh * ch, c1 = 1.f - 2.f * sh * sh;                  // sin / cos of the fundamental
        float s2 = 2.f * s1 * c1, c2 = 1.f - 2.f * s1 * s1;                  // 2 x
        float s3 = s1 * (3.f - 4.f * s1 * s1), c3 = c1 * (4.f * c1 * c1 - 3.f);  // 3 x
        float s4 = 2.f * s2 * c2, s6 = 2.f * s3 * c3;
        s = 0.40f * sh + 0.90f * s1 + 0.55f * s2 + 0.35f * s3 + 0.25f * s4 + 0.14f * s6;
        lph[0] += dt * 0.5f;
        s *= trem;
        if (lclick > 0.02f) s += rng.bi() * 0.18f * lclick * lclick;
        lenv *= sus ? 1.f : lrel;
        g = 0.15f;
      } else if constexpr (TB == KT_STAB) {
        float a = 0;
        for (int k = 0; k < 3; ++k) {
          float d = dt * (1.f + (k - 1) * 0.0065f);
          float p = lph[k];
          a += 2.f * p - 1.f - polyblep(p, d);
          lph[k] += d; if (lph[k] >= 1.f) lph[k] -= 1.f;
        }
        s = lp.lp(a * 0.42f);
        lenv *= sus ? ldec : lrel;
        g = 0.30f;
      } else if constexpr (TB == KT_BELL) {
        float m = sinLookup(lph[1]);
        s = sinLookup(lph[0] + lidx * m * 0.16f) + 0.35f * sinLookup(lph[2]);
        lph[0] += dt; lph[1] += dt * 3.5f; lph[2] += dt * 2.f;
        lidx *= lidxDec;
        lenv *= sus ? ldec : lrel;
        g = 0.26f;
      } else if constexpr (TB == KT_MARIMBA) {
        s = sinLookup(lph[0]);
        if (dt * 4.f < 0.45f) s += sinLookup(lph[1]) * 0.55f * lidx * pe[1];
        if (dt * 10.f < 0.45f) s += sinLookup(lph[2]) * 0.35f * lidx * pe[2];
        lph[0] += dt; lph[1] += dt * 4.f; lph[2] += dt * 10.f;
        pe[1] *= pd[1]; pe[2] *= pd[2];
        if (lclick > 0.02f) s += rng.bi() * 0.22f * vel * lclick * lclick * lclick;  // mallet knock
        lenv *= ldec;
        g = 0.50f;
      } else if constexpr (TB == KT_KALIMBA) {
        s = sinLookup(lph[0]) + 0.5f * sinLookup(lph[3]);
        if (dt * 6.27f < 0.45f) s += sinLookup(lph[1]) * 0.55f * lidx * pe[1];
        if (dt * 17.55f < 0.45f) s += sinLookup(lph[2]) * 0.30f * lidx * pe[2];
        lph[0] += dt; lph[3] += dt * 1.0035f; lph[1] += dt * 6.27f; lph[2] += dt * 17.55f;
        pe[1] *= pd[1]; pe[2] *= pd[2];
        if (lclick > 0.02f) s += lp.lp(rng.bi()) * 0.9f * vel * lclick * lclick * lclick;  // thumb knock
        lenv *= ldec;
        g = 0.42f;
      }
      for (int k = 0; k < nph; ++k) { float& p = lph[k]; if (p >= 1.f) p -= (float)(int)p; }
      // click is only read by EPIANO / GRAND / ORGAN: decaying it for the others only fed the denormal range after ~1 s
      if constexpr (TB == KT_EPIANO || TB == KT_GRAND || TB == KT_ORGAN || TB == KT_MARIMBA || TB == KT_KALIMBA) lclick *= 0.9975f;
      lt += inv;
      float o = s * lenv * latt * g * velGain;
      out[i] += o;
      send[i] += o * 0.18f;
    }
    env = lenv; att = latt; click = lclick; t = lt; idx = lidx;
    for (int k = 0; k < 6; ++k) ph[k] = lph[k];
  }

 public:
};

// ----------------------------------------------------------------------------------------
// Guitar
// ----------------------------------------------------------------------------------------
constexpr int kNumStrings = 6;
constexpr int kStringBuf = 512;                       // delay-line floats per string (covers E2 @ 32 kHz)
constexpr int kNumHarpStrings = 12;                    // HARP mode
constexpr float kHarpT60 = 3.6f, kHarpT60Sus = 9.f;   // free decay of a harp string (-60 dB, s)
constexpr int kGtrOpen[kNumStrings] = {40, 45, 50, 55, 59, 64};  // E2 A2 D3 G3 B3 E4

enum GtrTone : uint8_t { GT_STEEL = 0, GT_NYLON, GT_ELEC, GT_COUNT };

struct GtrString {
  float* buf = nullptr;  // kStringBuf floats (owned by the engine)
  int N = 100, pos = 0;
  float a = 0, apx = 0, apy = 0, prevx = 0;
  float g = 0.99f;       // per-trip loop gain
  float level = 0;       // peak follower (for going idle)
  float lvDecay = 0.99985f;  // per-sample decay of the follower (the harp stretches it: its strings ring for seconds)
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

  // HARP string: the same Karplus-Strong loop, a brighter and softer pluck (noise low-passed less, plucked a quarter of the way
  // along the string) and a long free decay (t60 seconds at the fundamental; the loop filter still lets the highs die first).
  void exciteHarp(int note, float vel, float t60, float sr) {
    using namespace dsp;
    midi = note;
    float fr = mtof((float)note);
    float D = sr / fr - 0.5f;
    int n = (int)D - 1;
    if (n < 6) n = 6;
    if (n > kStringBuf - 1) n = kStringBuf - 1;
    N = n;
    float frac = clampf(D - (float)n, 0.2f, 2.f);
    a = (1.f - frac) / (1.f + frac);
    apx = apy = prevx = 0; pos = 0;
    g = expf(-6.9f / (t60 * fr));
    lvDecay = expf(-7.8f / (1.3f * t60 * sr));  // follower reaches the 0.0004 idle threshold after ~1.3 x t60
    float k = 0.80f * (0.6f + 0.4f * vel);
    float norm = sqrtf((2.f - k) / k) * 0.55f * (0.35f + 0.65f * vel);
    float e = 0;
    for (int i = 0; i < n; ++i) { e += (rng.bi() - e) * k; buf[i] = e * norm; }
    int pp = (int)(n * 0.24f);
    if (pp > 0) for (int i = n - 1; i >= pp; --i) buf[i] -= 0.8f * buf[i - pp];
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
      lv = ax > lv ? ax : lv * lvDecay;
    }
    level = lv;
    if (lv < 0.0004f) active = false;
  }
};

}  // namespace cw
