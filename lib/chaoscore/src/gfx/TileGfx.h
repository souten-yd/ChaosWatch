// ChaosWatch - TileGfx: retained-mode drawing on top of any cw::Gfx (device: the PSRAM canvas, host: SoftGfx).
//
// The renderer redraws the whole picture every frame, but most frames change very little (a pulsing dot, a lit cell,
// one number). Every drawing call is mixed (type + arguments) into a hash of each 16x16 tile it touches. The renderer is a
// pure function of the model, so a tile whose call hash equals last frame's holds exactly last frame's pixels.
//
//   frame(draw)  : if the last frame was mostly static it runs `draw` ONCE in recording mode: nothing is drawn, every call is
//                  hashed and stored in a command buffer (a few ms: only the renderer's own arithmetic). Then the changed
//                  tiles are grouped into a few rectangles and, for each rectangle, the stored calls are replayed with the target
//                  clipped to it; calls outside the rectangle are skipped without touching the canvas. Every call that touches a
//                  rectangle is replayed in its original order, so the pixels inside are exactly what a full redraw gives.
//                  Otherwise (busy screens, first frame, buffer full, every 180th frame - setFullEvery) `draw` runs once drawing directly.
//   tileDirty(i) : which tiles differ from the previous frame (what the panel push needs).
// Output is identical to a plain full redraw (host test `tile_cache` compares them pixel by pixel).
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "gfx/Gfx.h"

namespace cw {

class TileGfx : public Gfx {
 public:
  // kTilesX / kTilesY / kTiles are the LARGEST picture (466x466, the StopWatch) and size the arrays; the picture actually drawn
  // is w x h (constructor, default 466x466; the CoreS3 uses 320x240) = tilesX() x tilesY() tiles, stored row by row.
  static constexpr int kTile = 16, kTilesX = (466 + kTile - 1) / kTile, kTilesY = kTilesX, kTiles = kTilesX * kTilesY;
  enum Prim { P_SCREEN, P_PIXEL, P_LINE, P_RECT, P_RRECT, P_CIRCLE, P_TRI, P_ARC, P_COUNT };
  struct Stats {
    uint32_t calls[P_COUNT] = {};   // drawing calls per type (first pass of the frame)
    uint32_t area[P_COUNT] = {};    // covered pixels (estimate)
    uint32_t secUs[SEC_COUNT] = {}; // time per section, both passes (needs a clock)
    uint32_t secCalls[SEC_COUNT] = {}, secTri[SEC_COUNT] = {}, secArea[SEC_COUNT] = {};  // first pass: calls / triangles / covered pixels per section
    uint32_t pass1Us = 0, pass2Us = 0, skipped = 0, executed = 0;  // replay: calls skipped / executed
    int cmds = 0, rects = 0;        // recorded calls, clip rectangles replayed
    uint32_t pushPx = 0; int pushRects = 0;  // pixels / rectangles flushed to the panel this frame
    int passes = 0;                 // 1 = one full draw, 2 = hash pass + clipped / full draw
    int dirtyTiles = 0;
    int bands = 0;                  // band work buffers drawn this frame (0 = rectangles were drawn straight into the target)
    uint32_t bandDrawUs = 0, bandCopyUs = 0;  // time drawing into the bands / copying the bands to the target (needs a clock)
  };

  explicit TileGfx(Gfx& inner, uint32_t (*clock)() = nullptr, int w = 466, int h = 466)
      : in_(inner), clock_(clock), w_(w < 16 ? 16 : (w > 466 ? 466 : w)), h_(h < 16 ? 16 : (h > 466 ? 466 : h)),
        tx_((w_ + kTile - 1) / kTile), ty_((h_ + kTile - 1) / kTile), nt_(tx_ * ty_), lastDirty_(nt_) { memset(prev_, 0, sizeof prev_); }
  int tilesX() const { return tx_; }
  int tilesY() const { return ty_; }
  int tiles() const { return nt_; }
  ~TileGfx() {}

  // Command buffer for the recording pass (device: PSRAM). Without one, retained mode is off (every frame is a full draw).
  void setCommandBuffer(void* mem, int capacity) { cmds_ = (Cmd*)mem; cap_ = mem ? capacity : 0; }
  // Band mode (default on when the target offers a band buffer, see Gfx::bandPixels): every redraw is recorded first, then replayed
  // band by band into a small fast work buffer (device: internal RAM) and copied to the target line by line, instead of
  // rasterising thousands of small spans into the slow PSRAM framebuffer. Needs the command buffer.
  void setStrips(bool on) { strip_ = on; }
  bool strips() const { return strip_ && cap_ > 0 && in_.bandPixels() >= kTile * 466 / 16; }
  static constexpr int kCmdBytes = 40;  // sizeof(Cmd), for sizing the buffer

  template <class F> void frame(F&& draw) {
    st_ = Stats();
    for (int i = 0; i < nt_; ++i) hash_[i] = 2166136261u;
    mark_ = now();
    const bool band = strips();
    // band mode always records first; otherwise only a mostly static frame is worth recording
    bool two = band || (cap_ > 0 && havePrev_ && lastDirty_ * 10 < nt_ * 6 && ++sinceFull_ < fullEvery_);
    uint32_t t0 = now();
    ncmd_ = 0; overflow_ = false;
    if (two) {
      mode_ = M_RECORD; st_.passes = 2;
      draw();
      flush(sec_);
      st_.pass1Us = now() - t0;
      if (overflow_) {  // too many calls to hold: draw it plainly
        two = false;
      } else {
        analyze();
        uint32_t t1 = now();
        st_.cmds = ncmd_;
        bool full = st_.dirtyTiles * 10 > nt_ * 6;
        if (band && ++sinceFull_ >= fullEvery_) { full = true; sinceFull_ = 0; }
        if (full) { if (band) replayBands(0, 0, w_ - 1, h_ - 1); else replay(0, 0, w_ - 1, h_ - 1, false); }
        else if (st_.dirtyTiles > 0) replayDirty();
        st_.pass2Us = now() - t1;
      }
    }
    if (!two) {
      sinceFull_ = 0;
      for (int i = 0; i < nt_; ++i) hash_[i] = 2166136261u;
      mode_ = M_FULL; st_.passes = 1;
      st_.pass1Us = st_.pass2Us = 0; st_.cmds = 0;
      in_.beginBatch();
      draw();
      flush(sec_);
      in_.endBatch();  // the device flushes the whole screen here
      st_.pushPx = (uint32_t)w_ * (uint32_t)h_; st_.pushRects = 1;
      analyze();
    }
    memcpy(prev_, hash_, sizeof prev_);
    havePrev_ = true;
    lastDirty_ = st_.dirtyTiles;
    mode_ = M_FULL;
  }
  bool tileDirty(int i) const { return dirty_[i]; }
  const Stats& stats() const { return st_; }
  // Every n-th frame is drawn in full whatever changed (a safety net: 180 by default). A target where a full frame is expensive to
  // send (SPI panel) may ask for a longer period.
  void setFullEvery(int frames) { fullEvery_ = frames < 2 ? 2 : frames; }
  // Make the next frame a full redraw + full dirty (after something else drew on the target)
  void invalidate() { havePrev_ = false; }

  int width() const override { return in_.width(); }
  int height() const override { return in_.height(); }
  void setClip(int x, int y, int w, int h) override { in_.setClip(x, y, w, h); }
  void clearClip() override { in_.clearClip(); }
  void onSection(int from, int to) override { (void)to; flush(from); }

  void fillScreen(uint16_t c) override {
    if (rec(P_SCREEN, 0, 0, w_, h_, c, 0, 0, 0)) in_.fillScreen(c);
  }
  void drawPixel(int x, int y, uint16_t c) override { if (rec(P_PIXEL, x, y, 1, 1, c, 0, 0, 0, x, y)) in_.drawPixel(x, y, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override {
    int x = x0 < x1 ? x0 : x1, y = y0 < y1 ? y0 : y1;
    if (rec(P_LINE, x, y, abs(x1 - x0) + 1, abs(y1 - y0) + 1, c, x0 < x1 ? 0 : 1, y0 < y1 ? 0 : 1, 0, x0, y0, x1, y1)) in_.drawLine(x0, y0, x1, y1, c);
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { if (rec(P_RECT, x, y, w, h, c, 0, 0, 0, x, y, w, h)) in_.fillRect(x, y, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { if (rec(P_RECT, x, y, w, h, c, 1, 0, 0, x, y, w, h)) in_.drawRect(x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { if (rec(P_RRECT, x, y, w, h, c, r, 0, 0, x, y, w, h, r)) in_.fillRoundRect(x, y, w, h, r, c); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { if (rec(P_RRECT, x, y, w, h, c, r, 1, 0, x, y, w, h, r)) in_.drawRoundRect(x, y, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { if (rec(P_CIRCLE, x - r, y - r, 2 * r + 1, 2 * r + 1, c, 1, 0, 0, x, y, r)) in_.drawCircle(x, y, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { if (rec(P_CIRCLE, x - r, y - r, 2 * r + 1, 2 * r + 1, c, 0, 0, 0, x, y, r)) in_.fillCircle(x, y, r, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    int mnx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2), mxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int mny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), mxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (rec(P_TRI, mnx, mny, mxx - mnx + 1, mxy - mny + 1, c, (x0 - mnx) | ((y0 - mny) << 10), (x1 - mnx) | ((y1 - mny) << 10), (x2 - mnx) | ((y2 - mny) << 10), x0, y0, x1, y1, x2, y2))
      in_.fillTriangle(x0, y0, x1, y1, x2, y2, c);
  }
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override {
    int R = r0 > r1 ? r0 : r1;
    if (rec(P_ARC, x - R, y - R, 2 * R + 1, 2 * R + 1, c, r0 | (r1 << 12), (int)(a0 * 16.f), (int)(a1 * 16.f), x, y, r0, r1, 0, 0, a0, a1)) in_.fillArc(x, y, r0, r1, a0, a1, c);
  }

 private:
  enum Mode { M_FULL, M_RECORD };
  struct Cmd {
    uint8_t type; uint16_t col;
    int16_t bx0, by0, bx1, by1;  // bounding box incl. margin, clamped to the screen
    int16_t v[6];                // the call's own integer arguments
    float f0, f1;                // arc angles
    int8_t da, db;               // fill / outline flags (see replay)
  };
  uint32_t now() const { return clock_ ? clock_() : 0; }
  void flush(int sec) { uint32_t t = now(); if (clock_) st_.secUs[sec] += t - mark_; mark_ = t; }
  void analyze() {
    int n = 0; bx0_ = tx_; by0_ = ty_; bx1_ = by1_ = -1;
    for (int ty = 0; ty < ty_; ++ty)
      for (int tx = 0; tx < tx_; ++tx) {
        int i = ty * tx_ + tx;
        bool d = !havePrev_ || hash_[i] != prev_[i];
        dirty_[i] = d;
        if (d) { ++n; if (tx < bx0_) bx0_ = tx; if (tx > bx1_) bx1_ = tx; if (ty < by0_) by0_ = ty; if (ty > by1_) by1_ = ty; }
      }
    st_.dirtyTiles = n;
  }
  inline void mixRow(uint32_t hh, int ty, int tx0, int tx1) {
    uint32_t* row = hash_ + ty * tx_;
    for (int tx = tx0; tx <= tx1; ++tx) row[tx] = (row[tx] ^ hh) * 16777619u;
  }
  // Mix a call's hash only into the tiles its pixels can actually reach, not into every tile of its bounding box. A tile that no
  // pixel of the call can touch keeps the hash it would have without the call, so its hash differs between frames only if its
  // pixels can. Big outlines and diagonal strokes (a rotating ring, a long thick line = two thin triangles) have huge bounding boxes
  // but touch few tiles; hashing the box marked hundreds of unchanged tiles dirty (NEON KAOS: 520 of 900 for a few moving rings).
  // Conservative on purpose: every shape is widened by kPad pixels (the rasterisers of the host and of M5GFX differ by about 1 px).
  static constexpr int kPad = 2;
  // x extent (min, max) of the segment p-q inside the horizontal slab ya..yb; false if the segment does not reach it
  static bool slabX(float px, float py, float qx, float qy, float ya, float yb, float& mn, float& mx) {
    if ((py < ya && qy < ya) || (py > yb && qy > yb)) return false;
    float t0 = 0.f, t1 = 1.f, dy = qy - py;
    if (dy != 0.f) {
      float ta = (ya - py) / dy, tb = (yb - py) / dy;
      if (ta > tb) { float t = ta; ta = tb; tb = t; }
      if (ta > t0) t0 = ta;
      if (tb < t1) t1 = tb;
    }
    float xa = px + (qx - px) * t0, xb = px + (qx - px) * t1;
    if (xa > xb) { float t = xa; xa = xb; xb = t; }
    if (xa < mn) mn = xa;
    if (xb > mx) mx = xb;
    return true;
  }
  void mixShape(uint32_t hh, int type, int a, int b, int x0, int y0, int tx0, int tx1, int ty0, int ty1, int v0, int v1, int v2, int v3, int v4, int v5) {
    (void)x0; (void)y0;
    const bool tri = type == P_TRI, line = type == P_LINE;
    if (tri || line) {
      float xs[3] = {(float)v0, (float)v2, (float)v4}, ys[3] = {(float)v1, (float)v3, (float)v5};
      const int n = tri ? 3 : 2;
      for (int ty = ty0; ty <= ty1; ++ty) {
        float ya = (float)(ty * kTile - kPad), yb = (float)(ty * kTile + kTile - 1 + kPad), mn = 1e9f, mx = -1e9f;
        bool any = false;
        for (int i = 0; i < n; ++i) { int j = (i + 1) % n; if (n == 2 && i == 1) break; any |= slabX(xs[i], ys[i], xs[j], ys[j], ya, yb, mn, mx); }
        if (!any) continue;
        int lo = (int)floorf((mn - kPad) / kTile), hi = (int)floorf((mx + kPad) / kTile);
        if (lo < tx0) lo = tx0;
        if (hi > tx1) hi = tx1;
        if (lo <= hi) mixRow(hh, ty, lo, hi);
      }
      return;
    }
    if (type == P_CIRCLE && a == 1) {  // outline: tiles whose nearest point is within r+pad and farthest point is beyond r-pad
      const float cx = (float)v0, cy = (float)v1, ro = (float)v2 + kPad, ri = (float)v2 - kPad;
      const float ro2 = ro * ro, ri2 = ri > 0 ? ri * ri : -1.f;
      for (int ty = ty0; ty <= ty1; ++ty) {
        float ny = cy < ty * kTile ? ty * kTile - cy : (cy > ty * kTile + kTile - 1 ? cy - (ty * kTile + kTile - 1) : 0.f);
        float fy = fmaxf(fabsf(cy - ty * kTile), fabsf(cy - (ty * kTile + kTile - 1)));
        for (int tx = tx0; tx <= tx1; ++tx) {
          float nx = cx < tx * kTile ? tx * kTile - cx : (cx > tx * kTile + kTile - 1 ? cx - (tx * kTile + kTile - 1) : 0.f);
          float fx = fmaxf(fabsf(cx - tx * kTile), fabsf(cx - (tx * kTile + kTile - 1)));
          if (nx * nx + ny * ny > ro2 || fx * fx + fy * fy < ri2) continue;
          uint32_t& h = hash_[ty * tx_ + tx];
          h = (h ^ hh) * 16777619u;
        }
      }
      return;
    }
    const bool outlineRect = (type == P_RECT && a == 1) || (type == P_RRECT && b == 1);
    if (outlineRect) {  // 1 px border: tiles wholly inside the rectangle (shrunk by the pad) are untouched
      const int ix0 = v0 + kPad + 1, iy0 = v1 + kPad + 1, ix1 = v0 + v2 - 1 - kPad - 1, iy1 = v1 + v3 - 1 - kPad - 1;
      for (int ty = ty0; ty <= ty1; ++ty)
        for (int tx = tx0; tx <= tx1; ++tx) {
          bool inside = tx * kTile >= ix0 && ty * kTile >= iy0 && tx * kTile + kTile - 1 <= ix1 && ty * kTile + kTile - 1 <= iy1;
          if (inside) continue;
          uint32_t& h = hash_[ty * tx_ + tx];
          h = (h ^ hh) * 16777619u;
        }
      return;
    }
    for (int ty = ty0; ty <= ty1; ++ty) mixRow(hh, ty, tx0, tx1);
  }
  // One drawing call. Returns whether the call must be executed on the target right now (full-draw mode only).
  inline bool rec(int type, int x, int y, int w, int h, uint16_t col, int a, int b, int c, int v0 = 0, int v1 = 0, int v2 = 0, int v3 = 0, int v4 = 0,
                  int v5 = 0, float f0 = 0, float f1 = 0) {
    int x0 = x - 1 < 0 ? 0 : x - 1, y0 = y - 1 < 0 ? 0 : y - 1, x1 = x + w, y1 = y + h;  // 1 px margin for the rasteriser's edge pixels
    if (x1 > w_ - 1) x1 = w_ - 1;
    if (y1 > h_ - 1) y1 = h_ - 1;
    if (x1 < x0 || y1 < y0) return false;
    ++st_.calls[type];
    st_.area[type] += (uint32_t)((x1 - x0 + 1) * (y1 - y0 + 1));
    ++st_.secCalls[sec_];
    st_.secArea[sec_] += (uint32_t)((x1 - x0 + 1) * (y1 - y0 + 1));
    if (type == P_TRI) ++st_.secTri[sec_];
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
    if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) >= 6) {
      mixShape(hh, type, a, b, x0, y0, tx0, tx1, ty0, ty1, v0, v1, v2, v3, v4, v5);
    } else {
      for (int ty = ty0; ty <= ty1; ++ty) mixRow(hh, ty, tx0, tx1);
    }
    if (mode_ == M_RECORD) {
      if (ncmd_ < cap_) {
        Cmd& m = cmds_[ncmd_++];
        m.type = (uint8_t)type; m.col = col; m.bx0 = (int16_t)x0; m.by0 = (int16_t)y0; m.bx1 = (int16_t)x1; m.by1 = (int16_t)y1;
        m.v[0] = (int16_t)v0; m.v[1] = (int16_t)v1; m.v[2] = (int16_t)v2; m.v[3] = (int16_t)v3; m.v[4] = (int16_t)v4; m.v[5] = (int16_t)v5;
        m.f0 = f0; m.f1 = f1; m.da = (int8_t)(a & 0x7F); m.db = (int8_t)(b & 0x7F);
      } else {
        overflow_ = true;
      }
      return false;
    }
    return true;
  }

  // Group the changed tiles into at most maxRects pixel rectangles. Connected groups of changed tiles (1 tile of slack) get a
  // bounding box; a box that is mostly empty (area > 2x the changed tiles inside) is split, recursively, along an empty row /
  // column (or its middle); if more than maxRects remain, one box around everything. A panel flush costs in proportion to
  // the box it covers, so scattered changes go out as several small flushes instead of one big one.
 public:
  struct PixRect { int x0, y0, x1, y1; };
 private:
  struct TR { int x0, y0, x1, y1; };  // in tiles
  int dirtyIn(const TR& r) const {
    int c = 0;
    for (int ty = r.y0; ty <= r.y1; ++ty) for (int tx = r.x0; tx <= r.x1; ++tx) c += dirty_[ty * tx_ + tx] ? 1 : 0;
    return c;
  }
  bool rowClean(const TR& r, int ty) const { for (int tx = r.x0; tx <= r.x1; ++tx) if (dirty_[ty * tx_ + tx]) return false; return true; }
  bool colClean(const TR& r, int tx) const { for (int ty = r.y0; ty <= r.y1; ++ty) if (dirty_[ty * tx_ + tx]) return false; return true; }
  TR trim(const TR& r) const {
    TR t = {tx_, ty_, -1, -1};
    for (int ty = r.y0; ty <= r.y1; ++ty) for (int tx = r.x0; tx <= r.x1; ++tx)
      if (dirty_[ty * tx_ + tx]) { if (tx < t.x0) t.x0 = tx; if (tx > t.x1) t.x1 = tx; if (ty < t.y0) t.y0 = ty; if (ty > t.y1) t.y1 = ty; }
    return t;
  }
 public:
  int clusterDirty(PixRect* out, int maxRects) const {
    static_assert(kTiles <= 1024, "label array");
    int lab[kTiles];
    for (int i = 0; i < nt_; ++i) lab[i] = dirty_[i] ? 0 : -1;
    TR comp[64]; int nc = 0;
    int stack[kTiles];
    for (int i = 0; i < nt_ && nc < 64; ++i) {
      if (lab[i] != 0) continue;
      int sp = 0; stack[sp++] = i; lab[i] = 1;
      TR r = {tx_, ty_, -1, -1};
      while (sp) {
        int t = stack[--sp];
        int tx = t % tx_, ty = t / tx_;
        if (tx < r.x0) r.x0 = tx;
        if (tx > r.x1) r.x1 = tx;
        if (ty < r.y0) r.y0 = ty;
        if (ty > r.y1) r.y1 = ty;
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            int nx = tx + dx, ny = ty + dy;
            if (nx < 0 || ny < 0 || nx >= tx_ || ny >= ty_) continue;
            int ni = ny * tx_ + nx;
            if (lab[ni] == 0) { lab[ni] = 1; stack[sp++] = ni; }
          }
      }
      comp[nc++] = r;
    }
    TR work[96]; int nw = 0;
    for (int i = 0; i < nc; ++i) work[nw++] = comp[i];
    for (int i = 0; i < nt_; ++i)
      if (lab[i] == 0) {  // more groups than we keep: one box around every changed tile
        PixRect all = {bx0_ * kTile, by0_ * kTile, (bx1_ + 1) * kTile - 1, (by1_ + 1) * kTile - 1};
        if (all.x1 > w_ - 1) all.x1 = w_ - 1;
        if (all.y1 > h_ - 1) all.y1 = h_ - 1;
        out[0] = all;
        return 1;
      }
    TR done[192]; int nd = 0;
    while (nw > 0) {
      TR r = work[--nw];
      int cnt = dirtyIn(r), area = (r.x1 - r.x0 + 1) * (r.y1 - r.y0 + 1);
      if (area <= 2 * cnt || area <= 2 || nd >= 60 || nw >= 90) { done[nd++] = r; continue; }
      bool alongY = (r.y1 - r.y0) >= (r.x1 - r.x0);
      int lo = alongY ? r.y0 : r.x0, hi = alongY ? r.y1 : r.x1;
      if (hi <= lo) { done[nd++] = r; continue; }
      int best = -1, bestD = 1 << 20;
      for (int c = lo + 1; c < hi; ++c) {  // an empty line near the middle
        bool clean = alongY ? rowClean(r, c) : colClean(r, c);
        int d = abs(2 * c - (lo + hi));
        if (clean && d < bestD) { best = c; bestD = d; }
      }
      TR a = r, b = r;
      if (best >= 0) {  // cut out the empty line
        if (alongY) { a.y1 = best - 1; b.y0 = best + 1; } else { a.x1 = best - 1; b.x0 = best + 1; }
      } else {          // no empty line: halve
        int mid = (lo + hi) / 2;
        if (alongY) { a.y1 = mid; b.y0 = mid + 1; } else { a.x1 = mid; b.x0 = mid + 1; }
      }
      work[nw++] = a; work[nw++] = b;
    }
    int n = 0;
    PixRect pr[192];
    for (int i = 0; i < nd && n < 192; ++i) {
      TR t = trim(done[i]);
      if (t.x1 < 0) continue;
      int x1 = (t.x1 + 1) * kTile - 1, y1 = (t.y1 + 1) * kTile - 1;
      pr[n++] = {t.x0 * kTile, t.y0 * kTile, x1 > w_ - 1 ? w_ - 1 : x1, y1 > h_ - 1 ? h_ - 1 : y1};
    }
    if (n > maxRects) {
      PixRect all = {w_, h_, -1, -1};
      for (int i = 0; i < n; ++i) {
        if (pr[i].x0 < all.x0) all.x0 = pr[i].x0;
        if (pr[i].y0 < all.y0) all.y0 = pr[i].y0;
        if (pr[i].x1 > all.x1) all.x1 = pr[i].x1;
        if (pr[i].y1 > all.y1) all.y1 = pr[i].y1;
      }
      pr[0] = all; n = 1;
    }
    for (int i = 0; i < n; ++i) out[i] = pr[i];
    return n;
  }

 private:
  void replayDirty() {
    PixRect rs[16];
    int n = clusterDirty(rs, 16);
    const bool band = strips();
    for (int i = 0; i < n; ++i) { if (band) replayBands(rs[i].x0, rs[i].y0, rs[i].x1, rs[i].y1); else replay(rs[i].x0, rs[i].y0, rs[i].x1, rs[i].y1, true); }
  }

  // Execute the recorded calls that touch the rectangle (x0,y0)-(x1,y1) (pixels, inclusive) on `g`. `clip` = skip calls outside.
  // `rectFill` = the fillScreen call becomes a fill of the rectangle (the target is clipped to it).
  void run(Gfx& g, int x0, int y0, int x1, int y1, bool clip, bool rectFill) {
    for (int i = 0; i < ncmd_; ++i) {
      const Cmd& m = cmds_[i];
      if (clip && (m.bx1 < x0 || m.bx0 > x1 || m.by1 < y0 || m.by0 > y1)) { ++st_.skipped; continue; }
      ++st_.executed;
      const int16_t* v = m.v;
      switch (m.type) {
        case P_SCREEN: if (rectFill) g.fillRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, m.col); else g.fillScreen(m.col); break;
        case P_PIXEL: g.drawPixel(v[0], v[1], m.col); break;
        case P_LINE: g.drawLine(v[0], v[1], v[2], v[3], m.col); break;
        case P_RECT: if (m.da) g.drawRect(v[0], v[1], v[2], v[3], m.col); else g.fillRect(v[0], v[1], v[2], v[3], m.col); break;
        case P_RRECT: if (m.db) g.drawRoundRect(v[0], v[1], v[2], v[3], v[4], m.col); else g.fillRoundRect(v[0], v[1], v[2], v[3], v[4], m.col); break;
        case P_CIRCLE: if (m.da) g.drawCircle(v[0], v[1], v[2], m.col); else g.fillCircle(v[0], v[1], v[2], m.col); break;
        case P_TRI: g.fillTriangle(v[0], v[1], v[2], v[3], v[4], v[5], m.col); break;
        case P_ARC: g.fillArc(v[0], v[1], v[2], v[3], m.f0, m.f1, m.col); break;
      }
    }
  }

  // Direct replay into the target, clipped to the rectangle (used when there is no band buffer).
  void replay(int x0, int y0, int x1, int y1, bool clip) {
    ++st_.rects;
    in_.beginBatch();
    if (clip) in_.setClip(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    st_.pushPx += (uint32_t)(x1 - x0 + 1) * (uint32_t)(y1 - y0 + 1);
    ++st_.pushRects;
    run(in_, x0, y0, x1, y1, clip, clip);
    if (clip) in_.clearClip();
    in_.endBatch();  // the device flushes just this rectangle
  }

  // Band replay: the rectangle is cut into bands of as many lines as the work buffer holds; each band gets the recorded calls
  // that touch it (everything else is clipped by the work buffer's edges), then is copied to the target. One flush for the rectangle.
  void replayBands(int x0, int y0, int x1, int y1) {
    const int w = x1 - x0 + 1, rows = in_.bandPixels() / w;
    if (rows < 1) { replay(x0, y0, x1, y1, true); return; }
    ++st_.rects;
    st_.pushPx += (uint32_t)w * (uint32_t)(y1 - y0 + 1);
    ++st_.pushRects;
    in_.beginBatch();
    for (int y = y0; y <= y1; y += rows) {
      int bh = y1 - y + 1 < rows ? y1 - y + 1 : rows;
      uint32_t t = now();
      Gfx* g = in_.bandOpen(x0, y, w, bh);
      if (!g) continue;
      run(*g, x0, y, x1, y + bh - 1, true, true);
      uint32_t t2 = now();
      in_.bandClose();
      uint32_t t3 = now();
      st_.bandDrawUs += t2 - t; st_.bandCopyUs += t3 - t2; ++st_.bands;
    }
    in_.endBatch();
  }
  static_assert(sizeof(Cmd) <= kCmdBytes, "kCmdBytes too small");
  Gfx& in_;
  uint32_t (*clock_)();
  int w_, h_, tx_, ty_, nt_;  // picture size in pixels / tiles
  Mode mode_ = M_FULL;
  Cmd* cmds_ = nullptr;
  int cap_ = 0, ncmd_ = 0;
  bool overflow_ = false;
  uint32_t hash_[kTiles], prev_[kTiles];
  bool dirty_[kTiles] = {};
  bool havePrev_ = false, strip_ = true;
  int fullEvery_ = 180;
  int lastDirty_, sinceFull_ = 0, bx0_ = 0, by0_ = 0, bx1_ = -1, by1_ = -1;
  uint32_t mark_ = 0;
  Stats st_;
};

}  // namespace cw
