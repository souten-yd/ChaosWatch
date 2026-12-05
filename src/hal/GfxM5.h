// ChaosWatch - cw::Gfx backed by an M5GFX canvas (LGFX_Sprite / M5Canvas).
//
// 1:1 mapping onto M5GFX calls. Colors are passed as uint16_t, which LovyanGFX's
// color_conv_t::convert() treats as RGB565 (misc/colortype.hpp: TYPECHECK(uint16_t)
// -> convert_rgb565), so no conversion is needed here.
#pragma once
#include <Arduino.h>
#include <M5GFX.h>
#include <math.h>
#include "gfx/Gfx.h"

namespace cwhal {

class GfxM5 : public cw::Gfx {
 public:
  explicit GfxM5(lgfx::LGFX_Sprite& c) : c_(c) {}

  // A frame takes tens of ms to draw. The UI task asks to be called back (touch / key polling) at least every
  // `periodUs` while drawing, so a touch is not held back until the whole frame is done. The callback runs on
  // the drawing task (same thread as App), between two drawing calls.
  typedef void (*PollFn)(void*);
  void setPollHook(PollFn fn, void* arg, uint32_t periodUs) { hook_ = fn; hookArg_ = arg; hookPeriodUs_ = periodUs; }
  void beginFrame() { calls_ = 0; lastPollUs_ = micros(); }

  int width() const override { return c_.width(); }
  int height() const override { return c_.height(); }

  void fillScreen(uint16_t c) override { c_.fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c) override { c_.drawPixel(x, y, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override { tick(); c_.drawLine(x0, y0, x1, y1, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { tick(); c_.fillRect(x, y, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { c_.drawRect(x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override {
    tick();
    c_.fillRoundRect(x, y, w, h, r, c);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { c_.drawRoundRect(x, y, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { c_.drawCircle(x, y, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { tick(); c_.fillCircle(x, y, r, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    tick();
    c_.fillTriangle(x0, y0, x1, y1, x2, y2, c);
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
      c_.fillArc(x, y, r0, r1, 0.f, 360.f, c);
    } else {
      c_.fillArc(x, y, r0, r1, s, e, c);
    }
  }

 private:
  // every 16th drawing call look at the clock; call the hook when `hookPeriodUs_` have passed
  inline void tick() {
    if (!hook_ || (++calls_ & 15)) return;
    uint32_t now = micros();
    if (now - lastPollUs_ >= hookPeriodUs_) { lastPollUs_ = now; hook_(hookArg_); }
  }
  lgfx::LGFX_Sprite& c_;
  PollFn hook_ = nullptr;
  void* hookArg_ = nullptr;
  uint32_t hookPeriodUs_ = 4000, lastPollUs_ = 0, calls_ = 0;
};

}  // namespace cwhal
