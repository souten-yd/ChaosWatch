#include "ui/RectLayout.h"
#include <math.h>
#include <string.h>
#include "ui/Ui.h"
#include "ui/UiCore.h"

namespace cw {
namespace rect {

Zone zoneAt(int x, int y) {
  if (x < 0) x = 0;
  if (x > kW - 1) x = kW - 1;
  if (y < 0) y = 0;
  if (y > kH - 1) y = kH - 1;
  int cell = y / kBandCellH;  // 0..2
  if (x < kBandW) return cell == 0 ? Zone::Edge0 : (cell == 1 ? Zone::Edge3 : Zone::KeyA);
  if (x >= kW - kBandW) return cell == 0 ? Zone::Edge1 : (cell == 1 ? Zone::Edge2 : Zone::KeyB);
  return Zone::Face;
}

void edgeCenter(int i, int& fx, int& fy) {
  static const int xs[4] = {233, 452, 233, 14};
  static const int ys[4] = {14, 233, 452, 233};
  i &= 3;
  fx = xs[i];
  fy = ys[i];
}

void lcdToFace(int x, int y, int& fx, int& fy) {
  // the LCD pixel centre (x + 0.5) -> picture; x = 160 / y = 120 is the middle of the dial
  float px = ((float)x + 0.5f - 160.f) / kScale;
  float py = ((float)y + 0.5f - 120.f) / kScale;
  float r = sqrtf(px * px + py * py);
  if (r > (float)kFaceMaxR) {
    float k = (float)kFaceMaxR / r;
    px *= k;
    py *= k;
  }
  fx = (int)floorf(px + 233.f + 0.5f);
  fy = (int)floorf(py + 233.f + 0.5f);
}

void Router::feed(const RawPt* pts, int n, App::TouchPt* out, int& nOut, KeyEv* keys, int& nKeys) {
  nOut = nKeys = 0;
  for (auto& s : s_) s.seen = false;
  for (int i = 0; i < n; ++i) {
    Slot* sl = nullptr;
    for (auto& s : s_)
      if (s.used && s.id == pts[i].id) { sl = &s; break; }
    if (!sl) {
      for (auto& s : s_)
        if (!s.used) { sl = &s; break; }
      if (!sl) continue;  // more fingers than slots: ignore
      sl->used = true;
      sl->id = pts[i].id;
      sl->zone = zoneAt(pts[i].x, pts[i].y);
      if ((sl->zone == Zone::KeyA || sl->zone == Zone::KeyB) && nKeys < kMaxKeys)
        keys[nKeys++] = {sl->zone == Zone::KeyA ? Key::A : Key::B, true};
    }
    sl->seen = true;
    if (sl->zone == Zone::KeyA || sl->zone == Zone::KeyB) continue;
    if (nOut >= kMaxOut) continue;
    App::TouchPt& t = out[nOut++];
    t.id = sl->id;
    if (sl->zone == Zone::Face) lcdToFace(pts[i].x, pts[i].y, t.x, t.y);
    else edgeCenter((int)sl->zone - (int)Zone::Edge0, t.x, t.y);
  }
  for (auto& s : s_) {
    if (!s.used || s.seen) continue;
    if ((s.zone == Zone::KeyA || s.zone == Zone::KeyB) && nKeys < kMaxKeys) keys[nKeys++] = {s.zone == Zone::KeyA ? Key::A : Key::B, false};
    s.used = false;
  }
}

void Router::feed(App& app, const RawPt* pts, int n) {
  App::TouchPt out[kMaxOut];
  KeyEv keys[kMaxKeys];
  int nOut, nKeys;
  feed(pts, n, out, nOut, keys, nKeys);
  for (int i = 0; i < nKeys; ++i) app.onKey(keys[i].key, keys[i].down);
  app.onTouches(out, nOut);
}

uint8_t Router::heldMask() const {
  uint8_t m = 0;
  for (const auto& s : s_) {
    if (!s.used) continue;
    switch (s.zone) {
      case Zone::Edge0: m |= 1; break;
      case Zone::Edge1: m |= 2; break;
      case Zone::Edge2: m |= 4; break;
      case Zone::Edge3: m |= 8; break;
      case Zone::KeyA: m |= 16; break;
      case Zone::KeyB: m |= 32; break;
      default: break;
    }
  }
  return m;
}

// ------------------------------------------------------------------------------------------------ bands
namespace {
constexpr uint16_t kBg = 0x0000;
constexpr uint16_t kIdleFill = rgb565(22, 24, 30), kIdleEdge = rgb565(70, 74, 86), kIdleText = rgb565(120, 126, 140);
constexpr uint16_t kLitFill = rgb565(20, 70, 52), kLitEdge = rgb565(70, 220, 150), kLitText = rgb565(150, 255, 200);
constexpr uint16_t kHeldFill = rgb565(70, 230, 160), kHeldText = rgb565(0, 20, 12);
constexpr uint16_t kYellow = rgb565(255, 214, 40), kYellowDim = rgb565(96, 80, 10), kYellowHeld = rgb565(255, 244, 150);
constexpr uint16_t kBlue = rgb565(70, 130, 255), kBlueDim = rgb565(14, 34, 96), kBlueHeld = rgb565(160, 200, 255);

void cell(Gfx& g, int x, int y, uint16_t fill, uint16_t edge) {
  g.fillRoundRect(x + 2, y + 2, kBandW - 4, kBandCellH - 4, 6, edge);
  g.fillRoundRect(x + 4, y + 4, kBandW - 8, kBandCellH - 8, 5, fill);
}
}  // namespace

bool BandRenderer::draw(Gfx& g, const UiModel& m, uint8_t held) {
  char lab[4][8];
  bool act[4];
  for (int i = 0; i < 4; ++i) {
    const char* s = m.ringLabel[i] ? m.ringLabel[i] : "";
    strncpy(lab[i], s, 7);
    lab[i][7] = 0;
    act[i] = m.ringActive[i] && lab[i][0];
  }
  if (valid_ && held == held_ && !memcmp(lab, label_, sizeof lab) && !memcmp(act, active_, sizeof act)) return false;
  memcpy(label_, lab, sizeof lab);
  memcpy(active_, act, sizeof act);
  held_ = held;
  valid_ = true;

  g.beginBatch();
  g.fillRect(0, 0, kBandW, kH, kBg);
  g.fillRect(kW - kBandW, 0, kBandW, kH, kBg);
  // edge cells: index -> (band x, cell row)
  static const int ex[4] = {0, kW - kBandW, kW - kBandW, 0};
  static const int ey[4] = {0, 0, kBandCellH, kBandCellH};
  static const char* const hour[4] = {"12", "3", "6", "9"};
  for (int i = 0; i < 4; ++i) {
    bool h = (held >> i) & 1;
    bool has = lab[i][0] != 0;
    uint16_t fill = h ? kHeldFill : (act[i] ? kLitFill : kIdleFill);
    uint16_t edge = h ? kHeldFill : (act[i] ? kLitEdge : kIdleEdge);
    uint16_t txt = h ? kHeldText : (act[i] ? kLitText : kIdleText);
    cell(g, ex[i], ey[i], fill, edge);
    ui::pixText(g, (float)(ex[i] + kBandW / 2), (float)(ey[i] + 12), hour[i], 1.f, h ? kHeldText : kIdleEdge, 0);
    if (has) ui::pixText(g, (float)(ex[i] + kBandW / 2), (float)(ey[i] + kBandCellH / 2 - 3), lab[i], 1.f, txt, 0);
  }
  // keys
  bool a = (held >> 4) & 1, b = (held >> 5) & 1;
  int ky = 2 * kBandCellH;
  cell(g, 0, ky, a ? kYellowHeld : kYellowDim, kYellow);
  ui::pixText(g, (float)(kBandW / 2), (float)(ky + kBandCellH / 2 - 6), "A", 2.f, a ? kBg : kYellow, 0);
  cell(g, kW - kBandW, ky, b ? kBlueHeld : kBlueDim, kBlue);
  ui::pixText(g, (float)(kW - kBandW / 2), (float)(ky + kBandCellH / 2 - 6), "B", 2.f, b ? kBg : kBlue, 0);
  g.endBatch();
  return true;
}

}  // namespace rect
}  // namespace cw
