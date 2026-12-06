// ChaosWatch UI - faces of the PIANO / GUITAR / GRID modes. All five themes share this layout and
// only differ by the colour set (PlayPal). Geometry comes from layout:: so touch and drawing agree.
// Original artwork: keys, strings and rounded "clip cells" with track glyphs - nothing is copied
// from a commercial controller.
#include <stdio.h>
#include <string.h>
#include "ui/UiThemes.h"

namespace cw {
namespace ui {
namespace {

inline int I(float v) { return (int)lroundf(v); }
void rrect(Gfx& g, float x, float y, float w, float h, int r, Col c) { g.fillRoundRect(I(x), I(y), I(w), I(h), r, c); }
Col gBg = 0;  // the screen colour the caller already painted (an inner fill of this colour is skipped)
// Frame + fill with ONE area fill and a 2 px outline (the old version filled the whole rect twice).
void rframe(Gfx& g, float x, float y, float w, float h, int r, Col c, Col inner) {
  int ix = I(x), iy = I(y), iw = I(w), ih = I(h);
  if (iw > 4 && ih > 4 && inner != gBg) g.fillRoundRect(ix + 1, iy + 1, iw - 2, ih - 2, r > 1 ? r - 1 : r, inner);
  g.drawRoundRect(ix, iy, iw, ih, r, c);
  if (iw > 4 && ih > 4) g.drawRoundRect(ix + 1, iy + 1, iw - 2, ih - 2, r > 1 ? r - 1 : r, c);
}
// always quantized (also in SMOOTH motion): a flash that fades in 3 steps redraws its tiles 3 times instead of every frame
inline float qz(float v, int levels) { return floorf(v * levels + 0.5f) / (float)levels; }
const char* const kTrackNames[5] = {"DRUMS", "BASS", "CHORD", "MELODY", "SAMPLE"};
const char kSceneLetter[4][2] = {"A", "B", "C", "D"};

// ----------------------------------------------------------------------- PIANO
void piano(const Frame& f, const PlayPal& p) {
  Gfx& g = f.g; const UiModel& m = f.m;
  // header: timbre + chord button state
  pixText(g, CX, 54, m.programName ? m.programName : "", 3, p.trk[0], 0);
  char b[24];
  snprintf(b, sizeof b, "CHORD %s%s", m.chordModeName ? m.chordModeName : "", m.sustainOn ? "  SUS" : "");
  pixText(g, CX, 80, b, 2, p.dim, 0);
  // two rows of keys; whites first, blacks over them
  for (int pass = 0; pass < 2; ++pass) {
    for (int semi = 0; semi < kPianoKeys; ++semi) {
      if (!layout::pianoKeyExists(semi, m.pianoSize)) continue;
      bool black = layout::pianoIsBlack(semi);
      if (black != (pass == 1)) continue;
      int x, y, w, h;
      layout::pianoKeyRect(semi, x, y, w, h, m.pianoSize);
      float lit = m.keyLit[semi] * (1.f / 255.f);
      if (f.stepped) lit = lit > 0.5f ? 1.f : (lit > 0.15f ? 0.5f : 0.f);
      Col base = black ? p.keyB : p.keyW;
      Col glow = m.keyRole[semi] == 2 ? p.trk[3] : p.trk[0];
      Col c = mix(base, glow, lit);
      if (black) {
        rframe(g, (float)x, (float)y, (float)w, (float)h - 1.f, 5, p.bg, c);
      } else {
        rframe(g, x + 1.f, (float)y, w - 2.f, (float)h - 1.f, 6, p.line, c);
      }
      // scale hint dots + the key root
      if (m.keyRole[semi] >= 1 && lit < 0.4f) {
        float dy = black ? y + h - 10.f : y + h - 14.f;
        disc(g, x + w * 0.5f, dy, m.keyRole[semi] == 2 ? 4.5f : 2.5f, m.keyRole[semi] == 2 ? p.trk[3] : (black ? p.dim : p.trk[1]));
      }
      if (semi % 12 == 0) {  // octave label on every C
        char nn[8];
        noteName(m.pianoBase + semi, nn);
        pixText(g, x + w * 0.5f, y + h - 30.f, nn, 1.5f, p.dim, 0);
      }
    }
  }
  snprintf(b, sizeof b, "KEY %s  OCT %d-%d", m.keyName ? m.keyName : "", m.pianoBase / 12 - 1, m.pianoBase / 12);
  pixText(g, CX, 336, b, 2, p.ink, 0);
  if (m.note >= 0) { char nn[8]; noteName(m.note, nn); pixText(g, CX, 362, nn, 3, p.trk[3], 0); }
}

// ---------------------------------------------------------------------- GUITAR
// Left half: the 8 chords of the key stacked top to bottom - the row under the finger lights up
// and stays selected after the finger leaves. Right half: the strings.
void guitar(const Frame& f, const PlayPal& p) {
  Gfx& g = f.g; const UiModel& m = f.m;
  for (int i = 0; i < kNumChips; ++i) {
    int x, y, w, h;
    layout::guitarRowRect(i, x, y, w, h);
    Col q = p.trk[m.chordQual[i] > 2 ? 2 : m.chordQual[i]];
    bool sel = i == m.chordSel;
    if (sel) {
      rrect(g, (float)x, (float)y, (float)w, (float)h, 9, q);
      pixText(g, x + 14.f, y + h * 0.5f - 10.f, m.chordLabel[i], 3, p.inkOnTrack ? p.bg : p.panel, -1);
      disc(g, x + w - 12.f, y + h * 0.5f, 4, p.inkOnTrack ? p.bg : p.panel);
    } else {
      rframe(g, (float)x, (float)y, (float)w, (float)h, 9, mix(p.bg, q, 0.5f), p.panel);
      pixText(g, x + 14.f, y + h * 0.5f - 10.f, m.chordLabel[i], 3, q, -1);
    }
  }
  wline(g, layout::kGtrSplitX, 58, layout::kGtrSplitX, 404, 1, p.line);
  for (int s = 0; s < 6; ++s) {
    float y = layout::guitarStringY(s), x0 = (float)layout::kStringX0, x1 = layout::guitarStringX1(s);
    float lit = m.stringLit[s] * (1.f / 255.f);
    if (f.stepped) lit = lit > 0.4f ? 1.f : 0.f;
    float th = 1.f + (5 - s) * 0.55f;
    bool played = m.chordFret[s] >= 0;
    Col col = played ? mix(p.dim, p.hot, lit) : mix(p.bg, p.dim, 0.5f);
    float amp = lit * 6.f;
    const int seg = 8;
    float px = x0, py = y;
    for (int k = 1; k <= seg; ++k) {
      float xx = x0 + (x1 - x0) * k / seg;
      float yy = y + amp * fsin(k * 80.f + f.sec * 900.f) * fsin(180.f * k / seg);
      wline(g, px, py, xx, yy, th, col);
      px = xx; py = yy;
    }
    float zx = x0 + 0.2f * (x1 - x0);  // dead-mute strip
    wline(g, zx, y - 14, zx, y + 14, 1, p.line);
    if (m.palmMute) { for (int k = 0; k < 3; ++k) rectf(g, x1 - 38.f + k * 8.f, y - 3.f, 4, 6, p.trk[1]); }
    char t[4];
    if (played) snprintf(t, sizeof t, "%d", m.chordFret[s] + m.capo); else snprintf(t, sizeof t, "X");
    pixText(g, x1 - 2.f, y - 22.f, t, 2, played ? p.ink : p.dim, 1);
  }
  pixText(g, layout::kStringX0 + 22.f, 392.f, "MUTE", 1.5f, p.dim, 0);
  if (m.strumDir != 0)
    arrowHead(g, 380.f, 84.f + (m.strumDir > 0 ? 6.f : -6.f), m.strumDir > 0 ? 90.f : -90.f, 12.f, p.hot);
  char b[28];
  snprintf(b, sizeof b, "%s  CAPO %d%s", m.toneName ? m.toneName : "", m.capo, m.palmMute ? "  PM" : "");
  pixText(g, CX, 412, b, 2, p.ink, 0);
}

// ------------------------------------------------------------------------ GRID
void glyph(Gfx& g, int track, float cx, float cy, Col c) {
  switch (track) {
    case 0:  // drums: kick + hats dots
      disc(g, cx - 8, cy + 3, 4, c); disc(g, cx + 2, cy - 3, 2, c); disc(g, cx + 8, cy - 3, 2, c); disc(g, cx + 8, cy + 4, 2, c);
      break;
    case 1:  // bass: a low sine
      for (int i = 0; i < 4; ++i) wline(g, cx - 10 + i * 5.f, cy + (i & 1 ? 4.f : -4.f), cx - 5 + i * 5.f, cy + (i & 1 ? -4.f : 4.f), 2, c);
      break;
    case 2:  // chord: stacked bars
      rectf(g, cx - 9, cy - 8, 18, 3, c); rectf(g, cx - 9, cy - 1, 18, 3, c); rectf(g, cx - 9, cy + 6, 18, 3, c);
      break;
    case 3:  // melody: ascending steps
      rectf(g, cx - 10, cy + 3, 5, 5, c); rectf(g, cx - 3, cy - 2, 5, 5, c); rectf(g, cx + 4, cy - 8, 5, 5, c);
      break;
    default:  // sample: waveform bars
      for (int i = 0; i < 5; ++i) { float h = 3.f + 6.f * ((i * 7) % 5) / 4.f; rectf(g, cx - 10 + i * 5.f, cy - h, 3, h * 2, c); }
      break;
  }
}

void grid(const Frame& f, const PlayPal& p) {
  Gfx& g = f.g; const UiModel& m = f.m;
  bool recView = m.gridRecPhase != 0;
  if (recView) {  // the face becomes the XY pad while a gesture clip is being recorded
    float prog = m.gridRecPhase == 2 ? m.barPos : 0.f;
    Col rc = p.trk[3];
    circ(g, CX, CY, 150, p.line); circ(g, CX, CY, 100, p.line); circ(g, CX, CY, 50, p.line);
    wline(g, CX - 150, CY, CX + 150, CY, 1, p.line); wline(g, CX, CY - 150, CX, CY + 150, 1, p.line);
    arcLine(g, CX, CY, 192, -90, -90 + 360 * prog, rc, 6);
    dashRing(g, CX, CY, 192, 3, 5, 0, p.line, 1);
    bool on = f.blink(500);
    pixText(g, CX, 84, m.gridRecPhase == 1 ? "WAIT BAR" : "REC NOW", 3, on ? rc : p.dim, 0);
    char b[24];
    snprintf(b, sizeof b, "%s %s", kTrackNames[m.gridRecTrack < 0 ? 0 : m.gridRecTrack], kSceneLetter[m.gridRecScene < 0 ? 0 : m.gridRecScene]);
    pixText(g, CX, 392, b, 2.5f, p.ink, 0);
    if (m.touchDown) {
      for (int i = 0; i < kTrailLen; ++i) {
        float x, y, life;
        if (!f.trail(i, x, y, life)) continue;
        disc(g, x, y, 2.f + 6.f * life, mix(p.bg, rc, life));
      }
      disc(g, f.tx, f.ty, 9, p.hot);
    }
    return;
  }
  // scene buttons (column heads)
  for (int c = 0; c < kGridCols; ++c) {
    float x = (float)(layout::kGridX0 + c * layout::kGridDX), y = (float)layout::kGridSceneY;
    bool cur = m.gridScene == c;
    bool blink = cur && f.blink(400);
    Col col = cur ? p.hot : p.dim;
    rframe(g, x, y, (float)layout::kGridCW, (float)layout::kGridSceneH, 8, blink ? p.hot : mix(p.bg, col, 0.6f), cur ? mix(p.panel, p.hot, 0.18f) : p.panel);
    pixText(g, x + layout::kGridCW * 0.5f, y + 5.f, kSceneLetter[c], 2.5f, cur ? p.hot : p.ink, 0);
  }
  // clip cells
  float pulse = f.stepped ? (f.kick > 0.4f ? 1.f : 0.6f) : 0.6f + 0.4f * f.kick;
  for (int t = 0; t < kGridRows; ++t) {
    Col tc = p.trk[t];
    for (int s = 0; s < kGridCols; ++s) {
      float x = (float)(layout::kGridX0 + s * layout::kGridDX), y = (float)(layout::kGridY0 + t * layout::kGridDY);
      float w = (float)layout::kGridCW, h = (float)layout::kGridCH;
      int st = m.cellState[t][s];
      Col gl = tc;
      if (st == 0) {  // empty: just a faint frame (record target)
        rframe(g, x, y, w, h, 8, mix(p.bg, p.line, 0.8f), p.bg);
        continue;
      }
      if (st == 2 || st == 4) {  // playing (queued stop: blinks)
        bool dimmed = st == 4 && f.blink(250);
        Col fill = dimmed ? mix(p.panel, tc, 0.35f) : mix(mix(p.panel, tc, 0.62f), tc, pulse * 0.6f);
        rframe(g, x, y, w, h, 8, tc, fill);
        gl = p.inkOnTrack ? p.bg : p.hot;
        // bar progress along the bottom
        rectf(g, x + 6.f, y + h - 7.f, (w - 12.f) * m.barPos, 3, p.hot);
      } else if (st == 3) {  // queued start: blinking frame
        bool on = f.blink(300);
        rframe(g, x, y, w, h, 8, on ? tc : mix(p.bg, tc, 0.35f), p.panel);
        pixText(g, x + w - 10.f, y + 4.f, ">", 2, tc, 0);
      } else {  // stopped
        rframe(g, x, y, w, h, 8, mix(p.bg, tc, 0.5f), p.panel);
        gl = mix(p.panel, tc, 0.8f);
      }
      glyph(g, t, x + w * 0.5f, y + h * 0.5f - 2.f, gl);
      if (m.cellKind[t][s] == 2) disc(g, x + 8.f, y + 8.f, 3, p.hot);  // recorded gesture
    }
  }
  char b[40];
  snprintf(b, sizeof b, "SCENE %s  %d BPM", m.gridScene >= 0 ? kSceneLetter[m.gridScene] : "-", (int)(m.bpm + 0.5f));
  pixText(g, CX, 358, b, 2, p.ink, 0);
  snprintf(b, sizeof b, "%s%s%s", m.gridRecArm ? "REC ARMED " : "", m.gridClearArm ? "CLEAR ARMED " : "", m.gridAuto ? "AUTO" : "");
  if (b[0]) pixText(g, CX, 380, b, 2, f.blink(500) ? p.trk[3] : p.dim, 0);
}

// ------------------------------------------------------------------------ STEP
// 16 sectors (12 o'clock, clockwise) x 8 pitch rows (low = near the hub). Static grid + the placed notes; the only thing that
// moves is the thin hand and the lit cells of the current step, and both change only when the step changes (~8 times a second at
// 124 BPM), so most frames leave every tile untouched.
// A long diagonal line is two big triangles whose bounding boxes cover many tiles; drawn as short pieces it only touches the tiles it
// really crosses. Used by the moving hand (and, to keep the clipped redraws small, by the static sector lines).
void radial(Gfx& g, float deg, float r0, float r1, float w, Col c) {
  int n = (int)((r1 - r0) / 20.f) + 1;
  for (int i = 0; i < n; ++i) {
    V2 a = polar(r0 + (r1 - r0) * i / n, deg), b = polar(r0 + (r1 - r0) * (i + 1) / n, deg);
    wline(g, a.x, a.y, b.x, b.y, w, c);
  }
}
Col stepRowCol(const PlayPal& p, int row) { return mix(p.trk[1], p.trk[3], row * (1.f / 7.f)); }
void stepView(const Frame& f, const PlayPal& p) {
  Gfx& g = f.g; const UiModel& m = f.m;
  const int len = m.stepLen == 8 ? 8 : 16;
  const Col off = mix(p.bg, p.line, 0.45f);
  // grid: row circles + sector lines (the second half is dimmed when only 8 steps are used)
  for (int k = 0; k <= kStepRows; ++k) circ(g, CX, CY, (float)(layout::kStepHubR + k * layout::kStepRowH), k == 0 || k == kStepRows ? p.line : off);
  for (int s = 0; s < 16; ++s) {
    radial(g, layout::stepStartDeg(s), (float)layout::kStepHubR, (float)(layout::kStepHubR + kStepRows * layout::kStepRowH), 1, s % 4 == 0 ? p.line : off);
  }
  // cell dots + placed notes
  const int cur = m.stepPlaying ? m.stepPos : -1;
  for (int s = 0; s < 16; ++s) {
    float am = layout::stepStartDeg(s) + layout::kStepDeg * 0.5f;
    bool used = s < len;
    for (int r = 0; r < kStepRows; ++r) {
      float rm = layout::kStepHubR + (r + 0.5f) * layout::kStepRowH;
      bool on = m.stepRow[s] == r + 1;
      if (on) {
        float a0 = layout::stepStartDeg(s) + 1.4f, a1 = layout::stepStartDeg(s) + layout::kStepDeg - 1.4f;
        float r0 = rm - layout::kStepRowH * 0.5f + 1.5f, r1 = rm + layout::kStepRowH * 0.5f - 1.5f;
        Col c = !used ? mix(p.bg, stepRowCol(p, r), 0.35f) : (s == cur ? mix(stepRowCol(p, r), p.hot, 0.85f) : stepRowCol(p, r));
        arcFill(g, CX, CY, r0, r1, a0, a1, c);
      } else if (used) {
        V2 c = polar(rm, am);
        disc(g, c.x, c.y, 1.5f, mix(p.bg, p.dim, 0.5f));
      }
    }
  }
  // the hand (thin) + a lamp on the rim
  if (cur >= 0) {
    float a0 = layout::stepStartDeg(cur), am = a0 + layout::kStepDeg * 0.5f;
    radial(g, am, (float)layout::kStepHubR + 2.f, 190.f, 2, p.hot);
    arcFill(g, CX, CY, 191.f, 199.f, a0 + 1.5f, a0 + layout::kStepDeg - 1.5f, p.hot);
  }
  // hub: sound name, tempo, state
  disc(g, CX, CY, (float)layout::kStepHubR - 6.f, p.panel);
  circ(g, CX, CY, (float)layout::kStepHubR - 6.f, p.line);
  pixText(g, CX, CY - 15.f, m.programName ? m.programName : "", 1.5f, p.trk[0], 0);
  char b[16];
  snprintf(b, sizeof b, "%d", (int)(m.bpm + 0.5f));
  pixText(g, CX, CY - 2.f, b, 2, p.ink, 0);
  pixText(g, CX, CY + 14.f, m.stepPlaying ? "PLAY" : "STOP", 1.5f, m.stepPlaying ? p.hot : p.dim, 0);
}

// ------------------------------------------------------------------------ HARP
// 12 strings across the face, the circle cuts the outer ones short. A plucked string lights up in 3 steps (no wobble: a vibrating
// string would redraw its whole length every frame).
void harpView(const Frame& f, const PlayPal& p) {
  Gfx& g = f.g; const UiModel& m = f.m;
  pixText(g, CX, 50, m.harpChordName ? m.harpChordName : "", 2.5f, p.trk[2], 0);
  for (int s = 0; s < kHarpStrings; ++s) {
    float x = layout::harpStringX(s), y0, y1;
    layout::harpStringExtent(s, y0, y1);
    y0 += 3.f; y1 -= 3.f;
    float lit = qz(m.harpLit[s] * (1.f / 255.f), 3);
    int role = m.harpRole[s];
    Col base = role == 2 ? p.trk[0] : (role == 1 ? p.trk[2] : mix(p.bg, p.dim, 0.7f));
    Col c = mix(base, p.hot, lit);
    float th = 1.2f + (kHarpStrings - 1 - s) * 0.17f + lit * 1.2f;
    wline(g, x, y0, x, y1, th, c);
    disc(g, x, y0, 2.5f, role == 2 ? p.trk[0] : p.dim);
    disc(g, x, y1, 2.5f, role == 2 ? p.trk[0] : p.dim);
    char nn[8];
    noteName(m.harpNote[s], nn);
    nn[2] = 0;  // no octave digit: "C#" fits the 31 px pitch
    pixText(g, x, y1 + 7.f, nn, 1.5f, role == 2 ? p.trk[0] : p.dim, 0);
  }
  char b[24];
  snprintf(b, sizeof b, "OCT %d%s", m.harpOct + 1, m.harpSus ? "  SUS" : "");
  pixText(g, CX, 412, b, 2, p.ink, 0);
}

// ---------------------------------------------------------------------- KALIMBA
// Tines of different length on a common base, the longest (lowest) in the middle; a bridge bar across them.
void kalimbaView(const Frame& f, const PlayPal& p) {
  Gfx& g = f.g; const UiModel& m = f.m;
  pixText(g, CX, 50, m.programName ? m.programName : "", 3, p.trk[0], 0);
  for (int rank = kKalKeys - 1; rank >= 0; --rank) {
    int x, y, w, h;
    layout::kalimbaKeyRect(rank, x, y, w, h);
    float lit = qz(m.kalLit[rank] * (1.f / 255.f), 3);
    Col glow = m.kalRole[rank] == 2 ? p.trk[3] : p.trk[0];
    rframe(g, (float)x, (float)y, (float)w, (float)h, 7, p.line, mix(p.keyW, glow, lit));
    char nn[8];
    noteName(m.kalNote[rank], nn);
    nn[2] = 0;
    pixText(g, x + w * 0.5f, y + h - 44.f, nn, 1.5f, p.dim, 0);
    if (m.kalRole[rank] == 2 && lit < 0.4f) disc(g, x + w * 0.5f, y + 12.f, 3.5f, p.trk[3]);
  }
  rframe(g, CX - 168.f, (float)layout::kKalBottom - 24.f, 336.f, 9.f, 4, p.line, p.panel);
  char b[28];
  snprintf(b, sizeof b, "KEY %s  OCT %d", m.keyName ? m.keyName : "", m.kalOct + 1);
  pixText(g, CX, 352, b, 2, p.ink, 0);
  snprintf(b, sizeof b, "CHORD %s%s", m.chordModeName ? m.chordModeName : "", m.sustainOn ? "  SUS" : "");
  pixText(g, CX, 378, b, 2, p.dim, 0);
}

}  // namespace

// The caller has already filled the screen with p.bg (every theme does at the top of its renderer);
// filling again cost a second full 434 KB write into PSRAM per frame.
void renderPlay(const Frame& f, const PlayPal& p) {
  gBg = p.bg;
  SectionScope secPlay_(f.g, SEC_PLAY);
  circ(f.g, CX, CY, 198, p.line);
  switch (f.m.mode) {
    case Mode::PIANO: piano(f, p); break;
    case Mode::GUITAR: guitar(f, p); break;
    case Mode::STEP: stepView(f, p); break;
    case Mode::HARP: harpView(f, p); break;
    case Mode::KALIMBA: kalimbaView(f, p); break;
    default: grid(f, p); break;
  }
}

}  // namespace ui
}  // namespace cw
