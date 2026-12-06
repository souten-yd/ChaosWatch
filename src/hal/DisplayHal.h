// ChaosWatch - display: the renderer draws straight into the panel framebuffer (see GfxM5.h); TileGfx decides what is redrawn.
//
// StopWatch (466x466 round AMOLED): GfxM5 draws into M5.Display's PSRAM framebuffer; TileGfx flushes one rectangle at a time.
// CoreS3 (CW_BOARD_CORES3, 320x240 ILI9342C over SPI, no panel framebuffer): the CoreS3's own picture (ui/s3, 320x240) is drawn into a
// 320x240 M5Canvas (GfxCanvasLcd); TileGfx (built for 320x240) finds the tiles that changed and endBatch() sends just that rectangle
// to the LCD. A full screen is about 30 ms of SPI, so what a frame sends is what a frame costs.
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include "GfxM5.h"
#include "gfx/TileGfx.h"
#ifdef CW_BOARD_CORES3
#include "GfxCanvasLcd.h"
#include "ui/s3/S3Layout.h"
#endif

namespace cwhal {

class DisplayHal {
 public:
#ifdef CW_BOARD_CORES3
  DisplayHal() : canvas_(&M5.Display), face_(canvas_, M5.Display, 0), tile_(face_, &clockUs, cw::s3::kW, cw::s3::kH) {}
#else
  DisplayHal() : raw_(M5.Display), tile_(raw_, &clockUs) {}
#endif

  bool begin();
  // The renderer draws through this (retained-mode wrapper, see gfx/TileGfx.h): tile_.frame([&]{ renderUi(tile_, model); }).
  // frame() flushes to the panel itself (one flush per redrawn rectangle), so there is no separate push step any more.
  cw::TileGfx& gfx() { return tile_; }
  // Canvas origin on the panel (M5GFX reports the StopWatch panel as 468x468). CoreS3: 0 (touch is in LCD pixels, see InputHal).
  int originX() const { return ox_; }
  int originY() const { return oy_; }
#ifdef CW_BOARD_CORES3
  uint32_t takeFlushUs() { return face_.takeFlushUs(); }
  uint32_t takeFlushes() { return face_.takeFlushes(); }
#else
  // What the panel flush of the last frame cost (sum over the frame's flushes) and how many flushes / pixels it covered.
  uint32_t takeFlushUs() { return raw_.takeFlushUs(); }
  uint32_t takeFlushes() { return raw_.takeFlushes(); }
#endif

 private:
  static uint32_t clockUs() { return micros(); }
#ifdef CW_BOARD_CORES3
  M5Canvas canvas_;
  GfxCanvasLcd face_;
  cw::TileGfx tile_;
#else
  GfxM5 raw_;
  cw::TileGfx tile_;
#endif
  void* cmdMem_ = nullptr;
  void* bandMem_ = nullptr;
  void* bandMem2_ = nullptr;
  bool bandOk_ = false;
  int bandRows_ = 0;
  int ox_ = 0, oy_ = 0;
};

}  // namespace cwhal
