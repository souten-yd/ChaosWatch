// ChaosWatch UI - theme BLUEPRINT: technical drawing on navy.
// Thin white / cyan line work on a drafting grid: protractor rim, dimension
// lines that measure the finger position live, a plotted output trace, a
// needle gauge, meshing gears that turn with the beat, hatched pads, a parts
// list for the menu, and B-1 the schematic robot whose arm points at the pitch.
//
// PERF: almost everything is 1 px lines (cheapest primitive). The grid is
// 46 full-width hairlines; hatching uses arc polylines, never fills.
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

const Col BG = hex(0x0A2342), GRID = hex(0x12325A), GRID2 = hex(0x1B4678);
const Col WHT = hex(0xEAF4FF), CYN = hex(0x7AD8FF), DIM = hex(0x3F82B4), RED = hex(0xFF6A58), YEL = hex(0xFFD866);

SegFont tech(float w, float h, Col c, float th = 2) {
  SegFont f; f.w = w; f.h = h; f.gap = w * 0.4f; f.lines = true; f.th = th; f.on = c;
  return f;
}
inline float rotq(const Frame& f, float deg) { return f.stepped ? floorf(deg / 15.f) * 15.f : deg; }

void label(Gfx& g, float x, float y, const char* s, float sc, Col c, int align = 0) {
  float w = pixWidth(s, sc);
  float x0 = align == 0 ? x - w * 0.5f : (align > 0 ? x - w : x);
  rectf(g, x0 - 3, y - 2, w + 6, 7 * sc + 4, BG);  // knock out the grid behind lettering
  pixText(g, x, y, s, sc, c, align);
}

// horizontal dimension line with arrowheads + centred value
void dimH(Gfx& g, float x0, float x1, float y, const char* txt, Col c) {
  if (x1 < x0) { float t = x0; x0 = x1; x1 = t; }
  g.drawLine((int)x0, (int)y, (int)x1, (int)y, c);
  if (x1 - x0 > 24) { arrowHead(g, x0, y, 180, 9, c); arrowHead(g, x1, y, 0, 9, c); }
  g.drawLine((int)x0, (int)y - 6, (int)x0, (int)y + 6, c); g.drawLine((int)x1, (int)y - 6, (int)x1, (int)y + 6, c);
  if (x1 - x0 > pixWidth(txt, 2) + 30) label(g, (x0 + x1) * 0.5f, y - 7, txt, 2, c, 0);
}
void dimV(Gfx& g, float x, float y0, float y1, const char* txt, Col c) {
  if (y1 < y0) { float t = y0; y0 = y1; y1 = t; }
  g.drawLine((int)x, (int)y0, (int)x, (int)y1, c);
  if (y1 - y0 > 24) { arrowHead(g, x, y0, 270, 9, c); arrowHead(g, x, y1, 90, 9, c); }
  g.drawLine((int)x - 6, (int)y0, (int)x + 6, (int)y0, c); g.drawLine((int)x - 6, (int)y1, (int)x + 6, (int)y1, c);
  float w = pixWidth(txt, 2);
  if (y1 - y0 > w + 30) {
    rectf(g, x - 9, (y0 + y1) * 0.5f - w * 0.5f - 3, 18, w + 6, BG);
    pixTextV(g, x, (y0 + y1) * 0.5f, txt, 2, c, -1);
  }
}

void paper(const Frame& f) {
  Gfx& g = f.g;
  g.fillScreen(BG);
  for (int i = -11; i <= 11; ++i) {  // drafting grid, majors every 5th line
    Col c = (i % 5 == 0) ? GRID2 : GRID;
    int p = (int)CX + i * 20;
    g.fillRect(p, 28, 1, 410, c);
    g.fillRect(28, p, 410, 1, c);
  }
}

void bezel(const Frame& f, bool dimAll) {
  SectionScope secRing_(f.g, SEC_RING);
  Gfx& g = f.g; const UiModel& m = f.m;
  arcFill(g, CX, CY, 204, 236, 0, 360, BG);
  circ(g, CX, CY, 204, DIM);
  for (int i = 0; i < 4; ++i) {
    float c = ringDeg(i);
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    bool on = m.ringActive[i] && !dimAll && lab[0];
    Col col = dimAll ? DIM : (on ? WHT : CYN);
    arcLine(g, CX, CY, 230, c - 29, c + 29, col, on ? 2 : 1);
    arcLine(g, CX, CY, 209, c - 29, c + 29, col, on ? 2 : 1);
    for (int k = -1; k <= 1; k += 2) {
      V2 a = polar(209, c + k * 29), b = polar(230, c + k * 29);
      wline(g, a.x, a.y, b.x, b.y, on ? 2 : 1, col);
    }
    if (on) {  // section hatching at both ends, marching slowly
      float march = f.stepped ? 0 : fract(f.secS * 0.8f) * 2.5f;
      for (int k = -1; k <= 1; k += 2)
        for (float a = 13.5f + march; a < 28.f; a += 2.5f) {
          V2 p0 = polar(211, c + k * a), p1 = polar(228, c + k * (a + 1.6f));
          g.drawLine((int)p0.x, (int)p0.y, (int)p1.x, (int)p1.y, YEL);
        }
    }
    pixArc(g, 219.5f, c, lab, 2.5f, on ? YEL : col, i == 2);
  }
  // step ruler
  uint16_t pat = (m.mode == Mode::PADS && m.selectedPad >= 0 && m.selectedPad < kNumPads) ? m.seq[m.selectedPad] : 0;
  for (int s = 0; s < 16; ++s) {
    float a = stepDeg(s);
    bool cur = m.playing && s == m.step && !dimAll;
    V2 p0 = polar((s % 4 == 0) ? 208 : 213, a), p1 = polar(226, a);
    wline(g, p0.x, p0.y, p1.x, p1.y, cur ? 4 : 1, cur ? RED : (dimAll ? DIM : CYN));
    if ((pat & (1u << s)) && !dimAll) { V2 q = polar(229, a); disc(g, q.x, q.y, 3, YEL); }
    if (cur) { V2 q = polar(207, a); arrowHead(g, q.x, q.y, a, 9, RED); }
  }
}

void protractor(const Frame& f) {
  Gfx& g = f.g;
  for (int k = 0; k < 72; ++k) {
    float a = k * 5.f;
    float len = (k % 9 == 0) ? 10 : ((k % 3 == 0) ? 6 : 3);
    V2 p0 = polar(203, a), p1 = polar(203 - len, a);
    g.drawLine((int)p0.x, (int)p0.y, (int)p1.x, (int)p1.y, DIM);
  }
  (void)f;
}

void titleBlock(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char buf[32], num[8];
  fmtInt((m.program % 100) + 1, 2, true, num);
  snprintf(buf, sizeof(buf), "PRG %s", num);
  label(g, CX, 44, buf, 2, CYN, 0);
  const char* name = m.fxActive ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : "");
  SegFont t = tech(15, 26, m.fxActive ? RED : WHT, 2.4f);
  float w = segWidth(t, name);
  rectf(g, CX - w * 0.5f - 6, 62, w + 12, 32, BG);
  segText(g, CX, 64, name, t, 0);
  g.drawLine((int)(CX - w * 0.5f - 10), 96, (int)(CX + w * 0.5f + 10), 96, m.fxActive ? RED : CYN);
  if (m.fxActive) {  // red-pencil stamp
    rectLine(g, CX - w * 0.5f - 8, 60, w + 16, 36, RED);
  }
  snprintf(buf, sizeof(buf), "SCALE %s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  label(g, CX, 102, buf, 2, CYN, 0);
  drawBattery(g, CX - 11, 30, 22, 10, m.batteryPct, m.charging, DIM, CYN, BG);
}

void infoTable(const Frame& f, const char* l0, const char* v0, const char* l1, const char* v1) {
  Gfx& g = f.g;
  const float x = CX - 76, y = 358, w = 152, h = 46;
  rectf(g, x, y, w, h, BG);
  rectLine(g, x, y, w, h, WHT);
  g.drawLine((int)CX, (int)y, (int)CX, (int)(y + h), WHT);
  g.drawLine((int)x, (int)y + 15, (int)(x + w), (int)y + 15, DIM);
  pixText(g, x + 38, y + 4, l0, 1.5f, CYN, 0);
  pixText(g, x + 114, y + 4, l1, 1.5f, CYN, 0);
  SegFont t = tech(11, 20, WHT, 2);
  segText(g, x + 38, y + 21, v0, t, 0);
  pixText(g, x + 114, y + 21, v1, 3, YEL, 0);
  if (f.m.fps > 0) {  // drawing-office footnote
    char b[16];
    snprintf(b, sizeof(b), "%d FPS", (int)(f.m.fps + 0.5f));
    pixText(g, CX, y + h + 6, b, 1.5f, DIM, 0);
  }
}

// plotted output trace across the middle: frequency from the note
void trace(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  dashLine(g, CX - 196, CY, CX + 196, CY, 12, 4, 0, DIM);  // centre line
  float cyc = m.note >= 0 ? 2.f + (m.note % 12) * 0.35f : 1.5f;
  float amp = 8 + 30 * f.level;
  float ph = f.calm ? floorf(f.sec * 10.f) * 30.f : rotq(f, f.sec * 300.f);  // CALM: 10 steps per second
  float px = CX - 190, py = CY;
  const int N = 56;
  for (int i = 0; i <= N; ++i) {
    float u = (float)i / N;
    float env = fsin(u * 180.f);
    float x = CX - 190 + 380 * u;
    float y = CY - amp * env * fsin(u * 360.f * cyc + ph);
    if (i) g.drawLine((int)px, (int)py, (int)x, (int)y, CYN);
    px = x; py = y;
  }
  dimV(g, CX + 150, CY - amp * 0.72f, CY + amp * 0.72f, "", DIM);
}

void gauge(const Frame& f, float x, float y) {  // LEVEL needle gauge
  Gfx& g = f.g;
  arcLine(g, x, y, 34, 200, 340, WHT, 1);
  for (int k = 0; k <= 7; ++k) {
    V2 a = polar(34, 200.f + k * 20, x, y), b = polar(k % 7 == 0 ? 26 : 29, 200.f + k * 20, x, y);
    g.drawLine((int)a.x, (int)a.y, (int)b.x, (int)b.y, WHT);
  }
  arcLine(g, x, y, 37, 300, 340, RED, 2);
  V2 n = polar(31, 200 + 140 * f.level, x, y);
  wline(g, x, y, n.x, n.y, 2, YEL);
  circ(g, x, y, 4, WHT);
  pixText(g, x, y + 8, "LEVEL", 1.5f, CYN, 0);
  if (f.m.tiltOn) {  // inclinometer: small plumb line under the gauge
    V2 t = polar(16, 90 - f.m.tiltX * 50.f, x - 44, y - 6);
    g.drawLine((int)x - 44, (int)y - 6, (int)t.x, (int)t.y, YEL);
    circ(g, t.x, t.y, 3, YEL);
    arcLine(g, x - 44, y - 6, 16, 50, 130, DIM, 1);
  }
}

void bars(const Frame& f, float x, float y) {  // spectrum as outlined bar chart
  Gfx& g = f.g;
  g.drawLine((int)x - 4, (int)y, (int)x + 76, (int)y, WHT);
  g.drawLine((int)x - 4, (int)y, (int)x - 4, (int)y - 40, WHT);
  for (int b = 0; b < 8; ++b) {
    float h = 3 + f.spec(b) * 36;
    rectLine(g, x + b * 9.5f, y - h, 7, h, CYN);
    if (h > 16) for (float yy = y - h + 4; yy < y - 2; yy += 4) g.drawLine((int)(x + b * 9.5f), (int)yy + 3, (int)(x + b * 9.5f) + 6, (int)yy, DIM);
  }
  pixText(g, x + 36, y + 5, "SPECTRUM", 1.5f, CYN, 0);
}

void gear(Gfx& g, float x, float y, float r, int teeth, float rot, Col c) {
  float step = 360.f / teeth;
  V2 prev = polar(r, rot, x, y);
  for (int i = 0; i < teeth; ++i) {
    float a = rot + i * step;
    V2 p1 = polar(r, a + step * 0.25f, x, y), p2 = polar(r + 6, a + step * 0.33f, x, y);
    V2 p3 = polar(r + 6, a + step * 0.67f, x, y), p4 = polar(r, a + step * 0.75f, x, y), p5 = polar(r, a + step, x, y);
    g.drawLine((int)prev.x, (int)prev.y, (int)p1.x, (int)p1.y, c); g.drawLine((int)p1.x, (int)p1.y, (int)p2.x, (int)p2.y, c);
    g.drawLine((int)p2.x, (int)p2.y, (int)p3.x, (int)p3.y, c); g.drawLine((int)p3.x, (int)p3.y, (int)p4.x, (int)p4.y, c);
    g.drawLine((int)p4.x, (int)p4.y, (int)p5.x, (int)p5.y, c);
    prev = p5;
  }
  circ(g, x, y, r * 0.35f, c);
  g.drawLine((int)x - 4, (int)y, (int)x + 4, (int)y, c); g.drawLine((int)x, (int)y - 4, (int)x, (int)y + 4, c);
}

void gears(const Frame& f, float x, float y) {
  const UiModel& m = f.m;
  // big gear: one turn per bar; small gear meshes at 12:8
  float turn = m.playing ? (m.step + ((f.stepped || f.calm) ? 0 : fract(m.beatPhase * 4))) * 22.5f : 0;  // CALM: the gears tick with the step
  gear(f.g, x, y, 26, 12, turn, WHT);
  gear(f.g, x + 44, y - 26, 16, 8, -turn * 1.5f + 22.5f, CYN);
}

void robot(const Frame& f, float x, float y) {
  Gfx& g = f.g; const UiModel& m = f.m;
  float arm = m.note >= 0 ? 50.f - m.tx * 120.f : 40.f;
  arm = rotq(f, arm);
  float bob = f.stepped ? (f.kick > 0.5f ? -3.f : 0.f) : -4.f * f.kick;
  Pen p(g, x, y + bob, 2.0f, WHT, BG);
  p.wire = true; p.lw = 1;
  drawRobot(p, arm, (f.t % 3100u) < 150u);
  // callouts
  V2 h = p.at(0, -22);
  g.drawLine((int)h.x, (int)h.y, (int)h.x - 22, (int)h.y - 14, DIM);
  circ(g, h.x - 29, h.y - 18, 8, CYN);
  pixText(g, h.x - 29, h.y - 23, "1", 1.5f, CYN, 0);
  pixText(g, x, y + 36, "UNIT B-1", 1.5f, CYN, 0);
}

// live crosshair with X / Y dimensions and a note balloon
void crosshair(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  // plotted path with construction marks
  float px = 0, py = 0;
  bool have = false;
  for (int i = kTrailLen - 1; i >= 0; --i) {
    float x, y, life;
    if (!f.trail(i, x, y, life)) { have = false; continue; }
    Col c = mix(DIM, m.fxActive ? RED : WHT, life);
    if (have && !f.stepped) g.drawLine((int)px, (int)py, (int)x, (int)y, c);
    if ((i % 4) == 0 || f.stepped) { g.drawLine((int)x - 4, (int)y - 4, (int)x + 4, (int)y + 4, c); g.drawLine((int)x - 4, (int)y + 4, (int)x + 4, (int)y - 4, c); }
    px = x; py = y; have = true;
  }
  if (!m.touchDown && !m.fxActive) return;
  float x = f.tx, y = f.ty;
  Col c = m.fxActive ? RED : YEL;
  float dy = y - CY, dx = x - CX;
  float hw = sqrtf(fmaxf(0.f, 198.f * 198.f - dy * dy)), hh = sqrtf(fmaxf(0.f, 198.f * 198.f - dx * dx));
  // CALM: the graticule lines stop 140 px from the finger (a full-width line that follows the finger redraws a whole row / column of tiles on every frame)
  float lx0 = CX - hw, lx1 = CX + hw, ly0 = CY - hh, ly1 = CY + hh;
  if (f.calm) { lx0 = fmaxf(lx0, x - 140.f); lx1 = fminf(lx1, x + 140.f); ly0 = fmaxf(ly0, y - 140.f); ly1 = fminf(ly1, y + 140.f); }
  const float dph = f.stepped ? 0 : f.secS * 30.f;  // marching dashes: 5 steps per second in CALM views
  dashLine(g, lx0, y, lx1, y, 6, 4, dph, c);
  dashLine(g, x, ly0, x, ly1, 6, 4, dph, c);
  char buf[16];
  int xv = (int)(clamp01(m.fxActive ? m.fxX : m.tx) * 100), yv = (int)((1 - clamp01(m.fxActive ? m.fxY : m.ty)) * 100);
  snprintf(buf, sizeof(buf), "X.%02d", xv > 99 ? 99 : xv);
  float dyo = y < CY ? 30.f : -30.f;
  dimH(g, CX - sqrtf(fmaxf(0.f, 198.f * 198.f - (dy + dyo) * (dy + dyo))), x, y + dyo, buf, WHT);
  snprintf(buf, sizeof(buf), "Y.%02d", yv > 99 ? 99 : yv);
  float dxo = x < CX ? 30.f : -30.f;
  dimV(g, x + dxo, y, CY + sqrtf(fmaxf(0.f, 198.f * 198.f - (dx + dxo) * (dx + dxo))), buf, WHT);
  // target mark
  float r = f.stepped ? 14 : 12 + 4 * f.kick;
  circ(g, x, y, r, c); circ(g, x, y, r + 1, c);
  circ(g, x, y, 4, c);
  // compass arc sweeping around the point
  float sw = f.calm ? floorf(f.sec * 10.f) * 20.f : rotq(f, f.sec * 200.f);
  arcLine(g, x, y, r + 8, sw, sw + 100, WHT, 1);
  // note balloon on a leader
  float bx = x + (x < CX + 60 ? 44.f : -44.f), by = y + (y > CY - 40 ? -40.f : 40.f);
  g.drawLine((int)x, (int)y, (int)bx, (int)by, WHT);
  disc(g, bx, by, 19, BG);
  circ(g, bx, by, 19, WHT);
  char nn[8];
  noteName(m.note, nn);
  pixText(g, bx, by - 7, nn, 2, WHT, 0);
}

void loopRing(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  if (!m.loopPlay && !m.loopRec) return;
  Col c = m.loopRec ? RED : WHT;
  float a1 = loopArc(f, 190, m.loopPos, c, 1);
  V2 h = polar(190, a1);
  arrowHead(g, h.x, h.y, a1 + 90, 10, c);
  char buf[12];
  snprintf(buf, sizeof(buf), "LOOP X%d", m.loopLayers);
  label(g, CX, 120, buf, 1.5f, c, 0);
}

// ------------------------------------------------------------------ PADS
void pads(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char num[4];
  for (int p = 0; p < kNumPads; ++p) {
    PadGeo q = padGeo(p);
    float fl = f.flash(p);
    // knock the grid out of the pad, then draw the outline
    arcFill(g, CX, CY, q.r0, q.r1, q.a0, q.a1, fl > 0.7f ? hex(0x14406E) : BG);
    Col oc = fl > 0.3f ? WHT : (m.seq[p] ? CYN : DIM);
    float w = (p == m.selectedPad) ? 3 : 1;
    if (p == m.selectedPad) oc = YEL;
    arcLine(g, CX, CY, q.r1, q.a0, q.a1, oc, w); arcLine(g, CX, CY, q.r0, q.a0, q.a1, oc, w);
    V2 a = polar(q.r0, q.a0), b = polar(q.r1, q.a0);
    wline(g, a.x, a.y, b.x, b.y, w, oc);
    a = polar(q.r0, q.a1); b = polar(q.r1, q.a1);
    wline(g, a.x, a.y, b.x, b.y, w, oc);
    // section hatching grows outwards with the hit and thins out as it decays
    if (fl > 0.03f) {
      int n = (int)((q.r1 - q.r0 - 6) / 6);
      int lit = (int)(n * fl + 0.99f);
      for (int k = 0; k < lit; ++k) arcLine(g, CX, CY, q.r0 + 5 + k * 6, q.a0 + 2, q.a1 - 2, k == lit - 1 ? WHT : CYN, 1);
      if (fl > 0.55f)
        for (float aa = q.a0 + 3; aa < q.a1 - 2; aa += (p < 8 ? 4.5f : 7.f)) {
          V2 h0 = polar(q.r0 + 4, aa), h1 = polar(q.r1 - 4, aa);
          g.drawLine((int)h0.x, (int)h0.y, (int)h1.x, (int)h1.y, CYN);
        }
    }
    // balloon number
    V2 o = polar(q.rmid, q.amid);
    disc(g, o.x, o.y, 12, BG);
    circ(g, o.x, o.y, 12, fl > 0.3f ? YEL : CYN);
    fmtInt(p + 1, 1, false, num);
    pixText(g, o.x, o.y - (p >= 9 ? 5 : 7), num, p >= 9 ? 1.5f : 2, fl > 0.3f ? YEL : WHT, 0);
  }
  // hub: top view of a drum with two sticks, swing arcs dashed
  disc(g, CX, CY, 66, BG);
  circ(g, CX, CY, 66, WHT);
  float lf = 0, rf = 0;
  for (int p = 0; p < kNumPads; ++p) { float fl = f.flash(p); if (p & 1) rf = fmaxf(rf, fl); else lf = fmaxf(lf, fl); }
  circ(g, CX, CY - 4, 32, WHT); circ(g, CX, CY - 4, 28, CYN);
  dashLine(g, CX - 44, CY - 4, CX + 44, CY - 4, 8, 3, 0, DIM);
  for (int k = -1; k <= 1; k += 2) {
    float hit = k < 0 ? lf : rf;
    float lift = (f.stepped ? (hit > 0.5f ? 0.f : 1.f) : 1 - easeOut(hit)) * 30.f;  // 0 = on the head
    float px = CX + k * 50.f, py = CY + 40.f;                                        // stick pivot (hand)
    float a = (k < 0 ? -58.f + lift * -1.f : -122.f + lift) ;                         // direction of the stick
    V2 tip = polar(40, a, px, py);
    wline(g, px, py, tip.x, tip.y, 3, WHT);
    disc(g, tip.x, tip.y, 3, hit > 0.5f ? YEL : WHT);
    disc(g, px, py, 4, CYN);
    if (k < 0) arcLine(g, px, py, 40, -92, -56, DIM, 1); else arcLine(g, px, py, 40, -124, -88, DIM, 1);
  }
  char buf[16];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  label(g, CX, CY - 16, buf, 2.5f, YEL, 0);
  pixText(g, CX, CY + 6, "BPM", 1.5f, CYN, 0);
  pixText(g, CX, CY - 56, m.kitName && m.kitName[0] ? m.kitName : "KIT", 1.5f, WHT, 0);
  pixText(g, CX, CY + 48, "FIG.3", 1.5f, DIM, 0);
}

// ---------------------------------------------------------------- SAMPLE
void samplePlot(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float x0 = 62, x1 = 404, yc = 226, H = 62;
  rectf(g, x0, yc - H - 4, x1 - x0, 2 * H + 8, BG);
  g.drawLine((int)x0, (int)(yc - H - 4), (int)x0, (int)(yc + H + 4), WHT);
  g.drawLine((int)x0, (int)yc, (int)x1, (int)yc, DIM);
  g.drawLine((int)x0, (int)(yc + H + 4), (int)x1, (int)(yc + H + 4), WHT);
  for (int k = 0; k <= 12; ++k) {
    float x = x0 + (x1 - x0) * k / 12.f;
    g.drawLine((int)x, (int)(yc + H + 4), (int)x, (int)(yc + H + (k % 3 == 0 ? 12 : 8)), WHT);
  }
  if (m.hasSample) {
    float pxu = x0, pyu = yc;
    for (int i = 0; i < kWaveOverview; ++i) {
      int v = m.wave[i] < 0 ? -m.wave[i] : m.wave[i];
      float a = 2 + v / 127.f * (H - 4);
      if (f.stepped) a = floorf(a / 8) * 8 + 2;
      float x = x0 + 4 + (x1 - x0 - 8) * i / (kWaveOverview - 1);
      g.drawLine((int)pxu, (int)pyu, (int)x, (int)(yc - a), WHT);
      g.drawLine((int)pxu, (int)(2 * yc - pyu), (int)x, (int)(yc + a), WHT);
      if ((i & 1) == 0) g.drawLine((int)x, (int)(yc - a), (int)x, (int)(yc + a), DIM);
      pxu = x; pyu = yc - a;
    }
    if (m.playhead >= 0) {
      float x = x0 + 4 + (x1 - x0 - 8) * m.playhead;
      wline(g, x, yc - H - 10, x, yc + H + 4, 2, RED);
      arrowHead(g, x, yc - H - 2, 90, 10, RED);
      char buf[16];
      int ms = (int)(m.playhead * m.sampleSeconds * 100);
      snprintf(buf, sizeof(buf), "T %d.%02d", (ms / 100) % 10, ms % 100);
      label(g, x < CX ? x + 8 : x - 8, yc - H - 22, buf, 1.5f, RED, x < CX ? -1 : 1);
    }
    char buf[16];
    int tenths = (int)(m.sampleSeconds * 10 + 0.5f);
    snprintf(buf, sizeof(buf), "%d.%d S", (tenths / 10) % 100, tenths % 10);
    dimH(g, x0 + 4, x1 - 4, yc + H + 26, buf, CYN);
  } else {
    dashLine(g, x0 + 10, yc - H + 8, x1 - 10, yc + H - 8, 8, 5, 0, DIM); dashLine(g, x0 + 10, yc + H - 8, x1 - 10, yc - H + 8, 8, 5, 0, DIM);
    SegFont t = tech(14, 24, f.blink(1000) ? RED : DIM, 2.2f);
    float w = segWidth(t, "NO SAMPLE");
    rectf(g, CX - w * 0.5f - 8, yc - 18, w + 16, 36, BG);
    segText(g, CX, yc - 12, "NO SAMPLE", t, 0);
    label(g, CX, yc + H + 20, "HOLD BLUE KEY TO RECORD", 1.5f, CYN, 0);
  }
  pixText(g, x0 + 4, yc - H - 22, "FIG.2 SAMPLE", 1.5f, CYN);
}

// ---------------------------------------------------------------- overlays
void recording(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  protractor(f);
  // REC stamp (red pencil, double frame)
  bool bl = f.blink(500);
  Col rc = bl ? RED : hex(0x6A3440);
  SegFont t = tech(20, 32, rc, 3);
  float w = segWidth(t, "REC");
  rectf(g, CX - w * 0.5f - 16, 52, w + 32, 48, BG);
  rectLine(g, CX - w * 0.5f - 14, 54, w + 28, 44, rc); rectLine(g, CX - w * 0.5f - 11, 57, w + 22, 38, rc);
  segText(g, CX, 60, "REC", t, 0);
  // mic elevation drawing with centre line + capsule dimension
  disc(g, 150, 226, 1, BG);
  rectf(g, 96, 150, 112, 150, BG);
  Pen p(g, 150, 220, 4.4f, WHT, BG);
  p.wire = true; p.lw = 1;
  drawMic(p);
  dashLine(g, 150, 160, 150, 290, 10, 3, 0, DIM);
  dimH(g, 130, 170, 164, "", CYN);
  pixText(g, 150, 148, "FIG.1 MIC", 1.5f, CYN, 0);
  for (int k = 0; k < 3; ++k) {  // incoming sound fronts
    float u = f.stepped ? (float)((f.tick + k) % 3) / 3.f : fract(f.sec * 1.2f + k / 3.f);
    arcLine(g, 150, 189, 62 - u * 30, 200, 340, mix(BG, CYN, (0.3f + 0.7f * clamp01(m.recLevel)) * u), 1);
  }
  // big needle gauge = mic level
  float gx = 300, gy = 252, lv = f.q(clamp01(m.recLevel), 12);
  rectf(g, gx - 78, gy - 78, 156, 100, BG);
  arcLine(g, gx, gy, 70, 205, 335, WHT, 2);
  for (int k = 0; k <= 13; ++k) {
    V2 a = polar(70, 205.f + k * 10, gx, gy), b = polar(k % 13 == 0 || k == 6 ? 56 : 62, 205.f + k * 10, gx, gy);
    g.drawLine((int)a.x, (int)a.y, (int)b.x, (int)b.y, WHT);
  }
  arcLine(g, gx, gy, 75, 305, 335, RED, 3);
  V2 n = polar(64, 205 + 130 * lv, gx, gy);
  wline(g, gx, gy, n.x, n.y, 3, YEL);
  disc(g, gx, gy, 5, WHT);
  pixText(g, gx, gy + 10, "MIC LEVEL", 1.5f, CYN, 0);
  // elapsed time as a growing dimension on a 0..max scale
  const float x0 = 96, x1 = 370, y = 332;
  rectf(g, x0 - 8, y - 22, x1 - x0 + 16, 44, BG);
  g.drawLine((int)x0, (int)y + 10, (int)x1, (int)y + 10, DIM);
  for (int k = 0; k <= 12; ++k) {
    float x = x0 + (x1 - x0) * k / 12.f;
    g.drawLine((int)x, (int)y + 10, (int)x, (int)y + (k % 2 == 0 ? 18 : 14), DIM);
  }
  float secs = m.sampleSeconds > 0 ? m.sampleSeconds : m.recProgress * 6.f;
  int tenths = (int)(secs * 10);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d.%d S", (tenths / 10) % 10, tenths % 10);
  float xe = x0 + (x1 - x0) * clamp01(m.recProgress);
  dimH(g, x0, xe, y, "", RED);
  wline(g, x0, y + 10, xe, y + 10, 3, RED);
  SegFont d = tech(14, 24, WHT, 2.2f);
  segText(g, CX, 360, buf, d, 0);
  pixText(g, CX, 394, "SPK MUTED", 1.5f, CYN, 0);
}

// MENU = parts list table
void menu(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  int rows = layout::menuVisibleRows(m), first = layout::menuFirstVisible(m), top = layout::menuTopY(m);
  protractor(f);
  char buf[40];
  snprintf(buf, sizeof(buf), "SETUP  SHEET %d/%d", m.menuSel + 1, m.menuCount);
  label(g, CX, top - 30, buf, 2, CYN, 0);
  for (int r = 0; r <= rows; ++r) {
    float y = (float)(top + r * layout::kMenuRowH);
    float half = sqrtf(fmaxf(0.f, 198.f * 198.f - (y - CY) * (y - CY))) - 8;
    if (half > 170) half = 170;
    g.drawLine((int)(CX - half), (int)y, (int)(CX + half), (int)y, WHT);
  }
  for (int r = 0; r < rows; ++r) {
    int idx = first + r;
    bool sel = idx == m.menuSel;
    float y = (float)(top + r * layout::kMenuRowH), yc = y + layout::kMenuRowH * 0.5f;
    float half = sqrtf(fmaxf(0.f, 198.f * 198.f - (fabsf(yc - CY) + 28) * (fabsf(yc - CY) + 28))) - 8;
    if (half > 170) half = 170;
    const char* lab = m.menu[idx].label ? m.menu[idx].label : "";
    const char* val = m.menu[idx].value ? m.menu[idx].value : "";
    rectf(g, CX - half, y + 1, half * 2, layout::kMenuRowH - 1, sel ? hex(0x123A66) : BG);
    if (sel) {  // hatched margin + red pointer
      float march = f.stepped ? 0 : fract(f.sec) * 8;
      for (float hx = CX - half + march; hx < CX - half + 30; hx += 8)
        g.drawLine((int)hx, (int)(y + layout::kMenuRowH - 2), (int)hx + 10, (int)y + 2, YEL);
      rectLine(g, CX - half, y, half * 2, layout::kMenuRowH + 1, YEL);
      rectLine(g, CX - half + 1, y + 1, half * 2 - 2, layout::kMenuRowH - 1, YEL);
    }
    fmtInt(idx + 1, 1, false, buf);
    circ(g, CX - half + 22, yc, 11, sel ? YEL : DIM);
    disc(g, CX - half + 22, yc, 10, sel ? hex(0x123A66) : BG);
    pixText(g, CX - half + 22, yc - 5, buf, 1.5f, sel ? YEL : CYN, 0);
    pixText(g, CX - half + 42, yc - 9, lab, 2.5f, sel ? WHT : CYN);
    SegFont t = tech(11, 20, sel ? YEL : WHT, sel ? 2.4f : 1.6f);
    segText(g, CX + half - 12, yc - 10, val, t, 1);
  }
}

void toast(const Frame& f) {
  if (f.toast < 0) return;
  Gfx& g = f.g;
  SegFont t = tech(18, 32, WHT, 3);
  float tw = segWidth(t, f.m.toast);
  float w = tw + 48, h = 70, x = CX - w * 0.5f, y = CY - h * 0.5f;
  if (f.toast > 0.92f) return;
  rectf(g, x - 4, y - 4, w + 8, h + 8, BG);
  // the frame is "drawn" around the box, then the lettering appears
  float prog = f.stepped ? 1.f : easeOut(f.toast / 0.22f);
  float per = 2 * (w + h), d = per * prog;
  float seg[4] = {w, h, w, h};
  V2 c[5] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, {x, y}};
  for (int k = 0; k < 4 && d > 0; ++k) {
    float u = fminf(1.f, d / seg[k]);
    wline(g, c[k].x, c[k].y, lerp(c[k].x, c[k + 1].x, u), lerp(c[k].y, c[k + 1].y, u), 2, WHT);
    d -= seg[k];
  }
  if (prog > 0.6f) {
    rectLine(g, x + 5, y + 5, w - 10, h - 10, CYN);
    segText(g, CX, CY - 16, f.m.toast, t, 0);
    // corner registration marks
    for (int k = 0; k < 4; ++k) {
      float mx = (k & 1) ? x + w + 10 : x - 10, my = (k & 2) ? y + h + 10 : y - 10;
      g.drawLine((int)mx - 5, (int)my, (int)mx + 5, (int)my, YEL); g.drawLine((int)mx, (int)my - 5, (int)mx, (int)my + 5, YEL);
    }
  }
}

}  // namespace

static const PlayPal kPlayPal = {BG, GRID, GRID2, DIM, WHT, YEL, hex(0xCFE6FA), hex(0x06182E), {CYN, YEL, RED, hex(0x9AF0C0), hex(0xE8A0FF)}, true};

void renderBlueprint(const Frame& f) {
  const UiModel& m = f.m;
  paper(f);
  if (m.overlay == Overlay::RECORDING) {
    recording(f);
    bezel(f, true);
  } else if (m.overlay == Overlay::MENU) {
    menu(f);
    bezel(f, true);
  } else if (isPlayMode(m.mode)) {
    renderPlay(f, kPlayPal);
    bezel(f, false);
  } else {
    if (m.mode == Mode::PADS) {
      pads(f);
    } else if (m.mode == Mode::KAOS) {
      char bpm[12], nn[8];
      protractor(f);
      trace(f);
      gauge(f, 112, 178);
      bars(f, 290, 180);
      robot(f, 124, 306);
      gears(f, 316, 318);
      titleBlock(f);
      loopRing(f);
      fmtInt((int)(m.bpm + 0.5f), 3, false, bpm);
      infoTable(f, "BPM", bpm, "NOTE", noteName(m.note, nn));
      crosshair(f);
    } else {
      char sec[12], nn[8];
      protractor(f);
      titleBlock(f);
      samplePlot(f);
      Pen p(f.g, 150, 340, 2.0f, m.hasSample ? WHT : DIM, BG);
      p.wire = true; p.lw = 1;
      drawCassette(p, m.touchDown ? rotq(f, f.sec * 220.f) : 0);
      gears(f, 316, 340);
      fmtInt((int)(m.bpm + 0.5f), 3, false, sec);
      infoTable(f, "BPM", sec, "NOTE", noteName(m.note, nn));
      crosshair(f);
    }
    bezel(f, false);
  }
  toast(f);
}

}  // namespace ui
}  // namespace cw
