// ChaosWatch - decides how much sound to give up when Engine::render() takes longer than the audio it makes.
//
// render() makes kBlock samples = 4 ms of audio. If it needs more than that, the speaker queue runs dry or (as measured on the
// CoreS3 in GRID: 84..96 % of real time) the music plays slower than the clock: the rhythm "slows down". The governor watches the
// time of each block and raises the shed level (see Engine::setShed) before that happens: a moving average above 70 % of the block
// time raises it at once (at most one step per 32 blocks = 128 ms), and 1 s (256 blocks) of averages below 40 % lowers it by one.
// The gap between the two thresholds is wider than any one level's saving (a level removes less than 43 % of the cost), so it does not
// flap. Pure logic (no clock, no Arduino): the host test feeds it times.
#pragma once
#include <stdint.h>
#include "engine/Engine.h"

namespace cw {

class LoadGovernor {
 public:
  static constexpr uint32_t kBlockUs = (uint32_t)(1000000LL * kBlock / kSampleRate);  // 4000
  static constexpr uint32_t kHighUs = kBlockUs * 70 / 100;
  static constexpr uint32_t kLowUs = kBlockUs * 40 / 100;
  static constexpr int kMaxLevel = 2;

  // Feed the time render() needed for one full block; returns the shed level to use for the next block.
  int update(uint32_t renderUs) {
    avg_ += ((float)renderUs - avg_) * (1.f / 16.f);
    ++sinceChange_;
    if (avg_ > (float)kHighUs) {
      calm_ = 0;
      if (level_ < kMaxLevel && sinceChange_ >= 32) { ++level_; sinceChange_ = 0; }
    } else if (avg_ < (float)kLowUs) {
      if (++calm_ >= 256 && level_ > 0) { --level_; calm_ = 0; sinceChange_ = 0; }
    } else {
      calm_ = 0;
    }
    return level_;
  }
  int level() const { return level_; }
  float avgUs() const { return avg_; }

 private:
  float avg_ = 0;
  int level_ = 0;
  uint32_t calm_ = 0, sinceChange_ = 0;
};

}  // namespace cw
