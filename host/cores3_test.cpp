// ctest cores3_layout: the CoreS3 (320x240) port's portable parts.
//  * RectLayout: where an LCD point lands on the dial, the radius limit, the band -> ring button / key assignment,
//    A / B press and release (per finger id), the band renderer's "paint only on change".
//  * ScaledGfx: 466 -> 240 shrinking keeps thin strokes, rectangles touch, the centre maps to the centre, clip is wider.
// Purpose: a mistake here makes the middle of the dial trigger bezel buttons, loses 1 px font strokes or sticks a key.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "SoftGfx.h"
#include "gfx/ScaledGfx.h"
#include "ui/RectLayout.h"
#include "ui/Ui.h"
#include "ui/UiCore.h"

using namespace cw;
using namespace cw::rect;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static int lit(const SoftGfx& g, int x0, int y0, int x1, int y1) {
  int n = 0;
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) n += g.pixels()[y * g.width() + x] != 0;
  return n;
}

static void testZones() {
  CHECK(zoneAt(0, 0) == Zone::Edge0 && zoneAt(39, 79) == Zone::Edge0);
  CHECK(zoneAt(0, 80) == Zone::Edge3 && zoneAt(39, 159) == Zone::Edge3);
  CHECK(zoneAt(0, 160) == Zone::KeyA && zoneAt(39, 239) == Zone::KeyA);
  CHECK(zoneAt(280, 0) == Zone::Edge1 && zoneAt(319, 79) == Zone::Edge1);
  CHECK(zoneAt(280, 80) == Zone::Edge2 && zoneAt(319, 159) == Zone::Edge2);
  CHECK(zoneAt(280, 160) == Zone::KeyB && zoneAt(319, 239) == Zone::KeyB);
  CHECK(zoneAt(40, 0) == Zone::Face && zoneAt(279, 239) == Zone::Face && zoneAt(160, 120) == Zone::Face);
  // each edge cell's centre point is on exactly its own ring button of the real hit test
  int fx, fy;
  for (int i = 0; i < 4; ++i) { edgeCenter(i, fx, fy); CHECK(layout::ringButtonAt(fx, fy) == i); }
  edgeCenter(0, fx, fy); CHECK(fx == 233 && fy == 14);
  edgeCenter(1, fx, fy); CHECK(fx == 452 && fy == 233);
  edgeCenter(2, fx, fy); CHECK(fx == 233 && fy == 452);
  edgeCenter(3, fx, fy); CHECK(fx == 14 && fy == 233);
}

static void testFaceMapping() {
  int fx, fy;
  lcdToFace(160, 120, fx, fy);  // the middle (pixel centre 160.5 / 120.5 -> within 1 px)
  CHECK(abs(fx - 233) <= 1 && abs(fy - 233) <= 1);
  // monotonic and about s: 100 LCD px = 100 / s picture px
  int ax, ay, bx, by;
  lcdToFace(120, 120, ax, ay); lcdToFace(220, 120, bx, by);
  CHECK(abs((bx - ax) - (int)lroundf(100.f / kScale)) <= 2 && ay == by);
  // no pixel of the dial square may reach the bezel ring / leave radius 204.x
  int worst = 0;
  for (int y = 0; y < 240; ++y)
    for (int x = kFaceX; x < kFaceX + kFaceW; ++x) {
      lcdToFace(x, y, fx, fy);
      CHECK(layout::ringButtonAt(fx, fy) == -1);
      int r2 = (fx - 233) * (fx - 233) + (fy - 233) * (fy - 233);
      if (r2 > worst) worst = r2;
    }
  CHECK(worst < 205 * 205);
  // a corner is pulled in to the limit (not to the 205+ the unclamped formula gives), on its own diagonal
  lcdToFace(40, 0, fx, fy);
  CHECK(fx < 233 && fy < 233 && abs((233 - fx) - (233 - fy)) <= 2);
  CHECK((233 - fx) * (233 - fx) + (233 - fy) * (233 - fy) <= 204 * 204 + 300);
  // a point inside the limit is not moved: LCD (160+60, 120) -> 233 + 60 / s
  lcdToFace(220, 120, fx, fy);
  CHECK(abs(fx - (233 + (int)lroundf(60.5f / kScale))) <= 1);
}

static void testRouter() {
  Router r;
  App::TouchPt out[2];
  KeyEv keys[8];
  int nOut, nKeys;
  // a finger in the middle -> one touch, no key, id kept
  RawPt a[] = {{7, 160, 120}};
  r.feed(a, 1, out, nOut, keys, nKeys);
  CHECK(nOut == 1 && nKeys == 0 && out[0].id == 7 && abs(out[0].x - 233) <= 1);
  CHECK(r.heldMask() == 0);
  // it drags into the left band: still a dial touch (limited), no ring button, no key
  RawPt b[] = {{7, 10, 200}};
  r.feed(b, 1, out, nOut, keys, nKeys);
  CHECK(nOut == 1 && nKeys == 0 && layout::ringButtonAt(out[0].x, out[0].y) == -1);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);
  CHECK(nOut == 0 && nKeys == 0);

  // 12 o'clock cell -> a touch at (233,14) with the id, lifts cleanly
  RawPt e[] = {{3, 20, 40}};
  r.feed(e, 1, out, nOut, keys, nKeys);
  CHECK(nOut == 1 && out[0].id == 3 && out[0].x == 233 && out[0].y == 14 && nKeys == 0 && r.heldMask() == 1);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);
  CHECK(nOut == 0 && r.heldMask() == 0);
  // the other three
  RawPt e1[] = {{1, 300, 40}}, e2[] = {{2, 300, 100}}, e3[] = {{3, 20, 100}};
  r.feed(e1, 1, out, nOut, keys, nKeys); CHECK(out[0].x == 452 && out[0].y == 233 && r.heldMask() == 2);
  r.feed(e2, 1, out, nOut, keys, nKeys); CHECK(out[0].x == 233 && out[0].y == 452);
  r.feed(e3, 1, out, nOut, keys, nKeys); CHECK(out[0].x == 14 && out[0].y == 233);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);

  // key A: down on the first frame only, nothing in onTouches, up when it lifts
  RawPt ka[] = {{5, 20, 200}};
  r.feed(ka, 1, out, nOut, keys, nKeys);
  CHECK(nKeys == 1 && keys[0].key == Key::A && keys[0].down && nOut == 0 && r.heldMask() == 16);
  r.feed(ka, 1, out, nOut, keys, nKeys);
  CHECK(nKeys == 0 && nOut == 0);
  RawPt ka2[] = {{5, 60, 100}};  // slid out into the middle: key stays held, still no touch
  r.feed(ka2, 1, out, nOut, keys, nKeys);
  CHECK(nKeys == 0 && nOut == 0 && r.heldMask() == 16);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);
  CHECK(nKeys == 1 && keys[0].key == Key::A && !keys[0].down && r.heldMask() == 0);

  // two fingers: B held + a finger on the dial, then B lifts first
  RawPt two[] = {{1, 300, 220}, {2, 160, 120}};
  r.feed(two, 2, out, nOut, keys, nKeys);
  CHECK(nKeys == 1 && keys[0].key == Key::B && keys[0].down && nOut == 1 && out[0].id == 2);
  RawPt one[] = {{2, 170, 130}};
  r.feed(one, 1, out, nOut, keys, nKeys);
  CHECK(nKeys == 1 && keys[0].key == Key::B && !keys[0].down && nOut == 1);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);

  // A and B at once
  RawPt ab[] = {{1, 10, 230}, {2, 310, 230}};
  r.feed(ab, 2, out, nOut, keys, nKeys);
  CHECK(nKeys == 2 && nOut == 0 && r.heldMask() == 48);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);
  CHECK(nKeys == 2 && !keys[0].down && !keys[1].down && r.heldMask() == 0);

  // a finger that starts on the dial and slides into the key cell does NOT press the key
  RawPt d0[] = {{9, 100, 200}}, d1[] = {{9, 20, 200}};
  r.feed(d0, 1, out, nOut, keys, nKeys);
  r.feed(d1, 1, out, nOut, keys, nKeys);
  CHECK(nKeys == 0 && nOut == 1);
  r.feed(nullptr, 0, out, nOut, keys, nKeys);
  CHECK(nKeys == 0);
}

static void testBands() {
  SoftGfx g(320, 240);
  UiModel m;
  m.ringLabel[0] = "LOOP"; m.ringLabel[1] = "ARP"; m.ringLabel[2] = "HOLD"; m.ringLabel[3] = "CLEAR";
  m.ringActive[1] = true;
  BandRenderer b;
  CHECK(b.draw(g, m, 0));
  CHECK(!b.draw(g, m, 0));                       // nothing changed -> nothing drawn
  CHECK(b.draw(g, m, 16));                       // key A pressed
  CHECK(!b.draw(g, m, 16));
  m.ringActive[2] = true;
  CHECK(b.draw(g, m, 16));                       // a lamp lit
  m.ringLabel[0] = "OCT+";
  CHECK(b.draw(g, m, 16));                       // a label changed
  b.invalidate();
  CHECK(b.draw(g, m, 16));
  // the middle is never touched by the band renderer; the bands are not empty and key A / B are yellow / blue
  CHECK(lit(g, kFaceX, 0, kFaceX + kFaceW - 1, 239) == 0);
  CHECK(lit(g, 0, 0, 39, 239) > 500 && lit(g, 280, 0, 319, 239) > 500);
  CHECK(g.pixels()[(160 + 4) * 320 + 20] != g.pixels()[(160 + 4) * 320 + 300]);
}

static void testScaled() {
  SoftGfx in(240, 240);
  ScaledGfx s(in);
  CHECK(s.width() == 466 && s.height() == 466);
  CHECK(s.mapX(233) == 120 && s.mapY(233) == 120);
  CHECK(s.mapX(28) == 0 && s.mapX(438) == 240);  // the 410 px square -> the whole 240
  // a 1 px line, a 1 px rect, a 2 px wide rect: nothing vanishes
  for (int x = 28; x < 438; x += 7) {
    in.fillScreen(0);
    s.fillRect(x, 200, 1, 80, 0xFFFF);
    CHECK(lit(in, 0, 0, 239, 239) >= 40);
    in.fillScreen(0);
    s.fillRect(100, x, 120, 1, 0xFFFF);
    CHECK(lit(in, 0, 0, 239, 239) >= 60);
  }
  in.fillScreen(0);
  s.fillRect(150, 150, 1, 1, 0xFFFF);
  CHECK(lit(in, 0, 0, 239, 239) == 1);
  // neighbouring rectangles still touch: [100,150) and [150,200) leave no gap column
  for (int x0 = 40; x0 < 380; x0 += 13) {
    in.fillScreen(0);
    s.fillRect(x0, 120, 23, 40, 0xFFFF);
    s.fillRect(x0 + 23, 120, 31, 40, 0xFFFF);
    int y = s.mapY(135);
    int xa = s.mapX((float)x0), xb = s.mapX((float)(x0 + 54));
    bool gap = false;
    for (int x = xa; x < xb; ++x) gap |= in.pixels()[y * 240 + x] == 0;
    CHECK(!gap);
  }
  // an empty rectangle draws nothing; a circle / triangle / line / arc land around the centre
  in.fillScreen(0);
  s.fillRect(100, 100, 0, 10, 0xFFFF); s.fillRect(100, 100, 10, -1, 0xFFFF);
  CHECK(lit(in, 0, 0, 239, 239) == 0);
  s.fillCircle(233, 233, 60, 0xFFFF);
  CHECK(in.pixels()[120 * 240 + 120] != 0 && in.pixels()[120 * 240 + 120 + 33] != 0 && in.pixels()[120 * 240 + 120 + 40] == 0);
  in.fillScreen(0);
  s.fillTriangle(233, 100, 150, 300, 316, 300, 0xFFFF);
  CHECK(in.pixels()[(int)(120) * 240 + 120] != 0);
  in.fillScreen(0);
  s.drawLine(28, 233, 438, 233, 0xFFFF);
  CHECK(in.pixels()[120 * 240 + 2] != 0 && in.pixels()[120 * 240 + 237] != 0);
  in.fillScreen(0);
  s.fillArc(233, 233, 205, 206, 0.f, 90.f, 0xFFFF);  // 1 px ring: stays visible after shrinking
  CHECK(lit(in, 0, 0, 239, 239) > 20);
  // setClip: a mapped rectangle one px wider on each side; drawing outside it is cut
  in.fillScreen(0);
  s.setClip(233, 233, 100, 100);
  s.fillRect(0, 0, 466, 466, 0xFFFF);
  s.clearClip();
  int x0 = s.mapX(233), x1 = s.mapX(333);
  CHECK(in.pixels()[(x0 + 5) * 240 + x0 + 5] != 0);
  CHECK(in.pixels()[(x0 - 1) * 240 + x0] != 0 || x0 - 1 < 0);       // 1 px wider
  CHECK(in.pixels()[(x0 - 3) * 240 + x0 - 3] == 0);
  CHECK(in.pixels()[(x1 + 3) * 240 + x1 + 3] == 0);
  // the real UI: every theme draws something in the middle and nothing is lost to NaN / out of range
  UiModel m;
  m.nowMs = 12000; m.bpm = 120; m.playing = true;
  for (int th = 0; th < (int)Theme::COUNT; ++th) {
    m.theme = (Theme)th;
    in.fillScreen(0);
    renderUi(s, m);
    CHECK(lit(in, 0, 0, 239, 239) > 800);
  }
}

int main() {
  testZones();
  testFaceMapping();
  testRouter();
  testBands();
  testScaled();
  if (g_fail) { printf("cores3_layout: %d FAILED\n", g_fail); return 1; }
  printf("cores3_layout: all passed\n");
  return 0;
}
