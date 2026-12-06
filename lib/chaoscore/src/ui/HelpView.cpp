// ChaosWatch UI - HELP overlay: the how-to pages (one per mode). One layout for every theme; only the
// colour set differs (HelpPal). Text is the 5x7 pixel font at scale 2.4 (about 17 px tall glyphs on the
// 466 px face), <= 22 characters per line, so it reads on the round panel from arm's length.
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

struct HelpPal { Col bg, panel, line, dim, ink, accent, hot; };

HelpPal helpPal(Theme t) {
  switch (t) {
    case Theme::CALC:
      return {hex(0xE8DFC8), hex(0xFDFBF3), hex(0xAEA286), hex(0x8A8068), hex(0x3A352C), hex(0xF2711C), hex(0x9C4208)};
    case Theme::GAMEWATCH:
      return {hex(0xB3BFA6), hex(0xBECAB2), hex(0x6F7C6A), hex(0x56634F), hex(0x1B2620), hex(0x1B2620), hex(0x33442F)};
    case Theme::NEON:
      return {0x0000, hex(0x1A1440), hex(0x2B2168), hex(0x8A7BD0), hex(0xFFFFFF), hex(0x22E8FF), hex(0xFF2E88)};
    case Theme::BLUEPRINT:
      return {hex(0x0A2342), hex(0x12325A), hex(0x1B4678), hex(0x7FA9D0), hex(0xEAF4FF), hex(0x7AD8FF), hex(0xFFD866)};
    case Theme::VAPOR: case Theme::TERMINAL: case Theme::PAPER: case Theme::AURORA: case Theme::CANDY: {
      HelpPal h;
      styledHelpColors(t, h.bg, h.panel, h.line, h.dim, h.ink, h.accent, h.hot);
      return h;
    }
    case Theme::SEGMENT:
    default:
      return {0x0000, hex(0x1a1d24), hex(0x2a2e38), hex(0x8A909C), hex(0xEEF4FF), hex(0x19E3FF), hex(0xFFE21A)};
  }
}

}  // namespace

void renderHelp(const Frame& f) {
  Gfx& g = f.g; const UiModel& m = f.m;
  HelpPal p = helpPal(m.theme);
  g.fillScreen(p.bg);
  circ(g, CX, CY, 198, p.line);
  pixText(g, CX, 50, m.helpTitle ? m.helpTitle : "", 3.2f, p.accent, 0);
  pixText(g, CX, 80, "HELP", 2, p.dim, 0);
  const float sc = 2.4f, gap = 14.f;
  int n = m.helpLineCount < kHelpLines ? m.helpLineCount : kHelpLines;
  float y = 106.f;
  for (int i = 0; i < n; ++i, y += 30.f) {
    const char* s = m.helpLine[i] ? m.helpLine[i] : "";
    const char* sp = strstr(s, "  ");  // two spaces split "key" from "what it does"
    char key[24] = {};
    const char* rest = s;
    if (sp && sp - s < 23) { memcpy(key, s, (size_t)(sp - s)); rest = sp + 2; while (*rest == ' ') ++rest; }
    else strncpy(key, s, 23);
    float wl = pixWidth(key, sc), wr = sp ? pixWidth(rest, sc) : 0.f;
    float total = wl + (sp ? gap + wr : 0.f);
    float x = CX - total * 0.5f;
    pixText(g, x, y, key, sc, sp ? p.accent : p.ink, -1);
    if (sp) pixText(g, x + wl + gap, y, rest, sc, p.ink, -1);
  }
  if (m.helpPage < m.helpPages - 1) pixText(g, CX, 334, "EDGE: TOP RIGHT BOTTOM LEFT", 1.5f, p.dim, 0);
  for (int i = 0; i < m.helpPages; ++i) {
    float x = CX + (i - (m.helpPages - 1) * 0.5f) * 16.f;
    disc(g, x, 362, i == m.helpPage ? 5.f : 3.f, i == m.helpPage ? p.hot : p.line);
  }
  pixText(g, CX, 384, "TOUCH UP/DN OR YEL/BLU", 1.5f, p.dim, 0);
  pixText(g, CX, 402, "EDGE = BACK", 1.5f, p.dim, 0);
}

}  // namespace ui
}  // namespace cw
