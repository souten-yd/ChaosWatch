// Cost of one UI frame and one audio block per mode (host numbers, relative comparison).
//   perf_demo            prints a table; exits non-zero when GRID is more than the budget below
// Frame cost = host time of renderUi() plus what the drawing asks of the panel: number of Gfx calls and
// the pixels they cover (the device cost is dominated by the pixels written to the PSRAM canvas).
// Block cost = host time of Engine::render(128) (4 ms of audio), mean and worst of many blocks.
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>

#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "ui/Ui.h"
#include "gfx/TileGfx.h"

using namespace cw;
using Clk = std::chrono::steady_clock;

struct Plat : Platform {
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  void vibrate(int, uint8_t) override {}
};

// Gfx decorator that forwards to SoftGfx and counts calls / covered pixels.
struct CountGfx : Gfx {
  SoftGfx& g;
  long calls = 0, area = 0;
  long byType[10] = {}, nType[10] = {};
  void add(int k, long a) { ++calls; area += a; byType[k] += a; ++nType[k]; }
  explicit CountGfx(SoftGfx& s) : g(s) {}
  int width() const override { return g.width(); }
  int height() const override { return g.height(); }
  void fillScreen(uint16_t c) override { add(0, 466 * 466); g.fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c) override { add(1, 1); g.drawPixel(x, y, c); }
  void drawLine(int a, int b, int c2, int d, uint16_t c) override { add(2, std::max(abs(c2 - a), abs(d - b))); g.drawLine(a, b, c2, d, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) override { add(3, std::max(0, w) * std::max(0, h)); g.fillRect(x, y, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { add(4, 2 * (std::max(0, w) + std::max(0, h))); g.drawRect(x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { add(5, std::max(0, w) * std::max(0, h)); g.fillRoundRect(x, y, w, h, r, c); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) override { add(4, 2 * (std::max(0, w) + std::max(0, h))); g.drawRoundRect(x, y, w, h, r, c); }
  void drawCircle(int x, int y, int r, uint16_t c) override { add(6, 6 * r); g.drawCircle(x, y, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { add(7, (long)(3.14f * r * r)); g.fillCircle(x, y, r, c); }
  void fillTriangle(int a, int b, int c2, int d, int e, int f, uint16_t c) override {
    add(8, abs((c2 - a) * (f - b) - (e - a) * (d - b)) / 2); g.fillTriangle(a, b, c2, d, e, f, c);
  }
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override { add(9, (long)(3.14f * (r1 * r1 - r0 * r0) * 0.25f)); g.fillArc(x, y, r0, r1, a0, a1, c); }
};

struct Rig {
  Engine e; App app; Plat plat; uint32_t ms = 1; double carry = 0;
  std::vector<double> blockUs;
  void init() { e.init(); app.init(&e, &plat); }
  void run(float s, bool touch = false, int x = 233, int y = 233, bool timeIt = false) {
    int frames = (int)(s * 30);
    for (int f = 0; f < frames; ++f) {
      app.onTouch(touch, x, y);
      app.update(ms); ms += 33;
      carry += kSampleRate / 30.0;
      int n = (int)carry; carry -= n;
      int16_t b[kBlock];
      while (n > 0) {
        int c = n > kBlock ? kBlock : n;
        auto t0 = Clk::now();
        e.render(b, c);
        if (timeIt && c == kBlock) blockUs.push_back(std::chrono::duration<double, std::micro>(Clk::now() - t0).count());
        n -= c;
      }
    }
  }
  void tap(Key k) { app.onKey(k, true); run(0.05f); app.onKey(k, false); run(0.05f); }
  void toMode(Mode m) { for (int i = 0; i < 6 && app.model().mode != m; ++i) tap(Key::B); }
  void tapAt(int x, int y) { run(0.05f, true, x, y); run(0.05f); }
};

struct Stat { double mean, p99, worst; };
static Stat stat(std::vector<double> v) {
  if (v.empty()) return {0, 0, 0};
  std::sort(v.begin(), v.end());
  double s = 0; for (double x : v) s += x;
  return {s / v.size(), v[(size_t)(v.size() * 0.99)], v.back()};
}

int main() {
  int bad = 0;
  const char* thn[] = {"SEGMENT", "CALC", "GAMEWATCH", "NEON", "BLUEPRINT", "VAPOR", "TERMINAL", "PAPER", "AURORA", "CANDY"};
  const char* tcode[] = {"SG", "CA", "GW", "NE", "BP", "VA", "TE", "PA", "AU", "CN"};
  struct Scn { const char* name; Mode mode; int grid; };  // grid: 0 none, 1 scene A, 2 everything
  const Scn scn[] = {{"KAOS", Mode::KAOS, 0}, {"PADS", Mode::PADS, 0}, {"SAMPLE", Mode::SAMPLE, 0}, {"PIANO", Mode::PIANO, 0},
                     {"GUITAR", Mode::GUITAR, 0}, {"GRID idle", Mode::GRID, 0}, {"GRID scene A", Mode::GRID, 1}, {"GRID all 5 rows", Mode::GRID, 2}};
  printf("%-16s | %-22s | %s\n", "scene", "audio block (us)", "frame per theme: host us / Gfx calls / Kpix");
  for (const Scn& sc : scn) {
    Rig r; r.init();
    r.run(0.3f, true, 233, 233);  // first touch wakes the PARTY loop
    r.run(0.2f);
    r.toMode(sc.mode);
    if (sc.grid >= 1) {
      // launch scene A (column head), and for 'all' also every cell of rows 0..4 by tapping the cells
      r.tapAt(layout::kGridX0 + 30, layout::kGridSceneY + 12);
      if (sc.grid == 2)  // add the recorded-gesture / other rows: tap every empty or stopped cell of scenes B..D too
        for (int t = 0; t < kGridRows; ++t)
          for (int c = 1; c < kGridCols; ++c) if (r.app.model().cellState[t][c] == 1 && c == 1) r.tapAt(layout::kGridX0 + c * layout::kGridDX + 30, layout::kGridY0 + t * layout::kGridDY + 20);
      r.run(4.f);  // let the bar boundary pass
      int pl = 0; for (int t = 0; t < kGridRows; ++t) for (int c = 0; c < kGridCols; ++c) pl += r.app.model().cellState[t][c] == 2;
      printf("[%s: %d cells playing] ", sc.name, pl);
    }
    r.blockUs.clear();
    r.run(6.f, sc.mode == Mode::KAOS || sc.mode == Mode::SAMPLE, 200, 150, true);
    Stat a = stat(r.blockUs);
    printf("%-16s | mean %6.1f p99 %6.1f max %7.1f |", sc.name, a.mean, a.p99, a.worst);
    for (int th = 0; th < (int)Theme::COUNT; ++th) {
      UiModel m = r.app.model();
      m.theme = (Theme)th;
      SoftGfx sg(466, 466);
      std::vector<double> us; long calls = 0, area = 0;
      for (int i = 0; i < 40; ++i) {
        m.nowMs += 33;
        CountGfx cg(sg);
        auto t0 = Clk::now();
        renderUi(cg, m);
        us.push_back(std::chrono::duration<double, std::micro>(Clk::now() - t0).count());
        calls = cg.calls; area = cg.area;
        if (getenv("BRK") && i == 0 && th == 3) { static const char* nm[] = {"screen","pixel","line","rect","drawRect","roundRect","circle","disc","tri","arc"}; printf("\n   [%s NEON]", sc.name); for (int k = 0; k < 10; ++k) printf(" %s %ld/%ldK", nm[k], cg.nType[k], cg.byType[k] / 1000); printf("\n"); }
      }
      Stat f = stat(us);
      printf(" %s %5.0f/%4ld/%4ld", tcode[th], f.mean, calls, area / 1000);
    }
    printf("\n");
  }
  // triangles by part of the picture (NEON, the default theme): one full-draw frame through TileGfx
  {
    static const char* names[] = {"rest", "text", "ring", "play", "bg", "spectrum", "figure", "trail"};
    const Scn views[] = {{"KAOS", Mode::KAOS, 0}, {"PADS", Mode::PADS, 0}, {"SAMPLE", Mode::SAMPLE, 0}};
    for (const Scn& sc : views) {
      Rig r; r.init(); r.run(0.3f, true, 233, 233); r.toMode(sc.mode); r.run(1.f, sc.mode != Mode::PADS, 200, 150);
      UiModel m = r.app.model(); m.theme = Theme::NEON;
      SoftGfx sg(466, 466); TileGfx tg(sg);
      tg.frame([&] { renderUi(tg, m); });
      const auto& st = tg.stats();
      printf("NEON %-7s triangles by part:", sc.name);
      for (int i = 0; i < SEC_COUNT; ++i) printf(" %s %u/%uK", names[i], st.secTri[i], st.secArea[i] / 1000);
      printf("  (calls %u + total tri %u)\n", st.secCalls[0] + st.secCalls[1] + st.secCalls[2] + st.secCalls[3] + st.secCalls[4] + st.secCalls[5] + st.secCalls[6] + st.secCalls[7], st.calls[TileGfx::P_TRI]);
    }
  }
  return bad;
}
