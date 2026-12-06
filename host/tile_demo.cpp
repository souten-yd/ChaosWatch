// Retained-mode check (ctest tile_cache): the frame produced through TileGfx (hash pass + clipped redraw of only what changed)
// must equal a plain full redraw PIXEL FOR PIXEL, in every theme, across real App scenarios (GRID playing, PADS, KAOS with touches,
// PIANO, GUITAR, menu / HELP overlays, theme switches). Also reports how much work the retained path saves (calls skipped).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "gfx/TileGfx.h"
#include "ui/Ui.h"

#include <chrono>
using namespace cw;
static uint32_t clockUs() { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

struct Plat : Platform {
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  void vibrate(int, uint8_t) override {}
};

int main() {
  // two configurations: band buffer off (rectangles drawn straight into the target), and bands of 16 lines and of an odd size
  // (3000 px: partial bands, narrow rectangles get many lines). The pixels must equal a full redraw in every one.
  static const int kBandCfg[] = {0, 466 * 16, 3000};
  double p1 = 0, p2 = 0, fullUs = 0; long n1 = 0, n2 = 0; double pushedPx = 0, dirtyPx = 0, rectsSum = 0; long nClip = 0;
  long frames = 0, bad = 0, twoPass = 0, skipped = 0, calls = 0, clipFrames = 0, executedSum = 0;
  double dirtySum = 0;
  for (int cfg = 0; cfg < 3; ++cfg)
  for (int th = 0; th < (int)Theme::COUNT; ++th) {
    Engine e; App app; Plat plat;
    e.init(); app.init(&e, &plat);
    SoftGfx target(466, 466), ref(466, 466);
    target.setBandPixels(kBandCfg[cfg]);
    TileGfx tile(target, &clockUs);
    static std::vector<char> cmdMem(TileGfx::kCmdBytes * 6000);
    tile.setCommandBuffer(cmdMem.data(), 6000);
    uint32_t ms = 1;
    auto step = [&](bool touch, int x, int y, int nFrames) {
      for (int f = 0; f < nFrames; ++f) {
        app.onTouch(touch, x, y); app.update(ms); ms += 33;
        UiModel m = app.model(); m.theme = (Theme)th;
        ref.fillScreen(0); renderUi(ref, m);
        // `target` keeps the previous frame, exactly like the device canvas
        tile.frame([&] { renderUi(tile, m); });
        ++frames;
        const auto& st = tile.stats();
        if (st.passes == 2) ++twoPass;
        if (st.rects) ++clipFrames;
        if (st.passes == 2 && st.dirtyTiles * 10 <= TileGfx::kTiles * 6 && st.dirtyTiles > 0) { pushedPx += st.pushPx; dirtyPx += (double)st.dirtyTiles * 256; rectsSum += st.pushRects; ++nClip; }
        if (st.passes == 2) { p1 += st.pass1Us; p2 += st.pass2Us; ++n1; } else { uint32_t tt = 0; for (int i = 0; i < SEC_COUNT; ++i) tt += st.secUs[i]; fullUs += tt; ++n2; }
        skipped += st.skipped; executedSum += st.executed; calls += st.calls[0] + st.calls[1] + st.calls[2] + st.calls[3] + st.calls[4] + st.calls[5] + st.calls[6] + st.calls[7];
        dirtySum += st.dirtyTiles;
        // compare inside the round panel (the corners are never visible and the new themes do not paint them)
        long diffPx = 0;
        for (int y = 0; y < 466; ++y) for (int x = 0; x < 466; ++x) {
          float dx = x - 232.5f, dy = y - 232.5f;
          if (dx * dx + dy * dy <= 232.f * 232.f && ref.pixels()[y * 466 + x] != target.pixels()[y * 466 + x]) ++diffPx;
        }
        if (diffPx) {
          ++bad;
          if (bad < 6) {
            int mnx = 999, mny = 999, mxx = -1, mxy = -1; long cnt = 0;
            for (int y = 0; y < 466; ++y) for (int x = 0; x < 466; ++x) if ((x - 232.5f) * (x - 232.5f) + (y - 232.5f) * (y - 232.5f) <= 232.f * 232.f && ref.pixels()[y * 466 + x] != target.pixels()[y * 466 + x]) { ++cnt; mnx = std::min(mnx, x); mny = std::min(mny, y); mxx = std::max(mxx, x); mxy = std::max(mxy, y); }
            printf("MISMATCH cfg %d theme %d frame %ld passes %d dirty %d mode %d overlay %d: %ld px in [%d,%d]-[%d,%d]\n", cfg, th, frames, st.passes, st.dirtyTiles, (int)m.mode, (int)m.overlay, cnt, mnx, mny, mxx, mxy);
          }
        }
      }
    };
    auto key = [&](Key k, bool hold = false) { app.onKey(k, true); if (hold) step(false, 0, 0, 20); app.onKey(k, false); step(false, 0, 0, 2); };
    step(false, 0, 0, 10);                         // idle KAOS
    step(true, 200, 150, 20);                      // touch
    step(false, 0, 0, 5);
    key(Key::B); step(true, 233, 120, 10); step(false, 0, 0, 5);   // PADS
    key(Key::B); step(false, 0, 0, 5);             // SAMPLE
    key(Key::B); step(true, 150, 250, 8); step(false, 0, 0, 5);    // PIANO
    key(Key::B); step(true, 330, 200, 8); step(false, 0, 0, 5);    // GUITAR
    key(Key::B); step(false, 0, 0, 5);             // GRID
    step(true, layout::kGridX0 + 30, layout::kGridSceneY + 12, 3); step(false, 0, 0, 90);  // launch a scene, let it run
    app.onKey(Key::A, true); app.onKey(Key::B, true); step(false, 0, 0, 3); app.onKey(Key::A, false); app.onKey(Key::B, false); step(false, 0, 0, 6);  // menu
    for (int i = 0; i < 3; ++i) { key(Key::A); step(false, 0, 0, 3); }
    key(Key::B); step(false, 0, 0, 4);              // a setting changes (HELP opens as the first row)
    key(Key::A); key(Key::A); step(false, 0, 0, 4);
    key(Key::PWR); step(false, 0, 0, 20);           // menu closes
  }
  printf("tile_cache: %ld frames, %ld mismatching; %ld two-pass frames, %ld with a clipped redraw; avg dirty tiles %.0f of %d; "
         "replay executes %.0f%% of the recorded calls\n",
         frames, bad, twoPass, clipFrames, dirtySum / frames, TileGfx::kTiles, executedSum + skipped ? 100.0 * executedSum / (executedSum + skipped) : 0.0);
  printf("host time per frame: record pass %.0f us + replay %.0f us (two-pass frames), full draw %.0f us\n", n1 ? p1 / n1 : 0, n1 ? p2 / n1 : 0, n2 ? fullUs / n2 : 0);
  printf("panel flush: in clipped frames %.1f rectangles per frame, %.0f px flushed for %.0f px of changed tiles (x%.2f)\n", nClip ? rectsSum / nClip : 0, nClip ? pushedPx / nClip : 0, nClip ? dirtyPx / nClip : 0, dirtyPx ? pushedPx / dirtyPx : 0);
  CHECK(dirtyPx == 0 || pushedPx < dirtyPx * 2.5);
  CHECK(bad == 0);
  CHECK(twoPass > frames / 4);
  printf(g_fail ? "tile_cache: FAILED\n" : "tile_cache: all passed\n");
  return g_fail ? 1 : 0;
}
