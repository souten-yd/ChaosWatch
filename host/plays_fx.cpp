// Effects of the STEP / HARP / KALIMBA faces: how much of the picture they change, and what they look like.
//   plays_fx stats            changed 16x16 tiles (of 900) and drawing calls per frame, per mode x scene x theme, from the REAL App
//                             through TileGfx (the same retained-mode path as the watch). Exit code 1 when a budget is exceeded.
//   plays_fx frames <outdir>  <scene>_<theme>_<nnn>.ppm sequences (30 fps) + <still>_<theme>.ppm at the moments worth a look
//                             (host/tools/plays_fx_previews.py turns them into PNGs, sheets and GIFs)
// Scenes: idle (nothing happens), play (STEP running), touch (single taps / plucks), swipe (HARP glissando), chord (two fingers /
// TRIAD). The script of every scene is the same for every theme.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "gfx/TileGfx.h"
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
  std::function<void(const char*)> onFrame;  // called after every frame with the current label ("" = not counted)
  const char* label = "";
  void init() { e.init(); app.init(&e, &plat); }
  void audio() {
    carry += kSampleRate / 30.0; int n = (int)carry; carry -= n; int16_t b[kBlock];
    while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); n -= c; }
  }
  void frame(bool touch, int x, int y) {
    app.onTouch(touch, x, y); app.update(ms); ms += 33; audio();
    if (onFrame) onFrame(label);
  }
  void frame2(int x1, int y1, int x2, int y2) {
    App::TouchPt p[2]; int n = 0;
    if (x1 >= 0) p[n++] = {0, x1, y1};
    if (x2 >= 0) p[n++] = {1, x2, y2};
    app.onTouches(p, n); app.update(ms); ms += 33; audio();
    if (onFrame) onFrame(label);
  }
  void run(int frames, bool t = false, int x = 233, int y = 233) { for (int f = 0; f < frames; ++f) frame(t, x, y); }
  void tap(int x, int y, int hold = 3, int rest = 2) { run(hold, true, x, y); run(rest); }
  void key(Key k) { app.onKey(k, true); run(2); app.onKey(k, false); run(2); }
  void ring(int i) { static const int px[4] = {233, 451, 233, 15}, py[4] = {15, 233, 451, 233}; tap(px[i], py[i]); }
  void toMode(Mode m) { for (int i = 0; i < 12 && app.model().mode != m; ++i) key(Key::B); }
  const UiModel& m() const { return app.model(); }
};
static void cellXY(int step, int row, int& x, int& y) {
  float r = layout::kStepHubR + (row + 0.5f) * layout::kStepRowH, a = (layout::stepStartDeg(step) + layout::kStepDeg * 0.5f) * 3.14159265f / 180.f;
  x = (int)lroundf(layout::kCX + r * cosf(a)); y = (int)lroundf(layout::kCY + r * sinf(a));
}
static int harpX(int s) { return (int)lroundf(layout::harpStringX(s)); }
static void kalXY(int rank, int& x, int& y, int dy = 30) { int w, h; layout::kalimbaKeyRect(rank, x, y, w, h); x += w / 2; y += dy; }

// The script. `mark(name)` is called at the moments a still is worth taking.
static void script(Rig& r, const std::function<void(const char*)>& mark) {
  auto L = [&](const char* l) { r.label = l; };
  r.run(9); r.e.loopCmd(2);
  // ---------------- STEP
  r.toMode(Mode::STEP);
  for (int i = 0; i < 40 && strcmp(r.m().programName, "PLUCK"); ++i) r.key(Key::A);
  r.run(30);
  L("step idle"); r.run(45);
  L("step touch");
  static const int rows[16] = {0, -1, 2, 4, -1, 5, 3, -1, 5, 4, -1, 4, 2, -1, 1, 3};
  for (int s = 0; s < 16; ++s) if (rows[s] >= 0) {
    int x, y; cellXY(s, rows[s], x, y);
    r.run(2, true, x, y); if (s == 8) mark("step_place");
    r.run(2, true, x, y); r.run(5);
  }
  L(""); r.run(30);
  L("step idle"); r.run(45);
  L(""); r.ring(0);
  L("step play");
  for (int i = 0; i < 200 && r.m().stepPos != 3; ++i) r.run(1);
  r.run(3); mark("step_hit");
  for (int i = 0; i < 200 && r.m().stepPos != 0; ++i) r.run(1);
  r.run(3); mark("step_lap");
  r.run(150);
  L("step play+touch");
  { int x, y; cellXY(10, 1, x, y); r.tap(x, y, 3, 20); cellXY(1, 3, x, y); r.tap(x, y, 3, 20); }
  L(""); r.ring(0); r.run(20);
  // ---------------- HARP
  r.toMode(Mode::HARP);
  r.run(40);
  L("harp idle"); r.run(45);
  L("harp touch");
  for (int s : {2, 5, 8, 10}) { r.run(4, true, harpX(s), 200 + s * 8); r.run(2); if (s == 5) mark("harp_pluck"); r.run(12); }
  L(""); r.run(30);
  L("harp swipe");
  for (int f = 0; f < 13; ++f) { r.frame(true, 50 + f * 30, 270 - f * 6); if (f == 9) mark("harp_gliss"); }
  r.run(6);
  for (int f = 0; f < 13; ++f) r.frame(true, 420 - f * 30, 190 + f * 5);
  r.run(24);
  L(""); r.run(30);
  r.ring(1); r.ring(1); r.run(40);  // chord harp: I -> IV
  L("harp chord");
  for (int k = 0; k < 3; ++k) {
    for (int f = 0; f < 4; ++f) { r.frame2(harpX(3 + k), 215, harpX(6 + k), 250); if (k == 1 && f == 2) mark("harp_chord"); }
    r.frame2(-1, -1, -1, -1); r.run(14);
  }
  L(""); r.run(30);
  // ---------------- KALIMBA
  r.toMode(Mode::KALIMBA);
  r.run(40);
  L("kalimba idle"); r.run(45);
  L("kalimba touch");
  for (int rk : {0, 3, 6, 9, 1}) { int x, y; kalXY(rk, x, y, rk == 6 ? 12 : 60); r.run(3, true, x, y); r.run(1, true, x, y); r.run(3); if (rk == 3) mark("kalimba_pluck"); r.run(10); }
  L(""); r.run(30);
  L("kalimba chord");
  for (int k = 0; k < 3; ++k) {  // two fingers
    int xa, ya, xb, yb; kalXY(k, xa, ya); kalXY(k + 4, xb, yb);
    for (int f = 0; f < 4; ++f) r.frame2(xa, ya, xb, yb);
    r.frame2(-1, -1, -1, -1); r.run(14);
  }
  L(""); r.ring(1); r.run(40);  // TRIAD
  L("kalimba chord");
  for (int rk : {0, 2, 4}) {
    int x, y; kalXY(rk, x, y, 20);
    r.run(4, true, x, y); if (rk == 2) mark("kalimba_chord");
    r.run(3, true, x, y); if (rk == 2) mark("kalimba_bloom");
    r.run(16);
  }
  L(""); r.run(10);
}

struct Acc { double tiles = 0, calls = 0; long n = 0; int mx = 0; };

static int stats() {
  static const char* kScenes[] = {"step idle", "step touch", "step play", "step play+touch", "harp idle", "harp touch", "harp swipe", "harp chord",
                                  "kalimba idle", "kalimba touch", "kalimba chord"};
  std::map<std::string, Acc> acc[(int)Theme::COUNT];
  for (int th = 0; th < (int)Theme::COUNT; ++th) {
    Rig r; r.init();
    SoftGfx target(466, 466);
    TileGfx tile(target);
    static std::vector<char> cmdMem(TileGfx::kCmdBytes * 6000);
    tile.setCommandBuffer(cmdMem.data(), 6000);
    r.onFrame = [&](const char* label) {
      UiModel m = r.app.model(); m.theme = (Theme)th;
      tile.frame([&] { renderUi(tile, m); });
      if (!label[0]) return;
      const auto& st = tile.stats();
      Acc& a = acc[th][label];
      uint32_t c = 0; for (int i = 0; i < TileGfx::P_COUNT; ++i) c += st.calls[i];
      a.tiles += st.dirtyTiles; a.calls += c; ++a.n; a.mx = std::max(a.mx, st.dirtyTiles);
    };
    script(r, [](const char*) {});
  }
  int fail = 0;
  std::string over;
  printf("changed 16x16 tiles per frame (of %d): avg/max per theme, then all themes;  calls = drawing calls per frame (avg of the themes)\n", TileGfx::kTiles);
  printf("%-16s", "scene");
  for (int th = 0; th < (int)Theme::COUNT; ++th) printf(" %9.9s", kTheme[th]);
  printf(" |   avg  max | calls\n");
  for (const char* sc : kScenes) {
    printf("%-16s", sc);
    double sum = 0, calls = 0; long n = 0; int mx = 0;
    for (int th = 0; th < (int)Theme::COUNT; ++th) {
      const Acc& a = acc[th][sc];
      printf(" %5.0f/%3d", a.n ? a.tiles / a.n : 0, a.mx);
      sum += a.tiles; calls += a.calls; n += a.n; mx = std::max(mx, a.mx);
      // budget: avg 120, max 300. PAPER re-draws its wobbly bezel 4x a second (about 250 tiles on that frame, with nothing going on):
      // a theme whose own idle frame is that heavy may add 110 tiles to it (lighting three tines alone adds 75)
      const Acc& idle = acc[th][std::string(sc).substr(0, std::string(sc).find(' ')) + " idle"];
      int maxOk = std::max(300, idle.mx + 110);
      if (a.n && (a.tiles / a.n > 120 || a.mx > maxOk)) { ++fail; over += std::string(" ") + sc + "/" + kTheme[th]; }
    }
    printf(" | %5.1f  %3d | %5.0f\n", n ? sum / n : 0, mx, n ? calls / n : 0);
  }
  if (fail) printf("plays_fx: %d scene x theme over the budget (avg 120 / max 300 tiles):%s\n", fail, over.c_str());
  else printf("plays_fx: every scene within the budget (avg 120 / max 300 tiles; max = idle + 110 where the idle face itself is heavier)\n");
  return fail ? 1 : 0;
}

static int frames(const std::string& out, int argc, char** argv) {
  for (int th = 0; th < (int)Theme::COUNT; ++th) {
    bool seq = false;  // sequences only for the themes named on the command line (all = every theme)
    for (int i = 3; i < argc; ++i) if (!strcmp(argv[i], kTheme[th]) || !strcmp(argv[i], "all")) seq = true;
    Rig r; r.init();
    std::map<std::string, int> count;
    auto render = [&](const std::string& name) {
      UiModel m = r.app.model(); m.theme = (Theme)th; m.toast = "";
      SoftGfx g(466, 466);
      g.fillScreen(0);
      renderUi(g, m);
      g.savePPM((out + "/" + name + ".ppm").c_str());
    };
    r.onFrame = [&](const char* label) {
      if (!seq || !label[0]) return;
      std::string l = label;
      std::replace(l.begin(), l.end(), ' ', '-');
      char b[160];
      snprintf(b, sizeof b, "seq_%s_%s_%03d", l.c_str(), kTheme[th], count[l]++);
      render(b);
    };
    script(r, [&](const char* name) { render(std::string(name) + "_" + kTheme[th]); });
  }
  return 0;
}

int main(int argc, char** argv) {
  if (argc >= 3 && !strcmp(argv[1], "frames")) return frames(argv[2], argc, argv);
  return stats();
}
