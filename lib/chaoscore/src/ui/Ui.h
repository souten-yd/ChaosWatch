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
// MENU overlay: item index under pixel, -1 none (tapping outside closes the menu).
int menuItemAt(int px, int py, const UiModel& m);
// True if (px,py) is inside the XY performance area (circle r < kRingInner).
bool inXYArea(int px, int py);

// MENU helpers (used by the renderer; handy for the controller too).
int menuFirstVisible(const UiModel& m);  // index of the first visible row
int menuVisibleRows(const UiModel& m);   // min(menuCount, kMenuRows)
int menuTopY(const UiModel& m);          // y of the top edge of the first visible row
}  // namespace layout

}  // namespace cw
