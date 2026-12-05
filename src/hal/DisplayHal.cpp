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
  Serial.printf("[disp] panel %dx%d, canvas %dx%d at (%d,%d)\n", (int)M5.Display.width(),
                (int)M5.Display.height(), kCanvasW, kCanvasH, ox_, oy_);
  return true;
}

void DisplayHal::pushAll() {
  M5.Display.startWrite();
  canvas_.pushSprite(&M5.Display, ox_, oy_);
  M5.Display.endWrite();  // autoDisplay framebuffer -> flush to panel here
}

// Push only what changed. The frame is hashed in 16x16 tiles (one pass over the canvas, 32-bit reads); a tile
// whose hash equals last frame's is not copied to the panel framebuffer, so it is not flushed over QSPI either
// (Panel_AMOLED_Framebuffer flushes the dirty rectangle). Neighbouring dirty tiles of a tile row are pushed as
// one clipped pushSprite(). Many dirty tiles (> kFullPushTiles) -> one plain full push (cheaper than many calls).
// -DCW_FULL_PUSH=1 turns this off (to compare [stat] push / diff numbers on the device).
void DisplayHal::present() {
  uint32_t t0 = micros();
#if CW_FULL_PUSH
  pushAll();
  dirtyTiles_ = kTilesX * kTilesY; diffUs_ = 0;
#else
  const int W = kCanvasW, H = kCanvasH;
  const uint32_t* base = (const uint32_t*)canvas_.getBuffer();  // rows are W*2 bytes (466 px = 233 words, 4-byte aligned)
  const int wordsPerRow = W / 2;
  uint32_t newHash[kTilesX * kTilesY];
  for (int ty = 0; ty < kTilesY; ++ty) {
    uint32_t acc[kTilesX];
    for (int i = 0; i < kTilesX; ++i) acc[i] = 2166136261u;
    int y1 = ty * kTile + kTile; if (y1 > H) y1 = H;
    for (int y = ty * kTile; y < y1; ++y) {
      const uint32_t* row = base + (size_t)y * wordsPerRow;
      for (int tx = 0; tx < kTilesX; ++tx) {
        int w0 = tx * (kTile / 2), w1 = w0 + kTile / 2; if (w1 > wordsPerRow) w1 = wordsPerRow;
        uint32_t h = acc[tx];
        for (int w = w0; w < w1; ++w) h = (h ^ row[w]) * 16777619u;
        acc[tx] = h;
      }
    }
    for (int i = 0; i < kTilesX; ++i) newHash[ty * kTilesX + i] = acc[i];
  }
  diffUs_ = micros() - t0;
  int dirty = 0;
  bool d[kTilesX * kTilesY];
  for (int i = 0; i < kTilesX * kTilesY; ++i) { d[i] = !haveHash_ || newHash[i] != tileHash_[i]; dirty += d[i]; }
  dirtyTiles_ = dirty;
  memcpy(tileHash_, newHash, sizeof tileHash_);
  haveHash_ = true;
  constexpr int kFullPushTiles = (kTilesX * kTilesY) * 3 / 5;
  if (dirty > kFullPushTiles) {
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
