// ChaosWatch UI - five "styled" themes that share one skeleton: VAPOR, TERMINAL, PAPER, AURORA, CANDY.
//
// Every screen (KAOS / PADS / SAMPLE / PIANO..GRID / MENU / REC / TOAST) has one common structure here;
// what differs per theme is the background painter, the shape of the buttons and pads, the font and the
// motion habit:
//   VAPOR    sunset bands + sun + floor grid, italic solid segments, neon bar buttons, equaliser on the horizon
//   TERMINAL green phosphor CRT: scanlines, 5x7 text only, "[LABEL]" buttons, reverse-video selection, block cursor
//   PAPER    paper + ink: wobbly (re-drawn 4x/s) lines, stroked segments, one red stamp colour
//   AURORA   dark sky, slow ribbons of light (spectrum driven), soft glow orbs and arcs
//   CANDY    pastel, round candies and capsules, soft drop shadows, bouncing mascot
//
// PERF: no per-pixel loops. The background of each theme is a handful of bands / one disc; every screen
// stays well below the KAOS pixel budget of the older themes (see host/perf_demo).
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

enum TId { T_VAPOR, T_TERM, T_PAPER, T_AURORA, T_CANDY };

struct Style {
  TId id;
  Col bg, panel, line, dim, ink, hot, a1, a2;
  Col btn[4];
  Col pc[5];  // pad / track palette
  PlayPal play;
};

const Style kVapor = {
  T_VAPOR, hex(0x1A0840), hex(0x2E1058), hex(0x6A3498), hex(0xD2B4F0), hex(0xFFF6FF), hex(0xFFD23F), hex(0xFF4FB8), hex(0x36E0FF),
  {hex(0x36E0FF), hex(0xFF4FB8), hex(0xFFD23F), hex(0xFF8A3D)},
  {hex(0xFF4FB8), hex(0x36E0FF), hex(0xFFD23F), hex(0xFF8A3D), hex(0xB88CFF)},
  {hex(0x1A0840), hex(0x2E1058), hex(0x6A3498), hex(0xD2B4F0), hex(0xFFF6FF), hex(0xFFD23F), hex(0xF6E8FF), hex(0x3A1670),
   {hex(0xFF4FB8), hex(0x36E0FF), hex(0xFFD23F), hex(0xFF8A3D), hex(0xB88CFF)}, true}};

const Style kTerm = {
  T_TERM, hex(0x000000), hex(0x04200A), hex(0x146A2C), hex(0x2FB252), hex(0x9CFFB4), hex(0xE6FFEA), hex(0x3DFF7A), hex(0xFFB000),
  {hex(0x3DFF7A), hex(0x3DFF7A), hex(0x3DFF7A), hex(0x3DFF7A)},
  {hex(0x3DFF7A), hex(0x9BFF3D), hex(0xFFD23F), hex(0x3DFFD0), hex(0xFF8A3D)},
  {hex(0x000000), hex(0x04200A), hex(0x146A2C), hex(0x3FDC6A), hex(0x9CFFB4), hex(0xE6FFEA), hex(0x0E4A20), hex(0x000000),
   {hex(0x3DFF7A), hex(0x9BFF3D), hex(0xFFD23F), hex(0x3DFFD0), hex(0xFF8A3D)}, true}};

const Style kPaper = {
  T_PAPER, hex(0xF2EBDD), hex(0xFBF7EC), hex(0xB4AC9A), hex(0x625C50), hex(0x1F1B2E), hex(0xC8261E), hex(0xC8261E), hex(0x2F4B7C),
  {hex(0x1F1B2E), hex(0x1F1B2E), hex(0x1F1B2E), hex(0x1F1B2E)},
  {hex(0xC8261E), hex(0x2F4B7C), hex(0x2E6B4A), hex(0xA86A12), hex(0x6B3A7A)},
  {hex(0xF2EBDD), hex(0xFBF7EC), hex(0xB4AC9A), hex(0x625C50), hex(0x1F1B2E), hex(0xC8261E), hex(0xFFFDF6), hex(0x1F1B2E),
   {hex(0xC8261E), hex(0x2F4B7C), hex(0x2E6B4A), hex(0xA86A12), hex(0x6B3A7A)}, true}};

const Style kAurora = {
  T_AURORA, hex(0x040A16), hex(0x0B1830), hex(0x1D3B5E), hex(0x9CBEE0), hex(0xEEFBFF), hex(0xFFFFFF), hex(0x4DFFB0), hex(0x38E0E0),
  {hex(0x4DFFB0), hex(0x38E0E0), hex(0xA886FF), hex(0x5AB4FF)},
  {hex(0x4DFFB0), hex(0x38E0E0), hex(0xA886FF), hex(0xFF7AD0), hex(0x5AB4FF)},
  {hex(0x040A16), hex(0x0B1830), hex(0x1D3B5E), hex(0x9CBEE0), hex(0xEEFBFF), hex(0xFFFFFF), hex(0xD6F3F0), hex(0x0B1830),
   {hex(0x4DFFB0), hex(0x38E0E0), hex(0xA886FF), hex(0xFF7AD0), hex(0x5AB4FF)}, true}};

const Style kCandy = {
  T_CANDY, hex(0xFFF3F8), hex(0xFFFFFF), hex(0xE59BBE), hex(0x7A4C86), hex(0x3A1F4A), hex(0xD6336C), hex(0xD6336C), hex(0x127B6E),
  {hex(0xFF6FA8), hex(0x4FD6B8), hex(0xFFC93C), hex(0x7FB8FF)},
  {hex(0xFF9EC4), hex(0x8EEBC6), hex(0xFFE27A), hex(0x8CCBFF), hex(0xC4A8FF)},
  {hex(0xFFF3F8), hex(0xFFFFFF), hex(0xE59BBE), hex(0x7A4C86), hex(0x3A1F4A), hex(0xD6336C), hex(0xFFFFFF), hex(0x6D45D1),
   {hex(0xD6336C), hex(0x127B6E), hex(0x6D45D1), hex(0xB4530A), hex(0x1F6FD1)}, false}};

inline Col sm(const Style& S, Col c, float k) { return mix(S.bg, c, k); }
inline int I(float v) { return (int)lroundf(v); }
inline float jit(const Frame& f, uint32_t seed, float amp) { return (hashf(seed * 2654435761u + ((f.calm ? f.t / 500u : f.t / 250u)) * 40503u) - 0.5f) * 2.f * amp; }
inline Col padCol(const Style& S, int p) { return S.pc[(p + (p >= 8 ? 2 : 0)) % 5]; }

// ------------------------------------------------------------- hand-drawn helpers (PAPER)
void inkLine(const Frame& f, float x0, float y0, float x1, float y1, float w, Col c, uint32_t seed) {
  float mx = (x0 + x1) * 0.5f + jit(f, seed, 1.5f), my = (y0 + y1) * 0.5f + jit(f, seed + 7, 1.5f);
  wline(f.g, x0, y0, mx, my, w, c);
  wline(f.g, mx, my, x1, y1, w, c);
}
void inkArc(const Frame& f, float cx, float cy, float r, float a0, float a1, float w, Col c, uint32_t seed) {
  int n = (int)((a1 - a0) / 30.f) + 1;
  for (int k = 0; k < n; ++k) {
    float b0 = a0 + (a1 - a0) * k / n, b1 = a0 + (a1 - a0) * (k + 1) / n;
    arcLine(f.g, cx, cy, r + jit(f, seed + (uint32_t)k, 1.3f), b0, b1 + (k + 1 < n ? 0.6f : 0.f), c, w);
  }
}

// ------------------------------------------------------------------- text
bool pixOnly(const Style& S) { return S.id == T_TERM || S.id == T_CANDY; }
void segStyle(const Style& S, SegFont& sf, float h, Col c, bool shadow) {
  sf.h = h; sf.w = h * 0.6f; sf.gap = sf.w * 0.3f; sf.th = h * 0.11f; sf.on = c;
  switch (S.id) {
    case T_VAPOR: sf.slant = 0.14f; sf.th = h * 0.13f; break;
    case T_PAPER: sf.lines = true; sf.th = 2.4f; break;
    case T_AURORA: sf.lines = true; sf.th = shadow ? 6.f : 2.f; break;
    default: break;
  }
}
float bigWidth(const Style& S, const char* s, float h) {
  if (pixOnly(S)) return pixWidth(s, h / 7.f);
  SegFont sf; segStyle(S, sf, h, 0, false);
  return segWidth(sf, s);
}
// y = top of the glyphs, h = glyph height
void bigText(const Frame& f, const Style& S, float x, float y, const char* s, float h, Col c, int al = 0) {
  Gfx& g = f.g;
  if (pixOnly(S)) {
    if (S.id == T_CANDY) pixText(g, x + 2, y + 3, s, h / 7.f, S.line, al);
    pixText(g, x, y, s, h / 7.f, c, al);
    return;
  }
  SegFont sf;
  if (S.id == T_VAPOR) { segStyle(S, sf, h, S.a1, false); segText(g, x + 2, y + 2, s, sf, al); }
  if (S.id == T_AURORA) { segStyle(S, sf, h, sm(S, c, 0.28f), true); segText(g, x, y, s, sf, al); }
  segStyle(S, sf, h, c, false);
  segText(g, x, y, s, sf, al);
}

// ------------------------------------------------------------- backgrounds
void band(Gfx& g, float y0, float h, Col c) {
  float d = (y0 <= CY && y0 + h >= CY) ? 0.f : fminf(fabsf(y0 - CY), fabsf(y0 + h - CY));
  float half = sqrtf(fmaxf(0.f, 233.f * 233.f - d * d)) + 1.f;
  g.fillRect(I(CX - half), I(y0), I(half * 2), I(h) + 1, c);
}
void disc233(Gfx& g, Col c) { g.fillCircle(233, 233, 236, c); }
Col vgrad(float y) {
  static const float ys[5] = {0, 150, 250, 300, 318};
  static const Col cs[5] = {hex(0x14063A), hex(0x2B0B54), hex(0x5E1668), hex(0x9C2C6E), hex(0xD65A3A)};
  for (int i = 1; i < 5; ++i)
    if (y <= ys[i]) return mix(cs[i - 1], cs[i], (y - ys[i - 1]) / (ys[i] - ys[i - 1]));
  return cs[4];
}
const float HZ = 318.f;

void vaporSun(const Frame& f, const Style& S) {
  Gfx& g = f.g;
  float r = 66.f + 4.f * (f.calm ? (f.kick > 0.4f ? 1.f : 0.f) : f.kick);  // CALM: the sun jumps on the beat (a changing radius redraws every band)
  for (float y = HZ - r; y < HZ; y += 4.f) {
    float dist = HZ - (y + 2.f);
    if (dist < 46.f && ((int)(dist / 5.6f) & 1)) continue;  // retro stripes
    float hw = sqrtf(fmaxf(0.f, r * r - dist * dist));
    g.fillRect(I(CX - hw), I(y), I(hw * 2), 4, mix(S.hot, S.a1, (y - (HZ - r)) / r));
  }
}
void vaporFloor(const Frame& f, const Style& S) {
  Gfx& g = f.g;
  float ph = fract(f.secS * 0.4f);
  Col grid = hex(0xB23AA8);
  for (int k = 0; k < 7; ++k) {
    float u = (k + ph) / 7.f;
    float y = HZ + 2 + 146.f * u * u;
    float half = sqrtf(fmaxf(0.f, 233.f * 233.f - (y - CY) * (y - CY)));
    g.drawLine(I(CX - half), I(y), I(CX + half), I(y), mix(hex(0x1A0838), grid, 0.25f + 0.75f * u));
  }
  for (int j = -7; j <= 7; ++j) g.drawLine(I(CX + j * 9), I(HZ + 2), I(CX + j * 62), 462, j == 0 ? hex(0xE060C0) : hex(0x7C2A90));
  (void)S;
}

void ribbons(const Frame& f, const Style& S, int n, float boost) {
  Gfx& g = f.g;
  static const float base[3] = {118, 224, 318};
  Col cols[3] = {S.a1, S.a2, S.btn[2]};
  for (int r = 0; r < n; ++r) {
    float sp = 20.f + 9.f * r, k = 0.8f * (1.f + 0.35f * r);
    float h0 = 44.f + 10.f * boost;
    for (int x = 8; x < 466; x += 8) {
      float yc = base[r] + 36.f * fsin(x * k + f.secS * sp + r * 120.f);
      float dx = x + 4 - CX, dy = yc - CY;
      if (dx * dx + dy * dy > 228.f * 228.f) continue;
      float h = h0 * (0.75f + 0.25f * fsin(x * 0.9f + r * 50.f + f.secS * 40.f));
      g.fillRect(x, I(yc - h * 0.5f), 8, I(h * 0.4f), sm(S, cols[r], 0.07f));
      g.fillRect(x, I(yc - h * 0.1f), 8, I(h * 0.35f), sm(S, cols[r], 0.17f));
      g.fillRect(x, I(yc + h * 0.25f), 8, I(h * 0.25f), sm(S, cols[r], 0.34f));
    }
  }
}

// scene: 0 = full face (KAOS / SAMPLE), 1 = quiet (PADS / MENU / REC / play modes)
void background(const Frame& f, const Style& S, int scene, float boost = 0.f) {
  Gfx& g = f.g;
  switch (S.id) {
    case T_VAPOR: {
      float top = scene == 0 ? HZ : 466.f;
      for (float y = 0; y < top; y += 12.f) band(g, y, 12.f, scene == 0 ? vgrad(y + 6) : mix(hex(0x14063A), hex(0x34104E), (y + 6) / 466.f));
      if (scene == 0) {
        band(g, HZ, 466.f - HZ, hex(0x0C0420));
        vaporSun(f, S);
        vaporFloor(f, S);
      }
      break;
    }
    case T_TERM: {
      disc233(g, S.bg);
      float roll = fract(f.secS * 0.12f) * 520.f - 30.f;
      band(g, roll, 26.f, hex(0x03170A));
      for (int y = 10; y < 466; y += 5) {
        float half = sqrtf(fmaxf(0.f, 233.f * 233.f - (y - CY) * (y - CY)));
        g.drawLine(I(CX - half), y, I(CX + half), y, hex(0x03180B));
      }
      break;
    }
    case T_PAPER: {
      disc233(g, S.bg);
      for (int i = 0; i < 16; ++i) {  // paper fibres (fixed)
        float x = 60 + hashf(i * 3 + 1) * 346, y = 60 + hashf(i * 3 + 2) * 346, a = hashf(i * 3 + 3) * 360;
        V2 e = polar(7 + hashf(i + 90) * 9, a, x, y);
        g.drawLine(I(x), I(y), I(e.x), I(e.y), hex(0xE2D9C4));
      }
      inkArc(f, CX, CY, 199, 0, 360, 1.f, hex(0xB4AC9A), 11);
      break;
    }
    case T_AURORA: {
      disc233(g, S.bg);
      for (int i = 0; i < 44; ++i) {  // stars
        float a = hashf(i * 5 + 1) * 360, r = 30 + hashf(i * 5 + 2) * 170;
        V2 p = polar(r, a);
        bool tw = f.stepped || hashf((uint32_t)(i * 7 + f.t / 700u)) > 0.3f;
        g.fillRect(I(p.x), I(p.y), (i & 3) ? 1 : 2, (i & 3) ? 1 : 2, tw ? hex(0xBFD8F0) : hex(0x405878));
      }
      ribbons(f, S, scene == 0 ? 3 : 1, boost);
      break;
    }
    case T_CANDY: {
      disc233(g, S.bg);
      static const float bx[4] = {112, 360, 122, 352}, by[4] = {122, 150, 352, 342};
      for (int i = 0; i < 4; ++i) {
        float dx = 9.f * fsin(f.secS * 22.f + i * 90.f), dy = 7.f * fsin(f.secS * 17.f + i * 60.f);
        g.fillCircle(I(bx[i] + dx), I(by[i] + dy), scene == 0 ? 48 : 34, mix(S.bg, S.pc[i], 0.4f));
      }
      break;
    }
  }
}

// ------------------------------------------------------------------ bezel
void bezel(const Frame& f, const Style& S, bool dimAll) {
  SectionScope secRing_(f.g, SEC_RING);
  Gfx& g = f.g; const UiModel& m = f.m;
  for (int i = 0; i < 4; ++i) {
    float c = ringDeg(i), a0 = c - 29, a1 = c + 29;
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    bool on = m.ringActive[i] && !dimAll && lab[0];
    Col col = dimAll ? S.line : S.btn[i];
    char b[16];
    switch (S.id) {
      case T_VAPOR:
        if (on) { arcFill(g, CX, CY, 208, 231, a0, a1, col); pixArc(g, 219.5f, c, lab, 2.5f, S.bg, i == 2); }
        else {
          arcLine(g, CX, CY, 231, a0, a1, sm(S, col, 0.65f), 2); arcLine(g, CX, CY, 208, a0, a1, sm(S, col, 0.65f), 2);
          pixArc(g, 219.5f, c, lab, 2.5f, col, i == 2);
        }
        break;
      case T_TERM:
        if (on) { arcFill(g, CX, CY, 208, 231, a0, a1, S.a1); pixArc(g, 219.5f, c, lab, 2.5f, S.bg, i == 2); }
        else {
          if (lab[0]) snprintf(b, sizeof b, "[%s]", lab); else b[0] = 0;
          pixArc(g, 219.5f, c, b, 2.5f, dimAll ? S.line : S.dim, i == 2);
        }
        break;
      case T_PAPER:
        if (on) { arcFill(g, CX, CY, 208, 231, a0 + 2, a1 - 2, S.hot); pixArc(g, 219.5f, c, lab, 2.5f, S.panel, i == 2); }
        else {
          inkArc(f, CX, CY, 231, a0, a1, 2, dimAll ? S.line : S.ink, 20 + i * 9);
          inkArc(f, CX, CY, 208, a0, a1, 2, dimAll ? S.line : S.ink, 40 + i * 9);
          pixArc(g, 219.5f, c, lab, 2.5f, dimAll ? S.line : S.ink, i == 2);
        }
        break;
      case T_AURORA:
        arcFill(g, CX, CY, 208, 231, a0, a1, sm(S, col, on ? 0.3f : 0.1f));
        arcLine(g, CX, CY, 231, a0, a1, sm(S, col, on ? 1.f : 0.45f), 2);
        arcLine(g, CX, CY, 208, a0, a1, sm(S, col, on ? 1.f : 0.45f), 2);
        pixArc(g, 219.5f, c, lab, 2.5f, on ? S.ink : sm(S, col, dimAll ? 1.f : 0.9f), i == 2);
        break;
      default: {  // CANDY
        Col fill = dimAll ? mix(S.bg, S.line, 0.5f) : (on ? S.btn[i] : mix(S.bg, S.btn[i], 0.5f));
        arcFill(g, CX, CY, 207, 231, a0 + 3.4f, a1 - 3.4f, fill);
        V2 e0 = polar(219.f, a0 + 3.4f), e1 = polar(219.f, a1 - 3.4f);
        disc(g, e0.x, e0.y, 12, fill); disc(g, e1.x, e1.y, 12, fill);
        pixArc(g, 219.5f, c, lab, 2.5f, S.ink, i == 2);
        break;
      }
    }
  }
  uint16_t pat = (m.mode == Mode::PADS && m.selectedPad >= 0 && m.selectedPad < kNumPads) ? m.seq[m.selectedPad] : 0;
  for (int s = 0; s < 16; ++s) {
    float a = stepDeg(s);
    int back = (m.step - s) & 15;
    bool cur = back == 0 && m.playing && !dimAll;
    bool inpat = !dimAll && (pat & (1u << s));
    V2 p = polar(220, a);
    switch (S.id) {
      case T_VAPOR: {
        V2 p0 = polar(211, a), p1 = polar(229, a);
        wline(g, p0.x, p0.y, p1.x, p1.y, cur ? 6 : 4, cur ? S.hot : (inpat ? S.a1 : S.line));
        break;
      }
      case T_TERM:
        if (cur) g.fillRect(I(p.x) - 5, I(p.y) - 5, 10, 10, S.hot);
        else if (inpat) g.fillRect(I(p.x) - 3, I(p.y) - 3, 6, 6, S.a1);
        else g.fillRect(I(p.x) - 1, I(p.y) - 1, 3, 3, S.line);
        break;
      case T_PAPER:
        if (cur) disc(g, p.x, p.y, 6, S.hot);
        else if (inpat) disc(g, p.x, p.y, 4, S.ink);
        else circ(g, p.x, p.y, 3.5f, dimAll ? S.line : S.dim);
        break;
      case T_AURORA:
        if (cur) { disc(g, p.x, p.y, 9, sm(S, S.a2, 0.25f)); disc(g, p.x, p.y, 4.5f, S.ink); }
        else disc(g, p.x, p.y, inpat ? 4.f : 2.5f, inpat ? S.a1 : sm(S, S.a2, 0.4f));
        break;
      default:
        disc(g, p.x, p.y, cur ? 8.f : 5.f, cur ? S.hot : (inpat ? S.btn[0] : mix(S.bg, S.btn[(s / 4) % 4], 0.7f)));
        break;
    }
  }
}

// ---------------------------------------------------------- shared pieces
void header(const Frame& f, const Style& S, float y) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char buf[32];
  const char* name = m.fxActive ? (m.fxName ? m.fxName : "FX") : (m.programName ? m.programName : "");
  snprintf(buf, sizeof buf, S.id == T_TERM ? "> %02d %s" : "%02d %s", (m.program % 100) + 1, name);
  Col c = m.fxActive ? S.hot : S.ink;
  if (S.id == T_TERM) {
    float w = pixWidth(buf, 3.2f);
    pixText(g, CX - w * 0.5f - 6, y + 2, buf, 3.2f, c, -1);
    if (f.blink(600)) g.fillRect(I(CX + w * 0.5f + 4), I(y + 2), 14, 22, S.a1);
  } else {
    bigText(f, S, CX, y, buf, 26, c, 0);
  }
  snprintf(buf, sizeof buf, "%s %s", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "");
  pixText(g, CX, y + 40, buf, 2, S.dim, 0);
}

void bottomStatus(const Frame& f, const Style& S, float y) {
  Gfx& g = f.g; const UiModel& m = f.m;
  char bpm[12], nn[8], buf[40];
  fmtInt((int)(m.bpm + 0.5f), 3, false, bpm);
  noteName(m.note, nn);
  if (S.id == T_TERM) {
    snprintf(buf, sizeof buf, "BPM %s  NOTE %s", bpm, nn);
    pixText(g, CX, y, buf, 3, S.ink, 0);
    int n = I(f.level * 10.f);
    char lv[24] = "LVL [";
    for (int i = 0; i < 10; ++i) lv[5 + i] = i < n ? '#' : '-';
    lv[15] = ']'; lv[16] = 0;
    pixText(g, CX, y + 30, lv, 2.5f, S.dim, 0);
  } else {
    bigText(f, S, CX - 14, y, bpm, 24, S.ink, 1);
    bigText(f, S, CX + 14, y, nn, 24, m.note >= 0 ? S.hot : S.line, -1);
    pixText(g, CX - 52, y + 32, "BPM", 2, S.dim, 0);
    pixText(g, CX + 52, y + 32, "NOTE", 2, S.dim, 0);
  }
  drawBattery(g, CX - 11, y + 56, 22, 10, m.batteryPct, m.charging, S.dim, m.batteryPct < 20 ? S.hot : S.a2, S.bg);
}

void loopRing(const Frame& f, const Style& S) {
  const UiModel& m = f.m;
  if (!(m.loopPlay || m.loopRec)) return;
  loopArc(f, 190, m.loopPos, m.loopRec ? S.hot : sm(S, S.a1, 0.8f), 3);
}

void trails(const Frame& f, const Style& S, Col head) {
  Gfx& g = f.g; const UiModel& m = f.m;
  float px = 0, py = 0;
  bool have = false;
  // CALM: every second point of the newest 16 (the tail follows the finger, so it is redrawn on every frame; half the strokes, a shorter tail)
  const bool thin = f.calm && S.id != T_TERM;
  for (int i = thin ? 15 : kTrailLen - 1; i >= 0; i -= thin ? 2 : 1) {
    float x, y, life;
    if (!f.trail(i, x, y, life)) { have = false; continue; }
    switch (S.id) {
      case T_VAPOR:
        if (have && !f.stepped) wline(g, px, py, x, y, 3 + 9 * life, mix(S.a1, head, life));
        else g.fillRect(I(x) - 3, I(y) - 3, 6, 6, mix(S.a1, head, life));
        break;
      case T_TERM: g.fillRect(I(x) - 1, I(y) - 1, 3 + (life > 0.6f), 3 + (life > 0.6f), sm(S, S.ink, 0.25f + 0.75f * life)); break;
      case T_PAPER:
        if (have && !f.stepped) wline(g, px, py, x, y, 2 + 8 * life, S.ink);
        else disc(g, x, y, 2 + 5 * life, S.ink);
        break;
      case T_AURORA:
        disc(g, x, y, 4 + 10 * life, sm(S, head, 0.12f * life + 0.04f));
        disc(g, x, y, 1.5f + 4 * life, sm(S, head, 0.3f + 0.7f * life));
        break;
      default: disc(g, x, y, 3 + 10 * life, mix(S.bg, hsv(0.9f - i * 0.03f, 0.5f, 1.f), 0.55f + 0.45f * life)); break;
    }
    px = x; py = y; have = true;
  }
  if (!m.touchDown && !m.fxActive) return;
  float x = f.tx, y = f.ty;
  switch (S.id) {
    case T_VAPOR:
      g.drawLine(I(x), I(y) + 20, I(x), (int)HZ, sm(S, S.a2, 0.7f));
      circ(g, x, y, 17 + 3 * f.kick, S.hot); circ(g, x, y, 16 + 3 * f.kick, S.hot); disc(g, x, y, 5, S.ink);
      break;
    case T_TERM: {
      Col c = S.ink;
      dashLine(g, x, CY - 196, x, y - 20, 6, 6, 0, S.line, 1); dashLine(g, x, y + 20, x, CY + 196, 6, 6, 0, S.line, 1);
      dashLine(g, CX - 196, y, x - 20, y, 6, 6, 0, S.line, 1); dashLine(g, x + 20, y, CX + 196, y, 6, 6, 0, S.line, 1);
      for (int k = 0; k < 4; ++k) {  // reticle brackets
        float sx = (k & 1) ? 1.f : -1.f, sy = (k & 2) ? 1.f : -1.f;
        g.fillRect(I(x + sx * 15 - (sx > 0 ? 8 : 0)), I(y + sy * 15 - (sy > 0 ? 2 : 0)), 8, 2, c);
        g.fillRect(I(x + sx * 15 - (sx > 0 ? 2 : 0)), I(y + sy * 15 - (sy > 0 ? 8 : 0)), 2, 8, c);
      }
      if (f.blink(400)) g.fillRect(I(x) - 3, I(y) - 5, 7, 11, S.a1);
      break;
    }
    case T_PAPER:
      disc(g, x, y, 15, S.hot);
      inkArc(f, x, y, 21, 0, 360, 2, S.hot, 77);
      disc(g, x, y, 4, S.panel);
      break;
    case T_AURORA:
      for (int k = 0; k < (f.calm ? 1 : 2); ++k) { float t = fract(f.sec * 0.9f + k * 0.5f); circ(g, x, y, f.snap(12 + t * 56, 14), sm(S, head, (1 - t) * 0.7f)); }
      disc(g, x, y, 24, sm(S, head, 0.12f)); disc(g, x, y, 15, sm(S, head, 0.3f)); disc(g, x, y, 8, head); disc(g, x, y, 3, S.ink);
      break;
    default: {
      float r = 21 + 3 * f.kick;
      disc(g, x + 2, y + 4, r, S.line);
      disc(g, x, y, r, hsv(fract(m.tx * 0.9f + 0.9f), 0.5f, 1.f));
      circ(g, x, y, r, S.panel); circ(g, x, y, r - 1, S.panel);
      disc(g, x - 7, y - 8, 5, S.panel);
      break;
    }
  }
}

void fxGlitch(const Frame& f, const Style& S) {
  Gfx& g = f.g; const UiModel& m = f.m;
  if (!m.fxActive) return;
  for (int k = 0; k < 6; ++k) {
    uint32_t h = hash32((uint32_t)(f.tick * 31 + k + (f.stepped ? 0 : (int)(f.t / 60) * 131)));
    float y = 70 + (h & 0xFF) * 1.2f, w = 30 + ((h >> 8) & 0x7F), x = 70 + ((h >> 16) & 0xFF);
    switch (S.id) {
      case T_VAPOR: g.fillRect(I(x), I(y), I(w), 3, (k & 1) ? S.a2 : S.a1); break;
      case T_TERM: { char c[2] = {(char)('A' + (h >> 24) % 26), 0}; pixText(g, x, y, c, 3, S.hot, 0); break; }
      case T_PAPER: inkLine(f, x, y, x + w, y + 8 * ((k & 1) ? 1 : -1), 2, S.hot, 300 + k); break;
      case T_AURORA: g.fillRect(I(x), I(y), I(w), 2, sm(S, S.btn[k % 4], 0.9f)); break;
      default: disc(g, x, y, 4 + (h & 3), S.pc[k % 5]); break;
    }
  }
}

// ------------------------------------------------------------------- KAOS
void mascot(const Frame& f, const Style& S, float x, float y, float sc) {
  const UiModel& m = f.m;
  Pen p(f.g, x, y - (S.id == T_CANDY ? 10 * f.kick : 0), sc, S.id == T_CANDY ? hex(0xA77BFF) : S.ink, S.id == T_CANDY ? S.panel : S.bg);
  if (S.id == T_PAPER) { p.wire = true; p.lw = 1.8f; }
  float lean = m.touchDown ? clamp01(m.tx) * 2.f - 1.f : 0.f;
  drawBlip(p, blipPose((f.tick / 2) & 3, m.touchDown), lean);
}

void kaos(const Frame& f, const Style& S) {
  Gfx& g = f.g; const UiModel& m = f.m;
  background(f, S, 0, f.level);
  switch (S.id) {
    case T_VAPOR:  // equaliser standing on the horizon
      for (int i = 0; i < 16; ++i) {
        int band_ = i < 8 ? i : 15 - i;
        float h = 4 + f.spec(band_) * 64.f * (0.7f + 0.3f * f.kick);
        g.fillRect(I(CX - 104 + i * 13), I(HZ - h), 10, I(h), mix(S.a1, S.hot, i < 8 ? i / 8.f : (15 - i) / 8.f));
      }
      break;
    case T_TERM: {
      for (int gy = -4; gy <= 4; ++gy)
        for (int gx = -4; gx <= 4; ++gx) {
          float x = CX + gx * 40, y = CY + gy * 40;
          if (hypotf(x - CX, y - CY) < 176) g.fillRect(I(x) - 1, I(y) - 1, 3, 3, S.line);
        }
      for (int i = 0; i < 8; ++i) {  // LED bargraph
        int n = I(f.spec(i) * 6.f);
        for (int k = 0; k < n; ++k) g.fillRect(CX - 70 + i * 18, 322 - k * 7, 12, 5, k > 4 ? S.a2 : S.a1);
      }
      break;
    }
    case T_PAPER:
      inkArc(f, CX, CY, 70, 0, 360, 1.5f, S.line, 51);
      inkArc(f, CX, CY, 130, 0, 360, 1.5f, S.line, 61);
      for (int i = 0; i < 8; ++i) {  // pencil hatch bars
        float h = 4 + f.spec(i) * 40.f;
        inkLine(f, CX - 70 + i * 20, 336, CX - 70 + i * 20, 336 - h, 2.f, S.ink, 100 + i);
      }
      mascot(f, S, CX, CY + 40, 2.3f);
      break;
    case T_AURORA: break;
    default:
      mascot(f, S, CX, CY + 36, 3.2f);
      for (int i = 0; i < 8; ++i) disc(g, CX - 105 + i * 30, 326, 3 + f.spec(i) * 11.f, S.pc[i % 5]);
      break;
  }
  header(f, S, 44);
  bottomStatus(f, S, 346);
  loopRing(f, S);
  trails(f, S, m.fxActive ? S.hot : (S.id == T_AURORA ? S.a1 : (S.id == T_VAPOR ? S.hot : S.a1)));
  fxGlitch(f, S);
}

// ------------------------------------------------------------------- PADS
void pads(const Frame& f, const Style& S) {
  Gfx& g = f.g; const UiModel& m = f.m;
  background(f, S, 1);
  char num[4];
  if (S.id == T_TERM) {
    circ(g, CX, CY, 70, S.line); circ(g, CX, CY, 135, S.line); circ(g, CX, CY, 203, S.line);
  } else if (S.id == T_PAPER) {
    inkArc(f, CX, CY, 70, 0, 360, 2, S.ink, 5); inkArc(f, CX, CY, 135, 0, 360, 2, S.ink, 9); inkArc(f, CX, CY, 203, 0, 360, 2, S.ink, 13);
  }
  for (int p = 0; p < kNumPads; ++p) {
    PadGeo q = padGeo(p);
    Col col = padCol(S, p);
    float fl = f.flash(p);
    bool seq = m.seq[p] != 0;
    fmtInt(p + 1, 1, false, num);
    V2 o = polar(q.rmid, q.amid);
    switch (S.id) {
      case T_VAPOR: {
        if (fl > 0.02f) arcFill(g, CX, CY, q.r0 + 3, q.r1 - 3, q.a0 + 1, q.a1 - 1, mix(sm(S, col, 0.25f), col, fl));
        Col e = fl > 0.5f ? S.ink : sm(S, col, seq ? 0.9f : 0.55f);
        arcLine(g, CX, CY, q.r1 - 1, q.a0 + 1, q.a1 - 1, e, 2); arcLine(g, CX, CY, q.r0 + 1, q.a0 + 1, q.a1 - 1, e, 2);
        V2 a = polar(q.r0, q.a0), b = polar(q.r1, q.a0);
        wline(g, a.x, a.y, b.x, b.y, 2, e);
        pixText(g, o.x, o.y - 9, num, 2.5f, fl > 0.5f ? S.bg : col, 0);
        break;
      }
      case T_TERM: {
        V2 a = polar(q.r0, q.a0), b = polar(q.r1, q.a0);
        g.drawLine(I(a.x), I(a.y), I(b.x), I(b.y), S.line);
        char b2[8];
        bool sel = p == m.selectedPad;
        snprintf(b2, sizeof b2, sel ? ">%s<" : "[%s]", num);
        if (fl > 0.3f) arcFill(g, CX, CY, q.r0 + 2, q.r1 - 2, q.a0 + 1, q.a1 - 1, S.a1);
        pixText(g, o.x, o.y - 9, b2, 2.5f, fl > 0.3f ? S.bg : (seq ? S.ink : S.dim), 0);
        break;
      }
      case T_PAPER: {
        V2 a = polar(q.r0, q.a0), b = polar(q.r1, q.a0);
        inkLine(f, a.x, a.y, b.x, b.y, 1.5f, S.ink, 200 + (uint32_t)p);
        if (fl > 0.05f) arcFill(g, CX, CY, q.r0 + 5, q.r1 - 5, q.a0 + 2.5f, q.a1 - 2.5f, mix(S.bg, S.hot, 0.35f + 0.65f * fl));
        pixText(g, o.x, o.y - 9, num, 2.5f, fl > 0.5f ? S.panel : S.ink, 0);
        if (seq) disc(g, o.x, o.y + 14, 3, fl > 0.5f ? S.panel : S.hot);
        break;
      }
      case T_AURORA: {
        float w = 8 + 10 * fl;
        arcLine(g, CX, CY, q.rmid, q.a0 + 4, q.a1 - 4, sm(S, col, 0.12f + 0.4f * fl), w + 6);
        arcLine(g, CX, CY, q.rmid, q.a0 + 5, q.a1 - 5, sm(S, col, 0.45f + 0.55f * fl), seq ? 4 : 2);
        pixText(g, o.x, o.y + 8, num, 2.5f, fl > 0.4f ? S.ink : sm(S, col, 0.95f), 0);
        break;
      }
      default: {
        float r = (p < 8 ? 26.f : 21.f) * (1.f + 0.22f * fl);
        disc(g, o.x + 2, o.y + 4, r, mix(S.bg, S.line, 0.6f));
        disc(g, o.x, o.y, r, fl > 0.4f ? mix(col, S.panel, 0.5f) : (seq ? col : mix(S.bg, col, 0.6f)));
        if (p == m.selectedPad) circ(g, o.x, o.y, r + 3, S.ink);
        pixText(g, o.x, o.y - 9, num, 2.5f, S.ink, 0);
        break;
      }
    }
  }
  // hub
  char buf[12];
  fmtInt((int)(m.bpm + 0.5f), 3, false, buf);
  float mx = 0;
  for (int p = 0; p < kNumPads; ++p) mx = fmaxf(mx, f.flash(p));
  switch (S.id) {
    case T_VAPOR: disc(g, CX, CY, 56 + 4 * mx, S.panel); circ(g, CX, CY, 58 + 4 * mx, S.a1); break;
    case T_TERM: g.fillRect(CX - 52, CY - 34, 104, 68, S.bg); rectLine(g, CX - 52, CY - 34, 104, 68, S.line); break;
    case T_PAPER: disc(g, CX, CY, 52, S.panel); inkArc(f, CX, CY, 54, 0, 360, 2, S.ink, 31); break;
    case T_AURORA: disc(g, CX, CY, 56, sm(S, S.a2, 0.1f)); disc(g, CX, CY, 46, S.bg); circ(g, CX, CY, 48, sm(S, S.a2, 0.8f)); break;
    default: disc(g, CX + 2, CY + 4, 56, S.line); disc(g, CX, CY, 56, S.panel); break;
  }
  bigText(f, S, CX, CY - 22, buf, 24, S.ink, 0);
  pixText(g, CX, CY + 10, m.kitName && m.kitName[0] ? m.kitName : "KIT", 2, S.id == T_PAPER ? S.hot : S.hot, 0);
  pixText(g, CX, CY + 28, "BPM", 1.5f, S.dim, 0);
  if (S.id == T_TERM && f.blink(500)) g.fillRect(CX + 40, CY + 20, 6, 10, S.a1);
}

// ----------------------------------------------------------------- SAMPLE
void waveform(const Frame& f, const Style& S, float cy) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const float x0 = 83.f, dx = 3.f;
  int ph = m.playhead >= 0 ? (int)(m.playhead * kWaveOverview) : -1;
  const float kkw = f.calm ? (f.kick > 0.4f ? 1.f : 0.f) : f.kick;  // CALM: the bars swell on the beat in 2 states
  float px[2] = {0, 0}, py[2] = {0, 0};
  for (int i = 0; i < kWaveOverview; ++i) {
    int v = m.wave[i] < 0 ? -m.wave[i] : m.wave[i];
    float h = 3 + v / 127.f * 56.f * (0.9f + 0.1f * kkw);
    float x = x0 + i * dx;
    bool now = ph >= 0 && i == ph;
    bool past = ph >= 0 && ((ph - i + kWaveOverview) % kWaveOverview) < 6;
    switch (S.id) {
      case T_VAPOR: g.fillRect(I(x), I(cy - h), 2, I(h * 2), now ? S.ink : mix(S.a1, S.hot, i / (float)kWaveOverview)); break;
      case T_TERM: g.drawLine(I(x), I(cy - h), I(x), I(cy + h), now ? S.hot : (past ? S.ink : S.a1)); g.drawLine(I(x) + 1, I(cy - h * 0.5f), I(x) + 1, I(cy + h * 0.5f), S.line); break;
      case T_PAPER:
        if (i > 0) { wline(g, px[0], py[0], x, cy - h, 2, S.ink); wline(g, px[1], py[1], x, cy + h, 2, S.ink); }
        if (i % 3 == 0) g.drawLine(I(x), I(cy - h), I(x), I(cy + h), now ? S.hot : S.line);
        px[0] = x; py[0] = cy - h; px[1] = x; py[1] = cy + h;
        break;
      case T_AURORA:
        if (i > 0 && (i & 1)) {
          Col c = hsv(0.38f + 0.3f * i / (float)kWaveOverview, 0.6f, 1.f);
          wline(g, px[0], py[0], x, cy - h, 7, sm(S, c, 0.22f)); wline(g, px[1], py[1], x, cy + h, 7, sm(S, c, 0.22f));
          wline(g, px[0], py[0], x, cy - h, 2, now ? S.ink : c); wline(g, px[1], py[1], x, cy + h, 2, now ? S.ink : c);
        }
        if (i & 1) { px[0] = x; py[0] = cy - h; px[1] = x; py[1] = cy + h; }
        break;
      default:
        if ((i & 3) == 0) wline(g, x, cy - h, x, cy + h, 7, now ? S.hot : hsv(0.95f - i * 0.0075f, 0.5f, 1.f));
        if ((i & 3) == 0) { disc(g, x, cy - h, 3.5f, now ? S.hot : hsv(0.95f - i * 0.0075f, 0.5f, 1.f)); disc(g, x, cy + h, 3.5f, now ? S.hot : hsv(0.95f - i * 0.0075f, 0.5f, 1.f)); }
        break;
    }
  }
  if (S.id == T_TERM) { g.drawLine(83, I(cy), 83 + 96 * 3, I(cy), S.line); }
  if (ph >= 0) {
    float x = x0 + m.playhead * kWaveOverview * dx;
    if (S.id == T_PAPER) { wline(g, x, cy - 70, x, cy + 70, 2, S.hot); disc(g, x, cy - 70, 5, S.hot); }
    else if (S.id == T_CANDY) disc(g, x, cy + 74, 6, S.hot);
    else g.drawLine(I(x), I(cy) - 70, I(x), I(cy) + 70, S.id == T_TERM ? S.hot : S.ink);
  }
}

void sample(const Frame& f, const Style& S) {
  Gfx& g = f.g; const UiModel& m = f.m;
  background(f, S, 0, f.level);
  header(f, S, 44);
  char buf[24], nn[8];
  if (m.hasSample) {
    waveform(f, S, 214);
    int tenths = (int)(m.sampleSeconds * 10 + 0.5f);
    snprintf(buf, sizeof buf, "%d.%dS", (tenths / 10) % 100, tenths % 10);
    pixText(g, CX, 300, buf, 2.5f, S.id == T_PAPER ? S.hot : S.hot, 0);
    noteName(m.note, nn);
    bigText(f, S, CX, 328, nn, 32, m.note >= 0 ? S.ink : S.line, 0);
  } else {
    Pen p(g, CX, CY + 2, 2.8f, S.id == T_CANDY ? hex(0xA77BFF) : (S.id == T_VAPOR ? S.a2 : S.ink), S.bg);
    p.wire = S.id != T_VAPOR && S.id != T_CANDY; p.lw = 2;
    drawCassette(p, m.touchDown ? f.sec * 260.f : 0);
    pixText(g, CX, 300, "NO SAMPLE", 3, S.hot, 0);
    pixText(g, CX, 332, "HOLD BLUE KEY", 2, S.dim, 0);
  }
  drawBattery(g, CX - 11, 404, 22, 10, m.batteryPct, m.charging, S.dim, m.batteryPct < 20 ? S.hot : S.a2, S.bg);
  trails(f, S, S.a1);
  fxGlitch(f, S);
}

// ----------------------------------------------------------------- overlays
void recording(const Frame& f, const Style& S) {
  Gfx& g = f.g; const UiModel& m = f.m;
  background(f, S, 1, 0.f);
  float lv = f.q(clamp01(m.recLevel), 8);
  bool on = f.blink(500);
  Col rc = S.id == T_TERM ? hex(0xFF5A4A) : (S.id == T_PAPER ? S.hot : (S.id == T_AURORA ? hex(0xFF7AD0) : (S.id == T_CANDY ? S.hot : S.a1)));
  // level visual
  switch (S.id) {
    case T_VAPOR:
      for (int i = 0; i < 15; ++i) {
        float h = 4 + 44 * clamp01(lv * 1.25f - fabsf(i - 7.f) * 0.06f) * (0.55f + 0.45f * hashf((uint32_t)(i * 17 + f.t / 80u)));
        g.fillRect(CX - 105 + i * 14, I(CY + 18 - h), 10, I(h * 2), mix(S.a1, S.hot, i / 14.f));
      }
      break;
    case T_TERM: {
      int n = I(lv * 14.f);
      char b[32] = "LVL [";
      for (int i = 0; i < 14; ++i) b[5 + i] = i < n ? '#' : '-';
      b[19] = ']'; b[20] = 0;
      pixText(g, CX, 250, b, 2.5f, S.ink, 0);
      break;
    }
    case T_PAPER: disc(g, CX, CY + 10, 22 + 40 * lv, mix(S.bg, S.hot, 0.35f)); inkArc(f, CX, CY + 10, 24 + 40 * lv, 0, 360, 2, S.hot, 5); break;
    case T_AURORA:
      for (int k = 0; k < 3; ++k) { float t = fract(f.sec * 0.8f + k / 3.f); circ(g, CX, CY + 10, f.snap(40 + t * 100, 12), sm(S, S.btn[k], (1 - t) * (0.3f + 0.7f * lv))); }
      break;
    default: disc(g, CX + 2, CY + 14, 40 + 34 * lv, S.line); disc(g, CX, CY + 10, 40 + 34 * lv, mix(S.bg, S.btn[0], 0.7f)); break;
  }
  if (S.id != T_TERM) {
    Pen p(g, CX, CY + 8, 3.6f, S.id == T_CANDY ? S.ink : (S.id == T_PAPER ? S.ink : S.ink), S.id == T_VAPOR ? S.panel : S.bg);
    p.wire = S.id == T_PAPER || S.id == T_AURORA; p.lw = 2;
    if (S.id == T_VAPOR) disc(g, CX, CY + 8, 46, S.panel);
    drawMic(p);
  }
  // progress ring
  float a1 = -90 + 360 * clamp01(m.recProgress);
  if (S.id == T_PAPER) inkArc(f, CX, CY, 190, -90, a1, 4, rc, 3);
  else arcLine(g, CX, CY, 190, -90, a1, rc, 5);
  V2 h = polar(190, a1);
  disc(g, h.x, h.y, 7, S.ink);
  // REC + timer
  disc(g, CX - 44, 76, 9, on ? rc : sm(S, rc, 0.3f));
  bigText(f, S, CX + 12, 62, "REC", 28, on ? rc : sm(S, rc, 0.5f), 0);
  float secs = m.sampleSeconds > 0 ? m.sampleSeconds : m.recProgress * 6.f;
  int tenths = (int)(secs * 10);
  char buf[12];
  snprintf(buf, sizeof buf, "%d.%d", (tenths / 10) % 10, tenths % 10);
  bigText(f, S, CX, 308, buf, 34, S.ink, 0);
  pixText(g, CX, 362, "SPK MUTED", 2, S.dim, 0);
}

void menu(const Frame& f, const Style& S) {
  Gfx& g = f.g; const UiModel& m = f.m;
  background(f, S, 1);
  int rows = layout::menuVisibleRows(m), first = layout::menuFirstVisible(m), top = layout::menuTopY(m);
  bigText(f, S, CX, top - 46, "SETUP", 26, S.id == T_PAPER ? S.hot : S.a1, 0);
  for (int r = 0; r < rows; ++r) {
    int idx = first + r;
    bool sel = idx == m.menuSel;
    float y = (float)(top + r * layout::kMenuRowH), yc = y + layout::kMenuRowH * 0.5f;
    float half = sqrtf(fmaxf(0.f, 196.f * 196.f - (fabsf(yc - CY) + 22) * (fabsf(yc - CY) + 22))) - 4;
    const char* lab = m.menu[idx].label ? m.menu[idx].label : "";
    const char* val = m.menu[idx].value ? m.menu[idx].value : "";
    float x0 = CX - half, x1 = CX + half, y0 = y + 5, y1 = y + layout::kMenuRowH - 5;
    Col lc = S.dim, vc = S.ink;
    switch (S.id) {
      case T_VAPOR:
        if (sel) { quad(g, {x0 + 8, y0}, {x1 + 8, y0}, {x1 - 8, y1}, {x0 - 8, y1}, S.panel); wline(g, x0, y1, x1, y1, 2, S.a1); lc = S.ink; vc = S.hot; }
        break;
      case T_TERM:
        if (sel) { g.fillRect(I(x0), I(y0), I(x1 - x0), I(y1 - y0), S.a1); lc = S.bg; vc = S.bg; }
        else { lc = S.dim; vc = S.ink; }
        break;
      case T_PAPER:
        if (sel) { inkLine(f, x0, y1 + 1, x1, y1 + 1, 3, S.hot, 400 + (uint32_t)idx); lc = S.ink; vc = S.hot; }
        else { inkLine(f, x0 + 10, y1 + 2, x1 - 10, y1 + 2, 1, S.line, 500 + (uint32_t)idx); lc = S.dim; vc = S.ink; }
        break;
      case T_AURORA:
        if (sel) { g.fillRect(I(x0), I(y0), I(x1 - x0), I(y1 - y0), sm(S, S.a2, 0.17f)); g.drawLine(I(x0), I(y0), I(x1), I(y0), S.a2); g.drawLine(I(x0), I(y1), I(x1), I(y1), S.a2); lc = S.ink; vc = S.a1; }
        break;
      default:
        if (sel) { g.fillRoundRect(I(x0), I(y0), I(x1 - x0), I(y1 - y0), 22, S.pc[0]); lc = S.ink; vc = S.ink; }
        else { lc = S.ink; vc = S.dim; }
        break;
    }
    char lb[16];
    if (S.id == T_TERM) { snprintf(lb, sizeof lb, "%s%s", sel ? ">" : " ", lab); lab = lb; }
    pixText(g, x0 + 14, yc - 9, lab, 2.5f, lc);
    pixText(g, x1 - 14, yc - 9, val, 2.5f, vc, 1);
  }
  float step = m.menuCount > 1 ? fminf(14.f, 220.f / (m.menuCount - 1)) : 14.f;
  for (int i = 0; i < m.menuCount && i < kMaxMenuItems; ++i) {
    float x = CX - (m.menuCount - 1) * step * 0.5f + i * step;
    float yy = top + rows * layout::kMenuRowH + 16.f;
    if (S.id == T_TERM) g.fillRect(I(x) - (i == m.menuSel ? 3 : 1), I(yy) - (i == m.menuSel ? 3 : 1), i == m.menuSel ? 7 : 3, i == m.menuSel ? 7 : 3, i == m.menuSel ? S.a1 : S.line);
    else disc(g, x, yy, i == m.menuSel ? 4.f : 2.f, i == m.menuSel ? S.hot : S.line);
  }
}

void toast(const Frame& f, const Style& S) {
  if (f.toast < 0) return;
  Gfx& g = f.g;
  const float h = 34;
  float tw = bigWidth(S, f.m.toast, h);
  float grow = f.stepped ? 1.f : (S.id == T_CANDY ? easeBack(f.toast / 0.15f) : easeOut(f.toast / 0.12f));
  float bw = (tw + 56) * grow, bh = 76;
  float x0 = CX - bw * 0.5f, y0 = CY - bh * 0.5f;
  switch (S.id) {
    case T_VAPOR:
      quad(g, {x0 + 10, y0 + 5}, {x0 + bw + 14, y0 + 5}, {x0 + bw - 6, y0 + bh + 5}, {x0 - 10, y0 + bh + 5}, S.a1);
      quad(g, {x0 + 10, y0}, {x0 + bw + 10, y0}, {x0 + bw - 10, y0 + bh}, {x0 - 10, y0 + bh}, S.panel);
      wline(g, x0 - 10, y0 + bh, x0 + bw - 10, y0 + bh, 3, S.hot);
      break;
    case T_TERM: g.fillRect(I(x0), I(y0), I(bw), I(bh), S.bg); rectLine(g, x0, y0, bw, bh, S.a1); rectLine(g, x0 + 3, y0 + 3, bw - 6, bh - 6, S.line); break;
    case T_PAPER:
      g.fillRect(I(x0), I(y0), I(bw), I(bh), S.panel);
      inkLine(f, x0, y0, x0 + bw, y0, 3, S.hot, 1); inkLine(f, x0 + bw, y0, x0 + bw, y0 + bh, 3, S.hot, 2);
      inkLine(f, x0 + bw, y0 + bh, x0, y0 + bh, 3, S.hot, 3); inkLine(f, x0, y0 + bh, x0, y0, 3, S.hot, 4);
      break;
    case T_AURORA:
      g.fillRoundRect(I(x0 - 5), I(y0 - 5), I(bw + 10), I(bh + 10), 20, sm(S, S.a1, 0.25f));
      g.fillRoundRect(I(x0), I(y0), I(bw), I(bh), 16, S.bg);
      g.fillRoundRect(I(x0), I(y0), I(bw), I(bh), 16, sm(S, S.a2, 0.12f));
      break;
    default:
      g.fillRoundRect(I(x0 + 3), I(y0 + 6), I(bw), I(bh), 36, S.line);
      g.fillRoundRect(I(x0), I(y0), I(bw), I(bh), 36, S.pc[0]);
      break;
  }
  if (grow > 0.85f) {
    Col tc = S.id == T_PAPER ? S.hot : (S.id == T_CANDY ? S.ink : (S.id == T_TERM ? S.a1 : S.ink));
    bigText(f, S, CX, CY - h * 0.5f, f.m.toast, h, tc, 0);
  }
}

}  // namespace

// ----------------------------------------------------------- entry points
namespace {
void render(const Frame& f, const Style& S) {
  const UiModel& m = f.m;
  if (m.overlay == Overlay::RECORDING) { recording(f, S); bezel(f, S, true); }
  else if (m.overlay == Overlay::MENU) { menu(f, S); bezel(f, S, true); }
  else if (isPlayMode(m.mode)) {
    background(f, S, 1);
    renderPlay(f, S.play);
    bezel(f, S, false);
  } else {
    if (m.mode == Mode::PADS) pads(f, S);
    else if (m.mode == Mode::KAOS) kaos(f, S);
    else sample(f, S);
    bezel(f, S, false);
  }
  toast(f, S);
}
}  // namespace

void renderVapor(const Frame& f) { render(f, kVapor); }
void renderTerminal(const Frame& f) { render(f, kTerm); }
void renderPaper(const Frame& f) { render(f, kPaper); }
void renderAurora(const Frame& f) { render(f, kAurora); }
void renderCandy(const Frame& f) { render(f, kCandy); }

// colour sets for the HELP overlay (HelpView.cpp)
void styledHelpColors(Theme t, Col& bg, Col& panel, Col& line, Col& dim, Col& ink, Col& accent, Col& hot) {
  const Style& S = t == Theme::VAPOR ? kVapor : t == Theme::TERMINAL ? kTerm : t == Theme::PAPER ? kPaper : t == Theme::AURORA ? kAurora : kCandy;
  bg = S.bg; panel = S.panel; line = S.line; dim = S.dim; ink = S.ink; accent = S.id == T_VAPOR ? S.a1 : (S.id == T_PAPER ? S.hot : (S.id == T_CANDY ? S.hot : S.a1)); hot = S.hot;
}

}  // namespace ui
}  // namespace cw
