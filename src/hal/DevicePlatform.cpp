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
#ifdef CW_BOARD_CORES3
#include <esp_ota_ops.h>
#include <esp_system.h>
#endif

namespace cwhal {

static const char* kNvsNamespace = "chaoswatch";
static const char* kNvsKey = "cfg";

void DevicePlatform::begin(MicRecorder* mic) {
  mic_ = mic;
  prefsOk_ = prefs_.begin(kNvsNamespace, false);
  if (!prefsOk_) Serial.println("[nvs] Preferences.begin FAILED");
#if defined(CW_BOARD_CORES3) && defined(CW_LAUNCHER)
  vibAvailable_ = false;  // the CoreS3 has no vibration motor
  // with the ControlDeck launcher "back" is launcher::back() (flush(), CW_LAUNCHER): the launcher is the factory app
#elif defined(CW_BOARD_CORES3)
  vibAvailable_ = false;  // the CoreS3 has no vibration motor: vibrate() does nothing
  // "Back" boots the companion firmware, which lives in ota_0 (app0, 0x10000). The CoreS3 may hold three apps
  // (partitions/cores3_3apps.csv: ota_0 companion, ota_1 another app, ota_2 ChaosWatch), so the next update slot is not
  // necessarily the companion: name ota_0 explicitly, and fall back to the next slot when ota_0 is the one running.
  const esp_partition_t* other = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  if (!other || other == esp_ota_get_running_partition()) other = esp_ota_get_next_update_partition(nullptr);
  esp_app_desc_t desc;
  if (other && esp_ota_get_partition_description(other, &desc) == ESP_OK) {
    esp_ota_img_states_t st;
    bool bad = esp_ota_get_state_partition(other, &st) == ESP_OK && (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED);
    if (!bad) { backPart_ = other; Serial.printf("[ota] other slot %s holds an app (%s %s): \"back to launcher\" is available\n", other->label, desc.project_name, desc.version); }
  }
  if (!backPart_) Serial.println("[ota] no valid app in the other OTA slot: no way back");
#else
  vibAvailable_ = (M5.Power.getPowerOutputCaps() & m5::Power_Class::cap_set_vibration) != 0;
  if (!vibAvailable_) Serial.println("[haptic] no vibration capability reported");
#endif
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
  if (!data || len <= 0 || len > (int)sizeof cfgBuf_) return;
  memcpy(cfgBuf_, data, (size_t)len);
  cfgLen_ = len;
  cfgPending_ = true;
  cfgDueMs_ = millis() + kCoalesceMs;
}

int DevicePlatform::loadSettings(void* data, int maxLen) {
  if (!prefsOk_ || !data || maxLen <= 0 || !prefs_.isKey(kNvsKey)) return 0;
  size_t n = prefs_.getBytesLength(kNvsKey);
  if (n == 0 || n > (size_t)maxLen) return 0;  // absent or from an incompatible (larger) version
  return (int)prefs_.getBytes(kNvsKey, data, n);
}

// GRID clips: own NVS key (the cfg blob stays small). Deferred like saveSettings().
void DevicePlatform::saveBlob(const char* key, const void* data, int len) {
  if (!key || !data || len <= 0 || len > (int)sizeof blobBuf_) return;
  strncpy(blobKey_, key, sizeof blobKey_ - 1);
  blobKey_[sizeof blobKey_ - 1] = 0;
  memcpy(blobBuf_, data, (size_t)len);
  blobLen_ = len;
  blobPending_ = true;
  blobDueMs_ = millis() + kCoalesceMs;
}

// Loop task, outside the App lock. Writes only when the bytes changed (flash wear).
void DevicePlatform::flush(uint32_t nowMs) {
  static uint8_t old[4000];  // the one scratch buffer (compare before writing)
  bool cfgDue = cfgPending_ && ((int32_t)(nowMs - cfgDueMs_) >= 0 || launchReq_);
  bool blobDue = blobPending_ && ((int32_t)(nowMs - blobDueMs_) >= 0 || launchReq_);
  if (cfgDue) {
    cfgPending_ = false;
    if (prefsOk_) {
      size_t cur = prefs_.isKey(kNvsKey) ? prefs_.getBytesLength(kNvsKey) : 0;
      bool same = cur == (size_t)cfgLen_ && prefs_.getBytes(kNvsKey, old, (size_t)cfgLen_) == (size_t)cfgLen_ && memcmp(old, cfgBuf_, (size_t)cfgLen_) == 0;
      if (!same) prefs_.putBytes(kNvsKey, cfgBuf_, (size_t)cfgLen_);
    }
  }
  if (blobDue) {
    blobPending_ = false;
    if (prefsOk_) {
      size_t cur = prefs_.isKey(blobKey_) ? prefs_.getBytesLength(blobKey_) : 0;
      bool same = cur == (size_t)blobLen_ && prefs_.getBytes(blobKey_, old, (size_t)blobLen_) == (size_t)blobLen_ && memcmp(old, blobBuf_, (size_t)blobLen_) == 0;
      if (!same) prefs_.putBytes(blobKey_, blobBuf_, (size_t)blobLen_);
    }
  }
#ifdef CW_LAUNCHER
  if (launchReq_) cwlauncher::backToLauncher();  // stops the speaker, then asks the launcher to boot (does not return)
#endif
#if defined(CW_BOARD_CORES3) && !defined(CW_LAUNCHER)
  if (launchReq_ && backPart_) {
    // after the pending NVS writes above: stop the speaker, boot the other OTA slot (the original firmware), restart
    M5.Speaker.stop();
    M5.Speaker.end();
    if (esp_ota_set_boot_partition(backPart_) == ESP_OK) {
      Serial.printf("[ota] booting %s\n", backPart_->label);
      Serial.flush();
      esp_restart();
    }
    Serial.println("[ota] esp_ota_set_boot_partition FAILED");
    launchReq_ = false;
  }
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
#elif defined(CW_BOARD_CORES3)
  return backPart_ != nullptr;
#else
  return false;
#endif
}

void DevicePlatform::returnToLauncher() {
#if defined(CW_LAUNCHER) || defined(CW_BOARD_CORES3)
  // the switch (partition table / boot flag writes) is flash work: flush() does it on the loop task after the pending saves
  launchReq_ = true;
#endif
}

}  // namespace cwhal
