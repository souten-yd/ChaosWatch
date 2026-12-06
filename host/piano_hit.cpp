// PIANO touch-area check (ctest piano_hit). Numbers for the finger-size question: for a finger of diameter 8 / 10 mm
// (the panel is a 1.75 inch round AMOLED, 466 px -> about 10.5 px / mm, so radius 42 / 52 px; the radius of the contact
// patch is what the user sees as "my finger"), place the finger so that it covers a drawn key and report where the
// touch controller's centre point lands: on the key the finger covers most (HIT), on another key (WRONG) or on
// no key at all (MISS). The old test (v0.3, before this change) is kept here verbatim for comparison.
#include <math.h>
#include <stdio.h>
#include <vector>
#include "ui/Ui.h"

using namespace cw;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

// ---- the previous hit test (FULL layout only) ----
static const int8_t kW[7] = {0, 2, 4, 5, 7, 9, 11};
static const int8_t kBA[5] = {0, 1, 3, 4, 5};
static const int8_t kBS[5] = {1, 3, 6, 8, 10};
static int oldKeyAt(int px, int py) {
  float dx = px - 233.f, dy = py - 233.f;
  if (sqrtf(dx * dx + dy * dy) >= 205.f) return -1;
  for (int row = 0; row < 2; ++row) {
    int y0 = layout::kPianoRowY[row];
    if (py < y0 || py >= y0 + layout::kPianoWH) continue;
    if (py < y0 + layout::kPianoBH)
      for (int b = 0; b < 5; ++b) {
        int cx = layout::kPianoX0 + (kBA[b] + 1) * layout::kPianoWW;
        if (px >= cx - layout::kPianoBW / 2 && px < cx + layout::kPianoBW / 2) return row * 12 + kBS[b];
      }
    int i = (px - layout::kPianoX0) / layout::kPianoWW;
    if (px < layout::kPianoX0 || i < 0 || i > 6) return -1;
    return row * 12 + kW[i];
  }
  return -1;
}

struct Res { long n = 0, hit = 0, wrong = 0, miss = 0; };

// key under a point of the DRAWN picture (black over white), -1 none
static int drawnKeyAt(int px, int py, int big) {
  int best = -1;
  for (int semi = 0; semi < 24; ++semi) {
    if (!layout::pianoKeyExists(semi, big)) continue;
    int x, y, w, h;
    layout::pianoKeyRect(semi, x, y, w, h, big);
    if (px >= x && px < x + w && py >= y && py < y + h) {
      if (best < 0 || layout::pianoIsBlack(semi)) best = semi;
    }
  }
  return best;
}

// The user aims the finger at a drawn key (aim = a point of the key picture, black keys over white). The touch
// controller reports the centre of the contact patch, which is off the aim by the finger size / parallax: modelled as a
// uniform offset inside a disc of radius E (E = the finger's contact radius). HIT = the reported point maps to the key that
// was aimed at, WRONG = another key, MISS = no key at all (dead glass between rows, beyond the first / last key, bezel).
static Res measure(int big, int E, bool useOld) {
  Res r;
  for (int semi = 0; semi < 24; ++semi) {
    if (!layout::pianoKeyExists(semi, big)) continue;
    int x, y, w, h;
    layout::pianoKeyRect(semi, x, y, w, h, big);
    for (int ay = y; ay < y + h; ay += 3)
      for (int ax = x; ax < x + w; ax += 3) {
        if (drawnKeyAt(ax, ay, big) != semi) continue;  // hidden by a black key
        float dx0 = ax - 233.f, dy0 = ay - 233.f;
        if (sqrtf(dx0 * dx0 + dy0 * dy0) > 200.f) continue;  // the aim point is on the visible face
        for (int oy = -E; oy <= E; oy += 6)
          for (int ox = -E; ox <= E; ox += 6) {
            if (ox * ox + oy * oy > E * E) continue;
            int got = useOld ? oldKeyAt(ax + ox, ay + oy) : layout::pianoKeyAt(ax + ox, ay + oy, big);
            ++r.n;
            if (got == semi) ++r.hit; else if (got < 0) ++r.miss; else ++r.wrong;
          }
      }
  }
  return r;
}

int main() {
  printf("PIANO touch-area check (aim at a drawn key, reported centre off by up to E px; 10.5 px/mm assumed)\n");
  printf("%-22s %-9s | %7s %7s %7s\n", "layout / hit test", "E", "HIT%", "WRONG%", "MISS%");
  const int Rs[2] = {42, 52};  // contact radius 4 mm / 5 mm = finger 8 / 10 mm across
  Res oldFull[2], newFull[2], newBig[2], newHuge[2];
  for (int i = 0; i < 2; ++i) {
    oldFull[i] = measure(layout::kPianoFull, Rs[i], true);
    newFull[i] = measure(layout::kPianoFull, Rs[i], false);
    newBig[i] = measure(layout::kPianoBig, Rs[i], false);
    newHuge[i] = measure(layout::kPianoHuge, Rs[i], false);
    struct { const char* n; Res* r; } rows[4] = {{"FULL  old (before)", &oldFull[i]}, {"FULL  new", &newFull[i]}, {"BIG   new (default)", &newBig[i]}, {"HUGE  new", &newHuge[i]}};
    for (auto& row : rows)
      printf("%-22s %2d px %2.0fmm| %6.1f%% %6.1f%% %6.1f%%   (any key: %.1f%%)\n", row.n, Rs[i], Rs[i] / 10.5, 100.0 * row.r->hit / row.r->n, 100.0 * row.r->wrong / row.r->n,
             100.0 * row.r->miss / row.r->n, 100.0 - 100.0 * row.r->miss / row.r->n);
  }
  for (int i = 0; i < 2; ++i) {
    CHECK(1.0 * newFull[i].hit / newFull[i].n > 1.0 * oldFull[i].hit / oldFull[i].n);
    CHECK(newFull[i].miss * 100 < newFull[i].n * 2 && oldFull[i].miss > newFull[i].miss * 5);
    CHECK(newBig[i].miss * 100 < newBig[i].n * 2 && newHuge[i].miss * 100 < newHuge[i].n * 2);
    CHECK(1.0 * newBig[i].hit / newBig[i].n > 1.0 * newFull[i].hit / newFull[i].n);
    CHECK(1.0 * newHuge[i].hit / newHuge[i].n > 1.0 * newBig[i].hit / newBig[i].n);
  }
  // basic contract: the centre of every drawn key still returns that key, in both layouts; no key beyond reach
  for (int big = 0; big < layout::kPianoSizes; ++big)
    for (int semi = 0; semi < 24; ++semi) {
      if (!layout::pianoKeyExists(semi, big)) continue;
      int x, y, w, h;
      layout::pianoKeyRect(semi, x, y, w, h, big);
      CHECK(layout::pianoKeyAt(x + w / 2, y + (layout::pianoIsBlack(semi) ? h / 3 : h * 3 / 4), big) == semi);
    }
  CHECK(layout::pianoKeyAt(233, 20) < 0 && layout::pianoKeyAt(233, 440) < 0);
  CHECK(layout::pianoKeyAt(10, 233, layout::kPianoBig) < 0 && layout::pianoKeyAt(460, 233, layout::kPianoBig) < 0);
  // rows meet without a dead band
  for (int y = 200; y < 222; ++y) CHECK(layout::pianoKeyAt(233, y) >= 0);
  printf(g_fail ? "piano_hit: %d FAILURES\n" : "piano_hit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
