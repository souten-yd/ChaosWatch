// ChaosWatch - mic sampling.
//
// StopWatch audio is half-duplex (M5Stack docs mic example: M5.Speaker.end() before
// M5.Mic.begin() and vice versa). In M5Unified 0.3.1 the speaker (I2S0) and mic (I2S1) presets
// share MCK 18 / BCK 17 / WS 15 and the single ES8311 codec, and their enable callbacks
// reprogram the codec over I2C (_speaker_enabled_cb_stopwatch / _microphone_enabled_cb_stopwatch).
//
// Sequence (all lifecycle calls on one worker task so the UI loop never blocks; I2C access is
// serialized by the recursive mutex in M5GFX's i2c layer):
//   audio.mute(true)            render task stops touching M5.Speaker (keeps engine clock)
//   M5.Speaker.stop(); end()
//   M5.Mic.config(rate 24 kHz); setBufferReleaseCallback(); M5.Mic.begin()
//   loop: while isRecording() < 2 -> M5.Mic.record(buf + queued, 1200, 24000)   (2 slots)
//   wait for queued chunks, M5.Mic.end(), clear callback
//   M5.Speaker.begin(); audio.mute(false)
//   trim ES8311 warm-up zeros, publish -> UI task calls App::onSampleRecorded()
//
// Verified against M5Unified 0.3.1 src/utility/Mic_Class.hpp:
//   record(int16_t*, size_t array_len, uint32_t sample_rate, bool stereo=false): queues into one
//   of 2 slots, BLOCKS (outside the lock) while both are taken -> we only call it when
//   isRecording() < 2. Back-to-back requests are continuous. setBufferReleaseCallback(args,
//   void(*)(void*, void* data, size_t length)) is called from the capture task after a buffer is
//   completely written; set/clear only before the first record() or after end() returned.
//   Requests dropped by end() do not call back.
#include "MicRecorder.h"
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <string.h>
#include "HalConfig.h"

namespace cwhal {

bool MicRecorder::begin(AudioHal* audio) {
  audio_ = audio;
  cap_ = (size_t)(kMicMaxSeconds * kMicSampleRate);
  // One buffer for the whole lifetime (App::onSampleRecorded contract: data stays valid
  // until the next beginMicRecording()). 6 s @ 24 kHz = 288 KB -> PSRAM.
  buf_ = (int16_t*)ps_malloc(cap_ * sizeof(int16_t));
  if (!buf_) {
    Serial.println("[mic] PSRAM buffer alloc FAILED");
    return false;
  }
  memset(buf_, 0, cap_ * sizeof(int16_t));
  BaseType_t ok = xTaskCreatePinnedToCore(&MicRecorder::workerEntry, "cw_mic", kMicWorkerStack, this,
                                          kMicWorkerPriority, &task_, 1);
  if (ok != pdPASS) {
    Serial.println("[mic] worker create FAILED");
    return false;
  }
  return true;
}

void MicRecorder::start(float maxSeconds) {
  if (!task_ || state_.load() != IDLE) return;
  if (maxSeconds <= 0.f) maxSeconds = kMicMaxSeconds;
  if (maxSeconds > kMicMaxSeconds) maxSeconds = kMicMaxSeconds;
  max_ = (size_t)(maxSeconds * kMicSampleRate);
  if (max_ > cap_) max_ = cap_;
  if (max_ < kMicChunk) max_ = kMicChunk;
  level_ = 0;
  resultLen_ = 0;
  done_.store(0);
  stopReq_.store(false);
  state_.store(STARTING);
  xTaskNotifyGive(task_);
}

void MicRecorder::stop() {
  int s = state_.load();
  if (s == STARTING || s == RECORDING) stopReq_.store(true);
}

void MicRecorder::onMicRelease(void* args, void* data, size_t length) {
  (void)data;
  // Capture task context: short, non-blocking. Requests complete in publish order and are
  // contiguous in buf_, so a running total is exact.
  static_cast<MicRecorder*>(args)->done_.fetch_add(length);
}

void MicRecorder::workerEntry(void* arg) { static_cast<MicRecorder*>(arg)->worker(); }

void MicRecorder::worker() {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (state_.load() == STARTING) recordOnce();
  }
}

void MicRecorder::recordOnce() {
  uint32_t t0 = millis();
  queued_ = 0;
  done_.store(0);

  // 1) speaker off (render task first, so nothing re-starts the speaker via playRaw)
  if (!audio_->mute(true)) {
    // Render task did not acknowledge: ending the speaker now could race with playRaw()
    // (which auto-restarts it). Abort; deliver an empty recording so the App leaves REC.
    audio_->mute(false);
    resultLen_ = 0;
    state_.store(DONE);
    return;
  }
  M5.Speaker.stop();
  M5.Speaker.end();

  // 2) mic on at 24 kHz
  auto mc = M5.Mic.config();
  mc.sample_rate = kMicSampleRate;
  mc.task_priority = kMicTaskPriority;
  mc.task_pinned_core = 0;
  M5.Mic.config(mc);
  M5.Mic.setBufferReleaseCallback(this, &MicRecorder::onMicRelease);
  bool ok = M5.Mic.begin();
  uint32_t tBegin = millis() - t0;

  // 3) keep both request slots filled until max length or stop
  if (ok) {
    state_.store(RECORDING);
    while (!stopReq_.load() && queued_ < max_) {
      if (M5.Mic.isRecording() < 2) {
        size_t n = max_ - queued_;
        if (n > kMicChunk) n = kMicChunk;
        if (!M5.Mic.record(buf_ + queued_, n, kMicSampleRate)) break;
        queued_ += n;
      } else {
        vTaskDelay(pdMS_TO_TICKS(5));
      }
    }
    state_.store(FINISHING);
    // let the (at most 2) outstanding chunks finish: <= 100 ms
    uint32_t tw = millis();
    while (done_.load() < queued_ && millis() - tw < 200) vTaskDelay(pdMS_TO_TICKS(5));
  } else {
    Serial.println("[mic] M5.Mic.begin() FAILED");
    state_.store(FINISHING);
  }

  // 4) mic off, speaker back on
  M5.Mic.end();
  M5.Mic.setBufferReleaseCallback(nullptr, nullptr);
  if (!M5.Speaker.begin()) Serial.println("[mic] M5.Speaker.begin() after rec FAILED");
  M5.Speaker.setVolume(kSpeakerMasterVolume);

  // 5) trim the ES8311 analog warm-up (digital zeros) at the start - done before unmuting so
  //    the engine never sees the buffer while it is being moved.
  size_t n = done_.load();
  if (n > queued_) n = queued_;
  size_t lead = 0;
  size_t trimMax = (size_t)(kMicTrimMaxSeconds * kMicSampleRate);
  if (trimMax > n) trimMax = n;
  while (lead < trimMax && abs(buf_[lead]) <= kMicTrimThreshold) ++lead;
  if (lead > 0 && lead < n) memmove(buf_, buf_ + lead, (n - lead) * sizeof(int16_t));
  resultLen_ = (lead < n) ? n - lead : 0;

  audio_->mute(false);
  Serial.printf("[mic] begin %u ms, recorded %u samples (trimmed %u), total %u ms\n", (unsigned)tBegin,
                (unsigned)n, (unsigned)lead, (unsigned)(millis() - t0));
  state_.store(DONE);
}

void MicRecorder::poll(cw::App& app) {
  int s = state_.load();
  if (s == RECORDING || s == FINISHING) {
    size_t d = done_.load();
    if (d > max_) d = max_;
    // peak of the most recent ~20 ms
    size_t from = d > 480 ? d - 480 : 0;
    int peak = 0;
    for (size_t i = from; i < d; ++i) {
      int v = abs(buf_[i]);
      if (v > peak) peak = v;
    }
    float lv = peak / 32768.f;
    level_ = lv > level_ ? lv : level_ * 0.85f + lv * 0.15f;
    app.onRecProgress(level_, max_ ? (float)d / (float)max_ : 0.f);
  } else if (s == DONE) {
    state_.store(IDLE);
    app.onSampleRecorded(buf_, (int)resultLen_, (int)kMicSampleRate);
  }
}

}  // namespace cwhal
