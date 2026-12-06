// ChaosWatch - additive synthesis parts for the sample sets (see SampleParts.h).
#include "engine/SampleParts.h"

#include <math.h>
#include <string.h>

#include <algorithm>

namespace cw {
namespace smp {

using namespace dsp;

namespace {
constexpr float kSr = kRate;
constexpr int N = kSliceN;
inline float saw(float ph) { return 2.f * (ph - floorf(ph)) - 1.f; }
inline float sqr(float ph, float duty = 0.5f) { return (ph - floorf(ph)) < duty ? 1.f : -1.f; }
inline float semis(float s) { return exp2f(s * (1.f / 12.f)); }
inline float edecay(float seconds) { return expf(-1.f / (seconds * kSr)); }  // per-sample multiplier
inline float atk(int i, int n) { return i < n ? (float)i / n : 1.f; }
}  // namespace

// ---- original party-kit voices (bit-identical to the former DefaultSample.cpp) ----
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
    o[i] += (a.bp(src) * 1.4f + b.bp(src) * 0.9f) * env;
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
    o[i] += f.lp(s * (1.f / (nn * 3.f))) * env;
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
    o[i] += f.lp(s * 0.33f) * env;
  }
}

void zap(float* o) {
  float ph = 0;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    ph += (3800.f * expf(-t * 6.f) + 160.f) / kSr;
    o[i] += (0.6f * sinf(kTwoPi * ph) + 0.4f * saw(ph)) * (1.f - t) * (t < 0.01f ? t / 0.01f : 1.f);
  }
}

void riser(float* o) {
  Svf f;
  Rng r;
  for (int i = 0; i < N; ++i) {
    float t = (float)i / N;
    if ((i & 15) == 0) f.set(300.f + 5200.f * t * t, 3.f, kSr);
    o[i] += f.bp(r.bi()) * (0.3f + 0.7f * t) * (t > 0.92f ? (1.f - t) / 0.08f : 1.f);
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
    o[i] += (sinf(kTwoPi * ph + 2.2f * e * sinf(kTwoPi * ph2)) + 0.5f * sinf(kTwoPi * ph3)) * e * (t < 0.004f ? t / 0.004f : 1.f);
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
    o[i] += (f.bp(n) + 0.5f * g.bp(n)) * (0.4f + 1.4f * m) * env;
  }
}


// ---- percussion ----

void kick(float* o, int st, float f0, float f1, float pd, float decay, float drive, float clk, float amp) {
  int n = N - st;
  if (n <= 0) return;
  const float cp = edecay(pd), ce = edecay(decay), norm = 1.f / softclip(drive < 0.5f ? 0.5f : drive);
  float ep = 1.f, e = 1.f, ph = 0.f, ck = clk;
  Rng r;
  r.s = 0x1234567u + (uint32_t)st * 977u;
  for (int i = 0; i < n; ++i) {
    ph += (f1 + (f0 - f1) * ep) / kSr;
    ep *= cp;
    float s = softclip(sinLookup(ph) * drive) * norm;
    s += ck * r.bi();
    ck *= 0.985f;
    o[st + i] += amp * s * e * atk(i, 6);
    e *= ce;
  }
}

void snare(float* o, int st, float hz, float toneDecay, float noiseDecay, float hpHz, float amp) {
  int n = N - st;
  if (n <= 0) return;
  const float ct = edecay(toneDecay), cn = edecay(noiseDecay);
  float et = 1.f, en = 1.f, ph = 0.f;
  Rng r;
  r.s = 0x7654321u + (uint32_t)st * 131u;
  Svf f;
  f.set(hpHz, 0.8f, kSr);
  for (int i = 0; i < n; ++i) {
    ph += hz * (1.f + 0.35f * et) / kSr;
    float s = 0.55f * sinLookup(ph) * et + 0.9f * f.hp(r.bi()) * en;
    o[st + i] += amp * s * atk(i, 4);
    et *= ct;
    en *= cn;
  }
}

void clap(float* o, int st, float decay, float fc, float amp) {
  int n = N - st;
  if (n <= 0) return;
  Svf f;
  f.set(fc, 1.6f, kSr);
  Rng r;
  r.s = 0xABCDEF1u + (uint32_t)st * 31u;
  const float fast = edecay(0.004f), slow = edecay(decay);
  float e = 0.f, c = fast;
  for (int i = 0; i < n; ++i) {
    if (i == 0 || i == 140 || i == 290) { e = 1.f; c = fast; }
    if (i == 440) { e = 1.f; c = slow; }
    o[st + i] += amp * 1.5f * f.bp(r.bi()) * e * atk(i, 3);
    e *= c;
  }
}

namespace {
void metal(float* o, int st, float decay, float hpHz, float noiseMix, float baseHz, float amp, uint32_t seed) {
  static const float rat[6] = {1.f, 1.4471f, 1.617f, 1.9265f, 2.5028f, 2.6637f};
  int n = N - st;
  if (n <= 0) return;
  float ph[6] = {};
  Svf f;
  f.set(hpHz, 0.8f, kSr);
  Rng r;
  r.s = seed;
  const float ce = edecay(decay);
  float e = 1.f;
  for (int i = 0; i < n; ++i) {
    float s = 0;
    for (int k = 0; k < 6; ++k) { ph[k] += baseHz * rat[k] / kSr; s += sqr(ph[k]); }
    s = s * 0.25f + noiseMix * r.bi();
    o[st + i] += amp * f.hp(s) * e * atk(i, 3);
    e *= ce;
  }
}
}  // namespace

void hat(float* o, int st, float decay, float hpHz, float amp) { metal(o, st, decay, hpHz, 0.5f, 700.f, amp, 0x5151u + (uint32_t)st); }
void cymbal(float* o, int st, float decay, float amp) { metal(o, st, decay, 3200.f, 0.8f, 520.f, amp * 0.8f, 0x9191u + (uint32_t)st); }

void tom(float* o, int st, float f0, float f1, float decay, float amp) {
  kick(o, st, f0, f1, 0.03f, decay, 1.1f, 0.12f, amp);
}

void conga(float* o, int st, float hz, float decay, float slap, float amp) {
  int n = N - st;
  if (n <= 0) return;
  const float ce = edecay(decay), cp = edecay(0.02f), cs = edecay(0.004f);
  float e = 1.f, ep = 1.f, es = slap, ph = 0.f;
  Rng r;
  r.s = 0x3141u + (uint32_t)st * 17u;
  Svf f;
  f.set(2200.f, 1.5f, kSr);
  for (int i = 0; i < n; ++i) {
    ph += hz * (1.f + 0.16f * ep) / kSr;
    float s = sinLookup(ph) + 0.25f * sinLookup(ph * 2.31f);
    o[st + i] += amp * (s * e + es * f.bp(r.bi()) * 1.5f) * atk(i, 3);
    e *= ce; ep *= cp; es *= cs;
  }
}

void click(float* o, int st, float hz, float decay, float amp) {
  int n = N - st;
  if (n <= 0) return;
  const float ce = edecay(decay);
  float e = 1.f, p1 = 0.f, p2 = 0.f;
  Rng r;
  r.s = 0x2718u + (uint32_t)st;
  for (int i = 0; i < n; ++i) {
    p1 += hz / kSr;
    p2 += hz * 1.62f / kSr;
    o[st + i] += amp * (sinLookup(p1) + 0.6f * sinLookup(p2) + 0.15f * r.bi()) * e * atk(i, 2);
    e *= ce;
  }
}

void cowbell(float* o, int st, float hz, float decay, float amp) {
  int n = N - st;
  if (n <= 0) return;
  const float ce = edecay(decay), cf = edecay(decay * 0.25f);
  float e = 1.f, e2 = 1.f, p1 = 0.f, p2 = 0.f;
  Svf f;
  f.set(hz * 2.f, 2.5f, kSr);
  for (int i = 0; i < n; ++i) {
    p1 += hz / kSr;
    p2 += hz * 1.4815f / kSr;
    float s = f.bp(sqr(p1) + sqr(p2)) * 1.6f;
    o[st + i] += amp * s * (0.35f * e + 0.65f * e2) * atk(i, 3);
    e *= ce; e2 *= cf;
  }
}

void shaker(float* o, int st, float len, float attack, float fc, float amp) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 0) return;
  int na = std::max(1, std::min(n - 1, sec2n(attack)));
  Svf f;
  f.set(fc, 1.2f, kSr);
  Rng r;
  r.s = 0x6789u + (uint32_t)st * 13u;
  for (int i = 0; i < n; ++i) {
    float e = i < na ? (float)i / na : (float)(n - i) / (n - na);
    o[st + i] += amp * 1.6f * f.bp(r.bi()) * e * e;
  }
}

// ---- tonal ----

void tone(float* o, int st, float hz0, float hz1, float len, float attack, float decay, float amp, float vibHz, float vibDepth) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 0) return;
  const float ce = decay > 0.f ? edecay(decay) : 1.f;
  const int na = std::max(1, sec2n(attack)), nr = std::max(1, std::min(n, sec2n(0.008f)));
  float e = 1.f, ph = 0.f, vp = 0.f;
  for (int i = 0; i < n; ++i) {
    float t = (float)i / n;
    float hz = lerpf(hz0, hz1, t);
    if (vibDepth > 0.f) { vp += vibHz / kSr; hz *= 1.f + vibDepth * sinLookup(vp); }
    ph += hz / kSr;
    float rel = n - i < nr ? (float)(n - i) / nr : 1.f;
    o[st + i] += amp * sinLookup(ph) * e * atk(i, na) * rel;
    e *= ce;
  }
}

void pluck(float* o, int st, float hz, float decay, float bright, float amp) {
  static float buf[512];
  int n = N - st;
  if (n <= 0) return;
  int L = (int)(kSr / hz + 0.5f);
  L = L < 4 ? 4 : (L > 512 ? 512 : L);
  Rng r;
  r.s = 0xBEEF1u + (uint32_t)st * 7u + (uint32_t)L;
  float lp = 0.f;
  for (int i = 0; i < L; ++i) { lp += (r.bi() - lp) * bright; buf[i] = lp; }
  const float g = expf(-(float)L / (decay * kSr));
  int idx = 0;
  for (int i = 0; i < n; ++i) {
    int nx = idx + 1 == L ? 0 : idx + 1;
    float v = buf[idx];
    buf[idx] = 0.5f * (v + buf[nx]) * g;
    idx = nx;
    o[st + i] += amp * v * atk(i, 2);
  }
}

void fmTone(float* o, int st, float hz, float ratio, float index, float idxDecay, float decay, float amp, float attack) {
  int n = N - st;
  if (n <= 0) return;
  const float ce = edecay(decay), ci = edecay(idxDecay);
  const int na = std::max(1, sec2n(attack));
  float e = 1.f, ix = index / kTwoPi, pc = 0.f, pm = 0.f;
  for (int i = 0; i < n; ++i) {
    pc += hz / kSr;
    pm += hz * ratio / kSr;
    o[st + i] += amp * sinLookup(pc + ix * sinLookup(pm)) * e * atk(i, na);
    e *= ce; ix *= ci;
  }
}

void padChord(float* o, int st, const float* notes, int nn, float rootHz, float len, float attack, float release, float cutoff, float amp) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 0 || nn > 8) return;
  float ph[8][3] = {};
  float fr[8];
  for (int k = 0; k < nn; ++k) fr[k] = rootHz * semis(notes[k]);
  Svf f;
  f.set(cutoff, 0.9f, kSr);
  const int na = std::max(1, sec2n(attack)), nr = std::max(1, sec2n(release));
  const float sc = 1.f / (nn * 3.f);
  for (int i = 0; i < n; ++i) {
    float s = 0;
    for (int k = 0; k < nn; ++k)
      for (int d = 0; d < 3; ++d) { ph[k][d] += fr[k] * (1.f + (d - 1) * 0.008f) / kSr; s += saw(ph[k][d]); }
    float e = atk(i, na) * (n - i < nr ? (float)(n - i) / nr : 1.f);
    o[st + i] += amp * f.lp(s * sc) * e;
  }
}

void reese(float* o, int st, float hz, float len, float cutA, float cutB, float amp) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 0) return;
  float p1 = 0, p2 = 0, p3 = 0;
  Svf f;
  const int nr = sec2n(0.01f);
  for (int i = 0; i < n; ++i) {
    p1 += hz / kSr; p2 += hz * 1.012f / kSr; p3 += hz * 0.988f / kSr;
    if ((i & 15) == 0) f.set(lerpf(cutA, cutB, (float)i / n), 1.8f, kSr);
    float s = (saw(p1) + saw(p2) + saw(p3)) * 0.33f;
    o[st + i] += amp * f.lp(s) * atk(i, 24) * (n - i < nr ? (float)(n - i) / nr : 1.f);
  }
}

void modalBar(float* o, int st, float hz, float decay, const float* ratios, int nr, float amp) {
  int n = N - st;
  if (n <= 0 || nr > 8) return;
  float ph[8] = {}, e[8], c[8], a[8], fr[8];
  int m = 0;
  for (int k = 0; k < nr; ++k) {
    float f = hz * ratios[k];
    if (f > kSr * 0.45f) continue;
    fr[m] = f;
    a[m] = 1.f / (1.f + 0.7f * k);
    e[m] = 1.f;
    c[m] = edecay(decay / (1.f + 0.8f * k));
    ++m;
  }
  for (int i = 0; i < n; ++i) {
    float s = 0;
    for (int k = 0; k < m; ++k) { ph[k] += fr[k] / kSr; s += a[k] * sinLookup(ph[k]) * e[k]; e[k] *= c[k]; }
    o[st + i] += amp * s * atk(i, 3);
  }
}

void blip(float* o, int st, float hz0, float hz1, float len, float duty, int bits, float amp) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 0) return;
  float ph = 0;
  const int nr = std::max(1, std::min(n, sec2n(0.012f)));
  const float lv = bits > 0 ? (float)(1 << (bits - 1)) : 0.f;
  for (int i = 0; i < n; ++i) {
    ph += lerpf(hz0, hz1, (float)i / n) / kSr;
    float s;
    if (duty > 0.f) s = sqr(ph, duty);
    else { float q = ph - floorf(ph); s = 4.f * fabsf(q - 0.5f) - 1.f; }
    if (duty > 0.f && duty != 0.5f) s -= 2.f * duty - 1.f;  // no DC from narrow pulses
    if (lv > 0.f) s = floorf(s * lv + 0.5f) / lv;
    o[st + i] += amp * s * atk(i, 6) * (n - i < nr ? (float)(n - i) / nr : 1.f);
  }
}

void lfsrNoise(float* o, int st, float len, float rateHz, bool shortMode, float decay, float amp) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 0) return;
  uint32_t l = 0x7FFFu;
  float acc = 0, v = 1.f, e = 1.f;
  const float ce = decay > 0.f ? edecay(decay) : 1.f;
  for (int i = 0; i < n; ++i) {
    acc += rateHz / kSr;
    while (acc >= 1.f) {
      acc -= 1.f;
      uint32_t b = (l ^ (l >> 1)) & 1u;
      l = (l >> 1) | (b << 14);
      if (shortMode) l = (l & ~(1u << 6)) | (b << 6);
      v = (l & 1u) ? 1.f : -1.f;
    }
    o[st + i] += amp * v * e * atk(i, 4);
    e *= ce;
  }
}

// ---- noise / texture ----

void noiseSweep(float* o, int st, float len, float f0, float f1, float q, float peak, float amp) {
  int n = std::min(N - st, sec2n(len));
  if (n <= 1) return;
  Svf f;
  Rng r;
  r.s = 0x1357u + (uint32_t)st * 3u + (uint32_t)f0;
  const int pk = std::max(1, std::min(n - 1, (int)(peak * n)));
  for (int i = 0; i < n; ++i) {
    if ((i & 15) == 0) f.set(lerpf(f0, f1, (float)i / n), q, kSr);
    float e = i < pk ? (float)i / pk : (float)(n - i) / (n - pk);
    o[st + i] += amp * 1.5f * f.bp(r.bi()) * e;
  }
}

void dust(float* o, int st, float len, float perSec, float amp, uint32_t seed) {
  int n = std::min(N - st, sec2n(len));
  Rng r;
  r.s = 0xD057u * seed + 1u;
  const float p = perSec / kSr;
  for (int i = 0; i < n; ++i) {
    if (r.uni() < p) {
      float a = amp * r.bi();
      o[st + i] += a;
      if (i + 1 < n) o[st + i + 1] -= 0.5f * a;
    }
  }
}

// A short decaying DC step (a "pop"); returns to zero by itself.
void dcpop(float* o, int st, float len, float amp) {
  int n = std::min(N - st, sec2n(len));
  const float c = n > 0 ? expf(-5.f / n) : 0.f;
  float e = amp;
  for (int i = 0; i < n; ++i) { o[st + i] += e * atk(i, 2); e *= c; }
}

// ---- post processing ----

void echo(float* o, float delaySec, float fb) {
  int d = sec2n(delaySec);
  for (int i = d; i < N; ++i) o[i] += fb * o[i - d];
}

void crush(float* o, int bits, int hold) {
  const float lv = (float)(1 << (bits > 1 ? bits - 1 : 1));
  float v = 0;
  for (int i = 0; i < N; ++i) {
    if (hold < 2 || i % hold == 0) v = floorf(o[i] * lv + 0.5f) / lv;
    o[i] = v;
  }
}

void lowpass(float* o, float hz) {
  Svf f;
  f.set(hz, 0.7f, kSr);
  for (int i = 0; i < N; ++i) o[i] = f.lp(o[i]);
}

void highpass(float* o, float hz) {
  Svf f;
  f.set(hz, 0.7f, kSr);
  for (int i = 0; i < N; ++i) o[i] = f.hp(o[i]);
}

void reverse(float* o, int st, int len) {
  if (st < 0) st = 0;
  if (st + len > N) len = N - st;
  for (int a = st, b = st + len - 1; a < b; ++a, --b) { float t = o[a]; o[a] = o[b]; o[b] = t; }
}

void wow(float* o, float depth, float rateHz) {
  static float tmp[N];
  memcpy(tmp, o, sizeof tmp);
  const float D = depth * kSr / (kTwoPi * rateHz);
  for (int i = 0; i < N; ++i) {
    float p = clampf((float)i + D * sinLookup(rateHz * i / kSr), 0.f, (float)(N - 2));
    int k = (int)p;
    float fr = p - k;
    o[i] = tmp[k] + (tmp[k + 1] - tmp[k]) * fr;
  }
}

void gate(float* o, float a, float b) {
  int i0 = sec2n(a), i1 = std::min(N, sec2n(b)), rp = 32;
  for (int i = std::max(0, i0); i < i1; ++i) {
    float g = 0.f;
    if (i - i0 < rp) g = 1.f - (float)(i - i0) / rp;
    else if (i1 - i < rp && i1 < N) g = 1.f - (float)(i1 - i) / rp;
    o[i] *= g;
  }
}

void stutter(float* o, int seg, int len) {
  if (len < 8 || seg < 0 || seg + len > N) return;
  for (int i = seg + len; i < N; ++i) o[i] = o[seg + (i - seg) % len];
}

}  // namespace smp
}  // namespace cw
