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
  // UI task, once per frame: ends vibration pulses.
  void tick(uint32_t nowMs);

  // cw::Platform (all called from the UI task by the App)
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
};

}  // namespace cwhal
