// ChaosWatch - cw::Platform implementation for the M5Stack StopWatch.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#ifdef CW_BOARD_CORES3
#include <esp_partition.h>
#endif
#include "app/Platform.h"
#include "MicRecorder.h"

namespace cwhal {

class DevicePlatform : public cw::Platform {
 public:
  void begin(MicRecorder* mic);
  // UI task, once per frame, under the App lock: ends vibration pulses.
  void tick(uint32_t nowMs);
  // Loop task only: the deferred flash work (NVS / the launcher switch stop the cache of the whole chip while they run).
  void flush(uint32_t nowMs);

  // cw::Platform (called by the App on the loop task). saveSettings / saveBlob / returnToLauncher only copy the request;
  // flush() does the flash write later (one write after a burst of changes).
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
#ifdef CW_BOARD_CORES3
  const esp_partition_t* backPart_ = nullptr;  // the other OTA slot, when it holds a valid app (CoreS3)
#endif
  static constexpr uint32_t kCoalesceMs = 400;  // wait for the burst of changes to end, then write once
};

}  // namespace cwhal
