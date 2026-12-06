// ChaosWatch - CoreS3 native screen: hit-tests (see S3Layout.h for the map).
#include "ui/s3/S3Layout.h"
#include <math.h>

namespace cw {
namespace s3 {

Screen screenOf(const UiModel& m) {
  if (m.overlay == Overlay::RECORDING) return SCR_REC;
  if (m.overlay == Overlay::HELP) return SCR_HELP;
  if (m.overlay == Overlay::MENU) return SCR_MENU;
  return m.s3Panel == 1 ? SCR_HOME : SCR_PLAY;
}

bool buttonRepeats(Btn b) { return b == B_PREV || b == B_NEXT || (b >= B_CELL0 && b <= B_CELL7); }
int menuCellDir(int px) {
  int cx = px < 160 ? px : px - 160;
  return cx < kMenuDecW ? -1 : 1;
}

bool buttonRect(Screen scr, Btn b, Rect& r) {
  switch (scr) {
    case SCR_PLAY:
      switch (b) {
        case B_HOME: r = {0, 0, 48, kBarH}; return true;
        case B_PREV: r = {48, 0, 40, kBarH}; return true;
        case B_NAME: r = {88, 0, 104, kBarH}; return true;
        case B_NEXT: r = {192, 0, 40, kBarH}; return true;
        case B_FX: r = {232, 0, 44, kBarH}; return true;
        case B_REC: r = {276, 0, 44, kBarH}; return true;
        case B_SOFT0: case B_SOFT1: case B_SOFT2: case B_SOFT3:
          r = {0, kBarH + 50 * (b - B_SOFT0), kRailW, 50};
          return true;
        default: return false;
      }
    case SCR_HOME:
      if (b >= B_MODE0 && b <= B_MODE5) {
        int i = b - B_MODE0;
        r = {3 + 105 * (i % 3), 42 + 78 * (i / 3), 104, 78};
        return true;
      }
      if (b == B_SETUP) { r = {0, 198, 160, 42}; return true; }
      if (b == B_HELP) { r = {160, 198, 160, 42}; return true; }
      if (b == B_HOMECLOSE) { r = {272, 0, 48, 42}; return true; }
      return false;
    case SCR_MENU:
      if (b >= B_CELL0 && b <= B_CELL7) {
        int i = b - B_CELL0;
        r = {160 * (i % 2), 26 + 43 * (i / 2), 160, 43};
        return true;
      }
      [[fallthrough]];  // the bar
    case SCR_HELP:
      if (b == B_PGPREV) { r = {0, 198, 107, 42}; return true; }
      if (b == B_CLOSE) { r = {107, 198, 106, 42}; return true; }
      if (b == B_PGNEXT) { r = {213, 198, 107, 42}; return true; }
      return false;
    case SCR_REC:
      if (b == B_RECSTOP) { r = {0, 0, kW, kH}; return true; }
      return false;
  }
  return false;
}

Btn buttonAt(Screen scr, int px, int py) {
  if (px < 0 || py < 0 || px >= kW || py >= kH) return B_NONE;
  int lo = B_NONE + 1, hi = B_COUNT - 1;
  switch (scr) {
    case SCR_PLAY: lo = B_HOME; hi = B_SOFT3; break;
    case SCR_HOME: lo = B_MODE0; hi = B_HOMECLOSE; break;
    case SCR_MENU: lo = B_CELL0; hi = B_CLOSE; break;
    case SCR_HELP: lo = B_PGPREV; hi = B_CLOSE; break;
    case SCR_REC: return B_RECSTOP;
  }
  Rect r;
  for (int b = lo; b <= hi; ++b)
    if (buttonRect(scr, (Btn)b, r) && inside(r, px, py)) return (Btn)b;
  return B_NONE;
}

void normTouch(int px, int py, float& tx, float& ty) {
  tx = (float)(px - kPlayX) / (float)(kPlayW - 1);
  ty = (float)(py - kPlayY) / (float)(kPlayH - 1);
  tx = tx < 0 ? 0 : (tx > 1 ? 1 : tx);
  ty = ty < 0 ? 0 : (ty > 1 ? 1 : ty);
}

// ------------------------------------------------------------------ PADS
static inline int padRowY(int r) { return kPlayY + kStepH + (kPlayH - kStepH) * r / 4; }  // r 0..4, top to bottom
Rect padRect(int pad) {
  int c = pad & 3, row = 3 - ((pad >> 2) & 3);  // pad 0..3 = bottom row
  int x0 = kPlayX + kPlayW * c / 4, x1 = kPlayX + kPlayW * (c + 1) / 4;
  return {x0, padRowY(row), x1 - x0, padRowY(row + 1) - padRowY(row)};
}
int padAt(int px, int py) {
  if (!inside(kPlay, px, py) || py < kPlayY + kStepH) return -1;
  int c = (px - kPlayX) * 4 / kPlayW;
  int row = 0;
  while (row < 3 && py >= padRowY(row + 1)) ++row;
  return (3 - row) * 4 + c;
}

// ------------------------------------------------------------------ PIANO
namespace {
struct PKey { int8_t semi; uint8_t row, black; int16_t x, w; };
struct PLayout { PKey keys[24]; int n = 0; int whites = 0; int8_t whiteAt[2][8] = {}; uint8_t exists[24] = {}; };
PLayout gP[kPianoSizes];
bool gPInit = false;

void build(PLayout& L, const int8_t* r0, const int8_t* r1, int n) {
  L.whites = n;
  int bw = (kPlayW / n) * 6 / 10;
  for (int row = 0; row < 2; ++row) {
    const int8_t* w = row == 0 ? r0 : r1;
    for (int i = 0; i < n; ++i) {
      int x0 = kPlayX + kPlayW * i / n, x1 = kPlayX + kPlayW * (i + 1) / n;
      L.whiteAt[row][i] = w[i];
      L.keys[L.n++] = {w[i], (uint8_t)row, 0, (int16_t)x0, (int16_t)(x1 - x0)};
      L.exists[w[i]] = 1;
    }
    for (int i = 0; i + 1 < n; ++i)
      if (w[i + 1] - w[i] == 2) {  // a black key between two white keys a whole tone apart
        int xm = kPlayX + kPlayW * (i + 1) / n;
        L.keys[L.n++] = {(int8_t)(w[i] + 1), (uint8_t)row, 1, (int16_t)(xm - bw / 2), (int16_t)bw};
        L.exists[w[i] + 1] = 1;
      }
  }
}
const PLayout& layoutOf(int size) {
  if (!gPInit) {
    static const int8_t f0[7] = {0, 2, 4, 5, 7, 9, 11}, f1[7] = {12, 14, 16, 17, 19, 21, 23};
    static const int8_t b0[5] = {0, 2, 4, 5, 7}, b1[5] = {9, 11, 12, 14, 16};
    static const int8_t h0[4] = {0, 2, 4, 5}, h1[4] = {7, 9, 11, 12};
    build(gP[kPianoFull], f0, f1, 7);
    build(gP[kPianoBig], b0, b1, 5);
    build(gP[kPianoHuge], h0, h1, 4);
    gPInit = true;
  }
  return gP[size < 0 || size >= kPianoSizes ? kPianoBig : size];
}
inline int pianoRowY(int row) { return row == 0 ? kPlayY + kPianoRowH : kPlayY; }
}  // namespace

bool pianoKeyExists(int semi, int size) { return semi >= 0 && semi < 24 && layoutOf(size).exists[semi]; }

void pianoKeyRect(int semi, int& x, int& y, int& w, int& h, int size) {
  const PLayout& L = layoutOf(size);
  for (int i = 0; i < L.n; ++i)
    if (L.keys[i].semi == semi) {
      x = L.keys[i].x; w = L.keys[i].w; y = pianoRowY(L.keys[i].row); h = L.keys[i].black ? kPianoBlackH : kPianoRowH;
      return;
    }
  x = y = w = h = 0;
}

// The touch area of a black key is 3 px wider on each side and 6 px longer than drawn, and wins over the white key under it.
int pianoKeyAt(int px, int py, int size) {
  if (!inside(kPlay, px, py)) return -1;
  const PLayout& L = layoutOf(size);
  int row = py < kPlayY + kPianoRowH ? 1 : 0;
  if (py < pianoRowY(row) + kPianoBlackH + 6)
    for (int i = 0; i < L.n; ++i) {
      const PKey& k = L.keys[i];
      if (k.black && k.row == row && px >= k.x - 3 && px < k.x + k.w + 3) return k.semi;
    }
  int i = (px - kPlayX) * L.whites / kPlayW;
  if (i > L.whites - 1) i = L.whites - 1;
  return L.whiteAt[row][i];
}

// ------------------------------------------------------------------ GUITAR
Rect guitarChipRect(int chord) { return {kPlayX + kChipW * (chord & 1), kPlayY + kChipH * ((chord >> 1) & 3), kChipW, kChipH}; }
int guitarChordAt(int px, int py) {
  int c = px < kPlayX + kChipW ? 0 : 1;
  int r = (py - kPlayY) / kChipH;
  if (py < kPlayY) r = 0;
  if (r > 3) r = 3;
  return r * 2 + c;
}
int guitarStringAt(int px, int py) {
  if (!inside(kPlay, px, py) || px < kGtrSplitX) return -1;
  int best = -1;
  float bd = (float)kStringDY * 0.5f + 1.f;
  for (int s = 0; s < 6; ++s) {
    float d = fabsf((float)py - guitarStringY(s));
    if (d < bd) { bd = d; best = s; }
  }
  return best;
}
bool guitarMuteZone(int px, int s) { (void)s; return px < kMuteX1; }

// ------------------------------------------------------------------ GRID
Rect gridCellRect(int track, int scene) { return {kGridX0 + kGridCellW * track, kPlayY + kGridCellH * scene, kGridCellW, kGridCellH}; }
Rect gridSceneRect(int scene) { return {kPlayX, kPlayY + kGridCellH * scene, kGridX0 - kPlayX, kGridCellH}; }
bool gridCellAt(int px, int py, int& track, int& scene) {
  if (!inside(kPlay, px, py) || px < kGridX0) return false;
  int t = (px - kGridX0) / kGridCellW, s = (py - kPlayY) / kGridCellH;
  if (t >= kGridRows || s >= kGridCols) return false;
  track = t; scene = s;
  return true;
}
int gridSceneAt(int px, int py) {
  if (!inside(kPlay, px, py) || px >= kGridX0) return -1;
  int s = (py - kPlayY) / kGridCellH;
  return s < kGridCols ? s : -1;
}

}  // namespace s3
}  // namespace cw
