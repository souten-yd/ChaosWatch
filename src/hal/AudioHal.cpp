// ChaosWatch - audio streaming.
//
// Verified against M5Unified 0.3.1 src/utility/Speaker_Class.hpp:
//  * playRaw(const int16_t*, array_len, sample_rate, stereo, repeat, channel, stop_current_sound)
//    queues a request in one of TWO slots of the virtual channel; the data is read later by
//    the speaker task, so the buffer must stay untouched until released.
//  * isPlaying(channel): 0 = idle, 1 = playing with a free slot, 2 = both slots taken.
//  * Docs: "Without [the release callback] use three buffers in sequence (or, with a single
//    producer and no stop() ... wait for isPlaying(channel) to drop below 2 before refilling)."
//    We do both: 3 rotating buffers AND only refill when isPlaying(0) < 2. The release
//    callback is used only to wake this task early (xTaskNotifyGive), never for ownership.
//  * playRaw() auto-starts the speaker (_begin_raw) - hence the mute handshake before the mic
//    takes over the shared I2S pins (StopWatch: spk I2S0 / mic I2S1 share BCK 17, WS 15, MCK 18).
//  * StopWatch preset (M5Unified.inl _begin_audio): I2S0, MCK 18, BCK 17, WS 15, DOUT 21,
//    magnification 4, 44.1 kHz stereo. We only change the rate to the engine rate (32 kHz, no
//    resampling in the mixer), DMA sizing and the task priority/core.
#include "AudioHal.h"
#include <M5Unified.h>
#include <esp_heap_caps.h>

namespace cwhal {

bool AudioHal::begin(cw::Engine* engine) {
  engine_ = engine;

  auto cfg = M5.Speaker.config();
  cfg.sample_rate = cw::kSampleRate;
  cfg.dma_buf_len = kSpeakerDmaBufLen;
  cfg.dma_buf_count = kSpeakerDmaBufCount;
  cfg.task_priority = kSpeakerTaskPriority;
  cfg.task_pinned_core = kAudioTaskCore;
  M5.Speaker.config(cfg);
  // Must be set before the first play*() (Speaker_Class.hpp).
  M5.Speaker.setBufferReleaseCallback(this, &AudioHal::onSpeakerRelease);
  if (!M5.Speaker.begin()) {
    Serial.println("[audio] M5.Speaker.begin() FAILED");
  }
  M5.Speaker.setVolume(kSpeakerMasterVolume);
  M5.Speaker.setChannelVolume(0, 255);

  for (int i = 0; i < kAudioBuffers; ++i) {
    // Internal RAM: the speaker task reads these every 8 ms.
    buf_[i] = (int16_t*)heap_caps_calloc(cw::kBlock, sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!buf_[i]) {
      Serial.println("[audio] buffer alloc FAILED");
      return false;
    }
  }

  BaseType_t ok = xTaskCreatePinnedToCore(&AudioHal::taskEntry, "cw_audio", kAudioTaskStack, this,
                                          kAudioTaskPriority, &task_, kAudioTaskCore);
  if (ok != pdPASS) {
    Serial.println("[audio] task create FAILED");
    return false;
  }
  Serial.printf("[audio] %d Hz, block %d, %d buffers, spk dma %ux%u\n", cw::kSampleRate, cw::kBlock,
                kAudioBuffers, (unsigned)kSpeakerDmaBufCount, (unsigned)kSpeakerDmaBufLen);
  return true;
}

void AudioHal::onSpeakerRelease(void* args, const void* data, uint8_t channel) {
  (void)data;
  // Called from M5Unified's spk_task (not an ISR): keep it short, never block.
  auto self = static_cast<AudioHal*>(args);
  if (channel == 0 && self->task_) xTaskNotifyGive(self->task_);
}

void AudioHal::taskEntry(void* arg) { static_cast<AudioHal*>(arg)->run(); }

bool AudioHal::mute(bool on, uint32_t timeoutMs) {
  if (!task_) return false;
  if (on) {
    muteAck_.store(false);
    muteReq_.store(true);
    xTaskNotifyGive(task_);
    uint32_t t0 = millis();
    while (!muteAck_.load()) {
      if (millis() - t0 > timeoutMs) {
        Serial.println("[audio] mute ack timeout");
        return false;
      }
      vTaskDelay(1);
    }
    return true;
  }
  muteReq_.store(false);
  xTaskNotifyGive(task_);
  return true;
}

void AudioHal::run() {
  const TickType_t blockTicks = pdMS_TO_TICKS((1000 * cw::kBlock) / cw::kSampleRate) > 0
                                    ? pdMS_TO_TICKS((1000 * cw::kBlock) / cw::kSampleRate)
                                    : 1;
  int idx = 0;
  uint32_t lastFillUs = micros();
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    // ---------------- muted: keep the engine running in real time, discard output ---------
    if (muteReq_.load()) {
      muteAck_.store(true);  // from here on we never call into M5.Speaker until unmuted
      engine_->render(buf_[idx], cw::kBlock);
      winBlocks_.fetch_add(1, std::memory_order_relaxed);  // muted blocks still count as made (they run in real time)
      vTaskDelayUntil(&lastWake, blockTicks);
      continue;
    }
    if (muteAck_.load()) {
      muteAck_.store(false);  // just left mute: restart the queue cleanly
      blocks_.store(0, std::memory_order_relaxed);
    }

    // ---------------- streaming: refill while fewer than 2 requests are queued -------------
    while (M5.Speaker.isPlaying(0) >= 2) {
      ulTaskNotifyTake(pdTRUE, 2);  // woken by the release callback, 2 ms safety timeout
      if (muteReq_.load()) break;
    }
    if (muteReq_.load()) continue;

    uint32_t n = blocks_.load(std::memory_order_relaxed);
    if (n > 4 && M5.Speaker.isPlaying(0) == 0) {
      underruns_.fetch_add(1, std::memory_order_relaxed);
    }

    uint32_t t0 = micros();
    if (n > 4) {
      uint32_t gap = t0 - lastFillUs;
      if (gap > maxGapUs_.load(std::memory_order_relaxed)) maxGapUs_.store(gap, std::memory_order_relaxed);
    }
    lastFillUs = t0;
    engine_->render(buf_[idx], cw::kBlock);
    uint32_t dt = micros() - t0;
    if (dt > maxRenderUs_.load(std::memory_order_relaxed)) maxRenderUs_.store(dt, std::memory_order_relaxed);
    // Speed bookkeeping + load shedding: a block that takes more than its own 4 ms makes the music run slower than the clock.
    winBlocks_.fetch_add(1, std::memory_order_relaxed);
    winSumUs_.fetch_add(dt, std::memory_order_relaxed);
    if (dt > cw::LoadGovernor::kBlockUs) winOver_.fetch_add(1, std::memory_order_relaxed);
    int lvl = gov_.update(dt);  // we are between two render() calls on the audio task: the one place setShed() may be called
    if (lvl != engine_->shedLevel()) {
      engine_->setShed(lvl);
      shed_.store(lvl, std::memory_order_relaxed);
      Serial.printf("[audio] load shedding level %d (avg render %u us of %u)\n", lvl, (unsigned)gov_.avgUs(),
                    (unsigned)cw::LoadGovernor::kBlockUs);
    }

    // channel 0, mono, repeat 1, do not cut the current sound -> gapless queueing.
    M5.Speaker.playRaw(buf_[idx], cw::kBlock, cw::kSampleRate, false, 1, 0, false);
    idx = (idx + 1) % kAudioBuffers;
    blocks_.store(n + 1, std::memory_order_relaxed);
    lastWake = xTaskGetTickCount();
  }
}

}  // namespace cwhal
