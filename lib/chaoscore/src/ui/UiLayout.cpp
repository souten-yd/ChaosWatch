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
namespace {
struct PKey { int8_t semi; uint8_t row; int16_t x, w; uint8_t black; };
struct PLayout {
  PKey keys[24];
  int n = 0;
  int rowWhites[2] = {};
  int keyW = 42, blackW = 26, x0 = 86;
  int whiteAt[2][8] = {};  // row, index -> semitone
  uint8_t exists[24] = {};
};
PLayout gP[kPianoSizes];
bool gPInit = false;

void buildLayout(PLayout& L, const int8_t* r0, int n0, const int8_t* r1, int n1) {
  L.rowWhites[0] = n0; L.rowWhites[1] = n1;
  int n = n0;  // both rows have the same number of keys in every layout
  L.keyW = n == 7 ? 42 : (n == 5 ? 58 : 72);
  L.blackW = n == 7 ? 26 : (n == 5 ? 36 : 45);
  L.x0 = kCX - n * L.keyW / 2;
  for (int row = 0; row < 2; ++row) {
    const int8_t* w = row == 0 ? r0 : r1;
    int cnt = row == 0 ? n0 : n1;
    for (int i = 0; i < cnt; ++i) {
      L.whiteAt[row][i] = w[i];
      L.keys[L.n++] = {w[i], (uint8_t)row, (int16_t)(L.x0 + i * L.keyW), (int16_t)L.keyW, 0};
      L.exists[w[i]] = 1;
    }
    for (int i = 0; i + 1 < cnt; ++i)
      if (w[i + 1] - w[i] == 2) {  // a black key sits between two white keys a whole tone apart
        L.keys[L.n++] = {(int8_t)(w[i] + 1), (uint8_t)row, (int16_t)(L.x0 + (i + 1) * L.keyW - L.blackW / 2), (int16_t)L.blackW, 1};
        L.exists[w[i] + 1] = 1;
      }
  }
}
void initLayouts() {
  if (gPInit) return;
  static const int8_t f0[7] = {0, 2, 4, 5, 7, 9, 11}, f1[7] = {12, 14, 16, 17, 19, 21, 23};
  static const int8_t b0[5] = {0, 2, 4, 5, 7}, b1[5] = {9, 11, 12, 14, 16};
  static const int8_t h0[4] = {0, 2, 4, 5}, h1[4] = {7, 9, 11, 12};
  buildLayout(gP[kPianoFull], f0, 7, f1, 7);
  buildLayout(gP[kPianoBig], b0, 5, b1, 5);
  buildLayout(gP[kPianoHuge], h0, 4, h1, 4);
  gPInit = true;
}
inline const PLayout& layoutOf(int size) { initLayouts(); return gP[size < 0 || size >= kPianoSizes ? kPianoFull : size]; }
}  // namespace

bool pianoKeyExists(int semi, int size) { return semi >= 0 && semi < 24 && layoutOf(size).exists[semi]; }

void pianoKeyRect(int semi, int& x, int& y, int& w, int& h, int size) {
  const PLayout& L = layoutOf(size);
  for (int i = 0; i < L.n; ++i)
    if (L.keys[i].semi == semi) {
      x = L.keys[i].x; w = L.keys[i].w; y = kPianoRowY[L.keys[i].row]; h = L.keys[i].black ? kPianoBH : kPianoWH;
      return;
    }
  x = y = w = h = 0;
}

// Touch test. Compared with the drawn keys: the rows meet at y = 210 (the drawn gap was 8 px of dead glass), the upper
// row starts at y = 60 and the lower row runs down to y = 362, the first / last white key stretch sideways to the edge
// of the face, black keys are 8 px wider than drawn (and reach 8 px below their drawn end) and win over the white key
// under them.
int pianoKeyAt(int px, int py, int size) {
  if (radiusOf(px, py) >= (float)kPianoReach) return -1;
  const int kSplit = 210, kTop = 60, kBottom = 362;
  if (py < kTop || py >= kBottom) return -1;
  const PLayout& L = layoutOf(size);
  int row = py < kSplit ? 1 : 0;
  int y0 = kPianoRowY[row];
  if (py < y0 + kPianoBH + 8) {
    for (int i = 0; i < L.n; ++i) {
      const PKey& k = L.keys[i];
      if (!k.black || k.row != row) continue;
      if (px >= k.x - 4 && px < k.x + k.w + 4) return k.semi;
    }
  }
  int i = px - L.x0;
  i = i < 0 ? 0 : i / L.keyW;  // left of the first key: clamp to it
  int n = L.rowWhites[row];
  if (i > n - 1) i = n - 1;
  return L.whiteAt[row][i];
}

// ------------------------------------------------------------------ GUITAR
int guitarChordRow(int py) {
  int r = (py - kChordTop) / kChordRowH;
  if (py < kChordTop) r = 0;
  return r < 0 ? 0 : (r > 7 ? 7 : r);
}
static float chordHalfWidthAt(float dy) {
  float v = (float)(kRingInner * kRingInner) - dy * dy;
  return v > 0 ? sqrtf(v) : 0.f;
}
void guitarRowRect(int row, int& x, int& y, int& w, int& h) {
  y = kChordTop + row * kChordRowH;
  h = kChordRowH - 4;
  float d0 = fabsf((float)y - kCY), d1 = fabsf((float)(y + h) - kCY);
  float half = chordHalfWidthAt(d0 > d1 ? d0 : d1);
  x = (int)(kCX - half) + 6;
  w = kGtrSplitX - 6 - x;
}
float guitarStringY(int s) { return (float)(kStringY0 + kStringDY * s); }
float guitarStringX1(int s) {
  float x = kCX + chordHalfWidthAt(guitarStringY(s) - kCY) - 12.f;
  return x < kStringX0 + 40.f ? kStringX0 + 40.f : x;
}
int guitarStringAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner || px < kGtrSplitX) return -1;
  int best = -1;
  float bd = 27.f;
  for (int s = 0; s < 6; ++s) {
    float d = fabsf((float)py - guitarStringY(s));
    if (d < bd && (float)px <= guitarStringX1(s) + 12.f) { bd = d; best = s; }
  }
  return best;
}
bool guitarMuteZone(int px, int s) {
  float x0 = (float)kStringX0, x1 = guitarStringX1(s);
  return (float)px < x0 + 0.2f * (x1 - x0);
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

// ------------------------------------------------------------------ STEP
bool stepCellAt(int px, int py, int& step, int& row) {
  float r = radiusOf(px, py);
  if (r >= (float)kRingInner || r < (float)(kStepHubR - 8)) return false;
  float a = angleOf(px, py) + 90.f;  // 0 = 12 o'clock, clockwise
  if (a >= 360.f) a -= 360.f;
  step = (int)(a / kStepDeg);
  if (step > 15) step = 15;
  int rw = (int)((r - (float)kStepHubR) / (float)kStepRowH);
  row = rw < 0 ? 0 : (rw > kStepRows - 1 ? kStepRows - 1 : rw);
  return true;
}

// ------------------------------------------------------------------ HARP
float harpStringX(int s) { return (float)kCX + ((float)s - (kHarpStrings - 1) * 0.5f) * kHarpDX; }
void harpStringExtent(int s, float& y0, float& y1) {
  float dx = harpStringX(s) - (float)kCX;
  float v = 192.f * 192.f - dx * dx;
  float h = v > 0 ? sqrtf(v) : 0.f;
  if (h > (float)kHarpMaxHalf) h = (float)kHarpMaxHalf;
  y0 = (float)kCY - h; y1 = (float)kCY + h;
}
int harpStringAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  float f = ((float)px - (float)kCX) / kHarpDX + (kHarpStrings - 1) * 0.5f;
  int s = (int)floorf(f + 0.5f);
  if (s < 0) { if (f < -0.8f) return -1; s = 0; }
  if (s > kHarpStrings - 1) { if (f > kHarpStrings - 1 + 0.8f) return -1; s = kHarpStrings - 1; }
  float y0, y1;
  harpStringExtent(s, y0, y1);
  if ((float)py < y0 - 18.f || (float)py > y1 + 18.f) return -1;
  return s;
}

// ------------------------------------------------------------------ KALIMBA
int kalimbaPos(int rank) { return rank <= 0 ? 0 : ((rank & 1) ? (rank + 1) / 2 : -(rank / 2)); }
void kalimbaKeyRect(int rank, int& x, int& y, int& w, int& h) {
  int pos = kalimbaPos(rank);
  int ap = pos < 0 ? -pos : pos;
  w = kKalW;
  h = kKalLen0 - kKalLenStep * ap;
  x = kCX + pos * kKalDX - kKalW / 2;
  y = kKalBottom - h;
}
int kalimbaKeyAt(int px, int py) {
  if (radiusOf(px, py) >= (float)kRingInner) return -1;
  float f = ((float)px - (float)kCX) / (float)kKalDX;
  int pos = (int)floorf(f + 0.5f);
  int lim = (kKalKeys - 1) / 2;
  if (pos < -lim) { if (f < -(float)lim - 0.8f) return -1; pos = -lim; }
  if (pos > lim) { if (f > (float)lim + 0.8f) return -1; pos = lim; }
  int rank = pos == 0 ? 0 : (pos > 0 ? 2 * pos - 1 : -2 * pos);
  int x, y, w, h;
  kalimbaKeyRect(rank, x, y, w, h);
  if (py < y - 26 || py > kKalBottom + 28) return -1;
  return rank;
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
