// ChaosWatch - built-in default sample generator (see DefaultSample.h).
// The party kit is preset 0 of the sample sets (SamplePresets.cpp / SampleParts.cpp).
#include "engine/DefaultSample.h"

#include "engine/SamplePresets.h"

namespace cw {

void generateDefaultSample(int16_t* out) { generateSamplePreset(0, out); }

}  // namespace cw
