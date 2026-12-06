// ChaosWatch UI - theme GAMEWATCH: reflective grey-green LCD handheld.
// Dark pre-drawn figures that never move - they only switch ON/OFF between
// fixed poses, with every unlit pose visible as a ghost. A little "bird
// band" lives here: PIPI birds on three note-wires (KAOS: column = pitch,
// wire = timbre), KNOCK the woodpecker drummer (PADS) and ECHO the parrot
// (SAMPLE / RECORDING). Printed pastel scenery sits behind the LCD layer.
//
// PERF: 18 ghost birds (~10 small prims each), 16 pad pictograms, thin
// lines; no big fills except the background.
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

const Col BG = hex(0xB3BFA6), BG_HI = hex(0xBECAB2), INK = hex(0x1B2620);
const Col GHOST = hex(0xA3AF97);   // unlit LCD segment
const Col FRAME = hex(0x6F7C6A);   // printed fine lines
const Col PAD_IDLE = hex(0x8B9981); // pad pictograms at rest: a touch darker than a ghost so pads stay findable
const Col P_SUN = hex(0xD8B25E), P_HILL = hex(0x97B487), P_POLE = hex(0x9A8466), P_SKY = hex(0xA9C4BE);

Col lcd(const Frame& f, float v) {  // LCD response: ghost -> ink
  if (v <= 0.02f) return GHOST;
  if (f.stepped) return v > 0.5f ? INK : mix(GHOST, INK, 0.45f);
  return mix(GHOST, INK, v);
}
SegFont lcdDigits(float w, float h, float th) {
  SegFont f; f.w = w; f.h = h; f.th = th; f.gap = w * 0.3f; f.slant = 0.08f; f.on = INK; f.ghost = GHOST;
  f.showGhost = true; f.seven = true;
  return f;
}
SegFont lcdAlpha(float w, float h, float th) {
  SegFont f; f.w = w; f.h = h; f.th = th; f.gap = w * 0.3f; f.on = INK; f.ghost = GHOST; f.ghostIn = hex(0xABB79E);
  f.showGhost = true;
  return f;
}

void bezel(const Frame& f, bool dimAll) {
  SectionScope secRing_(f.g, SEC_RING);
  Gfx& g = f.g; const UiModel& m = f.m;
  circ(g, CX, CY, 205, FRAME);
  circ(g, CX, CY, 204, FRAME);
  for (int i = 0; i < 4; ++i) {
    float c = ringDeg(i);
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    bool on = m.ringActive[i] && !dimAll && lab[0];
    if (on) {
      arcFill(g, CX, CY, 209, 231, c - 29, c + 29, INK);
      pixArc(g, 220, c, lab, 2.5f, BG_HI, i == 2);
    } else {
      arcFill(g, CX, CY, 209, 231, c - 29, c + 29, GHOST);
      arcFill(g, CX, CY, 211, 229, c - 28.4f, c + 28.4f, BG);
      pixArc(g, 220, c, lab, 2.5f, dimAll ? FRAME : INK, i == 2);
    }
  }
  uint16_t pat = (m.mode == Mode::PADS && m.selectedPad >= 0 && m.selectedPad < kNumPads) ? m.seq[m.selectedPad] : 0;
  for (int s = 0; s < 16; ++s) {
    float a = stepDeg(s);
    bool cur = m.playing && s == m.step && !dimAll;
    Col c = cur ? INK : GHOST;
    float r0 = (s % 4 == 0) ? 209 : 213;
    arcFill(g, CX, CY, r0, 230, a - 2.1f, a + 2.1f, c);
    if ((pat & (1u << s)) && !cur && !dimAll) arcFill(g, CX, CY, 222, 230, a - 2.1f, a + 2.1f, INK);
  }
}

float wireY(int row, float x) {
  float u = (x - CX) / 163.f;
  return 170.f + row * 62.f + 11.f * (1 - u * u);
}

// ---------------------------------------------------------------- KAOS
void scenery(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  // printed (non-LCD) pastel backdrop: hills, sun, poles
  ellipseFill(g, 120, 418, 150, 64, P_HILL);
  ellipseFill(g, 350, 426, 150, 60, hex(0x8DAB7F));
  // sun with two alternating LCD ray sets
  disc(g, 106, 112, 13, P_SUN);
  bool rayA = (m.step / 2) & 1;
  for (int k = 0; k < 8; ++k) {
    bool setA = (k & 1) == 0;
    Col c = (setA == rayA && m.playing) ? INK : GHOST;
    V2 a = polar(18, k * 45.f + 22.f, 106, 112), b = polar(25, k * 45.f + 22.f, 106, 112);
    wline(g, a.x, a.y, b.x, b.y, 3, c);
  }
  // cloud: two fixed positions, alternating every bar
  for (int k = 0; k < 2; ++k) {
    float x = 326 + k * 20.f, y = 122 - k * 8.f;
    Col c = (k == (m.bar & 1)) ? INK : GHOST;
    arcLine(g, x, y, 7, 180, 360, c, 2); arcLine(g, x + 10, y - 3, 8, 200, 380, c, 2);
    wline(g, x - 7, y, x + 18, y, 2, c);
  }
  // poles + wires (printed)
  for (int k = -1; k <= 1; k += 2) {
    float x = CX + k * 163.f;
    rectf(g, x - 3, 150, 6, 196, P_POLE);
    for (int r = 0; r < 3; ++r) rectf(g, x - 11, 166 + r * 62.f, 22, 5, P_POLE);
  }
  float vib = (f.stepped || !m.touchDown) ? 0 : fsin(f.sec * 2200.f) * 2.5f * f.level;
  for (int r = 0; r < 3; ++r) {
    float px = CX - 163, py = wireY(r, px);
    for (int i = 1; i <= 10; ++i) {
      float x = CX - 163 + 32.6f * i, y = wireY(r, x);
      float v0 = vib * fsin((i - 1) * 18.f * (r + 1)), v1 = vib * fsin(i * 18.f * (r + 1));
      wline(g, px, py + v0, x, y + v1, 2, INK);
      px = x; py = y;
    }
  }
}

void birds(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  enum { NC = 6, NR = 3 };
  float lit[NR][NC];
  memset(lit, 0, sizeof(lit));
  auto cellOf = [](float x, float y, int& c, int& r) {
    c = (int)floorf((x - (CX - 150)) / 50.f); r = (int)floorf((y - 118) / 68.f);
    if (c < 0) c = 0;
    if (c >= NC) c = NC - 1;
    if (r < 0) r = 0;
    if (r >= NR) r = NR - 1;
  };
  int tc = -1, tr = -1;
  // LCD lag: recently visited perches fade out (SMOOTH) / leave one half-tone step (STEPPED)
  for (int i = kTrailLen - 1; i >= 1; --i) {
    if (m.trailAge[i] == 255) continue;
    int c, r;
    cellOf(m.trailX[i] * layout::kW, m.trailY[i] * layout::kH, c, r);
    float life = 1.f - m.trailAge[i] / 255.f;
    float v = f.stepped ? (life > 0.6f ? 0.4f : 0.f) : life * 0.55f;
    if (v > lit[r][c]) lit[r][c] = v;
  }
  if (m.touchDown) { cellOf(m.tx * layout::kW, m.ty * layout::kH, tc, tr); lit[tr][tc] = 1; }
  if (m.fxActive) {  // FX: the whole flock on that wire flutters alternately
    int c, r;
    cellOf(m.fxX * layout::kW, m.fxY * layout::kH, c, r);
    for (int k = 0; k < NC; ++k) if (((k + f.tick / 2) & 1) == 0) lit[r][k] = 1;
  }
  bool wingUp = (m.step & 1) == 0;
  for (int r = 0; r < NR; ++r)
    for (int c = 0; c < NC; ++c) {
      float x = CX - 125 + c * 50.f;
      float y = wireY(r, x) - 1;
      bool me = (c == tc && r == tr);
      float v = lit[r][c];
      Pen p(g, x, y, 1.5f, lcd(f, v), BG);
      if (c >= NC / 2) p.kx = -1;  // right half faces inwards
      if (me) {
        drawPipi(p, (uint8_t)(PART_BODY | (wingUp ? PART_A : PART_B) | (m.note >= 0 ? PART_C | PART_D : 0)));
      } else if (v > 0.02f) {
        drawPipi(p, PART_BODY | PART_B);
        Pen gp(g, x, y, 1.5f, GHOST, BG); gp.kx = p.kx;
        drawPipi(gp, PART_A);
      } else {
        drawPipi(p, PART_BODY | PART_A);
      }
    }
}

void kaosHud(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char buf[16];
  fmtInt((m.program % 100) + 1, 2, true, buf);
  SegFont d = lcdDigits(14, 26, 3.4f);
  SegFont a = lcdAlpha(14, 24, 2.4f);
  char name[9];
  bool fx = m.fxActive;
  snprintf(name, sizeof(name), "%-7.7s", fx ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : ""));
  if (fx && !f.blink(250)) a.on = GHOST;
  float wd = segWidth(d, buf), wa = segWidth(a, name);
  float x = CX - (wd + 10 + wa) * 0.5f;
  segText(g, x, 50, buf, d);
  segText(g, x + wd + 10, 52, name, a);
  // BPM + beat heart
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  SegFont b = lcdDigits(12, 22, 3);
  segText(g, CX - 32, 88, buf, b, 1);
  pixText(g, CX - 26, 96, "BPM", 2, INK);
  Pen np(g, CX + 24, 100, 1.5f, f.kick > 0.4f ? INK : GHOST, BG);
  drawNote(np);
  char nn[8];
  noteName(m.note, nn);
  pixText(g, CX + 36, 92, nn, 2.5f, m.note >= 0 ? INK : GHOST);
  drawBattery(g, CX - 12, 32, 24, 11, m.batteryPct, m.charging, INK, INK, BG);

  // bottom: a twig nest with one egg per loop layer
  float nx = CX, ny = 398;
  for (int i = 0; i < 4; ++i) {
    Col c = i < m.loopLayers ? ((m.loopRec && i == m.loopLayers - 1 && !f.blink(500)) ? GHOST : INK) : GHOST;
    ellipseFill(g, nx - 24 + i * 16, ny - 12, 6, 8, c);
  }
  Col nc = m.loopPlay ? INK : FRAME;
  for (int i = 0; i < 9; ++i) {  // twigs
    float tx = nx - 36 + i * 9.f;
    wline(g, tx - 4, ny - 6, tx + 5, ny + 4, 2, nc); wline(g, tx + 5, ny - 6, tx - 4, ny + 4, 2, nc);
  }
  wline(g, nx - 42, ny - 7, nx + 42, ny - 7, 3, nc);
  char ks[24];
  snprintf(ks, sizeof(ks), "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  pixText(g, CX, 344, ks, 2, INK, 0);
  if (m.tiltOn) pixText(g, CX + 96, 120, m.tiltX < -0.3f ? "<" : (m.tiltX > 0.3f ? ">" : "="), 2, INK, 0);  // tilt flag
  // reeds = level meter (5 per side, fixed heights)
  int n = (int)(f.level * 5 + 0.5f);
  for (int i = 0; i < 5; ++i) {
    Col c = i < n ? INK : GHOST;
    float h = 10 + i * 5.f;
    rectf(g, CX - 64 - i * 11, 400 - h, 5, h, c);
    rectf(g, CX + 59 + i * 11, 400 - h, 5, h, c);
  }
}

void cursor(const Frame& f) {
  if (!f.m.touchDown && !f.m.fxActive) return;
  Gfx& g = f.g;
  float x = f.tx, y = f.ty;
  // thin crosshair "printed pointer" - the only freely moving element
  float r = 20;
  for (int k = 0; k < 4; ++k) {
    V2 a = polar(r, k * 90.f + 45, x, y), b = polar(r + 8, k * 90.f + 45, x, y);
    wline(g, a.x, a.y, b.x, b.y, 3, INK);
  }
}

// ---------------------------------------------------------------- PADS
void padIcon(const Pen& p, int kind, bool hit) {
  switch (kind & 7) {
    case 0: p.ell(0, 0, 7, 7); p.hole(0, 0, 4.6f, 4.6f); p.dot(0, 0, 1.6f); p.line(-5, 6, -7, 9, 1); p.line(5, 6, 7, 9, 1); break;       // kick
    case 1: p.box(-7, -1, 14, 6); p.cut(-7, 1, 7, 1, 0.7f); p.line(-7, -9, 2, -2, 1); p.line(7, -9, -2, -2, 1); break;                       // snare
    case 2: p.ell(0, -2, 8, 1.7f); p.ell(0, 1.4f, 8, 1.7f); p.line(0, 2, 0, 9, 1); p.line(-4, 9, 4, 9, 1); break;                             // hi-hat
    case 3: for (int k = 0; k < 8; ++k) p.line(3 * fcos(k * 45.f), 3 * fsin(k * 45.f), 8 * fcos(k * 45.f), 8 * fsin(k * 45.f), 1.3f); break;  // clap burst
    case 4: p.box(-6, -4, 12, 9); p.cut(-6, -1.5f, 6, -1.5f, 0.7f); p.line(-5, 5, -7, 9, 1); p.line(5, 5, 7, 9, 1); break;                   // tom
    case 5: p.line(-8, -3, 8, -6, 1.8f); p.line(0, -4.5f, 0, 9, 1); p.line(-4, 9, 4, 9, 1); break;                                           // crash
    case 6: p.ell(0, 0, 4, 6.5f); p.arc(0, 0, 8, -40, 40, 0.9f); p.arc(0, 0, 8, 140, 220, 0.9f); break;                                       // shaker
    default: p.tri(-3, -6, 3, -6, -7, 5); p.tri(3, -6, 7, 5, -7, 5); p.dot(0, 7.5f, 1.4f); break;                                             // bell
  }
  if (hit) { p.line(-10, -8, -12, -11, 1); p.line(10, -8, 12, -11, 1); p.line(0, -10.5f, 0, -13.5f, 1); }
}

void pads(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  circ(g, CX, CY, layout::kPadMidR, FRAME);
  circ(g, CX, CY, layout::kPadHubR, FRAME);
  circ(g, CX, CY, layout::kPadHubR - 1, FRAME);
  for (int k = 0; k < 8; ++k) {
    V2 a = polar(layout::kPadMidR, -90.f + k * 45.f), b = polar(203, -90.f + k * 45.f);
    wline(g, a.x, a.y, b.x, b.y, 1, FRAME);
    a = polar(layout::kPadHubR, -112.5f + k * 45.f); b = polar(layout::kPadMidR, -112.5f + k * 45.f);
    wline(g, a.x, a.y, b.x, b.y, 1, FRAME);
  }
  char num[4];
  for (int p = 0; p < kNumPads; ++p) {
    PadGeo q = padGeo(p);
    float fl = f.flash(p);
    V2 o = polar(q.rmid + (p < 8 ? 2 : 0), q.amid);
    Pen pen(g, o.x, o.y, p < 8 ? 2.2f : 1.6f, fl > 0.02f ? lcd(f, fl) : PAD_IDLE, BG);
    padIcon(pen, p, fl > 0.5f);
    // corner number (printed) + sequence pip (LCD)
    V2 n = polar(q.r1 - 11, q.a0 + (p < 8 ? 5.5f : 10.f));
    fmtInt(p + 1, 1, false, num);
    pixText(g, n.x, n.y - 5, num, 1.5f, FRAME, 0);
    if (m.seq[p]) {
      V2 s = polar(q.r1 - 10, q.a1 - (p < 8 ? 4.5f : 8.f));
      bool trig = m.playing && (m.seq[p] & (1u << (m.step & 15)));
      rectf(g, s.x - 3, s.y - 3, 7, 7, trig ? INK : mix(BG, INK, 0.45f));
    }
    if (p == m.selectedPad) {
      arcLine(g, CX, CY, q.r1 - 1, q.a0 + 1, q.a1 - 1, INK, 3);
      arcLine(g, CX, CY, q.r0 + 1, q.a0 + 1, q.a1 - 1, INK, 3);
    }
  }
  // hub: KNOCK the woodpecker
  float mx = 0;
  for (int p = 0; p < kNumPads; ++p) mx = fmaxf(mx, f.flash(p));
  bool peck = mx > 0.5f;
  Pen gp(g, CX - 4, 226, 2.3f, GHOST, BG);
  drawKnock(gp, peck ? PART_A : PART_B);
  Pen kp(g, CX - 4, 226, 2.3f, INK, BG);
  drawKnock(kp, (uint8_t)(PART_BODY | (peck ? PART_B : PART_A)));
  pixText(g, CX, 174, m.kitName && m.kitName[0] ? m.kitName : "KIT", 2, INK, 0);
  char buf[12];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  pixText(g, CX, 270, buf, 2, INK, 0);
}

// --------------------------------------------------------------- SAMPLE
void sample(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  // printed backdrop: a branch for ECHO, a hill
  ellipseFill(g, 233, 440, 190, 70, P_HILL);
  rectf(g, 60, 247, 120, 6, P_POLE);
  wline(g, 78, 250, 62, 300, 6, P_POLE);
  // header
  char buf[16];
  fmtInt((m.program % 100) + 1, 2, true, buf);
  SegFont d = lcdDigits(14, 26, 3.4f);
  SegFont a = lcdAlpha(14, 24, 2.4f);
  char name[9];
  snprintf(name, sizeof(name), "%-7.7s", m.fxActive ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : ""));
  float wd = segWidth(d, buf), wa = segWidth(a, name);
  float x = CX - (wd + 10 + wa) * 0.5f;
  segText(g, x, 50, buf, d);
  segText(g, x + wd + 10, 52, name, a);
  int tenths = (int)(m.sampleSeconds * 10 + 0.5f);
  snprintf(buf, sizeof(buf), "%d.%d", (tenths / 10) % 10, tenths % 10);
  SegFont b = lcdDigits(12, 22, 3);
  if (!m.hasSample) b.on = GHOST;
  segText(g, CX - 6, 88, buf, b, 1);
  pixText(g, CX, 96, "SEC", 2, INK);
  char nn[8];
  noteName(m.note, nn);
  pixText(g, CX + 46, 92, nn, 2.5f, m.note >= 0 ? INK : GHOST);

  // ECHO on the branch: beak shut / open, sound marks when a note sounds
  bool sing = m.note >= 0 && m.hasSample;
  bool open = sing && ((m.step & 1) == 0 || !m.playing);
  Pen gp(g, 118, 246, 3.0f, GHOST, BG);
  drawEcho(gp, (uint8_t)(open ? (int)PART_A : (int)(PART_B | PART_C)));
  if (open) drawEcho(gp, PART_C);
  Pen ep(g, 118, 246, 3.0f, INK, BG);
  drawEcho(ep, (uint8_t)(PART_BODY | (open ? PART_B : PART_A) | (sing && open ? PART_C : 0)));

  // waveform: 22 columns x 4 fixed segments above/below the axis
  enum { NC = 22, NR = 4 };
  const float x0 = 186, pitch = 9.6f, yc = 214;
  int ph = m.playhead >= 0 ? (int)(m.playhead * NC) : -1;
  int tcol = m.touchDown ? (int)((m.tx * layout::kW - 30) / 406.f * NC) : -1;
  for (int c = 0; c < NC; ++c) {
    int i0 = c * kWaveOverview / NC, i1 = (c + 1) * kWaveOverview / NC, pk = 0;
    for (int i = i0; i < i1; ++i) { int v = m.wave[i] < 0 ? -m.wave[i] : m.wave[i]; if (v > pk) pk = v; }
    int lit = m.hasSample ? (pk * NR + 90) / 127 : 0;
    if (m.hasSample && lit < 1) lit = 1;
    float bx = x0 + c * pitch;
    for (int r = 0; r < NR; ++r) {
      if (bx + 6 - CX > sqrtf(196.f * 196.f - (r + 1) * 13.f * (r + 1) * 13.f) - 18) continue;
      Col col = r < lit ? INK : GHOST;
      rectf(g, bx, yc - 4 - (r + 1) * 13.f + 2, 6, 11, col);
      rectf(g, bx, yc + 4 + r * 13.f, 6, 11, col);
    }
    // playhead arrows (one fixed arrow per column)
    Col ac = c == ph ? INK : GHOST;
    g.fillTriangle((int)bx, (int)yc + 64, (int)bx + 6, (int)yc + 64, (int)bx + 3, (int)yc + 58, ac);
    if (c == tcol) rectf(g, bx, yc - 2, 6, 5, INK);
    else rectf(g, bx + 2, yc - 1, 2, 2, FRAME);
  }
  if (!m.hasSample) {
    pixText(g, 290, 300, "NO SAMPLE", 2.5f, f.blink(1000) ? INK : GHOST, 0);
    pixText(g, CX, 396, "HOLD BLUE KEY", 2, INK, 0);
  } else {
    char ks[24];
    snprintf(ks, sizeof(ks), "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
    pixText(g, CX, 396, ks, 2, INK, 0);
  }
  // cassette with 3 fixed spoke poses
  int pose = m.touchDown ? (f.tick % 3) : 0;
  Pen cp(g, CX + 4, 348, 2.3f, m.hasSample ? INK : GHOST, BG);
  drawCassette(cp, pose * 40.f);
  drawBattery(g, CX - 12, 32, 24, 11, m.batteryPct, m.charging, INK, INK, BG);
  pixText(g, CX - 62, 340, m.loopPlay ? "LOOP" : "", 2, INK, 1);
  pixText(g, CX + 62, 340, m.holdOn ? "HOLD" : (m.arpOn ? "ARP" : ""), 2, INK);
}

// ---------------------------------------------------------------- overlays
void recording(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  ellipseFill(g, 233, 440, 190, 70, P_HILL);
  rectf(g, 70, 291, 110, 6, P_POLE);
  bool bl = f.blink(500);
  SegFont a = lcdAlpha(24, 38, 4.4f);
  a.on = bl ? INK : GHOST;
  segText(g, CX + 12, 56, "REC", a, 0);
  disc(g, CX - 54, 75, 9, bl ? INK : GHOST);
  // ECHO listens (head tilts = beak open/shut by level), mic on the right
  float lv = clamp01(m.recLevel);
  bool open = lv > 0.5f;
  Pen gp(g, 124, 290, 3.3f, GHOST, BG);
  drawEcho(gp, open ? PART_A : PART_B);
  Pen ep(g, 124, 290, 3.3f, INK, BG);
  drawEcho(ep, (uint8_t)(PART_BODY | (open ? PART_B : PART_A)));
  Pen mp(g, 330, 238, 4.2f, INK, BG);
  drawMic(mp);
  // sound waves between mic and parrot: 5 fixed arcs lit by level
  int n = (int)(f.q(lv, 5) * 5 + 0.5f);
  for (int k = 0; k < 5; ++k) arcLine(g, 330, 222, 44 + k * 15.f, 150, 210, k < n ? INK : GHOST, 4);
  // progress: seeds along the ground, 16 fixed positions
  int lit = (int)(clamp01(m.recProgress) * 16 + 0.5f);
  for (int i = 0; i < 16; ++i) {
    V2 q = polar(176, 158.f - i * (136.f / 15));
    ellipseFill(g, q.x, q.y, 5, 7, i < lit ? INK : GHOST);
  }
  float secs = m.sampleSeconds > 0 ? m.sampleSeconds : m.recProgress * 6.f;
  int tenths = (int)(secs * 10);
  char buf[12];
  snprintf(buf, sizeof(buf), "%d.%d", (tenths / 10) % 10, tenths % 10);
  SegFont d = lcdDigits(20, 36, 4.6f);
  segText(g, CX + 6, 326, buf, d, 0);
  pixText(g, CX + 46, 348, "S", 2, INK);
  pixText(g, CX, 108, "SPK MUTED", 2, INK, 0);
}

void menu(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  int rows = layout::menuVisibleRows(m), first = layout::menuFirstVisible(m), top = layout::menuTopY(m);
  pixText(g, CX, top - 36, "SETUP", 3, INK, 0);
  rectf(g, CX - 60, top - 10, 120, 2, FRAME);
  for (int r = 0; r < rows; ++r) {
    int idx = first + r;
    bool sel = idx == m.menuSel;
    float y = (float)(top + r * layout::kMenuRowH), yc = y + layout::kMenuRowH * 0.5f;
    float half = sqrtf(fmaxf(0.f, 198.f * 198.f - (fabsf(yc - CY) + 20) * (fabsf(yc - CY) + 20))) - 4;
    const char* lab = m.menu[idx].label ? m.menu[idx].label : "";
    const char* val = m.menu[idx].value ? m.menu[idx].value : "";
    // a PIPI perches at every row (ghost), the lit one is the cursor
    Pen bp(g, CX - half + 22, yc + 13, 1.25f, sel ? INK : GHOST, BG);
    drawPipi(bp, (uint8_t)(PART_BODY | ((sel && ((f.tick / 2) & 1)) ? (int)PART_A : (int)PART_B) | (sel ? (int)PART_C : 0)));
    if (sel) {
      g.fillRoundRect((int)(CX - half + 46), (int)y + 9, (int)(half * 2 - 52), layout::kMenuRowH - 18, 6, INK);
      pixText(g, CX - half + 56, yc - 9, lab, 2.5f, BG_HI);
      pixText(g, CX + half - 16, yc - 9, val, 2.5f, BG_HI, 1);
    } else {
      pixText(g, CX - half + 56, yc - 9, lab, 2.5f, INK);
      SegFont a = lcdAlpha(12, 22, 2.2f);
      a.showGhost = false;
      segText(g, CX + half - 16, yc - 11, val, a, 1);
      rectf(g, CX - half + 46, y + layout::kMenuRowH - 1, half * 2 - 52, 1, FRAME);
    }
  }
  for (int i = 0; i < m.menuCount && i < kMaxMenuItems; ++i) {
    float x = CX - (m.menuCount - 1) * 7.f + i * 14.f;
    ellipseFill(g, x, top + rows * layout::kMenuRowH + 18.f, 4, 5, i == m.menuSel ? INK : GHOST);
  }
}

void toast(const Frame& f) {
  if (f.toast < 0) return;
  Gfx& g = f.g;
  // LCD flag: appears in 2 blink steps, like a score bonus
  bool vis = f.toast < 0.9f && !(f.toast > 0.04f && f.toast < 0.09f);
  if (!vis) return;
  SegFont a = lcdAlpha(20, 34, 3.6f);
  float tw = segWidth(a, f.m.toast);
  float w = tw + 40, h = 66, x = CX - w * 0.5f, y = CY - h * 0.5f;
  g.fillRoundRect((int)x - 4, (int)y - 4, (int)w + 8, (int)h + 8, 12, INK);
  g.fillRoundRect((int)x, (int)y, (int)w, (int)h, 8, BG_HI);
  a.ghost = hex(0xAEBAA2); a.ghostIn = hex(0xB6C2AA);
  segText(g, CX, y + 16, f.m.toast, a, 0);
}

}  // namespace

static const PlayPal kPlayPal = {BG, GHOST, FRAME, hex(0x7C8A72), INK, INK, BG_HI, hex(0x4A5A46), {INK, hex(0x33442F), hex(0x4A5B44), hex(0x28362A), hex(0x3E4F3A)}, true};

void renderGameWatch(const Frame& f) {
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
    if (m.mode == Mode::PADS) {
      pads(f);
    } else if (m.mode == Mode::KAOS) {
      scenery(f);
      birds(f);
      kaosHud(f);
      cursor(f);
    } else {
      sample(f);
      cursor(f);
    }
    // mask printed scenery that spilled under the bezel, then draw the bezel
    arcFill(g, CX, CY, 205, 236, 0, 360, BG);
    bezel(f, false);
  }
  toast(f);
}

}  // namespace ui
}  // namespace cw
