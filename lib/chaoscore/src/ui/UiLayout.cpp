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
