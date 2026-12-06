// ChaosWatch - CoreS3 native UI: the panels (HOME, SETUP, HELP, recording).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui/s3/S3Draw.h"

namespace cw {
namespace s3 {

using namespace ui;

// The bar at the bottom of SETUP and HELP: [< left] [mid] [right >] (B_PGPREV / B_CLOSE / B_PGNEXT).
void drawBottomBar(Ctx& c, const char* left, const char* mid, const char* right) {
  Gfx& g = c.g;
  static const Btn ids[3] = {B_PGPREV, B_CLOSE, B_PGNEXT};
  const char* labs[3] = {left, mid, right};
  for (int i = 0; i < 3; ++i) {
    Rect r;
    buttonRect(SCR_HELP, ids[i], r);
    int pr = pressOf(c, ids[i]);
    Col fc = i == 1 ? c.acc : mix(c.p.btn, c.acc, flashOf(c, ids[i]) * 0.8f);
    cap(c, r.x + 3, r.y + 3, r.w - 6, r.h - 10, 9, fc, pr, 4);
    int oy = r.y + 3 + (pr > 0 ? pr : 0) + (r.h - 10) / 2;
    Col ink = i == 1 ? kDark : c.p.ink;
    int tw = textW(labs[i], 2);
    if (i == 0) { chevron(g, r.x + r.w / 2 - tw / 2 - 10, oy, -1, 6, ink); text(g, r.x + r.w / 2 + 6, oy - 7, labs[i], 2, ink, 0); }
    else if (i == 2) { text(g, r.x + r.w / 2 - 6, oy - 7, labs[i], 2, ink, 0); chevron(g, r.x + r.w / 2 + tw / 2 + 10, oy, 1, 6, ink); }
    else text(g, r.x + r.w / 2, oy - 7, labs[i], 2, ink, 0);
  }
}

// ------------------------------------------------------------------------------------------------ HOME
void drawHome(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  const Pal& p = c.p;
  g.fillScreen(p.bg);
  // header: the face, the name, key / scale / tempo, battery, close
  face(c, 4, 3, 46, 33, c.acc, 0);
  text(g, 58, 6, "CHAOSWATCH", 2, p.ink);
  char b[40];
  snprintf(b, sizeof b, "%s %s  %d BPM", m.keyName ? m.keyName : "", m.scaleName ? m.scaleName : "", (int)(m.bpm + 0.5f));
  text(g, 58, 26, b, 1, p.dim);
  {
    int bx = 222, by = 9, pct = m.batteryPct < 0 ? 0 : (m.batteryPct > 100 ? 100 : m.batteryPct);
    Col bc = pct <= 15 ? kRed : p.dim;
    g.drawRoundRect(bx, by, 26, 13, 3, bc);
    g.fillRect(bx + 26, by + 4, 2, 5, bc);
    g.fillRect(bx + 2, by + 2, 22 * pct / 100, 9, m.charging ? kLime : bc);
    snprintf(b, sizeof b, "%d%%", pct);
    text(g, bx + 13, 26, b, 1, p.dim, 0);
  }
  {
    Rect r;
    buttonRect(SCR_HOME, B_HOMECLOSE, r);
    int pr = pressOf(c, B_HOMECLOSE);
    cap(c, r.x + 4, r.y + 3, r.w - 8, r.h - 12, 9, p.btn, pr);
    cross(g, r.x + r.w / 2, r.y + 3 + (pr > 0 ? pr : 0) + (r.h - 12) / 2, 6, 3, p.ink);
  }
  // six mode tiles
  for (int i = 0; i < 6; ++i) {
    Btn id = (Btn)(B_MODE0 + i);
    Rect r;
    buttonRect(SCR_HOME, id, r);
    Col col = accentOf((Mode)i);
    bool cur = (int)m.mode == i;
    int pr = pressOf(c, id);
    Col fc = mix(col, kWhite, flashOf(c, id) * 0.7f);
    cap(c, r.x + 2, r.y + 2, r.w - 4, r.h - 9, 12, fc, pr, 5);
    int oy = r.y + 2 + (pr > 0 ? pr : 0);
    if (cur) {  // the mode you are in: a double ring, its icon dances on the beat
      g.drawRoundRect(r.x + 5, oy + 3, r.w - 10, r.h - 15, 10, kDark);
      g.drawRoundRect(r.x + 6, oy + 4, r.w - 12, r.h - 17, 9, kDark);
    }
    modeIcon(c, (Mode)i, r.x + r.w / 2, oy + 26, kDark, fc, cur && c.kick > 0.5f ? 2 : 0);
    text(g, r.x + r.w / 2, oy + 48, modeLabel((Mode)i), 2, kDark, 0);
  }
  // SETUP / HELP
  static const Btn ids[2] = {B_SETUP, B_HELP};
  static const char* const labs[2] = {"SETUP", "HELP"};
  for (int i = 0; i < 2; ++i) {
    Rect r;
    buttonRect(SCR_HOME, ids[i], r);
    int pr = pressOf(c, ids[i]);
    cap(c, r.x + 3, r.y + 3, r.w - 6, r.h - 10, 9, mix(p.btn, c.acc, flashOf(c, ids[i]) * 0.8f), pr, 4);
    int oy = r.y + 3 + (pr > 0 ? pr : 0) + (r.h - 10) / 2;
    int cx = r.x + r.w / 2;
    if (i == 0) {  // a slider knob
      g.fillRect(cx - 52, oy - 1, 20, 3, p.ink);
      g.fillCircle(cx - 37, oy, 5, p.ink);
    } else {
      g.fillCircle(cx - 40, oy, 8, p.ink);
      text(g, cx - 39, oy - 3, "?", 1, p.btn, 0);
    }
    text(g, cx + 6, oy - 7, labs[i], 2, p.ink, 0);
  }
}

// ------------------------------------------------------------------------------------------------ SETUP
void drawMenu(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  const Pal& p = c.p;
  g.fillScreen(p.bg);
  int pages = menuPages(m.menuCount), page = m.s3Page < pages ? m.s3Page : pages - 1;
  text(g, 8, 6, "SETUP", 2, p.ink);
  for (int i = 0; i < pages; ++i) {  // page lamps
    int x = kW - 10 - (pages - i) * 16;
    if (i == page) g.fillRoundRect(x, 8, 12, 10, 4, c.acc);
    else g.drawRoundRect(x, 8, 12, 10, 4, p.dim);
  }
  for (int i = 0; i < kMenuPerPage; ++i) {
    int row = page * kMenuPerPage + i;
    if (row >= m.menuCount) break;
    Btn id = (Btn)(B_CELL0 + i);
    Rect r;
    buttonRect(SCR_MENU, id, r);
    const char* lab = m.menu[row].label ? m.menu[row].label : "";
    const char* val = m.menu[row].value ? m.menu[row].value : "";
    bool armed = !strcmp(val, "SURE?") || (val[0] == '-' && val[1] == '>');
    bool danger = !strcmp(val, "TAP") || armed;         // needs a second tap
    bool action = danger || !strcmp(val, "OPEN");
    int pr = pressOf(c, id);
    Col fc = armed ? (c.blink(300) ? kRed : hex(0xFF8A94)) : mix(p.btn, c.acc, flashOf(c, id) * 0.6f);
    cap(c, r.x + 3, r.y + 2, r.w - 6, r.h - 8, 8, fc, pr, 3);
    int oy = r.y + 2 + (pr > 0 ? pr : 0);
    Col ink = armed ? kDark : p.ink;
    if (action) {
      if (danger && !armed) g.fillRoundRect(r.x + 7, oy + 5, 5, r.h - 18, 2, kRed);
      text(g, r.x + r.w / 2, oy + 5, lab, 1, armed ? kDark : p.dim, 0);
      text(g, r.x + r.w / 2, oy + 16, armed && val[0] == '-' ? val + 2 : val, 2, armed ? kDark : (danger ? c.onSurf(kRed) : c.accText), 0);
    } else {
      chevron(g, r.x + 16, oy + 18, -1, 5, p.dim);
      chevron(g, r.x + r.w - 16, oy + 18, 1, 5, p.dim);
      text(g, r.x + r.w / 2, oy + 5, lab, 1, p.dim, 0);
      text(g, r.x + r.w / 2, oy + 16, val, textW(val, 2) <= r.w - 56 ? 2 : 1, ink, 0);
    }
  }
  drawBottomBar(c, "PAGE", "DONE", "PAGE");
}

// ------------------------------------------------------------------------------------------------ HELP
void drawHelp(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  const Pal& p = c.p;
  g.fillScreen(p.bg);
  // title cap in the colour of the page's mode (pages 0..5 = the modes, then SETUP)
  Col col = m.helpPage >= 0 && m.helpPage < 6 ? accentOf((Mode)m.helpPage) : p.btn;
  const char* title = m.helpTitle ? m.helpTitle : "";
  int tw = textW(title, 2) + 24;
  cap(c, 6, 3, tw, 22, 9, col, 0, 3);
  text(g, 6 + tw / 2, 7, title, 2, m.helpPage < 6 ? kDark : p.ink, 0);
  char b[32];
  snprintf(b, sizeof b, "HELP %d/%d", m.helpPage + 1, m.helpPages);
  text(g, kW - 8, 11, b, 1, p.dim, 1);
  // lines: the word before the first double space is the "what", the rest the "how"
  for (int i = 0; i < m.helpLineCount && i < kHelpLines; ++i) {
    const char* s = m.helpLine[i] ? m.helpLine[i] : "";
    int y = 36 + i * 23;
    const char* gap = strstr(s, "  ");
    if (gap && gap - s <= 8) {
      char head[10];
      int n = (int)(gap - s);
      memcpy(head, s, (size_t)n);
      head[n] = 0;
      while (*gap == ' ') ++gap;
      text(g, 8, y, head, 2, c.onSurf(col == p.btn ? c.acc : col));
      text(g, 8 + 6 * 12, y, gap, 2, p.ink);
    } else {
      text(g, 8, y, s, 2, p.ink);
    }
  }
  drawBottomBar(c, "BACK", "DONE", "NEXT");
}

// ------------------------------------------------------------------------------------------------ recording
void drawRec(Ctx& c) {
  Gfx& g = c.g;
  const UiModel& m = c.m;
  const Pal& p = c.p;
  g.fillScreen(p.bg);
  text(g, kW / 2, 10, "RECORDING", 2, c.onSurf(kRed), 0);
  // the mic's level as a red blob that breathes; the face listens with wide eyes in the middle
  int cx = kW / 2, cy = 110;
  g.drawCircle(cx, cy, 74, p.line);
  g.drawCircle(cx, cy, 73, p.line);
  int r = 34 + (int)(clamp01(m.recLevel) * 36.f);
  g.fillCircle(cx, cy, r, mix(p.bg, kRed, 0.45f));
  g.fillCircle(cx, cy, r - 6, kRed);
  g.fillCircle(cx - 11, cy - 4, 8, kWhite);
  g.fillCircle(cx + 11, cy - 4, 8, kWhite);
  g.fillCircle(cx - 11, cy - 4, 4, kDark);
  g.fillCircle(cx + 11, cy - 4, 4, kDark);
  int mh = 3 + (int)(clamp01(m.recLevel) * 9.f);
  g.fillRoundRect(cx - 6, cy + 12 - mh / 2, 13, mh, 2, kDark);
  // length so far, of the 6 s there are
  float secs = clamp01(m.recProgress) * 6.f;
  char b[16];
  snprintf(b, sizeof b, "%d.%d S", (int)secs, (int)(secs * 10.f) % 10);
  text(g, 20, 100, b, 2, p.ink);
  text(g, kW - 20, 100, "6.0 S", 2, p.dim, 1);
  g.fillRoundRect(20, 196, kW - 40, 12, 6, p.light ? p.line : p.btn);
  int w = (int)(clamp01(m.recProgress) * (kW - 40));
  if (w > 11) g.fillRoundRect(20, 196, w, 12, 6, kRed);
  if (c.blink(700)) text(g, kW / 2, 218, "TAP TO STOP", 2, p.ink, 0);
}

}  // namespace s3
}  // namespace cw
