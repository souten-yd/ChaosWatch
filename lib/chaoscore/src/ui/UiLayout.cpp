// ChaosWatch UI - layout hit-tests. The renderer uses the same constants
// (see Ui.h / UiCore.h padGeo, ringDeg, stepDeg) so drawing and touch agree.
#include <math.h>
#include "ui/Ui.h"

namespace cw {
namespace layout {

static inline float radiusOf(int px, int py) {
  float dx = (float)(px - kCX), dy = (float)(py - kCY);
  return sqrtf(dx * dx + dy * dy);
}
// screen angle in degrees, 0 = 3 o'clock, clockwise, range [0,360)
static inline float angleOf(int px, int py) {
  float a = atan2f((float)(py - kCY), (float)(px - kCX)) * 57.29578f;
  return a < 0 ? a + 360.f : a;
}

bool inXYArea(int px, int py) { return radiusOf(px, py) < (float)kRingInner; }

int ringButtonAt(int px, int py) {
  if (radiusOf(px, py) < (float)kRingInner) return -1;
  float a = angleOf(px, py);
  static const float centre[4] = {270.f, 0.f, 90.f, 180.f};
  for (int i = 0; i < 4; ++i) {
    float d = fabsf(a - centre[i]);
    if (d > 180.f) d = 360.f - d;
    if (d <= kRingHalfDeg) return i;
  }
  return -1;  // diagonal step-lamp gaps
}

int padAt(int px, int py) {
  float r = radiusOf(px, py);
  if (r < (float)kPadHubR || r >= (float)kRingInner) return -1;
  float a = angleOf(px, py) + 90.f;  // 0 = 12 o'clock, clockwise
  if (r >= (float)kPadMidR) {
    return ((int)floorf(a / 45.f)) & 7;  // outer ring: pads 0..7
  }
  return 8 + (((int)floorf((a + 22.5f) / 45.f)) & 7);  // inner ring: pads 8..15 (staggered)
}

// ------------------------------------------------------------------ PIANO
static const int8_t kWhiteSemi[7] = {0, 2, 4, 5, 7, 9, 11};
static const int8_t kBlackAfter[5] = {0, 1, 3, 4, 5};  // black key sits after white key i
static const int8_t kBlackSemi[5] = {1, 3, 6, 8, 10};

void pianoKeyRect(int semi, int& x, int& y, int& w, int& h) {
  int row = semi / 12, s = semi % 12;
  y = kPianoRowY[row];
  for (int i = 0; i < 7; ++i)
    if (kWhiteSemi[i] == s) { x = kPianoX0 + i * kPianoWW; w = kPianoWW; h = kPianoWH; return; }
  for (int b = 0; b < 5; ++b)
    if (kBlackSemi[b] == s) { x = kPianoX0 + (kBlackAfter[b] + 1) * kPianoWW - kPianoBW / 2; w = kPianoBW; h = kPianoBH; return; }
  x = y = w = h = 0;
}

int pianoKeyAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  for (int row = 0; row < 2; ++row) {
    int y0 = kPianoRowY[row];
    if (py < y0 || py >= y0 + kPianoWH) continue;
    if (py < y0 + kPianoBH) {
      for (int b = 0; b < 5; ++b) {
        int cx = kPianoX0 + (kBlackAfter[b] + 1) * kPianoWW;
        if (px >= cx - kPianoBW / 2 && px < cx + kPianoBW / 2) return row * 12 + kBlackSemi[b];
      }
    }
    int i = (px - kPianoX0) / kPianoWW;
    if (px < kPianoX0 || i < 0 || i > 6) return -1;
    return row * 12 + kWhiteSemi[i];
  }
  return -1;
}

// ------------------------------------------------------------------ GUITAR
void guitarChipRect(int i, int& x, int& y, int& w, int& h) {
  int row = i / 4, col = i % 4;
  h = 30;
  if (row == 0) { w = 54; y = 64; x = kCX - 112 + col * 56; }
  else { w = 62; y = 100; x = kCX - 128 + col * 64; }
}
int guitarChordAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  for (int i = 0; i < 8; ++i) {
    int x, y, w, h;
    guitarChipRect(i, x, y, w, h);
    if (px >= x - 2 && px < x + w + 2 && py >= y - 2 && py < y + h + 4) return i;
  }
  return -1;
}
float guitarStringY(int s) { return (float)(kStringY0 + kStringDY * s); }
float guitarStringHalf(int s) {
  float dy = guitarStringY(s) - (float)kCY;
  float h = sqrtf((float)(kRingInner * kRingInner) - dy * dy) - 14.f;
  return h < 20.f ? 20.f : h;
}
int guitarStringAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  int best = -1;
  float bd = 21.f;
  for (int s = 0; s < 6; ++s) {
    float d = fabsf((float)py - guitarStringY(s));
    if (d < bd && fabsf((float)(px - kCX)) <= guitarStringHalf(s) + 12.f) { bd = d; best = s; }
  }
  return best;
}
bool guitarMuteZone(int px, int s) {
  float h = guitarStringHalf(s);
  return (float)px < kCX - h + 0.24f * 2.f * h;
}

// ------------------------------------------------------------------ GRID
bool gridCellAt(int px, int py, int& track, int& scene) {
  if (radiusOf(px, py) >= (float)kRingInner) return false;
  int dx = px - kGridX0, dy = py - kGridY0;
  if (dx < 0 || dy < 0) return false;
  int c = dx / kGridDX, r = dy / kGridDY;
  if (c >= 4 || r >= 5) return false;
  track = r; scene = c;
  return true;
}
int gridSceneAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  if (py < kGridSceneY - 6 || py >= kGridSceneY + kGridSceneH + 4) return -1;
  int dx = px - kGridX0;
  if (dx < 0) return -1;
  int c = dx / kGridDX;
  return c < 4 ? c : -1;
}

int menuVisibleRows(const UiModel& m) {
  int n = m.menuCount < 0 ? 0 : m.menuCount;
  if (n > kMaxMenuItems) n = kMaxMenuItems;
  return n < kMenuRows ? n : kMenuRows;
}
int menuFirstVisible(const UiModel& m) {
  int n = m.menuCount > kMaxMenuItems ? kMaxMenuItems : m.menuCount;
  int maxFirst = n - kMenuRows;
  if (maxFirst <= 0) return 0;
  int first = m.menuSel - kMenuRows / 2;
  if (first < 0) first = 0;
  if (first > maxFirst) first = maxFirst;
  return first;
}
int menuTopY(const UiModel& m) { return kCY - menuVisibleRows(m) * kMenuRowH / 2; }

int menuItemAt(int px, int py, const UiModel& m) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  int rows = menuVisibleRows(m);
  int top = menuTopY(m);
  if (py < top || py >= top + rows * kMenuRowH) return -1;
  return menuFirstVisible(m) + (py - top) / kMenuRowH;
}

}  // namespace layout
}  // namespace cw
