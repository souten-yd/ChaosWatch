// ChaosWatch - cw::Gfx that draws straight into the panel's framebuffer (M5.Display).
//
// The StopWatch panel (CO5300) is wrapped by M5GFX in Panel_AMOLED_Framebuffer: a PSRAM framebuffer that every drawing call on
// M5.Display writes into (and records the written range in _range_mod), and display() / the outermost endWrite() sends the written
// range to the panel line by line (QSPI, DMA line buffers). Drawing into our own PSRAM sprite and then pushSprite()-ing it copied
// every pixel a second time (27 ms for a full frame on the device). Drawing here goes into the framebuffer directly: there is no copy,
// and one beginBatch()..endBatch() = one startWrite()..endWrite() = one flush of exactly the range that was drawn.
//
// Colors are passed as uint16_t, which LovyanGFX treats as RGB565. Our 466x466 picture sits at (ox, oy) on the 468x468 panel.
#pragma once
#include <Arduino.h>
#include <M5GFX.h>
#include <math.h>
#include "gfx/Gfx.h"

namespace cwhal {

class GfxM5 : public cw::Gfx {
 public:
  explicit GfxM5(lgfx::LGFXBase& d) : d_(d) {}
  void setOrigin(int ox, int oy) { ox_ = ox; oy_ = oy; }

  int width() const override { return 466; }
  int height() const override { return 466; }
  void setClip(int x, int y, int w, int h) override { d_.setClipRect(x + ox_, y + oy_, w, h); }
  void clearClip() override { d_.clearClipRect(); }
  void beginBatch() override { d_.startWrite(); }
  void endBatch() override {
    uint32_t t = micros();
    d_.endWrite();  // autoDisplay: flushes the range written since startWrite
    flushUs_ += micros() - t;
    ++flushes_;
  }
  // Band work buffer (see cw::Gfx::bandOpen): an LGFX_Sprite over `mem` (internal RAM, `px` pixels of RGB565) that the renderer
  // draws one band at a time; bandClose() pushes it into the panel framebuffer. Source of the copy: Panel_FrameBufferBase::writeImage
  // (M5GFX 0.3.1, Panel_FrameBufferBase.inl) - with rotation 0, no transparency and the same colour depth (both RGB565 2 bytes,
  // so `no_convert`) it is one memcpy per line into the PSRAM framebuffer, and it widens _range_mod like any other draw call.
  bool initBand(lgfx::LovyanGFX& dst, void* mem, int px) {
    if (!mem || px < 466 || dst.getColorDepth() != lgfx::rgb565_2Byte) return false;
    dst_ = &dst;
    spr_ = new lgfx::LGFX_Sprite(&dst);
    band_ = new GfxM5(*spr_);
    bandMem_ = (uint8_t*)mem; bandPx_ = px;
    return true;
  }
  int bandPixels() const override { return bandMem_ ? bandPx_ : 0; }
  cw::Gfx* bandOpen(int x, int y, int w, int h) override {
    if (!bandMem_ || w < 1 || h < 1 || w * h > bandPx_) return nullptr;
    spr_->setBuffer(bandMem_, w, h, 16);  // the buffer is ours (SpriteBuffer::Preallocated: never freed by M5GFX)
    memset(bandMem_, 0, (size_t)w * h * 2);
    band_->setOrigin(-x, -y);
    bx_ = x; by_ = y;
    return band_;
  }
  void bandClose() override { spr_->pushSprite(dst_, bx_ + ox_, by_ + oy_); }

  uint32_t takeFlushUs() { uint32_t v = flushUs_; flushUs_ = 0; return v; }
  uint32_t takeFlushes() { uint32_t v = flushes_; flushes_ = 0; return v; }

  void fillScreen(uint16_t c) override { d_.fillRect(ox_, oy_, 466, 466, c); }
  void drawPixel(int x, int y, uint16_t c) override { d_.drawPixel(x + ox_, y + oy_, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override { d_.drawLine(x0 + ox_, y0 + oy_, x1 + ox_, y1 + oy_, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { d_.fillRect(x + ox_, y + oy_, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { d_.drawRect(x + ox_, y + oy_, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { d_.fillRoundRect(x + ox_, y + oy_, w, h, r, c); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { d_.drawRoundRect(x + ox_, y + oy_, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { d_.drawCircle(x + ox_, y + oy_, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { d_.fillCircle(x + ox_, y + oy_, r, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    d_.fillTriangle(x0 + ox_, y0 + oy_, x1 + ox_, y1 + oy_, x2 + ox_, y2 + oy_, c);
  }

  // M5GFX: fillArc(x, y, r0, r1, angle0, angle1, color) -> fillEllipseArc(); degrees,
  // 0 = 3 o'clock, clockwise (screen y down), radii order irrelevant (swapped internally),
  // end < start wraps through 360 - identical to cw::Gfx. The one difference: cw::Gfx (and
  // the host SoftGfx) draw a FULL ring when the normalized span is 0 (a0 == a1 or a0 = a1 +
  // k*360), whereas M5GFX only treats |a1 - a0| >= 360 as a ring. Normalize here.
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override {
    float s = fmodf(a0, 360.f);
    if (s < 0) s += 360.f;
    float e = fmodf(a1, 360.f);
    if (e < 0) e += 360.f;
    if (fabsf(e - s) < 1e-4f) {
      d_.fillArc(x + ox_, y + oy_, r0, r1, 0.f, 360.f, c);
    } else {
      d_.fillArc(x + ox_, y + oy_, r0, r1, s, e, c);
    }
  }

 private:
  lgfx::LGFXBase& d_;
  int ox_ = 0, oy_ = 0;
  uint32_t flushUs_ = 0, flushes_ = 0;
  lgfx::LovyanGFX* dst_ = nullptr;
  lgfx::LGFX_Sprite* spr_ = nullptr;
  GfxM5* band_ = nullptr;
  uint8_t* bandMem_ = nullptr;
  int bandPx_ = 0, bx_ = 0, by_ = 0;
};

}  // namespace cwhal
