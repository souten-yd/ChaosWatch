// ChaosWatch - display: full-frame PSRAM canvas pushed to the CO5300 AMOLED.
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include "GfxM5.h"

namespace cwhal {

class DisplayHal {
 public:
  DisplayHal() : canvas_(&M5.Display), gfx_(canvas_) {}

  bool begin();
  GfxM5& gfx() { return gfx_; }
  // Push the finished frame. Blocks until the panel transfer is done.
  void present();
  // Canvas origin on the panel (M5GFX reports the StopWatch panel as 468x468).
  int originX() const { return ox_; }
  int originY() const { return oy_; }
  uint32_t lastPushUs() const { return pushUs_; }
  // Partial push statistics of the last frame: tiles that changed (of kTilesX*kTilesY), time spent comparing.
  int lastDirtyTiles() const { return dirtyTiles_; }
  uint32_t lastDiffUs() const { return diffUs_; }

 private:
  static constexpr int kTile = 16;
  static constexpr int kTilesX = (466 + kTile - 1) / kTile, kTilesY = (466 + kTile - 1) / kTile;
  void pushAll();
  M5Canvas canvas_;
  uint32_t tileHash_[kTilesX * kTilesY] = {};
  bool haveHash_ = false;
  int dirtyTiles_ = 0;
  uint32_t diffUs_ = 0;
  GfxM5 gfx_;
  int ox_ = 0, oy_ = 0;
  uint32_t pushUs_ = 0;
};

}  // namespace cwhal
