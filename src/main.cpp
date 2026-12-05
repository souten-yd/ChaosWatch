// ChaosWatch CW-01 - device entry point (M5Stack StopWatch, Arduino / M5Unified).
//
// Tasks:
//   core 1  loopTask (Arduino, prio 1)  : M5.update -> input -> App -> renderUi -> push   (UI)
//   core 1  cw_mic   (prio 3, idle)     : codec switch speaker<->mic, queue mic chunks
//   core 0  cw_audio (prio 19)          : engine.render() -> M5.Speaker.playRaw()
//   core 0  spk_task / mic_task (prio 20, M5Unified internal)
#include <Arduino.h>
#include <M5Unified.h>

// loop（描画・設定の保存）のスタックを 8KB → 24KB に。描画の記録・再生と NVS の保存（flush）が同じタスクで走り、
// 実機で残り 416 B まで減って NVS の中で LoadProhibited になった（2026-12-05）。内部 RAM に取られる
SET_LOOP_TASK_STACK_SIZE(24 * 1024);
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
#ifndef CW_RETAINED
#define CW_RETAINED 1
#endif
#ifndef CW_HIST_INTERNAL
#define CW_HIST_INTERNAL 1
#endif
#ifndef CW_ARC_COARSE
#define CW_ARC_COARSE 0
#endif
#define CW_RETAINED_FLAG CW_RETAINED
#define CW_HIST_FLAG CW_HIST_INTERNAL
#define CW_ARC_FLAG CW_ARC_COARSE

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
static uint32_t g_sumSecUs[cw::SEC_COUNT] = {}, g_sumCalls[cw::TileGfx::P_COUNT] = {}, g_sumArea[cw::TileGfx::P_COUNT] = {};
static uint32_t g_sumPass1 = 0, g_sumPass2 = 0, g_sumCmds = 0, g_sumRects = 0, g_sumExec = 0, g_sumSkip = 0, g_sumTwoPass = 0;

// ---- input task -----------------------------------------------------------------------------------
// Touch / keys / IMU are read by a task of their own (core 1, priority 2: above the UI task, so a touch is read even in the
// middle of a 60 ms frame; the reads are I2C waits that do not use the CPU, so the drawing goes on in between). It is the ONLY
// caller of M5.update(). The App is not thread safe: every call into it (here and in loop()) is made while holding g_appMutex.
// The Engine command queue has a single producer at a time because of that mutex. The renderer works on a copy of the model.
// Build switch (bisecting the 7c863a1 slowdown on the device): -DCW_INPUT_TASK=0 reads touch / keys at the frame head, in the pacing wait and
// after the render, on the loop task, without any lock (the pre-7c863a1 behaviour). Default 1 = the input task below.
#ifndef CW_INPUT_TASK
#define CW_INPUT_TASK 1
#endif
static SemaphoreHandle_t g_appMutex = nullptr;
#if CW_INPUT_TASK
struct AppLock {
  AppLock() { xSemaphoreTake(g_appMutex, portMAX_DELAY); }
  ~AppLock() { xSemaphoreGive(g_appMutex); }
};
#else
struct AppLock { AppLock() {} };
#endif
static uint32_t g_inputPolls = 0, g_inputMaxUs = 0;
static TaskHandle_t g_inputTask = nullptr;
#if CW_INPUT_TASK
static void inputTask(void*) {
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(kInputPollMs) > 0 ? pdMS_TO_TICKS(kInputPollMs) : 1);
    uint32_t t0 = micros();
    M5.update();  // I2C: touch, power key; GPIO: the two keys
    {
      AppLock lock;
      g_input.pollFast(g_app);
      g_input.pollSlow(g_app, millis());
    }
    uint32_t dt = micros() - t0;
    ++g_inputPolls;
    if (dt > g_inputMaxUs) g_inputMaxUs = dt;
  }
}
#endif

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
#if CW_INPUT_TASK
  g_appMutex = xSemaphoreCreateMutex();
  // 8 KB internal-RAM stack (the default allocator): nothing here may touch flash (see DevicePlatform::flush)
  xTaskCreatePinnedToCore(inputTask, "cw_input", 8192, nullptr, 2, &g_inputTask, 1);
#endif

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
#if CW_INPUT_TASK
    while (millis() - g_lastFrameMs < kMinFrameMs) vTaskDelay(1);  // (touch is read by the input task)
#else
    while (millis() - g_lastFrameMs < kMinFrameMs) {
      vTaskDelay(pdMS_TO_TICKS(kInputPollMs) > 0 ? pdMS_TO_TICKS(kInputPollMs) : 1);
      M5.update();
      g_input.pollFast(g_app);
    }
#endif
    now = millis();
  } else {
    vTaskDelay(1);  // let IDLE1 / lower-prio work run even when we are behind
    now = millis();
  }
  g_lastFrameMs = now;
  uint32_t t0 = micros();

#if !CW_INPUT_TASK
  M5.update();
  g_input.poll(g_app, now);  // keys + touch + tilt + battery at the frame head
#endif
  // ---- app (under the lock) + a copy of the model for the renderer -----------------------------------
  static cw::UiModel snap;
  {
    AppLock lock;
    g_mic.poll(g_app);
    g_platform.tick(now);
    g_app.setFps(g_fps);
    g_app.update(now);
    snap = g_app.model();
  }
  g_platform.flush(now);  // deferred NVS writes / launcher switch: flash work belongs on this task, outside the lock

  // ---- render (retained mode: only what changed is drawn) + push ------------------------------------
  uint32_t tr = micros();
  cw::TileGfx& tg = g_display.gfx();
  tg.frame([&] { cw::renderUi(tg, snap); });
  uint32_t renderUs = micros() - tr;
  g_display.present();
#if !CW_INPUT_TASK
  M5.update();
  g_input.pollFast(g_app);  // sound before pixels of the next frame: read the touch once more right after the push
#endif

  // ---- stats ----------------------------------------------------------------------------
  uint32_t frameUs = micros() - t0;
  if (frameUs > g_maxFrameUs) g_maxFrameUs = frameUs;
  g_sumRenderUs += renderUs;
  g_sumPushUs += g_display.lastPushUs();
  g_sumDiffUs += g_display.lastDiffUs();
  g_sumDirty += (uint32_t)g_display.lastDirtyTiles();
  {
    const cw::TileGfx::Stats& gs = g_display.gfx().stats();
    for (int i = 0; i < cw::SEC_COUNT; ++i) g_sumSecUs[i] += gs.secUs[i];
    for (int i = 0; i < cw::TileGfx::P_COUNT; ++i) { g_sumCalls[i] += gs.calls[i]; g_sumArea[i] += gs.area[i]; }
    g_sumPass1 += gs.pass1Us; g_sumPass2 += gs.pass2Us; g_sumCmds += (uint32_t)gs.cmds; g_sumRects += (uint32_t)gs.rects;
    g_sumExec += gs.executed; g_sumSkip += gs.skipped; g_sumTwoPass += gs.passes == 2 ? 1 : 0;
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
          "[draw] per frame: time us rest %lu text %lu ring %lu play %lu | retained: two-pass frames %lu/%lu, record %lu us, replay %lu us "
          "(%lu calls recorded, %lu rects, %lu replayed, %lu skipped) | input task: %lu polls, worst %lu us\n",
          (unsigned long)(g_sumSecUs[cw::SEC_CONTENT] / g_frames), (unsigned long)(g_sumSecUs[cw::SEC_TEXT] / g_frames),
          (unsigned long)(g_sumSecUs[cw::SEC_RING] / g_frames), (unsigned long)(g_sumSecUs[cw::SEC_PLAY] / g_frames),
          (unsigned long)g_sumTwoPass, (unsigned long)g_frames, (unsigned long)(g_sumPass1 / g_frames), (unsigned long)(g_sumPass2 / g_frames),
          (unsigned long)(g_sumCmds / g_frames), (unsigned long)(g_sumRects / g_frames), (unsigned long)(g_sumExec / g_frames),
          (unsigned long)(g_sumSkip / g_frames), (unsigned long)g_inputPolls, (unsigned long)g_inputMaxUs);
      g_inputMaxUs = 0;
      Serial.printf("[stack] input task free %u B, loop task free %u B | build: input_task=%d retained=%d hist_internal=%d arc_coarse=%d\n", (unsigned)(g_inputTask ? uxTaskGetStackHighWaterMark(g_inputTask) : 0), (unsigned)uxTaskGetStackHighWaterMark(nullptr), CW_INPUT_TASK, CW_RETAINED_FLAG, CW_HIST_FLAG, CW_ARC_FLAG);
      Serial.printf(
          "[draw] full-draw calls (first pass) screen %lu px %lu line %lu rect %lu rrect %lu circ %lu tri %lu arc %lu | area Kpx screen %lu rect %lu rrect %lu circ %lu tri %lu arc %lu\n",
          (unsigned long)(g_sumCalls[cw::TileGfx::P_SCREEN] / g_frames), (unsigned long)(g_sumCalls[cw::TileGfx::P_PIXEL] / g_frames),
          (unsigned long)(g_sumCalls[cw::TileGfx::P_LINE] / g_frames), (unsigned long)(g_sumCalls[cw::TileGfx::P_RECT] / g_frames),
          (unsigned long)(g_sumCalls[cw::TileGfx::P_RRECT] / g_frames), (unsigned long)(g_sumCalls[cw::TileGfx::P_CIRCLE] / g_frames),
          (unsigned long)(g_sumCalls[cw::TileGfx::P_TRI] / g_frames), (unsigned long)(g_sumCalls[cw::TileGfx::P_ARC] / g_frames),
          (unsigned long)(g_sumArea[cw::TileGfx::P_SCREEN] / g_frames / 1000), (unsigned long)(g_sumArea[cw::TileGfx::P_RECT] / g_frames / 1000),
          (unsigned long)(g_sumArea[cw::TileGfx::P_RRECT] / g_frames / 1000), (unsigned long)(g_sumArea[cw::TileGfx::P_CIRCLE] / g_frames / 1000),
          (unsigned long)(g_sumArea[cw::TileGfx::P_TRI] / g_frames / 1000), (unsigned long)(g_sumArea[cw::TileGfx::P_ARC] / g_frames / 1000));
      {
        float pre, outMax, overPct, kneePct;
        g_engine.limiterReport(pre, outMax, overPct, kneePct);
        Serial.printf("[out] pre-limiter peak %.2f, mix over full scale %.2f %%, soft knee %.2f %%, output peak %.3f (full scale 1.000), speaker master %u\n",
                      pre, overPct, kneePct, outMax, (unsigned)kSpeakerMasterVolume);
      }
      g_maxFrameUs = 0;
      g_audio.resetMaxRender();
    }
    g_frames = 0;
    g_sumRenderUs = g_sumPushUs = g_sumDiffUs = g_sumDirty = 0;
    g_sumPass1 = g_sumPass2 = g_sumCmds = g_sumRects = g_sumExec = g_sumSkip = g_sumTwoPass = 0;
    memset(g_sumSecUs, 0, sizeof g_sumSecUs); memset(g_sumCalls, 0, sizeof g_sumCalls); memset(g_sumArea, 0, sizeof g_sumArea);
    g_fpsWindowStart = now;
  }
}
