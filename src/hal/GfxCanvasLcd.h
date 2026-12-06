// ChaosWatch - cw::Gfx that draws into an RGB565 M5Canvas (the CoreS3's 320x240 picture) and, at endBatch(), sends only the batch's
// clip rectangle to the LCD (M5Stack CoreS3, ILI9342C over SPI; there is no panel framebuffer behind M5.Display, so every flush is a
// real SPI transfer). TileGfx sits on top: its changed rectangles arrive here as setClip() + endBatch(); a full redraw has no clip and
// sends the whole canvas. Drawing goes to the canvas through GfxM5 (origin 0); the push is
//   lcd.startWrite(); lcd.setClipRect(dx + x, y, w, h); canvas.pushSprite(&lcd, dx, 0); lcd.clearClipRect(); lcd.endWrite();
// (LGFXBase::pushImage clips against the destination's clip rectangle, LGFXBase.cpp pushImage()).
//
// Band mode (the normal path, see cw::TileGfx / GfxM5::initBand): the picture is drawn into two small internal-RAM bands and each band
// is sent to the LCD by DMA straight from internal RAM (bandClose -> pushSprite(lcd)); the PSRAM canvas is not touched. The canvas
// is only the fallback for a frame that cannot be recorded (command buffer full) or CW_STRIP=0: that frame is drawn into it in full and
// pushed whole. After such a frame the canvas is complete and the LCD equals it; later band frames update the LCD only, so the next
// fallback frame simply redraws the canvas in full again (a full draw always overwrites every pixel).
#pragma once
#include "GfxM5.h"
#include <M5Unified.h>

namespace cwhal {

class GfxCanvasLcd : public GfxM5 {
 public:
  GfxCanvasLcd(M5Canvas& cv, lgfx::LovyanGFX& lcd, int lcdX) : GfxM5(cv), cv_(cv), lcd_(lcd), lx_(lcdX) {}

  int width() const override { return cv_.width(); }
  int height() const override { return cv_.height(); }
  void fillScreen(uint16_t c) override { cv_.fillRect(0, 0, cv_.width(), cv_.height(), c); }
  void setClip(int x, int y, int w, int h) override {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > cv_.width() ? cv_.width() : x + w, y1 = y + h > cv_.height() ? cv_.height() : y + h;
    cx_ = x0; cy_ = y0; cw_ = x1 > x0 ? x1 - x0 : 0; ch_ = y1 > y0 ? y1 - y0 : 0;
    haveClip_ = true;
    cv_.setClipRect(cx_, cy_, cw_, ch_);
  }
  void clearClip() override { cv_.clearClipRect(); }  // the rectangle to push is remembered until endBatch()
  void beginBatch() override { haveClip_ = false; bandUsed_ = false; }
  cw::Gfx* bandOpen(int x, int y, int w, int h) override {
    cw::Gfx* g = GfxM5::bandOpen(x, y, w, h);
    if (g && !bandUsed_) { bandUsed_ = true; lcd_.startWrite(); }  // one transaction for all bands of the rectangle
    return g;
  }
  void endBatch() override {
    uint32_t t = micros();
    if (bandUsed_) {  // the bands were sent already: wait for the last DMA, then close the transaction
      lcd_.waitDMA();
      lcd_.endWrite();
      bandUsed_ = false;
      flushUs_ += micros() - t;
      ++flushes_;
      return;
    }
    if (!haveClip_) { cx_ = cy_ = 0; cw_ = cv_.width(); ch_ = cv_.height(); }
    if (cw_ > 0 && ch_ > 0) {
      lcd_.startWrite();
      lcd_.setClipRect(lx_ + cx_, cy_, cw_, ch_);
      cv_.pushSprite(&lcd_, lx_, 0);
      lcd_.clearClipRect();
      lcd_.endWrite();
    }
    flushUs_ += micros() - t;
    ++flushes_;
  }

 private:
  M5Canvas& cv_;
  lgfx::LovyanGFX& lcd_;
  int lx_;
  int cx_ = 0, cy_ = 0, cw_ = 0, ch_ = 0;
  bool haveClip_ = false;
  bool bandUsed_ = false;
};

}  // namespace cwhal
