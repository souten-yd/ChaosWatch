// ChaosWatch - cw::Platform implementation for the M5Stack StopWatch.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "app/Platform.h"
#include "MicRecorder.h"

namespace cwhal {

class DevicePlatform : public cw::Platform {
 public:
  void begin(MicRecorder* mic);
  // UI task, once per frame, under the App lock: ends vibration pulses.
  void tick(uint32_t nowMs);
  // UI (loop) task ONLY, outside the App lock: the deferred flash work. NVS / the launcher switch touch flash, which stops the
  // instruction / data cache of the whole chip for the duration - they must run on a task with an internal-RAM stack and a
  // normal stack depth (the loop task), never on the input task, and never while the App lock is held.
  void flush(uint32_t nowMs);

  // cw::Platform. Called by the App from the loop task OR from the input task (touch / keys), always under the App lock.
  // saveSettings / saveBlob / returnToLauncher therefore only copy the request; flush() does the flash write later.
  void beginMicRecording(float maxSeconds) override;
  void endMicRecording() override;
  void vibrate(int ms, uint8_t strength) override;
  void saveSettings(const void* data, int len) override;
  int loadSettings(void* data, int maxLen) override;
  void saveBlob(const char* key, const void* data, int len) override;
  int loadBlob(const char* key, void* data, int maxLen) override;
  bool canReturnToLauncher() const override;
  void returnToLauncher() override;

 private:
  MicRecorder* mic_ = nullptr;
  Preferences prefs_;
  bool prefsOk_ = false;
  bool vibOn_ = false;
  uint32_t vibStopMs_ = 0;
  bool vibAvailable_ = true;

  // deferred flash work (see flush())
  SemaphoreHandle_t pmux_ = nullptr;   // protects the pending copies below (requests come from two tasks)
  uint8_t cfgBuf_[256];
  int cfgLen_ = 0;
  bool cfgPending_ = false;
  uint32_t cfgDueMs_ = 0;
  char blobKey_[16] = {};
  uint8_t blobBuf_[4000];
  int blobLen_ = 0;
  bool blobPending_ = false;
  uint32_t blobDueMs_ = 0;
  bool launchReq_ = false;
  static constexpr uint32_t kCoalesceMs = 400;  // wait for the burst of changes to end, then write once
};

}  // namespace cwhal
