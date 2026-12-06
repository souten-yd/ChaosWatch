// ChaosWatch - display: the renderer draws straight into the panel framebuffer (see GfxM5.h); TileGfx decides what is redrawn.
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include "GfxM5.h"
#include "gfx/TileGfx.h"

namespace cwhal {

class DisplayHal {
 public:
  DisplayHal() : raw_(M5.Display), tile_(raw_, &clockUs) {}

  bool begin();
  // The renderer draws through this (retained-mode wrapper, see gfx/TileGfx.h): tile_.frame([&]{ renderUi(tile_, model); }).
  // frame() flushes to the panel itself (one flush per redrawn rectangle), so there is no separate push step any more.
  cw::TileGfx& gfx() { return tile_; }
  // Canvas origin on the panel (M5GFX reports the StopWatch panel as 468x468).
  int originX() const { return ox_; }
  int originY() const { return oy_; }
  // What the panel flush of the last frame cost (sum over the frame's flushes) and how many flushes / pixels it covered.
  uint32_t takeFlushUs() { return raw_.takeFlushUs(); }
  uint32_t takeFlushes() { return raw_.takeFlushes(); }

 private:
  static uint32_t clockUs() { return micros(); }
  GfxM5 raw_;
  cw::TileGfx tile_;
  void* cmdMem_ = nullptr;
  void* bandMem_ = nullptr;
  bool bandOk_ = false;
  int bandRows_ = 0;
  int ox_ = 0, oy_ = 0;
};

}  // namespace cwhal
