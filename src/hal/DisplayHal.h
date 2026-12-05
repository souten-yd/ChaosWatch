// ChaosWatch - display: full-frame PSRAM canvas pushed to the CO5300 AMOLED.
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include "GfxM5.h"
#include "gfx/TileGfx.h"

namespace cwhal {

class DisplayHal {
 public:
  DisplayHal() : canvas_(&M5.Display), raw_(canvas_), tile_(raw_, &clockUs) {}

  bool begin();
  // The renderer draws through this (retained-mode wrapper, see gfx/TileGfx.h): tile_.frame([&]{ renderUi(tile_, model); })
  cw::TileGfx& gfx() { return tile_; }
  // Push the finished frame. Blocks until the panel transfer is done.
  void present();
  // Canvas origin on the panel (M5GFX reports the StopWatch panel as 468x468).
  int originX() const { return ox_; }
  int originY() const { return oy_; }
  uint32_t lastPushUs() const { return pushUs_; }
  // Partial push statistics of the last frame: tiles that changed (of kTilesX*kTilesY), time spent comparing.
  int lastDirtyTiles() const { return dirtyTiles_; }
  uint32_t lastDiffUs() const { return diffUs_; }  // always 0 (the tiles come from the drawing calls)
  // what the last present() sent: pixels, rectangles, and the time of the framebuffer copy / of the panel flush (endWrite)
  uint32_t lastPushPx() const { return pushPx_; }
  int lastPushRects() const { return pushRects_; }
  uint32_t lastCopyUs() const { return copyUs_; }
  uint32_t lastFlushUs() const { return flushUs_; }

 private:
  void pushAll();
  M5Canvas canvas_;
  bool haveHash_ = false;
  uint32_t framesSinceFull_ = 0;
  int dirtyTiles_ = 0;
  uint32_t diffUs_ = 0, pushPx_ = 0, copyUs_ = 0, flushUs_ = 0;
  int pushRects_ = 0;
  GfxM5 raw_;
  cw::TileGfx tile_;
  static uint32_t clockUs() { return micros(); }
  void* cmdMem_ = nullptr;
  int ox_ = 0, oy_ = 0;
  uint32_t pushUs_ = 0;
};

}  // namespace cwhal
