// ChaosWatch - 20 built-in synthesized sample sets (16 slices x 0.25 s each).
//
// Preset 0 is the original party kit (DefaultSample). Every set is generated at
// start-up (or on selection) from oscillators, filters and noise only - no recorded
// or third-party audio. Deterministic: the same preset always yields the same bytes.
#pragma once
#include <stdint.h>

#include "engine/DefaultSample.h"

namespace cw {

constexpr int kNumSamplePresets = 20;

// Short upper-case name (<= 8 chars) for a preset; out-of-range -> "?".
const char* samplePresetName(int preset);

// Fill out[0 .. kDefaultSampleLen) with the preset. Calls dsp::initTables().
void generateSamplePreset(int preset, int16_t* out);

}  // namespace cw
