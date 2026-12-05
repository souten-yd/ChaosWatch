// ChaosWatch UI - original pictograms and mascots, drawn from primitives.
//
// All artwork here is original to ChaosWatch (no third-party characters,
// logos or product graphics). Every figure is drawn through a Pen so each
// theme can restyle it: solid LCD ink, printed pictogram, neon wireframe ...
//
// Cast:
//   BLIP   - round antenna creature that dances to the pitch      (KAOS)
//   TONK   - square-headed drummer behind a floor drum + cymbal    (PADS)
//   PIPI   - small wire bird (sits on "note wires")                (LCD scene)
//   ECHO   - crested parrot that repeats what it hears             (SAMPLE)
//   KNOCK  - woodpecker drumming on a log                          (LCD PADS)
//   B-1    - boxy schematic robot                                  (BLUEPRINT)
// plus cassette, microphone, note, loop, speaker and battery icons.
#pragma once
#include "ui/UiCore.h"

namespace cw {
namespace ui {

enum : uint8_t {
  PART_BODY = 1,  // static parts
  PART_A = 2, PART_B = 4, PART_C = 8, PART_D = 16, PART_E = 32,  // pose segments
  PART_ALL = 0xFF
};

// BLIP. Origin = body centre, ~26 units tall. parts: A arms-down, B left arm up,
// C right arm up, D mouth open (sing). lean -1..1 bends the antenna / eyes.
void drawBlip(const Pen& p, uint8_t parts, float lean);
uint8_t blipPose(int pose, bool sing);  // 4 dance poses -> parts

// TONK. Origin = centre, ~32 units. parts: A left stick up, B left stick on drum,
// C right stick up, D right stick on drum, E right stick on cymbal (+crash marks).
void drawTonk(const Pen& p, uint8_t parts);
uint8_t tonkPose(int pose);  // 0 rest, 1 left hit, 2 right hit, 3 cymbal

// PIPI. Origin = feet. parts: A wing up, B wing down, C beak open, D note mark.
void drawPipi(const Pen& p, uint8_t parts);

// ECHO the parrot. Origin = perch point. parts: A beak shut, B beak open, C sound marks.
void drawEcho(const Pen& p, uint8_t parts);

// KNOCK the woodpecker on a log drum. Origin = centre. parts: A head back, B pecking (+chips).
void drawKnock(const Pen& p, uint8_t parts);

// B-1 schematic robot. Origin = centre. armDeg: raised arm angle (-80..80).
void drawRobot(const Pen& p, float armDeg, bool blink);

// Icons. Origin = centre.
void drawCassette(const Pen& p, float reelDeg);                 // 30 x 19 units
void drawMic(const Pen& p);                                     // 14 x 26 units
void drawNote(const Pen& p);                                    // 8 x 12 units
void drawLoop(const Pen& p);                                    // 12 x 12 units
void drawSpeaker(const Pen& p, bool muted);                     // 14 x 12 units
void drawBattery(Gfx& g, float x, float y, float w, float h, int pct, bool charging, Col frame, Col fill, Col bg);

}  // namespace ui
}  // namespace cw
