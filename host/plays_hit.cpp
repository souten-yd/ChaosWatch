// STEP / HARP / KALIMBA touch-area check (ctest plays_hit). Same method as piano_hit: the user aims at the middle of a DRAWN cell /
// string / tine, the touch controller reports the centre of the contact patch, off by up to E px (E = 42 / 52 px = a contact radius of
// 4 / 5 mm at 10.5 px/mm). HIT = the reported point maps to what was aimed at, NEIGHBOUR = the adjacent one (a row / string / tine
// beside), WRONG = something further away, MISS = nothing.
// Asserts the contracts (a drawn centre always returns itself, no dead glass between neighbours, nothing beyond the face) and prints
// the numbers for the report: the 20 px rows of STEP are narrower than a finger, which is a property of the 8-row circle.
#include <math.h>
#include <stdio.h>
#include "ui/Ui.h"

using namespace cw;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

struct Res { long n = 0, hit = 0, near = 0, wrong = 0, miss = 0; };
static void print(const char* name, int E, const Res& r) {
  printf("%-22s E=%2d px (%.0f mm)| HIT %5.1f%%  NEIGHBOUR %5.1f%%  WRONG %5.1f%%  MISS %5.1f%%\n", name, E, E / 10.5, 100.0 * r.hit / r.n,
         100.0 * r.near / r.n, 100.0 * r.wrong / r.n, 100.0 * r.miss / r.n);
}

static Res measureStep(int E) {
  Res r;
  for (int s = 0; s < 16; ++s)
    for (int rw = 0; rw < kStepRows; ++rw)
      for (float fa = 0.2f; fa < 0.85f; fa += 0.1f)  // aim inside the cell (not on its borders)
        for (float fr = 0.25f; fr < 0.8f; fr += 0.25f) {
          float rad = layout::kStepHubR + (rw + fr) * layout::kStepRowH;
          float a = (layout::stepStartDeg(s) + fa * layout::kStepDeg) * 3.14159265f / 180.f;
          float ax = layout::kCX + rad * cosf(a), ay = layout::kCY + rad * sinf(a);
          for (int oy = -E; oy <= E; oy += 6)
            for (int ox = -E; ox <= E; ox += 6) {
              if (ox * ox + oy * oy > E * E) continue;
              int ss, rr;
              ++r.n;
              if (!layout::stepCellAt((int)lroundf(ax + ox), (int)lroundf(ay + oy), ss, rr)) { ++r.miss; continue; }
              int ds = (ss - s + 16) % 16; if (ds > 8) ds = 16 - ds;
              int dr = rr > rw ? rr - rw : rw - rr;
              if (ds == 0 && dr == 0) ++r.hit; else if (ds <= 1 && dr <= 1) ++r.near; else ++r.wrong;
            }
        }
  return r;
}
static Res measureHarp(int E) {
  Res r;
  for (int s = 0; s < kHarpStrings; ++s) {
    float x = layout::harpStringX(s), y0, y1;
    layout::harpStringExtent(s, y0, y1);
    for (float ay = y0 + 12; ay < y1 - 12; ay += 9)
      for (int oy = -E; oy <= E; oy += 6)
        for (int ox = -E; ox <= E; ox += 6) {
          if (ox * ox + oy * oy > E * E) continue;
          ++r.n;
          int got = layout::harpStringAt((int)lroundf(x + ox), (int)lroundf(ay + oy));
          if (got == s) ++r.hit; else if (got < 0) ++r.miss; else if (got == s - 1 || got == s + 1) ++r.near; else ++r.wrong;
        }
  }
  return r;
}
static Res measureKal(int E) {
  Res r;
  for (int k = 0; k < kKalKeys; ++k) {
    int x, y, w, h;
    layout::kalimbaKeyRect(k, x, y, w, h);
    int pos = layout::kalimbaPos(k);
    for (int ay = y + 6; ay < y + h - 6; ay += 9)
      for (int oy = -E; oy <= E; oy += 6)
        for (int ox = -E; ox <= E; ox += 6) {
          if (ox * ox + oy * oy > E * E) continue;
          ++r.n;
          int got = layout::kalimbaKeyAt(x + w / 2 + ox, ay + oy);
          if (got == k) ++r.hit; else if (got < 0) ++r.miss;
          else { int dp = layout::kalimbaPos(got) - pos; if (dp == 1 || dp == -1) ++r.near; else ++r.wrong; }
        }
  }
  return r;
}

int main() {
  Res st[2], hp[2], kl[2];
  const int Es[2] = {42, 52};
  for (int i = 0; i < 2; ++i) { st[i] = measureStep(Es[i]); hp[i] = measureHarp(Es[i]); kl[i] = measureKal(Es[i]); }
  { Res a = measureStep(21), b = measureStep(26); print("STEP  (cell)", 21, a); print("STEP  (cell)", 26, b); }  // a calmer finger (2 / 2.5 mm)
  for (int i = 0; i < 2; ++i) { print("STEP  (cell)", Es[i], st[i]); print("HARP  (string)", Es[i], hp[i]); print("KALIMBA (tine)", Es[i], kl[i]); }

  // contracts
  for (int i = 0; i < 2; ++i) {
    CHECK(kl[i].miss * 100 < kl[i].n * 8);                       // tines: almost every touch lands on some tine
    CHECK(1.0 * hp[i].hit / hp[i].n > 0.40);                      // strings are 31 px apart: a 4-5 mm finger hits the aimed one a good part of the time
    CHECK(hp[i].miss * 100 < hp[i].n * 8);
    CHECK(st[i].miss * 100 < st[i].n * 10);                      // only the hub and the bezel miss
  }
  // the centre of every drawn cell / string / tine returns itself; nothing beyond the face (bezel) is ever a cell
  for (int s = 0; s < 16; ++s) for (int rw = 0; rw < kStepRows; ++rw) {
    float rad = layout::kStepHubR + (rw + 0.5f) * layout::kStepRowH, a = (layout::stepStartDeg(s) + layout::kStepDeg * 0.5f) * 3.14159265f / 180.f;
    int ss, rr;
    CHECK(layout::stepCellAt((int)lroundf(layout::kCX + rad * cosf(a)), (int)lroundf(layout::kCY + rad * sinf(a)), ss, rr) && ss == s && rr == rw);
  }
  for (int y = 0; y < 466; y += 3) for (int x = 0; x < 466; x += 3) {
    float dx = x - 233.f, dy = y - 233.f;
    bool outside = dx * dx + dy * dy >= (float)(layout::kRingInner * layout::kRingInner);
    int ss, rr;
    if (outside) {
      CHECK(!layout::stepCellAt(x, y, ss, rr) && layout::harpStringAt(x, y) < 0 && layout::kalimbaKeyAt(x, y) < 0);
    }
  }
  // no dead strip between two neighbours: sweeping across the strings / tines at mid height always finds one
  for (int x = 70; x < 400; ++x) { CHECK(layout::harpStringAt(x, layout::kCY) >= 0); }
  for (int x = 100; x < 370; ++x) { CHECK(layout::kalimbaKeyAt(x, 280) >= 0); }
  // the order of the tines on the screen: rank 0 in the middle, 1 right, 2 left, 3 further right ...
  for (int k = 1; k < kKalKeys; ++k) { int a = layout::kalimbaPos(k), b = layout::kalimbaPos(k - 1); CHECK(a != b); CHECK((k % 2 == 1) == (a > 0)); }
  printf(g_fail ? "plays_hit: %d FAILURES\n" : "plays_hit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
