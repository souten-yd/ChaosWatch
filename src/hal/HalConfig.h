// ChaosWatch - device HAL tuning constants (M5Stack StopWatch, ESP32-S3).
#pragma once
#include <stdint.h>

namespace cwhal {

// ---- display ----
constexpr int kCanvasW = 466;           // UI canvas (round AMOLED visible area)
constexpr int kCanvasH = 466;
constexpr uint8_t kBrightness = 150;    // 0..255; AMOLED, mostly-black UI -> moderate is plenty
constexpr uint32_t kMinFrameMs = 16;    // cap at ~60 fps (leave CPU / I2C time to others)
#ifndef CW_FULL_PUSH
#define CW_FULL_PUSH 0                  // 1 = push the whole canvas every frame (the pre-0.2 behaviour)
#endif

// ---- audio out ----
constexpr int kAudioBuffers = 3;        // rotating render buffers (>= 3, see AudioHal.cpp)
// Speaker master volume. M5Unified's gain is magnification * (master/255)^2 * ch/255 and the
// StopWatch preset uses magnification 4, so 128 == unity gain for full-scale int16. The user
// volume is applied inside the engine (Engine::setMasterVolume).
// CoreS3 (CW_BOARD_CORES3): M5Unified.inl (_begin_spk, case board_M5StackCoreS3) sets magnification 4 as well, so the same
// arithmetic holds and 128 is unity: gain = 4 * (112/255)^2 = 0.77 (-2.3 dB). The AW88298 amplifier is left at its full volume register
// by M5Unified (_speaker_enabled_cb_cores3: reg 0x0C = 0x0064), and the CoreS3 speaker (1 W, small cavity) distorts near full scale
// like the StopWatch's, so the same "a little under unity" value is the starting point (tune on the device: -DCW_SPK_MASTER=NNN).
#ifndef CW_SPK_MASTER
#define CW_SPK_MASTER 112   // 128 = unity; 112 = -2.4 dB: the small speaker / amplifier distorts near full scale (tune with -DCW_SPK_MASTER=NNN)
#endif
constexpr uint8_t kSpeakerMasterVolume = CW_SPK_MASTER;
constexpr uint8_t kSpeakerTaskPriority = 20;  // M5Unified spk_task (core 0)
constexpr uint8_t kAudioTaskPriority = 19;    // our engine.render() task (core 0)
constexpr int kAudioTaskCore = 0;
constexpr uint32_t kAudioTaskStack = 6144;
constexpr size_t kSpeakerDmaBufLen = 128;     // frames per I2S DMA buffer
constexpr size_t kSpeakerDmaBufCount = 6;     // 6 x 128 / 32 kHz = 24 ms DMA latency (8 = 32 ms was smooth, 4 = 16 ms underran on busy frames)
constexpr uint32_t kInputPollMs = 4;          // touch is read every 4 ms while waiting for the next frame

// ---- mic ----
constexpr uint32_t kMicSampleRate = 24000;
constexpr float kMicMaxSeconds = 6.0f;        // single PSRAM buffer sized for this
constexpr size_t kMicChunk = 1200;            // samples per Mic.record() request (50 ms)
constexpr uint8_t kMicTaskPriority = 20;      // M5Unified mic_task (core 0)
constexpr uint32_t kMicWorkerStack = 4096;    // our codec-switch / queueing task (core 1)
constexpr uint8_t kMicWorkerPriority = 3;
// The ES8311 delivers digital zeros for up to ~1 s after its analog stage powers up
// (see M5Unified Mic_Class.hpp). Leading samples with |s| <= this are trimmed.
constexpr int kMicTrimThreshold = 2;
constexpr float kMicTrimMaxSeconds = 1.5f;

// ---- input ----
constexpr uint32_t kImuPeriodMs = 50;         // 20 Hz tilt
constexpr float kTiltLowpass = 0.35f;         // per 50 ms step
constexpr uint32_t kBatteryPeriodMs = 5000;
constexpr uint32_t kLogPeriodMs = 5000;

}  // namespace cwhal

// IMU -> screen tilt mapping. The BMI270 mounting orientation relative to the panel is not
// documented; adjust on hardware so that tilting the right edge down gives +x and tilting the
// bottom edge down gives +y. ax/ay/az are in g.
// CoreS3: the BMI270 axes are NOT remapped by M5Unified for this board (IMU_Class.inl only inverts the CoreS3's magnetometer Y/Z),
// so ax / ay are the chip's own axes. Nothing in the library sources says how the chip sits relative to the 320x240 LCD, so the
// default is the StopWatch rule (right edge down -> +x, bottom edge down -> +y) as a PROVISIONAL guess - to be corrected on the device
// (flip a sign or swap ax / ay in these two macros, or build with -DCW_TILT_X=... -DCW_TILT_Y=...).
#ifndef CW_TILT_X
#define CW_TILT_X(ax, ay, az) (ax)
#endif
#ifndef CW_TILT_Y
#define CW_TILT_Y(ax, ay, az) (-(ay))
#endif
