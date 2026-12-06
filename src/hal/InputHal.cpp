// ChaosWatch - input HAL.
//
// Verified against M5Unified 0.3.1:
//  * Keys (M5Unified.inl, update(), case board_M5StopWatch): BtnA = !GPIO2 (KEYA, yellow),
//    BtnB = !GPIO1 (KEYB, blue), polled raw -> Button_Class::wasPressed()/wasReleased().
//  * BtnPWR: on PMIC boards (M5PM1 included) M5.update() feeds BtnPWR from
//    Power.getKeyState() -> only click / hold STATES, no raw level. We map wasClicked() to a
//    DOWN+UP pair (the App sees a TAP). A long press on the power key is handled by the PMIC
//    itself (power off), so holds are not forwarded.
//  * Touch_Class::getDetail(index=0) -> touch_detail_t (x, y in panel pixels, isPressed()).
//    The StopWatch has CST820 (or CST9217 on newer units); M5GFX maps its 0..233 range onto the
//    468x468 panel.
//  * IMU_Class::getAccel(float*, float*, float*) in g (BMI270), reads the chip on demand.
//  * Power_Class::getBatteryLevel() -> int32 0..100, isCharging() -> bool.
#include "InputHal.h"
#include <M5Unified.h>
#include "HalConfig.h"

namespace cwhal {

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void InputHal::begin(int originX, int originY) {
  ox_ = originX;
  oy_ = originY;
  touchOk_ = M5.Touch.isEnabled();
  imuOk_ = M5.Imu.isEnabled();
  Serial.printf("[input] touch %s, imu %s\n", touchOk_ ? "ok" : "MISSING", imuOk_ ? "ok" : "MISSING");
}

void InputHal::poll(cw::App& app, uint32_t nowMs) {
  pollKeys(app);
  pollTouch(app);
  pollImu(app, nowMs);
  pollBattery(app, nowMs);
}

// Up to 2 fingers are forwarded (CST9217 units report 2 points; CST820 units report 1 and drop the
// reading while two fingers are down - M5GFX Touch_CST816S treats a count > 1 as a bad read).
void InputHal::pollTouch(cw::App& app) {
#ifdef CW_BOARD_CORES3
  // CoreS3: FT6336 (M5GFX Touch_FT5x06, x 0..319 / y 0..239 = LCD pixels = the picture's own coordinates, 2 points). The App sorts the
  // fingers itself (App::s3Filter: on-screen buttons and panels vs the play surface, see ui/s3/S3Layout.h).
  cw::App::TouchPt pts[2];
  int n = 0;
  if (touchOk_) {
    int count = M5.Touch.getCount();
    if (count >= 2 && !multiSeen_) { multiSeen_ = true; Serial.println("[input] 2-point touch seen"); }
    for (int i = 0; i < count && n < 2; ++i) {
      const auto& d = M5.Touch.getDetail(i);
      if (!d.isPressed()) continue;
      int x = (int)d.x, y = (int)d.y;
      pts[n].id = d.id;
      pts[n].x = x < 0 ? 0 : (x > 319 ? 319 : x);
      pts[n].y = y < 0 ? 0 : (y > 239 ? 239 : y);
      ++n;
    }
  }
  app.onTouches(pts, n);
  return;
#else
  cw::App::TouchPt pts[2];
  int n = 0;
  if (touchOk_) {
    int count = M5.Touch.getCount();
    if (count >= 2 && !multiSeen_) { multiSeen_ = true; Serial.println("[input] 2-point touch seen (CST9217)"); }
    for (int i = 0; i < count && n < 2; ++i) {
      const auto& d = M5.Touch.getDetail(i);
      if (!d.isPressed()) continue;
      int x = (int)d.x - ox_;
      int y = (int)d.y - oy_;
      pts[n].id = d.id;
      pts[n].x = x < 0 ? 0 : (x > kCanvasW - 1 ? kCanvasW - 1 : x);
      pts[n].y = y < 0 ? 0 : (y > kCanvasH - 1 ? kCanvasH - 1 : y);
      ++n;
    }
    if (n) { lastX_ = pts[0].x; lastY_ = pts[0].y; }
  }
  app.onTouches(pts, n);
#endif
}

void InputHal::pollKeys(cw::App& app) {
#ifndef CW_BOARD_CORES3  // CoreS3 has no A / B buttons: everything is on the screen (ui/s3). BtnPWR = AXP2101 key = HOME / back
  if (M5.BtnA.wasPressed()) app.onKey(cw::Key::A, true);
  if (M5.BtnA.wasReleased()) app.onKey(cw::Key::A, false);
  if (M5.BtnB.wasPressed()) app.onKey(cw::Key::B, true);
  if (M5.BtnB.wasReleased()) app.onKey(cw::Key::B, false);
#endif
  if (M5.BtnPWR.wasClicked()) {
    app.onKey(cw::Key::PWR, true);
    app.onKey(cw::Key::PWR, false);
  }
}

void InputHal::pollImu(cw::App& app, uint32_t nowMs) {
  if (!imuOk_ || (int32_t)(nowMs - nextImuMs_) < 0) return;
  nextImuMs_ = nowMs + kImuPeriodMs;
  float ax = 0, ay = 0, az = 0;
  if (!M5.Imu.getAccel(&ax, &ay, &az)) return;
  float tx = clampf(CW_TILT_X(ax, ay, az), -1.f, 1.f);
  float ty = clampf(CW_TILT_Y(ax, ay, az), -1.f, 1.f);
  tiltX_ += kTiltLowpass * (tx - tiltX_);
  tiltY_ += kTiltLowpass * (ty - tiltY_);
  app.onTilt(tiltX_, tiltY_);
}

void InputHal::pollBattery(cw::App& app, uint32_t nowMs) {
  if ((int32_t)(nowMs - nextBattMs_) < 0) return;
  nextBattMs_ = nowMs + kBatteryPeriodMs;
  int32_t pct = M5.Power.getBatteryLevel();
  if (pct < 0) return;  // read error
  if (pct > 100) pct = 100;
  app.setBattery((int)pct, M5.Power.isCharging());
}

}  // namespace cwhal
