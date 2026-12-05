// ChaosWatch - cw::Gfx backed by an M5GFX canvas (LGFX_Sprite / M5Canvas).
//
// 1:1 mapping onto M5GFX calls. Colors are passed as uint16_t, which LovyanGFX's
// color_conv_t::convert() treats as RGB565 (misc/colortype.hpp: TYPECHECK(uint16_t)
// -> convert_rgb565), so no conversion is needed here.
//
// On top of the plain drawing this wrapper
//   * records, for every drawing call, which 16x16 tiles it touches and mixes the call (type + arguments) into a
//     per-tile hash. The renderer is deterministic, so a tile whose call hash equals last frame's holds exactly
//     last frame's pixels: DisplayHal pushes only the other tiles. Nothing is read back from PSRAM (the old
//     pixel-hash version needed 22 ms per frame just to compare).
//   * calls a poll hook (touch / keys) at least every few ms while a frame is being drawn.
//   * counts calls and covered pixels per primitive type, and (CW_PROFILE) times the drawing per section
//     (text / bezel ring / play views / the rest) for the [stat] line.
#pragma once
#include <Arduino.h>
#include <M5GFX.h>
#include <math.h>
#include <string.h>
#include "gfx/Gfx.h"

#ifndef CW_PROFILE
#define CW_PROFILE 1
#endif

namespace cwhal {

class GfxM5 : public cw::Gfx {
 public:
  static constexpr int kTile = 16, kTilesX = (466 + kTile - 1) / kTile, kTilesY = kTilesX, kTiles = kTilesX * kTilesY;
  enum Prim { P_SCREEN, P_PIXEL, P_LINE, P_RECT, P_RRECT, P_CIRCLE, P_TRI, P_ARC, P_COUNT };
  struct Stats {
    uint32_t calls[P_COUNT];     // drawing calls per primitive type (last frame)
    uint32_t area[P_COUNT];      // covered pixels (estimate)
    uint32_t secUs[cw::SEC_COUNT];  // drawing time per section (CW_PROFILE)
    uint32_t secCalls[cw::SEC_COUNT];
    uint32_t pollUs;             // time spent in the poll hook
  };

  explicit GfxM5(lgfx::LGFX_Sprite& c) : c_(c) { memset(&st_, 0, sizeof st_); memset(prevHash_, 0, sizeof prevHash_); }

  typedef void (*PollFn)(void*);
  void setPollHook(PollFn fn, void* arg, uint32_t periodUs) { hook_ = fn; hookArg_ = arg; hookPeriodUs_ = periodUs; }
  void beginFrame() {
    calls_ = 0; lastPollUs_ = micros();
    memset(&st_, 0, sizeof st_);
    for (int i = 0; i < kTiles; ++i) hash_[i] = 2166136261u;
    markUs_ = lastPollUs_; sec_ = cw::SEC_CONTENT;
  }
  void endFrame() { flushSection(sec_); }
  // Tiles whose call hash differs from the previous frame (call after endFrame(), then commitFrame()).
  bool tileDirty(int i) const { return hash_[i] != prevHash_[i]; }
  void commitFrame() { memcpy(prevHash_, hash_, sizeof prevHash_); }
  void invalidateAll() { for (int i = 0; i < kTiles; ++i) prevHash_[i] = ~hash_[i]; }  // next present = full
  const Stats& stats() const { return st_; }

  int width() const override { return c_.width(); }
  int height() const override { return c_.height(); }

  void fillScreen(uint16_t c) override { rec(P_SCREEN, 0, 0, 466, 466, c, 0, 0, 0); c_.fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c) override { rec(P_PIXEL, x, y, 1, 1, c, 0, 0, 0); c_.drawPixel(x, y, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override {
    int x = x0 < x1 ? x0 : x1, y = y0 < y1 ? y0 : y1;
    rec(P_LINE, x, y, abs(x1 - x0) + 1, abs(y1 - y0) + 1, c, x0 < x1 ? 0 : 1, y0 < y1 ? 0 : 1, 0);
    c_.drawLine(x0, y0, x1, y1, c);
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { rec(P_RECT, x, y, w, h, c, 0, 0, 0); c_.fillRect(x, y, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { rec(P_RECT, x, y, w, h, c, 1, 0, 0); c_.drawRect(x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { rec(P_RRECT, x, y, w, h, c, r, 0, 0); c_.fillRoundRect(x, y, w, h, r, c); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { rec(P_RRECT, x, y, w, h, c, r, 1, 0); c_.drawRoundRect(x, y, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { rec(P_CIRCLE, x - r, y - r, 2 * r + 1, 2 * r + 1, c, 1, 0, 0); c_.drawCircle(x, y, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { rec(P_CIRCLE, x - r, y - r, 2 * r + 1, 2 * r + 1, c, 0, 0, 0); c_.fillCircle(x, y, r, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    int mnx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2), mxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int mny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), mxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    // all six coordinates go into the hash: the same box with other corners is another picture
    rec(P_TRI, mnx, mny, mxx - mnx + 1, mxy - mny + 1, c, (x0 - mnx) | ((y0 - mny) << 10), (x1 - mnx) | ((y1 - mny) << 10), (x2 - mnx) | ((y2 - mny) << 10));
    c_.fillTriangle(x0, y0, x1, y1, x2, y2, c);
  }

  // M5GFX: fillArc(x, y, r0, r1, angle0, angle1, color) -> fillEllipseArc(); degrees,
  // 0 = 3 o'clock, clockwise (screen y down), radii order irrelevant (swapped internally),
  // end < start wraps through 360 - identical to cw::Gfx. The one difference: cw::Gfx (and
  // the host SoftGfx) draw a FULL ring when the normalized span is 0 (a0 == a1 or a0 = a1 +
  // k*360), whereas M5GFX only treats |a1 - a0| >= 360 as a ring. Normalize here.
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override {
    int R = r0 > r1 ? r0 : r1;
    rec(P_ARC, x - R, y - R, 2 * R + 1, 2 * R + 1, c, r0 | (r1 << 12), (int)(a0 * 16.f), (int)(a1 * 16.f));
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

  void onSection(int from, int to) override { (void)to; flushSection(from); }

 private:
  void flushSection(int sec) {
#if CW_PROFILE
    uint32_t now = micros();
    st_.secUs[sec] += now - markUs_;
    markUs_ = now;
#else
    (void)sec;
#endif
  }
  // one drawing call: statistics, poll hook, dirty-tile hash
  inline void rec(int type, int x, int y, int w, int h, uint16_t col, int a, int b, int c) {
    ++st_.calls[type];
    ++st_.secCalls[sec_];
    int x0 = x - 1 < 0 ? 0 : x - 1, y0 = y - 1 < 0 ? 0 : y - 1, x1 = x + w, y1 = y + h;  // 1 px margin for the rasteriser's edge pixels
    if (x1 > 465) x1 = 465;
    if (y1 > 465) y1 = 465;
    if (x1 < x0 || y1 < y0) return;
    st_.area[type] += (uint32_t)((x1 - x0 + 1) * (y1 - y0 + 1));
    uint32_t hh = 2166136261u;
    hh = (hh ^ (uint32_t)type) * 16777619u;
    hh = (hh ^ (uint32_t)(x & 0xFFFF)) * 16777619u;
    hh = (hh ^ (uint32_t)(y & 0xFFFF)) * 16777619u;
    hh = (hh ^ (uint32_t)(w & 0xFFFF)) * 16777619u;
    hh = (hh ^ (uint32_t)(h & 0xFFFF)) * 16777619u;
    hh = (hh ^ col) * 16777619u;
    hh = (hh ^ (uint32_t)a) * 16777619u;
    hh = (hh ^ (uint32_t)b) * 16777619u;
    hh = (hh ^ (uint32_t)c) * 16777619u;
    int tx0 = x0 / kTile, tx1 = x1 / kTile, ty0 = y0 / kTile, ty1 = y1 / kTile;
    for (int ty = ty0; ty <= ty1; ++ty) {
      uint32_t* row = hash_ + ty * kTilesX;
      for (int tx = tx0; tx <= tx1; ++tx) row[tx] = (row[tx] ^ hh) * 16777619u;
    }
    if (hook_ && !(++calls_ & 15)) {
      uint32_t now = micros();
      if (now - lastPollUs_ >= hookPeriodUs_) {
        hook_(hookArg_);
        lastPollUs_ = micros();
        st_.pollUs += lastPollUs_ - now;
      }
    }
  }

  lgfx::LGFX_Sprite& c_;
  PollFn hook_ = nullptr;
  void* hookArg_ = nullptr;
  uint32_t hookPeriodUs_ = 4000, lastPollUs_ = 0, calls_ = 0, markUs_ = 0;
  uint32_t hash_[kTiles], prevHash_[kTiles];
  Stats st_;
};

}  // namespace cwhal
