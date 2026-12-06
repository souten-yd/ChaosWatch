// ChaosWatch - OffsetGfx: a thin cw::Gfx that moves the origin of another Gfx (draws at (x - ox, y - oy) of the inner target).
// Used to draw a rectangle of the picture into a small work buffer whose pixel (0,0) is picture pixel (ox, oy).
#pragma once
#include "gfx/Gfx.h"

namespace cw {

class OffsetGfx : public Gfx {
 public:
  OffsetGfx(Gfx& inner, int ox, int oy, int pw, int ph) : in_(inner), ox_(ox), oy_(oy), pw_(pw), ph_(ph) {}
  int width() const override { return pw_; }
  int height() const override { return ph_; }
  void fillScreen(uint16_t c) override { in_.fillRect(-ox_, -oy_, pw_, ph_, c); }
  void drawPixel(int x, int y, uint16_t c) override { in_.drawPixel(x - ox_, y - oy_, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override { in_.drawLine(x0 - ox_, y0 - oy_, x1 - ox_, y1 - oy_, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { in_.fillRect(x - ox_, y - oy_, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { in_.drawRect(x - ox_, y - oy_, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { in_.fillRoundRect(x - ox_, y - oy_, w, h, r, c); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { in_.drawRoundRect(x - ox_, y - oy_, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { in_.drawCircle(x - ox_, y - oy_, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { in_.fillCircle(x - ox_, y - oy_, r, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    in_.fillTriangle(x0 - ox_, y0 - oy_, x1 - ox_, y1 - oy_, x2 - ox_, y2 - oy_, c);
  }
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override { in_.fillArc(x - ox_, y - oy_, r0, r1, a0, a1, c); }
  void setClip(int x, int y, int w, int h) override { in_.setClip(x - ox_, y - oy_, w, h); }
  void clearClip() override { in_.clearClip(); }

 private:
  Gfx& in_;
  int ox_, oy_, pw_, ph_;
};

}  // namespace cw
