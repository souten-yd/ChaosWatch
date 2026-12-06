// ChaosWatch - M5Stack CoreS3 native screen (320x240 landscape, touch only): geometry + hit-tests.
//
//   x 0      48   88        192  232   276   320
//   +--------+----+----------+----+-----+-----+  y 0
//   | FACE   | <  |  sound   | >  | FX  | REC |        top bar (40 px): FACE = HOME (modes / SETUP / HELP)
//   +----+---+----+----------+----+-----+-----+  y 40
//   | S0 |                                    |
//   +----+                                    |        left rail (44 px): the mode's four soft buttons
//   | S1 |          PLAY SURFACE              |        (the round watch's bezel buttons)
//   +----+          276 x 200                 |
//   | S2 |   KAOS / SAMPLE: XY pad            |
//   +----+   PADS: step strip + 4 x 4 pads    |
//   | S3 |   PIANO: 2 rows of keys            |
//   +----+   GUITAR: 8 chords | 6 strings     |
//        |   GRID: scenes A-D | 5 x 4 clips   |  y 240
//
// Every finger target is at least 40 px (5 mm on the 2.0" panel) in both directions, except the white keys of the optional
// FULL piano size (39 px). One finger reaches everything: what the watch does with held keys is a latch here (FX, REC).
//
// The App calls these through the `lay::` alias (app/App.cpp) when built with CW_UI_CORES3; the names it uses are the same as
// in ui/Ui.h layout:: (padAt, pianoKeyAt, guitarStringAt, gridCellAt ...). The renderer (ui/s3/S3*.cpp) draws from the same
// rectangles, so picture and touch agree. Portable: no Arduino.
#pragma once
#include <stdint.h>
#include "app/UiModel.h"

namespace cw {
namespace s3 {

constexpr int kW = 320, kH = 240;
constexpr int kSkins = 2;                      // NIGHT, DAY (UiModel::theme 0 / 1)
constexpr int kBarH = 40, kRailW = 44;
constexpr int kPlayX = 44, kPlayY = 40, kPlayW = 276, kPlayH = 200;

struct Rect { int x, y, w, h; };
inline bool inside(const Rect& r, int px, int py) { return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h; }

// ---- screens and on-screen buttons -------------------------------------------------------------------------------------
enum Screen : uint8_t { SCR_PLAY = 0, SCR_HOME, SCR_MENU, SCR_HELP, SCR_REC };
Screen screenOf(const UiModel& m);

enum Btn : uint8_t {
  B_NONE = 0,
  // play screen
  B_HOME, B_PREV, B_NAME, B_NEXT, B_FX, B_REC, B_SOFT0, B_SOFT1, B_SOFT2, B_SOFT3,
  // HOME
  B_MODE0, B_MODE1, B_MODE2, B_MODE3, B_MODE4, B_MODE5, B_SETUP, B_HELP, B_HOMECLOSE,
  // SETUP (cells of the visible page) and its bar; HELP uses the same bar
  B_CELL0, B_CELL1, B_CELL2, B_CELL3, B_CELL4, B_CELL5, B_CELL6, B_CELL7, B_PGPREV, B_PGNEXT, B_CLOSE,
  // recording: the whole screen
  B_RECSTOP,
  B_COUNT
};
// Button under a pixel on a screen (B_NONE: nothing / the play surface).
Btn buttonAt(Screen scr, int px, int py);
// The button's touch rectangle (what buttonAt answers for); false when the screen has no such button.
bool buttonRect(Screen scr, Btn b, Rect& r);
bool buttonRepeats(Btn b);                     // held = repeats (sound < >, SETUP values)

// SETUP: 2 x 4 cells per page; the left part of a cell steps the value down, the rest up.
constexpr int kMenuPerPage = 8;
constexpr int kMenuDecW = 60;                  // width of a cell's "down" side
inline int menuPages(int count) { return count <= 0 ? 1 : (count + kMenuPerPage - 1) / kMenuPerPage; }
int menuCellDir(int px);                       // -1 / +1 for a touch at x inside a cell

// ---- play surface -------------------------------------------------------------------------------------------------------
constexpr Rect kPlay = {kPlayX, kPlayY, kPlayW, kPlayH};
inline bool inXYArea(int px, int py) { return inside(kPlay, px, py); }
// touch -> 0..1 across the play surface (clamped: a finger that slides onto the bar / rail stays at the edge)
void normTouch(int px, int py, float& tx, float& ty);
inline int playPx(float tx) { return kPlayX + (int)(tx * (kPlayW - 1) + 0.5f); }
inline int playPy(float ty) { return kPlayY + (int)(ty * (kPlayH - 1) + 0.5f); }
// The rail is handled as buttons (B_SOFT*), never through the App's bezel path.
inline int ringButtonAt(int, int) { return -1; }

// PADS: 18 px step strip, then 4 x 4 pads; pad 0 is bottom-left, pad 15 top-right (rows of 4, low drums at the bottom).
constexpr int kStepH = 18;
int padAt(int px, int py);
Rect padRect(int pad);

// PIANO: two rows (row 0 = lower notes = the BOTTOM row). Sizes as on the watch: BIG 5 + 5 keys (default), FULL 7 + 7, HUGE 4 + 4.
constexpr int kPianoBig = 0, kPianoFull = 1, kPianoHuge = 2, kPianoSizes = 3;
constexpr int kPianoRowH = 100, kPianoBlackH = 58;
int pianoKeyAt(int px, int py, int size = kPianoFull);
void pianoKeyRect(int semi, int& x, int& y, int& w, int& h, int size = kPianoFull);  // as drawn
bool pianoKeyExists(int semi, int size);
inline bool pianoIsBlack(int semi) { int s = semi % 12; return s == 1 || s == 3 || s == 6 || s == 8 || s == 10; }

// GUITAR: chords = 2 columns x 4 rows on the left (reading order: 0 1 / 2 3 / 4 5 / 6 7), 6 strings on the right (0 = low E, top).
constexpr int kGtrSplitX = 140;                // a finger that starts left of this picks chords
constexpr int kChipW = 46, kChipH = 50;
constexpr int kStringX0 = 146, kStringX1 = 298, kStringY0 = 60, kStringDY = 32;
int guitarChordAt(int px, int py);             // 0..7 (clamped: a held finger may drift)
Rect guitarChipRect(int chord);
inline float guitarStringY(int s) { return (float)(kStringY0 + kStringDY * s); }
int guitarStringAt(int px, int py);            // nearest string (right part) or -1
bool guitarMuteZone(int px, int s);            // the strip next to the chords: strumming there = dead mute
constexpr int kMuteX1 = kStringX0 + (kStringX1 - kStringX0) / 5;

// GRID: scenes are ROWS here (A..D top to bottom), tracks are columns (DRUMS BASS CHORD MELODY SAMPLE).
constexpr int kGridCellW = 46, kGridCellH = 50, kGridX0 = kPlayX + 46;
bool gridCellAt(int px, int py, int& track, int& scene);
int gridSceneAt(int px, int py);
Rect gridCellRect(int track, int scene);
Rect gridSceneRect(int scene);

}  // namespace s3
}  // namespace cw
