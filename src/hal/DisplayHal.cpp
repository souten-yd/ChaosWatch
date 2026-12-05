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

void DisplayHal::present() {
  uint32_t t0 = micros();
  M5.Display.startWrite();
  canvas_.pushSprite(&M5.Display, ox_, oy_);
  M5.Display.endWrite();  // autoDisplay framebuffer -> flush to panel here
  pushUs_ = micros() - t0;
}

}  // namespace cwhal
