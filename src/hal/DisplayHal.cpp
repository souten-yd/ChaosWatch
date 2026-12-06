// ChaosWatch - display HAL.
//
// How the StopWatch display works in M5GFX 0.3.1 (src/M5GFX.cpp, Panel_AMOLED.inl, Panel_FrameBufferBase.inl):
//  * Panel_StopWatch (CO5300, QSPI @ 80 MHz) is wrapped in a Panel_AMOLED_Framebuffer with setAutoDisplay(true). M5.Display therefore
//    draws into a PSRAM framebuffer; every drawing call widens _range_mod (the written range), and the outermost endWrite() calls
//    display(), which copies that range line by line into DMA line buffers and streams it to the panel. Synchronous.
//  * We draw into that framebuffer directly (GfxM5): no second PSRAM sprite, no sprite -> framebuffer copy. cw::TileGfx wraps each
//    redrawn rectangle in beginBatch()/endBatch() (= startWrite / endWrite), so the flush covers just that rectangle.
#include "DisplayHal.h"
#include <esp_heap_caps.h>
#include "HalConfig.h"

namespace cwhal {

bool DisplayHal::begin() {
  M5.Display.setBrightness(kBrightness);
  M5.Display.fillScreen(TFT_BLACK);

#ifdef CW_BOARD_CORES3
  // 320x240 RGB565 canvas (153.6 KB) for the CoreS3 picture, in PSRAM. It used to go to internal RAM first: that left about
  // 7 KB of internal DMA memory, and M5GFX Bus_SPI::addDMAQueue (Bus_SPI.inl:1311) could not grow its DMA descriptor list
  // during pushSprite -> StoreProhibited at boot on the device (2026-12-06). CW_S3_CANVAS_INTERNAL=1 brings the old order back.
#ifndef CW_S3_CANVAS_INTERNAL
#define CW_S3_CANVAS_INTERNAL 0
#endif
  canvas_.setColorDepth(16);
  bool inInternal = false;
  if (CW_S3_CANVAS_INTERNAL) {
    canvas_.setPsram(false);
    inInternal = canvas_.createSprite(cw::s3::kW, cw::s3::kH) != nullptr;
  }
  if (!inInternal) {
    canvas_.setPsram(true);
    if (!canvas_.createSprite(cw::s3::kW, cw::s3::kH)) Serial.println("[disp] 320x240 canvas alloc FAILED");
  }
  canvas_.fillScreen(TFT_BLACK);
  ox_ = oy_ = 0;
  tile_.setFullEvery(1800);  // a forced full redraw costs a 30 ms SPI push here: once a minute is enough as a safety net
#else
  // Center the 466x466 picture on the panel (M5GFX: 468x468 with x offset 6).
  ox_ = (M5.Display.width() - kCanvasW) / 2;
  oy_ = (M5.Display.height() - kCanvasH) / 2;
  if (ox_ < 0) ox_ = 0;
  if (oy_ < 0) oy_ = 0;
  raw_.setOrigin(ox_, oy_);
#endif

  // command buffer of the retained-mode frame (PSRAM, 36 B per drawing call)
  constexpr int kCmds = 4096;
#ifndef CW_RETAINED
#define CW_RETAINED 1
#endif
  if (CW_RETAINED) {
    cmdMem_ = heap_caps_malloc((size_t)kCmds * cw::TileGfx::kCmdBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (cmdMem_) tile_.setCommandBuffer(cmdMem_, kCmds);
    else Serial.println("[disp] command buffer alloc FAILED: every frame is drawn in full");
  } else {
    Serial.println("[disp] retained mode OFF (build switch CW_RETAINED=0): every frame is drawn in full");
  }
#ifdef CW_BOARD_CORES3
  Serial.printf("[disp] CoreS3 panel %dx%d, native %dx%d picture in a canvas (%s), %d x %d tiles, changed rectangles are sent over SPI\n",
                (int)M5.Display.width(), (int)M5.Display.height(), cw::s3::kW, cw::s3::kH, inInternal ? "internal RAM" : "PSRAM",
                tile_.tilesX(), tile_.tilesY());
#else
  Serial.printf("[disp] panel %dx%d, picture %dx%d at (%d,%d), drawn straight into the panel framebuffer\n", (int)M5.Display.width(),
                (int)M5.Display.height(), kCanvasW, kCanvasH, ox_, oy_);
#endif
  return true;
}

}  // namespace cwhal
