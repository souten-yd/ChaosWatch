// ChaosWatch - built-in default sample ("party kit"), synthesized at start-up.
//
// Used whenever the user has not recorded anything: SAMPLE mode and the MIC kit
// play this instead of silence. 4 s @ 16 kHz mono = 16 slices of 0.25 s, so the
// MIC kit's 16 pads each get a different party sound:
//
//   pads  0-3   vocal-style chops  (HEY / YEAH / OOH / AH, formant synthesis)
//   pads  4-7   chord stabs        (Dm7 / G / Am7 / C, detuned saw stacks)
//   pads  8-11  brass hits         (D / A / F / falling D)
//   pads 12-15  FX                 (laser zap / riser / bell sparkle / crowd cheer)
//
// Everything is generated from oscillators, filters and noise - no recorded or
// third-party audio. Nothing is stored in flash; the 128 KB buffer lives in RAM
// (PSRAM on the device) and is filled once at boot (~20 ms on the host).
#pragma once
#include <stdint.h>

namespace cw {

constexpr int kDefaultSampleRate = 16000;
constexpr int kDefaultSampleSlice = 4000;                      // 0.25 s
constexpr int kDefaultSampleLen = kDefaultSampleSlice * 16;    // 4.0 s

// Fill out[0 .. kDefaultSampleLen). Deterministic.
void generateDefaultSample(int16_t* out);

}  // namespace cw
