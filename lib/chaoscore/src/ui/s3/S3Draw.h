// ChaosWatch - CoreS3 native UI: internal drawing toolkit shared by S3Render / S3Modes / S3Panels.
#pragma once
#include "ui/UiCore.h"
#include "ui/s3/S3Layout.h"
#include "ui/s3/S3Ui.h"

namespace cw {
namespace s3 {

using ui::Col;
using ui::hex;
using ui::mix;

struct Pal {
  Col bg;       // bar / rail / panel background
  Col surf;     // play surface
  Col surf2;    // lanes, wells on the surface
  Col line;     // thin lines / dots on the surface
  Col ink;      // main text
  Col dim;      // secondary text
  Col btn;      // idle cap
  Col screen;   // the sound-name window
  bool light;   // DAY: caps get an ink outline and an ink side wall
};
constexpr Col kDark = hex(0x14101F);    // text on bright caps (both skins)
constexpr Col kWhite = 0xFFFF;
constexpr Col kRed = hex(0xFF4050), kYellow = hex(0xFFD23F), kPink = hex(0xFF3D8B), kOrange = hex(0xFF8A1F), kLime = hex(0x8EE02A),
              kCyan = hex(0x27D3F5), kViolet = hex(0xA66BFF);

const Pal& palOf(const UiModel& m);
Col accentOf(Mode md);
const char* modeLabel(Mode md);

struct Ctx {
  Gfx& g;
  const UiModel& m;
  const Pal& p;
  Col acc;      // the mode's colour
  Col accText;  // the same, readable as text on the surface (darker on DAY)
  uint32_t t;   // ms
  float kick;   // 1 on the beat -> 0 (0 when nothing plays)
  float level;  // output level 0..1
  Ctx(Gfx& g, const UiModel& m);
  bool blink(uint32_t periodMs) const { return (t % periodMs) < periodMs / 2; }
  Col side(Col face) const { return p.light ? p.ink : mix(face, 0x0000, 0.52f); }
  Col onSurf(Col c) const { return p.light ? mix(c, p.ink, 0.46f) : c; }  // an accent used as text / thin line on the surface
};

// ---- caps ----
// A cap: face (x, y, w, h) at rest on a side wall `lift` px tall below it. press > 0 pushes the face down (max lift), < 0 lifts it.
void cap(Ctx& c, int x, int y, int w, int h, int r, Col face, int press = 0, int lift = 3);
int pressOf(const Ctx& c, Btn b);        // 3 while a finger is on it, then a short spring back (-1), 0 at rest
float flashOf(const Ctx& c, Btn b);      // 1 at the press -> 0 after 180 ms
void text(Gfx& g, int x, int y, const char* s, int sc, Col col, int align = -1);  // 5x7 pixel font, y = top; align -1 / 0 / 1
int textW(const char* s, int sc);

// ---- pictures ----
void softIcon(Ctx& c, const char* label, int cx, int cy, Col col, Col bg);   // icon of a rail button (by its label)
void modeIcon(Ctx& c, Mode md, int cx, int cy, Col col, Col bg, int bob = 0);  // 36 px icon of a mode (HOME tiles)
void trackIcon(Ctx& c, int track, int cx, int cy, Col col);                   // 14 px icon of a GRID track
void face(Ctx& c, int x, int y, int w, int h, Col body, int press);          // the FACE (cap with eyes and a mouth)
void chevron(Gfx& g, int cx, int cy, int dir, int s, Col col);               // dir -1 = "<", +1 = ">"
void cross(Gfx& g, int cx, int cy, int s, int w, Col col);

// ---- screens (S3Modes.cpp / S3Panels.cpp) ----
void drawSurface(Ctx& c);   // the mode's play surface (276 x 200)
void drawHome(Ctx& c);
void drawMenu(Ctx& c);
void drawHelp(Ctx& c);
void drawRec(Ctx& c);
void drawBottomBar(Ctx& c, const char* left, const char* mid, const char* right);

}  // namespace s3
}  // namespace cw
