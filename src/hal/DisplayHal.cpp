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

  // Center the 466x466 picture on the panel (M5GFX: 468x468 with x offset 6).
  ox_ = (M5.Display.width() - kCanvasW) / 2;
  oy_ = (M5.Display.height() - kCanvasH) / 2;
  if (ox_ < 0) ox_ = 0;
  if (oy_ < 0) oy_ = 0;
  raw_.setOrigin(ox_, oy_);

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
  // band work buffer (internal RAM, DMA-capable preferred): the renderer draws a rectangle band by band here, then each band is copied
  // to the PSRAM framebuffer line by line (see GfxM5::initBand). -DCW_STRIP=0 goes back to drawing straight into the framebuffer.
#ifndef CW_STRIP
#define CW_STRIP 1
#endif
#ifndef CW_STRIP_ROWS
#define CW_STRIP_ROWS 24
#endif
  bandOk_ = false;
  if (CW_STRIP && CW_RETAINED && cmdMem_) {
    for (int rows = CW_STRIP_ROWS; rows >= 8 && !bandOk_; rows /= 2) {
      size_t bytes = (size_t)kCanvasW * rows * 2;
      void* m = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
      if (!m) m = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      if (!m) continue;
      if (raw_.initBand(M5.Display, m, kCanvasW * rows)) { bandOk_ = true; bandMem_ = m; bandRows_ = rows; }
      else heap_caps_free(m);
    }
    tile_.setStrips(bandOk_);
    Serial.printf("[disp] band buffer: %s (%d lines x %d px = %d B internal RAM)\n", bandOk_ ? "on" : "FAILED, drawing straight into the framebuffer",
                  bandRows_, kCanvasW, bandRows_ * kCanvasW * 2);
  } else {
    tile_.setStrips(false);
    Serial.println("[disp] band buffer OFF (build switch CW_STRIP=0 or retained mode off): drawing straight into the framebuffer");
  }
  Serial.printf("[disp] panel %dx%d, picture %dx%d at (%d,%d), drawn straight into the panel framebuffer\n", (int)M5.Display.width(),
                (int)M5.Display.height(), kCanvasW, kCanvasH, ox_, oy_);
  return true;
}

}  // namespace cwhal
