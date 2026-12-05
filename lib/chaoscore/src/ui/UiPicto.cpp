// ChaosWatch UI - original pictograms and mascots (see UiPicto.h).
#include "ui/UiPicto.h"

namespace cw {
namespace ui {

// ------------------------------------------------------------------- BLIP
uint8_t blipPose(int pose, bool sing) {
  static const uint8_t k[4] = {PART_A, PART_B, (uint8_t)(PART_B | PART_C), PART_C};
  return (uint8_t)(PART_BODY | k[pose & 3] | (sing ? PART_D : 0));
}
void drawBlip(const Pen& p, uint8_t parts, float lean) {
  if (parts & PART_BODY) {
    p.ell(0, 1, 9, 8);                                  // body
    p.ell(-4.2f, 9.2f, 3, 1.6f); p.ell(4.2f, 9.2f, 3, 1.6f);  // feet
    p.line(0, -6.5f, lean * 4.f, -12.f, 1.3f);          // antenna
    p.dot(lean * 4.6f, -13.2f, 1.8f);
    p.hole(-3.3f, -1, 2.0f, 2.4f); p.hole(3.3f, -1, 2.0f, 2.4f);  // eyes
    p.dot(-3.3f + lean * 0.8f, -0.6f, 0.9f); p.dot(3.3f + lean * 0.8f, -0.6f, 0.9f);
  }
  if (parts & PART_D) p.hole(0, 4.6f, 2.2f, 1.7f);       // singing mouth
  else if (parts & PART_BODY) p.cut(-1.8f, 4.6f, 1.8f, 4.6f, 0.9f);
  if (parts & PART_A) {                                  // arms down
    p.line(-8.5f, 2, -12.5f, 5.5f, 1.4f); p.line(8.5f, 2, 12.5f, 5.5f, 1.4f);
  }
  if (parts & PART_B) { p.line(-8.5f, 0, -13, -5, 1.4f); p.dot(-13.4f, -5.6f, 1.2f); }
  else if ((parts & PART_C) && !(parts & PART_A)) p.line(-8.5f, 2, -12.5f, 5.5f, 1.4f);
  if (parts & PART_C) { p.line(8.5f, 0, 13, -5, 1.4f); p.dot(13.4f, -5.6f, 1.2f); }
  else if ((parts & PART_B) && !(parts & PART_A)) p.line(8.5f, 2, 12.5f, 5.5f, 1.4f);
}

// ------------------------------------------------------------------- TONK
uint8_t tonkPose(int pose) {
  static const uint8_t k[4] = {(uint8_t)(PART_A | PART_C), (uint8_t)(PART_B | PART_C), (uint8_t)(PART_A | PART_D),
                               (uint8_t)(PART_A | PART_E)};
  return (uint8_t)(PART_BODY | k[pose & 3]);
}
void drawTonk(const Pen& p, uint8_t parts) {
  if (parts & PART_BODY) {
    p.box(-6, -13, 12, 9);                                           // head
    p.tri(-6, -13, -2.5f, -13, -5.5f, -16.5f); p.tri(6, -13, 2.5f, -13, 5.5f, -16.5f);  // ear tufts
    p.hole(-2.7f, -9, 1.4f, 1.6f); p.hole(2.7f, -9, 1.4f, 1.6f);
    p.cut(-1.6f, -6, 1.6f, -6, 0.8f);
    p.box(-4, -3.2f, 8, 5.4f);                                       // torso
    p.box(-9.5f, 3.2f, 19, 8);                                       // drum
    p.cut(-9.5f, 5.2f, 9.5f, 5.2f, 0.8f);
    p.line(-7, 11, -9.5f, 14.5f, 1.2f); p.line(7, 11, 9.5f, 14.5f, 1.2f);
    p.line(14, 14.5f, 14, -3, 1.0f);                                 // cymbal stand
    p.ell(14, -3.2f, 5.2f, 1.3f);
  }
  if (parts & PART_A) { p.line(-4, -2.5f, -9, -6, 1.5f); p.line(-9, -6, -12.5f, -13, 0.9f); }
  if (parts & PART_B) {
    p.line(-4, -2.5f, -9.5f, -1.2f, 1.5f); p.line(-9.5f, -1.2f, -4.5f, 2.6f, 0.9f);
    p.line(-12, 0.5f, -14.5f, -1.5f, 0.8f); p.line(-12.5f, 2.6f, -15.5f, 2.6f, 0.8f);
  }
  if (parts & PART_C) { p.line(4, -2.5f, 8.2f, -7, 1.5f); p.line(8.2f, -7, 9.5f, -14.5f, 0.9f); }
  if (parts & PART_D) {
    p.line(4, -2.5f, 9.2f, -1.2f, 1.5f); p.line(9.2f, -1.2f, 4.5f, 2.6f, 0.9f);
    p.line(1, 0.6f, 0, -1.4f, 0.8f); p.line(7.5f, 1.2f, 9.5f, 0.2f, 0.8f);
  }
  if (parts & PART_E) {
    p.line(4, -2.5f, 8.5f, -4.5f, 1.5f); p.line(8.5f, -4.5f, 13, -4.2f, 0.9f);
    p.line(11, -7, 9.5f, -10, 0.8f); p.line(14, -7.5f, 14, -11, 0.8f); p.line(17, -7, 18.5f, -10, 0.8f);
  }
}

// ------------------------------------------------------------------- PIPI
void drawPipi(const Pen& p, uint8_t parts) {
  if (parts & PART_BODY) {
    p.ell(0, -7, 7, 5.6f);                                  // body
    p.ell(5.2f, -13, 4.2f, 4.2f);                           // head
    p.tri(-5.5f, -9, -13.5f, -12.5f, -12, -5.5f);           // tail
    p.hole(6.3f, -13.8f, 1.2f, 1.2f);                       // eye
    p.line(-1.6f, -2, -1.6f, 0.4f, 0.9f); p.line(1.8f, -2, 1.8f, 0.4f, 0.9f);
    if (!(parts & PART_C)) p.tri(8.8f, -14.4f, 8.8f, -11.4f, 13.2f, -12.6f);
  }
  if (parts & PART_C) {                                     // beak open (singing)
    p.tri(8.6f, -15.6f, 8.8f, -13.3f, 13.2f, -16.2f); p.tri(8.8f, -12.4f, 8.6f, -10.4f, 12.6f, -9.8f);
  }
  if (parts & PART_A) p.tri(-3.5f, -10.5f, 2.5f, -10.5f, -5, -19);  // wing up
  if (parts & PART_B) { p.cut(-3.5f, -8.5f, 2.5f, -8.5f, 0.8f); p.cut(-3.5f, -8.5f, -1, -3.8f, 0.8f); p.cut(2.5f, -8.5f, -1, -3.8f, 0.8f); }
  if (parts & PART_D) {                                     // little note above
    p.ell(13.5f, -21, 1.9f, 1.5f); p.line(15.1f, -21, 15.1f, -27.5f, 0.8f); p.line(15.1f, -27.5f, 18, -25.8f, 0.9f);
  }
}

// ------------------------------------------------------------------- ECHO
void drawEcho(const Pen& p, uint8_t parts) {
  if (parts & PART_BODY) {
    p.line(-11, 0.8f, 11, 0.8f, 1.6f);                       // perch
    p.line(0, 0.8f, 0, 7, 1.2f);
    p.ell(0, -10, 6.2f, 9);                                  // body
    p.tri(-3, -4, 2.5f, -4, -4.5f, 11);                      // tail
    p.ell(1.2f, -21, 5.6f, 5.2f);                            // head
    p.tri(-3, -25, 0, -26, -5.5f, -31); p.tri(-0.5f, -26, 2.5f, -26, -1, -32.5f); p.tri(2, -26, 4.5f, -25, 3.5f, -31);  // crest
    p.hole(2.6f, -22, 1.4f, 1.4f);
    p.cut(-3.6f, -14, -4.6f, -6, 0.8f); p.cut(-4.6f, -6, 0.5f, -9.5f, 0.8f);  // wing line
    p.line(-2, -1.5f, -2, 0.6f, 0.9f); p.line(2, -1.5f, 2, 0.6f, 0.9f);
  }
  if (parts & PART_A) p.tri(5.8f, -23.5f, 5.6f, -18.2f, 11.8f, -19.6f);        // beak shut (hooked)
  if (parts & PART_B) {                                                          // beak open
    p.tri(5.8f, -24.6f, 6.2f, -21.2f, 12.2f, -23.2f); p.tri(5.6f, -19.4f, 5.2f, -16.8f, 10.4f, -16.4f);
  }
  if (parts & PART_C) {                                                          // sound marks
    p.arc(8, -20, 8, -32, 32, 0.8f); p.arc(8, -20, 11.5f, -34, 34, 0.8f);
  }
}

// ------------------------------------------------------------------ KNOCK
void drawKnock(const Pen& p, uint8_t parts) {
  if (parts & PART_BODY) {
    p.box(6, -9, 9, 22);                                     // log drum (upright)
    p.cut(6, -4, 15, -4, 0.8f); p.cut(6, 8, 15, 8, 0.8f);
    p.hole(10.5f, 2, 2, 3.2f);
    p.ell(-4, 2, 5, 7.5f);                                   // body clinging
    p.tri(-7, 6, -2, 7, -9.5f, 15);                          // tail prop
    p.line(-1, 4, 6, 3, 1.0f); p.line(-1, 7, 6, 8, 1.0f);    // feet
  }
  if (parts & PART_A) {                                      // head back
    p.ell(-6, -8.5f, 4, 4); p.tri(-9, -11, -6, -12.5f, -11.5f, -16);
    p.tri(-2.6f, -10, -2.6f, -7.4f, 3.4f, -9); p.hole(-5, -9.2f, 1.1f, 1.1f);
  }
  if (parts & PART_B) {                                      // pecking
    p.ell(-1.5f, -6.5f, 4, 4); p.tri(-4.5f, -9.5f, -1.5f, -10.5f, -6.5f, -14.5f);
    p.tri(2, -7.6f, 2, -5, 6.4f, -6); p.hole(-0.4f, -7.2f, 1.1f, 1.1f);
    p.line(4.5f, -11, 2.5f, -14, 0.8f); p.line(7, -12, 7.5f, -15.5f, 0.8f);  // wood chips
  }
}

// -------------------------------------------------------------------- B-1
void drawRobot(const Pen& p, float armDeg, bool blink) {
  p.box(-6, -17, 12, 9);                                     // head
  p.line(0, -17, 0, -21, 0.8f); p.dot(0, -22, 1.2f);
  if (blink) { p.line(-4, -12.5f, -1.5f, -12.5f, 0.8f); p.line(1.5f, -12.5f, 4, -12.5f, 0.8f); }
  else { p.hole(-2.8f, -12.5f, 1.5f, 1.5f); p.hole(2.8f, -12.5f, 1.5f, 1.5f); }
  p.line(-1.5f, -8, -1.5f, -6, 0.8f); p.line(1.5f, -8, 1.5f, -6, 0.8f);  // neck
  p.box(-8, -6, 16, 13);                                     // body
  p.hole(0, 0.5f, 3.2f, 3.2f);                               // chest dial
  p.line(0, 0.5f, 3.2f * fcos(armDeg * 2 - 90), 0.5f + 3.2f * fsin(armDeg * 2 - 90), 0.8f);
  // right arm follows armDeg (0 = horizontal, negative = raised)
  float ex = 8 + 6 * fcos(armDeg), ey = -3 + 6 * fsin(armDeg);
  float hx = ex + 6 * fcos(armDeg - 35), hy = ey + 6 * fsin(armDeg - 35);
  p.line(8, -3, ex, ey, 1.2f); p.line(ex, ey, hx, hy, 1.2f); p.hole(hx, hy, 1.6f, 1.6f);
  p.line(-8, -3, -12, 2, 1.2f); p.line(-12, 2, -11, 7, 1.2f); p.hole(-11, 7, 1.6f, 1.6f);
  p.box(-6, 7, 4, 6); p.box(2, 7, 4, 6);                     // legs
  p.box(-8, 13, 7, 2.5f); p.box(1, 13, 7, 2.5f);
}

// ------------------------------------------------------------------ icons
void drawCassette(const Pen& p, float reelDeg) {
  p.box(-15, -9.5f, 30, 19);
  p.holeBox(-12.5f, -7.2f, 25, 10.6f);
  p.box(-8.5f, -5, 17, 6.4f);
  for (int k = -1; k <= 1; k += 2) {
    float cx = 5.f * k, cy = -1.8f;
    p.hole(cx, cy, 2.6f, 2.6f);
    for (int i = 0; i < 3; ++i) {
      float a = reelDeg * k + 120.f * i;
      p.line(cx, cy, cx + 2.4f * fcos(a), cy + 2.4f * fsin(a), 0.7f);
    }
  }
  p.cut(-7, 9.5f, -5, 5.2f, 0.8f); p.cut(-5, 5.2f, 5, 5.2f, 0.8f); p.cut(5, 5.2f, 7, 9.5f, 0.8f);
  if (p.wire) { p.line(-7, 9.5f, -5, 5.2f, 1); p.line(-5, 5.2f, 5, 5.2f, 1); p.line(5, 5.2f, 7, 9.5f, 1); }
}

void drawMic(const Pen& p) {
  p.ell(0, -7, 4.6f, 4.6f); p.box(-4.6f, -7, 9.2f, 6.5f); p.ell(0, -0.5f, 4.6f, 4.6f);
  p.cut(-3, -7.5f, 3, -7.5f, 0.8f); p.cut(-3, -4.8f, 3, -4.8f, 0.8f); p.cut(-3, -2.1f, 3, -2.1f, 0.8f);
  p.arc(0, -0.5f, 7.6f, 0, 180, 1.2f);
  p.line(0, 7.1f, 0, 11, 1.2f); p.line(-5, 11.5f, 5, 11.5f, 1.5f);
}

void drawNote(const Pen& p) {
  p.ell(-1.6f, 4, 2.6f, 2.0f); p.line(0.7f, 4, 0.7f, -6, 1.0f);
  p.tri(0.7f, -6, 0.7f, -3, 4.6f, -2.2f);
}

void drawLoop(const Pen& p) {
  p.arc(0, 0, 5, 40, 320, 1.3f);
  p.tri(2.2f, -5.4f, 6.2f, -4.6f, 3.6f, -1.2f);
}

void drawSpeaker(const Pen& p, bool muted) {
  p.box(-7, -2.5f, 4, 5); p.tri(-3, -2.5f, 2, -6, 2, 6); p.tri(-3, -2.5f, -3, 2.5f, 2, 6);
  if (muted) { p.line(4, -3, 9, 3, 1.1f); p.line(9, -3, 4, 3, 1.1f); }
  else { p.arc(2, 0, 4, -45, 45, 1); p.arc(2, 0, 7, -45, 45, 1); }
}

void drawBattery(Gfx& g, float x, float y, float w, float h, int pct, bool charging, Col frame, Col fill, Col bg) {
  rectf(g, x, y, w, h, frame);
  rectf(g, x + w, y + h * 0.3f, 2, h * 0.4f, frame);
  rectf(g, x + 1, y + 1, w - 2, h - 2, bg);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  float fw = (w - 4) * pct / 100.f;
  if (fw >= 1) rectf(g, x + 2, y + 2, fw, h - 4, fill);
  if (charging) {  // tiny bolt
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    wline(g, cx + 2, y + 1, cx - 2, cy + 1, 1.6f, frame); wline(g, cx - 2, cy, cx + 2, cy, 1.6f, frame);
    wline(g, cx + 2, cy - 1, cx - 2, y + h - 1, 1.6f, frame);
  }
}

}  // namespace ui
}  // namespace cw
