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
  cw::Gfx& gfx() { return gfx_; }
  // Push the finished frame. Blocks until the panel transfer is done.
  void present();
  // Canvas origin on the panel (M5GFX reports the StopWatch panel as 468x468).
  int originX() const { return ox_; }
  int originY() const { return oy_; }
  uint32_t lastPushUs() const { return pushUs_; }

 private:
  M5Canvas canvas_;
  GfxM5 gfx_;
  int ox_ = 0, oy_ = 0;
  uint32_t pushUs_ = 0;
};

}  // namespace cwhal
