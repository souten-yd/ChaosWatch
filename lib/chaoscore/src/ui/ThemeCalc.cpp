// ChaosWatch UI - theme CALC: "desktop calculator".
// Warm cream body, black VFD digit window, grey + orange keycaps with
// shadows, red step LEDs, a perforated speaker-grille XY field whose dots
// bulge towards the finger, and a paper tape that prints the groove
// (its cut end is ROLLO, the tape mascot).
//
// PERF: full-screen cream fill + ~230 tiny dots + ~40 arc strips. The only
// mid-size circle is the PADS hub window (r = 62). Note: a bright body costs
// AMOLED power - this is the "desk lamp" theme.
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

const Col BODY = hex(0xE8DFC8), BODY_HI = hex(0xF8F3E6), BODY_LO = hex(0xCDC2A7), BODY_SH = hex(0xAEA286);
const Col INK = hex(0x3A352C), INK2 = hex(0x8A8068);
const Col WIN = hex(0x0B0E0C), WIN_FR = hex(0x35322C);
const Col VFD = hex(0x58FFD0), VFD_DIM = hex(0x1E6B58), VFD_GH = hex(0x0F2B25), AMB = hex(0xFFB22E);
const Col KEY_D = hex(0x55514A), KEY_DS = hex(0x2E2B27), KEY_L = hex(0xB4AE9E), KEY_LS = hex(0x7C7667);
const Col ORG = hex(0xF2711C), ORG_S = hex(0x9C4208), ORG_HI = hex(0xFF9A4A);
const Col LED_ON = hex(0xFF3A22), LED_OFF = hex(0x7A3A2E), PAPER = hex(0xFDFBF3), PAPER_SH = hex(0xD8D2C0);

SegFont vfdDigits(float w, float h, float th, Col on) {
  SegFont f; f.w = w; f.h = h; f.th = th; f.gap = w * 0.32f; f.slant = 0.08f; f.on = on; f.ghost = VFD_GH;
  f.showGhost = true; f.seven = true;
  return f;
}

void window(Gfx& g, float x, float y, float w, float h) {
  // PERF: lips are thin strips, not stacked full-size round rects (saves ~2 layers of overdraw)
  g.fillRect((int)x + 8, (int)y - 6, (int)w - 16, 3, BODY_SH);       // upper shadow lip
  g.fillRect((int)x + 8, (int)(y + h) + 3, (int)w - 16, 3, BODY_HI);  // lower highlight lip
  g.fillRoundRect((int)x - 4, (int)y - 4, (int)w + 8, (int)h + 8, 13, WIN_FR);
  g.fillRoundRect((int)x, (int)y, (int)w, (int)h, 9, WIN);
}

// ------------------------------------------------------------------ bezel
void bezel(const Frame& f, bool dimAll) {
  SectionScope secRing_(f.g, SEC_RING);
  Gfx& g = f.g; const UiModel& m = f.m;
  for (int i = 0; i < 4; ++i) {
    float c = ringDeg(i);
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    bool on = m.ringActive[i] && !dimAll && lab[0];
    arcFill(g, CX, CY, 205, 234, c - 30.5f, c + 30.5f, BODY_SH);            // key well
    Col top = on ? ORG : KEY_D, skirt = on ? ORG_S : KEY_DS, hi = on ? ORG_HI : hex(0x6E6A62);
    arcFill(g, CX, CY, 207, 233, c - 29.5f, c + 29.5f, skirt);
    float r0 = on ? 209 : 207, r1 = on ? 231 : 229;                          // latched keys sit lower
    arcFill(g, CX, CY, r0, r1, c - 28.8f, c + 28.8f, top);
    arcFill(g, CX, CY, r0, r0 + 2, c - 28.8f, c + 28.8f, hi);
    pixArc(g, (r0 + r1) * 0.5f + 0.5f, c, lab, 2.5f, on ? hex(0xFFFFFF) : BODY, i == 2);
  }
  uint16_t pat = (m.mode == Mode::PADS && m.selectedPad >= 0 && m.selectedPad < kNumPads) ? m.seq[m.selectedPad] : 0;
  for (int s = 0; s < 16; ++s) {
    V2 p = polar(219, stepDeg(s));
    bool cur = m.playing && s == m.step && !dimAll;
    bool big = (s % 4) == 0;
    disc(g, p.x, p.y, big ? 7 : 6, BODY_SH);
    Col c = cur ? LED_ON : ((pat & (1u << s)) && !dimAll ? hex(0xC8452C) : LED_OFF);
    disc(g, p.x, p.y, big ? 5 : 4, c);
    if (cur) disc(g, p.x - 1, p.y - 1, 2, hex(0xFFD8C0));
  }
}

// --------------------------------------------------------------- top window
void topWindow(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float x = 123, y = 58, w = 220, h = 70;
  window(g, x, y, w, h);
  char buf[16];
  fmtInt((m.program % 100) + 1, 2, true, buf);
  SegFont d = vfdDigits(11, 21, 2.6f, AMB);
  segText(g, x + 10, y + 8, buf, d);
  const char* name = m.fxActive ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : "");
  if (m.fxActive) {  // inverted block
    float tw = pixWidth(name, 3) + 10;
    rectf(g, x + 44, y + 6, tw, 25, f.blink(250) ? AMB : VFD);
    pixText(g, x + 49, y + 8, name, 3, WIN);
  } else {
    pixText(g, x + 46, y + 8, name, 3, VFD);
  }
  rectf(g, x + 8, y + 35, w - 16, 1, VFD_GH);
  // row 2: BPM | note
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  SegFont b = vfdDigits(13, 25, 3, VFD);
  segText(g, x + 10, y + 40, buf, b);
  pixText(g, x + 64, y + 51, "BPM", 2, f.kick > 0.4f ? VFD : VFD_DIM);
  char nn[8];
  noteName(m.note, nn);
  pixText(g, x + w - 10, y + 42, nn, 3, m.note >= 0 ? AMB : VFD_DIM, 1);
  // tiny mode annunciator
  pixText(g, x + 118, y + 51, m.mode == Mode::SAMPLE ? "SMP" : "SYN", 2, VFD_DIM);
}

void bodyLabels(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char ks[24];
  snprintf(ks, sizeof(ks), "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  pixText(g, CX - 106, 140, ks, 2, INK);
  const char* flag = m.loopRec ? "REC" : (m.loopPlay ? "LOOP" : "");
  pixText(g, CX + 106, 140, flag, 2, m.loopRec ? LED_ON : INK, 1);
  for (int i = 0; i < 4 && flag[0]; ++i) {  // loop layers as printed squares
    Col c = i < m.loopLayers ? ORG : BODY_LO;
    rectf(g, CX + 18 + i * 9, 143, 6, 8, c);
  }
}

// ------------------------------------------------------- speaker-grille XY
bool inTape(float x, float y) { return y > 334 && fabsf(x - CX) < 66; }

void grille(const Frame& f, float yTop, float yBot, bool tapeHole) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float px = 19.f, py = 16.5f;
  int row = 0;
  for (float y = yTop; y <= yBot; y += py, ++row) {
    float off = (row & 1) ? px * 0.5f : 0;
    for (float x = CX - 10 * px + off; x <= CX + 10 * px; x += px) {
      float dx = x - CX, dy = y - CY;
      float d2 = dx * dx + dy * dy;
      if (d2 > 192.f * 192.f) continue;
      if (tapeHole && inTape(x, y)) continue;
      float r = 2.f;
      Col c = BODY_SH;
      if (m.playing) {
        float d = sqrtf(d2);
        if (fabsf(d - f.beat * 215.f) < 15.f) r += 2.2f * (1 - f.beat);
      }
      if (m.touchDown || m.fxActive) {
        float ddx = x - f.tx, ddy = y - f.ty;
        float s = 1.f - sqrtf(ddx * ddx + ddy * ddy) / 86.f;
        if (s > 0) { s *= s; r += 5.5f * s; c = mix(BODY_SH, m.fxActive ? LED_ON : INK, s); }
      }
      if (f.stepped) r = r < 3.f ? 2.f : (r < 5.f ? 4.f : 6.f);
      if (r < 2.6f) g.fillRect((int)x - 1, (int)y - 1, 3, 3, c);
      else disc(g, x, y, r, c);
    }
  }
}

void xyCursor(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  for (int i = kTrailLen - 1; i >= 1; --i) {
    float x, y, life;
    if (!f.trail(i, x, y, life)) continue;
    float r = 2 + 7 * life;
    if (f.stepped) g.fillRect((int)(x - r), (int)(y - r), (int)(2 * r), (int)(2 * r), mix(BODY, ORG, life));
    else disc(g, x, y, r, mix(BODY, ORG, 0.25f + 0.75f * life));
  }
  if (!m.touchDown && !m.fxActive) return;
  float x = f.tx, y = f.ty;
  float r = f.stepped ? 18 : 17 + 3 * f.kick;
  Col c = m.fxActive ? LED_ON : ORG;
  disc(g, x + 4, y + 5, r, BODY_SH);  // drop shadow
  disc(g, x, y, r, c);
  disc(g, x, y, r - 6, BODY_HI);
  disc(g, x, y, 4, c);
}

// ----------------------------------------------------------- paper tape
// Prints one row per 16th step. KAOS/SAMPLE: beat bars + a wiggly trace.
// The cut end carries ROLLO's face.
void tape(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float tw = 104, x0 = CX - tw * 0.5f, yS = 336;
  float len = 82;
  g.fillRoundRect((int)(CX - 64), (int)yS - 5, 128, 11, 5, KEY_DS);  // printer slot
  rectf(g, x0 + 4, yS + 3, tw, len, BODY_SH);                         // shadow
  rectf(g, x0, yS + 1, tw, len, PAPER);
  float phase = (m.playing && !f.stepped) ? fract(m.beatPhase * 4.f) : 0;
  const float rp = 8.f;
  for (int k = 0; k < 7; ++k) {
    float y = yS + 4 + (k + phase) * rp;
    if (y > yS + 40) break;
    int s = (m.step - k) & 15;
    int bar = (m.bar - ((m.step - k) < 0 ? 1 : 0)) & 3;
    if ((s & 3) == 0) { rectf(g, x0 + 8, y, 14, 2, LED_ON); rectf(g, x0 + tw - 22, y, 14, 2, LED_ON); }
    float wob = fsin((float)(s * 47 + bar * 113)) * 0.6f + fsin((float)(s * 101 + 40)) * 0.4f;
    rectf(g, CX + wob * 22 - 3, y - 1, 7, 4, INK);
    rectf(g, x0 + 2, y, 3, 2, PAPER_SH); rectf(g, x0 + tw - 5, y, 3, 2, PAPER_SH);
  }
  // ROLLO: face on the tape end, zig-zag cut
  float bob = f.stepped ? (f.kick > 0.5f ? -2.f : 0.f) : -3.f * f.kick;
  float fy = yS + len - 22 + bob;
  bool blink = (f.t % 2600u) < 140u;
  if (blink) { rectf(g, CX - 20, fy, 10, 3, INK); rectf(g, CX + 10, fy, 10, 3, INK); }
  else { disc(g, CX - 15, fy, 4, INK); disc(g, CX + 15, fy, 4, INK); disc(g, CX - 14, fy - 1, 1, PAPER); disc(g, CX + 16, fy - 1, 1, PAPER); }
  if (m.note >= 0) ellipseFill(g, CX, fy + 8, 5, 4, INK);
  else { rectf(g, CX - 6, fy + 7, 12, 3, INK); rectf(g, CX - 8, fy + 5, 3, 3, INK); rectf(g, CX + 5, fy + 5, 3, 3, INK); }
  disc(g, CX - 28, fy + 7, 3, hex(0xF6A58A)); disc(g, CX + 28, fy + 7, 3, hex(0xF6A58A));  // cheeks
  for (int i = 0; i < 8; ++i) {
    float zx = x0 + i * 13;
    g.fillTriangle((int)zx, (int)(yS + len + 2), (int)(zx + 13), (int)(yS + len + 2), (int)(zx + 6), (int)(yS + len - 5), BODY);
  }
}

void sideBlocks(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  drawBattery(g, 112, 352, 26, 13, m.batteryPct, m.charging, INK, m.batteryPct < 20 ? LED_ON : INK2, BODY);
  char b[8];
  fmtInt(m.batteryPct, 1, false, b);
  pixText(g, 126, 372, b, 2, INK, 0);
  // level LEDs
  int lit = (int)(f.level * 5 + 0.5f);
  for (int i = 0; i < 5; ++i) {
    disc(g, 318 + i * 11, 359, 4, i < lit ? (i > 3 ? LED_ON : ORG) : BODY_LO);
  }
  pixText(g, 340, 372, "LEVEL", 2, INK, 0);
  if (m.tiltOn) {  // spirit-level bubble printed on the body
    g.fillRoundRect(110, 322, 34, 14, 7, BODY_SH);
    disc(g, 127 + m.tiltX * 9.f, 329, 5, ORG);
    g.fillRect(127, 322, 1, 14, INK2);
  }
}

// ------------------------------------------------------------------ PADS
void pads(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char num[4];
  for (int p = 0; p < kNumPads; ++p) {
    PadGeo q = padGeo(p);
    float fl = f.flash(p);
    bool orange = (p == 0 || p == 4), light = p >= 8;
    Col top = orange ? ORG : (light ? KEY_L : KEY_D);
    Col skirt = orange ? ORG_S : (light ? KEY_LS : KEY_DS);
    Col leg = light ? INK : BODY_HI;
    bool down = fl > 0.5f;
    arcFill(g, CX, CY, q.r0, q.r1, q.a0, q.a1, skirt);
    // key top: travels 3 px towards the lower-right "desk" when pressed
    float in0 = down ? 4.f : 1.f, in1 = down ? 2.f : 5.f;
    float da = 1.6f * 100.f / q.rmid;
    Col tc = fl > 0.02f ? mix(top, hex(0xFFFFFF), 0.45f * fl) : top;
    arcFill(g, CX, CY, q.r0 + in0, q.r1 - in1, q.a0 + da * 0.4f, q.a1 - da * 0.4f, tc);
    V2 o = polar(q.rmid + (down ? 1.5f : -1.5f), q.amid);
    fmtInt(p + 1, 1, false, num);
    pixText(g, o.x, o.y - 8, num, 2.5f, leg, 0);
    // per-key LED at the outer rim
    V2 l = polar(q.r1 - (down ? 8.f : 11.f), q.a0 + da + 3.f * 100.f / q.rmid);
    disc(g, l.x, l.y, 3, fl > 0.15f ? LED_ON : (m.seq[p] ? hex(0xB8482E) : skirt));
    if (p == m.selectedPad) {
      arcLine(g, CX, CY, q.r1 + 1, q.a0 - 0.5f, q.a1 + 0.5f, ORG, 3);
      arcLine(g, CX, CY, q.r0 - 1, q.a0 - 0.5f, q.a1 + 0.5f, ORG, 3);
    }
  }
  // hub: round VFD window
  disc(g, CX, CY, 66, BODY_SH);
  disc(g, CX, CY, 64, WIN_FR);
  disc(g, CX, CY, 60, WIN);
  pixText(g, CX, 183, m.kitName && m.kitName[0] ? m.kitName : "KIT", 2, AMB, 0);
  float lf = 0, rf = 0, cf = 0;
  for (int p = 0; p < kNumPads; ++p) {
    float fl = f.flash(p);
    if (p % 4 == 3) cf = fmaxf(cf, fl); else if (p & 1) rf = fmaxf(rf, fl); else lf = fmaxf(lf, fl);
  }
  int pose = cf > 0.45f ? 3 : (lf > 0.45f && lf >= rf ? 1 : (rf > 0.45f ? 2 : 0));
  Pen gp(g, CX - 4, 231, 1.75f, VFD_GH, WIN);
  drawTonk(gp, PART_A | PART_B | PART_C | PART_D | PART_E);
  Pen pn(g, CX - 4, 231, 1.75f, VFD, WIN);
  drawTonk(pn, tonkPose(pose));
  char buf[12];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  pixText(g, CX, 264, buf, 2, f.kick > 0.4f ? VFD : VFD_DIM, 0);
}

// ---------------------------------------------------------------- SAMPLE
void sampleWindow(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float x = 62, y = 166, w = 342, h = 124, yc = y + h * 0.5f;
  window(g, x, y, w, h);
  rectf(g, x + 8, yc, w - 16, 1, VFD_GH);
  if (!m.hasSample) {
    pixText(g, CX, yc - 32, "NO SAMPLE", 4, f.blink(1000) ? VFD : VFD_DIM, 0);
    pixText(g, CX, yc + 12, "HOLD BLUE KEY", 2.5f, AMB, 0);
    return;
  }
  const int N = 48;
  int ph = m.playhead >= 0 ? (int)(m.playhead * N) : -1;
  for (int i = 0; i < N; ++i) {
    int a = m.wave[i * 2], b = m.wave[i * 2 + 1];
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    float amp = (a > b ? a : b) / 127.f;
    float hh = 3 + amp * (h * 0.5f - 12);
    if (f.stepped) hh = floorf(hh / 8) * 8 + 3;
    float bx = x + 9 + i * 6.8f;
    Col c = i == ph ? hex(0xFFFFFF) : (ph >= 0 && i < ph ? VFD : VFD_DIM);
    rectf(g, bx, yc - hh, 4, hh * 2, c);
  }
  if (ph >= 0) {
    float bx = x + 9 + ph * 6.8f + 2;
    g.fillTriangle((int)bx - 5, (int)y + 4, (int)bx + 5, (int)y + 4, (int)bx, (int)y + 11, AMB);
  }
  char buf[24];
  int tenths = (int)(m.sampleSeconds * 10 + 0.5f);
  snprintf(buf, sizeof(buf), "%d.%dS", (tenths / 10) % 100, tenths % 10);
  pixText(g, x + w - 12, y + h - 20, buf, 2, AMB, 1);
}

void sampleFooter(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  Pen p(g, CX, 345, 2.6f, INK, BODY);
  drawCassette(p, m.touchDown ? (f.stepped ? f.tick * 30.f : f.sec * 200.f) : 0);
  pixText(g, CX, 378, m.hasSample ? "TAPE A" : "EMPTY", 2, INK2, 0);
  sideBlocks(f);
}

// ---------------------------------------------------------------- overlays
void recording(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float x = 92, y = 72, w = 282, h = 132;
  window(g, x, y, w, h);
  bool bl = f.blink(500);
  disc(g, x + 30, y + 30, 11, bl ? LED_ON : hex(0x3A1510));
  pixText(g, x + 52, y + 16, "REC", 4, bl ? LED_ON : hex(0x5A2018));
  float secs = m.sampleSeconds > 0 ? m.sampleSeconds : m.recProgress * 6.f;
  int tenths = (int)(secs * 10);
  char buf[12];
  snprintf(buf, sizeof(buf), "%d.%d", (tenths / 10) % 10, tenths % 10);
  SegFont d = vfdDigits(24, 46, 5.5f, VFD);
  segText(g, x + w - 16, y + 12, buf, d, 1);
  // level bar graph (VFD blocks)
  float lv = f.q(clamp01(m.recLevel), 20);
  for (int i = 0; i < 20; ++i) {
    bool on = i < (int)(lv * 20 + 0.5f);
    Col c = on ? (i > 16 ? LED_ON : (i > 12 ? AMB : VFD)) : VFD_GH;
    rectf(g, x + 16 + i * 12.6f, y + 74, 9, 22, c);
  }
  pixText(g, x + 16, y + 106, "MIC LEVEL", 2, VFD_DIM);
  pixText(g, x + w - 16, y + 106, "SPK OFF", 2, AMB, 1);
  // body: mic pictogram + progress LEDs along the lower arc
  Pen p(g, CX, 268, 3.6f, INK, BODY);
  drawMic(p);
  if (!f.stepped) {  // sound waves pulsing with the mic level
    for (int k = 0; k < 3; ++k) {
      float r = 44 + k * 16 + fract(f.sec * 1.5f) * 16;
      Col c = mix(BODY, INK2, clamp01(m.recLevel * 1.4f) * (1 - (r - 44) / 64.f));
      arcLine(g, CX, 250, r, -35, 35, c, 3); arcLine(g, CX, 250, r, 145, 215, c, 3);
    }
  } else {
    int n = (int)(lv * 3 + 0.5f);
    for (int k = 0; k < n; ++k) { arcLine(g, CX, 250, 48 + k * 16, -35, 35, INK2, 3); arcLine(g, CX, 250, 48 + k * 16, 145, 215, INK2, 3); }
  }
  const int N = 24;
  int lit = (int)(clamp01(m.recProgress) * N + 0.5f);
  for (int i = 0; i < N; ++i) {
    V2 q = polar(178, 160.f - i * (140.f / (N - 1)));
    disc(g, q.x, q.y, 6, BODY_SH);
    disc(g, q.x, q.y, 4, i < lit ? LED_ON : LED_OFF);
  }
  pixText(g, CX, 340, "RECORDING", 2.5f, INK, 0);
}

// MENU = a strip of printer paper with tractor holes; selected row is
// marked with an orange highlighter.
void menu(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  int rows = layout::menuVisibleRows(m), first = layout::menuFirstVisible(m), top = layout::menuTopY(m);
  const float hw = 146;
  rectf(g, CX + hw, 26, 5, 420, BODY_SH);
  rectf(g, CX - hw, 26, hw * 2, 420, PAPER);
  for (int y = 40; y < 440; y += 22) { disc(g, CX - hw + 11, (float)y, 4, BODY_LO); disc(g, CX + hw - 11, (float)y, 4, BODY_LO); }
  dashLine(g, CX - hw + 22, 30, CX - hw + 22, 440, 3, 4, 0, PAPER_SH);
  dashLine(g, CX + hw - 22, 30, CX + hw - 22, 440, 3, 4, 0, PAPER_SH);
  pixText(g, CX, top - 36, "* SETUP *", 3, LED_ON, 0);
  for (int r = 0; r < rows; ++r) {
    int idx = first + r;
    bool sel = idx == m.menuSel;
    float y = (float)(top + r * layout::kMenuRowH), yc = y + layout::kMenuRowH * 0.5f;
    if (sel) {
      float grow = f.stepped ? 1.f : 0.96f + 0.04f * tri(f.sec * 1.5f);
      g.fillRoundRect((int)(CX - 118 * grow), (int)y + 8, (int)(236 * grow), layout::kMenuRowH - 16, 8, hex(0xFFC27A));
      g.fillTriangle((int)(CX - 142), (int)yc - 8, (int)(CX - 142), (int)yc + 8, (int)(CX - 130), (int)yc, LED_ON);
    }
    const char* lab = m.menu[idx].label ? m.menu[idx].label : "";
    const char* val = m.menu[idx].value ? m.menu[idx].value : "";
    pixText(g, CX - 112, yc - 9, lab, 2.5f, INK);
    pixText(g, CX + 112, yc - 9, val, 2.5f, sel ? hex(0xB02A10) : INK, 1);
    float lx0 = CX - 112 + pixWidth(lab, 2.5f) + 8, lx1 = CX + 112 - pixWidth(val, 2.5f) - 8;
    if (lx1 > lx0 + 6) dashLine(g, lx0, yc + 7, lx1, yc + 7, 2, 5, 0, INK2, 2);
    if (r > 0) dashLine(g, CX - 112, y, CX + 112, y, 1, 3, 0, PAPER_SH);
  }
  char pg[16];
  snprintf(pg, sizeof(pg), "%d/%d", m.menuSel + 1, m.menuCount);
  pixText(g, CX, top + rows * layout::kMenuRowH + 14, pg, 2, INK2, 0);
}

void toast(const Frame& f) {
  if (f.toast < 0) return;
  Gfx& g = f.g;
  float sc = 4;
  float tw = pixWidth(f.m.toast, sc);
  if (tw > 300) { sc = 3; tw = pixWidth(f.m.toast, sc); }
  float w = tw + 48, h = 76;
  // a big orange key that is pressed, then pops up
  float press = f.stepped ? (f.toast < 0.14f ? 1.f : 0.f) : 1 - easeBack(f.toast / 0.2f);
  if (f.toast > 0.86f) press = f.stepped ? 1.f : easeIn((f.toast - 0.86f) / 0.14f);
  float x = CX - w * 0.5f, y = CY - h * 0.5f;
  g.fillRoundRect((int)x - 4, (int)y - 2, (int)w + 12, (int)h + 14, 16, BODY_SH);
  g.fillRoundRect((int)x, (int)y + 4, (int)w, (int)h + 4, 14, ORG_S);
  float dy = 6 * press;
  g.fillRoundRect((int)x, (int)(y - 4 + dy), (int)w, (int)h, 14, ORG);
  g.fillRoundRect((int)x + 8, (int)(y + dy), (int)w - 16, 4, 2, ORG_HI);
  pixText(g, CX, y - 4 + dy + (h - 7 * sc) * 0.5f, f.m.toast, sc, hex(0xFFFFFF), 0);
}

}  // namespace

static const PlayPal kPlayPal = {BODY, WIN, KEY_LS, INK2, INK, LED_ON, PAPER, KEY_DS, {ORG, hex(0x7A55C8), hex(0x1E8F78), hex(0xC8364C), hex(0xC99A10)}, true};

void renderCalc(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  g.fillScreen(BODY);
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
      grille(f, 164, 404, true);
      topWindow(f);
      bodyLabels(f);
      tape(f);
      sideBlocks(f);
      xyCursor(f);
    } else {
      grille(f, 302, 404, false);
      topWindow(f);
      bodyLabels(f);
      sampleWindow(f);
      sampleFooter(f);
      xyCursor(f);
    }
    bezel(f, false);
  }
  toast(f);
}

}  // namespace ui
}  // namespace cw
