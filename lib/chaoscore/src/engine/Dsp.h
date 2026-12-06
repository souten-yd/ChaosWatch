// ChaosWatch - small DSP building blocks (header-only, float, no allocations).
#pragma once
#include <math.h>
#include <stdint.h>

namespace cw {
namespace dsp {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float mtof(float n) { return 440.f * exp2f((n - 69.f) * (1.f / 12.f)); }

// Rational tanh approximation, good to |x| ~ 3, hard-limited beyond.
inline float softclip(float x) {
  if (x > 3.f) return 1.f;
  if (x < -3.f) return -1.f;
  float x2 = x * x;
  return x * (27.f + x2) / (27.f + 9.f * x2);
}

struct Rng {
  uint32_t s = 0x9E3779B9u;
  inline uint32_t u32() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  inline float bi() { return (float)(int32_t)u32() * (1.f / 2147483648.f); }  // -1..1
  inline float uni() { return (u32() >> 8) * (1.f / 16777216.f); }            // 0..1
};

// 1024-point sine table shared by all oscillators.
constexpr int kSinSize = 1024;
extern float gSin[kSinSize + 1];
void initTables();
// x - floor(x) without the libm floorf call: on the ESP32-S3 (no FPU floor / divide) floorf is a software routine of tens of cycles
// and every oscillator sample used to call it once or more (GRID: ~10 voices x 128 samples x 3 sines per block). The truncation is
// exact for |x| < 2^31 cycles (phases are wrapped long before that) and gives the same value as x - floorf(x).
inline float fracf(float x) {
  float f = x - (float)(int)x;
  return f < 0.f ? f + 1.f : f;
}
inline float sinLookup(float phase01) {  // phase in cycles (any real)
  phase01 = fracf(phase01);
  float f = phase01 * kSinSize;
  int i = (int)f;
  float fr = f - i;
  return gSin[i] + (gSin[i + 1] - gSin[i]) * fr;
}

// PolyBLEP residual for band-limited saw/square.
inline float polyblep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
  if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
  return 0.f;
}

// Zavalishin TPT state-variable filter. Set coefficients at control rate.
struct Svf {
  float ic1 = 0, ic2 = 0;
  float a1 = 1, a2 = 0, a3 = 0, k = 1.4f;
  void set(float fc, float q, float sr) {
    fc = clampf(fc, 20.f, sr * 0.45f);
    float g = tanf(kPi * fc / sr);
    k = 1.f / clampf(q, 0.5f, 25.f);
    a1 = 1.f / (1.f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
  }
  inline void tick(float v0, float& lp, float& bp, float& hp) {
    float v3 = v0 - ic2;
    float v1 = a1 * ic1 + a2 * v3;
    float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.f * v1 - ic1;
    ic2 = 2.f * v2 - ic2;
    // No denormals: once a struck sound (BOOM / SYNTOM) has decayed, its input is exactly 0 and the state would sink into
    // subnormal floats and stay there. On some x86 CPUs every operation on those costs ~100x (CI: BOOM 18x, SYNTOM 27x).
    if (fabsf(ic1) < 1e-20f) ic1 = 0.f;
    if (fabsf(ic2) < 1e-20f) ic2 = 0.f;
    lp = v2; bp = v1; hp = v0 - k * v1 - v2;
  }
  inline float lp(float x) { float l, b, h; tick(x, l, b, h); return l; }
  inline float bp(float x) { float l, b, h; tick(x, l, b, h); return b; }
  inline float hp(float x) { float l, b, h; tick(x, l, b, h); return h; }
  void reset() { ic1 = ic2 = 0; }
};

// One-pole smoother.
struct Smooth {
  float v = 0;
  inline float step(float target, float coef) { v += (target - v) * coef; return v; }
};

// Per-sample coefficient for an exponential segment of `seconds`.
inline float expCoef(float seconds, float sr) {
  if (seconds <= 0.0001f) return 1.f;
  return 1.f - expf(-1.f / (seconds * sr));
}

}  // namespace dsp
}  // namespace cw
