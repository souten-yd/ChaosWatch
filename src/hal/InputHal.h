// ChaosWatch - touch, keys, IMU tilt and battery -> cw::App.
#pragma once
#include <Arduino.h>
#include "app/App.h"

namespace cwhal {

class InputHal {
 public:
  // originX/Y: where the 466x466 canvas sits on the panel (touch is in panel coordinates).
  void begin(int originX, int originY);
  // UI task, once per frame, AFTER M5.update().
  void poll(cw::App& app, uint32_t nowMs);
  // Touch only (cheap): called several times per frame so a key press is not delayed by the render.
  void pollFast(cw::App& app) { pollKeys(app); pollTouch(app); }  // keys + touch, after an extra M5.update()
  void pollTouch(cw::App& app);
  void pollSlow(cw::App& app, uint32_t nowMs) { pollImu(app, nowMs); pollBattery(app, nowMs); }  // tilt + battery
  bool sawMultiTouch() const { return multiSeen_; }

 private:
  void pollKeys(cw::App& app);
  void pollImu(cw::App& app, uint32_t nowMs);
  void pollBattery(cw::App& app, uint32_t nowMs);

  int ox_ = 0, oy_ = 0;
  bool touchOk_ = false, imuOk_ = false;
  int lastX_ = 233, lastY_ = 233;
  bool multiSeen_ = false;
  float tiltX_ = 0, tiltY_ = 0;
  uint32_t nextImuMs_ = 0, nextBattMs_ = 0;
};

}  // namespace cwhal
