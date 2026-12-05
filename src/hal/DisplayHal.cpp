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
  uint32_t t0 = micros();
  M5.Display.startWrite();
  canvas_.pushSprite(&M5.Display, ox_, oy_);
  uint32_t t1 = micros();
  M5.Display.endWrite();  // autoDisplay framebuffer -> flush to panel here
  copyUs_ += t1 - t0;
  flushUs_ += micros() - t1;
  pushPx_ += (uint32_t)kCanvasW * kCanvasH;
  ++pushRects_;
}

// Push only what changed. TileGfx mixes every drawing call into a hash of each 16x16 tile it touches; a tile whose hash equals
// last frame's holds exactly last frame's pixels (the renderer is deterministic). The changed tiles are grouped into at most 8
// rectangles (TileGfx::clusterDirty). Each rectangle gets its own startWrite / clip / pushSprite / endWrite: the panel framebuffer
// (Panel_AMOLED_Framebuffer, autoDisplay) flushes the bounding box of everything written inside one startWrite..endWrite, so ONE
// write for scattered changes would flush a box around all of them (= the whole screen); one write per rectangle flushes only
// that rectangle. If the rectangles together cover more than 60 % of the screen, or on the first frame and every 3 s, one plain
// full push. -DCW_FULL_PUSH=1 always pushes the whole canvas (to compare [stat] numbers on the device).
void DisplayHal::present() {
  uint32_t t0 = micros();
  diffUs_ = 0; pushPx_ = 0; pushRects_ = 0; copyUs_ = 0; flushUs_ = 0;
  constexpr int kTiles = cw::TileGfx::kTiles;
  dirtyTiles_ = kTiles;
#if CW_FULL_PUSH
  pushAll();
#else
  int dirty = 0;
  for (int i = 0; i < kTiles; ++i) dirty += tile_.tileDirty(i) ? 1 : 0;
  dirtyTiles_ = dirty;
  bool force = !haveHash_ || ++framesSinceFull_ >= 180;
  haveHash_ = true;
  cw::TileGfx::PixRect rs[8];
  int n = 0;
  uint32_t area = 0;
  if (!force && dirty > 0) {
    n = tile_.clusterDirty(rs, 8);
    for (int i = 0; i < n; ++i) area += (uint32_t)(rs[i].x1 - rs[i].x0 + 1) * (uint32_t)(rs[i].y1 - rs[i].y0 + 1);
  }
  if (force || area > (uint32_t)kCanvasW * kCanvasH * 6 / 10) {
    framesSinceFull_ = 0;
    pushAll();
  } else {
    for (int i = 0; i < n; ++i) {
      int w = rs[i].x1 - rs[i].x0 + 1, h = rs[i].y1 - rs[i].y0 + 1;
      uint32_t a = micros();
      M5.Display.startWrite();
      M5.Display.setClipRect(ox_ + rs[i].x0, oy_ + rs[i].y0, w, h);
      canvas_.pushSprite(&M5.Display, ox_, oy_);
      M5.Display.clearClipRect();
      uint32_t b = micros();
      M5.Display.endWrite();  // flushes just this rectangle
      copyUs_ += b - a;
      flushUs_ += micros() - b;
      pushPx_ += (uint32_t)w * h;
      ++pushRects_;
    }
  }
#endif
  pushUs_ = micros() - t0;
}

}  // namespace cwhal
