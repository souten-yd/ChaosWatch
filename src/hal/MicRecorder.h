// ChaosWatch - half-duplex mic sampling into a single PSRAM buffer.
#pragma once
#include <Arduino.h>
#include <atomic>
#include "app/App.h"
#include "AudioHal.h"

namespace cwhal {

class MicRecorder {
 public:
  bool begin(AudioHal* audio);

  // UI task. start() is ignored while a recording is in progress.
  void start(float maxSeconds);
  void stop();
  // UI task, once per frame: reports progress and delivers the finished sample to the App.
  void poll(cw::App& app);

  bool busy() const { return state_.load() != IDLE; }

 private:
  enum State : int { IDLE = 0, STARTING, RECORDING, FINISHING, DONE };

  static void workerEntry(void* arg);
  static void onMicRelease(void* args, void* data, size_t length);
  void worker();
  void recordOnce();

  AudioHal* audio_ = nullptr;
  TaskHandle_t task_ = nullptr;
  int16_t* buf_ = nullptr;
  size_t cap_ = 0;          // buffer capacity (samples)
  size_t max_ = 0;          // limit for the current recording
  size_t queued_ = 0;       // samples handed to Mic.record() (worker only)
  std::atomic<size_t> done_{0};  // samples completely written by the mic task
  std::atomic<int> state_{IDLE};
  std::atomic<bool> stopReq_{false};
  size_t resultLen_ = 0;
  float level_ = 0;
};

}  // namespace cwhal
