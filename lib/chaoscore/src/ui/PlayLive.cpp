// ChaosWatch UI - faces of the STEP / HARP / KALIMBA modes and their effects.
//
// The faces share one layout in every theme (geometry from layout::, colours from PlayPal). The EFFECTS do not: each theme throws
// its own material - SEGMENT lights LCD bars that leave a ghost, CALC blinks LED lamps and feeds paper tape, GAMEWATCH switches
// dark sprites between a few fixed poses (birds land on the harp wires), NEON draws light streaks, BLUEPRINT adds construction
// lines and dimensions, VAPOR throws outlined triangles and sunset stripes, TERMINAL rains characters, PAPER scribbles with a
// pencil and blots ink, AURORA floats soft orbs and light curtains, CANDY bounces sweets with gravity.
// Original artwork (drawn from primitives; nothing is copied from a product, a game or a character).
//
// WEIGHT (the watch redraws only the 16x16 tiles whose drawing calls changed, see gfx/TileGfx.h):
//  * every effect is short (0.25 - 0.9 s) and stays within a few tiles of the place it belongs to; nothing here animates while
//    nobody plays, so an idle face costs exactly what it did before;
//  * a moving thing is drawn as its OWN small calls on top of the static picture (a bump running along a string, the cap of a
//    tine) - changing the arguments of a long call would redraw every tile that call touches;
//  * values that only need a few steps (string glow, trail width) are quantized, so their tiles change a few times, not per frame;
//  * effects are a pure function of the model: they are driven by the event times in UiModel (stepHitMs, harpHitMs, kalHitMs ...).
// host/plays_fx.cpp measures the changed tiles per scene and theme (ctest plays_fx_budget).
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

inline int I(float v) { return (int)lroundf(v); }
// Frame + fill with ONE area fill and a 2 px outline (as in PlayViews.cpp)
void rframe(Gfx& g, float x, float y, float w, float h, int r, Col c, Col inner, Col bg) {
  int ix = I(x), iy = I(y), iw = I(w), ih = I(h);
  if (iw > 4 && ih > 4 && inner != bg) g.fillRoundRect(ix + 1, iy + 1, iw - 2, ih - 2, r > 1 ? r - 1 : r, inner);
  g.drawRoundRect(ix, iy, iw, ih, r, c);
  if (iw > 4 && ih > 4) g.drawRoundRect(ix + 1, iy + 1, iw - 2, ih - 2, r > 1 ? r - 1 : r, c);
}
// always quantized (also in SMOOTH motion): a flash that fades in 3 steps redraws its tiles 3 times instead of every frame
inline float qz(float v, int levels) { return floorf(v * levels + 0.5f) / (float)levels; }
inline float qzUp(float v, int levels) { return ceilf(v * levels) / (float)levels; }

// ====================================================================== effect kit
struct Fx {
  const Frame& f; const PlayPal& p; Gfx& g; const UiModel& m; Theme th;
  Fx(const Frame& f_, const PlayPal& p_) : f(f_), p(p_), g(f_.g), m(f_.m), th(f_.m.theme) {}
  // ms since an event of the model (-1 = none / long gone). STEPPED motion advances in 125 ms steps (f.t), the LCD in 90 ms poses.
  float age(uint32_t at) const {
    if (!at) return -1.f;
    if (at > f.t) return at <= m.nowMs ? 0.f : -1.f;
    uint32_t a = f.t - at;
    if (a > 4000u) return -1.f;
    if (th == Theme::GAMEWATCH) a -= a % 90u;
    return (float)a;
  }
  // a colour on its way out: LCDs switch (lit -> ghost), the phosphor dims in steps, everything else fades into the background
  Col fade(Col c, float life) const {
    if (th == Theme::GAMEWATCH || th == Theme::SEGMENT) return life > 0.3f ? c : p.panel;
    if (th == Theme::TERMINAL) return life > 0.6f ? c : (life > 0.3f ? mix(p.bg, c, 0.55f) : p.line);
    return mix(p.bg, c, 0.2f + 0.8f * clamp01(life));
  }
  // PAPER: the unsteady hand. Fixed per mark (the theme re-draws its own lines 4x a second, and all of them on the same frame:
  // effects that joined in made that frame the heaviest one of the whole watch)
  float jit(uint32_t seed, float amp) const { return (hashf(seed * 2654435761u + 977u) - 0.5f) * 2.f * amp; }
  // themes whose background keeps moving on its own (rolling scan band, drifting ribbons): effects are thinned out there
  bool busy() const { return th == Theme::TERMINAL || th == Theme::AURORA; }
  Col pastel(Col c) const { return mix(p.panel, c, 0.5f); }  // CANDY: the inks of the palette as sweets
};

// The "rainbow" of the theme, k = 0..1
Col hue(const Fx& x, float k) {
  const PlayPal& p = x.p;
  k = clamp01(k);
  switch (x.th) {
    case Theme::NEON: return hsv(0.90f + k * 0.85f, 0.8f, 1.f);
    case Theme::SEGMENT: return hsv(0.05f + k * 0.85f, 0.9f, 1.f);
    case Theme::GAMEWATCH: return p.ink;
    case Theme::TERMINAL: return mix(p.trk[0], p.trk[2], tri(k));                      // green - amber - green
    case Theme::VAPOR: return k < 0.5f ? mix(p.trk[0], p.trk[2], k * 2.f) : mix(p.trk[2], p.trk[1], k * 2.f - 1.f);  // pink - yellow - cyan
    case Theme::AURORA: { float s = k * 2.99f; int i = (int)s; return mix(p.trk[i], p.trk[i + 1], s - (float)i); }  // green - teal - violet - pink
    case Theme::CANDY: return x.pastel(p.trk[(int)(k * 4.99f)]);
    default: return p.trk[(int)(k * 4.99f)];                                           // CALC / BLUEPRINT / PAPER: the 5 inks
  }
}

// One particle in the theme's material. life 1 (new) .. 0 (gone), dir = the way it travels, note = a music note where the theme
// has one (PAPER / GAMEWATCH / CANDY / NEON), otherwise the same spark.
void mote(const Fx& x, float px, float py, float life, float sz, Col c, uint32_t seed, float dir, bool note = false) {
  float dx = px - CX, dy = py - CY;
  if (life <= 0 || dx * dx + dy * dy > 193.f * 193.f) return;
  Gfx& g = x.g; const PlayPal& p = x.p;
  switch (x.th) {
    case Theme::SEGMENT: {  // an LCD bar; before it goes out it is a ghost segment
      bool hz = fabsf(fcos(dir)) > 0.7f;
      float l = sz * 1.9f;
      rectf(g, px - (hz ? l : 3.f) * 0.5f, py - (hz ? 3.f : l) * 0.5f, hz ? l : 3.f, hz ? 3.f : l, x.fade(c, life));
      break;
    }
    case Theme::CALC:  // an LED lamp in its socket
      disc(g, px, py, sz * 0.5f + 1.5f, p.keyB);
      disc(g, px, py, sz * 0.5f, life > 0.35f ? c : mix(p.keyB, c, 0.35f));
      break;
    case Theme::GAMEWATCH: {  // a dark LCD sprite on a coarse grid
      float qx = floorf(px / 4.f) * 4.f, qy = floorf(py / 4.f) * 4.f, s = sz * 0.6f;
      if (note) { Pen pen(g, qx, qy, sz * 0.26f, p.ink, p.bg); drawNote(pen); break; }
      quad(g, {qx, qy - s}, {qx + s, qy}, {qx, qy + s}, {qx - s, qy}, p.ink);
      break;
    }
    case Theme::NEON: {  // a streak of light with a white head
      Col cc = x.fade(c, life);
      if (note) { Pen pen(g, px, py, sz * 0.26f, cc, p.bg); pen.wire = true; pen.lw = 2.f; drawNote(pen); break; }
      V2 t = polar(sz * (0.8f + 1.6f * life), dir + 180.f, px, py);
      wline(g, t.x, t.y, px, py, 3.f, cc);
      g.fillRect(I(px) - 1, I(py) - 1, 2, 2, p.hot);
      break;
    }
    case Theme::BLUEPRINT: {  // a survey mark
      Col cc = x.fade(c, life);
      int ix = I(px), iy = I(py), s = (int)(sz * 0.6f) + 1;
      g.drawLine(ix - s, iy, ix + s, iy, cc); g.drawLine(ix, iy - s, ix, iy + s, cc);
      if (seed & 1) circ(g, px, py, (float)s - 1.f, cc);
      break;
    }
    case Theme::VAPOR:  // an outlined triangle that turns while it flies
      ngon(g, px, py, sz * 0.85f, 3, dir + (1.f - life) * 160.f, x.fade(c, life), 1.f);
      break;
    case Theme::TERMINAL: {  // a character on the 8 px text grid, flickering
      static const char kCh[] = "01*+#<>=";
      char s[2] = {kCh[(seed + (uint32_t)(life * 5.f)) & 7], 0};
      pixText(g, floorf(px / 8.f) * 8.f + 4.f, floorf(py / 8.f) * 8.f, s, sz > 6.5f ? 2.f : 1.5f, x.fade(life > 0.75f ? p.hot : c, life), 0);
      break;
    }
    case Theme::PAPER: {  // a pencil tick, now and then a blot of the stamp ink
      if (note) { Pen pen(g, px, py, sz * 0.26f, life > 0.4f ? p.ink : p.dim, p.bg); pen.wire = true; pen.lw = 1.6f; pen.rot = (hashf(seed + 5) - 0.5f) * 30.f; drawNote(pen); break; }
      if ((seed & 3) == 0) { disc(g, px, py, sz * 0.35f, x.fade(p.hot, life)); break; }
      V2 a = polar(sz * 0.8f, dir + 180.f + x.jit(seed, 14.f), px, py), b = polar(sz * 0.8f, dir + x.jit(seed + 1, 14.f), px, py);
      wline(g, a.x, a.y, b.x, b.y, 2.f, life > 0.45f ? c : mix(p.bg, c, 0.5f));
      break;
    }
    case Theme::AURORA:  // a soft orb
      disc(g, px, py, sz * 0.8f, mix(p.bg, c, 0.08f + 0.2f * life));
      disc(g, px, py, sz * 0.35f, mix(p.bg, c, 0.35f + 0.65f * life));
      break;
    default: {  // CANDY: a sweet with a highlight and a soft shadow
      float r = sz * (life < 0.25f ? 0.35f + life * 1.6f : 0.75f);
      if (note) { Pen pen(g, px, py, sz * 0.28f, c, p.panel); drawNote(pen); break; }
      disc(g, px + 1.f, py + 2.f, r, p.line);
      disc(g, px, py, r, c);
      if (r > 2.5f) disc(g, px - r * 0.3f, py - r * 0.35f, r * 0.25f, p.panel);
      break;
    }
  }
}

// n particles thrown from (ox, oy) into the fan dir +- spread; t = 0..1 of the effect. How they travel is the theme's habit.
void burst(const Fx& x, float ox, float oy, float t, int n, float reach, float dir, float spread, Col c, Col c2, uint32_t seed, bool note = false, float size = 1.f) {
  if (t < 0 || t >= 1 || n <= 0) return;
  if (x.busy() && n > 2) n = (n * 2 + 1) / 3;
  if (x.th == Theme::PAPER && n > 3) --n;  // its marks stay where they land: fewer read as many
  for (int i = 0; i < n; ++i) {
    uint32_t s = seed * 31u + (uint32_t)i * 7919u;
    float a = dir + ((i + 0.5f) / (float)n - 0.5f) * 2.f * spread + (hashf(s) - 0.5f) * spread * 0.4f;
    float far = reach * (0.55f + 0.45f * hashf(s + 1)), sz = (4.5f + 3.f * hashf(s + 2)) * size, life = 1.f - t;
    Col col = (i & 1) ? c2 : c;
    float px, py;
    switch (x.th) {
      case Theme::CANDY: {  // thrown, then gravity takes over
        float d = far * 1.15f * t;
        px = ox + d * fcos(a); py = oy + d * fsin(a) - reach * 0.35f * t + reach * 1.0f * t * t;
        life = 1.f - t * t * t;
        if (!note) col = x.pastel(col);
        break;
      }
      case Theme::AURORA: {  // drifts up, swaying
        float d = far * 0.6f * easeOut(t);
        px = ox + d * fcos(a) + 3.f * fsin(t * 400.f + i * 90.f); py = oy + d * fsin(a) - reach * 0.4f * t;
        break;
      }
      case Theme::GAMEWATCH: {  // three fixed stops
        float k = floorf(t * 3.f);
        float d = far * (k + 1.f) / 3.f;
        px = ox + d * fcos(a); py = oy + d * fsin(a);
        break;
      }
      case Theme::PAPER: {  // a splatter: the marks land one after the other and stay where they are
        if (t * 5.f < (float)i / (float)n) continue;
        px = ox + far * fcos(a); py = oy + far * fsin(a);
        break;
      }
      case Theme::BLUEPRINT: {  // construction rays growing from the point
        float d0 = far * 0.35f, d1 = far * (0.35f + 0.65f * easeOut(t * 1.6f));
        V2 p0 = polar(d0, a, ox, oy), p1 = polar(d1, a, ox, oy);
        x.g.drawLine(I(p0.x), I(p0.y), I(p1.x), I(p1.y), x.fade(col, life));
        px = p1.x; py = p1.y; sz = 3.f;
        if (i & 1) continue;
        break;
      }
      default: {
        float d = far * easeOut(t);
        px = ox + d * fcos(a); py = oy + d * fsin(a);
        break;
      }
    }
    mote(x, px, py, life, sz, col, s, a, note);
  }
}

// A ring growing from r0 to r1 around a point, in the theme's line work.
void ripple(const Fx& x, float cx, float cy, float t, float r0, float r1, Col c, uint32_t seed) {
  if (t < 0 || t >= 1) return;
  Gfx& g = x.g; const PlayPal& p = x.p;
  float r = lerp(r0, r1, x.th == Theme::CANDY ? easeBack(t) : easeOut(t));
  if (r < 2) return;
  Col cc = x.fade(c, 1.f - t);
  switch (x.th) {
    case Theme::SEGMENT:  // 8 straight LCD bars
      for (int i = 0; i < 8; ++i) {
        V2 a = polar(r, i * 45.f - 14.f, cx, cy), b = polar(r, i * 45.f + 14.f, cx, cy);
        wline(g, a.x, a.y, b.x, b.y, 3.f, cc);
      }
      break;
    case Theme::GAMEWATCH: case Theme::CALC:
      circ(g, cx, cy, r, cc); circ(g, cx, cy, r - 1.f, cc);
      break;
    case Theme::NEON:
      circ(g, cx, cy, r - 1.f, cc); circ(g, cx, cy, r, cc);
      circ(g, cx, cy, r + 1.f, mix(p.bg, c, 0.4f * (1.f - t)));
      if (t > 0.2f) circ(g, cx, cy, r * 0.55f, mix(p.bg, c, 0.45f * (1.f - t)));
      break;
    case Theme::BLUEPRINT: {  // a dashed construction circle with its centre mark
      dashRing(g, cx, cy, r, 16.f, 14.f, (float)(seed % 30u), cc, 1.f);
      int ix = I(cx), iy = I(cy);
      g.drawLine(ix - 4, iy, ix + 4, iy, cc); g.drawLine(ix, iy - 4, ix, iy + 4, cc);
      break;
    }
    case Theme::VAPOR:  // two diamonds
      ngon(g, cx, cy, r, 4, 0.f, cc, 2.f);
      ngon(g, cx, cy, r * 0.6f, 4, 0.f, x.fade(p.trk[1], 1.f - t), 1.f);
      break;
    case Theme::TERMINAL:  // a selection box
      rectLine(g, cx - r, cy - r, r * 2.f, r * 2.f, cc);
      break;
    case Theme::PAPER:  // a pencil circle that does not quite close
      for (int k = 0; k < 4; ++k) arcLine(g, cx, cy, r + x.jit(seed * 4u + (uint32_t)k, 1.6f), k * 90.f + 8.f, k * 90.f + 96.f, cc, 1.f);
      break;
    case Theme::AURORA:  // a soft halo
      circ(g, cx, cy, r + 2.f, mix(p.bg, c, 0.15f * (1.f - t))); circ(g, cx, cy, r + 1.f, mix(p.bg, c, 0.35f * (1.f - t)));
      circ(g, cx, cy, r, mix(p.bg, c, 0.9f * (1.f - t) + 0.1f));
      circ(g, cx, cy, r - 1.f, mix(p.bg, c, 0.35f * (1.f - t)));
      break;
    default:  // CANDY: a fat ring of icing that overshoots
      cc = x.pastel(c);
      circ(g, cx, cy, r, cc); circ(g, cx, cy, r - 1.f, cc); circ(g, cx, cy, r - 2.f, cc);
      break;
  }
}

// ============================================================================ STEP
// 16 sectors (12 o'clock, clockwise) x 6 pitch rows (low = near the hub). Static grid + the placed notes; the hand and the lit
// cell of the current step change only when the step changes. Effects: a placed note pops in, a note the hand passes bursts
// outwards, and every lap a ring leaves the hub (the showpiece).
// A long diagonal line is two big triangles whose bounding boxes cover many tiles; drawn as short pieces it only touches the tiles it
// really crosses. Used by the moving hand (and, to keep the clipped redraws small, by the static sector lines).
void radial(Gfx& g, float deg, float r0, float r1, float w, Col c) {
  int n = (int)((r1 - r0) / 20.f) + 1;
  for (int i = 0; i < n; ++i) {
    V2 a = polar(r0 + (r1 - r0) * i / n, deg), b = polar(r0 + (r1 - r0) * (i + 1) / n, deg);
    wline(g, a.x, a.y, b.x, b.y, w, c);
  }
}
Col stepRowCol(const PlayPal& p, int row) { return mix(p.trk[1], p.trk[3], row * (1.f / 7.f)); }
inline float stepMidDeg(int s) { return layout::stepStartDeg(s) + layout::kStepDeg * 0.5f; }
inline float stepMidR(int row) { return layout::kStepHubR + (row + 0.5f) * layout::kStepRowH; }
// a note cell; grow = px added (+) or taken away (-) on every side
void stepCell(Gfx& g, int s, int row, float grow, Col c) {
  float rm = stepMidR(row), half = layout::kStepRowH * 0.5f - 1.5f + grow;
  float ah = layout::kStepDeg * 0.5f - 1.4f + grow * 57.3f / rm;
  if (half < 1.f || ah < 0.5f) return;
  arcFill(g, CX, CY, rm - half, rm + half, stepMidDeg(s) - ah, stepMidDeg(s) + ah, c);
}

// The lap ring: one piece per step in use, leaving the hub for the rim.
void lapWave(const Fx& x, float t, int len) {
  Gfx& g = x.g; const PlayPal& p = x.p;
  float u = 1.f - (1.f - t) * (1.f - t);
  float r = lerp(layout::kStepHubR + 6.f, 190.f, u), life = 1.f - t;
  for (int s = 0; s < len; ++s) {
    float am = stepMidDeg(s);
    Col c = hue(x, (float)s / (float)len);
    switch (x.th) {
      case Theme::SEGMENT: case Theme::GAMEWATCH: {  // LCD: the ring jumps from row to row
        int row = (int)(t * kStepRows);
        if (row > kStepRows - 1) row = kStepRows - 1;
        arcFill(g, CX, CY, stepMidR(row) - 3.f, stepMidR(row) + 3.f, am - 4.f, am + 4.f, c);
        break;
      }
      case Theme::TERMINAL: {  // a ring of block cursors on the text grid
        V2 q = polar(r, am);
        if (hypotf(q.x - CX, q.y - CY) < 192.f) rectf(g, floorf(q.x / 8.f) * 8.f, floorf(q.y / 8.f) * 8.f, 6.f, 9.f, x.fade(s % 4 == 0 ? p.hot : c, life));
        break;
      }
      case Theme::BLUEPRINT:
        arcLine(g, CX, CY, r, am - 5.f, am + 5.f, x.fade(s % 4 == 0 ? p.hot : p.trk[0], life), 1.f);
        break;
      case Theme::PAPER:
        arcLine(g, CX, CY, r + x.jit(900u + (uint32_t)s, 2.f), am - 5.f, am + 5.f, life > 0.4f ? p.ink : p.dim, 1.f);
        if (s % 4 == 0) { V2 q = polar(r, am); disc(g, q.x, q.y, 2.5f, x.fade(p.hot, life)); }
        break;
      default: {
        V2 q = polar(r, am);
        mote(x, q.x, q.y, life, x.busy() ? 4.5f : 7.f + 4.f * life, c, (uint32_t)s * 977u + 3u, am);
        break;
      }
    }
  }
  if (t > 0.2f && !x.busy() && x.th != Theme::SEGMENT && x.th != Theme::GAMEWATCH && x.th != Theme::BLUEPRINT && x.th != Theme::PAPER) {  // a second, fainter ring follows between the pieces of the first
    float t2 = (t - 0.2f) / 0.8f, r2 = lerp(layout::kStepHubR + 6.f, 150.f, 1.f - (1.f - t2) * (1.f - t2));
    for (int s = 0; s < len; ++s) {
      float am = layout::stepStartDeg(s);
      V2 q = polar(r2, am);
      mote(x, q.x, q.y, (1.f - t2) * 0.6f, 4.f, hue(x, (s + 0.5f) / (float)len), (uint32_t)s * 31u + 9u, am);
    }
  }
  if (x.th == Theme::BLUEPRINT) {  // the radius, as a drawing would note it
    char b[10];
    snprintf(b, sizeof b, "R%d", (int)(r / 10.f) * 10);
    V2 q = polar(r - 12.f, -56.f);
    pixText(g, q.x, q.y - 5.f, b, 1.5f, x.fade(p.ink, life), 0);
  }
}

void stepView(const Fx& x) {
  Gfx& g = x.g; const UiModel& m = x.m; const PlayPal& p = x.p;
  const int len = m.stepLen == 8 ? 8 : 16;
  const Col off = mix(p.bg, p.line, 0.45f);
  // grid: row circles + sector lines (the second half is dimmed when only 8 steps are used)
  for (int k = 0; k <= kStepRows; ++k) circ(g, CX, CY, (float)(layout::kStepHubR + k * layout::kStepRowH), k == 0 || k == kStepRows ? p.line : off);
  for (int s = 0; s < 16; ++s) {
    radial(g, layout::stepStartDeg(s), (float)layout::kStepHubR, (float)(layout::kStepHubR + kStepRows * layout::kStepRowH), 1, s % 4 == 0 ? p.line : off);
  }
  // cell dots + placed notes
  const int cur = m.stepPlaying ? m.stepPos : -1;
  const float hitAge = cur >= 0 ? x.age(m.stepHitMs) : -1.f;
  for (int s = 0; s < 16; ++s) {
    float am = stepMidDeg(s);
    bool used = s < len;
    for (int r = 0; r < kStepRows; ++r) {
      bool on = m.stepRow[s] == r + 1;
      if (on) {
        Col c = !used ? mix(p.bg, stepRowCol(p, r), 0.35f) : (s == cur ? mix(stepRowCol(p, r), p.hot, 0.85f) : stepRowCol(p, r));
        float grow = 0;
        float ea = x.age(m.stepEditMs[s]);
        if (ea >= 0 && ea < 260.f) { float k = easeBack(ea / 260.f) - 1.f; grow = k < 0 ? k * 11.f : k * 40.f; }  // pops in: tiny -> too big -> its size
        else if (s == cur && hitAge >= 0 && hitAge < 70.f) grow = 2.5f;                                         // swells as the hand reaches it
        stepCell(g, s, r, grow, c);
      } else if (used) {
        V2 c = polar(stepMidR(r), am);
        disc(g, c.x, c.y, 1.5f, mix(p.bg, p.dim, 0.5f));
      }
    }
  }
  // ---- effects
  const float stepMs = 15000.f / fmaxf(40.f, m.bpm);
  float lapAge = -1.f;
  if (cur >= 0 && hitAge >= 0) {
    lapAge = x.age(m.stepLapMs);
    const float lapMs = x.busy() ? 420.f : 560.f;
    if (lapAge >= 0 && lapAge < lapMs) lapWave(x, lapAge / lapMs, len);
    // the notes the hand has just passed burst outwards (this step and the two before it)
    for (int k = 2; k >= 0; --k) {
      float a = hitAge + k * stepMs;
      if (a >= 340.f || (float)(m.stepHitMs - m.stepPlayMs) < k * stepMs - 20.f) continue;
      int s = ((cur - k) % len + len) % len, r = m.stepRow[s] - 1;
      if (r < 0) continue;
      bool beat = s % 4 == 0;
      V2 c = polar(stepMidR(r), stepMidDeg(s));
      Col rc = hue(x, r * 0.2f);
      if (beat || !x.busy()) ripple(x, c.x, c.y, a / 240.f, 8.f, beat ? 30.f : 21.f, beat ? p.hot : rc, (uint32_t)s);
      burst(x, c.x, c.y, a / (x.busy() ? 260.f : 340.f), beat ? 6 : 4, beat ? 46.f : 34.f, stepMidDeg(s), 65.f, rc, p.hot, m.stepLapMs + (uint32_t)s * 16u, false,
            x.busy() ? 1.f : (beat ? 1.4f : 1.15f));
    }
  }
  for (int s = 0; s < 16; ++s) {  // a note was put down: a ring and a splash around it
    float ea = x.age(m.stepEditMs[s]);
    int r = m.stepRow[s] - 1;
    if (ea < 0 || ea >= 380.f || r < 0) continue;
    V2 c = polar(stepMidR(r), stepMidDeg(s));
    Col rc = hue(x, r * 0.2f);
    ripple(x, c.x, c.y, ea / 300.f, 6.f, 30.f, rc, (uint32_t)s + 40u);
    if (ea >= 90.f && !x.busy()) ripple(x, c.x, c.y, (ea - 90.f) / 290.f, 6.f, 20.f, p.hot, (uint32_t)s + 41u);
    burst(x, c.x, c.y, ea / 380.f, x.busy() ? 6 : 8, x.busy() ? 32.f : 40.f, stepMidDeg(s), 180.f, rc, p.hot, m.stepEditMs[s], false, x.busy() ? 1.f : 1.3f);
  }
  {  // a note was taken away: the ring closes on the empty place
    float ea = x.age(m.stepEraseMs);
    if (ea >= 0 && ea < 260.f && m.stepErasePos < 16 && m.stepRow[m.stepErasePos] == 0) {
      V2 c = polar(stepMidR(m.stepEraseRow), stepMidDeg(m.stepErasePos));
      ripple(x, c.x, c.y, ea / 260.f, 20.f, 4.f, p.dim, 77u);
      burst(x, c.x, c.y, ea / 260.f, 3, 15.f, stepMidDeg(m.stepErasePos), 180.f, p.dim, p.dim, m.stepEraseMs);
    }
  }
  // the hand (thin) + a lamp on the rim
  if (cur >= 0) {
    float a0 = layout::stepStartDeg(cur), am = a0 + layout::kStepDeg * 0.5f;
    radial(g, am, (float)layout::kStepHubR + 2.f, 190.f, 2, p.hot);
    arcFill(g, CX, CY, 191.f, 199.f, a0 + 1.5f, a0 + layout::kStepDeg - 1.5f, p.hot);
  }
  // hub: sound name, tempo, state. It throbs on the beat and flashes when a lap starts.
  const float hubR = (float)layout::kStepHubR - 6.f;
  bool lapFlash = lapAge >= 0 && lapAge < 130.f;
  disc(g, CX, CY, hubR, lapFlash && x.th != Theme::GAMEWATCH ? mix(p.panel, p.hot, 0.3f) : p.panel);
  circ(g, CX, CY, hubR, p.line);
  if (cur >= 0 && cur % 4 == 0 && hitAge >= 0 && hitAge < 110.f) {
    circ(g, CX, CY, hubR - 2.f, p.hot); circ(g, CX, CY, hubR - 3.f, p.hot);
    if (cur == 0) circ(g, CX, CY, hubR - 4.f, p.hot);
  }
  pixText(g, CX, CY - 15.f, m.programName ? m.programName : "", 1.5f, p.trk[0], 0);
  char b[16];
  snprintf(b, sizeof b, "%d", (int)(m.bpm + 0.5f));
  pixText(g, CX, CY - 2.f, b, 2, p.ink, 0);
  pixText(g, CX, CY + 14.f, m.stepPlaying ? "PLAY" : "STOP", 1.5f, m.stepPlaying ? p.hot : p.dim, 0);
}

// ============================================================================ HARP
// 12 strings across the face, the circle cuts the outer ones short. A plucked string lights up in 3 steps. It does not wobble as a
// whole (that would redraw its full length every frame); instead two bumps run from the finger to both ends, the string shows a
// double image around the pluck point, a ring opens there and sparks fly. Strings plucked in one go (a glissando, or two fingers)
// are joined by a trail in the theme's material - the showpiece: a rainbow of light, birds on a wire, a curtain of aurora ...

// a bump on a vertical string: centre y, half length l, sideways amplitude amp
void bump(const Fx& x, float sx, float y, float l, float amp, Col c) {
  Gfx& g = x.g;
  if (x.th == Theme::SEGMENT || x.th == Theme::GAMEWATCH || x.th == Theme::TERMINAL) {  // blocks, like a segment display would show it
    float h = l * 2.f / 3.f;
    for (int k = 0; k < 3; ++k) rectf(g, sx + ((k & 1) ? -amp : amp) * (k == 1 ? 1.f : 0.5f) - 2.f, y - l + k * h, 4.f, h - 1.f, c);
    return;
  }
  float w = x.th == Theme::PAPER || x.th == Theme::BLUEPRINT ? 1.f : 2.5f;
  wline(g, sx, y - l, sx + amp, y - l / 3.f, w, c);
  wline(g, sx + amp, y - l / 3.f, sx - amp, y + l / 3.f, w, c);
  wline(g, sx - amp, y + l / 3.f, sx, y + l, w, c);
}

// the piece of the trail between two pluck points a -> b. life 1..0 in 4 steps, k = position in the rainbow
void harpLink(const Fx& x, V2 a, V2 b, float life, float k, uint32_t seed) {
  Gfx& g = x.g; const PlayPal& p = x.p;
  Col c = hue(x, k);
  switch (x.th) {
    case Theme::SEGMENT:  // a stair of LCD bars
      rectf(g, a.x + 4.f, (a.y + b.y) * 0.5f - 3.f, b.x - a.x - 8.f, 6.f, x.fade(c, life));
      break;
    case Theme::CALC: {  // paper tape with a printed mark
      float h = 3.f + 4.f * life;
      quad(g, {a.x, a.y - h}, {b.x, b.y - h}, {b.x, b.y + h}, {a.x, a.y + h}, p.keyW);
      wline(g, a.x, a.y + h, b.x, b.y + h, 1.f, p.line);
      rectf(g, (a.x + b.x) * 0.5f - 4.f, (a.y + b.y) * 0.5f - 1.5f, 8.f, 3.f, c);
      break;
    }
    case Theme::GAMEWATCH:  // the wire the birds sit on
      wline(g, a.x, a.y, b.x, b.y, 2.f, life > 0.3f ? p.ink : p.panel);
      break;
    case Theme::NEON:
      wline(g, a.x, a.y, b.x, b.y, 3.f + 10.f * life, mix(p.bg, c, 0.2f + 0.4f * life));
      wline(g, a.x, a.y, b.x, b.y, 1.f + 4.f * life, c);
      if (life > 0.7f) wline(g, a.x, a.y, b.x, b.y, 1.f, p.hot);
      break;
    case Theme::BLUEPRINT:  // a plotted curve through measured points
      wline(g, a.x, a.y, b.x, b.y, 1.f, x.fade(p.ink, life));
      circ(g, a.x, a.y, 3.f, x.fade(p.hot, life)); circ(g, b.x, b.y, 3.f, x.fade(p.hot, life));
      break;
    case Theme::VAPOR:  // three sunset stripes
      for (int i = -1; i <= 1; ++i) wline(g, a.x, a.y + i * 4.f, b.x, b.y + i * 4.f, 4.f, x.fade(p.trk[i == -1 ? 0 : (i == 0 ? 2 : 1)], life));
      break;
    case Theme::TERMINAL:  // a dotted rule
      dashLine(g, a.x, a.y, b.x, b.y, 3.f, 5.f, 0.f, x.fade(p.trk[0], life), 2.f);
      break;
    case Theme::PAPER: {  // two passes of a coloured pencil
      float mx = (a.x + b.x) * 0.5f, my = (a.y + b.y) * 0.5f;
      Col cc = life > 0.5f ? c : mix(p.bg, c, 0.45f);
      wline(g, a.x, a.y, mx + x.jit(seed, 2.f), my + x.jit(seed + 1, 3.f), 3.f, cc);
      wline(g, mx + x.jit(seed, 2.f), my + x.jit(seed + 1, 3.f), b.x, b.y, 3.f, cc);
      if (life > 0.5f) wline(g, a.x, a.y + 5.f, b.x, b.y + 4.f + x.jit(seed + 2, 2.f), 1.f, mix(p.bg, c, 0.6f));
      if (life > 0.5f) disc(g, a.x, a.y, 3.f, p.hot);
      break;
    }
    case Theme::AURORA: {  // a curtain of light hanging from the trail
      float h = 44.f, w = (b.x - a.x) * 0.5f;
      life = life > 0.5f ? 1.f : 0.4f;  // two steps only: the curtain is the largest piece of any trail
      for (int i = 0; i < 2; ++i) {
        float xx = a.x + w * i, yy = lerp(a.y, b.y, i * 0.5f + 0.25f) + 5.f * fsin(k * 700.f + i * 80.f);
        g.fillRect(I(xx), I(yy - h * 0.55f), I(w), I(h * 0.35f), mix(p.bg, c, 0.16f * life));
        g.fillRect(I(xx), I(yy - h * 0.2f), I(w), I(h * 0.3f), mix(p.bg, c, 0.36f * life));
        g.fillRect(I(xx), I(yy + h * 0.1f), I(w), I(h * 0.2f) + 1, mix(p.bg, c, 0.25f + 0.6f * life));
      }
      break;
    }
    default:  // CANDY: the thread of a necklace (the sweets are drawn at the strings)
      wline(g, a.x, a.y, b.x, b.y, 2.f, mix(p.bg, p.line, 0.4f + 0.6f * life));
      break;
  }
}

void harpView(const Fx& x) {
  Gfx& g = x.g; const UiModel& m = x.m; const PlayPal& p = x.p;
  pixText(g, CX, 50, m.harpChordName ? m.harpChordName : "", 2.5f, p.trk[2], 0);
  float age[kHarpStrings];
  for (int s = 0; s < kHarpStrings; ++s) {
    float sx = layout::harpStringX(s), y0, y1;
    layout::harpStringExtent(s, y0, y1);
    y0 += 3.f; y1 -= 3.f;
    float lit = qz(m.harpLit[s] * (1.f / 255.f), 3);
    int role = m.harpRole[s];
    Col base = role == 2 ? p.trk[0] : (role == 1 ? p.trk[2] : mix(p.bg, p.dim, 0.7f));
    Col c = mix(base, p.hot, lit);
    float th = 1.2f + (kHarpStrings - 1 - s) * 0.17f + lit * 1.2f;
    wline(g, sx, y0, sx, y1, th, c);
    disc(g, sx, y0, 2.5f, role == 2 ? p.trk[0] : p.dim);
    disc(g, sx, y1, 2.5f, role == 2 ? p.trk[0] : p.dim);
    char nn[8];
    noteName(m.harpNote[s], nn);
    nn[2] = 0;  // no octave digit: "C#" fits the 31 px pitch
    pixText(g, sx, y1 + 7.f, nn, 1.5f, role == 2 ? p.trk[0] : p.dim, 0);
    float a = x.age(m.harpHitMs[s]);
    age[s] = a >= 0 && a < 900.f ? a : -1.f;
  }
  // ---- effects
  auto hitPt = [&](int s) {
    float y0, y1;
    layout::harpStringExtent(s, y0, y1);
    float y = m.harpHitY[s] * 2.f;
    return V2{layout::harpStringX(s), y < y0 + 12.f ? y0 + 12.f : (y > y1 - 12.f ? y1 - 12.f : y)};
  };
  // chains: strings plucked in one go (each within 170 ms of the next one that still shows)
  int chain[kHarpStrings], next[kHarpStrings];
  {
    int prev = -1, first = -1, n = 0;
    auto close = [&](int last) { for (int s = first; first >= 0 && s <= last; ++s) if (age[s] >= 0) chain[s] = n; };
    for (int s = 0; s < kHarpStrings; ++s) {
      chain[s] = 0; next[s] = -1;
      if (age[s] < 0 || age[s] >= 720.f) continue;
      uint32_t d = prev < 0 ? 100000u : (m.harpHitMs[s] > m.harpHitMs[prev] ? m.harpHitMs[s] - m.harpHitMs[prev] : m.harpHitMs[prev] - m.harpHitMs[s]);
      if (d <= 170u) { next[prev] = s; ++n; }
      else { close(prev); first = s; n = 1; }
      prev = s;
    }
    close(prev);
  }
  for (int s = 0; s < kHarpStrings; ++s) {  // the trail (under the sparks)
    if (next[s] < 0) continue;
    int t = next[s];
    float life = qzUp(1.f - fmaxf(age[s], age[t]) / 720.f, 4);
    harpLink(x, hitPt(s), hitPt(t), life, (s + t) * 0.5f / (kHarpStrings - 1), (uint32_t)s * 13u + 200u);
  }
  int bpFirst = -1, bpLast = -1;
  for (int s = 0; s < kHarpStrings; ++s) {
    float a = age[s];
    if (a < 0) continue;
    V2 h = hitPt(s);
    float sx = h.x, y0, y1, vel = m.harpVel[s] * (1.f / 255.f);
    layout::harpStringExtent(s, y0, y1);
    Col sc = hue(x, (float)s / (kHarpStrings - 1));
    int n = chain[s];
    if (a < 300.f && n < 3) {  // the double image of a string that swings (two fixed ghosts, wide then narrow: no redraw per frame)
      float amp = (a < 130.f ? 4.f : 2.f) * (0.6f + 0.5f * vel), hl = 30.f + 22.f * vel;
      float ya = fmaxf(y0 + 6.f, h.y - hl), yb = fminf(y1 - 6.f, h.y + hl);
      Col gc = x.th == Theme::GAMEWATCH || x.th == Theme::SEGMENT ? p.dim : x.fade(x.th == Theme::NEON || x.th == Theme::SEGMENT ? sc : p.hot, 0.4f);
      g.drawLine(I(sx - amp), I(ya), I(sx - amp), I(yb), gc);
      g.drawLine(I(sx + amp), I(ya), I(sx + amp), I(yb), gc);
    }
    const float bumpMs = n >= 3 ? 250.f : (x.busy() ? 280.f : 460.f);
    if (a < bumpMs && !(n >= 3 && x.busy())) {  // two bumps run to the ends of the string (faster and shorter inside a glissando: many strings at once)
      float d = 16.f + a * (n >= 3 ? 0.75f : 0.5f), amp = (n >= 3 ? 4.f + 5.f * vel : 6.f + 7.f * vel) * (1.f - a / bumpMs) + 1.5f;
      Col bc = x.fade(p.hot, 1.f - a / 600.f);
      if (h.y - d > y0 + 14.f) bump(x, sx, h.y - d, 12.f, amp, bc);
      if (h.y + d < y1 - 14.f) bump(x, sx, h.y + d, 12.f, -amp, bc);
    }
    float big = 1.f + fminf(0.8f, 0.1f * (n - 1));  // a long glissando throws more
    if (n < 3) {
      ripple(x, sx, h.y, a / 360.f, 5.f, 20.f + 20.f * vel, sc, (uint32_t)s);
      if (a >= 100.f && !x.busy()) ripple(x, sx, h.y, (a - 100.f) / 340.f, 5.f, 12.f + 14.f * vel, p.hot, (uint32_t)s + 20u);
      burst(x, sx, h.y, a / (x.busy() ? 400.f : 480.f), 3 + (int)(vel * 4.9f), 26.f + 26.f * vel, -90.f, 160.f, sc, p.hot, m.harpHitMs[s] + (uint32_t)s, false, 1.1f + 0.4f * vel);
    } else if (a < 200.f && !x.busy()) {  // inside a glissando the trail is the picture: only the newest strings throw sparks, further the longer it gets
      burst(x, sx, h.y, a / 200.f, 3, (18.f + 16.f * vel) * big, -90.f, 150.f, sc, p.hot, m.harpHitMs[s] + (uint32_t)s);
    }
    if (n < 2 || a >= 720.f) continue;
    // what sits on the trail at this string
    float life = 1.f - a / 720.f;
    switch (x.th) {
      case Theme::GAMEWATCH: {  // a bird lands on the wire, flaps, and is gone
        if (n < 3) break;
        Pen pen(g, sx, h.y, 1.05f, life > 0.25f ? p.ink : p.panel, p.bg);
        if (s >= kHarpStrings / 2) pen.kx = -1;
        bool up = ((int)(a / 180.f) & 1) == 0;
        drawPipi(pen, (uint8_t)(PART_BODY | (up ? PART_A : PART_B) | (a < 360.f ? PART_C | PART_D : 0)));
        break;
      }
      case Theme::TERMINAL: {  // characters rain from the pluck point
        char nn[8];
        noteName(m.harpNote[s], nn);
        float fall = floorf(a / 90.f) * 12.f;
        for (int k = 0; k < 3; ++k) {
          char ch[2] = {k == 0 ? nn[0] : (char)('0' + (hash32(m.harpHitMs[s] + (uint32_t)(k * 7 + s) + (uint32_t)(a / 90.f)) & 1)), 0};
          float yy = h.y + 8.f + fall - k * 14.f;
          if (yy > h.y + 4.f && yy < y1 - 14.f) pixText(g, sx + 5.f, yy, ch, 1.5f, k == 0 ? p.hot : (k == 1 ? p.trk[0] : p.line), -1);
        }
        break;
      }
      case Theme::CANDY: {  // a sweet on the necklace, bouncing
        float hop = fabsf(fsin(a * 0.6f)) * 12.f * life * life;
        mote(x, sx, h.y - hop, 1.f, 9.f + 4.f * life, sc, (uint32_t)s, 0.f);
        break;
      }
      case Theme::BLUEPRINT:
        if (n >= 3) { if (bpFirst < 0 || chain[bpLast] != n || next[bpLast] != s) { bpFirst = s; } bpLast = s; }
        break;
      case Theme::CALC:  // the LED of the string
        disc(g, sx, h.y, 5.f, p.keyB); disc(g, sx, h.y, 3.5f, life > 0.3f ? p.hot : mix(p.keyB, p.hot, 0.4f));
        break;
      case Theme::SEGMENT:
        rectf(g, sx - 2.f, h.y - 9.f, 4.f, 18.f, x.fade(sc, life));
        break;
      default: break;
    }
  }
  if (x.th == Theme::BLUEPRINT && bpFirst >= 0 && bpLast > bpFirst) {  // the glissando gets its dimension line
    V2 a = hitPt(bpFirst), b = hitPt(bpLast);
    float life = 1.f - fminf(age[bpFirst], age[bpLast]) / 720.f;
    float y = fminf(a.y, b.y) - 26.f;
    Col c = x.fade(p.trk[1], qzUp(life, 3));
    g.drawLine(I(a.x), I(y), I(b.x), I(y), c);
    g.drawLine(I(a.x), I(y) - 6, I(a.x), I(a.y) - 6, c); g.drawLine(I(b.x), I(y) - 6, I(b.x), I(b.y) - 6, c);
    arrowHead(g, a.x, y, 180, 9, c); arrowHead(g, b.x, y, 0, 9, c);
    char t[12];
    snprintf(t, sizeof t, "%d", (int)(b.x - a.x));
    pixText(g, (a.x + b.x) * 0.5f, y - 13.f, t, 1.5f, c, 0);
  }
  char b[24];
  snprintf(b, sizeof b, "OCT %d%s", m.harpOct + 1, m.harpSus ? "  SUS" : "");
  pixText(g, CX, 412, b, 2, p.ink, 0);
}

// ========================================================================= KALIMBA
// Tines of different length on a common base, the longest (lowest) in the middle; a bridge bar across them. A plucked tine dips
// (2 frames) and its free end hops twice - drawn as a small cap over the static tine, so only the tip is redrawn - with marks of
// the swing beside it, and notes / sparks leave the tip (harder = more, further). Tines that sound together (two fingers, or a
// TRIAD / 7TH chord) bloom into one flower in the colours of its tones - the showpiece.

// the free end of a tine, e px above its place (e < 0: pressed in)
void tineCap(const Fx& x, int ix, int iy, int w, float e, Col fill) {
  Gfx& g = x.g; const PlayPal& p = x.p;
  int ie = I(e);
  if (ie < 0) g.fillRect(ix, iy, w, -ie, p.bg);
  g.drawRoundRect(ix, iy - ie, w, 20, 7, p.line);
  g.drawRoundRect(ix + 1, iy - ie + 1, w - 2, 18, 6, p.line);
  g.fillRoundRect(ix + 2, iy - ie + 2, w - 4, 22 + (ie > 0 ? ie : 0), 5, fill);
}

// The chord flower. s = size 0..1 (grows with a bounce, shrinks at the end), cols = the colours of the chord tones.
void bloom(const Fx& x, float cx, float cy, float t, float R, const Col* cols, int nc, uint32_t seed) {
  if (t < 0 || t >= 1) return;
  Gfx& g = x.g; const PlayPal& p = x.p;
  float s = t < 0.3f ? easeBack(t / 0.3f) : (t > 0.78f ? 1.f - easeIn((t - 0.78f) / 0.22f) : 1.f);
  if (s < 0.05f) return;
  float r = R * s, life = t > 0.78f ? 1.f - (t - 0.78f) / 0.22f : 1.f;
  Col mixc = nc > 1 ? mix(cols[0], cols[1], 0.5f) : cols[0];
  switch (x.th) {
    case Theme::SEGMENT:  // a 16-segment starburst: ghosts of every bar, the lit ones grow outwards
      for (int i = 0; i < 8; ++i) {
        V2 a = polar(R * 0.3f, i * 45.f, cx, cy), b = polar(R, i * 45.f, cx, cy), c = polar(R * 0.3f + (r - R * 0.3f) * (s > 0.3f ? 1.f : 0.f), i * 45.f, cx, cy);
        wline(g, a.x, a.y, b.x, b.y, 4.f, p.panel);
        if (s > 0.3f) wline(g, a.x, a.y, c.x, c.y, 4.f, x.fade(cols[i % nc], life));
      }
      rectf(g, cx - 3.f, cy - 3.f, 6.f, 6.f, p.hot);
      break;
    case Theme::CALC:  // round keycaps around a lamp
      for (int i = 0; i < 6; ++i) {
        V2 q = polar(r * 0.62f, i * 60.f + 30.f, cx, cy);
        disc(g, q.x + 1.f, q.y + 2.f, r * 0.3f, p.keyB); disc(g, q.x, q.y, r * 0.3f, cols[i % nc]);
      }
      disc(g, cx, cy, r * 0.3f, p.keyB); disc(g, cx, cy, r * 0.22f, p.hot);
      break;
    case Theme::GAMEWATCH: {  // an LCD flower in three poses: bud, half open, open
      int pose = t < 0.12f ? 0 : (t < 0.24f ? 1 : 2);
      Col ink = life > 0.4f ? p.ink : p.panel;
      wline(g, cx, cy + 4.f, cx, cy + R * 0.95f, 2.f, ink);
      if (pose == 0) { disc(g, cx, cy, R * 0.22f, ink); break; }
      for (int i = 0; i < 5; ++i) {
        V2 q = polar(R * (pose == 1 ? 0.4f : 0.62f), i * 72.f - 90.f, cx, cy);
        disc(g, q.x, q.y, R * (pose == 1 ? 0.2f : 0.3f), ink);
      }
      disc(g, cx, cy, R * 0.2f, p.bg); disc(g, cx, cy, R * 0.1f, ink);
      break;
    }
    case Theme::NEON:  // a neon sign: six tube rings turning slowly
      for (int i = 0; i < 6; ++i) {
        V2 q = polar(r * 0.52f, i * 60.f + t * 70.f, cx, cy);
        Col c = x.fade(cols[i % nc], life);
        circ(g, q.x, q.y, r * 0.44f, c); circ(g, q.x, q.y, r * 0.44f - 1.f, c);
      }
      circ(g, cx, cy, r * 0.2f, p.hot); circ(g, cx, cy, r * 0.2f + 1.f, x.fade(mixc, life));
      break;
    case Theme::BLUEPRINT: {  // the compass construction of a rosette, with its diameter
      Col c = x.fade(p.trk[0], life);
      circ(g, cx, cy, r, x.fade(p.ink, life));
      for (int i = 0; i < 6; ++i) { V2 q = polar(r * 0.5f, i * 60.f, cx, cy); circ(g, q.x, q.y, r * 0.5f, i % 2 ? c : x.fade(cols[i % nc], life)); }
      g.drawLine(I(cx - r - 5.f), I(cy), I(cx + r + 5.f), I(cy), x.fade(p.dim, life));
      g.drawLine(I(cx), I(cy - r - 5.f), I(cx), I(cy + r + 5.f), x.fade(p.dim, life));
      if (s > 0.9f) { char b[10]; snprintf(b, sizeof b, "D%d", (int)(R * 2.f)); pixText(g, cx, cy - R - 16.f, b, 1.5f, x.fade(p.trk[1], life), 0); }
      break;
    }
    case Theme::VAPOR: {  // a striped sun with rays
      for (float y = -r; y < r; y += 4.f) {
        if (y > 0 && ((int)(y / 4.f) & 1)) continue;
        float hw = sqrtf(fmaxf(0.f, r * r - (y + 2.f) * (y + 2.f))) * 0.72f;
        if (hw >= 1.f) g.fillRect(I(cx - hw), I(cy + y * 0.72f), I(hw * 2.f), 3, mix(p.hot, cols[0], (y + r) / (2.f * r)));
      }
      for (int i = 0; i < 8; ++i) { V2 a = polar(r * 0.82f, i * 45.f + 22.f, cx, cy), b = polar(r * 1.05f, i * 45.f + 22.f, cx, cy); wline(g, a.x, a.y, b.x, b.y, 2.f, x.fade(cols[i % nc], life)); }
      break;
    }
    case Theme::TERMINAL: {  // ASCII art, printed line by line
      static const char* const kRows[3] = {"\\|/", "-@-", "/|\\"};
      int rows = t < 0.08f ? 1 : (t < 0.16f ? 2 : 3);
      for (int i = 0; i < rows; ++i) pixText(g, cx, cy - 22.f + i * 15.f, kRows[i], 2.f, i == 1 ? x.fade(p.hot, life) : x.fade(cols[i % nc], life), 0);
      break;
    }
    case Theme::PAPER: {  // five pencil loops and the red stamp
      Col ink = life > 0.4f ? p.ink : p.dim;
      wline(g, cx, cy + r * 0.3f, cx + x.jit(seed, 3.f), cy + R, 1.f, ink);
      for (int i = 0; i < 5; ++i) {
        V2 q = polar(r * 0.55f, i * 72.f - 90.f, cx, cy);
        float rr = r * 0.38f + x.jit(seed + (uint32_t)i, 1.2f);
        circ(g, q.x, q.y, rr, i % 2 ? ink : x.fade(cols[i % nc], life));
        circ(g, q.x + 1.f, q.y, rr, i % 2 ? ink : x.fade(cols[i % nc], life));
      }
      disc(g, cx, cy, r * 0.24f, x.fade(p.hot, life));
      break;
    }
    case Theme::AURORA: {  // a corona: rays of light around a soft core
      for (int i = 0; i < 10; ++i) {
        float len = r * (0.9f + 0.4f * hashf(seed + (uint32_t)i));
        V2 a = polar(r * 0.3f, i * 36.f + t * 40.f, cx, cy), b = polar(len, i * 36.f + t * 40.f, cx, cy);
        wline(g, a.x, a.y, b.x, b.y, 2.f, mix(p.bg, cols[i % nc], (0.3f + 0.5f * hashf(seed + 20u + (uint32_t)i)) * life));
      }
      disc(g, cx, cy, r * 0.34f, mix(p.bg, mixc, 0.3f * life)); disc(g, cx, cy, r * 0.16f, mix(p.bg, p.hot, life));
      break;
    }
    default: {  // CANDY: a lollipop flower
      wline(g, cx, cy, cx, cy + R * 1.05f, 3.f, p.line);
      for (int i = 0; i < 6; ++i) {
        V2 q = polar(r * 0.6f, i * 60.f, cx, cy);
        Col c = x.pastel(cols[i % nc]);
        disc(g, q.x + 1.f, q.y + 2.f, r * 0.33f, p.line); disc(g, q.x, q.y, r * 0.33f, c);
        disc(g, q.x - r * 0.1f, q.y - r * 0.12f, r * 0.09f, p.panel);
      }
      disc(g, cx, cy, r * 0.3f, x.pastel(p.hot)); disc(g, cx - r * 0.08f, cy - r * 0.1f, r * 0.09f, p.panel);
      break;
    }
  }
}

void kalimbaView(const Fx& x) {
  Gfx& g = x.g; const UiModel& m = x.m; const PlayPal& p = x.p;
  pixText(g, CX, 50, m.programName ? m.programName : "", 3, p.trk[0], 0);
  float age[kKalKeys];
  for (int rank = kKalKeys - 1; rank >= 0; --rank) {
    int kx, ky, w, h;
    layout::kalimbaKeyRect(rank, kx, ky, w, h);
    float a = x.age(m.kalHitMs[rank]);
    age[rank] = a >= 0 && a < 950.f ? a : -1.f;
    float lit = qz(m.kalLit[rank] * (1.f / 255.f), 3);
    Col glow = m.kalRole[rank] == 2 ? p.trk[3] : (m.kalPart[rank] && lit > 0 ? p.trk[2] : p.trk[0]);
    Col fill = mix(p.keyW, glow, lit);
    rframe(g, (float)kx, (float)ky, (float)w, (float)h, 7, p.line, fill, p.bg);
    char nn[8];
    noteName(m.kalNote[rank], nn);
    nn[2] = 0;
    pixText(g, kx + w * 0.5f, ky + h - 44.f, nn, 1.5f, p.dim, 0);
    if (m.kalRole[rank] == 2 && lit < 0.4f) disc(g, kx + w * 0.5f, ky + 12.f, 3.5f, p.trk[3]);
    if (a >= 0 && a < 300.f && lit >= 0.4f) {  // dip, then two hops of the free end
      float vel = m.kalVel[rank] * (1.f / 255.f), u = a - 60.f;
      float e = a < 60.f ? -4.f : (6.f + 8.f * vel) * expf(-u / 110.f) * fabsf(fsin(u * 1.5f));
      tineCap(x, kx, ky, w, e, fill);
    }
  }
  rframe(g, CX - 168.f, (float)layout::kKalBottom - 24.f, 336.f, 9.f, 4, p.line, p.panel, p.bg);
  char b[28];
  snprintf(b, sizeof b, "KEY %s  OCT %d", m.keyName ? m.keyName : "", m.kalOct + 1);
  pixText(g, CX, 352, b, 2, p.ink, 0);
  snprintf(b, sizeof b, "CHORD %s%s", m.chordModeName ? m.chordModeName : "", m.sustainOn ? "  SUS" : "");
  pixText(g, CX, 378, b, 2, p.dim, 0);
  // ---- effects
  for (int rank = 0; rank < kKalKeys; ++rank) {
    float a = age[rank];
    if (a < 0) continue;
    int kx, ky, w, h;
    layout::kalimbaKeyRect(rank, kx, ky, w, h);
    float cx = kx + w * 0.5f, vel = m.kalVel[rank] * (1.f / 255.f);
    bool part = m.kalPart[rank] != 0;
    Col tc = hue(x, rank / (float)(kKalKeys - 1));
    if (a < 260.f && !part) {  // marks of the swing beside the tip (fixed: wide, then narrow)
      float off = a < 120.f ? 6.f : 4.f, len = 12.f + 10.f * vel;
      Col c = x.fade(x.th == Theme::GAMEWATCH ? p.ink : tc, a < 120.f ? 0.8f : 0.4f);
      g.drawLine(kx - I(off), ky + 2, kx - I(off), ky + 2 + I(len), c);
      g.drawLine(kx + w - 1 + I(off), ky + 2, kx + w - 1 + I(off), ky + 2 + I(len), c);
      if (a < 120.f && vel > 0.7f) {
        g.drawLine(kx - I(off) - 4, ky + 6, kx - I(off) - 4, ky + I(len) - 2, c);
        g.drawLine(kx + w + 3 + I(off), ky + 6, kx + w + 3 + I(off), ky + I(len) - 2, c);
      }
    }
    // what leaves the tip
    float t = a / (part ? 420.f : 620.f), reach = (part ? 24.f : 38.f) + 34.f * vel;
    int n = part ? 2 : 3 + (int)(vel * 2.9f);
    if (!part) ripple(x, cx, (float)ky + 2.f, a / 300.f, 8.f, 18.f + 12.f * vel, tc, (uint32_t)rank + 60u);
    switch (x.th) {
      case Theme::TERMINAL: {  // the note name scrolls up, digits around it
        burst(x, cx, ky - 4.f, t, n - 1, reach, -90.f, 40.f, p.trk[0], p.trk[2], m.kalHitMs[rank] + (uint32_t)rank);
        if (part || t >= 1) break;
        char nn[8];
        noteName(m.kalNote[rank], nn);
        pixText(g, cx, ky - 14.f - floorf(t * 4.f) * 8.f, nn, 1.5f, x.fade(p.hot, 1.f - t), 0);
        break;
      }
      case Theme::BLUEPRINT: {  // a leader line with the note, as on a drawing
        burst(x, cx, ky - 2.f, t, n + 1, reach * 0.8f, -90.f, 70.f, p.trk[0], p.trk[1], m.kalHitMs[rank] + (uint32_t)rank);
        if (part || t >= 1) break;
        float dir = layout::kalimbaPos(rank) < 0 ? -1.f : 1.f;
        Col c = x.fade(p.trk[1], qzUp(1.f - t, 3));
        int x0 = I(cx), y0 = ky - 3, x1 = I(cx + dir * 12.f), y1 = ky - 20, x2 = I(cx + dir * 40.f);
        g.drawLine(x0, y0, x1, y1, c); g.drawLine(x1, y1, x2, y1, c);
        char nn[8];
        noteName(m.kalNote[rank], nn);
        pixText(g, cx + dir * 26.f, (float)y1 - 13.f, nn, 1.5f, c, 0);
        break;
      }
      default:
        burst(x, cx, ky - 4.f, t, n, reach, -90.f, 72.f, x.th == Theme::CANDY ? p.trk[rank % 5] : tc,
              x.th == Theme::GAMEWATCH || x.th == Theme::PAPER ? tc : (x.th == Theme::CANDY ? p.trk[(rank + 2) % 5] : p.hot),
              m.kalHitMs[rank] + (uint32_t)rank, !part, part ? 1.f : 1.15f + 0.35f * vel);
        break;
    }
  }
  // tines that sounded together bloom into one flower (drawn once, by the lowest touched tine of the group)
  for (int rank = 0; rank < kKalKeys; ++rank) {
    if (age[rank] < 0 || m.kalPart[rank]) continue;
    Col cols[4];
    int nc = 0, top = 9999;
    float sx = 0, vel = 0;
    bool lead = true;
    for (int o = 0; o < kKalKeys; ++o) {
      if (age[o] < 0) continue;
      uint32_t d = m.kalHitMs[o] > m.kalHitMs[rank] ? m.kalHitMs[o] - m.kalHitMs[rank] : m.kalHitMs[rank] - m.kalHitMs[o];
      if (d > 70u) continue;
      if (o < rank && !m.kalPart[o]) lead = false;
      int kx, ky, w, h;
      layout::kalimbaKeyRect(o, kx, ky, w, h);
      if (nc < 4) cols[nc] = hue(x, o / (float)(kKalKeys - 1));
      ++nc;
      sx += kx + w * 0.5f;
      if (ky < top) top = ky;
      vel = fmaxf(vel, m.kalVel[o] * (1.f / 255.f));
    }
    if (!lead || nc < 2) continue;
    float cx = sx / nc, R = 23.f + 8.f * vel + (nc > 2 ? 4.f : 0.f);
    bloom(x, cx, fmaxf((float)top + 6.f, 106.f), age[rank] / 950.f, R, cols, nc > 4 ? 4 : nc, m.kalHitMs[rank]);
  }
}

}  // namespace

void renderPlayLive(const Frame& f, const PlayPal& p) {
  Fx x(f, p);
  switch (f.m.mode) {
    case Mode::STEP: stepView(x); break;
    case Mode::HARP: harpView(x); break;
    default: kalimbaView(x); break;
  }
}

}  // namespace ui
}  // namespace cw
