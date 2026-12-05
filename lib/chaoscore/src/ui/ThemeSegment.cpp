// ChaosWatch UI - theme SEGMENT: "super-segment hybrid LCD".
// Bright multi-colour segments on true black with faint ghosts of every
// unlit segment. Everything on screen is a pre-defined segment: 7/14-segment
// digits, a round dot-matrix that visualises the XY pad, banded pad sectors.
//
// PERF: ~150 matrix cells (1 fillRect each), ~60 segment glyph cells, pads are
// 40 short triangle-strip bands. No large circles / arcs.
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

const Col BG = 0x0000;
const Col GH = hex(0x1a1d24);   // ghost segment
const Col GHI = hex(0x0f1115);  // ghost of inner 14-seg strokes
const Col GH2 = hex(0x111318);  // even fainter (matrix)
const Col CYN = hex(0x19E3FF), MAG = hex(0xFF3D9A), YEL = hex(0xFFE21A), LIM = hex(0x8CFF3A);
const Col ORG = hex(0xFF8A1E), RED = hex(0xFF3B30), WHT = hex(0xEEF4FF), VIO = hex(0x9D6BFF);
const Col kBtn[4] = {CYN, LIM, YEL, MAG};

SegFont digits(float w, float h, float th, Col on) {
  SegFont f; f.w = w; f.h = h; f.th = th; f.gap = w * 0.3f; f.slant = 0.1f; f.on = on; f.ghost = GH;
  f.showGhost = true; f.seven = true;
  return f;
}
SegFont alpha(float w, float h, float th, Col on) {
  SegFont f; f.w = w; f.h = h; f.th = th; f.gap = w * 0.3f; f.on = on; f.ghost = GH; f.ghostIn = GHI; f.showGhost = true;
  return f;
}

Col padColor(int pad) {
  return pad < 8 ? hsv(0.52f + pad / 8.f, 0.85f, 1.f) : hsv(0.08f + (pad - 8) / 8.f, 0.6f, 1.f);
}

// ------------------------------------------------------------------ bezel
void bezel(const Frame& f, bool dimAll) {
  SectionScope secRing_(f.g, SEC_RING);
  Gfx& g = f.g; const UiModel& m = f.m;
  for (int i = 0; i < 4; ++i) {
    float c = ringDeg(i);
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    bool on = m.ringActive[i] && !dimAll && lab[0];
    Col col = kBtn[i];
    if (on) {
      arcFill(g, CX, CY, 208, 231, c - 29, c + 29, col);
      pixArc(g, 219.5f, c, lab, 2.5f, BG, i == 2);
    } else {
      // unlit key: ghost frame segments (two thin bands) + coloured legend
      arcFill(g, CX, CY, 229, 231, c - 29, c + 29, GH);
      arcFill(g, CX, CY, 208, 210, c - 29, c + 29, dimAll ? GH : mix(BG, col, 0.45f));
      if (!dimAll) pixArc(g, 219.5f, c, lab, 2.5f, col, i == 2);
    }
  }
  // 16 step lamps, 4 per diagonal
  uint16_t pat = (m.mode == Mode::PADS && m.selectedPad >= 0 && m.selectedPad < kNumPads) ? m.seq[m.selectedPad] : 0;
  Col patCol = m.selectedPad >= 0 ? padColor(m.selectedPad) : WHT;
  for (int s = 0; s < 16; ++s) {
    float a = stepDeg(s);
    Col c = (s % 4 == 0) ? hex(0x2a2e38) : GH;
    if (!dimAll) {
      if (pat & (1u << s)) c = mix(BG, patCol, 0.6f);
      if (m.playing && s == m.step) c = (s % 4 == 0) ? ORG : WHT;
      else if (m.loopRec && s < m.step) c = mix(BG, RED, 0.5f);
    }
    arcFill(g, CX, CY, 210, 229, a - 2.3f, a + 2.3f, c);
  }
}

// --------------------------------------------------------------- header/footer
void header(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  pixText(g, CX, 47, modeName(m.mode), 2, WHT, 0);
  // loop layer pips left of the mode name, rec lamp right
  for (int i = 0; i < 4; ++i) {
    Col c = i < m.loopLayers ? (m.loopRec ? RED : LIM) : GH;
    rectf(g, CX - 78 + i * 9, 51, 6, 9, c);
  }
  drawBattery(g, CX + 46, 50, 22, 11, m.batteryPct, m.charging, mix(BG, WHT, 0.6f), m.batteryPct < 20 ? RED : LIM, BG);

  bool fx = m.fxActive;
  char num[12];
  fmtInt((m.program % 100) + 1, 2, true, num);
  SegFont d = digits(20, 36, 5, ORG);
  SegFont a = alpha(17, 30, 2.8f, fx ? (f.blink(250) ? MAG : WHT) : CYN);
  char name[9];
  snprintf(name, sizeof(name), "%-8.8s", fx ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : ""));
  float wd = segWidth(d, num), wa = segWidth(a, name);
  float x = CX - (wd + 12 + wa) * 0.5f;
  segText(g, x, 68, num, d);
  segText(g, x + wd + 12, 73, name, a);

  // key + scale (left), loop / tilt flags (right)
  char ks[24];
  snprintf(ks, sizeof(ks), "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  pixText(g, CX - 128, 114, ks, 2, YEL);
  const char* flag = m.loopRec ? "REC" : (m.loopPlay ? "LOOP" : (m.tiltOn ? "TILT" : ""));
  Col fc = m.loopRec ? (f.blink(500) ? RED : GH) : (m.loopPlay ? LIM : VIO);
  pixText(g, CX + 128, 114, flag, 2, fc, 1);
}

void blipMascot(const Frame& f, float x, float y, float sc) {
  const UiModel& m = f.m;
  int pose = m.playing ? (m.step / 2) & 3 : 0;
  float lean = m.touchDown ? (m.tx - 0.5f) * 2.f : fsin(f.sec * 90.f) * 0.5f;
  lean = f.stepped ? floorf(lean * 2 + 0.5f) * 0.5f : lean;
  Pen gp(f.g, x, y, sc, GH, BG);
  drawBlip(gp, PART_A | PART_B | PART_C, 0);  // ghosts of every arm pose
  Pen p(f.g, x, y - (f.stepped ? (f.kick > 0.5f ? 3 : 0) : f.kick * 5.f), sc, m.note >= 0 ? hsv(0.52f + m.tx * 0.5f, 0.8f, 1) : LIM, BG);
  if (!f.stepped) { p.kx = 1 + 0.08f * f.kick; p.ky = 1 - 0.08f * f.kick; }
  drawBlip(p, blipPose(pose, m.note >= 0), lean);
}

void footer(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char buf[12];
  SegFont d = digits(19, 34, 4.6f, LIM);
  if (m.mode == Mode::SAMPLE) {
    int tenths = (int)(m.sampleSeconds * 10 + 0.5f);
    snprintf(buf, sizeof(buf), "%d.%d", (tenths / 10) % 10, tenths % 10);
    d.on = m.hasSample ? LIM : GH;
    segText(g, CX - 50, 332, buf, d, 1);
    pixText(g, CX - 78, 372, "SEC", 2, mix(BG, LIM, 0.7f), 0);
    Pen p(g, CX, 356, 1.9f, m.hasSample ? ORG : GH, BG);
    drawCassette(p, f.m.touchDown ? f.sec * 200.f : 0);
  } else {
    fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
    segText(g, CX - 46, 332, buf, d, 1);
    pixText(g, CX - 80, 372, "BPM", 2, mix(BG, LIM, 0.7f), 0);
    rectf(g, CX - 54, 374, 9, 9, f.kick > 0.4f ? LIM : GH);  // beat lamp
    blipMascot(f, CX, 356, 1.75f);
  }
  SegFont a = alpha(18, 34, 3, MAG);
  char nn[8];
  noteName(m.note, nn);
  snprintf(buf, sizeof(buf), "%-3.3s", nn);
  segText(g, CX + 50, 332, buf, a);
  pixText(g, CX + 84, 372, "NOTE", 2, mix(BG, MAG, 0.7f), 0);
  // level strip
  int lit = (int)(f.level * 10 + 0.5f);
  for (int i = 0; i < 10; ++i) {
    Col c = i < lit ? (i > 7 ? RED : (i > 5 ? YEL : CYN)) : GH;
    rectf(g, CX - 54 + i * 11, 398, 8, 8, c);
  }
  if (m.tiltOn) {  // 3x3 tilt indicator: the lit cell follows the IMU
    int cx = m.tiltX < -0.33f ? 0 : (m.tiltX > 0.33f ? 2 : 1), cy = m.tiltY < -0.33f ? 0 : (m.tiltY > 0.33f ? 2 : 1);
    for (int j = 0; j < 3; ++j)
      for (int i = 0; i < 3; ++i) rectf(g, CX - 84 + i * 7, 392 + j * 7, 5, 5, (i == cx && j == cy) ? VIO : GH);
  }
}

// ------------------------------------------------------------- KAOS matrix
// Round dot-matrix: column hue = pitch. Cells light for the crosshair, the
// touch trail, beat ripples and a spectrum floor.
void matrix(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  enum { NC = 18, NR = 8 };
  const float pitch = 22.f, x0 = CX - (NC - 1) * 0.5f * pitch, y0 = 152.f;
  float I[NR][NC];
  memset(I, 0, sizeof(I));
  // spectrum floor
  for (int c = 0; c < NC; ++c) {
    float h = f.spec(c * 8 / NC) * 5.f;
    for (int r = 0; r < NR; ++r) {
      float fromBottom = (float)(NR - 1 - r);
      if (fromBottom < h) I[r][c] = fromBottom + 1 >= h ? 0.42f : 0.2f;
    }
  }
  int tc = (int)floorf((f.tx - x0) / pitch + 0.5f);
  int tr = (int)floorf((f.ty - y0) / pitch + 0.5f);  // clamped: touches above/below light the rim rows
  if (tc < 0) tc = 0;
  if (tc >= NC) tc = NC - 1;
  if (tr < 0) tr = 0;
  if (tr >= NR) tr = NR - 1;
  // trail
  for (int i = kTrailLen - 1; i >= 0; --i) {
    float x, y, life;
    if (!f.trail(i, x, y, life)) continue;
    int c = (int)floorf((x - x0) / pitch + 0.5f), r = (int)floorf((y - y0) / pitch + 0.5f);
    if (r < 0) r = 0;
    if (r >= NR) r = NR - 1;
    if (c >= 0 && c < NC && r >= 0 && r < NR && life > I[r][c]) I[r][c] = life;
  }
  float tpx = x0 + tc * pitch, tpy = y0 + tr * pitch;
  float ripT = fract(f.sec * 1.8f);
  float loopX = m.loopPlay ? x0 + m.loopPos * (NC - 1) * pitch : -999;
  for (int r = 0; r < NR; ++r) {
    float y = y0 + r * pitch;
    for (int c = 0; c < NC; ++c) {
      float x = x0 + c * pitch;
      float dx = x - CX, dy = y - CY;
      float d2 = dx * dx + dy * dy;
      if (d2 > 188.f * 188.f) continue;
      float v = I[r][c];
      float d = sqrtf(d2);
      // beat ripple from the centre
      if (m.playing && fabsf(d - f.beat * 230.f) < 13.f) v += 0.5f * (1 - f.beat);
      if (fabsf(x - loopX) < pitch * 0.5f) v += 0.25f;
      bool hot = false;
      if (m.touchDown) {
        if (c == tc || r == tr) v += 0.3f;
        float ddx = x - tpx, ddy = y - tpy;
        float dt = sqrtf(ddx * ddx + ddy * ddy);
        if (fabsf(dt - ripT * 110.f) < 12.f) v += 0.55f * (1 - ripT);
        hot = (c == tc && r == tr);
      }
      Col hue = hsv(0.5f + 0.55f * c / (NC - 1) + (m.fxActive ? 0.3f : 0), 0.9f, 1.f);
      if (m.fxActive && hashf((uint32_t)(r * 31 + c + f.tick * 131)) < 0.14f) { v = 0.9f; hue = MAG; }
      if (f.stepped) v = v > 0.7f ? 1.f : (v > 0.28f ? 0.45f : 0.f);
      Col col = hot ? WHT : (v <= 0.01f ? GH2 : mix(GH2, hue, v > 1 ? 1 : v));
      int half = hot ? 9 : 7;
      g.fillRect((int)x - half, (int)y - half, half * 2 + 1, half * 2 + 1, col);
    }
  }
}

// ------------------------------------------------------------ SAMPLE wave
void waveBlocks(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  enum { NC = 28, NR = 6 };  // rows per half
  const float px = 13.5f, py = 15.f, x0 = CX - (NC - 1) * 0.5f * px, yc = 229.f;
  int playCol = m.playhead >= 0 ? (int)(m.playhead * NC) : -1;
  int touchCol = m.touchDown ? (int)floorf((f.tx - x0) / px + 0.5f) : -99;
  for (int c = 0; c < NC; ++c) {
    int i0 = c * kWaveOverview / NC, i1 = (c + 1) * kWaveOverview / NC;
    int pk = 0;
    for (int i = i0; i < i1; ++i) { int v = m.wave[i] < 0 ? -m.wave[i] : m.wave[i]; if (v > pk) pk = v; }
    int lit = m.hasSample ? (pk * NR + 100) / 127 : 0;
    if (m.hasSample && lit < 1) lit = 1;
    float x = x0 + c * px;
    Col hue = hsv(0.5f + 0.55f * c / (NC - 1), 0.9f, 1.f);
    if (c == playCol) hue = WHT;
    else if (c == touchCol) hue = YEL;
    else if (playCol >= 0 && !f.stepped) {  // fading tail behind the playhead
      int back = (playCol - c + NC) % NC;
      if (back < 5) hue = mix(hue, WHT, 0.5f - back * 0.1f);
    }
    for (int r = 0; r < NR; ++r) {
      float dy = (r + 0.5f) * py;
      float dx = x - CX;
      if (dx * dx + (dy + 6) * (dy + 6) > 190.f * 190.f) continue;
      Col col = r < lit ? (r >= lit - 1 ? hue : mix(BG, hue, 0.62f)) : GH2;
      if (c == playCol && r >= lit) col = hex(0x3a3f4a);
      g.fillRect((int)x - 4, (int)(yc - dy) - 6, 9, 12, col);
      g.fillRect((int)x - 4, (int)(yc + dy) - 6, 9, 12, col);
    }
  }
  if (!m.hasSample) {
    rectf(g, CX - 112, 196, 224, 70, BG);
    SegFont a = alpha(18, 30, 3.6f, f.blink(1000) ? RED : GH);
    segText(g, CX, 202, "NO SAMPLE", a, 0);
    pixText(g, CX, 244, "HOLD BLUE KEY = REC", 2, WHT, 0);
  } else if (m.touchDown) {
    // Y marker (grain position) on both rims of the block field
    float y = yc + (m.ty - 0.5f) * 2 * NR * py;
    y = f.snap(y, 15);
    g.fillTriangle((int)CX - 196, (int)y - 6, (int)CX - 196, (int)y + 6, (int)CX - 186, (int)y, YEL);
    g.fillTriangle((int)CX + 196, (int)y - 6, (int)CX + 196, (int)y + 6, (int)CX + 186, (int)y, YEL);
  }
}

// direct cursor at the true finger position (on top of everything)
void cursor(const Frame& f) {
  if (!f.m.touchDown && !f.m.fxActive) return;
  Gfx& g = f.g;
  float x = f.m.fxActive ? f.snap(f.m.fxX * layout::kW) : f.tx, y = f.m.fxActive ? f.snap(f.m.fxY * layout::kH) : f.ty;
  Col c = f.m.fxActive ? MAG : WHT;
  float r = f.stepped ? 16 : 14 + 4 * f.kick;
  // four corner brackets
  for (int k = 0; k < 4; ++k) {
    float sx = (k & 1) ? 1.f : -1.f, sy = (k & 2) ? 1.f : -1.f;
    rectf(g, x + sx * r - (sx > 0 ? 7 : 0), y + sy * r - 1, 7, 3, c);
    rectf(g, x + sx * r - 1, y + sy * r - (sy > 0 ? 7 : 0), 3, 7, c);
  }
}

// ------------------------------------------------------------------ PADS
void pads(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char num[4];
  for (int p = 0; p < kNumPads; ++p) {
    PadGeo q = padGeo(p);
    Col col = padColor(p);
    float fl = f.flash(p);
    int bands = 3;
    float bw = (q.r1 - q.r0 - (bands - 1) * 3.f) / bands;
    // level-meter style: a hit lights all bands, then they drop out from the outside
    int lit = fl <= 0.02f ? 0 : 1 + (int)(fl * 2.99f);
    bool trig = m.playing && (m.seq[p] & (1u << (m.step & 15)));
    for (int b = 0; b < bands; ++b) {
      float r0 = q.r0 + b * (bw + 3.f);
      Col c = b < lit ? (fl > 0.85f ? mix(col, WHT, 0.5f) : col) : (m.seq[p] && b == 0 ? mix(BG, col, 0.32f) : GH);
      if (trig && b >= lit) c = mix(c, col, 0.25f);
      arcFill(g, CX, CY, r0, r0 + bw, q.a0, q.a1, c);
    }
    V2 o = polar(q.rmid, q.amid);
    fmtInt(p + 1, 1, false, num);
    pixText(g, o.x, o.y - 7, num, 2, lit >= 2 ? BG : mix(BG, col, 0.85f), 0);
    if (p == m.selectedPad) {  // white frame
      arcLine(g, CX, CY, q.r1 + 1, q.a0, q.a1, WHT, 2); arcLine(g, CX, CY, q.r0 - 1, q.a0, q.a1, WHT, 2);
      V2 a = polar(q.r0 - 2, q.a0 - 0.6f), b = polar(q.r1 + 2, q.a0 - 0.6f);
      wline(g, a.x, a.y, b.x, b.y, 2, WHT);
      a = polar(q.r0 - 2, q.a1 + 0.6f); b = polar(q.r1 + 2, q.a1 + 0.6f);
      wline(g, a.x, a.y, b.x, b.y, 2, WHT);
    }
  }
  // hub: drummer + BPM
  int pose = 0;
  float lf = 0, rf = 0, cf = 0;
  for (int p = 0; p < kNumPads; ++p) {
    float fl = f.flash(p);
    if (p % 4 == 3) cf = fmaxf(cf, fl); else if (p & 1) rf = fmaxf(rf, fl); else lf = fmaxf(lf, fl);
  }
  if (cf > 0.45f) pose = 3; else if (lf > 0.45f && lf >= rf) pose = 1; else if (rf > 0.45f) pose = 2;
  pixText(g, CX, 176, m.kitName && m.kitName[0] ? m.kitName : "KIT", 2, YEL, 0);
  Pen gp(g, CX - 4, 229, 2.0f, GH, BG);
  drawTonk(gp, PART_A | PART_B | PART_C | PART_D | PART_E);
  Pen pn(g, CX - 4, 229, 2.0f, CYN, BG);
  drawTonk(pn, tonkPose(pose));
  char buf[12];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  SegFont d = digits(11, 20, 3, LIM);
  d.slant = 0; d.showGhost = false;
  segText(g, CX, 265, buf, d, 0);
}

// ---------------------------------------------------------------- overlays
void recording(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const int N = 40;
  int lit = (int)(clamp01(m.recProgress) * N + 0.5f);
  for (int i = 0; i < N; ++i) {
    float a = -90.f + 360.f * i / N;
    Col c = i < lit ? (i >= lit - 1 && f.blink(250) ? WHT : RED) : GH;
    arcFill(g, CX, CY, 180, 198, a + 1.2f, a + 360.f / N - 1.2f, c);
  }
  SegFont a = alpha(26, 42, 5, f.blink(500) ? RED : GH);
  segText(g, CX + 10, 62, "REC", a, 0);
  disc(g, CX - 62, 83, 10, f.blink(500) ? RED : GH);
  Pen p(g, CX, 205, 4.6f, WHT, BG);
  drawMic(p);
  // level ladders either side of the mic
  float lv = f.q(clamp01(m.recLevel), 9);
  for (int i = 0; i < 9; ++i) {
    bool on = i < (int)(lv * 9 + 0.5f);
    Col c = on ? (i > 6 ? RED : (i > 4 ? YEL : LIM)) : GH;
    float w = 16 + i * 4.5f, y = 262 - i * 14;
    rectf(g, CX - 46 - w, y, w, 9, c);
    rectf(g, CX + 46, y, w, 9, c);
  }
  float secs = m.sampleSeconds > 0 ? m.sampleSeconds : m.recProgress * 6.f;
  int tenths = (int)(secs * 10);
  char buf[12];
  snprintf(buf, sizeof(buf), "%d.%d", (tenths / 10) % 10, tenths % 10);
  SegFont d = digits(22, 40, 5, ORG);
  segText(g, CX + 4, 290, buf, d, 0);
  pixText(g, CX + 48, 316, "S", 2, ORG);
  Pen sp(g, CX - 50, 352, 1.5f, mix(BG, WHT, 0.7f), BG);
  drawSpeaker(sp, true);
  pixText(g, CX - 30, 346, "SPK MUTED", 2, mix(BG, WHT, 0.7f));
}

void menu(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  int rows = layout::menuVisibleRows(m), first = layout::menuFirstVisible(m), top = layout::menuTopY(m);
  pixText(g, CX, top - 34, "SETUP", 3, WHT, 0);
  for (int r = 0; r < rows; ++r) {
    int idx = first + r;
    bool sel = idx == m.menuSel;
    float y = (float)(top + r * layout::kMenuRowH), yc = y + layout::kMenuRowH * 0.5f;
    float half = sqrtf(fmaxf(0.f, 196.f * 196.f - (fabsf(yc - CY) + 14) * (fabsf(yc - CY) + 14))) - 6;
    Col lc = sel ? WHT : mix(BG, CYN, 0.6f), vc = sel ? YEL : mix(BG, ORG, 0.7f);
    if (sel) {
      rectf(g, CX - half, y + 3, half * 2, 3, CYN);
      rectf(g, CX - half, y + layout::kMenuRowH - 6, half * 2, 3, CYN);
      float bx = CX - half + 4 + (f.stepped ? (f.tick & 1) * 3 : tri(f.sec * 2) * 4);
      g.fillTriangle((int)bx, (int)yc - 8, (int)bx, (int)yc + 8, (int)bx + 10, (int)yc, CYN);
    }
    const char* lab = m.menu[idx].label ? m.menu[idx].label : "";
    const char* val = m.menu[idx].value ? m.menu[idx].value : "";
    pixText(g, CX - half + 20, yc - 9, lab, 2.5f, lc);
    SegFont a = alpha(13, 24, 2.8f, vc);
    a.showGhost = sel;
    segText(g, CX + half - 8, yc - 12, val, a, 1);
  }
  // position ticks
  for (int i = 0; i < m.menuCount && i < kMaxMenuItems; ++i) {
    float x = CX - (m.menuCount - 1) * 7.f + i * 14.f;
    rectf(g, x - 4, top + rows * layout::kMenuRowH + 14, 9, 9, i == m.menuSel ? YEL : GH);
  }
}

void toast(const Frame& f) {
  if (f.toast < 0) return;
  Gfx& g = f.g;
  SegFont a = alpha(22, 38, 4.6f, WHT);
  a.ghost = hex(0x20242c);
  float tw = segWidth(a, f.m.toast);
  float grow = f.stepped ? 1.f : easeBack(f.toast / 0.16f);
  float out = f.stepped ? (f.toast > 0.86f ? 0.f : 1.f) : 1 - easeIn((f.toast - 0.8f) / 0.2f);
  if (out <= 0.01f) return;
  float w = (tw + 44) * grow, h = 70;
  if (tw + 44 > 372) w = 372 * grow;
  float x = CX - w * 0.5f, y = CY - h * 0.5f;
  Col edge = mix(BG, YEL, out);
  rectf(g, x - 4, y - 4, w + 8, h + 8, BG);
  rectf(g, x, y, w, 4, edge); rectf(g, x, y + h - 4, w, 4, edge);
  rectf(g, x, y, 4, h, edge); rectf(g, x + w - 4, y, 4, h, edge);
  // segmented "marquee" lamps along the top/bottom edges
  int n = (int)(w / 16);
  for (int i = 1; i < n; ++i) {
    bool on = ((i + f.tick) & 3) == 0;
    rectf(g, x + i * 16 - 3, y + 8, 6, 3, on ? ORG : GH);
    rectf(g, x + w - i * 16 - 3, y + h - 11, 6, 3, on ? ORG : GH);
  }
  if (grow > 0.9f) { a.on = mix(BG, WHT, out); segText(g, CX, y + 16, f.m.toast, a, 0); }
}

}  // namespace

static const PlayPal kPlayPal = {BG, GH, hex(0x2a2e38), hex(0x4a505c), WHT, LIM, hex(0xDDE4F0), hex(0x14161b), {ORG, VIO, CYN, MAG, YEL}, true};

void renderSegment(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  g.fillScreen(BG);
  if (m.overlay == Overlay::RECORDING) {
    bezel(f, true);
    recording(f);
  } else if (m.overlay == Overlay::MENU) {
    bezel(f, true);
    menu(f);
  } else if (isPlayMode(m.mode)) {
    renderPlay(f, kPlayPal);
    bezel(f, false);
  } else {
    bezel(f, false);
    if (m.mode == Mode::PADS) {
      pads(f);
    } else {
      header(f);
      if (m.mode == Mode::KAOS) matrix(f); else waveBlocks(f);
      footer(f);
      cursor(f);
    }
  }
  toast(f);
}

}  // namespace ui
}  // namespace cw
