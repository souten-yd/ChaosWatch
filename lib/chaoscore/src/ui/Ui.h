// ChaosWatch - UI renderer + layout hit-tests (implemented in ui/*.cpp).
#pragma once
#include "app/UiModel.h"
#include "gfx/Gfx.h"

namespace cw {

// Draw one complete frame of the UI for model m into g (466x466).
// Must be deterministic given (m) so host screenshots match the device.
void renderUi(Gfx& g, const UiModel& m);

namespace layout {
constexpr int kW = 466, kH = 466, kCX = 233, kCY = 233;
constexpr int kRingInner = 205;  // touches with radius >= this hit the ring buttons

// --- geometry shared by the renderer and the hit-tests (all themes) ---------
// Ring buttons: 4 arcs centred on 12/3/6/9 o'clock, each +-kRingHalfDeg wide.
// The four diagonal gaps between them hold the 16 step lamps (4 per beat,
// clockwise from 12 o'clock) and are NOT touch targets.
constexpr float kRingHalfDeg = 31.f;
constexpr float kStepPitchDeg = 6.5f;  // angular pitch of the step lamps
// PADS: 2 rings x 8 sectors around a display hub.
//   pads 0..7  = OUTER ring, pad 0 starts at 12 o'clock, clockwise, 45 deg each
//   pads 8..15 = INNER ring, staggered by half a sector (pad 8 is centred on 12 o'clock)
constexpr int kPadHubR = 70;   // r <  70        : hub (kit / BPM / mascot), no pad
constexpr int kPadMidR = 135;  // 70 <= r < 135  : inner ring, 135 <= r < 205 : outer ring
// MENU: up to kMenuRows rows visible, kMenuRowH px each, vertically centred,
// scrolled so the selected item stays visible (window follows menuSel).
constexpr int kMenuRows = 5, kMenuRowH = 56;

// Ring button under pixel (px,py): 0 top, 1 right, 2 bottom, 3 left, -1 none.
int ringButtonAt(int px, int py);
// PADS mode: pad index 0..15 under pixel, -1 none.
int padAt(int px, int py);
// ---- PIANO: 2 rows of white keys (row 0 = lower pitches at the bottom, row 1 = higher) ----
// Three sizes (the finger is wider than a key of the old layout: 42 px = 4 mm):
//   BIG  (0, default)  5 + 5 white keys, C..E of the next octave = 1.5 octaves, keys 58 px (5.5 mm)
//   FULL (1)           7 + 7 white keys, 2 octaves, keys 42 px (4 mm) - the original layout
//   HUGE (2)           4 + 4 white keys, C..C, keys 72 px (6.9 mm)
// pianoKeyRect() is what is drawn; the touch test pianoKeyAt() is deliberately MORE generous (see UiLayout.cpp):
// no dead band between the rows, the outermost keys stretch to the edge of the face, black keys are wider and
// win, and keys win over the 3 / 9 o'clock bezel buttons up to kPianoReach.
constexpr int kPianoBig = 0, kPianoFull = 1, kPianoHuge = 2, kPianoSizes = 3;
constexpr int kPianoX0 = 86, kPianoWW = 42, kPianoWH = 106, kPianoBW = 26, kPianoBH = 64;
constexpr int kPianoRowY[2] = {214, 100};
constexpr int kPianoReach = 212;  // keys are playable up to this radius (the bezel buttons start at kRingInner)
// semitone above the base C (0..23) under the pixel, -1 none
int pianoKeyAt(int px, int py, int size = kPianoFull);
// key rectangle (as drawn): semitone -> x,y,w,h
void pianoKeyRect(int semi, int& x, int& y, int& w, int& h, int size = kPianoFull);
inline bool pianoIsBlack(int semi) { int s = semi % 12; return s == 1 || s == 3 || s == 6 || s == 8 || s == 10; }
// does this layout have the key? (BIG / HUGE leave the top ones out)
bool pianoKeyExists(int semi, int size);

// ---- GUITAR: left half = chord band (8 rows, top to bottom), right half = 6 strings ----
constexpr int kGtrSplitX = 236;                    // x of the divider
constexpr int kChordTop = 62, kChordRowH = 42;     // 8 rows: y 62 .. 398
constexpr int kStringY0 = 108, kStringDY = 54, kStringX0 = 252;
int guitarChordRow(int py);                        // row 0..7 for a y (clamped: a held finger may drift)
inline int guitarChordAt(int px, int py) { (void)px; return guitarChordRow(py); }  // chord under a finger of the left hand
void guitarRowRect(int row, int& x, int& y, int& w, int& h);
float guitarStringY(int s);                        // centre y of string s (0 = low E, top)
float guitarStringX1(int s);                       // right end of string s (cut by the round face)
int guitarStringAt(int px, int py);                // string within 26 px of the touch (right half) or -1
bool guitarMuteZone(int px, int s);                // left 20% of a string: strumming there = dead mute
// ---- GRID ----
constexpr int kGridX0 = 107, kGridY0 = 110, kGridCW = 60, kGridCH = 44, kGridDX = 64, kGridDY = 48;
constexpr int kGridSceneY = 78, kGridSceneH = 26;
bool gridCellAt(int px, int py, int& track, int& scene);  // a clip cell
int gridSceneAt(int px, int py);                         // scene button or -1

// MENU overlay: item index under pixel, -1 none (tapping outside closes the menu).
int menuItemAt(int px, int py, const UiModel& m);
// True if (px,py) is inside the XY performance area (circle r < kRingInner).
bool inXYArea(int px, int py);
// Touch position -> the 0..1 pair the App works with (XY pad value, trail, FX): the whole 466 square.
inline void normTouch(int px, int py, float& tx, float& ty) {
  tx = px / (float)kW; ty = py / (float)kH;
  tx = tx < 0 ? 0 : (tx > 1 ? 1 : tx);
  ty = ty < 0 ? 0 : (ty > 1 ? 1 : ty);
}

// MENU helpers (used by the renderer; handy for the controller too).
int menuFirstVisible(const UiModel& m);  // index of the first visible row
int menuVisibleRows(const UiModel& m);   // min(menuCount, kMenuRows)
int menuTopY(const UiModel& m);          // y of the top edge of the first visible row
}  // namespace layout

}  // namespace cw
