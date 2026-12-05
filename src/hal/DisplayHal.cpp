// ChaosWatch - display HAL.
//
// How the StopWatch display works in M5GFX 0.3.1 (src/M5GFX.cpp, Panel_AMOLED.inl):
//  * Panel_StopWatch (CO5300, QSPI @ 80 MHz) is wrapped in a Panel_AMOLED_Framebuffer with
//    setAutoDisplay(true). M5.Display therefore draws into a PSRAM framebuffer, and every
//    outermost endWrite() calls display(), which streams the dirty rectangle line by line to
//    the panel using two DMA line buffers. That call is synchronous.
//  * So one frame = renderUi() into our canvas -> pushSprite() (PSRAM->PSRAM copy into the
//    framebuffer) -> endWrite() flush (~434 KB over QSPI, ~11 ms at 80 MHz x4).
//  * Wrapping the push in startWrite()/endWrite() guarantees exactly ONE flush per frame.
#include "DisplayHal.h"
#include <string.h>
#include <esp_heap_caps.h>
#include "HalConfig.h"

namespace cwhal {

bool DisplayHal::begin() {
  M5.Display.setBrightness(kBrightness);
  M5.Display.fillScreen(TFT_BLACK);

  // Center the 466x466 canvas on the panel (M5GFX: 468x468 with x offset 6).
  ox_ = (M5.Display.width() - kCanvasW) / 2;
  oy_ = (M5.Display.height() - kCanvasH) / 2;
  if (ox_ < 0) ox_ = 0;
  if (oy_ < 0) oy_ = 0;

  canvas_.setPsram(true);                     // 466*466*2 = 434 KB -> must live in PSRAM
  canvas_.setColorDepth(lgfx::color_depth_t::rgb565_2Byte);
  if (canvas_.createSprite(kCanvasW, kCanvasH) == nullptr) {
    Serial.println("[disp] canvas alloc FAILED (is OPI PSRAM enabled?)");
    return false;
  }
  canvas_.fillScreen(TFT_BLACK);
  // command buffer of the retained-mode frame (PSRAM, 36 B per drawing call)
  constexpr int kCmds = 4096;
  cmdMem_ = heap_caps_malloc((size_t)kCmds * cw::TileGfx::kCmdBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#ifndef CW_RETAINED
#define CW_RETAINED 1
#endif
  if (!CW_RETAINED) { heap_caps_free(cmdMem_); cmdMem_ = nullptr; Serial.println("[disp] retained mode OFF (build switch CW_RETAINED=0): every frame is drawn in full"); }
  else if (cmdMem_) tile_.setCommandBuffer(cmdMem_, kCmds);
  else if (CW_RETAINED) Serial.println("[disp] command buffer alloc FAILED: every frame is drawn in full");
  Serial.printf("[disp] panel %dx%d, canvas %dx%d at (%d,%d)\n", (int)M5.Display.width(),
                (int)M5.Display.height(), kCanvasW, kCanvasH, ox_, oy_);
  return true;
}

void DisplayHal::pushAll() {
  M5.Display.startWrite();
  canvas_.pushSprite(&M5.Display, ox_, oy_);
  M5.Display.endWrite();  // autoDisplay framebuffer -> flush to panel here
}

// Push only what changed. TileGfx mixes every drawing call into a hash of each 16x16 tile it touches; a tile whose
// hash equals last frame's holds exactly last frame's pixels (the renderer is deterministic), so it is not copied
// to the panel framebuffer and not flushed over QSPI. Nothing is read back from PSRAM. Neighbouring dirty tiles of
// a tile row go out as one clipped pushSprite(). Many dirty tiles (> 60 %) -> one plain full push. A full push is
// also forced every 3 s (cures anything the panel lost, e.g. after the mic hand-over) and on the first frame.
// -DCW_FULL_PUSH=1 turns the partial push off (to compare [stat] push numbers on the device).
void DisplayHal::present() {
  uint32_t t0 = micros();
  constexpr int kTile = cw::TileGfx::kTile, kTilesX = cw::TileGfx::kTilesX, kTilesY = cw::TileGfx::kTilesY, kTiles = cw::TileGfx::kTiles;
  const int W = kCanvasW, H = kCanvasH;
  diffUs_ = 0;
#if CW_FULL_PUSH
  pushAll();
  dirtyTiles_ = kTiles;
#else
  int dirty = 0;
  bool d[kTiles];
  bool force = !haveHash_ || ++framesSinceFull_ >= 180;
  for (int i = 0; i < kTiles; ++i) { d[i] = force || tile_.tileDirty(i); dirty += d[i]; }
  dirtyTiles_ = dirty;
  haveHash_ = true;
  int runs = 0;  // each clipped pushSprite is a call of its own: many small runs are slower than one full push
  for (int ty = 0; ty < kTilesY; ++ty)
    for (int tx = 0; tx < kTilesX; ++tx) if (d[ty * kTilesX + tx] && (tx == 0 || !d[ty * kTilesX + tx - 1])) ++runs;
  if (force || dirty > kTiles * 3 / 5 || runs > 40) {
    framesSinceFull_ = 0;
    pushAll();
  } else if (dirty > 0) {
    M5.Display.startWrite();
    for (int ty = 0; ty < kTilesY; ++ty) {
      int tx = 0;
      while (tx < kTilesX) {
        if (!d[ty * kTilesX + tx]) { ++tx; continue; }
        int run = tx;
        while (run + 1 < kTilesX && d[ty * kTilesX + run + 1]) ++run;
        int x = tx * kTile, y = ty * kTile;
        int w = (run + 1) * kTile - x, h = kTile;
        if (x + w > W) w = W - x;
        if (y + h > H) h = H - y;
        M5.Display.setClipRect(ox_ + x, oy_ + y, w, h);
        canvas_.pushSprite(&M5.Display, ox_, oy_);
        tx = run + 1;
      }
    }
    M5.Display.clearClipRect();
    M5.Display.endWrite();
  }
#endif
  pushUs_ = micros() - t0;
}

}  // namespace cwhal
