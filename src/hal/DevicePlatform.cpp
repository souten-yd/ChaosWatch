// ChaosWatch - platform services.
//
// Haptics: M5Unified 0.3.1 Power_Class::setVibration(uint8_t level) - on the StopWatch this
// drives M5IOE1 PWM ch1 -> IO9 (motor) at 2 kHz with a 12-bit duty = level * 4095 / 255
// (0 = stop). It is a few I2C writes, so it is done on the UI task only; vibrate() starts the
// motor and tick() stops it - never blocks.
//
// Settings: Arduino Preferences (NVS), namespace "chaoswatch", key "cfg".
#include "DevicePlatform.h"
#include <M5Unified.h>
#ifdef CW_LAUNCHER
#include "../launcher/back.h"
#endif

namespace cwhal {

static const char* kNvsNamespace = "chaoswatch";
static const char* kNvsKey = "cfg";

void DevicePlatform::begin(MicRecorder* mic) {
  mic_ = mic;
  prefsOk_ = prefs_.begin(kNvsNamespace, false);
  if (!prefsOk_) Serial.println("[nvs] Preferences.begin FAILED");
  vibAvailable_ = (M5.Power.getPowerOutputCaps() & m5::Power_Class::cap_set_vibration) != 0;
  if (!vibAvailable_) Serial.println("[haptic] no vibration capability reported");
}

void DevicePlatform::tick(uint32_t nowMs) {
  if (vibOn_ && (int32_t)(nowMs - vibStopMs_) >= 0) {
    M5.Power.setVibration(0);
    vibOn_ = false;
  }
}

void DevicePlatform::beginMicRecording(float maxSeconds) {
  if (mic_) mic_->start(maxSeconds);
}

void DevicePlatform::endMicRecording() {
  if (mic_) mic_->stop();
}

void DevicePlatform::vibrate(int ms, uint8_t strength) {
  if (!vibAvailable_ || ms <= 0 || strength == 0) return;
  if (ms > 1000) ms = 1000;
  M5.Power.setVibration(strength);
  uint32_t stop = millis() + (uint32_t)ms;
  // overlapping pulses: extend, never shorten
  if (!vibOn_ || (int32_t)(stop - vibStopMs_) > 0) vibStopMs_ = stop;
  vibOn_ = true;
}

void DevicePlatform::saveSettings(const void* data, int len) {
  if (!prefsOk_ || !data || len <= 0) return;
  // Avoid needless flash wear: only write when the blob changed.
  size_t cur = prefs_.isKey(kNvsKey) ? prefs_.getBytesLength(kNvsKey) : 0;
  if (cur == (size_t)len && len <= 256) {
    uint8_t old[256];
    if (prefs_.getBytes(kNvsKey, old, (size_t)len) == (size_t)len && memcmp(old, data, (size_t)len) == 0) return;
  }
  prefs_.putBytes(kNvsKey, data, (size_t)len);
}

int DevicePlatform::loadSettings(void* data, int maxLen) {
  if (!prefsOk_ || !data || maxLen <= 0 || !prefs_.isKey(kNvsKey)) return 0;
  size_t n = prefs_.getBytesLength(kNvsKey);
  if (n == 0 || n > (size_t)maxLen) return 0;  // absent or from an incompatible (larger) version
  return (int)prefs_.getBytes(kNvsKey, data, n);
}

// GRID clips: own NVS key (the cfg blob stays small). Written only when the bytes changed.
void DevicePlatform::saveBlob(const char* key, const void* data, int len) {
  if (!prefsOk_ || !key || !data || len <= 0 || len > 4000) return;
  static uint8_t old[4000];
  size_t cur = prefs_.isKey(key) ? prefs_.getBytesLength(key) : 0;
  if (cur == (size_t)len && prefs_.getBytes(key, old, (size_t)len) == (size_t)len && memcmp(old, data, (size_t)len) == 0) return;
  prefs_.putBytes(key, data, (size_t)len);
}

int DevicePlatform::loadBlob(const char* key, void* data, int maxLen) {
  if (!prefsOk_ || !key || !data || maxLen <= 0 || !prefs_.isKey(key)) return 0;
  size_t n = prefs_.getBytesLength(key);
  if (n == 0 || n > (size_t)maxLen) return 0;
  return (int)prefs_.getBytes(key, data, n);
}

bool DevicePlatform::canReturnToLauncher() const {
#ifdef CW_LAUNCHER
  return true;
#else
  return false;
#endif
}

void DevicePlatform::returnToLauncher() {
#ifdef CW_LAUNCHER
  cwlauncher::backToLauncher();  // stops the speaker, then asks the launcher to boot (does not return)
#endif
}

}  // namespace cwhal
