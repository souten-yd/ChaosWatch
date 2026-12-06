// ChaosWatch UI - shared drawing toolkit used by every theme.
//
// Everything here draws ONLY through cw::Gfx primitives so that the device
// (M5Canvas) and the host simulator (SoftGfx) produce the same picture.
//
// PERF NOTES (466x466 RGB565 canvas in PSRAM, ESP32-S3 @ 240 MHz):
//  * Arcs are built from short triangle strips (arcFill) instead of
//    Gfx::fillArc: cost is proportional to the pixels actually filled and the
//    drawn shape matches the layout hit-tests exactly.
//  * Trig goes through a 1024-entry lookup table (fsin/fcos) - sinf/cosf are
//    the most expensive calls a frame makes otherwise.
//  * No per-pixel loops, no read-back / alpha: "glow" and "ghost" colours are
//    pre-blended against the theme background with blend565().
#pragma once
#include <math.h>
#include <stdint.h>
#include "app/UiModel.h"
#include "gfx/Gfx.h"
#include "ui/Ui.h"

namespace cw {
namespace ui {

typedef uint16_t Col;
struct Frame;
constexpr float kPi = 3.14159265f;
constexpr float kD2R = kPi / 180.f;
constexpr float CX = (float)layout::kCX, CY = (float)layout::kCY;

constexpr Col hex(uint32_t v) { return rgb565((uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v); }
inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float fract(float x) { return x - floorf(x); }
inline Col mix(Col a, Col b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  return blend565(a, b, (uint8_t)(t * 255.f));
}
Col hsv(float h, float s, float v);  // h 0..1 (wraps)

// easing
inline float easeOut(float t) { t = 1 - clamp01(t); return 1 - t * t * t; }
inline float easeIn(float t) { t = clamp01(t); return t * t * t; }
inline float easeInOut(float t) { t = clamp01(t); return t * t * (3 - 2 * t); }
inline float easeBack(float t) { float u = clamp01(t) - 1; return 1 + 2.70158f * u * u * u + 1.70158f * u * u; }
inline float tri(float x) { x = fract(x); return x < 0.5f ? x * 2 : 2 - 2 * x; }  // 0..1..0

// deterministic hash noise (animation must be a pure function of the model)
uint32_t hash32(uint32_t x);
inline float hashf(uint32_t x) { return (float)(hash32(x) & 0xFFFF) * (1.f / 65535.f); }

// table trig, degrees
float fsin(float deg);
inline float fcos(float deg) { return fsin(deg + 90.f); }

struct V2 { float x, y; };
inline V2 polar(float r, float deg, float cx = CX, float cy = CY) { return {cx + r * fcos(deg), cy + r * fsin(deg)}; }

// ---------------------------------------------------------------- primitives
void wline(Gfx& g, float x0, float y0, float x1, float y1, float w, Col c);  // thick line
void quad(Gfx& g, V2 a, V2 b, V2 c, V2 d, Col col);
void rectf(Gfx& g, float x, float y, float w, float h, Col c);
void rectLine(Gfx& g, float x, float y, float w, float h, Col c);
void disc(Gfx& g, float x, float y, float r, Col c);
void circ(Gfx& g, float x, float y, float r, Col c);
void arcFill(Gfx& g, float cx, float cy, float r0, float r1, float a0, float a1, Col c);  // a1 >= a0
void arcLine(Gfx& g, float cx, float cy, float r, float a0, float a1, Col c, float w = 1);
// Loop progress ring from -90 degrees to -90 + 360 * pos, returns the end angle. CALM frames: pos in 10 degree steps and the arc built from
// 30 degree pieces, so only the last piece changes while the loop advances (one arc call per frame rebuilt every segment of it).
float loopArc(const Frame& f, float r, float pos, Col c, float w);
void dashRing(Gfx& g, float cx, float cy, float r, float dashDeg, float gapDeg, float phase, Col c, float w = 1);
void dashLine(Gfx& g, float x0, float y0, float x1, float y1, float dash, float gap, float phase, Col c, float w = 1);
void ngon(Gfx& g, float cx, float cy, float r, int n, float rot, Col c, float w = 1);  // outline
void ellipseFill(Gfx& g, float cx, float cy, float rx, float ry, Col c);
void arrowHead(Gfx& g, float x, float y, float dirDeg, float len, Col c);

// ------------------------------------------------------------------- fonts
// 5x7 pixel font (A-Z 0-9 and symbols). y is the TOP of the glyph cell.
float pixWidth(const char* s, float sc);
void pixText(Gfx& g, float x, float y, const char* s, float sc, Col c, int align = -1);  // -1 left 0 centre 1 right
// Text bent around the watch centre. deg = centre angle, r = radius of the
// glyph mid-line. flip=true keeps glyph tops towards the centre (6 o'clock).
void pixArc(Gfx& g, float r, float deg, const char* s, float sc, Col c, bool flip = false);
// 90-degree rotated text (dir +1 = reads top->bottom, -1 = bottom->top), (x,y) = centre.
void pixTextV(Gfx& g, float x, float y, const char* s, float sc, Col c, int dir);

// 7/14-segment font with optional ghosted (unlit) segments.
struct SegFont {
  float w = 18, h = 30;  // glyph cell
  float th = 4;          // segment thickness
  float gap = 5;         // cell spacing
  float slant = 0;       // shear: x offset per unit of height (0.12 = italic)
  Col on = 0xFFFF, ghost = 0;
  Col ghostIn = 0;       // ghost of the inner (diagonal / centre) segments - usually fainter
  bool showGhost = false;
  bool lines = false;    // draw segment skeleton as strokes (vector themes)
  bool seven = false;    // ghost only the classic 7 segments (digit windows)
};
float segWidth(const SegFont& f, const char* s);
void segText(Gfx& g, float x, float y, const char* s, const SegFont& f, int align = -1);

// ----------------------------------------------------------------- frame ctx
// Everything a theme needs for one frame, derived purely from the model.
struct Frame {
  Gfx& g;
  const UiModel& m;
  bool stepped;
  bool calm;    // KAOS / SAMPLE / PADS in smooth motion: decorative clock + audio values advance in coarse steps (see Frame::Frame)
  uint32_t t;   // animation clock in ms (quantized to 125 ms when STEPPED)
  float sec;    // t in seconds
  float secS;   // slow decorative clock: 200 ms steps in CALM views (slow background motion moves a fraction of a pixel per frame), else == sec
  int tick;     // t / 125
  float beat;   // beat phase 0..1 (4 coarse steps when STEPPED)
  float kick;   // 1 on the beat, decaying to 0
  float level;  // output level (quantized when STEPPED)
  float tx, ty; // touch in px (snapped to the segment grid when STEPPED)
  float toast;  // 0..1 progress of the toast, <0 = no toast
  Frame(Gfx& g, const UiModel& m);
  float q(float v, int levels) const;  // quantize a 0..1 value when STEPPED
  float snap(float px, float grid = 18.f) const;
  bool blink(uint32_t periodMs) const { return (t % periodMs) < periodMs / 2; }
  // trail point i -> px position + life (1 fresh .. 0 gone). false if expired.
  bool trail(int i, float& x, float& y, float& life) const;
  float spec(int band) const;  // spectrum band (quantized when STEPPED)
  float flash(int pad) const;  // pad flash 0..1 (3 levels when STEPPED)
};

// --------------------------------------------------------------- shared text
const char* noteName(int midi, char* buf);  // "C#4", "--" when none
const char* fmtInt(int v, int width, bool zeroPad, char* buf);
const char* modeName(Mode m);

// --------------------------------------------------------------- geometry
// (drawing side of layout:: - see Ui.h for the hit-test constants)
inline float ringDeg(int i) { return -90.f + 90.f * i; }  // centre angle of ring button i
inline float stepDeg(int s) { return -45.f + 90.f * (s / 4) + ((s % 4) - 1.5f) * layout::kStepPitchDeg; }
// pad sector: ring 0 = outer (pads 0..7), ring 1 = inner (pads 8..15)
struct PadGeo { float r0, r1, a0, a1, amid, rmid; };
PadGeo padGeo(int pad);

// ---------------------------------------------------------------------- pen
// Tiny transform + style helper used by the pictograms so the same character
// can be drawn solid (LCD / print) or as a wireframe (vector themes), scaled,
// leaned, squashed and mirrored.
struct Pen {
  Gfx& g;
  float ox, oy;        // origin in px
  float s = 1;         // uniform scale (local unit -> px)
  float kx = 1, ky = 1;  // squash & stretch
  float rot = 0;       // degrees, clockwise
  Col ink = 0xFFFF;    // figure colour
  Col paper = 0;       // cut-out colour (eyes etc.)
  bool wire = false;   // outline only
  float lw = 1;        // wire stroke px
  Pen(Gfx& g_, float x, float y, float s_, Col ink_, Col paper_) : g(g_), ox(x), oy(y), s(s_), ink(ink_), paper(paper_) {}
  V2 at(float u, float v) const;
  void line(float u0, float v0, float u1, float v1, float w) const;      // ink stroke, w in local units
  void ell(float u, float v, float ru, float rv) const;                   // ink body
  void hole(float u, float v, float ru, float rv) const;                  // paper cut-out
  void box(float u, float v, float w, float h) const;                     // ink box (top-left)
  void holeBox(float u, float v, float w, float h) const;
  void tri(float u0, float v0, float u1, float v1, float u2, float v2) const;
  void arc(float u, float v, float r, float a0, float a1, float w) const; // ink arc stroke
  void dot(float u, float v, float r) const;                              // always solid ink
  void cut(float u0, float v0, float u1, float v1, float w) const;        // paper stroke (skipped in wire mode)
};

}  // namespace ui
}  // namespace cw
