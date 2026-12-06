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
#include "hal/ScreenShot.h"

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
#define CW_HIST_INTERNAL 0   // FX history in PSRAM (no speed difference measured; 64 KB of internal RAM saved)
#endif
#ifndef CW_STRIP
#define CW_STRIP 1
#endif
#ifndef CW_ARC_COARSE
#define CW_ARC_COARSE 1
#endif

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
static uint32_t g_maxFrameUs = 0, g_sumRenderUs = 0, g_sumPushUs = 0, g_sumDiffUs = 0, g_sumDirty = 0, g_sumCopyUs = 0, g_sumFlushUs = 0, g_sumPushPx = 0, g_sumPushRects = 0;
static uint32_t g_sumSecUs[cw::SEC_COUNT] = {}, g_sumCalls[cw::TileGfx::P_COUNT] = {}, g_sumArea[cw::TileGfx::P_COUNT] = {};
static uint32_t g_sumSecTri[cw::SEC_COUNT] = {};
static uint32_t g_sumPass1 = 0, g_sumPass2 = 0, g_sumCmds = 0, g_sumRects = 0, g_sumExec = 0, g_sumSkip = 0, g_sumTwoPass = 0, g_sumBands = 0, g_sumBandDraw = 0, g_sumBandCopy = 0;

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
  cfg.pmic_button = true;  // BtnPWR via the PMIC (StopWatch: M5PM1, CoreS3: AXP2101 getPekPress, M5Unified.inl update(): _use_pmic_button)
  M5.begin(cfg);
  // 電源の横の緑のライトを消す（利用者 2026-12-05「ChaosWatch 電源横のライト消して」）。M5Unified は StopWatch の起動で
  // M5PM1 の LED_EN を入れる。ControlDeck コンパニオンと同じ消し方
#ifndef CW_BOARD_CORES3
  M5.Power.M5pm1.setLedEnLevel(false);  // StopWatch only (the CoreS3 has an AXP2101 and no such LED)
#endif

  Serial.println();
#ifdef CW_BOARD_CORES3
  Serial.println("ChaosWatch CW-01 (M5Stack CoreS3, native 320x240 UI)");
  if (M5.getBoard() != m5::board_t::board_M5StackCoreS3 && M5.getBoard() != m5::board_t::board_M5StackCoreS3SE) {
    Serial.printf("[boot] WARNING: board id %d is not M5StackCoreS3 (%d)\n", (int)M5.getBoard(),
                  (int)m5::board_t::board_M5StackCoreS3);
  }
#else
  Serial.println("ChaosWatch CW-01");
  if (M5.getBoard() != m5::board_t::board_M5StopWatch) {
    Serial.printf("[boot] WARNING: board id %d is not M5StopWatch (%d)\n", (int)M5.getBoard(),
                  (int)m5::board_t::board_M5StopWatch);
  }
#endif
  Serial.printf("[boot] heap %u, psram %u (total %u)\n", (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getFreePsram(), (unsigned)ESP.getPsramSize());

  g_display.begin();
  g_engine.init();
  g_mic.begin(&g_audio);
  g_platform.begin(&g_mic);
  g_app.init(&g_engine, &g_platform);  // App may loadSettings() / configure the engine here
  g_input.begin(g_display.originX(), g_display.originY());
  g_audio.begin(&g_engine);            // start streaming last, once the engine is configured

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

  M5.update();
  g_input.poll(g_app, now);  // keys + touch + tilt + battery at the frame head
  // ---- app (under the lock) + a copy of the model for the renderer -----------------------------------
  static cw::UiModel snap;
  g_mic.poll(g_app);
  g_platform.tick(now);
  g_app.setFps(g_fps);
  g_app.update(now);
  snap = g_app.model();
  g_platform.flush(now);  // deferred NVS writes / launcher switch: flash work belongs on this task, outside the lock

  // ---- render (retained mode: only what changed is drawn) + push ------------------------------------
  uint32_t tr = micros();
  cw::TileGfx& tg = g_display.gfx();
  tg.frame([&] { cw::renderUi(tg, snap); });
  uint32_t flushUs = g_display.takeFlushUs();  // the panel flushes happen inside frame(): one per redrawn rectangle
  uint32_t renderUs = micros() - tr - flushUs;  // drawing into the framebuffer (and recording) without the flush
  M5.update();
  g_input.pollFast(g_app);  // read the touch once more right after the push
  serviceShot();            // serial "shot" -> dump the LCD (tools/serial_shot.py); here, so it never races the drawing

  // ---- stats ----------------------------------------------------------------------------
  uint32_t frameUs = micros() - t0;
  if (frameUs > g_maxFrameUs) g_maxFrameUs = frameUs;
  g_sumRenderUs += renderUs;
  {
    g_display.takeFlushes();
    g_sumFlushUs += flushUs;
    g_sumPushUs += flushUs;  // the panel flush is the whole push now (there is no framebuffer copy any more)
    g_sumPushPx += g_display.gfx().stats().pushPx;
    g_sumPushRects += (uint32_t)g_display.gfx().stats().pushRects;
    g_sumDirty += (uint32_t)g_display.gfx().stats().dirtyTiles;
  }
  {
    const cw::TileGfx::Stats& gs = g_display.gfx().stats();
    for (int i = 0; i < cw::SEC_COUNT; ++i) g_sumSecUs[i] += gs.secUs[i];
    for (int i = 0; i < cw::TileGfx::P_COUNT; ++i) { g_sumCalls[i] += gs.calls[i]; g_sumArea[i] += gs.area[i]; }
    for (int i = 0; i < cw::SEC_COUNT; ++i) g_sumSecTri[i] += gs.secTri[i];
    g_sumPass1 += gs.pass1Us; g_sumPass2 += gs.pass2Us; g_sumCmds += (uint32_t)gs.cmds; g_sumRects += (uint32_t)gs.rects;
    g_sumExec += gs.executed; g_sumSkip += gs.skipped; g_sumTwoPass += gs.passes == 2 ? 1 : 0;
    g_sumBands += (uint32_t)gs.bands; g_sumBandDraw += gs.bandDrawUs; g_sumBandCopy += gs.bandCopyUs;
  }
  ++g_frames;

  uint32_t win = now - g_fpsWindowStart;
  if (win >= 1000) {
    g_fps = g_frames * 1000.f / (float)win;
    if ((int32_t)(now - g_nextLogMs) >= 0) {
      g_nextLogMs = now + kLogPeriodMs;
      Serial.printf(
          "[stat] fps %.1f | render %lu us push %lu us (panel flush, %lu rects, %lu Kpx sent, dirty tiles %lu/%d; no framebuffer copy) max frame %lu us | audio blk %lu "
          "underrun %lu maxRender %lu us maxGap %lu us | heap %u (min %u) int-dma %u | psram %u\n",
          g_fps, (unsigned long)(g_sumRenderUs / g_frames), (unsigned long)(g_sumPushUs / g_frames),
          (unsigned long)(g_sumPushRects / g_frames),
          (unsigned long)(g_sumPushPx / g_frames / 1000), (unsigned long)(g_sumDirty / g_frames), g_display.gfx().tiles(),
          (unsigned long)g_maxFrameUs, (unsigned long)g_audio.blocks(), (unsigned long)g_audio.underruns(),
          (unsigned long)g_audio.maxRenderUs(), (unsigned long)g_audio.maxGapUs(), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
          (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL), (unsigned)ESP.getFreePsram());
      Serial.printf(
          "[draw] per frame: time us rest %lu text %lu ring %lu play %lu | retained: two-pass frames %lu/%lu, record %lu us, replay %lu us "
          "(%lu calls recorded, %lu rects, %lu replayed, %lu skipped)\n",
          (unsigned long)(g_sumSecUs[cw::SEC_CONTENT] / g_frames), (unsigned long)(g_sumSecUs[cw::SEC_TEXT] / g_frames),
          (unsigned long)(g_sumSecUs[cw::SEC_RING] / g_frames), (unsigned long)(g_sumSecUs[cw::SEC_PLAY] / g_frames),
          (unsigned long)g_sumTwoPass, (unsigned long)g_frames, (unsigned long)(g_sumPass1 / g_frames), (unsigned long)(g_sumPass2 / g_frames),
          (unsigned long)(g_sumCmds / g_frames), (unsigned long)(g_sumRects / g_frames), (unsigned long)(g_sumExec / g_frames),
          (unsigned long)(g_sumSkip / g_frames));
      Serial.printf("[draw] strip: bands %lu per frame, draw into bands %lu us, send/copy to the panel %lu us (CoreS3: start the SPI DMA of a band + wait for the previous one; StopWatch: copy to the framebuffer; both included in replay above; the last DMA wait is in push) | 0 bands = CW_STRIP off / frame drawn directly | mode %d theme %d\n",
                    (unsigned long)(g_sumBands / g_frames), (unsigned long)(g_sumBandDraw / g_frames), (unsigned long)(g_sumBandCopy / g_frames),
                    (int)snap.mode, (int)snap.theme);
      Serial.printf("[stack] loop task free %u B | build: retained=%d strip=%d hist_internal=%d arc_coarse=%d\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr), CW_RETAINED, CW_STRIP, CW_HIST_INTERNAL, CW_ARC_COARSE);
      Serial.printf("[draw] triangles per frame by part: rest %lu text %lu ring %lu play %lu bg %lu spectrum %lu figure %lu trail %lu\n",
                    (unsigned long)(g_sumSecTri[cw::SEC_CONTENT] / g_frames), (unsigned long)(g_sumSecTri[cw::SEC_TEXT] / g_frames),
                    (unsigned long)(g_sumSecTri[cw::SEC_RING] / g_frames), (unsigned long)(g_sumSecTri[cw::SEC_PLAY] / g_frames),
                    (unsigned long)(g_sumSecTri[cw::SEC_BG] / g_frames), (unsigned long)(g_sumSecTri[cw::SEC_SPEC] / g_frames),
                    (unsigned long)(g_sumSecTri[cw::SEC_FIG] / g_frames), (unsigned long)(g_sumSecTri[cw::SEC_TRAIL] / g_frames));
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
      {
        // audio speed: blocks made in this window / blocks that real time needs (32000 / 128 = 250 per second). Below ~100 % the music
        // runs slower than the clock (render() is behind); over4ms counts the blocks that took longer than their own 4 ms.
        static uint32_t lastStatMs = 0;
        uint32_t span = lastStatMs ? now - lastStatMs : 0;
        lastStatMs = now;
        cwhal::AudioHal::Window w = g_audio.takeWindow();
        uint32_t want = (uint32_t)((uint64_t)span * cw::kSampleRate / cw::kBlock / 1000);
        Serial.printf("[audio] speed %lu %% (%lu of %lu blocks in %lu ms) over4ms %lu avgRender %lu us shed %d keys %d\n",
                      want ? (unsigned long)(100ull * w.blocks / want) : 0ul, (unsigned long)w.blocks, (unsigned long)want,
                      (unsigned long)span, (unsigned long)w.overBudget, (unsigned long)w.avgRenderUs, w.shed, g_engine.keyVoicesActive());
      }
      g_maxFrameUs = 0;
      g_audio.resetMaxRender();
    }
    g_frames = 0;
    g_sumRenderUs = g_sumPushUs = g_sumDiffUs = g_sumDirty = 0;
    g_sumCopyUs = g_sumFlushUs = g_sumPushPx = g_sumPushRects = 0;
    memset(g_sumSecTri, 0, sizeof g_sumSecTri);
    g_sumPass1 = g_sumPass2 = g_sumCmds = g_sumRects = g_sumExec = g_sumSkip = g_sumTwoPass = g_sumBands = g_sumBandDraw = g_sumBandCopy = 0;
    memset(g_sumSecUs, 0, sizeof g_sumSecUs); memset(g_sumCalls, 0, sizeof g_sumCalls); memset(g_sumArea, 0, sizeof g_sumArea);
    g_fpsWindowStart = now;
  }
}
