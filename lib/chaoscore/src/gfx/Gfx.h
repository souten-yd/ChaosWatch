// ChaosWatch - portable drawing interface.
//
// The UI only draws through this interface so the exact same rendering code
// runs on the device (backed by an M5Canvas in PSRAM) and on the host
// simulator (backed by a software rasterizer that writes PNG screenshots).
//
// Conventions (match M5GFX):
//  * Colors are RGB565.
//  * Angles are in degrees, 0 = 3 o'clock, increasing CLOCKWISE (screen y is down).
//  * fillArc fills the ring between radii r0 and r1 (order irrelevant) from
//    angle a0 to a1 going clockwise (a1 may be < a0, it wraps through 360).
//  * Everything outside the drawable area is clipped.
#pragma once
#include <stdint.h>

namespace cw {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Linear blend of two RGB565 colors, t in 0..255 (0 = a, 255 = b).
inline uint16_t blend565(uint16_t a, uint16_t b, uint8_t t) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int r = ar + (((br - ar) * t) >> 8);
  int g = ag + (((bg - ag) * t) >> 8);
  int bl = ab + (((bb - ab) * t) >> 8);
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

// Which part of the picture is being drawn (for the device's per-section timing in [stat]; no effect on pixels).
enum GfxSection : int { SEC_CONTENT = 0, SEC_TEXT, SEC_RING, SEC_PLAY, SEC_BG, SEC_SPEC, SEC_FIG, SEC_TRAIL, SEC_COUNT };

class Gfx {
 public:
  virtual ~Gfx() {}
  // Enter a section, returns the previous one (use SectionScope).
  int section(int id) { int o = sec_; sec_ = id; if (o != id) onSection(o, id); return o; }
  virtual void onSection(int from, int to) { (void)from; (void)to; }
  virtual int width() const = 0;
  virtual int height() const = 0;

  virtual void fillScreen(uint16_t c) = 0;
  virtual void drawPixel(int x, int y, uint16_t c) = 0;
  virtual void drawLine(int x0, int y0, int x1, int y1, uint16_t c) = 0;
  virtual void fillRect(int x, int y, int w, int h, uint16_t c) = 0;
  virtual void drawRect(int x, int y, int w, int h, uint16_t c) = 0;
  virtual void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) = 0;
  // 1 px outline of a rounded rectangle (cheap: only the perimeter is written). Default = square outline.
  virtual void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) { (void)r; drawRect(x, y, w, h, c); }
  virtual void drawCircle(int x, int y, int r, uint16_t c) = 0;
  virtual void fillCircle(int x, int y, int r, uint16_t c) = 0;
  virtual void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) = 0;
  virtual void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) = 0;
  // Restrict all drawing to a rectangle (used by the retained-mode frame, see TileGfx.h). Default: no clipping support.
  virtual void setClip(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
  virtual void clearClip() {}
  // A group of drawing calls that the device flushes to the panel as one unit (the flush covers what was drawn inside).
  virtual void beginBatch() {}
  virtual void endBatch() {}
  // Band (strip) rendering, see TileGfx.h. A target that has a small fast work buffer (device: internal RAM) offers it here:
  //   bandPixels()        capacity in pixels (0 = not supported)
  //   bandOpen(x,y,w,h)   w*h <= bandPixels(). Returns a Gfx that draws in PICTURE coordinates into a work buffer that covers
  //                       exactly that rectangle (the buffer starts black; everything outside the rectangle is clipped).
  //   bandClose()         copies the finished buffer to (x,y) of this target, line by line (inside beginBatch..endBatch).
  virtual int bandPixels() const { return 0; }
  virtual Gfx* bandOpen(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; return nullptr; }
  virtual void bandClose() {}

 protected:
  int sec_ = SEC_CONTENT;
};

struct SectionScope {
  Gfx& g; int prev;
  SectionScope(Gfx& g_, int id) : g(g_), prev(g_.section(id)) {}
  ~SectionScope() { g.section(prev); }
};

}  // namespace cw
