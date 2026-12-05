// ChaosWatch - built-in default sample generator (see DefaultSample.h).
#include "engine/DefaultSample.h"

#include <math.h>
#include <string.h>

#include "engine/Dsp.h"

namespace cw {

using namespace dsp;

namespace {

constexpr float kSr = (float)kDefaultSampleRate;
constexpr int N = kDefaultSampleSlice;

inline float saw(float ph) { return 2.f * (ph - floorf(ph)) - 1.f; }
inline float semis(float s) { return exp2f(s * (1.f / 12.f)); }

// Vocal-ish chop: a glottal-style saw through two formant band-passes.
// f0 glides from f0a to f0b; the formants glide (f1a,f2a) -> (f1b,f2b).
void vocal(float* o, float f0a, float f0b, float f1a, float f1b, float f2a, float f2b, float vib, float decay) {
  Svf a, b;
  float ph = 0;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    float f0 = lerpf(f0a, f0b, t) * (1.f + vib * sinf(kTwoPi * 6.f * i / kSr));
    ph += f0 / kSr;
    float src = saw(ph) + 0.25f * saw(ph * 1.007f);
    if ((i & 15) == 0) {
      a.set(lerpf(f1a, f1b, t), 5.f, kSr);
      b.set(lerpf(f2a, f2b, t), 6.f, kSr);
    }
    float env = (t < 0.04f ? t / 0.04f : 1.f) * expf(-t * decay);
    o[i] = (a.bp(src) * 1.4f + b.bp(src) * 0.9f) * env;
  }
}

// Detuned-saw chord stab with a falling low-pass.
void stab(float* o, const float* notes, int nn, float rootHz, float decay) {
  Svf f;
  float ph[8][3] = {};
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    float s = 0;
    for (int k = 0; k < nn; ++k) {
      float fr = rootHz * semis(notes[k]);
      for (int d = 0; d < 3; ++d) {
        ph[k][d] += fr * (1.f + (d - 1) * 0.006f) / kSr;
        s += saw(ph[k][d]);
      }
    }
    if ((i & 15) == 0) f.set(700.f + 4200.f * expf(-t * 14.f), 1.2f, kSr);
    float env = (t < 0.01f ? t / 0.01f : 1.f) * expf(-t * decay);
    o[i] = f.lp(s * (1.f / (nn * 3.f))) * env;
  }
}

// Brass hit: saw stack, filter that opens then closes, optional pitch fall.
void brass(float* o, float hz, float fall, float decay) {
  Svf f;
  float ph[3] = {};
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    float fr = hz * powf(2.f, -fall * t * t);
    float s = 0;
    for (int d = 0; d < 3; ++d) { ph[d] += fr * (1.f + (d - 1) * 0.004f) / kSr; s += saw(ph[d]); }
    float open = t < 0.12f ? t / 0.12f : expf(-(t - 0.12f) * 3.f);
    if ((i & 15) == 0) f.set(fr * (1.5f + 5.f * open), 1.4f, kSr);
    float env = (t < 0.06f ? t / 0.06f : 1.f) * expf(-t * decay);
    o[i] = f.lp(s * 0.33f) * env;
  }
}

void zap(float* o) {
  float ph = 0;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    ph += (3800.f * expf(-t * 6.f) + 160.f) / kSr;
    o[i] = (0.6f * sinf(kTwoPi * ph) + 0.4f * saw(ph)) * (1.f - t) * (t < 0.01f ? t / 0.01f : 1.f);
  }
}

void riser(float* o) {
  Svf f;
  Rng r;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    if ((i & 15) == 0) f.set(300.f + 5200.f * t * t, 3.f, kSr);
    o[i] = f.bp(r.bi()) * (0.3f + 0.7f * t) * (t > 0.92f ? (1.f - t) / 0.08f : 1.f);
  }
}

void bell(float* o) {
  float ph = 0, ph2 = 0, ph3 = 0;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    float e = expf(-t * 5.f);
    ph += 1174.66f / kSr;                            // D6
    ph2 += 1174.66f * 3.5f / kSr;
    ph3 += 1760.f / kSr;                             // A6
    o[i] = (sinf(kTwoPi * ph + 2.2f * e * sinf(kTwoPi * ph2)) + 0.5f * sinf(kTwoPi * ph3)) * e * (t < 0.004f ? t / 0.004f : 1.f);
  }
}

// Crowd cheer: band-passed noise with a ragged, rising amplitude.
void cheer(float* o) {
  Svf f, g;
  Rng r;
  float m = 0;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    if ((i & 15) == 0) { f.set(1400.f + 600.f * t, 1.2f, kSr); g.set(3200.f, 1.5f, kSr); }
    float n = r.bi();
    m += (r.uni() - m) * 0.002f;
    float env = (t < 0.15f ? t / 0.15f : 1.f) * (t > 0.8f ? (1.f - t) / 0.2f : 1.f);
    o[i] = (f.bp(n) + 0.5f * g.bp(n)) * (0.4f + 1.4f * m) * env;
  }
}

}  // namespace

void generateDefaultSample(int16_t* out) {
  static float buf[N];
  const float D3 = 146.83f, D4 = 293.66f;
  for (int s = 0; s < 16; ++s) {
    memset(buf, 0, sizeof buf);
    switch (s) {
      case 0: vocal(buf, D4 * 0.95f, D4 * 1.12f, 600, 750, 1900, 1200, 0.01f, 5.f); break;   // HEY
      case 1: vocal(buf, D4 * 1.12f, D4 * 0.8f, 450, 800, 2000, 1250, 0.012f, 4.f); break;    // YEAH
      case 2: vocal(buf, D4, D4, 320, 350, 800, 760, 0.02f, 1.5f); break;                     // OOH
      case 3: vocal(buf, D4 * 1.5f, D4 * 1.5f, 800, 780, 1200, 1150, 0.018f, 2.f); break;     // AH (A4)
      case 4: { static const float n[] = {0, 3, 7, 10}; stab(buf, n, 4, D3 * 2.f, 7.f); break; }    // Dm7
      case 5: { static const float n[] = {-7, -3, 0}; stab(buf, n, 3, D3 * 2.f, 7.f); break; }       // G
      case 6: { static const float n[] = {-5, -2, 2, 5}; stab(buf, n, 4, D3 * 2.f, 7.f); break; }    // Am7
      case 7: { static const float n[] = {-2, 2, 5, 12}; stab(buf, n, 4, D3 * 2.f, 7.f); break; }    // C add9
      case 8: brass(buf, D3 * 2.f, 0.f, 3.f); break;
      case 9: brass(buf, D3 * 3.f, 0.f, 3.f); break;
      case 10: brass(buf, D3 * 2.378f, 0.f, 5.f); break;
      case 11: brass(buf, D3 * 4.f, 1.f, 2.f); break;
      case 12: zap(buf); break;
      case 13: riser(buf); break;
      case 14: bell(buf); break;
      case 15: cheer(buf); break;
    }
    // normalize each slice to a similar peak, short fades at both ends
    float pk = 1e-6f;
    for (int i = 0; i < N; ++i) { float a = fabsf(buf[i]); if (a > pk) pk = a; }
    float g = 0.85f / pk;
    for (int i = 0; i < N; ++i) {
      float fade = 1.f;
      if (i < 32) fade = i / 32.f;
      else if (N - i < 96) fade = (N - i) / 96.f;
      out[s * N + i] = (int16_t)(clampf(buf[i] * g * fade, -1.f, 1.f) * 30000.f);
    }
  }
}

}  // namespace cw
