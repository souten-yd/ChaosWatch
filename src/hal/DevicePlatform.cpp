// ChaosWatch - platform services.
//
// Haptics: M5Unified 0.3.1 Power_Class::setVibration(uint8_t level) - on the StopWatch this
// drives M5IOE1 PWM ch1 -> IO9 (motor) at 2 kHz with a 12-bit duty = level * 4095 / 255
// (0 = stop). It is a few I2C writes, so it is done on the UI task only; vibrate() starts the
// motor and tick() stops it - never blocks.
//
// Settings: Arduino Preferences (NVS), namespace "chaoswatch", key "cfg".
#include "DevicePlatform.h"
#include <string.h>
#include <M5Unified.h>
#ifdef CW_LAUNCHER
#include "../launcher/back.h"
#endif

namespace cwhal {

static const char* kNvsNamespace = "chaoswatch";
static const char* kNvsKey = "cfg";

void DevicePlatform::begin(MicRecorder* mic) {
  mic_ = mic;
  pmux_ = xSemaphoreCreateMutex();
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

// Requests only copy the data (any task, under the App lock); the flash write happens in flush() on the loop task.
void DevicePlatform::saveSettings(const void* data, int len) {
  if (!data || len <= 0 || len > (int)sizeof cfgBuf_ || !pmux_) return;
  xSemaphoreTake(pmux_, portMAX_DELAY);
  memcpy(cfgBuf_, data, (size_t)len);
  cfgLen_ = len;
  cfgPending_ = true;
  cfgDueMs_ = millis() + kCoalesceMs;
  xSemaphoreGive(pmux_);
}

int DevicePlatform::loadSettings(void* data, int maxLen) {
  if (!prefsOk_ || !data || maxLen <= 0 || !prefs_.isKey(kNvsKey)) return 0;
  size_t n = prefs_.getBytesLength(kNvsKey);
  if (n == 0 || n > (size_t)maxLen) return 0;  // absent or from an incompatible (larger) version
  return (int)prefs_.getBytes(kNvsKey, data, n);
}

// GRID clips: own NVS key (the cfg blob stays small). Deferred like saveSettings().
void DevicePlatform::saveBlob(const char* key, const void* data, int len) {
  if (!key || !data || len <= 0 || len > (int)sizeof blobBuf_ || !pmux_) return;
  xSemaphoreTake(pmux_, portMAX_DELAY);
  strncpy(blobKey_, key, sizeof blobKey_ - 1);
  blobKey_[sizeof blobKey_ - 1] = 0;
  memcpy(blobBuf_, data, (size_t)len);
  blobLen_ = len;
  blobPending_ = true;
  blobDueMs_ = millis() + kCoalesceMs;
  xSemaphoreGive(pmux_);
}

// Loop task, outside the App lock. Writes only when the bytes changed (flash wear).
void DevicePlatform::flush(uint32_t nowMs) {
  if (!pmux_) return;
  static uint8_t cfg[256], blob[4000], old[4000];
  static char key[16];
  int cfgLen = 0, blobLen = 0;
  bool launch = false;
  xSemaphoreTake(pmux_, portMAX_DELAY);
  bool cfgDue = cfgPending_ && ((int32_t)(nowMs - cfgDueMs_) >= 0 || launchReq_);
  bool blobDue = blobPending_ && ((int32_t)(nowMs - blobDueMs_) >= 0 || launchReq_);
  if (cfgDue) { memcpy(cfg, cfgBuf_, (size_t)cfgLen_); cfgLen = cfgLen_; cfgPending_ = false; }
  if (blobDue) { memcpy(blob, blobBuf_, (size_t)blobLen_); memcpy(key, blobKey_, sizeof key); blobLen = blobLen_; blobPending_ = false; }
  launch = launchReq_;
  xSemaphoreGive(pmux_);
  if (prefsOk_ && cfgLen > 0) {
    size_t cur = prefs_.isKey(kNvsKey) ? prefs_.getBytesLength(kNvsKey) : 0;
    bool same = cur == (size_t)cfgLen && prefs_.getBytes(kNvsKey, old, (size_t)cfgLen) == (size_t)cfgLen && memcmp(old, cfg, (size_t)cfgLen) == 0;
    if (!same) prefs_.putBytes(kNvsKey, cfg, (size_t)cfgLen);
  }
  if (prefsOk_ && blobLen > 0) {
    size_t cur = prefs_.isKey(key) ? prefs_.getBytesLength(key) : 0;
    bool same = cur == (size_t)blobLen && prefs_.getBytes(key, old, (size_t)blobLen) == (size_t)blobLen && memcmp(old, blob, (size_t)blobLen) == 0;
    if (!same) prefs_.putBytes(key, blob, (size_t)blobLen);
  }
#ifdef CW_LAUNCHER
  if (launch) cwlauncher::backToLauncher();  // stops the speaker, then asks the launcher to boot (does not return)
#else
  (void)launch;
#endif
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
  // the switch (partition table / boot flag writes) is flash work: flush() does it on the loop task after the pending saves
  if (!pmux_) return;
  xSemaphoreTake(pmux_, portMAX_DELAY);
  launchReq_ = true;
  xSemaphoreGive(pmux_);
#endif
}

}  // namespace cwhal
