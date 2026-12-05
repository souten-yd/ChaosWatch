// ChaosWatch - display: the renderer draws straight into the panel framebuffer (see GfxM5.h); TileGfx decides what is redrawn.
//
// StopWatch (466x466 round AMOLED): GfxM5 draws into M5.Display's PSRAM framebuffer; TileGfx flushes one rectangle at a time.
// CoreS3 (CW_BOARD_CORES3, 320x240 ILI9342C): the 466 picture is shrunk by cw::ScaledGfx into a 240x240 M5Canvas (GfxCanvasLcd),
// TileGfx sits on top of ScaledGfx (its rectangles / hashes stay in 466 space), endBatch() pushes the changed rectangle to the LCD at
// x = 40; the two 40 px key bands left / right are drawn straight onto the LCD by cw::rect::BandRenderer when their content changes.
#pragma once
#include <Arduino.h>
#include <M5Unified.h>
#include "GfxM5.h"
#include "gfx/TileGfx.h"
#ifdef CW_BOARD_CORES3
#include "GfxCanvasLcd.h"
#include "gfx/ScaledGfx.h"
#include "ui/RectLayout.h"
#endif

namespace cwhal {

class DisplayHal {
 public:
#ifdef CW_BOARD_CORES3
  DisplayHal() : canvas_(&M5.Display), face_(canvas_, M5.Display, 40), scaled_(face_), tile_(scaled_, &clockUs), bands_(M5.Display) {}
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
  // key bands: paints only when labels / lit state / held keys changed. heldMask: see cw::rect::Router::heldMask().
  void drawBands(const cw::UiModel& m, uint8_t heldMask) { bands_.setOrigin(0, 0); bandR_.draw(bands_, m, heldMask); }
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
  cw::ScaledGfx scaled_;
  cw::TileGfx tile_;
  GfxM5 bands_;
  cw::rect::BandRenderer bandR_;
#else
  GfxM5 raw_;
  cw::TileGfx tile_;
#endif
  void* cmdMem_ = nullptr;
  int ox_ = 0, oy_ = 0;
};

}  // namespace cwhal
