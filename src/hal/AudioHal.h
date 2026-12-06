// ChaosWatch - audio streaming task: Engine::render() -> M5.Speaker.playRaw().
#pragma once
#include <Arduino.h>
#include <atomic>
#include "engine/Engine.h"
#include "engine/LoadGovernor.h"
#include "HalConfig.h"

namespace cwhal {

class AudioHal {
 public:
  // Configures M5.Speaker (rate, DMA, task prio/core), starts it and the render task.
  bool begin(cw::Engine* engine);

  // Mute = stop feeding the speaker while still calling engine.render() in real time (the
  // sequencer clock keeps running and the engine's command queue keeps draining), output is
  // discarded. Blocks until the audio task has acknowledged; after mute(true) returns the
  // task is guaranteed not to touch M5.Speaker, so the caller may end()/begin() it.
  // Call from any task except the audio task.
  bool mute(bool on, uint32_t timeoutMs = 300);
  bool muted() const { return muteReq_.load(); }

  // Stats (approximate, for logging).
  uint32_t blocks() const { return blocks_.load(std::memory_order_relaxed); }
  uint32_t underruns() const { return underruns_.load(std::memory_order_relaxed); }
  uint32_t maxRenderUs() const { return maxRenderUs_.load(std::memory_order_relaxed); }
  // longest time between two refills (the queue holds ~8 ms + the DMA ring: a gap beyond that underruns)
  uint32_t maxGapUs() const { return maxGapUs_.load(std::memory_order_relaxed); }
  // "Audio speed" of one [stat] window: blocks made / blocks that real time needs, and how many blocks took longer than their own 4 ms.
  // Read once per window by the UI task; resets the window.
  struct Window {
    uint32_t blocks;      // blocks rendered in the window
    uint32_t overBudget;  // blocks whose render() took longer than kBlockUs
    uint32_t avgRenderUs; // mean render time
    int shed;             // load shedding level now (0 = full sound)
  };
  Window takeWindow() {
    Window w;
    w.blocks = winBlocks_.exchange(0, std::memory_order_relaxed);
    w.overBudget = winOver_.exchange(0, std::memory_order_relaxed);
    uint32_t sum = winSumUs_.exchange(0, std::memory_order_relaxed);
    w.avgRenderUs = w.blocks ? sum / w.blocks : 0;
    w.shed = shed_.load(std::memory_order_relaxed);
    return w;
  }
  void resetMaxRender() { maxRenderUs_.store(0, std::memory_order_relaxed); maxGapUs_.store(0, std::memory_order_relaxed); }

 private:
  static void taskEntry(void* arg);
  static void onSpeakerRelease(void* args, const void* data, uint8_t channel);
  void run();

  cw::Engine* engine_ = nullptr;
  TaskHandle_t task_ = nullptr;
  int16_t* buf_[kAudioBuffers] = {};
  std::atomic<bool> muteReq_{false};
  std::atomic<bool> muteAck_{false};
  std::atomic<uint32_t> blocks_{0};
  std::atomic<uint32_t> underruns_{0};
  std::atomic<uint32_t> maxRenderUs_{0};
  std::atomic<uint32_t> maxGapUs_{0};
  std::atomic<uint32_t> winBlocks_{0}, winOver_{0}, winSumUs_{0};
  std::atomic<int> shed_{0};
  cw::LoadGovernor gov_;
};

}  // namespace cwhal
