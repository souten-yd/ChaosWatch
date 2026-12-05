// ChaosWatch - application controller: maps keys/touch/IMU to engine commands
// and builds the UiModel each frame. Runs on the UI task.
#pragma once
#include <stdint.h>
#include "app/UiModel.h"
#include "app/Platform.h"

namespace cw {

class Engine;

enum class Key : uint8_t { A = 0, B = 1, PWR = 2 };  // A = yellow, B = blue
enum class KeyEvent : uint8_t { DOWN, UP, TAP, HOLD_START, HOLD_END };

class App {
 public:
  void init(Engine* engine, Platform* platform);

  // Called once per UI frame with the raw touch state (pixels, 466x466).
  void onTouch(bool down, int px, int py);
  // Raw key edges; App derives TAP / HOLD itself from DOWN/UP + update().
  void onKey(Key k, bool down);
  // IMU tilt, -1..1 each axis (gravity projected on screen plane).
  void onTilt(float x, float y);
  // Mic recording progress from the HAL (level 0..1, progress 0..1).
  void onRecProgress(float level, float progress);
  // Mic recording finished. data stays owned by the HAL and must remain
  // valid until the next beginMicRecording().
  void onSampleRecorded(const int16_t* data, int samples, int sampleRate);
  void setBattery(int pct, bool charging);
  void setFps(float fps);

  // Advance timers, pull meters from the engine, rebuild the model.
  void update(uint32_t nowMs);
  const UiModel& model() const { return m_; }

 private:
  void keyTap(Key k);
  void keyHoldStart(Key k);
  void keyHoldEnd(Key k);
  void ringPress(int idx);
  void menuTap(int item);
  void openMenu(bool open);
  void applyProgram();
  void toast(const char* t);
  void rebuildMenu();
  void saveSettings();
  void loadSettings();

  Engine* e_ = nullptr;
  Platform* p_ = nullptr;
  UiModel m_;

  struct KeyState { bool down = false; uint32_t downMs = 0; bool holding = false; };
  KeyState keys_[3];
  bool comboUsed_ = false;  // A+B pressed together -> menu, suppress taps

  bool touchWasDown_ = false;
  int touchStartRing_ = -1;
  int lastPad_ = -1;
  bool fxHeld_ = false;
  bool recording_ = false;
  uint32_t lastTrailMs_ = 0;

  int programIdx_[3] = {0, 0, 0};
  int scaleIdx_ = 0, key_ = 0, octaves_ = 2;
  bool tiltOn_ = false;
  float bpm_ = 120;
  char menuVals_[kMaxMenuItems][12];
  uint32_t nowMs_ = 0;
};

}  // namespace cw
