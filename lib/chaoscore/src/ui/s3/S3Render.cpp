// ChaosWatch - CoreS3 native UI: toolkit, top bar, rail, toast, FX frame and the entry point.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui/s3/S3Draw.h"

namespace cw {
namespace s3 {

using namespace ui;

// ------------------------------------------------------------------------------------------------ palette
static const Pal kNight = {hex(0x100C1E), hex(0x1A1630), hex(0x241F42), hex(0x3A3262), hex(0xF4F0FF), hex(0x938BBB), hex(0x322B58), hex(0x07060F), false};
static const Pal kDay = {hex(0xF2E6CC), hex(0xFFF8E6), hex(0xF1E5C8), hex(0xD6C8A6), hex(0x2A2438), hex(0x857C92), hex(0xFFFFFF), hex(0x2A2438), true};

const Pal& palOf(const UiModel& m) { return ((int)m.theme % kSkins) == 1 ? kDay : kNight; }
Col accentOf(Mode md) {
  static const Col a[6] = {kPink, kOrange, kLime, kCyan, kYellow, kViolet};
  return a[(int)md < 6 ? (int)md : 0];
}
const char* modeLabel(Mode md) {
  static const char* const n[6] = {"KAOS", "PADS", "SAMPLE", "PIANO", "GUITAR", "GRID"};
  return n[(int)md < 6 ? (int)md : 0];
}

Ctx::Ctx(Gfx& g_, const UiModel& m_) : g(g_), m(m_), p(palOf(m_)), acc(accentOf(m_.mode)), t(m_.nowMs) {
  accText = onSurf(acc);
  float k = 1.f - clamp01(m.beatPhase);
  kick = m.playing ? k * k * k : 0.f;
  level = clamp01(m.level);
}

// ------------------------------------------------------------------------------------------------ caps / text
void cap(Ctx& c, int x, int y, int w, int h, int r, Col fc, int press, int lift) {
  if (press > lift) press = lift;
  c.g.fillRoundRect(x, y + lift, w, h, r, c.side(fc));
  c.g.fillRoundRect(x, y + press, w, h, r, fc);
  if (c.p.light) c.g.drawRoundRect(x, y + press, w, h, r, c.p.ink);
}
int pressOf(const Ctx& c, Btn b) {
  if (c.m.s3Held == b) return 3;
  if (c.m.s3Last == b && c.m.s3LastMs) {
    uint32_t age = c.t - c.m.s3LastMs;
    if (age < 70) return 3;        // a tap shorter than a frame still shows
    if (age < 150) return -1;      // spring back past the rest position
  }
  return 0;
}
float flashOf(const Ctx& c, Btn b) {
  if (c.m.s3Last != b || !c.m.s3LastMs) return 0;
  uint32_t age = c.t - c.m.s3LastMs;
  return age < 180 ? 1.f - age / 180.f : 0.f;
}
void text(Gfx& g, int x, int y, const char* s, int sc, Col col, int align) { pixText(g, (float)x, (float)y, s, (float)sc, col, align); }
int textW(const char* s, int sc) { return (int)pixWidth(s, (float)sc); }

void chevron(Gfx& g, int cx, int cy, int dir, int s, Col col) {
  g.fillTriangle(cx + dir * s / 2, cy, cx - dir * s / 2, cy - s, cx - dir * s / 2, cy + s, col);
}
void cross(Gfx& g, int cx, int cy, int s, int w, Col col) {
  wline(g, (float)(cx - s), (float)(cy - s), (float)(cx + s), (float)(cy + s), (float)w, col);
  wline(g, (float)(cx - s), (float)(cy + s), (float)(cx + s), (float)(cy - s), (float)w, col);
}

// ------------------------------------------------------------------------------------------------ pictures
// Rail icons, about 18 x 16 px around (cx, cy). Chosen by the label the App gives the button.
void softIcon(Ctx& c, const char* label, int cx, int cy, Col col, Col bg) {
  Gfx& g = c.g;
  auto is = [&](const char* s) { return !strcmp(label, s); };
  if (is("LOOP") || is("AUTO")) {  // a ring with an arrow head (AUTO: plus an "A")
    g.fillCircle(cx, cy, 8, col);
    g.fillCircle(cx, cy, 5, bg);
    g.fillRect(cx + 2, cy - 9, 8, 7, bg);
    g.fillTriangle(cx + 1, cy - 11, cx + 1, cy - 3, cx + 7, cy - 7, col);
    if (is("AUTO")) text(g, cx, cy - 3, "A", 1, col, 0);
  } else if (is("ARP")) {  // stairs
    for (int i = 0; i < 4; ++i) g.fillRect(cx - 9 + i * 5, cy + 5 - i * 4, 4, 3 + i * 4, col);
  } else if (is("HOLD") || is("SUS")) {  // a padlock / a pedal
    if (is("HOLD")) {
      g.fillCircle(cx, cy - 4, 5, col);
      g.fillCircle(cx, cy - 4, 3, bg);
      g.fillRect(cx - 5, cy - 3, 11, 3, bg);
      g.fillRoundRect(cx - 7, cy - 1, 15, 10, 2, col);
      g.fillRect(cx - 1, cy + 2, 3, 4, bg);
    } else {
      g.fillRect(cx - 9, cy + 6, 19, 3, col);
      wline(g, (float)(cx - 8), (float)(cy + 5), (float)(cx + 8), (float)(cy - 5), 4, col);
      g.fillCircle(cx - 7, cy + 4, 2, col);
    }
  } else if (is("CLEAR") || is("CANCEL")) {
    cross(g, cx, cy, 6, 4, col);
  } else if (is("PLAY")) {
    if (c.m.ringActive[0] && c.m.mode == Mode::PADS) g.fillRect(cx - 6, cy - 6, 13, 13, col);  // running: the button stops it
    else g.fillTriangle(cx - 6, cy - 8, cx - 6, cy + 8, cx + 8, cy, col);
  } else if (is("REC")) {
    g.fillCircle(cx, cy, 7, col);
  } else if (is("STOP")) {
    g.fillRect(cx - 6, cy - 6, 13, 13, col);
  } else if (is("FILL")) {  // note repeat: a hit and its echoes
    g.fillCircle(cx - 7, cy, 4, col);
    g.fillCircle(cx + 1, cy, 3, col);
    g.fillCircle(cx + 7, cy, 2, col);
  } else if (is("OCT+") || is("OCT-")) {
    int d = is("OCT+") ? -1 : 1;
    g.fillTriangle(cx - 8, cy - d * 1, cx + 8, cy - d * 1, cx, cy + d * 9, col);
    g.fillRect(cx - 3, d < 0 ? cy : cy - 8, 7, 8, col);
  } else if (is("CHORD")) {  // three stacked notes
    for (int i = 0; i < 3; ++i) g.fillRoundRect(cx - 6, cy - 8 + i * 6, 11, 5, 2, col);
    g.fillRect(cx + 5, cy - 9, 2, 15, col);
  } else if (is("MUTE")) {  // a flat hand on the strings
    for (int i = 0; i < 3; ++i) g.fillRect(cx - 9, cy - 6 + i * 6, 19, 1, col);
    g.fillRoundRect(cx - 4, cy - 8, 9, 17, 3, col);
  } else if (is("PM")) {  // palm on the bridge
    g.fillRect(cx - 9, cy + 5, 19, 3, col);
    g.fillCircle(cx, cy + 4, 7, col);
    g.fillRect(cx - 8, cy + 8, 17, 6, bg);
    g.fillRect(cx - 9, cy + 5, 19, 3, col);
  } else if (is("CAPO")) {  // a clamp across the strings + its fret
    for (int i = 0; i < 3; ++i) g.fillRect(cx - 9, cy - 5 + i * 5, 19, 1, col);
    g.fillRoundRect(cx - 7, cy - 8, 5, 17, 2, col);
    char b[12];
    snprintf(b, sizeof b, "%d", c.m.capo);
    text(g, cx + 5, cy - 3, b, 1, col, 0);
  } else if (is("SPEED")) {
    chevron(g, cx - 4, cy, 1, 7, col);
    chevron(g, cx + 5, cy, 1, 7, col);
  } else {
    g.fillCircle(cx, cy, 3, col);
  }
}

// Mode icons, about 36 x 30 px around (cx, cy).
void modeIcon(Ctx& c, Mode md, int cx, int cy, Col col, Col bg, int bob) {
  Gfx& g = c.g;
  cy -= bob;
  switch (md) {
    case Mode::KAOS: {  // XY pad: frame, cross hair, a finger dot
      g.fillRoundRect(cx - 17, cy - 14, 35, 29, 5, col);
      g.fillRoundRect(cx - 14, cy - 11, 29, 23, 3, bg);
      g.fillRect(cx - 14, cy + 3, 29, 2, col);
      g.fillRect(cx + 4, cy - 11, 2, 23, col);
      g.fillCircle(cx + 5, cy + 4, 5, col);
      break;
    }
    case Mode::PADS:
      for (int i = 0; i < 4; ++i) g.fillRoundRect(cx - 15 + (i & 1) * 16, cy - 14 + (i >> 1) * 15, 14, 13, 3, i == 2 ? bg : col);
      g.drawRoundRect(cx - 15, cy + 1, 14, 13, 3, col);
      g.fillCircle(cx - 8, cy + 7, 3, col);
      break;
    case Mode::SAMPLE: {  // a wave between two markers
      static const int8_t h[9] = {3, 8, 13, 6, 11, 14, 5, 9, 3};
      for (int i = 0; i < 9; ++i) g.fillRect(cx - 17 + i * 4, cy - h[i], 3, 2 * h[i] + 1, col);
      break;
    }
    case Mode::PIANO:
      g.fillRoundRect(cx - 17, cy - 14, 35, 29, 3, col);
      for (int i = 1; i < 4; ++i) g.fillRect(cx - 18 + i * 9, cy - 14, 1, 29, bg);
      for (int i = 1; i < 4; ++i)
        if (i != 2) g.fillRect(cx - 21 + i * 9, cy - 14, 6, 17, bg);
      break;
    case Mode::GUITAR:  // a body with a sound hole and strings
      wline(g, (float)(cx + 3), (float)(cy - 3), (float)(cx + 15), (float)(cy - 13), 5, col);
      g.fillRoundRect(cx + 12, cy - 17, 8, 7, 2, col);
      g.fillCircle(cx - 7, cy + 5, 11, col);
      g.fillCircle(cx + 2, cy - 3, 8, col);
      g.fillCircle(cx - 5, cy + 3, 3, bg);
      g.drawLine(cx - 12, cy + 11, cx + 14, cy - 13, bg);
      break;
    case Mode::GRID:
    default:
      for (int i = 0; i < 6; ++i) {
        bool on = i == 1 || i == 3 || i == 5;
        int x = cx - 17 + (i % 3) * 12, y = cy - 13 + (i / 3) * 14;
        if (on) g.fillRoundRect(x, y, 11, 12, 2, col);
        else g.drawRoundRect(x, y, 11, 12, 2, col);
      }
      break;
  }
}

void trackIcon(Ctx& c, int track, int cx, int cy, Col col) {
  Gfx& g = c.g;
  switch (track) {
    case 0:  // DRUMS: a drum head and two sticks
      g.fillRoundRect(cx - 7, cy - 2, 15, 9, 3, col);
      g.drawLine(cx - 8, cy - 8, cx - 2, cy - 4, col);
      g.drawLine(cx + 8, cy - 8, cx + 2, cy - 4, col);
      break;
    case 1:  // BASS: a low fat wave
      g.fillRect(cx - 8, cy + 1, 5, 6, col);
      g.fillRect(cx - 3, cy - 6, 5, 6, col);
      g.fillRect(cx + 2, cy + 1, 5, 6, col);
      g.fillRect(cx - 8, cy - 1, 15, 2, col);
      break;
    case 2:  // CHORD: three stacked notes
      for (int i = 0; i < 3; ++i) g.fillRoundRect(cx - 6, cy - 7 + i * 5, 12, 4, 1, col);
      break;
    case 3:  // MELODY: a note
      g.fillCircle(cx - 3, cy + 4, 4, col);
      g.fillRect(cx, cy - 7, 2, 11, col);
      g.fillRect(cx, cy - 7, 7, 3, col);
      break;
    default: {  // SAMPLE: wave bars
      static const int8_t h[5] = {3, 7, 4, 6, 2};
      for (int i = 0; i < 5; ++i) g.fillRect(cx - 8 + i * 4, cy - h[i], 2, 2 * h[i] + 1, col);
      break;
    }
  }
}

// The FACE: a cap with two eyes that follow the finger, blink every few seconds, squeeze shut while it is pressed; the mouth
// opens with the output level and the whole face nods on the beat. (x, y, w, h) = the cap at rest.
void face(Ctx& c, int x, int y, int w, int h, Col body, int press) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  int nod = c.kick > 0.55f ? 1 : 0;
  int py = y + (press > 0 ? press : nod);
  cap(c, x, y, w, h, 10, body, press > 0 ? press : nod);
  int er = h >= 40 ? 8 : 6, pr = er / 2;
  int ex0 = x + w / 2 - w / 4, ex1 = x + w / 2 + w / 4, ey = py + h * 2 / 5;
  bool shut = press > 0 || (m.nowMs % 3700u) < 130u;
  if (shut) {
    g.fillRect(ex0 - er, ey - 1, 2 * er + 1, 3, kDark);
    g.fillRect(ex1 - er, ey - 1, 2 * er + 1, 3, kDark);
  } else {
    // look at the finger (play surface), otherwise glance around slowly
    float lx, ly;
    if (m.touchDown && m.s3Panel == 0) {
      float dx = (float)playPx(m.tx) - (float)(x + w / 2), dy = (float)playPy(m.ty) - (float)(y + h / 2);
      float d = sqrtf(dx * dx + dy * dy) + 1.f;
      lx = dx / d; ly = dy / d;
    } else {
      static const int8_t gx[6] = {0, 1, 1, 0, -1, 0}, gy[6] = {0, 0, 1, 1, 0, -1};
      int k = (int)((m.nowMs / 1900u) % 6u);
      lx = gx[k] * 0.8f; ly = gy[k] * 0.6f;
    }
    int ox = (int)lroundf(lx * (er - pr)), oy = (int)lroundf(ly * (er - pr));
    g.fillCircle(ex0, ey, er, kWhite);
    g.fillCircle(ex1, ey, er, kWhite);
    g.fillCircle(ex0 + ox, ey + oy, pr, kDark);
    g.fillCircle(ex1 + ox, ey + oy, pr, kDark);
  }
  // mouth: a flat line when quiet, opens with the level
  int mw = w / 5, mh = 2 + (int)(c.level * (float)(h / 5) + 0.5f);
  if (press > 0) mh = 2;
  g.fillRoundRect(x + w / 2 - mw / 2, py + h * 3 / 4 - mh / 2, mw, mh, mh > 4 ? 2 : 1, kDark);
}

// ------------------------------------------------------------------------------------------------ top bar
static void drawBar(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  const Pal& p = c.p;
  g.fillRect(0, 0, kW, kBarH, p.bg);

  face(c, 3, 2, 42, 31, c.acc, pressOf(c, B_HOME));

  // < >
  for (int k = 0; k < 2; ++k) {
    Btn b = k ? B_NEXT : B_PREV;
    int x = k ? 194 : 50;
    int pr = pressOf(c, b);
    cap(c, x, 2, 36, 31, 8, mix(p.btn, c.acc, flashOf(c, b) * 0.8f), pr);
    chevron(g, x + 18, 2 + 15 + (pr > 0 ? pr : 0), k ? 1 : -1, 7, p.ink);
  }

  // the sound window: name (big), mode + number, the 16 steps of the bar
  int np = pressOf(c, B_NAME) > 0 ? 1 : 0;
  g.fillRoundRect(89, 2, 102, 35, 6, p.screen);
  const char* name = m.programName ? m.programName : "";
  int sc = textW(name, 2) <= 96 ? 2 : 1;
  text(g, 140, (sc == 2 ? 5 : 8) + np, name, sc, mix(c.acc, kWhite, flashOf(c, B_PREV) + flashOf(c, B_NEXT) + flashOf(c, B_NAME)), 0);
  char sub[48];
  if (m.programCount > 0) snprintf(sub, sizeof sub, "%s %02d/%02d", modeLabel(m.mode), m.program + 1, m.programCount);
  else snprintf(sub, sizeof sub, "%s", modeLabel(m.mode));
  text(g, 140, 22 + np, sub, 1, hex(0x8D86B0), 0);
  for (int s = 0; s < 16; ++s) {
    bool cur = m.playing && s == (m.step & 15);
    Col col = cur ? kWhite : ((s & 3) == 0 ? hex(0x4A4470) : hex(0x2A2644));
    g.fillRect(93 + s * 6, 32, 4, 2, col);
  }

  // FX latch
  {
    int pr = pressOf(c, B_FX);
    bool on = m.fxArmed;
    Col fc = on ? (c.blink(360) ? kYellow : hex(0xFFE88A)) : mix(p.btn, kYellow, flashOf(c, B_FX) * 0.8f);
    cap(c, 234, 2, 40, 31, 8, fc, on ? 2 : pr);
    int oy = on ? 2 : (pr > 0 ? pr : 0);
    text(g, 254, 2 + 9 + oy, "FX", 2, on ? kDark : p.ink, 0);
  }
  // REC (mic sampling)
  {
    int pr = pressOf(c, B_REC);
    cap(c, 278, 2, 40, 31, 8, mix(p.btn, kRed, flashOf(c, B_REC) * 0.8f), pr);
    int oy = pr > 0 ? pr : 0;
    g.fillCircle(298, 2 + 11 + oy, 6, kRed);
    text(g, 298, 2 + 21 + oy, "REC", 1, p.dim, 0);
  }
}

// ------------------------------------------------------------------------------------------------ rail
static void drawRail(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  const Pal& p = c.p;
  g.fillRect(0, kBarH, kRailW, kH - kBarH, p.bg);
  for (int i = 0; i < 4; ++i) {
    const char* lab = m.ringLabel[i] ? m.ringLabel[i] : "";
    if (!lab[0]) continue;
    Btn b = (Btn)(B_SOFT0 + i);
    int y = kBarH + 50 * i;
    bool on = m.ringActive[i];
    bool recLamp = on && (!strcmp(lab, "REC") || (!strcmp(lab, "LOOP") && m.loopRec) || !strcmp(lab, "CANCEL"));
    Col fc = on ? (recLamp ? (c.blink(400) ? kRed : hex(0xFF8A94)) : c.acc) : mix(p.btn, c.acc, flashOf(c, b) * 0.8f);
    int pr = pressOf(c, b);
    int dn = on ? 1 : 0;
    if (pr > 0) dn = pr;
    else if (pr < 0 && !on) dn = pr;
    cap(c, 3, y + 3, 38, 40, 9, fc, dn);
    int oy = y + 3 + (dn > 0 ? dn : 0);
    Col ink = on ? kDark : p.ink;
    softIcon(c, lab, 22, oy + 15, ink, fc);
    text(g, 22, oy + 29, lab, 1, on ? kDark : p.dim, 0);
    // LOOP: where the loop is + how many layers it holds
    if (!strcmp(lab, "LOOP") && (m.loopPlay || m.loopRec)) {
      int w = (int)(clamp01(m.loopPos) * 30.f + 0.5f);
      g.fillRect(7, oy + 37, 30, 2, mix(fc, kDark, 0.35f));
      g.fillRect(7, oy + 37, w, 2, on ? kDark : c.acc);
      for (int k = 0; k < m.loopLayers && k < 4; ++k) g.fillRect(7 + k * 4, oy + 3, 3, 3, on ? kDark : c.acc);
    }
  }
}

// ------------------------------------------------------------------------------------------------ toast + FX frame
static void drawToast(Ctx& c) {
  const UiModel& m = c.m;
  if (!m.toast || !m.toast[0] || m.nowMs < m.toastMs) return;
  uint32_t age = m.nowMs - m.toastMs;
  if (age >= 900) return;
  int w = textW(m.toast, 2) + 22;
  int x = kPlayX + (kPlayW - w) / 2;
  // drops in under the bar, bounces once, sinks back at the end
  int y = kPlayY + 8;
  if (age < 90) y = kPlayY + 1 + (int)(7.f * easeOut(age / 90.f));
  else if (age < 150) y += 3;
  else if (age > 840) y -= (int)((age - 840) * 0.12f);
  cap(c, x, y, w, 22, 11, c.acc, 0, 3);
  text(c.g, x + w / 2, y + 4, m.toast, 2, kDark, 0);
}

static void drawFxFrame(Ctx& c) {
  const UiModel& m = c.m;
  if (!m.fxArmed) return;
  Gfx& g = c.g;
  // a yellow frame around the surface + the FX name; the finger moves a yellow cross hair
  Col y = c.blink(360) ? kYellow : hex(0xC79A10);
  g.fillRect(kPlayX, kPlayY, kPlayW, 3, y);
  g.fillRect(kPlayX, kH - 3, kPlayW, 3, y);
  g.fillRect(kPlayX, kPlayY, 3, kPlayH, y);
  g.fillRect(kW - 3, kPlayY, 3, kPlayH, y);
  char b[20];
  snprintf(b, sizeof b, "FX %s", m.fxName ? m.fxName : "");
  int w = textW(b, 1) + 10;
  g.fillRoundRect(kW - w - 6, kH - 18, w, 13, 4, kYellow);
  text(g, kW - 6 - w / 2, kH - 15, b, 1, kDark, 0);
  if (m.fxActive) {
    int px = playPx(m.fxX), py = playPy(1.f - m.fxY);
    g.fillRect(kPlayX + 3, py - 1, kPlayW - 6, 3, kYellow);
    g.fillRect(px - 1, kPlayY + 3, 3, kPlayH - 6, kYellow);
    g.fillCircle(px, py, 11, kDark);
    g.fillCircle(px, py, 8, kYellow);
  }
}

// ------------------------------------------------------------------------------------------------ entry
void render(Gfx& g, const UiModel& m) {
  Ctx c(g, m);
  switch (screenOf(m)) {
    case SCR_REC: drawRec(c); return;
    case SCR_HELP: drawHelp(c); return;
    case SCR_MENU: drawMenu(c); return;
    case SCR_HOME: drawHome(c); return;
    default: break;
  }
  {
    SectionScope s(g, SEC_PLAY);
    drawSurface(c);
    drawFxFrame(c);
  }
  {
    SectionScope s(g, SEC_RING);
    drawBar(c);
    drawRail(c);
  }
  drawToast(c);
}

}  // namespace s3
}  // namespace cw
