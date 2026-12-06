// ChaosWatch UI - theme NEON: vector-scope / neon tubes on black, max motion.
// Rotating scope rings, a Lissajous figure that changes shape with the note,
// radial spectrum, comet trail with sparks, beat shock-waves, radar sweep
// over the pads. OBI (an orbit-eye creature) sits in the middle and watches
// your finger.
//
// PERF: glow = two passes (wide dim stroke under a thin bright one), colours
// pre-blended against black. Circles are outlines only (drawCircle), all
// fills are small. Worst case ~700 short strokes per frame.
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

const Col BG = 0x0000;
const Col PNK = hex(0xFF2E88), CYN = hex(0x22E8FF), VIO = hex(0x8A5BFF), YEL = hex(0xFFF04A), GRN = hex(0x3BFF8A);
const Col WHT = hex(0xFFFFFF), DEEP = hex(0x1A1440), DEEP2 = hex(0x2B2168);
const Col kBtn[4] = {CYN, GRN, YEL, PNK};

inline Col dimc(Col c, float k) { return mix(BG, c, k); }

void gline(Gfx& g, float x0, float y0, float x1, float y1, Col c, float w = 2) {
  wline(g, x0, y0, x1, y1, w + 1, c);  // one stroke (the old dim under-stroke doubled the triangle calls)
}
void garc(Gfx& g, float cx, float cy, float r, float a0, float a1, Col c, float w = 2) {
  arcLine(g, cx, cy, r, a0, a1, c, w + 1);
}
void gring(Gfx& g, float cx, float cy, float r, Col c) {
  if (r < 2) return;
  circ(g, cx, cy, r - 1, c); circ(g, cx, cy, r, c);
  circ(g, cx, cy, r + 1, dimc(c, 0.5f));
}
void ntext(Gfx& g, float x, float y, const char* s, float w, float h, Col c, int align = 0, float th = 2) {
  SegFont f; f.w = w; f.h = h; f.gap = w * 0.38f; f.lines = true;
  f.th = th + 0.6f; f.on = c;  // one pass (the glow pass doubled the strokes)
  segText(g, x, y, s, f, align);
}
float ntextW(const char* s, float w) {
  SegFont f; f.w = w; f.gap = w * 0.38f;
  return segWidth(f, s);
}
// Rotation angle: STEPPED = 15 degree steps; CALM (KAOS / SAMPLE / PADS) = `calmStep` degree steps. A slowly turning ring that
// moves a fraction of a pixel per frame changes every pixel of its tiles every frame; stepping it redraws it only when it moves.
inline float rotq(const Frame& f, float deg, float calmStep = 0.f) {
  if (f.stepped) return floorf(deg / 15.f) * 15.f;
  return (f.calm && calmStep > 0.f) ? floorf(deg / calmStep) * calmStep : deg;
}

// ------------------------------------------------------------------ bezel
void bezel(const Frame& f, bool dimAll) {
  SectionScope secRing_(f.g, SEC_RING);
  Gfx& g = f.g; const UiModel& m = f.m;
  for (int i = 0; i < 4; ++i) {
    float c = ringDeg(i);
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    bool on = m.ringActive[i] && !dimAll && lab[0];
    Col col = dimAll ? DEEP2 : kBtn[i];
    if (on) {
      float pulse = (f.stepped || f.calm) ? (f.kick > 0.4f ? 1.f : 0.7f) : 0.7f + 0.3f * f.kick;
      arcFill(g, CX, CY, 209, 230, c - 29, c + 29, dimc(col, 0.42f * pulse));
      arcLine(g, CX, CY, 230.5f, c - 29, c + 29, col, 3);
      arcLine(g, CX, CY, 208.5f, c - 29, c + 29, col, 3);
      pixArc(g, 219.5f, c, lab, 2.5f, WHT, i == 2);
    } else {
      arcLine(g, CX, CY, 231, c - 29, c + 29, dimc(col, 0.55f), 2);
      arcLine(g, CX, CY, 208, c - 29, c + 29, dimc(col, 0.55f), 2);
      pixArc(g, 219.5f, c, lab, 2.5f, col, i == 2);
    }
    V2 a = polar(208, c - 29), b = polar(231, c - 29);
    wline(g, a.x, a.y, b.x, b.y, 2, on ? col : dimc(col, 0.55f));
    a = polar(208, c + 29); b = polar(231, c + 29);
    wline(g, a.x, a.y, b.x, b.y, 2, on ? col : dimc(col, 0.55f));
  }
  uint16_t pat = (m.mode == Mode::PADS && m.selectedPad >= 0 && m.selectedPad < kNumPads) ? m.seq[m.selectedPad] : 0;
  for (int s = 0; s < 16; ++s) {
    float a = stepDeg(s);
    int back = (m.step - s) & 15;  // chase tail behind the play position
    Col c = DEEP2;
    if (!dimAll) {
      if (pat & (1u << s)) c = dimc(PNK, 0.7f);
      if (m.playing) {
        if (back == 0) c = WHT;
        else if (!f.stepped && back < 4) c = dimc(CYN, 1.f - back * 0.25f);
      }
    }
    V2 p0 = polar(212, a), p1 = polar(228, a);
    if (back == 0 && m.playing && !dimAll) wline(g, p0.x, p0.y, p1.x, p1.y, 9, dimc(CYN, 0.45f));
    wline(g, p0.x, p0.y, p1.x, p1.y, 5, c);
  }
}

// ------------------------------------------------------------- scope decor
void scopeBg(const Frame& f, bool spokes) {
  SectionScope secBg_(f.g, SEC_BG);
  Gfx& g = f.g; const UiModel& m = f.m;
  float rot = rotq(f, f.sec * 9.f, 3.f);
  const float kk = f.calm ? (f.kick > 0.4f ? 1.f : 0.f) : f.kick;  // CALM: the rings jump out on the beat instead of breathing (radius changes redraw the whole ring)
  circ(g, CX, CY, 198, DEEP2);
  dashRing(g, CX, CY, 150 + 3 * kk, 10, 5, rot, DEEP2);
  dashRing(g, CX, CY, 100 + 5 * kk, 3, 9, -rot * 1.7f, DEEP2);
  if (spokes)
    for (int k = 0; k < 12; ++k) {
      V2 a = polar(104, rot * 0.5f + k * 30.f), b = polar(146, rot * 0.5f + k * 30.f);
      g.drawLine((int)a.x, (int)a.y, (int)b.x, (int)b.y, DEEP);
    }
  if (m.playing) {  // beat shock-wave
    float wb = f.calm ? floorf(f.beat * 3.f) * (1.f / 3.f) : f.beat;  // CALM: the wave moves in 3 steps per beat
    float r = 30 + wb * 168;
    Col c = dimc(PNK, (1 - wb) * 0.85f);
    circ(g, CX, CY, r, c); circ(g, CX, CY, r + 1, c);
    if (!f.stepped) circ(g, CX, CY, r * 0.6f, dimc(VIO, (1 - wb) * 0.5f));
  }
}

void spectrumRing(const Frame& f, float r1) {
  SectionScope secSpec_(f.g, SEC_SPEC);
  Gfx& g = f.g;
  float rot = rotq(f, f.sec * -14.f, 11.25f);
  for (int i = 0; i < 32; ++i) {
    int band = i < 16 ? i / 2 : (31 - i) / 2;
    float len = 5 + f.spec(band) * 36;
    float a = rot + i * 11.25f;
    V2 p0 = polar(r1, a), p1 = polar(r1 - len, a);
    Col c = hsv(0.5f + 0.4f * tri(i / 32.f + 0.02f * f.sec), 0.85f, 1.f);
    wline(g, p0.x, p0.y, p1.x, p1.y, 3.2f, c);
  }
}

// Lissajous figure: frequency ratio follows the note, size follows level.
void lissajous(const Frame& f, float R) {
  SectionScope secFig_(f.g, SEC_FIG);
  Gfx& g = f.g; const UiModel& m = f.m;
  int note = m.note >= 0 ? m.note : 0;
  float a = 1.f + (float)(note % 4), b = 2.f + (float)((note / 4) % 3);
  if (a == b) b += 1;
  float ph = f.calm ? floorf(f.sec * 5.f) * 15.f : f.sec * 75.f;  // CALM: 5 steps per second
  const int N = 48;
  float px[N + 2], py[N + 2];
  for (int i = 0; i <= N; ++i) {
    float t = 360.f * i / N;
    px[i] = CX + R * fsin(a * t + ph);
    py[i] = CY + R * fsin(b * t);
  }
  // CALM: the hue follows the finger in 8 steps (a hue that changes with every pixel of movement redraws the whole figure each frame)
  Col c = m.note >= 0 ? hsv(0.48f + (f.calm ? floorf(m.tx * 8.f) * 0.125f : m.tx) * 0.45f, 0.8f, 1.f) : VIO;
  Col d = dimc(c, 0.28f);
  (void)d;
  for (int i = 0; i < N; ++i) wline(g, px[i], py[i], px[i + 1], py[i + 1], 2.4f, c);
}

// OBI: orbit-eye creature. Looks at (lx,ly), squints on the beat.
void obi(const Frame& f, float x, float y, float s, float lx, float ly) {
  SectionScope secFig_(f.g, SEC_FIG);
  Gfx& g = f.g;
  float squint = f.stepped ? (f.kick > 0.5f ? 0.45f : 1.f) : 1.f - 0.55f * f.kick * f.kick;
  float dx = lx - x, dy = ly - y, d = sqrtf(dx * dx + dy * dy);
  if (d > 1) { dx = dx / d * fminf(d * 0.08f, 7.f * s); dy = dy / d * fminf(d * 0.08f, 6.f * s * squint); }
  disc(g, x, y, 22 * s, BG);  // punch a hole so the scope figure passes behind
  Pen p(g, x, y, s, CYN, BG);
  p.wire = true; p.lw = 2; p.ky = squint;
  p.ell(0, 0, 20, 20);
  p.ink = dimc(CYN, 0.35f); p.ell(0, 0, 23, 23);
  disc(g, x + dx, y + dy, 9 * s * fminf(1.f, squint + 0.2f), PNK);
  disc(g, x + dx * 1.3f, y + dy * 1.3f, 4 * s, BG);
  disc(g, x + dx * 1.3f - 3 * s, y + dy * 1.3f - 3 * s, 1.6f * s, WHT);
  // two tilted orbits with satellites
  for (int k = 0; k < 2; ++k) {
    Pen o(g, x, y, s, k ? VIO : YEL, BG);
    o.wire = true; o.lw = 1; o.rot = (k ? 28.f : -32.f) + (f.m.tiltOn ? f.m.tiltX * 40.f : 0.f);
    o.ink = dimc(k ? VIO : YEL, 0.55f);
    o.ell(0, 0, 33, 10);
    float a = rotq(f, f.sec * (k ? 150.f : -210.f) + k * 90.f);
    V2 sp = o.at(33 * fcos(a), 10 * fsin(a));
    disc(g, sp.x, sp.y, 3.2f * s, k ? VIO : YEL);
  }
}

// Comet trail + sparks + ripples at the finger.
void comet(const Frame& f, Col head) {
  SectionScope secTrail_(f.g, SEC_TRAIL);
  Gfx& g = f.g; const UiModel& m = f.m;
  float px = 0, py = 0;
  bool have = false;
  struct { bool on; int x, y, w, h; Col c; } pend = {false, 0, 0, 0, 0, 0};
  // CALM: every second point of the newest 16 (half the strokes, a shorter tail); the finger-driven parts redraw on every frame
  const int first = f.calm ? 15 : kTrailLen - 1, stride = f.calm ? 2 : 1;
  for (int i = first; i >= 0; i -= stride) {
    float x, y, life;
    if (!f.trail(i, x, y, life)) {
      have = false;
      if (pend.on) { g.fillRect(pend.x, pend.y, pend.w, pend.h, pend.c); pend.on = false; }
      continue;
    }
    Col c = mix(dimc(VIO, 0.5f), head, life);
    if (f.stepped) {
      float h = 3 + 6 * life;
      // A held finger stacks many squares on one spot; a square that the next one (drawn right after it) covers completely
      // is never seen, so it is not drawn (same pixels, fewer calls).
      int rx = (int)(x - h), ry = (int)(y - h), rw = (int)(h * 2), rh = (int)(h * 2);
      if (pend.on && !(rx <= pend.x && ry <= pend.y && rx + rw >= pend.x + pend.w && ry + rh >= pend.y + pend.h))
        g.fillRect(pend.x, pend.y, pend.w, pend.h, pend.c);
      pend = {true, rx, ry, rw, rh, dimc(c, 0.35f + 0.65f * life)};
    } else {
      if (have) {
        wline(g, px, py, x, y, 2.5f + 7 * life, mix(dimc(c, 0.4f), c, life));  // one stroke: thick and bright when fresh
      }
      // sparks drift away from the path as the point ages
      if (i > 1 && (f.calm ? (i & 3) == 3 : (i & 1))) {
        float age = 1 - life;
        float a = hashf((uint32_t)(i * 97 + (int)(m.trailX[i] * 4099))) * 360.f;
        V2 s = polar(6 + age * 44, a, x, y);
        g.fillRect((int)s.x - 1, (int)s.y - 1, 3, 3, dimc(i % 4 == 1 ? YEL : CYN, life));
      }
    }
    px = x; py = y; have = true;
  }
  if (pend.on) g.fillRect(pend.x, pend.y, pend.w, pend.h, pend.c);
  if (!m.touchDown && !m.fxActive) return;
  float x = f.tx, y = f.ty;
  if (m.fxActive) {  // chromatic split
    float o = f.stepped ? 6 : 4 + 4 * fsin(f.sec * 900.f);
    circ(g, x - o, y, 24, CYN); circ(g, x + o, y, 24, PNK);
  }
  // ripples
  for (int k = 0; k < (f.calm ? 1 : 2); ++k) {  // CALM: one ripple
    float t = fract(f.sec * 1.6f + k * 0.5f);
    circ(g, x, y, f.snap(14 + t * 64, 16), dimc(head, (1 - t) * 0.8f));
  }
  gring(g, x, y, 15 + 4 * f.kick, WHT);
  disc(g, x, y, 5, head);
  // orbiting markers
  float rot = rotq(f, f.sec * 240.f);
  for (int k = 0; k < 3; ++k) {
    V2 a = polar(27, rot + k * 120.f, x, y);
    arrowHead(g, a.x, a.y, rot + k * 120.f + 180, 9, YEL);
  }
  // hairlines to the rim. CALM: they stop 120 px from the finger and follow it in 12 px steps (a full-length line that moves with
  // the finger redraws a whole column and row of tiles on every frame)
  if (f.calm) {
    int hx = (int)(floorf(x / 12.f) * 12.f), hy = (int)(floorf(y / 12.f) * 12.f);
    g.drawLine(hx, hy - 34, hx, hy - 120, DEEP2); g.drawLine(hx, hy + 34, hx, hy + 120, DEEP2);
    g.drawLine(hx - 34, hy, hx - 120, hy, DEEP2); g.drawLine(hx + 34, hy, hx + 120, hy, DEEP2);
    return;
  }
  g.drawLine((int)x, (int)CY - 196, (int)x, (int)y - 34, DEEP2); g.drawLine((int)x, (int)y + 34, (int)x, (int)CY + 196, DEEP2);
  g.drawLine((int)CX - 196, (int)y, (int)x - 34, (int)y, DEEP2); g.drawLine((int)x + 34, (int)y, (int)CX + 196, (int)y, DEEP2);
}

void hudTop(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char buf[24], num[8];
  fmtInt((m.program % 100) + 1, 2, true, num);
  const char* name = m.fxActive ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : "");
  float wn = ntextW(num, 13), wa = ntextW(name, 15);
  float x = CX - (wn + 14 + wa) * 0.5f;
  bool flick = m.fxActive && hashf((uint32_t)f.tick * 77u) < 0.35f;
  ntext(g, x, 54, num, 13, 24, YEL, -1);
  ntext(g, x + wn + 14, 52, name, 15, 28, flick ? WHT : (m.fxActive ? PNK : CYN), -1, 2.4f);
  snprintf(buf, sizeof(buf), "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  pixText(g, CX, 90, buf, 2, dimc(VIO, 0.95f), 0);
  // loop: arc that fills with the loop position, one tick per layer
  if (m.loopPlay || m.loopRec) {
    Col lc = m.loopRec ? PNK : GRN;
    loopArc(f, 190, m.loopPos, dimc(lc, 0.7f), 2);
    for (int i = 0; i < m.loopLayers && i < 4; ++i) rectf(g, CX - 16 + i * 9, 110, 6, 6, lc);
  }
}

void hudBottom(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char buf[12], nn[8];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  noteName(m.note, nn);
  ntext(g, CX - 22, 362, buf, 13, 24, GRN, 1);
  pixText(g, CX - 44, 394, "BPM", 2, dimc(GRN, 0.7f), 0);
  ntext(g, CX + 22, 362, nn, 13, 24, m.note >= 0 ? PNK : DEEP2, -1);
  pixText(g, CX + 46, 394, "NOTE", 2, dimc(PNK, 0.7f), 0);
  disc(g, CX, 374, f.stepped ? (f.kick > 0.4f ? 6.f : 3.f) : 3 + 4 * f.kick, YEL);
  drawBattery(g, CX - 11, 396, 22, 10, m.batteryPct, m.charging, dimc(CYN, 0.7f), m.batteryPct < 20 ? PNK : CYN, BG);
}

void kaos(const Frame& f) {
  const UiModel& m = f.m;
  scopeBg(f, true);
  spectrumRing(f, 197);
  float R = 78 + 30 * f.level;
  lissajous(f, R);
  obi(f, CX, CY, 1.45f, m.touchDown ? f.tx : CX + 40 * fsin(f.sec * 40), m.touchDown ? f.ty : CY + 20 * fsin(f.sec * 55));
  hudTop(f);
  hudBottom(f);
  comet(f, m.fxActive ? YEL : PNK);
  if (m.fxActive) {  // glitch slices
    Gfx& g = f.g;
    for (int k = 0; k < 7; ++k) {
      uint32_t h = hash32((uint32_t)(f.tick * 31 + k + (f.stepped ? 0 : (int)(f.t / 50) * 131)));
      float y = 60 + (h & 0xFF) * 1.35f, w = 40 + ((h >> 8) & 0x7F), x = 60 + ((h >> 16) & 0xFF);
      rectf(g, x, y, w, 3, dimc((k & 1) ? CYN : PNK, 0.75f));
    }
  }
}

// ------------------------------------------------------------------ PADS
Col padColor(int p) { return p < 8 ? hsv(0.83f + p / 8.f * 0.5f, 0.85f, 1.f) : hsv(0.45f + (p - 8) / 8.f * 0.2f, 0.8f, 1.f); }

void pads(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char num[4];
  // radar sweep: once per bar
  if (m.playing) {
    float sweep = -90.f + (m.step + ((f.stepped || f.calm) ? 0.f : fract(m.beatPhase * 4))) * 22.5f;  // CALM: the radar ticks with the step (a sweep that moves every frame redraws its 5 long strokes each time)
    for (int k = 4; k >= 0; --k) {
      V2 a = polar(layout::kPadHubR + 2, sweep - k * 3.f), b = polar(203, sweep - k * 3.f);
      wline(g, a.x, a.y, b.x, b.y, k == 0 ? 3 : 2, k == 0 ? WHT : dimc(CYN, 0.5f - k * 0.1f));
    }
  }
  for (int p = 0; p < kNumPads; ++p) {
    PadGeo q = padGeo(p);
    Col col = padColor(p);
    float fl = f.flash(p);
    float in = 2;
    if (fl > 0.02f) arcFill(g, CX, CY, q.r0 + in, q.r1 - in, q.a0 + 0.5f, q.a1 - 0.5f, dimc(col, 0.15f + 0.6f * fl));
    Col edge = fl > 0.6f ? WHT : mix(dimc(col, m.seq[p] ? 0.75f : 0.45f), col, fl);
    float w = fl > 0.3f ? 3 : 2;
    arcLine(g, CX, CY, q.r1, q.a0, q.a1, edge, w);
    arcLine(g, CX, CY, q.r0, q.a0, q.a1, edge, w);
    V2 a = polar(q.r0, q.a0), b = polar(q.r1, q.a0);
    wline(g, a.x, a.y, b.x, b.y, w, edge);
    a = polar(q.r0, q.a1); b = polar(q.r1, q.a1);
    wline(g, a.x, a.y, b.x, b.y, w, edge);
    V2 o = polar(q.rmid, q.amid);
    fmtInt(p + 1, 1, false, num);
    ntext(g, o.x, o.y - 11, num, 11, 22, fl > 0.4f ? WHT : col, 0, 2);
    if (p == m.selectedPad) {
      float rot = rotq(f, f.sec * 60.f, 6.f);
      float da = (p < 8 ? 6.f : 10.f);
      for (float aa = q.a0 + fmodf(rot, da * 2); aa < q.a1 - da; aa += da * 2) {
        arcLine(g, CX, CY, q.r1 - 6, aa, aa + da, WHT, 2);
        arcLine(g, CX, CY, q.r0 + 6, aa, aa + da, WHT, 2);
      }
    }
    if (fl > 0.04f && !f.stepped) {  // shock arc + sparks
      float t = 1 - fl;
      arcLine(g, CX, CY, q.rmid + (q.r1 - q.rmid) * easeOut(t), q.a0 + 2, q.a1 - 2, dimc(WHT, fl), 2);
      arcLine(g, CX, CY, q.rmid - (q.rmid - q.r0) * easeOut(t), q.a0 + 2, q.a1 - 2, dimc(WHT, fl), 2);
      for (int k = 0; k < 4; ++k) {
        float ang = hashf((uint32_t)(p * 13 + k * 7)) * 360.f;
        V2 s = polar(8 + 34 * easeOut(t), ang, o.x, o.y);
        g.fillRect((int)s.x - 2, (int)s.y - 2, 4, 4, dimc(k & 1 ? YEL : col, fl));
      }
    }
  }
  // hub: counter-rotating polygons breathing with the level
  float rot = rotq(f, f.sec * 40.f, 6.f);
  float mx = 0;
  for (int p = 0; p < kNumPads; ++p) mx = fmaxf(mx, f.flash(p));
  ngon(g, CX, CY, 62 - 4 * mx, 8, rot, dimc(VIO, 0.8f), 2);
  ngon(g, CX, CY, 52 + 6 * mx, 3, -rot * 1.5f, dimc(PNK, 0.5f + 0.5f * mx), 2);
  ngon(g, CX, CY, 52 + 6 * mx, 3, -rot * 1.5f + 60, dimc(CYN, 0.5f + 0.5f * mx), 2);
  char buf[12];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  disc(g, CX, CY, 34, BG);
  ntext(g, CX, CY - 15, buf, 11, 22, WHT, 0);
  pixText(g, CX, CY + 12, m.kitName && m.kitName[0] ? m.kitName : "KIT", 2, YEL, 0);
  pixText(g, CX, CY - 32, "BPM", 1.5f, dimc(GRN, 0.8f), 0);
}

// ---------------------------------------------------------------- SAMPLE
void sample(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  scopeBg(f, false);
  const float R = 132;
  float rot = -90;
  const float kk = f.calm ? (f.kick > 0.4f ? 1.f : 0.f) : f.kick;  // CALM: the 96 bars swell on the beat (2 states), not on every kick step
  if (m.hasSample) {
    int ph = m.playhead >= 0 ? (int)(m.playhead * kWaveOverview) : -1;
    for (int i = 0; i < kWaveOverview; ++i) {
      int v = m.wave[i] < 0 ? -m.wave[i] : m.wave[i];
      float amp = 3 + v / 127.f * 44 * (0.85f + 0.15f * kk);
      float a = rot + 360.f * i / kWaveOverview;
      int back = ph >= 0 ? (ph - i + kWaveOverview) % kWaveOverview : 99;
      Col c = hsv(0.5f + 0.42f * tri((float)i / kWaveOverview), 0.85f, 1.f);
      if (back == 0) c = WHT;
      else if (back < 8 && !f.stepped) c = mix(c, WHT, 0.6f - back * 0.07f);
      else c = dimc(c, 0.75f);
      V2 p0 = polar(R - amp, a), p1 = polar(R + amp, a);
      wline(g, p0.x, p0.y, p1.x, p1.y, back == 0 ? 4 : 2.5f, c);
    }
    if (ph >= 0) {
      float a = rot + 360.f * m.playhead;
      V2 p0 = polar(70, a), p1 = polar(192, a);
      wline(g, p0.x, p0.y, p1.x, p1.y, 1, dimc(WHT, 0.6f));
      disc(g, p1.x, p1.y, 5, WHT);
    }
  } else {
    dashRing(g, CX, CY, R, 6, 6, rotq(f, f.sec * 30.f), DEEP2, 3);
    bool on = hashf((uint32_t)f.tick * 91u) > 0.25f;
    ntext(g, CX, 290, "NO SAMPLE", 12, 22, on ? PNK : dimc(PNK, 0.4f), 0);
    pixText(g, CX, 324, "HOLD BLUE KEY", 2, CYN, 0);
  }
  // centre: wireframe cassette, reels spin while playing
  Pen p(g, CX, CY - 4, 2.7f, m.hasSample ? CYN : DEEP2, BG);
  p.wire = true; p.lw = 2;
  drawCassette(p, m.touchDown ? rotq(f, f.sec * 260.f) : 0);
  char buf[16], num[8], nn[8];
  int tenths = (int)(m.sampleSeconds * 10 + 0.5f);
  snprintf(buf, sizeof(buf), "%d.%dS", (tenths / 10) % 100, tenths % 10);
  if (m.hasSample) pixText(g, CX, CY + 30, buf, 2, YEL, 0);
  // labels
  fmtInt((m.program % 100) + 1, 2, true, num);
  const char* name = m.fxActive ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : "");
  float wn = ntextW(num, 11), wa = ntextW(name, 12);
  float x = CX - (wn + 12 + wa) * 0.5f;
  disc(g, CX, 178, 1, BG);
  rectf(g, x - 6, 166, wn + wa + 24, 30, BG);
  ntext(g, x, 170, num, 11, 20, YEL, -1);
  ntext(g, x + wn + 12, 170, name, 12, 20, m.fxActive ? PNK : CYN, -1);
  noteName(m.note, nn);
  if (m.hasSample) {
    rectf(g, CX - 30, 284, 60, 26, BG);
    pixText(g, CX, 287, nn, 3, m.note >= 0 ? PNK : DEEP2, 0);
  }
  comet(f, m.fxActive ? YEL : PNK);
}

// ---------------------------------------------------------------- overlays
void recording(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  float lv = f.q(clamp01(m.recLevel), 8);
  // sound rings pushed out by the mic level
  for (int k = 0; k < 4; ++k) {
    float t = fract(f.sec * 0.9f + k * 0.25f);
    float r = f.snap(60 + t * 110, 14);
    circ(g, CX, CY - 10, r, dimc(k & 1 ? VIO : PNK, (1 - t) * (0.25f + 0.75f * lv)));
    circ(g, CX, CY - 10, r + 1, dimc(k & 1 ? VIO : PNK, (1 - t) * (0.25f + 0.75f * lv) * 0.6f));
  }
  // progress tube
  dashRing(g, CX, CY, 192, 2, 4, 0, DEEP2, 3);
  float a1 = -90 + 360 * clamp01(m.recProgress);
  garc(g, CX, CY, 192, -90, a1, PNK, 4);
  V2 h = polar(192, a1);
  disc(g, h.x, h.y, 7, WHT);
  // level wings: 12 bars on each side
  for (int i = 0; i < 12; ++i) {
    float bl = clamp01(lv * 1.3f - fabsf(i - 5.5f) * 0.07f) * (0.5f + 0.5f * hashf((uint32_t)(i * 17 + f.t / 60u)));
    float hh = 4 + 38 * bl;
    Col c = hsv(0.9f - i * 0.03f, 0.8f, 1);
    rectf(g, CX - 150 + i * 7, CY - 10 - hh, 4, hh * 2, c);
    rectf(g, CX + 150 - i * 7 - 4, CY - 10 - hh, 4, hh * 2, c);
  }
  disc(g, CX, CY - 10, 50, BG);
  Pen p(g, CX, CY - 12, 3.8f, WHT, BG);
  p.wire = true; p.lw = 2;
  drawMic(p);
  bool on = f.blink(500) || hashf((uint32_t)f.tick * 13u) > 0.9f;
  ntext(g, CX + 12, 62, "REC", 18, 30, on ? PNK : dimc(PNK, 0.3f), 0, 3);
  disc(g, CX - 46, 77, 8, on ? PNK : dimc(PNK, 0.3f));
  float secs = m.sampleSeconds > 0 ? m.sampleSeconds : m.recProgress * 6.f;
  int tenths = (int)(secs * 10);
  char buf[12];
  snprintf(buf, sizeof(buf), "%d.%d", (tenths / 10) % 10, tenths % 10);
  ntext(g, CX, 318, buf, 18, 32, CYN, 0, 3);
  pixText(g, CX, 364, "SPK MUTED", 2, dimc(YEL, 0.8f), 0);
}

void menu(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  int rows = layout::menuVisibleRows(m), first = layout::menuFirstVisible(m), top = layout::menuTopY(m);
  float rot = rotq(f, f.sec * 12.f);
  dashRing(g, CX, CY, 197, 4, 8, rot, DEEP2, 2);
  bool flick = hashf((uint32_t)(f.t / 90u) * 7u) < 0.08f;
  ntext(g, CX, top - 40, "SETUP", 15, 26, flick ? dimc(PNK, 0.4f) : PNK, 0, 2.6f);
  for (int r = 0; r < rows; ++r) {
    int idx = first + r;
    bool sel = idx == m.menuSel;
    float y = (float)(top + r * layout::kMenuRowH), yc = y + layout::kMenuRowH * 0.5f;
    float half = sqrtf(fmaxf(0.f, 196.f * 196.f - (fabsf(yc - CY) + 22) * (fabsf(yc - CY) + 22))) - 4;
    const char* lab = m.menu[idx].label ? m.menu[idx].label : "";
    const char* val = m.menu[idx].value ? m.menu[idx].value : "";
    if (sel) {
      float x0 = CX - half, x1 = CX + half, y0 = y + 6, y1 = y + layout::kMenuRowH - 6;
      rectf(g, x0, y0, half * 2, y1 - y0, dimc(CYN, 0.12f));
      gline(g, x0, y0, x1, y0, CYN); gline(g, x0, y1, x1, y1, CYN);
      gline(g, x0, y0, x0, y1, CYN); gline(g, x1, y0, x1, y1, CYN);
      // light runner around the frame
      float per = 2 * (half * 2 + (y1 - y0));
      float u = f.stepped ? (f.tick % 16) / 16.f * per : fract(f.sec * 0.6f) * per;
      float rx, ry;
      if (u < half * 2) { rx = x0 + u; ry = y0; }
      else if (u < half * 2 + (y1 - y0)) { rx = x1; ry = y0 + (u - half * 2); }
      else if (u < half * 4 + (y1 - y0)) { rx = x1 - (u - half * 2 - (y1 - y0)); ry = y1; }
      else { rx = x0; ry = y1 - (u - half * 4 - (y1 - y0)); }
      disc(g, rx, ry, 4, WHT);
    }
    pixText(g, CX - half + 14, yc - 9, lab, 2.5f, sel ? WHT : dimc(CYN, 0.7f));
    ntext(g, CX + half - 14, yc - 11, val, 11, 22, sel ? YEL : dimc(PNK, 0.75f), 1, sel ? 2.2f : 1.7f);
  }
  for (int i = 0; i < m.menuCount && i < kMaxMenuItems; ++i) {
    float x = CX - (m.menuCount - 1) * 7.f + i * 14.f;
    disc(g, x, top + rows * layout::kMenuRowH + 18.f, i == m.menuSel ? 5.f : 2.f, i == m.menuSel ? YEL : DEEP2);
  }
}

void toast(const Frame& f) {
  if (f.toast < 0) return;
  Gfx& g = f.g;
  float w = 18, h = 34;
  float tw = ntextW(f.m.toast, w);
  // neon sign: flickers on, hums, snaps off
  bool on = true;
  if (f.toast < 0.14f) on = hashf((uint32_t)(f.t / 40u) * 29u) > 0.45f;
  if (f.toast > 0.9f) on = hashf((uint32_t)(f.t / 40u) * 31u) > 0.6f;
  float grow = f.stepped ? 1.f : easeOut(f.toast / 0.12f);
  float bw = (tw + 52) * grow, bh = 74;
  float x0 = CX - bw * 0.5f, y0 = CY - bh * 0.5f;
  rectf(g, x0 - 6, y0 - 6, bw + 12, bh + 12, BG);
  Col c = on ? PNK : dimc(PNK, 0.25f);
  gline(g, x0, y0, x0 + bw, y0, c, 3); gline(g, x0, y0 + bh, x0 + bw, y0 + bh, c, 3);
  gline(g, x0, y0, x0, y0 + bh, c, 3); gline(g, x0 + bw, y0, x0 + bw, y0 + bh, c, 3);
  if (grow > 0.85f) ntext(g, CX, CY - h * 0.5f, f.m.toast, w, h, on ? WHT : dimc(CYN, 0.3f), 0, 3);
}

}  // namespace

static const PlayPal kPlayPal = {BG, DEEP, DEEP2, hex(0x5A4CA0), WHT, WHT, hex(0xD8E4FF), hex(0x120D30), {PNK, CYN, YEL, GRN, VIO}, true};

void renderNeon(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  g.fillScreen(BG);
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
    if (m.mode == Mode::PADS) pads(f);
    else if (m.mode == Mode::KAOS) kaos(f);
    else sample(f);
    arcFill(g, CX, CY, 204, 236, 0, 360, BG);  // keep trails / sparks off the bezel
    bezel(f, false);
  }
  toast(f);
}

}  // namespace ui
}  // namespace cw
