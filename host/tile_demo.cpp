// Retained-mode check (ctest tile_cache): the frame produced through TileGfx (hash pass + clipped redraw of only what changed)
// must equal a plain full redraw PIXEL FOR PIXEL, in every theme, across real App scenarios (GRID playing, PADS, KAOS with touches,
// PIANO, GUITAR, menu / HELP overlays, theme switches). Also reports how much work the retained path saves (calls skipped).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <map>
#include <string>
#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "gfx/TileGfx.h"
#include "ui/Ui.h"
#include "ui/UiCore.h"

#include <chrono>
using namespace cw;
static uint32_t clockUs() { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

// changed tiles per frame by situation (mode / touching / playing), counted in steady state only (not on the frame a mode or overlay changes)
struct Acc { double sum = 0; long n = 0; int mx = 0; double th[10] = {}; long nth[10] = {}; };
static std::map<std::string, Acc> g_acc;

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
  Mode prevMode = Mode::KAOS; Overlay prevOv = Overlay::NONE; bool havePrev = false;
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
    double carry = 0;
    auto step = [&](bool touch, int x, int y, int nFrames) {
      for (int f = 0; f < nFrames; ++f) {
        app.onTouch(touch, x, y); app.update(ms); ms += 33;
        { carry += kSampleRate / 30.0; int n = (int)carry; carry -= n; int16_t ab[kBlock]; while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(ab, c); n -= c; } }  // the clock, the meters and the flashes run on the audio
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
        if (havePrev && prevMode == m.mode && prevOv == m.overlay && m.overlay == Overlay::NONE) {
          std::string lab = std::string(ui::modeName(m.mode)) + (touch ? " touch" : " idle") + (m.mode == Mode::STEP && m.stepPlaying ? " playing" : "");
          Acc& a = g_acc[lab];
          a.sum += st.dirtyTiles; ++a.n; a.mx = std::max(a.mx, st.dirtyTiles); a.th[th] += st.dirtyTiles; ++a.nth[th];
        }
        prevMode = m.mode; prevOv = m.overlay; havePrev = true;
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
    // STEP / HARP / KALIMBA (the blue key walks on from GRID)
    auto cell = [&](int stp, int row, int& x, int& y) {
      float rad = layout::kStepHubR + (row + 0.5f) * layout::kStepRowH, a = (layout::stepStartDeg(stp) + layout::kStepDeg * 0.5f) * 3.14159265f / 180.f;
      x = (int)lroundf(layout::kCX + rad * cosf(a)); y = (int)lroundf(layout::kCY + rad * sinf(a));
    };
    key(Key::B); step(false, 0, 0, 6);               // STEP, empty
    for (int sIdx = 0; sIdx < 16; sIdx += 2) { int x, y; cell(sIdx, (sIdx * 3) % 8, x, y); step(true, x, y, 3); step(false, 0, 0, 3); }
    step(true, 233, 15, 3); step(false, 0, 0, 3);   // PLAY (the 12 o'clock bezel button)
    step(false, 0, 0, 100);                          // the hand runs
    { int x, y; cell(5, 2, x, y); step(true, x, y, 3); step(false, 0, 0, 30); }  // edit while it runs
    key(Key::B); step(false, 0, 0, 6);               // HARP
    for (int sIdx : {2, 5, 8}) { step(true, (int)lroundf(layout::harpStringX(sIdx)), 233, 3); step(false, 0, 0, 6); }
    for (int f = 0; f < 12; ++f) step(true, 60 + f * 30, 233, 1);   // a swipe
    step(false, 0, 0, 60);                           // strings ringing out
    key(Key::B); step(false, 0, 0, 6);               // KALIMBA
    for (int rk : {0, 3, 6, 9, 1}) { int x, y, w, h; layout::kalimbaKeyRect(rk, x, y, w, h); step(true, x + w / 2, y + h / 2, 3); step(false, 0, 0, 12); }
    step(false, 0, 0, 40);
  }
  printf("tile_cache: %ld frames, %ld mismatching; %ld two-pass frames, %ld with a clipped redraw; avg dirty tiles %.0f of %d; "
         "replay executes %.0f%% of the recorded calls\n",
         frames, bad, twoPass, clipFrames, dirtySum / frames, TileGfx::kTiles, executedSum + skipped ? 100.0 * executedSum / (executedSum + skipped) : 0.0);
  printf("changed 16x16 tiles per frame (of %d), steady state, all %d themes:  scene | avg  max | per theme avg min..max\n", TileGfx::kTiles, (int)Theme::COUNT);
  for (auto& kv : g_acc) {
    const Acc& a = kv.second;
    double lo = 1e9, hi = 0;
    for (int t = 0; t < 10; ++t) if (a.nth[t]) { double v = a.th[t] / a.nth[t]; lo = std::min(lo, v); hi = std::max(hi, v); }
    printf("  %-18s | %6.1f %4d | %6.1f .. %6.1f   (%ld frames)\n", kv.first.c_str(), a.sum / a.n, a.mx, lo, hi, a.n);
  }
  printf("host time per frame: record pass %.0f us + replay %.0f us (two-pass frames), full draw %.0f us\n", n1 ? p1 / n1 : 0, n1 ? p2 / n1 : 0, n2 ? fullUs / n2 : 0);
  printf("panel flush: in clipped frames %.1f rectangles per frame, %.0f px flushed for %.0f px of changed tiles (x%.2f)\n", nClip ? rectsSum / nClip : 0, nClip ? pushedPx / nClip : 0, nClip ? dirtyPx / nClip : 0, dirtyPx ? pushedPx / dirtyPx : 0);
  CHECK(dirtyPx == 0 || pushedPx < dirtyPx * 2.5);
  CHECK(bad == 0);
  CHECK(twoPass > frames / 4);
  printf(g_fail ? "tile_cache: FAILED\n" : "tile_cache: all passed\n");
  return g_fail ? 1 : 0;
}
