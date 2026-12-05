// ChaosWatch - additive synthesis parts for the built-in sample sets (SamplePresets).
//
// Every part adds into o[] starting at sample `start` (times are in seconds, o is one
// 0.25 s slice of kSliceN samples). Everything is deterministic: noise comes from
// a fixed-seed Rng. Sine oscillators use dsp::sinLookup, so dsp::initTables() must
// have run. Nothing here allocates; a few parts use small static work buffers.
#pragma once
#include <stdint.h>

#include "engine/DefaultSample.h"
#include "engine/Dsp.h"

namespace cw {
namespace smp {

constexpr int kSliceN = kDefaultSampleSlice;       // 4000 samples @ 16 kHz
constexpr float kRate = (float)kDefaultSampleRate;

inline int sec2n(float s) { return (int)(s * kRate + 0.5f); }

// Inharmonic partial ratios for modalBar().
inline constexpr float kRatioMarimba[] = {1.f, 3.93f, 9.18f};
inline constexpr float kRatioVibes[] = {1.f, 4.0f, 10.f};
inline constexpr float kRatioBell[] = {1.f, 2.76f, 5.4f, 8.93f};
inline constexpr float kRatioKalimba[] = {1.f, 5.4f, 12.f};
inline constexpr float kRatioGamelan[] = {1.f, 2.32f, 3.97f, 5.9f};
inline constexpr float kRatioGong[] = {1.f, 1.47f, 2.09f, 2.56f, 3.47f};
inline constexpr float kRatioPot[] = {1.f, 1.58f, 2.4f};

// ---- the original party-kit voices (whole slice, overwrite-free: o must be zeroed) ----
void vocal(float* o, float f0a, float f0b, float f1a, float f1b, float f2a, float f2b, float vib, float decay);
void stab(float* o, const float* notes, int nn, float rootHz, float decay);
void brass(float* o, float hz, float fall, float decay);
void zap(float* o);
void riser(float* o);
void bell(float* o);
void cheer(float* o);

// ---- percussion ----
// Sine kick: pitch falls f0 -> f1 (time constant pitchDecay), amplitude decay, tanh-ish drive, noise click.
void kick(float* o, int start, float f0, float f1, float pitchDecay, float decay, float drive, float click, float amp = 1.f);
void snare(float* o, int start, float toneHz, float toneDecay, float noiseDecay, float noiseHpHz, float amp = 1.f);
void clap(float* o, int start, float decay, float centerHz, float amp = 1.f);
void hat(float* o, int start, float decay, float hpHz, float amp = 1.f);       // metallic squares + noise
void cymbal(float* o, int start, float decay, float amp = 1.f);
void tom(float* o, int start, float f0, float f1, float decay, float amp = 1.f);
void conga(float* o, int start, float hz, float decay, float slap, float amp = 1.f);
void click(float* o, int start, float hz, float decay, float amp = 1.f);       // rim / clave
void cowbell(float* o, int start, float hz, float decay, float amp = 1.f);
void shaker(float* o, int start, float len, float attack, float centerHz, float amp = 1.f);

// ---- tonal ----
void tone(float* o, int start, float hz0, float hz1, float len, float attack, float decay, float amp = 1.f,
          float vibHz = 0.f, float vibDepth = 0.f);                            // sine, linear glide
void pluck(float* o, int start, float hz, float decay, float bright, float amp = 1.f);  // Karplus-Strong (hz >= 40)
void fmTone(float* o, int start, float hz, float ratio, float index, float idxDecay, float decay, float amp = 1.f,
            float attack = 0.002f);
void padChord(float* o, int start, const float* notes, int nn, float rootHz, float len, float attack, float release,
              float cutoff, float amp = 1.f);                                   // detuned-saw ensemble
void reese(float* o, int start, float hz, float len, float cutA, float cutB, float amp = 1.f);
void modalBar(float* o, int start, float hz, float decay, const float* ratios, int nr, float amp = 1.f);
void blip(float* o, int start, float hz0, float hz1, float len, float duty, int bits, float amp = 1.f);  // duty<=0: triangle
void lfsrNoise(float* o, int start, float len, float rateHz, bool shortMode, float decay, float amp = 1.f);

// ---- noise / texture ----
void noiseSweep(float* o, int start, float len, float f0, float f1, float q, float peak, float amp = 1.f);
void dust(float* o, int start, float len, float perSec, float amp, uint32_t seed = 1);
void dcpop(float* o, int start, float len, float amp);

// ---- in-place post processing (whole slice) ----
void echo(float* o, float delaySec, float feedback);
void crush(float* o, int bits, int hold);
void lowpass(float* o, float hz);
void highpass(float* o, float hz);
void reverse(float* o, int start, int len);
void wow(float* o, float depth, float rateHz);
void gate(float* o, float fromSec, float toSec);                                // silence with 2 ms ramps
void stutter(float* o, int segStart, int segLen);                               // repeat a piece to the end

}  // namespace smp
}  // namespace cw
