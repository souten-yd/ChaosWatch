// ChaosWatch - CoreS3 native UI: the play surfaces (KAOS / SAMPLE XY pad, PADS, PIANO, GUITAR, GRID).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui/s3/S3Draw.h"

namespace cw {
namespace s3 {

using namespace ui;

namespace {
constexpr int X0 = kPlayX, Y0 = kPlayY, PW = kPlayW, PH = kPlayH, X1 = kPlayX + kPlayW, Y1 = kPlayY + kPlayH;

void surface(Ctx& c) { c.g.fillRect(X0, Y0, PW, PH, c.p.surf); }

// The eight spectrum bands as stacks of blocks growing from the bottom edge (the sound moves the floor of the pad). Blocks have
// fixed places, so a frame only redraws the blocks that switch on or off.
void spectrum(Ctx& c, Col col) {
  Col body = mix(c.p.surf, col, c.p.light ? 0.34f : 0.24f), top = mix(c.p.surf, col, c.p.light ? 0.80f : 0.62f);
  for (int b = 0; b < 8; ++b) {
    int n = (int)(clamp01(c.m.spectrum[b]) * 7.f + 0.5f);
    int x = X0 + 4 + b * 34;
    for (int k = 0; k < n; ++k) c.g.fillRoundRect(x, Y1 - 8 - k * 8, 30, 6, 2, k == n - 1 ? top : body);
    if (!n) c.g.fillRect(x, Y1 - 2, 30, 2, body);
  }
}

// finger trail (a comet with a rainbow tail), cursor with edge pointers, the ring that spreads from where the finger landed
void fingerFx(Ctx& c, Col col) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  for (int i = kTrailLen - 1; i >= 1; --i) {
    if (m.trailAge[i] == 255) continue;
    float life = 1.f - m.trailAge[i] * (1.f / 255.f);
    Col tc = mix(c.p.surf, hsv(0.93f + i * 0.035f, c.p.light ? 0.80f : 0.70f, 1.f), 0.30f + 0.70f * life);
    g.fillCircle(playPx(m.trailX[i]), playPy(m.trailY[i]), 1 + (int)(life * 6.f), tc);
  }
  if (!m.touchDown) return;
  int px = playPx(m.tx), py = playPy(m.ty);
  // pointers on the left and bottom edges instead of full cross hair lines (little to redraw when the finger moves)
  g.fillTriangle(X0, py - 6, X0, py + 6, X0 + 8, py, col);
  g.fillTriangle(px - 6, Y1 - 1, px + 6, Y1 - 1, px, Y1 - 9, col);
  uint32_t age = m.nowMs - m.touchDownMs;
  if (m.touchDownMs && age < 320) {
    int r = 14 + (int)(age * 0.11f);
    Col rc = mix(col, c.p.surf, age / 320.f);
    g.drawCircle(px, py, r, rc);
    g.drawCircle(px, py, r + 1, rc);
  }
  Col hair = mix(c.p.surf, col, 0.6f);
  g.fillRect(px - 24, py, 49, 1, hair);
  g.fillRect(px, py - 24, 1, 49, hair);
  g.fillCircle(px, py, 12, c.p.light ? c.p.ink : kWhite);
  g.fillCircle(px, py, 9, col);
  g.fillCircle(px - 3, py - 3, 2, kWhite);
}

// where the gesture loop is: 23 lamps along the top edge (red while it records). Fixed places: one lamp changes at a time.
void loopBar(Ctx& c) {
  const UiModel& m = c.m;
  if (!m.loopPlay && !m.loopRec) return;
  Col lc = m.loopRec ? kRed : c.acc, off = mix(c.p.surf, lc, 0.28f);
  int n = (int)(clamp01(m.loopPos) * 23.f);
  for (int i = 0; i < 23; ++i) c.g.fillRect(X0 + i * 12, Y0, 11, 3, i <= n ? lc : off);
}

void noteHud(Ctx& c) {
  const UiModel& m = c.m;
  char nb[8];
  text(c.g, X0 + 8, Y0 + 8, noteName(m.note, nb), 3, m.note >= 0 ? c.accText : c.p.line);
  char b[24];
  snprintf(b, sizeof b, "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  text(c.g, X1 - 8, Y0 + 8, b, 1, c.p.dim, 1);
  snprintf(b, sizeof b, "%d BPM", (int)(m.bpm + 0.5f));
  text(c.g, X1 - 8, Y0 + 19, b, 1, c.p.dim, 1);
}

// ---------------------------------------------------------------------------------------------- KAOS
void drawKaos(Ctx& c, bool gridRec) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  surface(c);
  for (int y = Y0 + 12; y < Y1; y += 25)
    for (int x = X0 + 11; x < X1; x += 23) g.fillRect(x, y, 2, 2, c.p.line);
  spectrum(c, c.acc);
  noteHud(c);
  if (gridRec) {  // GRID is recording one bar of this pad into a clip
    bool wait = m.gridRecPhase == 1;
    Col r = wait ? (c.blink(300) ? kRed : mix(c.p.surf, kRed, 0.4f)) : kRed;
    g.fillRect(X0, Y0, PW, 3, mix(c.p.surf, kRed, 0.35f));
    if (!wait) g.fillRect(X0, Y0, (int)(clamp01(m.barPos) * PW), 3, kRed);
    g.fillRect(X0, Y1 - 3, PW, 3, r);
    g.fillRect(X0, Y0, 3, PH, r);
    g.fillRect(X1 - 3, Y0, 3, PH, r);
    text(g, X0 + PW / 2, Y0 + 40, wait ? "WAIT FOR THE BAR" : "DRAW NOW", 2, c.onSurf(kRed), 0);
  } else {
    loopBar(c);
  }
  if (!m.fxArmed) fingerFx(c, c.acc);
}

// ---------------------------------------------------------------------------------------------- SAMPLE
void drawSample(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  surface(c);
  int cy = Y0 + PH / 2 + 6;
  g.fillRect(X0, cy, PW, 1, c.p.line);
  if (m.hasSample) {
    Col wc = mix(c.p.surf, c.acc, c.p.light ? 0.9f : 0.6f), hot = c.p.light ? c.p.ink : kWhite;
    int ph = m.playhead >= 0 ? (int)(clamp01(m.playhead) * 91.f) : -9;
    for (int i = 0; i < 92; ++i) {
      int a = m.wave[i * kWaveOverview / 92];
      if (a < 0) a = -a;
      int h = 1 + a * 76 / 127;
      int d = i - ph;
      g.fillRect(X0 + i * 3, cy - h, 2, 2 * h + 1, (d >= -1 && d <= 1) ? hot : wc);
    }
    if (m.playhead >= 0) {  // a pointer above the bars that are playing
      int x = X0 + ph * 3;
      g.fillTriangle(x - 5, cy - 86, x + 6, cy - 86, x, cy - 78, hot);
    }
  } else {
    text(g, X0 + PW / 2, cy - 30, "NO SAMPLE", 2, c.p.dim, 0);
    text(g, X0 + PW / 2, cy + 16, "TAP REC AND MAKE A NOISE", 1, c.p.dim, 0);
  }
  noteHud(c);
  char b[16];
  snprintf(b, sizeof b, "%d.%d S", (int)m.sampleSeconds, (int)(m.sampleSeconds * 10.f) % 10);
  text(g, X1 - 8, Y0 + 30, b, 1, c.accText, 1);
  loopBar(c);
  if (!m.fxArmed) fingerFx(c, c.acc);
}

// ---------------------------------------------------------------------------------------------- PADS
Col padColor(int pad) {
  static const Col rows[4] = {kOrange, kYellow, kCyan, kViolet};  // bottom row .. top row
  return rows[(pad >> 2) & 3];
}
void drawPads(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  surface(c);
  // step strip: the selected pad's 16 steps, the running step on top
  int sel = m.selectedPad >= 0 && m.selectedPad < kNumPads ? m.selectedPad : -1;
  for (int s = 0; s < 16; ++s) {
    int x0 = X0 + PW * s / 16, x1 = X0 + PW * (s + 1) / 16;
    bool on = sel >= 0 && ((m.seq[sel] >> s) & 1);
    bool cur = m.playing && s == (m.step & 15);
    Col base = (s & 3) == 0 ? c.p.line : c.p.surf2;
    Col fc = on ? padColor(sel) : base;
    if (cur) fc = on ? kWhite : mix(base, c.p.ink, 0.55f);
    g.fillRoundRect(x0 + 1, Y0 + 2, x1 - x0 - 2, kStepH - 5, 3, fc);
    if (c.p.light) g.drawRoundRect(x0 + 1, Y0 + 2, x1 - x0 - 2, kStepH - 5, 3, on || cur ? c.p.ink : c.p.line);
  }
  for (int pd = 0; pd < kNumPads; ++pd) {
    Rect r = padRect(pd);
    float f = (float)((m.padFlash[pd] + 42) / 85) * (1.f / 3.f);  // 4 steps: a pad is redrawn 3 times per hit, not every frame
    Col base = padColor(pd);
    Col fc = mix(c.p.light ? base : mix(base, kDark, 0.30f), kWhite, f * 0.9f);
    int press = f > 0.6f ? 4 : (f > 0.25f ? 2 : 0);
    cap(c, r.x + 2, r.y + 1, r.w - 4, r.h - 7, 8, fc, press, 4);
    int oy = r.y + 1 + press;
    if (pd == sel) {
      g.drawRoundRect(r.x + 4, oy + 2, r.w - 8, r.h - 11, 6, kDark);
      g.drawRoundRect(r.x + 5, oy + 3, r.w - 10, r.h - 13, 5, kDark);
    }
    char nb[12];
    snprintf(nb, sizeof nb, "%d", pd + 1);
    text(g, r.x + 10, oy + 7, nb, 2, mix(fc, kDark, 0.72f));
    // this pad's pattern as 16 tiny lamps along its bottom edge
    if (m.seq[pd]) {  // (static: the running step is shown by the strip on top)
      int lx = r.x + (r.w - 47) / 2, ly = oy + r.h - 15;
      for (int s = 0; s < 16; ++s) {
        bool on = (m.seq[pd] >> s) & 1;
        if (on) g.fillRect(lx + s * 3, ly, 2, 3, kDark);
        else if ((s & 3) == 0) g.fillRect(lx + s * 3, ly + 2, 2, 1, mix(fc, kDark, 0.45f));
      }
    }
  }
}

// ---------------------------------------------------------------------------------------------- PIANO
void drawPiano(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  int size = m.pianoSize;
  g.fillRect(X0, Y0, PW, PH, kDark);
  const Col ivory = hex(0xFBF6E9), ivoryLip = hex(0xC9C0AC), ebony = hex(0x231E38), ebonyLip = hex(0x0A0812);
  for (int pass = 0; pass < 2; ++pass)  // white keys, then the black keys on top
    for (int semi = 0; semi < kPianoKeys; ++semi) {
      if (!pianoKeyExists(semi, size) || (int)pianoIsBlack(semi) != pass) continue;
      int x, y, w, h;
      pianoKeyRect(semi, x, y, w, h, size);
      float lit = (float)((m.keyLit[semi] + 42) / 85) * (1.f / 3.f);  // the glow fades in 3 steps (a key is not redrawn every frame)
      bool down = m.keyLit[semi] > 200;
      int role = m.keyRole[semi];
      if (!pass) {
        int lip = down ? 2 : 7;
        g.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 5, mix(ivoryLip, c.acc, lit * 0.6f));
        g.fillRoundRect(x + 1, y + 1, w - 2, h - 2 - lip, 5, mix(ivory, c.acc, lit * 0.85f));
        int by = y + h - lip - 14;
        if (role == 2) g.fillCircle(x + w / 2, by, 5, kPink);
        else if (role == 1) g.fillCircle(x + w / 2, by, 3, hex(0xA9A1B5));
        if (semi % 12 == 0) {
          char b[16];
          snprintf(b, sizeof b, "C%d", (m.pianoBase + semi) / 12 - 1);
          text(g, x + 6, y + h - lip - 30, b, 1, hex(0x8A8296));
        }
      } else {
        int lip = down ? 1 : 5;
        g.fillRoundRect(x, y, w, h, 4, mix(ebonyLip, c.acc, lit * 0.5f));
        g.fillRoundRect(x, y, w, h - lip, 4, mix(ebony, c.acc, lit * 0.9f));
        g.fillRect(x + 3, y + 2, 2, h - lip - 10, mix(mix(ebony, c.acc, lit * 0.9f), kWhite, 0.18f));
        int by = y + h - lip - 9;
        if (role == 2) g.fillCircle(x + w / 2, by, 4, kPink);
        else if (role == 1) g.fillCircle(x + w / 2, by, 2, hex(0x8F88A8));
      }
    }
}

// ---------------------------------------------------------------------------------------------- GUITAR
void drawGuitar(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  surface(c);
  // chords
  for (int i = 0; i < kNumChips; ++i) {
    Rect r = guitarChipRect(i);
    Col q = m.chordQual[i] == 1 ? kCyan : (m.chordQual[i] == 2 ? kPink : kYellow);
    bool sel = i == m.chordSel;
    Col fc = sel ? q : mix(c.p.surf, q, c.p.light ? 0.30f : 0.22f);
    cap(c, r.x + 2, r.y + 2, r.w - 4, r.h - 8, 8, fc, sel ? 3 : 0, 4);
    int oy = r.y + 2 + (sel ? 3 : 0);
    const char* lab = m.chordLabel[i];
    text(g, r.x + r.w / 2, oy + (r.h - 8) / 2 - 7, lab, textW(lab, 2) <= r.w - 8 ? 2 : 1, sel ? kDark : c.onSurf(q), 0);
  }
  // nut, dead-mute strip, sound hole
  g.fillRect(kGtrSplitX - 3, Y0, 4, PH, c.p.line);
  g.fillRect(kGtrSplitX + 1, Y0, kMuteX1 - kGtrSplitX - 1, PH, c.p.surf2);
  for (int y = Y0 + 12; y < Y1; y += 32) cross(g, (kGtrSplitX + kMuteX1) / 2, y + 0, 3, 1, c.p.line);
  g.fillCircle(246, Y0 + PH / 2, 62, c.p.line);
  g.fillCircle(246, Y0 + PH / 2, 58, c.p.surf);
  g.fillCircle(246, Y0 + PH / 2, 50, c.p.surf2);
  // strings (0 = low E on top): thick wound ones first; a plucked string swings and glows
  for (int s = 0; s < 6; ++s) {
    int y = (int)guitarStringY(s);
    int th = s < 2 ? 3 : (s < 4 ? 2 : 1);
    bool used = m.chordFret[s] >= 0;
    float lit = m.stringLit[s] * (1.f / 255.f);
    Col base = !used ? c.p.line : (s < 3 ? hex(0xC8A45A) : (c.p.light ? hex(0x8D93A8) : hex(0xC9CEDD)));
    Col sc = mix(base, c.p.light ? kOrange : kWhite, lit);
    float amp = lit * 6.f * fsin((float)(m.nowMs % 3600u) * (1.7f + s * 0.25f));
    const int n = 8, xa = kStringX0 - 6, xb = kStringX1;
    if (amp > -0.5f && amp < 0.5f) {
      g.fillRect(xa, y - th / 2, xb - xa, th, sc);
    } else {
      int px = xa, pyy = y;
      for (int k = 1; k <= n; ++k) {
        int x = xa + (xb - xa) * k / n;
        int yy = y + (int)lroundf(amp * fsin(180.f * k / n));
        for (int d = 0; d < th; ++d) g.drawLine(px, pyy - th / 2 + d, x, yy - th / 2 + d, sc);
        px = x; pyy = yy;
      }
    }
    char b[12];
    if (used) snprintf(b, sizeof b, "%d", m.chordFret[s]);
    else snprintf(b, sizeof b, "X");
    text(g, X1 - 10, y - 7, b, 2, used ? mix(c.p.dim, c.accText, lit) : c.p.line, 0);
  }
  if (m.strumDir) {
    int d = m.strumDir;
    g.fillTriangle(kMuteX1 + 6, Y0 + PH / 2 - 6 * d, kMuteX1 + 18, Y0 + PH / 2 - 6 * d, kMuteX1 + 12, Y0 + PH / 2 + 6 * d, c.p.line);
  }
}

// ---------------------------------------------------------------------------------------------- GRID
void drawGrid(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  if (m.gridRecPhase != 0) { drawKaos(c, true); return; }
  surface(c);
  static const Col tcol[5] = {kOrange, kPink, kYellow, kCyan, kLime};
  int tpx = playPx(m.tx), tpy = playPy(m.ty);
  // scene buttons (rows A..D)
  for (int s = 0; s < kGridCols; ++s) {
    Rect r = gridSceneRect(s);
    bool on = s == m.gridScene;
    bool held = m.touchDown && !m.fxArmed && inside(r, tpx, tpy);
    Col fc = on ? c.acc : c.p.btn;
    int pr = held ? 4 : 0;
    cap(c, r.x + 2, r.y + 2, r.w - 4, r.h - 8, 8, fc, pr, 4);
    char b[2] = {(char)('A' + s), 0};
    text(g, r.x + 16, r.y + 2 + pr + 14, b, 2, on ? kDark : c.p.ink, 0);
    chevron(g, r.x + 33, r.y + 2 + pr + 21, 1, 5, on ? kDark : c.p.dim);
  }
  for (int t = 0; t < kGridRows; ++t)
    for (int s = 0; s < kGridCols; ++s) {
      Rect r = gridCellRect(t, s);
      int st = m.cellState[t][s];
      bool held = m.touchDown && !m.fxArmed && inside(r, tpx, tpy);
      Col col = tcol[t];
      if (st == 0) {  // empty: a hollow; REC armed = "put one here"
        g.drawRoundRect(r.x + 3, r.y + 5, r.w - 6, r.h - 10, 8, c.p.line);
        if (m.gridRecArm && c.blink(500)) {
          g.fillRect(r.x + r.w / 2 - 6, r.y + r.h / 2 - 1, 13, 3, kRed);
          g.fillRect(r.x + r.w / 2 - 1, r.y + r.h / 2 - 6, 3, 13, kRed);
        }
        continue;
      }
      bool bright = st == 2 || (st == 3 && c.blink(250)) || (st == 4 && !c.blink(250));
      Col fc = bright ? col : mix(c.p.surf, col, c.p.light ? 0.32f : 0.26f);
      int pr = held ? 4 : (st == 2 && c.kick > 0.6f ? 1 : 0);
      cap(c, r.x + 2, r.y + 2, r.w - 4, r.h - 8, 8, fc, pr, 4);
      int oy = r.y + 2 + pr;
      Col ink = bright ? kDark : c.onSurf(col);
      trackIcon(c, t, r.x + r.w / 2, oy + 17, ink);
      if (st == 2) {  // playing: the bar runs along the bottom of the cap
        g.fillRect(r.x + 7, oy + r.h - 17, r.w - 14, 3, mix(col, kDark, 0.35f));
        g.fillRect(r.x + 7, oy + r.h - 17, (int)(clamp01(m.barPos) * (r.w - 14)), 3, kDark);
      }
      if (m.cellKind[t][s] == 2) g.fillCircle(r.x + r.w - 10, oy + 7, 2, bright ? kDark : kWhite);  // recorded by hand
      if (m.gridClearArm && c.blink(500)) cross(g, r.x + 11, oy + 9, 3, 2, kRed);
    }
}
}  // namespace

void drawSurface(Ctx& c) {
  switch (c.m.mode) {
    case Mode::PADS: drawPads(c); break;
    case Mode::SAMPLE: drawSample(c); break;
    case Mode::PIANO: drawPiano(c); break;
    case Mode::GUITAR: drawGuitar(c); break;
    case Mode::GRID: drawGrid(c); break;
    case Mode::KAOS:
    default: drawKaos(c, false); break;
  }
}

}  // namespace s3
}  // namespace cw
