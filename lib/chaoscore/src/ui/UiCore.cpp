// ChaosWatch UI - drawing toolkit implementation (see UiCore.h).
#include "ui/UiCore.h"
#include <stdio.h>
#include <string.h>

namespace cw {
namespace ui {

// ------------------------------------------------------------------ maths
static float g_sin[1025];
static bool g_sinReady = false;
float fsin(float deg) {
  if (!g_sinReady) {  // small cache: one-time table, no effect on determinism
    for (int i = 0; i <= 1024; ++i) g_sin[i] = sinf((float)i * (2.f * kPi / 1024.f));
    g_sinReady = true;
  }
  float f = deg * (1024.f / 360.f);
  float fl = floorf(f);
  int i = ((int)fl) & 1023;
  float fr = f - fl;
  return g_sin[i] + (g_sin[i + 1] - g_sin[i]) * fr;
}

uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}

Col hsv(float h, float s, float v) {
  h = fract(h) * 6.f;
  int i = (int)h;
  float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  float r, g, b;
  switch (i) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
  return rgb565((uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255));
}

// ------------------------------------------------------------- primitives
static inline int R(float v) { return (int)lroundf(v); }

void quad(Gfx& g, V2 a, V2 b, V2 c, V2 d, Col col) {
  g.fillTriangle(R(a.x), R(a.y), R(b.x), R(b.y), R(c.x), R(c.y), col);
  g.fillTriangle(R(a.x), R(a.y), R(c.x), R(c.y), R(d.x), R(d.y), col);
}

void wline(Gfx& g, float x0, float y0, float x1, float y1, float w, Col c) {
  if (w < 1.6f) { g.drawLine(R(x0), R(y0), R(x1), R(y1), c); return; }
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  if (len < 0.01f) { g.fillRect(R(x0 - w * 0.5f), R(y0 - w * 0.5f), R(w), R(w), c); return; }
  if (fabsf(dy) < 0.01f) { g.fillRect(R(fminf(x0, x1)), R(y0 - w * 0.5f), R(fabsf(dx)) + 1, R(w), c); return; }
  if (fabsf(dx) < 0.01f) { g.fillRect(R(x0 - w * 0.5f), R(fminf(y0, y1)), R(w), R(fabsf(dy)) + 1, c); return; }
  float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
  quad(g, {x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}, c);
}

void rectf(Gfx& g, float x, float y, float w, float h, Col c) {
  int x0 = R(x), y0 = R(y), x1 = R(x + w), y1 = R(y + h);
  if (x1 > x0 && y1 > y0) g.fillRect(x0, y0, x1 - x0, y1 - y0, c);
}
void rectLine(Gfx& g, float x, float y, float w, float h, Col c) { g.drawRect(R(x), R(y), R(w), R(h), c); }
void disc(Gfx& g, float x, float y, float r, Col c) {
  if (r < 0.8f) { g.drawPixel(R(x), R(y), c); return; }
  g.fillCircle(R(x), R(y), R(r), c);
}
void circ(Gfx& g, float x, float y, float r, Col c) { if (r >= 1) g.drawCircle(R(x), R(y), R(r), c); }

#ifndef CW_ARC_COARSE
#define CW_ARC_COARSE 1
#endif
#if CW_ARC_COARSE
constexpr float kArcChord = 21.f, kArcLineChord = 10.5f;  // 1.5x fewer triangles (device bisect build)
#else
constexpr float kArcChord = 14.f, kArcLineChord = 7.f;
#endif
// Arc band from triangles. ~14 px chord per step (and never more than 12 deg)
// keeps the polygon error below ~0.4 px for every radius used by the UI.
void arcFill(Gfx& g, float cx, float cy, float r0, float r1, float a0, float a1, Col c) {
  if (r0 > r1) { float t = r0; r0 = r1; r1 = t; }
  float span = a1 - a0;
  if (span <= 0 || r1 < 0.5f) return;
  int n = (int)ceilf(span * kD2R * r1 / kArcChord);
  int nMin = (int)ceilf(span / 12.f);
  if (n < nMin) n = nMin;
  if (n < 1) n = 1;
  if (n > 120) n = 120;
  float da = span / n;
  float c0 = fcos(a0), s0 = fsin(a0);
  for (int i = 1; i <= n; ++i) {
    float a = a0 + da * i;
    float c1 = fcos(a), s1 = fsin(a);
    if (r0 < 0.75f) {
      g.fillTriangle(R(cx), R(cy), R(cx + r1 * c0), R(cy + r1 * s0), R(cx + r1 * c1), R(cy + r1 * s1), c);
    } else {
      quad(g, {cx + r0 * c0, cy + r0 * s0}, {cx + r1 * c0, cy + r1 * s0}, {cx + r1 * c1, cy + r1 * s1},
           {cx + r0 * c1, cy + r0 * s1}, c);
    }
    c0 = c1; s0 = s1;
  }
}

void arcLine(Gfx& g, float cx, float cy, float r, float a0, float a1, Col c, float w) {
  if (w >= 1.6f) { arcFill(g, cx, cy, r - w * 0.5f, r + w * 0.5f, a0, a1, c); return; }
  float span = a1 - a0;
  if (span <= 0) return;
  int n = (int)ceilf(span * kD2R * r / kArcLineChord);
  if (n < 1) n = 1;
  if (n > 120) n = 120;
  float da = span / n;
  int px = R(cx + r * fcos(a0)), py = R(cy + r * fsin(a0));
  for (int i = 1; i <= n; ++i) {
    float a = a0 + da * i;
    int x = R(cx + r * fcos(a)), y = R(cy + r * fsin(a));
    g.drawLine(px, py, x, y, c);
    px = x; py = y;
  }
}

float loopArc(const Frame& f, float r, float pos, Col c, float w) {
  pos = clamp01(pos);
  if (!f.calm) {
    float a1 = -90 + 360 * f.q(pos, 16);
    arcLine(f.g, CX, CY, r, -90, a1, c, w);
    return a1;
  }
  float end = 360.f * floorf(pos * 36.f) * (1.f / 36.f);
  for (float a = 0; a < end; a += 30.f) arcLine(f.g, CX, CY, r, -90 + a, -90 + fminf(a + 30.f, end), c, w);
  return -90 + end;
}

void dashRing(Gfx& g, float cx, float cy, float r, float dashDeg, float gapDeg, float phase, Col c, float w) {
  float period = dashDeg + gapDeg;
  if (period < 0.5f) return;
  int n = (int)(360.f / period + 0.5f);
  if (n < 1) n = 1;
  period = 360.f / n;
  for (int i = 0; i < n; ++i) {
    float a = phase + i * period;
    arcLine(g, cx, cy, r, a, a + dashDeg, c, w);
  }
}

void dashLine(Gfx& g, float x0, float y0, float x1, float y1, float dash, float gap, float phase, Col c, float w) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  if (len < 1) return;
  dx /= len; dy /= len;
  float period = dash + gap;
  float p = -fmodf(fabsf(phase), period);
  for (; p < len; p += period) {
    float a = p < 0 ? 0 : p, b = p + dash > len ? len : p + dash;
    if (b > a) wline(g, x0 + dx * a, y0 + dy * a, x0 + dx * b, y0 + dy * b, w, c);
  }
}

void ngon(Gfx& g, float cx, float cy, float r, int n, float rot, Col c, float w) {
  V2 p = polar(r, rot, cx, cy);
  for (int i = 1; i <= n; ++i) {
    V2 q = polar(r, rot + 360.f * i / n, cx, cy);
    wline(g, p.x, p.y, q.x, q.y, w, c);
    p = q;
  }
}

void ellipseFill(Gfx& g, float cx, float cy, float rx, float ry, Col c) {
  if (rx < 0.7f || ry < 0.7f) return;
  if (fabsf(rx - ry) < 0.6f) { g.fillCircle(R(cx), R(cy), R(rx), c); return; }
  // few horizontal slabs: cheap and good enough for small pictogram parts
  int rows = R(ry);
  for (int j = -rows; j <= rows; ++j) {
    float f = (float)j / (ry + 0.35f);
    float hw = rx * sqrtf(fmaxf(0.f, 1.f - f * f));
    g.fillRect(R(cx - hw), R(cy) + j, R(hw * 2) + 1, 1, c);
  }
}

void arrowHead(Gfx& g, float x, float y, float dirDeg, float len, Col c) {
  V2 a = polar(len, dirDeg + 180 - 20, x, y), b = polar(len, dirDeg + 180 + 20, x, y);
  g.fillTriangle(R(x), R(y), R(a.x), R(a.y), R(b.x), R(b.y), c);
}

// --------------------------------------------------------------- frame ctx
Frame::Frame(Gfx& g_, const UiModel& m_) : g(g_), m(m_) {
  stepped = m.motion == Motion::STEPPED;
  const uint32_t tRaw = stepped ? (m.nowMs / 125u) * 125u : m.nowMs;
  // CALM (KAOS / SAMPLE / PADS, smooth motion): the decorative animation clock and the audio-driven values (beat, level, spectrum)
  // advance in 66 ms steps (15 Hz) and in coarse levels instead of every frame. Every frame that repeats the previous one's drawing
  // calls costs nothing (TileGfx redraws only what changed), so this halves the redrawn area of the full-screen animations at 30 fps
  // while the finger-driven parts (touch point, trail, pad hit flashes) still move every frame. Other modes and overlays are untouched.
  calm = !stepped && m.overlay == Overlay::NONE && (m.mode == Mode::KAOS || m.mode == Mode::SAMPLE || m.mode == Mode::PADS);
  t = calm ? (tRaw / kUiCalmMs) * kUiCalmMs : tRaw;
  sec = (float)(t % 3600000u) * 0.001f;
  secS = calm ? (float)(((tRaw / 200u) * 200u) % 3600000u) * 0.001f : sec;
  tick = (int)(t / 125u);
  beat = clamp01(m.beatPhase);
  if (stepped) beat = floorf(beat * 4.f) * 0.25f;
  else if (calm) beat = floorf(beat * 8.f) * 0.125f;
  float k = 1.f - beat;
  kick = m.playing ? k * k * k : 0.f;
  level = calm ? floorf(clamp01(m.level) * 16.f + 0.5f) * (1.f / 16.f) : q(clamp01(m.level), 8);
  tx = snap(m.tx * layout::kW);
  ty = snap(m.ty * layout::kH);
  toast = -1;
  if (m.toast && m.toast[0] && tRaw >= m.toastMs && tRaw - m.toastMs < 900u) toast = (float)(tRaw - m.toastMs) / 900.f;
  else if (m.toast && m.toast[0] && tRaw < m.toastMs && m.nowMs >= m.toastMs && m.nowMs - m.toastMs < 900u) toast = 0;
}
float Frame::q(float v, int levels) const {
  if (!stepped) return v;
  return floorf(v * levels + 0.5f) / (float)levels;
}
float Frame::snap(float px, float grid) const {
  if (!stepped) return px;
  return floorf(px / grid) * grid + grid * 0.5f;
}
bool Frame::trail(int i, float& x, float& y, float& life) const {
  if (i < 0 || i >= kTrailLen || m.trailAge[i] == 255) return false;
  x = snap(m.trailX[i] * layout::kW);
  y = snap(m.trailY[i] * layout::kH);
  life = 1.f - m.trailAge[i] * (1.f / 255.f);
  if (stepped) life = life > 0.66f ? 1.f : (life > 0.33f ? 0.6f : 0.3f);
  return true;
}
float Frame::spec(int band) const { return calm ? floorf(clamp01(m.spectrum[band & 7]) * 5.f + 0.5f) * 0.2f : q(clamp01(m.spectrum[band & 7]), 6); }
float Frame::flash(int pad) const {
  float f = m.padFlash[pad & 15] * (1.f / 255.f);
  if (calm) return floorf(f * 6.f + 0.5f) * (1.f / 6.f);  // a decaying flash changes colour in 6 steps, not on every frame
  if (stepped) f = f > 0.55f ? 1.f : (f > 0.2f ? 0.5f : 0.f);
  return f;
}

// ------------------------------------------------------------- shared text
const char* noteName(int midi, char* buf) {
  static const char* const n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  if (midi < 0 || midi > 127) { strcpy(buf, "--"); return buf; }
  snprintf(buf, 8, "%s%d", n[midi % 12], midi / 12 - 1);
  return buf;
}
const char* fmtInt(int v, int width, bool zeroPad, char* buf) {
  snprintf(buf, 12, zeroPad ? "%0*d" : "%*d", width, v);
  return buf;
}
const char* modeName(Mode m) {
  switch (m) {
    case Mode::KAOS: return "KAOS";
    case Mode::PADS: return "PADS";
    case Mode::SAMPLE: return "SAMPLE";
    case Mode::PIANO: return "PIANO";
    case Mode::GUITAR: return "GUITAR";
    case Mode::GRID: return "GRID";
    case Mode::STEP: return "STEP";
    case Mode::HARP: return "HARP";
    case Mode::KALIMBA: return "KALIMBA";
    default: return "";
  }
}

PadGeo padGeo(int pad) {
  PadGeo p;
  if (pad < 8) {  // outer ring
    p.r0 = layout::kPadMidR + 3.f; p.r1 = layout::kRingInner - 4.f;
    p.a0 = -90.f + 45.f * pad + 1.2f; p.a1 = -90.f + 45.f * (pad + 1) - 1.2f;
  } else {        // inner ring, staggered half a sector
    int j = pad - 8;
    p.r0 = layout::kPadHubR + 3.f; p.r1 = layout::kPadMidR - 3.f;
    p.a0 = -112.5f + 45.f * j + 2.2f; p.a1 = -67.5f + 45.f * j - 2.2f;
  }
  p.amid = (p.a0 + p.a1) * 0.5f;
  p.rmid = (p.r0 + p.r1) * 0.5f;
  return p;
}

// --------------------------------------------------------------------- pen
V2 Pen::at(float u, float v) const {
  float x = u * s * kx, y = v * s * ky;
  if (rot != 0) {
    float c = fcos(rot), sn = fsin(rot);
    return {ox + x * c - y * sn, oy + x * sn + y * c};
  }
  return {ox + x, oy + y};
}
void Pen::line(float u0, float v0, float u1, float v1, float w) const {
  V2 a = at(u0, v0), b = at(u1, v1);
  float px = wire ? lw : fmaxf(1.f, w * s);
  wline(g, a.x, a.y, b.x, b.y, px, ink);
}
static void ellOutline(const Pen& p, float u, float v, float ru, float rv, Col c) {
  int n = 14;
  V2 a = p.at(u + ru, v);
  for (int i = 1; i <= n; ++i) {
    float ang = 360.f * i / n;
    V2 b = p.at(u + ru * fcos(ang), v + rv * fsin(ang));
    wline(p.g, a.x, a.y, b.x, b.y, p.lw, c);
    a = b;
  }
}
static void ellSolid(const Pen& p, float u, float v, float ru, float rv, Col c) {
  if (p.rot == 0) {
    V2 o = p.at(u, v);
    ellipseFill(p.g, o.x, o.y, fabsf(ru * p.s * p.kx), fabsf(rv * p.s * p.ky), c);
    return;
  }
  int n = 12;
  V2 o = p.at(u, v), a = p.at(u + ru, v);
  for (int i = 1; i <= n; ++i) {
    float ang = 360.f * i / n;
    V2 b = p.at(u + ru * fcos(ang), v + rv * fsin(ang));
    p.g.fillTriangle(R(o.x), R(o.y), R(a.x), R(a.y), R(b.x), R(b.y), c);
    a = b;
  }
}
void Pen::ell(float u, float v, float ru, float rv) const {
  if (wire) ellOutline(*this, u, v, ru, rv, ink); else ellSolid(*this, u, v, ru, rv, ink);
}
void Pen::hole(float u, float v, float ru, float rv) const {
  if (wire) ellOutline(*this, u, v, ru, rv, ink); else ellSolid(*this, u, v, ru, rv, paper);
}
static void boxImpl(const Pen& p, float u, float v, float w, float h, Col c, bool outline) {
  V2 a = p.at(u, v), b = p.at(u + w, v), cc = p.at(u + w, v + h), d = p.at(u, v + h);
  if (outline) {
    wline(p.g, a.x, a.y, b.x, b.y, p.lw, c); wline(p.g, b.x, b.y, cc.x, cc.y, p.lw, c);
    wline(p.g, cc.x, cc.y, d.x, d.y, p.lw, c); wline(p.g, d.x, d.y, a.x, a.y, p.lw, c);
  } else if (p.rot == 0) {
    rectf(p.g, fminf(a.x, cc.x), fminf(a.y, cc.y), fabsf(cc.x - a.x), fabsf(cc.y - a.y), c);
  } else {
    quad(p.g, a, b, cc, d, c);
  }
}
void Pen::box(float u, float v, float w, float h) const { boxImpl(*this, u, v, w, h, ink, wire); }
void Pen::holeBox(float u, float v, float w, float h) const { boxImpl(*this, u, v, w, h, wire ? ink : paper, wire); }
void Pen::tri(float u0, float v0, float u1, float v1, float u2, float v2) const {
  V2 a = at(u0, v0), b = at(u1, v1), c = at(u2, v2);
  if (wire) {
    wline(g, a.x, a.y, b.x, b.y, lw, ink); wline(g, b.x, b.y, c.x, c.y, lw, ink); wline(g, c.x, c.y, a.x, a.y, lw, ink);
  } else {
    g.fillTriangle(R(a.x), R(a.y), R(b.x), R(b.y), R(c.x), R(c.y), ink);
  }
}
void Pen::arc(float u, float v, float r, float a0, float a1, float w) const {
  int n = (int)fmaxf(3.f, (a1 - a0) / 30.f);
  float px = wire ? lw : fmaxf(1.f, w * s);
  V2 a = at(u + r * fcos(a0), v + r * fsin(a0));
  for (int i = 1; i <= n; ++i) {
    float ang = a0 + (a1 - a0) * i / n;
    V2 b = at(u + r * fcos(ang), v + r * fsin(ang));
    wline(g, a.x, a.y, b.x, b.y, px, ink);
    a = b;
  }
}
void Pen::cut(float u0, float v0, float u1, float v1, float w) const {
  if (wire) return;
  V2 a = at(u0, v0), b = at(u1, v1);
  wline(g, a.x, a.y, b.x, b.y, fmaxf(1.f, w * s), paper);
}
void Pen::dot(float u, float v, float r) const {
  V2 o = at(u, v);
  disc(g, o.x, o.y, fmaxf(1.f, r * s), ink);
}

}  // namespace ui
}  // namespace cw
