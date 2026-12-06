// Screens of the STEP / HARP / KALIMBA modes in every theme, from the REAL App (touches in, model out), as PPM files:
//   plays_preview <outdir>      -> <scene>_<theme>.ppm   (host/tools/new_plays_previews.py turns them into PNGs and sheets)
// Scenes: step (playing, 16 steps), step8 (8 steps, stopped), harp (a swipe in progress), harpchord (chord harp IV), kalimba, marimba
// (TRIAD + SUS), menu (the longer settings list), help_step / help_harp / help_kalimba.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "ui/Ui.h"

using namespace cw;

static const char* kTheme[] = {"segment", "calc", "gamewatch", "neon", "blueprint", "vapor", "terminal", "paper", "aurora", "candy"};

struct Plat : Platform {
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  void vibrate(int, uint8_t) override {}
};
struct Rig {
  Engine e; App app; Plat plat; uint32_t ms = 1; double carry = 0;
  void init() { e.init(); app.init(&e, &plat); }
  void frame(bool touch, int x, int y) {
    app.onTouch(touch, x, y); app.update(ms); ms += 33;
    carry += kSampleRate / 30.0; int n = (int)carry; carry -= n; int16_t b[kBlock];
    while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); n -= c; }
  }
  void frame2(int x1, int y1, int x2, int y2) {
    App::TouchPt p[2]; int n = 0;
    if (x1 >= 0) p[n++] = {0, x1, y1};
    if (x2 >= 0) p[n++] = {1, x2, y2};
    app.onTouches(p, n); app.update(ms); ms += 33;
    carry += kSampleRate / 30.0; int k = (int)carry; carry -= k; int16_t b[kBlock];
    while (k > 0) { int c = k > kBlock ? kBlock : k; e.render(b, c); k -= c; }
  }
  void run(float s, bool t = false, int x = 233, int y = 233) { for (int f = 0, n = (int)(s * 30); f < n; ++f) frame(t, x, y); }
  void tap(int x, int y, float hold = 0.12f) { run(hold, true, x, y); run(0.07f); }
  void key(Key k) { app.onKey(k, true); run(0.05f); app.onKey(k, false); run(0.07f); }
  void ring(int i) { static const int px[4] = {233, 451, 233, 15}, py[4] = {15, 233, 451, 233}; tap(px[i], py[i]); }
  void toMode(Mode m) { for (int i = 0; i < 12 && app.model().mode != m; ++i) key(Key::B); }
  const UiModel& m() const { return app.model(); }
};
static void cellXY(int step, int row, int& x, int& y) {
  float r = layout::kStepHubR + (row + 0.5f) * layout::kStepRowH, a = (layout::stepStartDeg(step) + layout::kStepDeg * 0.5f) * 3.14159265f / 180.f;
  x = (int)lroundf(layout::kCX + r * cosf(a)); y = (int)lroundf(layout::kCY + r * sinf(a));
}
static void shot(const Rig& r, const std::string& out, const char* scene, bool toastOff = true) {
  for (int t = 0; t < (int)Theme::COUNT; ++t) {
    UiModel m = r.app.model();
    m.theme = (Theme)t;
    if (toastOff) m.toast = "";
    SoftGfx g(466, 466);
    g.fillScreen(0);
    renderUi(g, m);
    g.savePPM((out + "/" + scene + "_" + kTheme[t] + ".ppm").c_str());
  }
}

int main(int argc, char** argv) {
  std::string out = argc > 1 ? argv[1] : ".";
  // ---- STEP
  {
    Rig r; r.init(); r.run(0.3f); r.e.loopCmd(2);
    r.toMode(Mode::STEP);
    for (int i = 0; i < 40 && strcmp(r.m().programName, "PLUCK"); ++i) r.key(Key::A);
    static const int rows[16] = {0, -1, 2, 4, -1, 5, 3, -1, 5, 4, -1, 4, 2, -1, 1, 3};
    for (int s = 0; s < 16; ++s) if (rows[s] >= 0) { int x, y; cellXY(s, rows[s], x, y); r.tap(x, y); }
    r.ring(0);
    for (int i = 0; i < 400 && r.m().stepPos != 5; ++i) r.run(0.034f);
    shot(r, out, "step");
    r.ring(0);  // stop
    r.ring(2);  // 8 steps
    r.run(0.3f);
    shot(r, out, "step8");
  }
  // ---- HARP
  {
    Rig r; r.init(); r.run(0.3f); r.e.loopCmd(2);
    r.toMode(Mode::HARP);
    for (int f = 0; f < 8; ++f) r.frame(true, 60 + f * 28, 233);  // the finger is at the 8th string, the first ones fade
    shot(r, out, "harp");
    r.frame(false, 233, 233); r.run(2.f);
    r.ring(1); r.ring(1);  // chord harp: I -> IV
    r.tap((int)lroundf(layout::harpStringX(3)), 233, 0.1f);
    r.frame2((int)lroundf(layout::harpStringX(6)), 233, (int)lroundf(layout::harpStringX(9)), 233);
    r.frame2((int)lroundf(layout::harpStringX(6)), 233, (int)lroundf(layout::harpStringX(9)), 233);
    shot(r, out, "harpchord");
  }
  // ---- KALIMBA / MARIMBA
  {
    Rig r; r.init(); r.run(0.3f); r.e.loopCmd(2);
    r.toMode(Mode::KALIMBA);
    int xa, ya, wa, ha, xb, yb, wb, hb;
    layout::kalimbaKeyRect(2, xa, ya, wa, ha); layout::kalimbaKeyRect(5, xb, yb, wb, hb);
    r.frame2(xa + wa / 2, ya + 30, xb + wb / 2, yb + 30);
    r.frame2(xa + wa / 2, ya + 30, xb + wb / 2, yb + 30);
    shot(r, out, "kalimba");
    r.frame2(-1, -1, -1, -1); r.run(1.f);
    r.key(Key::A); r.ring(1); r.ring(2);  // MARIMBA, TRIAD, SUS
    layout::kalimbaKeyRect(0, xa, ya, wa, ha);
    r.frame(true, xa + wa / 2, ya + 40); r.frame(true, xa + wa / 2, ya + 40);
    shot(r, out, "marimba");
  }
  // ---- menu + help
  {
    Rig r; r.init(); r.run(0.3f);
    r.toMode(Mode::STEP);
    r.app.onKey(Key::A, true); r.app.onKey(Key::B, true); r.run(0.1f); r.app.onKey(Key::A, false); r.app.onKey(Key::B, false); r.run(0.1f);
    int row = -1;
    for (int i = 0; i < r.m().menuCount; ++i) if (!strcmp(r.m().menu[i].label, "STEP")) row = i;
    for (int i = 0; i < 40 && r.m().menuSel != row; ++i) r.key(Key::A);
    shot(r, out, "menu");
    const char* names[3] = {"step", "harp", "kalimba"};
    // HELP is the first row; it opens on the page of the current mode (STEP), yellow = next page
    for (int i = 0; i < 40 && r.m().menuSel != 0; ++i) r.key(Key::A);
    r.key(Key::B);
    for (int i = 0; i < 3; ++i) {
      for (int k = 0; k < 12 && r.m().helpPage != (int)Mode::STEP + i; ++k) r.key(Key::A);
      shot(r, out, (std::string("help_") + names[i]).c_str());
    }
  }
  return 0;
}
