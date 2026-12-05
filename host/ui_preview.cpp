// ChaosWatch host tool: renders the real UI code (lib/chaoscore/src/ui) with
// the SoftGfx rasterizer for every theme x mode x overlay, plus animation
// frames for SMOOTH and STEPPED motion, and prints draw-call statistics.
//
//   ui_preview <outdir> [stills|anim|stats|sheet|all]   (sheet = font specimen + hit-test maps)
//
// Frames are written as PPM; host/tools/ui_previews.py turns them into PNGs,
// GIFs and the contact sheet (see host/CMakeLists.txt target `ui_previews`).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "Png.h"
#include "SoftGfx.h"
#include "gfx/ScaledGfx.h"
#include "ui/RectLayout.h"
#include "app/UiModel.h"
#include "ui/Ui.h"
#include "ui/UiCore.h"
#include "ui/UiPicto.h"

using namespace cw;

static const char* kThemeNames[] = {"segment", "calc", "gamewatch", "neon", "blueprint", "vapor", "terminal", "paper", "aurora", "candy"};
static_assert(sizeof(kThemeNames) / sizeof(kThemeNames[0]) == (int)Theme::COUNT, "kThemeNames must list every theme");

enum Scene { SC_KAOS, SC_PADS, SC_SAMPLE, SC_MENU, SC_REC, SC_FX, SC_TOAST, SC_EMPTY, SC_IDLE, SC_PIANO, SC_PIANOFULL, SC_GUITAR, SC_GRID, SC_HELP, SC_COUNT };
static const char* kSceneNames[] = {"kaos", "pads", "sample", "menu", "rec", "fx", "toast", "nosample", "idle", "piano", "pianofull", "guitar", "grid", "help"};

static void touchPath(float t, float& x, float& y) {
  x = 0.5f + 0.27f * sinf(t * 0.0021f + 1.0f) + 0.07f * sinf(t * 0.0067f);
  y = 0.52f + 0.20f * cosf(t * 0.0017f) + 0.05f * sinf(t * 0.0051f + 2.f);
}

// Fill the model with plausible live data - a pure function of (scene, t).
static void fillModel(UiModel& m, Theme th, Motion mo, Scene sc, uint32_t t) {
  m = UiModel();
  m.nowMs = t;
  m.fps = 48;
  m.theme = th;
  m.motion = mo;
  m.bpm = 124;
  float beatMs = 60000.f / m.bpm;
  float beats = t / beatMs;
  m.beatPhase = beats - floorf(beats);
  m.step = ((int)(beats * 4)) & 15;
  m.bar = (((int)beats) / 4) & 3;
  m.playing = true;
  m.scaleName = "MINPENT";
  m.keyName = "F#";
  m.batteryPct = 78;
  m.tiltOn = true; m.tiltX = sinf(t * 0.0013f) * 0.8f; m.tiltY = cosf(t * 0.0017f) * 0.6f;
  float kick = powf(1.f - m.beatPhase, 2.f);
  m.level = 0.25f + 0.6f * kick;
  for (int b = 0; b < 8; ++b)
    m.spectrum[b] = fminf(1.f, (0.15f + 0.75f * fabsf(sinf(t * 0.0023f * (b * 0.37f + 1) + b * 1.3f))) * (0.45f + 0.55f * kick) * (1.f - b * 0.05f));

  static int8_t wave[kWaveOverview];
  for (int i = 0; i < kWaveOverview; ++i) {
    float e = expf(-i / 70.f) * (0.55f + 0.45f * sinf(i * 0.9f)) + 0.35f * expf(-(i - 55) * (i - 55) / 90.f);
    wave[i] = (int8_t)(120.f * fminf(1.f, fabsf(e)) * (0.6f + 0.4f * fabsf(sinf(i * 2.1f))));
  }
  memcpy(m.wave, wave, sizeof(wave));

  Mode mode = Mode::KAOS;
  if (sc == SC_PADS) mode = Mode::PADS;
  if (sc == SC_SAMPLE || sc == SC_EMPTY || sc == SC_REC) mode = Mode::SAMPLE;
  if (sc == SC_PIANO || sc == SC_PIANOFULL) mode = Mode::PIANO;
  if (sc == SC_GUITAR) mode = Mode::GUITAR;
  if (sc == SC_GRID) mode = Mode::GRID;
  m.mode = mode;

  // touch + trail
  bool touching = (sc < SC_PIANO && sc != SC_IDLE && sc != SC_MENU && sc != SC_REC && sc != SC_EMPTY && mode != Mode::PADS);
  for (int i = 0; i < kTrailLen; ++i) m.trailAge[i] = 255;
  if (touching) {
    m.touchDown = true;
    touchPath((float)t, m.tx, m.ty);
    for (int i = 0; i < kTrailLen; ++i) {
      float tt = (float)t - i * 22.f;
      if (tt < 0) break;
      touchPath(tt, m.trailX[i], m.trailY[i]);
      m.trailAge[i] = (uint8_t)(i * 250 / kTrailLen);
    }
    m.note = 42 + (int)(m.tx * 30);
    m.playhead = fmodf(t / 1700.f, 1.f);
  }

  switch (mode) {
    case Mode::KAOS:
      m.program = 2; m.programName = "ACID";
      m.ringLabel[0] = "LOOP"; m.ringLabel[1] = "ARP"; m.ringLabel[2] = "HOLD"; m.ringLabel[3] = "CLEAR";
      m.ringActive[0] = true; m.ringActive[1] = true; m.arpOn = true;
      m.loopPlay = true; m.loopLayers = 2; m.loopPos = fmodf(beats / 4.f, 1.f);
      break;
    case Mode::PADS: {
      m.program = 1; m.programName = "KIT 909"; m.kit = 1; m.kitName = "909";
      m.ringLabel[0] = "PLAY"; m.ringLabel[1] = "REC"; m.ringLabel[2] = "CLEAR"; m.ringLabel[3] = "FILL";
      m.ringActive[0] = true; m.ringActive[1] = ((t / 4000) & 1) == 0;
      m.seq[0] = 0x1111; m.seq[1] = 0x1010; m.seq[2] = 0x4444; m.seq[3] = 0x8080;
      m.seq[5] = 0x0240; m.seq[9] = 0x2002; m.seq[10] = 0xAAAA & 0x0F0F; m.seq[13] = 0x0808; m.seq[14] = 0x4000;
      m.selectedPad = 2;
      float stepMs = beatMs / 4;
      for (int p = 0; p < kNumPads; ++p) {
        float best = 1e9f;
        for (int k = 0; k < 16; ++k) {  // most recent trigger of this pad
          float st = floorf(t / stepMs) - k;
          if (st < 0) break;
          int s = ((int)st) & 15;
          if (m.seq[p] & (1u << s)) { best = t - st * stepMs; break; }
        }
        float f = 255.f * expf(-best / 130.f);
        m.padFlash[p] = (uint8_t)(f < 4 ? 0 : f);
      }
      break;
    }
    case Mode::PIANO:
      m.program = 0; m.programName = "EPIANO"; m.chordModeName = "TRIAD"; m.sustainOn = true;
      m.pianoSize = sc == SC_PIANO ? layout::kPianoBig : layout::kPianoFull;
      m.pianoBase = 48;
      m.ringLabel[0] = "OCT+"; m.ringLabel[1] = "CHORD"; m.ringLabel[2] = "SUS"; m.ringLabel[3] = "OCT-";
      m.ringActive[1] = true;
      for (int i = 0; i < kPianoKeys; ++i) { int s12 = i % 12; m.keyRole[i] = s12 == 6 ? 2 : ((s12 == 1 || s12 == 3 || s12 == 8 || s12 == 10 || s12 == 6) ? 1 : 0); }
      m.keyLit[4] = 220; m.keyLit[8] = 140; m.keyLit[11] = 90; m.keyLit[16] = 255; m.note = 54;
      break;
    case Mode::GUITAR: {
      m.program = 0; m.programName = "STEEL"; m.toneName = "STEEL"; m.capo = 2; m.chordSel = 2;
      static const char* ch[8] = {"F#", "B-", "C#", "D", "E", "A", "G#7", "F#-"};
      for (int i = 0; i < 8; ++i) { snprintf(m.chordLabel[i], 5, "%s", ch[i]); m.chordQual[i] = i == 1 || i == 7 ? 1 : (i == 6 ? 2 : 0); }
      int8_t fr[6] = {-1, 4, 4, 3, 2, 0};
      for (int i = 0; i < 6; ++i) m.chordFret[i] = fr[i];
      m.stringLit[2] = 255; m.stringLit[3] = 150; m.strumDir = 1;
      m.ringLabel[0] = "TONE"; m.ringLabel[1] = "CAPO"; m.ringLabel[2] = "MUTE"; m.ringLabel[3] = "STRUM";
      m.ringActive[2] = false;
      break;
    }
    case Mode::GRID:
      m.program = 0; m.programName = "GRID"; m.gridScene = 1; m.barPos = fmodf(beats / 4.f, 1.f);
      for (int r = 0; r < kGridRows; ++r)
        for (int c = 0; c < kGridCols; ++c) { m.cellState[r][c] = (uint8_t)((r + c * 2) % 5 == 4 ? 0 : (r * 3 + c) % 5); m.cellKind[r][c] = (r + c) % 3 == 0 ? 2 : 1; if (m.cellState[r][c] == 0) m.cellKind[r][c] = 0; }
      m.cellState[0][1] = 2; m.cellState[1][1] = 2; m.cellState[2][1] = 3;
      m.ringLabel[0] = "REC"; m.ringLabel[1] = "AUTO"; m.ringLabel[2] = "CLEAR"; m.ringLabel[3] = "STOP";
      m.ringActive[1] = true; m.gridAuto = true;
      break;
    default:
      m.program = 0; m.programName = "GRAIN";
      m.ringLabel[0] = "LOOP"; m.ringLabel[1] = "ARP"; m.ringLabel[2] = "HOLD"; m.ringLabel[3] = "CLEAR";
      m.ringActive[2] = true; m.holdOn = true;
      m.hasSample = sc != SC_EMPTY; m.sampleSeconds = 2.4f;
      break;
  }
  if (sc == SC_EMPTY) { m.hasSample = false; m.sampleSeconds = 0; memset(m.wave, 0, sizeof(m.wave)); m.playhead = -1; m.note = -1; }
  if (sc == SC_IDLE) { m.note = -1; }
  if (sc == SC_FX) {
    m.fxActive = true; m.fxName = "STUTTER";
    m.fxX = m.tx; m.fxY = m.ty;
  }
  if (sc == SC_TOAST) { m.toast = "ACID"; m.toastMs = t - 300; }
  if (sc == SC_MENU) {
    static const char* labs[21] = {"HELP", "THEME", "MOTION", "SCALE", "KEY", "OCTAVES", "BPM", "FX", "TILT", "VOLUME", "BRIGHT", "SLEEP", "HAPTIC", "SOUND", "MIC", "LOOP", "ARP", "SWING", "KIT", "SAVE", "ABOUT"};
    static const char* vals[21] = {"OPEN", "", "", "MINPENT", "F#", "2", "124", "STUTTER", "OFF", "80", "70", "5 MIN", "ON", "SPEAKER", "AUTO", "4 BAR", "UP", "20", "909", "SLOT 1", "V0.9"};
    static MenuItemView it[21];
    static const char* tn[] = {"SEGMENT", "CALC", "GAMEWTCH", "NEON", "BLUEPRNT", "VAPOR", "TERMINAL", "PAPER", "AURORA", "CANDY"};
    for (int i = 0; i < 21; ++i) { it[i].label = labs[i]; it[i].value = vals[i]; }
    it[1].value = tn[(int)th];
    it[2].value = mo == Motion::SMOOTH ? "SMOOTH" : "STEPPED";
    m.overlay = Overlay::MENU; m.menuCount = 21; m.menuSel = 1;
    for (int i = 0; i < 21; ++i) m.menu[i] = it[i];
  }
  if (sc == SC_HELP) {
    static const char* hl[8] = {"TOUCH  PLAY NOTES", "X  PITCH ON SCALE", "Y  TIMBRE", "YEL KEY  PUNCH FX", "BLU KEY  RECORD", "LOOP  OVERDUB", "ARP  AUTO ARPEGGIO", "HOLD  LATCH SOUND"};
    m.overlay = Overlay::HELP; m.helpPage = 1; m.helpPages = 4; m.helpTitle = "KAOS"; m.helpLineCount = 8;
    for (int i = 0; i < 8; ++i) m.helpLine[i] = hl[i];
  }
  if (sc == SC_REC) {
    m.overlay = Overlay::RECORDING;
    m.recProgress = fmodf(t / 6000.f, 1.f) * 0.9f + 0.05f;
    m.recLevel = 0.3f + 0.5f * fabsf(sinf(t * 0.011f)) * (0.6f + 0.4f * sinf(t * 0.0031f));
    m.sampleSeconds = m.recProgress * 6.f;
    m.hasSample = false;
    for (int i = 0; i < kWaveOverview; ++i)
      m.wave[i] = i < m.recProgress * kWaveOverview ? wave[(i * 7) % kWaveOverview] : 0;
    m.level = 0; memset(m.spectrum, 0, sizeof(m.spectrum));
    m.ringLabel[0] = m.ringLabel[1] = m.ringLabel[2] = m.ringLabel[3] = "";
  }
}

// Counts primitives + filled pixels so we can sanity-check the device budget.
class CountGfx : public SoftGfx {
 public:
  CountGfx() : SoftGfx(466, 466) {}
  long calls = 0, px = 0, tris = 0, rects = 0, lines = 0, circles = 0, arcs = 0;
  void reset() { calls = px = tris = rects = lines = circles = arcs = 0; }
  void fillScreen(uint16_t c) override { ++calls; px += 466 * 466; SoftGfx::fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c) override { SoftGfx::drawPixel(x, y, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) override {
    ++calls; ++lines; px += std::max(abs(x1 - x0), abs(y1 - y0)) + 1; SoftGfx::drawLine(x0, y0, x1, y1, c);
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) override {
    ++calls; ++rects; if (w > 0 && h > 0) px += (long)w * h; SoftGfx::fillRect(x, y, w, h, c);
  }
  void drawRect(int x, int y, int w, int h, uint16_t c) override { ++calls; ++rects; px += 2 * (w + h); SoftGfx::drawRect(x, y, w, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) override {
    ++calls; ++rects; px += (long)w * h; SoftGfx::fillRoundRect(x, y, w, h, r, c);
  }
  void drawCircle(int x, int y, int r, uint16_t c) override { ++calls; ++circles; px += (long)(6.3f * r); SoftGfx::drawCircle(x, y, r, c); }
  void fillCircle(int x, int y, int r, uint16_t c) override { ++calls; ++circles; px += (long)(3.15f * r * r); SoftGfx::fillCircle(x, y, r, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) override {
    ++calls; ++tris; px += labs((long)(x1 - x0) * (y2 - y0) - (long)(x2 - x0) * (y1 - y0)) / 2 + 2;
    SoftGfx::fillTriangle(x0, y0, x1, y1, x2, y2, c);
  }
  void fillArc(int x, int y, int r0, int r1, float a0, float a1, uint16_t c) override {
    ++calls; ++arcs; float sp = a1 - a0; if (sp <= 0) sp += 360; px += (long)(fabsf((float)(r1 * r1 - r0 * r0)) * sp * 0.00873f);
    SoftGfx::fillArc(x, y, r0, r1, a0, a1, c);
  }
};

static std::string outdir;
static void save(SoftGfx& g, const char* name) {
  std::string p = outdir + "/" + name + ".ppm";
  if (!g.savePPM(p.c_str())) { fprintf(stderr, "cannot write %s\n", p.c_str()); exit(1); }
}

static void stills() {
  SoftGfx g(466, 466);
  UiModel m;
  char name[96];
  for (int th = 0; th < (int)Theme::COUNT; ++th) {
    for (int sc = 0; sc < SC_COUNT; ++sc) {
      for (int mo = 0; mo < 2; ++mo) {
        if (mo == 1 && !(sc == SC_KAOS || sc == SC_PADS || sc == SC_SAMPLE)) continue;
        g.fillScreen(0);  // round panel: corners are never drawn by the themes
        // pick a time where a beat just landed and several pads are flashing
        fillModel(m, (Theme)th, (Motion)mo, (Scene)sc, 12140 + sc * 977);
        renderUi(g, m);
        snprintf(name, sizeof(name), "still_%s_%s%s", kThemeNames[th], kSceneNames[sc], mo ? "_stepped" : "");
        save(g, name);
      }
    }
  }
}

// 4 s tour: KAOS (touch trail, FX punch-in) -> PADS (hits, toast) -> SAMPLE (toast).
static void anim() {
  SoftGfx g(466, 466);
  UiModel m;
  char name[96];
  const int fps = 25, frames = 100;
  for (int th = 0; th < (int)Theme::COUNT; ++th)
    for (int mo = 0; mo < 2; ++mo)
      for (int i = 0; i < frames; ++i) {
        uint32_t t = 20000 + i * 1000 / fps;
        float s = i / (float)fps;
        Scene sc = s < 1.4f ? SC_KAOS : (s < 3.0f ? SC_PADS : SC_SAMPLE);
        fillModel(m, (Theme)th, (Motion)mo, sc, t);
        if (sc != SC_KAOS) {
          m.toast = sc == SC_PADS ? "KIT 909" : "GRAIN";
          m.toastMs = 20000 + (sc == SC_PADS ? 1400 : 3000);
        }
        if (sc == SC_KAOS && s > 0.9f) { m.fxActive = true; m.fxName = "STUTTER"; m.fxX = m.tx; m.fxY = m.ty; }
        g.fillScreen(0);
        renderUi(g, m);
        snprintf(name, sizeof(name), "anim_%s_%s_%03d", kThemeNames[th], mo ? "stepped" : "smooth", i);
        save(g, name);
      }
}

static void stats() {
  CountGfx g;
  UiModel m;
  printf("%-10s %-8s %7s %6s %6s %6s %5s %5s %9s %8s\n", "theme", "scene", "calls", "rects", "tris", "lines", "circ", "arcs", "px", "est_ms");
  for (int th = 0; th < (int)Theme::COUNT; ++th)
    for (int sc = 0; sc < SC_COUNT; ++sc) {
      long calls = 0, px = 0, rects = 0, tris = 0, lines = 0, circ = 0, arcs = 0;
      const int N = 16;
      for (int i = 0; i < N; ++i) {  // average over a beat
        fillModel(m, (Theme)th, Motion::SMOOTH, (Scene)sc, 12000 + i * 37);
        g.reset();
        renderUi(g, m);
        calls += g.calls; px += g.px; rects += g.rects; tris += g.tris; lines += g.lines; circ += g.circles; arcs += g.arcs;
      }
      // Rough device model: ~1.5 us per primitive + ~12 ns per pixel written to the PSRAM sprite.
      double ms = (calls / (double)N) * 0.0015 + (px / (double)N) * 0.000012;
      printf("%-10s %-8s %7ld %6ld %6ld %6ld %5ld %5ld %9ld %8.2f\n", kThemeNames[th], kSceneNames[sc], calls / N, rects / N,
             tris / N, lines / N, circ / N, arcs / N, px / N, ms);
    }
}

// Font + pictogram specimen sheet (for eyeballing glyphs).
static void sheet() {
  SoftGfx g(466, 466);
  using namespace cw::ui;
  g.fillScreen(0);
  pixText(g, 233, 60, "ABCDEFGHIJKLM", 2, 0xFFFF, 0);
  pixText(g, 233, 80, "NOPQRSTUVWXYZ", 2, 0xFFFF, 0);
  pixText(g, 233, 100, "0123456789 #+-/:.%<>!?", 2, hex(0xFFD040), 0);
  pixText(g, 233, 122, "KAOS PADS 124BPM", 3, hex(0x40E0FF), 0);
  SegFont f; f.w = 20; f.h = 34; f.th = 4; f.gap = 6; f.on = hex(0xFF8A00); f.ghost = hex(0x1c2026); f.showGhost = true;
  segText(g, 233, 152, "ABCDEFGHIJKLM", f, 0);
  segText(g, 233, 194, "NOPQRSTUVWXYZ", f, 0);
  f.seven = true; f.slant = 0.12f; f.w = 24; f.h = 44; f.th = 6; f.on = hex(0x40FF80);
  segText(g, 233, 238, "0123456789", f, 0);
  f.seven = false; f.lines = true; f.th = 2; f.w = 14; f.h = 22; f.slant = 0; f.showGhost = false; f.on = 0xFFFF;
  segText(g, 233, 292, "F#3 +-/*=<>?% 12:45.6", f, 0);
  Pen p(g, 80, 350, 2.2f, hex(0x40E0FF), 0);
  drawBlip(p, blipPose(1, true), 0.6f);
  p.ox = 150; drawTonk(p, tonkPose(1));
  p.ox = 225; p.oy = 365; drawPipi(p, PART_BODY | PART_A | PART_C | PART_D);
  p.ox = 285; p.oy = 375; drawEcho(p, PART_BODY | PART_B | PART_C);
  p.ox = 345; p.oy = 350; drawKnock(p, PART_BODY | PART_B);
  p.ox = 400; p.wire = true; drawRobot(p, -40, false);
  p.wire = false; p.s = 1.8f; p.ox = 150; p.oy = 420; drawCassette(p, 30);
  p.ox = 210; drawMic(p); p.ox = 250; drawNote(p); p.ox = 285; drawLoop(p); p.ox = 320; drawSpeaker(p, true);
  for (int i = 0; i < 4; ++i) pixArc(g, 219, ringDeg(i), i == 0 ? "LOOP" : i == 1 ? "ARP" : i == 2 ? "HOLD" : "CLEAR", 2.5f, 0xFFFF, i == 2);
  save(g, "sheet_fonts");
}

// Hit-test check: paints layout:: results over the real PADS / MENU frames
// (one dot every 5 px) so drawing/touch agreement can be eyeballed.
static void hitmaps() {
  SoftGfx g(466, 466);
  UiModel m;
  static const uint16_t pal[8] = {0xF800, 0x07E0, 0x001F, 0xFFE0, 0xF81F, 0x07FF, 0xFD20, 0xFFFF};
  fillModel(m, Theme::BLUEPRINT, Motion::SMOOTH, SC_IDLE, 12000);
  m.mode = Mode::PADS;
  renderUi(g, m);
  for (int y = 2; y < 466; y += 5)
    for (int x = 2; x < 466; x += 5) {
      int p = layout::padAt(x, y), r = layout::ringButtonAt(x, y);
      if (p >= 0) g.fillRect(x, y, 2, 2, pal[p & 7]);
      if (r >= 0) g.fillRect(x - 1, y - 1, 3, 3, pal[r + 4]);
      if (p >= 0 && !layout::inXYArea(x, y)) g.fillRect(x - 2, y - 2, 5, 5, 0xFFFF);  // must never happen
    }
  save(g, "hit_pads");
  fillModel(m, Theme::SEGMENT, Motion::SMOOTH, SC_MENU, 12000);
  renderUi(g, m);
  for (int y = 2; y < 466; y += 5)
    for (int x = 2; x < 466; x += 5) {
      int i = layout::menuItemAt(x, y, m);
      if (i >= 0) g.fillRect(x, y, 2, 2, pal[i & 7]);
    }
  save(g, "hit_menu");
}


// CoreS3 composite (320x240): the real UI shrunk by ScaledGfx into the 240x240 middle + the two key bands (RectLayout) = what the
// LCD shows. PNGs (no Python needed): <outdir>/cores3_<theme>_<scene>.png and a contact sheet of the main scenes.
static void savePng(const SoftGfx& g, const std::string& name) {
  std::vector<uint8_t> rgb;
  g.toRGB(rgb, false);
  std::string p = outdir + "/" + name + ".png";
  if (!writePng(p.c_str(), g.width(), g.height(), rgb)) { fprintf(stderr, "cannot write %s\n", p.c_str()); exit(1); }
}

static void cores3Frame(SoftGfx& lcd, UiModel& m, uint8_t held) {
  SoftGfx face(240, 240);
  ScaledGfx sg(face);
  face.fillScreen(0);
  renderUi(sg, m);
  lcd.fillScreen(0);
  for (int y = 0; y < 240; ++y)
    for (int x = 0; x < 240; ++x) lcd.drawPixel(rect::kFaceX + x, y, face.pixels()[y * 240 + x]);
  rect::BandRenderer br;
  br.draw(lcd, m, held);
}

static void cores3() {
  SoftGfx lcd(320, 240);
  UiModel m;
  char name[96];
  for (int th = 0; th < (int)Theme::COUNT; ++th)
    for (int sc = 0; sc < SC_COUNT; ++sc) {
      fillModel(m, (Theme)th, Motion::SMOOTH, (Scene)sc, 12140 + sc * 977);
      cores3Frame(lcd, m, 0);
      snprintf(name, sizeof name, "cores3_%s_%s", kThemeNames[th], kSceneNames[sc]);
      savePng(lcd, name);
    }
  // held keys / edge cells (A held + 9 o'clock held)
  fillModel(m, Theme::NEON, Motion::SMOOTH, SC_KAOS, 12140);
  cores3Frame(lcd, m, 16 | 8);
  savePng(lcd, "cores3_held_a_9h");
  // contact sheets: main scenes (rows) x 5 themes (columns), themes 0..4 and 5..9
  static const Scene main[] = {SC_KAOS, SC_PADS, SC_PIANO, SC_GUITAR, SC_GRID, SC_SAMPLE, SC_MENU};
  const int nS = (int)(sizeof main / sizeof main[0]);
  for (int page = 0; page < 2; ++page) {
    SoftGfx sh(320 * 5, 240 * nS);
    for (int r = 0; r < nS; ++r)
      for (int c = 0; c < 5; ++c) {
        fillModel(m, (Theme)(page * 5 + c), Motion::SMOOTH, main[r], 12140 + main[r] * 977);
        cores3Frame(lcd, m, 0);
        for (int y = 0; y < 240; ++y)
          for (int x = 0; x < 320; ++x) sh.drawPixel(c * 320 + x, r * 240 + y, lcd.pixels()[y * 320 + x]);
      }
    snprintf(name, sizeof name, "cores3_sheet_%d", page + 1);
    savePng(sh, name);
  }
}

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: ui_preview <outdir> [stills|anim|stats|sheet|all]\n"); return 2; }
  outdir = argv[1];
  std::string what = argc > 2 ? argv[2] : "all";
  if (what == "stills" || what == "all") stills();
  if (what == "anim" || what == "all") anim();
  if (what == "sheet" || what == "all") { sheet(); hitmaps(); }
  if (what == "stats" || what == "all") stats();
  if (what == "cores3") cores3();
  return 0;
}
