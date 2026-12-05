// ChaosWatch - layout of the 320x240 rectangular screen (M5Stack CoreS3): shrunk dial in the middle, key bands left / right.
//
//   x 0..39        x 40..279 (240x240)         x 280..319
//   +----------+---------------------------+----------+
//   | edge 0   |                           | edge 1   |  y   0.. 79   12 o'clock | 3 o'clock
//   | (12 h)   |      the 466 picture      | (3 h)    |
//   +----------+      shrunk by 240/410    +----------+
//   | edge 3   |                           | edge 2   |  y  80..159    9 o'clock | 6 o'clock
//   | (9 h)    |                           | (6 h)    |
//   +----------+                           +----------+
//   | A yellow |                           | B blue   |  y 160..239   key A | key B
//   +----------+---------------------------+----------+
//
// Portable (no Arduino): the device HAL and the host preview / tests use the same code.
//  * Router: raw touch points on the LCD (pixels) -> App::onTouches points in the 466 picture + App::onKey events.
//  * BandRenderer: draws the two bands through cw::Gfx (320x240 coordinates), only when something changed.
#pragma once
#include <stdint.h>
#include "app/App.h"
#include "app/UiModel.h"
#include "gfx/Gfx.h"

namespace cw {
namespace rect {

constexpr int kW = 320, kH = 240;
constexpr int kBandW = 40;                 // width of each key band
constexpr int kFaceX = 40, kFaceW = 240;   // the dial square on the LCD
constexpr float kScale = 240.f / 410.f;    // picture px -> LCD px (410 = ring inner radius 205 * 2)
constexpr int kFaceMaxR = 204;             // touches in the middle never reach the bezel ring (it starts at 205)
constexpr int kBandCellH = 80;             // each of the three cells per band

enum class Zone : uint8_t { Face = 0, Edge0, Edge1, Edge2, Edge3, KeyA, KeyB };  // Edge i = ring button i (0 12h, 1 3h, 2 6h, 3 9h)

// zone under an LCD pixel (outside 0..319 x 0..239 -> clamped)
Zone zoneAt(int x, int y);
// centre of ring button i in the 466 picture: 12h (233,14), 3h (452,233), 6h (233,452), 9h (14,233)
void edgeCenter(int i, int& fx, int& fy);
// LCD pixel -> picture coordinates; the radius is limited to kFaceMaxR (see above)
void lcdToFace(int x, int y, int& fx, int& fy);

struct RawPt { int id, x, y; };      // a finger on the LCD (pixels)
struct KeyEv { Key key; bool down; };

// Touch routing. A finger's role is fixed by where it STARTS: in the middle -> a dial touch for as long as it is down
// (dragging out into a band keeps mapping to the dial, limited to r <= 204); on an edge cell -> a touch at that ring
// button's centre; on a key cell -> key A / B held until the finger lifts (never goes to onTouches).
class Router {
 public:
  static constexpr int kMaxOut = 2, kMaxKeys = 8;
  // pts = the fingers currently down. Fills out[] (picture coordinates, max kMaxOut) and keys[] (edges since the last call).
  void feed(const RawPt* pts, int n, App::TouchPt* out, int& nOut, KeyEv* keys, int& nKeys);
  // for the band renderer: bits 0..3 = edge cells held, bit 4 = key A, bit 5 = key B
  uint8_t heldMask() const;
  // convenience for the device: feed + forward to the app
  void feed(App& app, const RawPt* pts, int n);

 private:
  struct Slot { bool used = false, seen = false; int id = 0; Zone zone = Zone::Face; };
  Slot s_[6];
};

// Band drawing. g is a 320x240 Gfx. draw() paints only when the content (labels, lit state, held state) changed since
// the last paint (or after invalidate()); returns true when it painted.
class BandRenderer {
 public:
  void invalidate() { valid_ = false; }
  bool draw(Gfx& g, const UiModel& m, uint8_t heldMask);

 private:
  bool valid_ = false;
  char label_[4][8] = {};
  bool active_[4] = {};
  uint8_t held_ = 0;
};

}  // namespace rect
}  // namespace cw
