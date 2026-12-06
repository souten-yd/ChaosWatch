// GRID audio load check (ctest grid_audio_load).
//
// WHY: on the CoreS3, Engine::render() takes 5.3..6.4 ms in GRID with a 4 ms budget per 128-sample block (the other modes: 0.6..2 ms), so
// the audio task made only 84..96 % of the blocks real time needs and the rhythm played slower than the clock (2026-12-06 measurement,
// [stat] "audio blk" per 5 s: 1214 / 1144 / 1123 / 1061 instead of 1259). The cost was in the GRID voices (STAB chords, BELL melody,
// every one of them calling floorf per oscillator) and in control-rate maths done per 32-sample chunk.
//
// WHAT: the host time of one block while all five GRID tracks play (the PARTY scenes A..D, each launched alone; scene C with its
// 16th-note bells and syncopated chords is the worst), compared with a RATIO to one SUPRSAW voice (the heaviest single KAOS program,
// the same yardstick as the sound_library test). A ratio does not depend on the machine the test runs on; absolute microseconds would.
// Measured on the dev host (2026-12-06), worst scene (C), ratio to the SUPRSAW voice (2.6 us per block):
//   before the fix 3.96x | after, full sound 3.29x | after, shed level 2 2.19x (= 0.55 of before)
// The device needed 4.7 ms per block for the old worst scene, so shed 2 is expected near 2.6 ms (65 % of the 4 ms block) and full sound
// near 3.9 ms. Thresholds sit between the old and the new numbers (the mean of the quietest of 5 repeats is used against load noise).
//
// ALSO: (1) the load governor raises the shed level when blocks run long and lowers it again when they are cheap, and does not flap;
// (2) shed levels keep the output sane (no NaN / full-scale, still audible, nothing hangs after STOP ALL);
// (3) the shed levels really are cheaper than full sound (otherwise the governor would do nothing for the rhythm).
//   grid_load_demo
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <vector>

#include "engine/Engine.h"
#include "engine/LoadGovernor.h"

using namespace cw;
using Clk = std::chrono::steady_clock;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static double usSince(Clk::time_point t0) { return std::chrono::duration<double, std::micro>(Clk::now() - t0).count(); }

// us per block of the engine playing GRID scene `scene` (launched alone), mean of the quietest of 5 repeats of 3 s
struct GridRun { double us = 0; int peak = 0; bool finite = true; int maxKeys = 0; };
static GridRun gridCost(int scene, int shed) {
  Engine e; e.init(); e.setSamplePreset(0); e.setShed(shed);
  e.gridScene(scene);
  int16_t b[kBlock];
  for (int i = 0; i < 6 * kSampleRate / kBlock; ++i) e.render(b, kBlock);  // 6 s: past the first bars, voices piled up
  GridRun r; r.us = 1e30;
  const int blocks = 3 * kSampleRate / kBlock;
  for (int rep = 0; rep < 5; ++rep) {
    auto t0 = Clk::now();
    for (int i = 0; i < blocks; ++i) {
      e.render(b, kBlock);
      for (int k = 0; k < kBlock; ++k) { int a = abs((int)b[k]); if (a > r.peak) r.peak = a; }
      int kv = e.keyVoicesActive(); if (kv > r.maxKeys) r.maxKeys = kv;
    }
    double us = usSince(t0) / blocks;
    if (us < r.us) r.us = us;
  }
  return r;
}

// one held SUPRSAW voice (the yardstick)
static double refUs() {
  Engine e; e.init(); e.setMode(0);
  int prog = -1;
  for (int p = 0; p < Engine::numPrograms(0); ++p) if (!strcmp(Engine::programName(0, p), "SUPRSAW")) prog = p;
  CHECK(prog >= 0);
  e.setProgram(0, prog); e.setFxType(0); e.touch(true, 0.3f, 0.5f);
  int16_t b[kBlock];
  for (int i = 0; i < 500; ++i) e.render(b, kBlock);
  double best = 1e30;
  for (int rep = 0; rep < 5; ++rep) {
    auto t0 = Clk::now();
    for (int i = 0; i < 4000; ++i) e.render(b, kBlock);
    best = std::min(best, usSince(t0) / 4000);
  }
  return best;
}

int main() {
  const double ref = refUs();
  printf("reference: one SUPRSAW voice = %.2f us per block\n", ref);

  double worst0 = 0, worst2 = 0;
  for (int sc = 0; sc < kGridScenes; ++sc) {
    GridRun a = gridCost(sc, 0), b1 = gridCost(sc, 1), c = gridCost(sc, 2);
    printf("scene %c: shed0 %.2f us (%.2fx ref, max %d keys) | shed1 %.2f us | shed2 %.2f us (%.2fx ref)\n", 'A' + sc, a.us, a.us / ref, a.maxKeys,
           b1.us, c.us, c.us / ref);
    worst0 = std::max(worst0, a.us / ref);
    worst2 = std::max(worst2, c.us / ref);
    CHECK(a.peak > 2000 && a.peak < 32767);   // audible, not clipped
    CHECK(c.peak > 2000 && c.peak < 32767);
    CHECK(c.us < a.us * 0.9);                  // shedding must save real time (host measured: 0.65 .. 0.85)
  }
  printf("worst scene: %.2fx ref at full sound, %.2fx ref at shed 2\n", worst0, worst2);
  CHECK(worst0 < 3.8);   // the old engine was at 3.96
  CHECK(worst2 < 2.8);
  CHECK(worst2 < worst0 * 0.8);

  // ---- load governor ----
  {
    LoadGovernor g;
    for (int i = 0; i < 200; ++i) g.update(1500);                 // calm: stays at 0
    CHECK(g.level() == 0);
    int lv = 0; for (int i = 0; i < 100; ++i) lv = g.update(4800);  // 120 % of the block: climbs, one level per >= 32 blocks
    CHECK(lv == 2);
    int steps = 0, last = 2;
    LoadGovernor h;
    for (int i = 0; i < 400; ++i) { int l = h.update(4800); if (l != last) { ++steps; last = l; } }
    CHECK(h.level() == 2);
    // 70 % of the block time with shedding on (2800 us average sits in the dead band): holds, does not flap
    LoadGovernor f; for (int i = 0; i < 100; ++i) f.update(4800);
    int changes = 0; int prev = f.level();
    for (int i = 0; i < 2000; ++i) { int l = f.update(2200); if (l != prev) { ++changes; prev = l; } }
    CHECK(changes == 0 && f.level() == 2);
    // cheap again (30 %): drops one level per second
    int l2 = f.level(); int downs = 0;
    for (int i = 0; i < 256 * 3; ++i) { int l = f.update(1200); if (l < l2) { ++downs; l2 = l; } }
    CHECK(downs == 2 && f.level() == 0);
    (void)steps;
  }

  // ---- shed levels leave nothing hanging ----
  for (int shed = 0; shed <= 2; ++shed) {
    Engine e; e.init(); e.setSamplePreset(0); e.setShed(shed);
    e.gridScene(2);
    int16_t b[kBlock];
    for (int i = 0; i < 8 * kSampleRate / kBlock; ++i) e.render(b, kBlock);
    e.gridStopAll();
    for (int i = 0; i < 6 * kSampleRate / kBlock; ++i) e.render(b, kBlock);
    CHECK(e.keyVoicesActive() == 0);
    CHECK(e.shedLevel() == shed);
  }

  printf(g_fail ? "grid_load FAILED (%d)\n" : "grid_load OK\n", g_fail);
  return g_fail ? 1 : 0;
}
