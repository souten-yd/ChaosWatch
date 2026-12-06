// How much of the picture changes from one frame to the next in KAOS / SAMPLE / PADS (ctest tile_budget).
//
// WHY: the device redraws only the 16x16 tiles whose drawing calls changed (TileGfx). A screen where every theme animates a large
// part of the picture every frame (rotating rings, a moving figure, a sweeping radar ...) defeats that, and the frame costs ~80 ms
// (measured on the device 2026-12-06, NEON: KAOS 520 of 900 tiles changed per frame = 10.7 fps, SAMPLE 384 = 13.7 fps, PADS 190 = 19.4 fps
// even when nobody touches it; PIANO / GUITAR / GRID 24..58 tiles = 44..54 fps).
// The cost of a frame is about 1 call = 18 us + 1 Kpx = 77 us, and the changed tiles decide both what is redrawn and what is flushed.
//
// WHAT: for each of the 10 themes x {KAOS, SAMPLE, PADS} x {idle, touch, tail} this drives the real App for 30 fps frames and
// counts, per frame, the tiles whose calls changed (TileGfx::stats().dirtyTiles) and the drawing calls issued.
//   idle   no finger, the clock running (PADS: the sequencer position moves, nothing else should)
//   touch  a finger drawing a circle (KAOS / SAMPLE) or tapping pads in turn (PADS)
//   tail   the second after the finger lifts (sound dying away, trail fading)
// BUDGET (kBudget): an upper bound on the AVERAGE changed tiles per frame, with ~15% headroom over what the lightened renderers
// give now. The target that justified the work: touching KAOS / SAMPLE <= 200 tiles (30 fps), PADS idle <= 60. A theme that grows
// a new full-screen animation fails here instead of on the watch.
//   tile_budget            check the budgets (ctest)
//   tile_budget report     print the table and, per section of the picture, the tiles each one changes
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <stdlib.h>
#include <vector>
#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "gfx/TileGfx.h"
#include "ui/Ui.h"
#include "ui/UiCore.h"

using namespace cw;

struct Plat : Platform {
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  void vibrate(int, uint8_t) override {}
};

// Forwards only the calls of one section (or all) to a TileGfx, so each part of the picture can be counted on its own.
struct SecFilter : Gfx {
  Gfx& to; int want;
  SecFilter(Gfx& t, int w) : to(t), want(w) {}
  bool on() const { return want < 0 || sec_ == want; }
  int width() const override { return to.width(); }
  int height() const override { return to.height(); }
  void fillScreen(uint16_t c) override { if (on()) to.fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c) override { if (on()) to.drawPixel(x, y, c); }
  void drawLine(int a, int b, int c2, int d, uint16_t c) override { if (on()) to.drawLine(a, b, c2, d, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { if (on()) to.fillRect(x, y, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { if (on()) to.drawRect(x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { if (on()) to.fillRoundRect(x, y, w, h, r, c); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { if (on()) to.drawRoundRect(x, y, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { if (on()) to.drawCircle(x, y, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { if (on()) to.fillCircle(x, y, r, c); }
  void fillTriangle(int a, int b, int c2, int d, int e, int f, uint16_t c) override { if (on()) to.fillTriangle(a, b, c2, d, e, f, c); }
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override { if (on()) to.fillArc(x, y, r0, r1, a0, a1, c); }
};

static const char* kTheme[] = {"SEGMENT", "CALC", "GAMEWATCH", "NEON", "BLUEPRINT", "VAPOR", "TERMINAL", "PAPER", "AURORA", "CANDY"};
static const char* kSec[] = {"rest", "text", "ring", "play", "bg", "spectrum", "figure", "trail"};
static const char* kScene[] = {"idle", "touch", "tail", "playing"};
static const int kScenes = 4;
static const Mode kMode[] = {Mode::KAOS, Mode::SAMPLE, Mode::PADS};
static const char* kModeName[] = {"KAOS", "SAMPLE", "PADS"};

// Upper bound on the average changed tiles per frame [theme][mode][scene] (900 tiles = the whole screen).
// Filled from the measured table (see the report) with headroom; the targets are touch <= 200 for KAOS / SAMPLE and idle <= 60 for PADS.
#include "tile_budget_table.h"

static uint32_t kFrameMs = 33;
static int g_only = -1;  // report one theme only (debugging)
struct Result { double dirty = 0, calls = 0; double sec[SEC_COUNT] = {}; };

static Result run(int th, int mi, int sc, bool bySection) {
  Engine e; App app; Plat plat;
  e.init(); app.init(&e, &plat);
  SoftGfx target(466, 466);
  TileGfx all(target);
  std::vector<SoftGfx*> secT; std::vector<TileGfx*> secG;
  if (bySection) for (int i = 0; i < SEC_COUNT; ++i) { secT.push_back(new SoftGfx(466, 466)); secG.push_back(new TileGfx(*secT.back())); }
  uint32_t ms = 1; double carry = 0;
  int16_t blk[kBlock];
  Result r; int n = 0;
  auto frame = [&](bool touch, float x, float y, bool measure) {
    app.onTouch(touch, (int)x, (int)y); app.update(ms); ms += kFrameMs;
    carry += kSampleRate * kFrameMs / 1000.0;
    int k = (int)carry; carry -= k;
    while (k > 0) { int c = k > kBlock ? kBlock : k; e.render(blk, c); k -= c; }
    UiModel m = app.model(); m.theme = (Theme)th;
    all.frame([&] { renderUi(all, m); });
    if (bySection) for (int i = 0; i < SEC_COUNT; ++i) { SecFilter f(*secG[i], i); secG[i]->frame([&] { renderUi(f, m); }); }
    if (!measure) return;
    const auto& st = all.stats();
    uint32_t c = 0; for (int i = 0; i < TileGfx::P_COUNT; ++i) c += st.calls[i];
    r.dirty += st.dirtyTiles; r.calls += c; ++n;
    if (bySection) for (int i = 0; i < SEC_COUNT; ++i) r.sec[i] += secG[i]->stats().dirtyTiles;
  };
  auto key = [&](Key k) { app.onKey(k, true); frame(false, 0, 0, false); app.onKey(k, false); frame(false, 0, 0, false); };
  // App keeps a few switches in file-scope statics that survive App::init (HOLD, sequencer PLAY ...): bring them to the default so
  // that every run starts from the same state, whatever ran before
  auto press = [&](int y) { for (int i = 0; i < 4; ++i) frame(true, 233, y, false); frame(false, 0, 0, false); };
  if (app.model().holdOn) press(452);
  for (int i = 0; i < 6 && app.model().mode != kMode[mi]; ++i) key(Key::B);
  if (mi == 2 && app.model().ringActive[0]) press(14);
  // wake up: a first touch starts the party loop (as on the device), then let everything settle
  for (int i = 0; i < 15; ++i) frame(true, 233, 233, false);
  for (int i = 0; i < 90; ++i) frame(false, 0, 0, false);
  auto touch = [&](int i, bool measure) {
    if (mi == 2) { int p = (i / 6) % 16; ui::PadGeo q = ui::padGeo(p); ui::V2 v = ui::polar(q.rmid, q.amid); frame((i % 6) < 4, v.x, v.y, measure); }
    else { float a = i * 0.12f; frame(true, 233 + 120 * cosf(a), 233 + 100 * sinf(a * 1.3f), measure); }
  };
  if (sc == 0) { for (int i = 0; i < 60; ++i) frame(false, 0, 0, true); }
  else if (sc == 1) { for (int i = 0; i < 20; ++i) touch(i, false); for (int i = 20; i < 110; ++i) touch(i, true); }
  else if (sc == 2) { for (int i = 0; i < 40; ++i) touch(i, false); for (int i = 0; i < 30; ++i) frame(false, 0, 0, true); }
  else {  // playing: the sequencer runs (PADS: PLAY on the top ring button) / the note is held after the finger lifts (HOLD on the bottom one)
    if (mi == 2 ? !app.model().ringActive[0] : !app.model().holdOn) press(mi == 2 ? 14 : 452);
    if (mi != 2) for (int i = 0; i < 12; ++i) frame(true, 233 + 60 * cosf(i * 0.4f), 233 + 60 * sinf(i * 0.4f), false);
    for (int i = 0; i < 60; ++i) frame(false, 0, 0, false);
    for (int i = 0; i < 60; ++i) frame(false, 0, 0, true);
  }
  if (n) { r.dirty /= n; r.calls /= n; for (double& s : r.sec) s /= n; }
  for (auto p : secG) delete p;
  for (auto p : secT) delete p;
  return r;
}

int main(int argc, char** argv) {
  bool report = argc > 1 && !strcmp(argv[1], "report");
  if (const char* d = getenv("FRAME_MS")) kFrameMs = (uint32_t)atoi(d);
  if (const char* d = getenv("ONLY")) g_only = atoi(d);
  int bad = 0;
  printf("average tiles changed per frame (of 900) and drawing calls, 30 fps frames, budget in [ ]\n");
  for (int mi = 0; mi < 3; ++mi) {
    printf("%-6s %-10s", kModeName[mi], "theme");
    for (int sc = 0; sc < kScenes; ++sc) printf(" | %-7s tiles calls budget", kScene[sc]);
    printf("\n");
    for (int th = 0; th < (int)Theme::COUNT; ++th) {
      if (g_only >= 0 && th != g_only) continue;
      printf("       %-10s", kTheme[th]);
      std::string detail;
      for (int sc = 0; sc < kScenes; ++sc) {
        Result r = run(th, mi, sc, report);
        double b = kBudget[th][mi][sc];
        // the targets themselves (the table must not be loosened past them): touching KAOS / SAMPLE <= 200, PADS idle <= 60;
        // NEON KAOS while touching is the documented exception (see tile_budget_table.h)
        if (sc == 1 && mi < 2 && !(th == (int)Theme::NEON && mi == 0)) b = b < 200 ? b : 200;
        if (sc == 0 && mi == 2) b = b < 60 ? b : 60;
        bool over = r.dirty > b;
        if (over) ++bad;
        printf(" | %13.0f %5.0f %6.0f%s", r.dirty, r.calls, b, over ? "!" : " ");
        if (report) { char t[200]; int o = snprintf(t, sizeof t, "            %-6s", kScene[sc]); for (int i = 0; i < SEC_COUNT; ++i) o += snprintf(t + o, sizeof t - o, " %s %.0f", kSec[i], r.sec[i]); detail += std::string(t) + "\n"; }
      }
      printf("\n%s", detail.c_str());
    }
  }
  printf(bad ? "tile_budget: FAILED (%d over)\n" : "tile_budget: all passed\n", bad);
  return bad ? 1 : 0;
}
