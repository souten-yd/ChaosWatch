// ChaosWatch - ScaledGfx: draws the 466x466 picture into a smaller square (portable, header only).
//
// The UI code draws in 466x466 coordinates around the centre (233,233). Small screens (M5Stack CoreS3: 320x240) show the
// picture shrunk: the part of the picture that matters is the disc of radius 205 (the bezel ring starts at r = 205), so
// the 410 px square around the centre is mapped to `out` px (240 for the CoreS3): s = out / 410, X' = (x - 233) * s + out / 2.
// The rest of the 466 picture falls outside the inner Gfx and is clipped there.
//
// Shrinking rules (what keeps the picture readable):
//  * a rectangle maps both EDGES (round(x0'), round(x1')), so neighbouring rectangles still touch and nothing opens up;
//    width and height are at least 1 px, so the 1 px strokes of the 5x7 pixel font do not vanish;
//  * lines, triangles, circles and arcs map their points / radius with rounding (an arc ring keeps at least 1 px of thickness);
//  * setClip maps the rectangle and grows it by 1 px on every side (rounding must never cut a mapped shape);
//  * width() / height() stay 466, so the UI (and TileGfx) keep working in the picture's own coordinates.
// Deterministic, no allocation. beginBatch / endBatch / section are passed on to the inner Gfx.
#pragma once
#include <math.h>
#include "gfx/Gfx.h"

namespace cw {

class ScaledGfx : public Gfx {
 public:
  // out = side of the inner square, span = how many source px (centre +- span/2) are mapped onto it.
  ScaledGfx(Gfx& inner, int out = 240, int span = 410) : in_(inner), out_(out), span_(span), s_((float)out / (float)span) {}

  float scale() const { return s_; }
  // mapping helpers (also used by the tests)
  int mapX(float x) const { return rnd((x - kC) * s_ + out_ * 0.5f); }
  int mapY(float y) const { return rnd((y - kC) * s_ + out_ * 0.5f); }
  int mapR(float r) const { return rnd(r * s_); }

  int width() const override { return 466; }
  int height() const override { return 466; }
  void onSection(int, int to) override { in_.section(to); }

  void setClip(int x, int y, int w, int h) override {
    int x0 = mapX((float)x) - 1, y0 = mapY((float)y) - 1;
    int x1 = mapX((float)(x + w)) + 1, y1 = mapY((float)(y + h)) + 1;
    in_.setClip(x0, y0, x1 - x0, y1 - y0);
  }
  void clearClip() override { in_.clearClip(); }
  void beginBatch() override { in_.beginBatch(); }
  void endBatch() override { in_.endBatch(); }

  void fillScreen(uint16_t c) override { in_.fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c) override { in_.drawPixel(mapX((float)x), mapY((float)y), c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override {
    in_.drawLine(mapX((float)x0), mapY((float)y0), mapX((float)x1), mapY((float)y1), c);
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) override {
    int a, b, aw, bh;
    box(x, y, w, h, a, b, aw, bh);
    if (aw > 0) in_.fillRect(a, b, aw, bh, c);
  }
  void drawRect(int x, int y, int w, int h, uint16_t c) override {
    int a, b, aw, bh;
    box(x, y, w, h, a, b, aw, bh);
    if (aw > 0) in_.drawRect(a, b, aw, bh, c);
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override {
    int a, b, aw, bh;
    box(x, y, w, h, a, b, aw, bh);
    if (aw > 0) in_.fillRoundRect(a, b, aw, bh, mapR((float)r), c);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override {
    int a, b, aw, bh;
    box(x, y, w, h, a, b, aw, bh);
    if (aw > 0) in_.drawRoundRect(a, b, aw, bh, mapR((float)r), c);
  }
  void drawCircle(int x, int y, int r, uint16_t c) override { in_.drawCircle(mapX((float)x), mapY((float)y), mapR((float)r), c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { in_.fillCircle(mapX((float)x), mapY((float)y), mapR((float)r), c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    in_.fillTriangle(mapX((float)x0), mapY((float)y0), mapX((float)x1), mapY((float)y1), mapX((float)x2), mapY((float)y2), c);
  }
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override {
    int p = mapR((float)r0), q = mapR((float)r1);
    if (p == q && r0 != r1) { if (p > q) ++p; else ++q; }  // a thin ring keeps 1 px
    in_.fillArc(mapX((float)x), mapY((float)y), p, q, a0, a1, c);
  }

 private:
  static constexpr float kC = 233.f;  // centre of the 466 picture
  static int rnd(float v) { return (int)floorf(v + 0.5f); }
  // rectangle [x, x + w) x [y, y + h) -> edges rounded, size >= 1 (w, h <= 0 -> aw = 0 = nothing to draw)
  void box(int x, int y, int w, int h, int& a, int& b, int& aw, int& bh) const {
    if (w <= 0 || h <= 0) { a = b = aw = bh = 0; return; }
    a = mapX((float)x);
    b = mapY((float)y);
    int a1 = mapX((float)(x + w)), b1 = mapY((float)(y + h));
    aw = a1 - a < 1 ? 1 : a1 - a;
    bh = b1 - b < 1 ? 1 : b1 - b;
  }

  Gfx& in_;
  int out_, span_;
  float s_;
};

}  // namespace cw
