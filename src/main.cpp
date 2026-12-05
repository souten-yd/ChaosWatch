// ChaosWatch CW-01 - device entry point (M5Stack StopWatch, Arduino / M5Unified).
//
// Tasks:
//   core 1  loopTask (Arduino, prio 1)  : M5.update -> input -> App -> renderUi -> push   (UI)
//   core 1  cw_mic   (prio 3, idle)     : codec switch speaker<->mic, queue mic chunks
//   core 0  cw_audio (prio 19)          : engine.render() -> M5.Speaker.playRaw()
//   core 0  spk_task / mic_task (prio 20, M5Unified internal)
#include <Arduino.h>
#include <M5Unified.h>
#include <esp_heap_caps.h>

#include "chaoscore.h"  // must come first for Arduino IDE library discovery
#include "hal/AudioHal.h"
#include "hal/DevicePlatform.h"
#include "hal/DisplayHal.h"
#include "hal/HalConfig.h"
#include "hal/InputHal.h"
#include "hal/MicRecorder.h"

#ifdef CW_LAUNCHER
#include "launcher/back.h"
#include "launcher/launcher_shim.h"
#ifndef CW_VERSION
#define CW_VERSION "0.1.0"
#endif
#endif

using namespace cwhal;

static cw::Engine g_engine;
static cw::App g_app;
static DisplayHal g_display;
static AudioHal g_audio;
static MicRecorder g_mic;
static DevicePlatform g_platform;
static InputHal g_input;

// fps / timing stats
static uint32_t g_frames = 0;
static uint32_t g_fpsWindowStart = 0;
static float g_fps = 0;
static uint32_t g_lastFrameMs = 0;
static uint32_t g_nextLogMs = 0;
static uint32_t g_maxFrameUs = 0, g_sumRenderUs = 0, g_sumPushUs = 0, g_sumDiffUs = 0, g_sumDirty = 0;
static uint32_t g_sumSecUs[cw::SEC_COUNT] = {}, g_sumCalls[GfxM5::P_COUNT] = {}, g_sumArea[GfxM5::P_COUNT] = {}, g_sumPollUs = 0;

// Called from inside renderUi() (through GfxM5) on the UI task: same thread as App, so no locking is needed.
static void pollWhileDrawing(void*) {
  M5.update();
  g_input.pollFast(g_app);
}

void setup() {
#ifdef CW_LAUNCHER
  launcher::begin("chaoswatch", CW_VERSION);  // 1 回きりの起動: 以後のリセットはランチャーへ戻る
#endif
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.clear_display = true;
  cfg.internal_imu = true;
  cfg.internal_mic = true;
  cfg.internal_spk = true;
  cfg.pmic_button = true;  // BtnPWR via M5PM1
  M5.begin(cfg);
  // 電源の横の緑のライトを消す（利用者 2026-12-05「ChaosWatch 電源横のライト消して」）。M5Unified は StopWatch の起動で
  // M5PM1 の LED_EN を入れる。ControlDeck コンパニオンと同じ消し方
  M5.Power.M5pm1.setLedEnLevel(false);

  Serial.println();
  Serial.println("ChaosWatch CW-01");
  if (M5.getBoard() != m5::board_t::board_M5StopWatch) {
    Serial.printf("[boot] WARNING: board id %d is not M5StopWatch (%d)\n", (int)M5.getBoard(),
                  (int)m5::board_t::board_M5StopWatch);
  }
  Serial.printf("[boot] heap %u, psram %u (total %u)\n", (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getFreePsram(), (unsigned)ESP.getPsramSize());

  g_display.begin();
  g_engine.init();
  g_mic.begin(&g_audio);
  g_platform.begin(&g_mic);
  g_app.init(&g_engine, &g_platform);  // App may loadSettings() / configure the engine here
  g_input.begin(g_display.originX(), g_display.originY());
  g_audio.begin(&g_engine);            // start streaming last, once the engine is configured
  // read touch / keys also while a frame is being drawn (a frame takes tens of ms)
  g_display.gfx().setPollHook(&pollWhileDrawing, nullptr, kDrawPollUs);

  g_fpsWindowStart = g_lastFrameMs = millis();
  g_nextLogMs = g_fpsWindowStart + kLogPeriodMs;
}

void loop() {
#ifdef CW_LAUNCHER
  static bool confirmed = false;
  if (!confirmed && millis() > 30000) {
    confirmed = true;
    launcher::confirm();
  }
#endif
  // ---- frame pacing: cap at ~60 fps, always yield at least 1 tick ----------------------
  uint32_t now = millis();
  uint32_t since = now - g_lastFrameMs;
  if (since < kMinFrameMs) {
    // wait for the next frame in short slices and keep reading the touch panel meanwhile
    while (millis() - g_lastFrameMs < kMinFrameMs) {
      vTaskDelay(pdMS_TO_TICKS(kInputPollMs) > 0 ? pdMS_TO_TICKS(kInputPollMs) : 1);
      M5.update();
      g_input.pollFast(g_app);
    }
    now = millis();
  } else {
    vTaskDelay(1);  // let IDLE1 / lower-prio work run even when we are behind
    now = millis();
  }
  g_lastFrameMs = now;
  uint32_t t0 = micros();

  // ---- input ----------------------------------------------------------------------------
  M5.update();
  g_input.poll(g_app, now);
  g_mic.poll(g_app);
  g_platform.tick(now);

  // ---- app + render ---------------------------------------------------------------------
  g_app.setFps(g_fps);
  g_app.update(now);
  uint32_t tr = micros();
  g_display.gfx().beginFrame();
  cw::renderUi(g_display.gfx(), g_app.model());
  uint32_t renderUs = micros() - tr;
  // sound before pixels: read the touch again after the (long) render, before the panel transfer
  M5.update();
  g_input.pollFast(g_app);
  g_display.present();

  // ---- stats ----------------------------------------------------------------------------
  uint32_t frameUs = micros() - t0;
  if (frameUs > g_maxFrameUs) g_maxFrameUs = frameUs;
  g_sumRenderUs += renderUs;
  g_sumPushUs += g_display.lastPushUs();
  g_sumDiffUs += g_display.lastDiffUs();
  g_sumDirty += (uint32_t)g_display.lastDirtyTiles();
  {
    const GfxM5::Stats& gs = g_display.gfx().stats();
    for (int i = 0; i < cw::SEC_COUNT; ++i) g_sumSecUs[i] += gs.secUs[i];
    for (int i = 0; i < GfxM5::P_COUNT; ++i) { g_sumCalls[i] += gs.calls[i]; g_sumArea[i] += gs.area[i]; }
    g_sumPollUs += gs.pollUs;
  }
  ++g_frames;

  uint32_t win = now - g_fpsWindowStart;
  if (win >= 1000) {
    g_fps = g_frames * 1000.f / (float)win;
    if ((int32_t)(now - g_nextLogMs) >= 0) {
      g_nextLogMs = now + kLogPeriodMs;
      Serial.printf(
          "[stat] fps %.1f | render %lu us push %lu us (diff %lu us, dirty tiles %lu/%d) max frame %lu us | audio blk %lu "
          "underrun %lu maxRender %lu us maxGap %lu us | heap %u (min %u) int-dma %u | psram %u\n",
          g_fps, (unsigned long)(g_sumRenderUs / g_frames), (unsigned long)(g_sumPushUs / g_frames),
          (unsigned long)(g_sumDiffUs / g_frames), (unsigned long)(g_sumDirty / g_frames), 30 * 30,
          (unsigned long)g_maxFrameUs, (unsigned long)g_audio.blocks(), (unsigned long)g_audio.underruns(),
          (unsigned long)g_audio.maxRenderUs(), (unsigned long)g_audio.maxGapUs(), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
          (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL), (unsigned)ESP.getFreePsram());
      Serial.printf(
          "[draw] per frame: time us rest %lu text %lu ring %lu play %lu (poll %lu) | calls screen %lu px %lu line %lu rect %lu rrect %lu circ %lu tri %lu arc %lu"
          " | area Kpx screen %lu rect %lu rrect %lu circ %lu tri %lu arc %lu\n",
          (unsigned long)(g_sumSecUs[cw::SEC_CONTENT] / g_frames), (unsigned long)(g_sumSecUs[cw::SEC_TEXT] / g_frames),
          (unsigned long)(g_sumSecUs[cw::SEC_RING] / g_frames), (unsigned long)(g_sumSecUs[cw::SEC_PLAY] / g_frames),
          (unsigned long)(g_sumPollUs / g_frames), (unsigned long)(g_sumCalls[GfxM5::P_SCREEN] / g_frames),
          (unsigned long)(g_sumCalls[GfxM5::P_PIXEL] / g_frames), (unsigned long)(g_sumCalls[GfxM5::P_LINE] / g_frames),
          (unsigned long)(g_sumCalls[GfxM5::P_RECT] / g_frames), (unsigned long)(g_sumCalls[GfxM5::P_RRECT] / g_frames),
          (unsigned long)(g_sumCalls[GfxM5::P_CIRCLE] / g_frames), (unsigned long)(g_sumCalls[GfxM5::P_TRI] / g_frames),
          (unsigned long)(g_sumCalls[GfxM5::P_ARC] / g_frames), (unsigned long)(g_sumArea[GfxM5::P_SCREEN] / g_frames / 1000),
          (unsigned long)(g_sumArea[GfxM5::P_RECT] / g_frames / 1000), (unsigned long)(g_sumArea[GfxM5::P_RRECT] / g_frames / 1000),
          (unsigned long)(g_sumArea[GfxM5::P_CIRCLE] / g_frames / 1000), (unsigned long)(g_sumArea[GfxM5::P_TRI] / g_frames / 1000),
          (unsigned long)(g_sumArea[GfxM5::P_ARC] / g_frames / 1000));
      g_maxFrameUs = 0;
      g_audio.resetMaxRender();
    }
    g_frames = 0;
    g_sumRenderUs = g_sumPushUs = g_sumDiffUs = g_sumDirty = g_sumPollUs = 0;
    memset(g_sumSecUs, 0, sizeof g_sumSecUs); memset(g_sumCalls, 0, sizeof g_sumCalls); memset(g_sumArea, 0, sizeof g_sumArea);
    g_fpsWindowStart = now;
  }
}
