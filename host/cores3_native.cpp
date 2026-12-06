// M5Stack CoreS3 native UI (320x240, touch only) on the host: the REAL App + Engine built with CW_UI_CORES3 and the ui/s3 renderer.
//
//   cores3_native                 ctest `cores3_native`: hit-tests, one-finger operation of every feature, drawing, retained mode
//   cores3_native preview <dir>   PNGs of every mode / main state (320x240) + contact sheets
//
// Purpose of the tests (what breaks on the device if they fail):
//  * layout   - a finger target under 40 px (5 mm), a button that does not answer where it is drawn, a gap in the screen
//  * operate  - a feature of the watch (keys + bezel) that cannot be reached with one finger on the CoreS3
//  * draw     - a screen that draws nothing / draws the same in two states that must look different
//  * retained - TileGfx at 320x240 must give exactly the pixels of a full redraw, and only a small part may change per frame
//               (the SPI panel takes about 30 ms for a full screen)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "Png.h"
#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "gfx/TileGfx.h"
#include "ui/Ui.h"
#include "ui/s3/S3Layout.h"
#include "ui/s3/S3Ui.h"

#ifndef CW_UI_CORES3
#error "cores3_native must be built against chaoscore_s3 (CW_UI_CORES3)"
#endif

using namespace cw;
using namespace cw::s3;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

// ------------------------------------------------------------------------------------------------ fake hardware
struct Plat : Platform {
  App* app = nullptr;
  bool rec = false;
  float recT = 0, recMax = 6;
  int begins = 0, ends = 0, saves = 0, blobSaves = 0;
  std::vector<int16_t> buf;
  std::vector<uint8_t> settings, grid;
  bool launcher = false, wentBack = false;
  void beginMicRecording(float maxSeconds) override { rec = true; recT = 0; recMax = maxSeconds; buf.clear(); ++begins; }
  void endMicRecording() override { ++ends; if (rec) finish(); }
  void vibrate(int, uint8_t) override {}
  void saveSettings(const void* d, int n) override { settings.assign((const uint8_t*)d, (const uint8_t*)d + n); ++saves; }
  int loadSettings(void* d, int n) override {
    if (settings.empty() || (int)settings.size() > n) return 0;
    memcpy(d, settings.data(), settings.size());
    return (int)settings.size();
  }
  void saveBlob(const char*, const void* d, int n) override { grid.assign((const uint8_t*)d, (const uint8_t*)d + n); ++blobSaves; }
  int loadBlob(const char*, void* d, int n) override {
    if (grid.empty() || (int)grid.size() > n) return 0;
    memcpy(d, grid.data(), grid.size());
    return (int)grid.size();
  }
  bool canReturnToLauncher() const override { return launcher; }
  void returnToLauncher() override { wentBack = true; }
  void step(float dt) {  // a voice-like tone with beats into the "mic" (24 kHz)
    if (!rec) return;
    const int sr = 24000;
    int n = (int)(dt * sr);
    float lvl = 0;
    for (int i = 0; i < n; ++i) {
      float t = (float)buf.size() / sr;
      float s = 0.5f * sinf(6.2832f * 196.f * t) * (0.5f + 0.5f * sinf(6.2832f * 3.f * t)) + 0.3f * sinf(6.2832f * 60.f * t) * expf(-fmodf(t, 0.5f) * 9.f);
      buf.push_back((int16_t)(s * 26000.f));
      lvl = fmaxf(lvl, fabsf(s));
    }
    recT += dt;
    app->onRecProgress(fminf(1.f, lvl), fminf(1.f, recT / recMax));
    if (recT >= recMax) finish();
  }
  void finish() { rec = false; app->onSampleRecorded(buf.data(), (int)buf.size(), 24000); }
};

struct Sim {
  Engine e;
  App app;
  Plat plat;
  uint32_t ms = 1;
  double carry = 0;
  static constexpr int kFrameMs = 33;
  void init() { e.init(); plat.app = &app; app.init(&e, &plat); }
  // one UI frame: touches -> update -> the audio of the frame
  void frame(const App::TouchPt* pts, int n) {
    plat.step(kFrameMs / 1000.f);
    app.onTouches(pts, n);
    app.update(ms);
    carry += kSampleRate * kFrameMs / 1000.0;
    static int16_t buf[kBlock];
    while (carry >= kBlock) { e.render(buf, kBlock); carry -= kBlock; }
    ms += kFrameMs;
  }
  void idle(int frames = 1) { for (int i = 0; i < frames; ++i) frame(nullptr, 0); }
  void hold(int x, int y, int frames = 1, int id = 1) { App::TouchPt p{id, x, y}; for (int i = 0; i < frames; ++i) frame(&p, 1); }
  void tap(int x, int y, int frames = 2) { hold(x, y, frames); idle(1); }
  void tapBtn(Btn b) {
    Rect r;
    if (!buttonRect(screenOf(app.model()), b, r)) { printf("no button %d on screen %d\n", (int)b, (int)screenOf(app.model())); ++g_fail; return; }
    tap(r.x + r.w / 2, r.y + r.h / 2);
  }
  void mode(Mode md) {
    if (screenOf(app.model()) != SCR_HOME) tapBtn(B_HOME);
    tapBtn((Btn)(B_MODE0 + (int)md));
  }
  const UiModel& m() const { return app.model(); }
};

static long diffPx(const SoftGfx& a, const SoftGfx& b, int x0 = 0, int y0 = 0, int x1 = kW - 1, int y1 = kH - 1) {
  long n = 0;
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) n += a.pixels()[y * kW + x] != b.pixels()[y * kW + x];
  return n;
}
static int colors(const SoftGfx& g) {
  std::vector<bool> seen(65536, false);
  int n = 0;
  for (int i = 0; i < kW * kH; ++i)
    if (!seen[g.pixels()[i]]) { seen[g.pixels()[i]] = true; ++n; }
  return n;
}

// ------------------------------------------------------------------------------------------------ layout
static void testLayout() {
  // every button of every screen: at least 40 x 40, answers at its centre and in its corners, no two overlap
  static const Screen scr[] = {SCR_PLAY, SCR_HOME, SCR_MENU, SCR_HELP, SCR_REC};
  for (Screen s : scr) {
    int count = 0;
    for (int b = 1; b < B_COUNT; ++b) {
      Rect r;
      if (!buttonRect(s, (Btn)b, r)) continue;
      ++count;
      CHECK(r.w >= 40 && r.h >= 40);
      CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= kW && r.y + r.h <= kH);
      CHECK(buttonAt(s, r.x + r.w / 2, r.y + r.h / 2) == b);
      CHECK(buttonAt(s, r.x, r.y) == b && buttonAt(s, r.x + r.w - 1, r.y + r.h - 1) == b);
    }
    CHECK(count > 0);
  }
  // play screen: every pixel is a button or the play surface, never both
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      bool btn = buttonAt(SCR_PLAY, x, y) != B_NONE, play = inXYArea(x, y);
      if (btn == play) { CHECK(btn != play); return; }
    }
  CHECK(buttonAt(SCR_PLAY, -1, 5) == B_NONE && buttonAt(SCR_PLAY, 5, 240) == B_NONE);
  CHECK(buttonAt(SCR_REC, 7, 7) == B_RECSTOP && buttonAt(SCR_REC, 300, 200) == B_RECSTOP);
  CHECK(ringButtonAt(0, 100) == -1);  // the rail never goes through the bezel path of the App
  CHECK(menuCellDir(10) == -1 && menuCellDir(70) == 1 && menuCellDir(165) == -1 && menuCellDir(300) == 1);
  CHECK(kMenuDecW >= 40 && 160 - kMenuDecW >= 40);
  CHECK(menuPages(0) == 1 && menuPages(8) == 1 && menuPages(9) == 2 && menuPages(17) == 3);

  // XY value: the corners of the play surface are 0 / 1, outside is clamped
  float tx, ty;
  normTouch(kPlayX, kPlayY, tx, ty); CHECK(tx == 0 && ty == 0);
  normTouch(kW - 1, kH - 1, tx, ty); CHECK(tx == 1 && ty == 1);
  normTouch(0, 0, tx, ty); CHECK(tx == 0 && ty == 0);
  normTouch(182, 140, tx, ty); CHECK(fabsf(tx - 0.5f) < 0.01f && fabsf(ty - 0.5f) < 0.01f);
  CHECK(playPx(0) == kPlayX && playPx(1) == kW - 1 && playPy(0) == kPlayY && playPy(1) == kH - 1);

  // PADS: 16 pads of >= 40 px tile the surface under the step strip; pad 0 bottom-left, 15 top-right
  bool seen[16] = {};
  for (int p = 0; p < 16; ++p) {
    Rect r = padRect(p);
    CHECK(r.w >= 40 && r.h >= 40);
    CHECK(padAt(r.x + r.w / 2, r.y + r.h / 2) == p && padAt(r.x, r.y) == p && padAt(r.x + r.w - 1, r.y + r.h - 1) == p);
    seen[p] = true;
  }
  for (int y = kPlayY + kStepH; y < kH; ++y)
    for (int x = kPlayX; x < kW; ++x) { int p = padAt(x, y); if (p < 0 || p > 15) { CHECK(p >= 0 && p <= 15); return; } }
  CHECK(padAt(100, kPlayY + 5) == -1 && padAt(10, 100) == -1);
  CHECK(padRect(0).x == kPlayX && padRect(0).y > padRect(12).y && padRect(15).x > padRect(12).x);

  // PIANO: every key of every size exists exactly where it is drawn; white keys >= 40 px (FULL: 39), all of the surface plays
  for (int size = 0; size < kPianoSizes; ++size) {
    int keys = 0;
    for (int semi = 0; semi < 24; ++semi) {
      if (!pianoKeyExists(semi, size)) continue;
      ++keys;
      int x, y, w, h;
      pianoKeyRect(semi, x, y, w, h, size);
      CHECK(w > 0 && h > 0);
      if (pianoIsBlack(semi)) CHECK(pianoKeyAt(x + w / 2, y + h / 2, size) == semi);
      else {
        CHECK(pianoKeyAt(x + w / 2, y + h - 8, size) == semi);  // the free lower part of a white key
        CHECK(w >= (size == kPianoFull ? 39 : 40) && h >= 40);
      }
    }
    CHECK(keys == (size == kPianoFull ? 24 : (size == kPianoBig ? 16 : 12)));  // as on the watch
    for (int y = kPlayY; y < kH; y += 3)
      for (int x = kPlayX; x < kW; x += 3) { int k = pianoKeyAt(x, y, size); if (!pianoKeyExists(k, size)) { CHECK(pianoKeyExists(k, size)); return; } }
  }
  CHECK(pianoKeyAt(60, 230, kPianoBig) == 0);     // bottom-left = the lowest C
  CHECK(pianoKeyAt(60, 130, kPianoBig) == 9);     // upper row starts where the lower one ended
  CHECK(pianoKeyAt(10, 100, kPianoBig) == -1);

  // GUITAR: 8 chord caps >= 40 px on the left, 6 strings on the right, the dead-mute strip next to the chords
  for (int i = 0; i < 8; ++i) {
    Rect r = guitarChipRect(i);
    CHECK(r.w >= 40 && r.h >= 40 && r.x + r.w <= kGtrSplitX);
    CHECK(guitarChordAt(r.x + r.w / 2, r.y + r.h / 2) == i);
  }
  CHECK(guitarChordAt(200, 300) == 7 && guitarChordAt(20, 0) == 0);  // a drifting finger is clamped
  for (int s = 0; s < 6; ++s) {
    CHECK(guitarStringAt(230, (int)guitarStringY(s)) == s && guitarStringAt(230, (int)guitarStringY(s) + 12) == s);
    CHECK(guitarStringY(s) > kPlayY && guitarStringY(s) < kH);
  }
  CHECK(guitarStringAt(100, 100) == -1);
  CHECK(guitarMuteZone(kGtrSplitX + 5, 0) && !guitarMuteZone(250, 0) && kMuteX1 - kGtrSplitX >= 30);

  // GRID: 4 scene buttons + 5 x 4 cells, all >= 40 px, tiling the surface
  for (int s = 0; s < 4; ++s) {
    Rect r = gridSceneRect(s);
    CHECK(r.w >= 40 && r.h >= 40 && gridSceneAt(r.x + r.w / 2, r.y + r.h / 2) == s);
    for (int t = 0; t < 5; ++t) {
      Rect c = gridCellRect(t, s);
      int tt = -1, ss = -1;
      CHECK(c.w >= 40 && c.h >= 40 && c.x + c.w <= kW && c.y + c.h <= kH);
      CHECK(gridCellAt(c.x + c.w / 2, c.y + c.h / 2, tt, ss) && tt == t && ss == s);
      CHECK(gridSceneAt(c.x + 2, c.y + 2) == -1);
    }
  }
  int t0, s0;
  CHECK(!gridCellAt(60, 100, t0, s0) && !gridCellAt(10, 100, t0, s0));
}

// ------------------------------------------------------------------------------------------------ operation
static void testOperate() {
  Sim s;
  s.init();
  s.idle(3);
  CHECK(s.m().mode == Mode::KAOS && screenOf(s.m()) == SCR_PLAY);
  CHECK((int)s.m().theme == 0);

  // KAOS: the play surface is the XY pad (note sounds, value 0..1 across the SURFACE), lift = silence
  auto noteWhile = [&](int x, int y) { int nt = -1; for (int i = 0; i < 12; ++i) { s.hold(x, y, 1); if (s.m().note > nt) nt = s.m().note; } return nt; };  // (the arp gates the note)
  int lowNote = noteWhile(kPlayX + 3, kH - 3);
  CHECK(s.m().touchDown && s.m().tx < 0.02f && s.m().ty > 0.98f && lowNote >= 0);
  int highNote = noteWhile(kW - 3, kPlayY + 3);
  CHECK(s.m().tx > 0.98f && s.m().ty < 0.02f && highNote > lowNote);
  CHECK(s.m().touchDownMs != 0);
  s.idle(3);
  CHECK(!s.m().touchDown);

  // < > : previous / next sound, wraps both ways, held = repeats
  int prog = s.m().program, n = s.m().programCount;
  CHECK(n == Engine::numPrograms(0));
  s.tapBtn(B_NEXT); CHECK(s.m().program == (prog + 1) % n);
  s.tapBtn(B_PREV); CHECK(s.m().program == prog);
  s.tapBtn(B_PREV); CHECK(s.m().program == (prog + n - 1) % n);
  s.tapBtn(B_NAME); CHECK(s.m().program == prog);
  { Rect r; buttonRect(SCR_PLAY, B_NEXT, r); s.hold(r.x + 20, r.y + 20, 40); CHECK(s.m().s3Held == B_NEXT); s.idle(2); }
  CHECK(s.m().program != (prog + 1) % n && s.m().s3Held == 0);  // moved on more than one step while held

  // rail: LOOP / ARP / HOLD / CLEAR
  CHECK(!strcmp(s.m().ringLabel[1], "ARP"));
  bool arp = s.m().arpOn;
  s.tapBtn(B_SOFT1); CHECK(s.m().arpOn == !arp && s.m().ringActive[1] == !arp);
  s.tapBtn(B_SOFT1); CHECK(s.m().arpOn == arp);
  s.tapBtn(B_SOFT2); CHECK(s.m().holdOn); s.tapBtn(B_SOFT2); CHECK(!s.m().holdOn);
  s.tapBtn(B_SOFT0); s.hold(200, 120, 6); CHECK(s.m().loopRec || s.m().loopPlay);
  s.idle(2); s.tapBtn(B_SOFT3); s.idle(4);
  CHECK(!s.m().loopRec);

  // FX: a latch. While it is on, the surface drives the FX (no note), the buttons keep working; off again with a tap
  s.tapBtn(B_FX);
  CHECK(s.m().fxArmed);
  s.hold(250, 80, 4);
  CHECK(s.m().fxActive && s.m().fxX > 0.5f && s.m().fxY > 0.5f);
  s.idle(2); CHECK(!s.m().fxActive && s.m().fxArmed);
  s.tapBtn(B_SOFT1); CHECK(s.m().arpOn == !arp); s.tapBtn(B_SOFT1);
  s.tapBtn(B_FX); CHECK(!s.m().fxArmed);

  // HOME: all six modes, each with its own soft buttons; the power key opens / closes HOME too
  s.tapBtn(B_HOME);
  CHECK(screenOf(s.m()) == SCR_HOME);
  s.tapBtn(B_HOMECLOSE); CHECK(screenOf(s.m()) == SCR_PLAY);
  s.app.onKey(Key::PWR, true); s.app.onKey(Key::PWR, false); s.idle(1);
  CHECK(screenOf(s.m()) == SCR_HOME);
  s.app.onKey(Key::PWR, true); s.app.onKey(Key::PWR, false); s.idle(1);
  CHECK(screenOf(s.m()) == SCR_PLAY);
  static const char* first[6] = {"LOOP", "PLAY", "LOOP", "OCT+", "MUTE", "REC"};
  for (int md = 5; md >= 0; --md) {
    s.mode((Mode)md);
    CHECK((int)s.m().mode == md && screenOf(s.m()) == SCR_PLAY && !strcmp(s.m().ringLabel[0], first[md]));
    CHECK(s.m().programCount > 0 && s.m().program < s.m().programCount);
  }
  // a finger that lands on a HOME tile does not play a note on the surface that appears under it
  s.tapBtn(B_HOME);
  { Rect r; buttonRect(SCR_HOME, B_MODE0, r); s.hold(r.x + 60, r.y + 40, 5); }
  CHECK(screenOf(s.m()) == SCR_PLAY && !s.m().touchDown && s.m().note < 0);
  s.idle(2);

  // PADS: hit pads (selected + flash), kit < >, PLAY / REC / FILL
  s.mode(Mode::PADS);
  for (int p = 0; p < 16; ++p) {
    Rect r = padRect(p);
    s.hold(r.x + r.w / 2, r.y + r.h / 2, 2);
    CHECK(s.m().selectedPad == p && s.m().padFlash[p] > 0);
    s.idle(1);
  }
  int kit = s.m().kit;
  s.tapBtn(B_NEXT); CHECK(s.m().kit == (kit + 1) % Engine::numPrograms(1));
  s.tapBtn(B_PREV); CHECK(s.m().kit == kit);
  if (s.m().ringActive[0]) s.tapBtn(B_SOFT0);                            // (stopped)
  s.tapBtn(B_SOFT1); CHECK(s.m().ringActive[1] && s.m().ringActive[0]);  // REC starts the sequencer
  { Rect r = padRect(5); s.hold(r.x + 20, r.y + 20, 2); s.idle(20); }
  CHECK(s.m().seq[5] != 0);                                              // the hit was recorded
  s.tapBtn(B_SOFT1); s.tapBtn(B_SOFT2); s.idle(3); CHECK(s.m().seq[5] == 0);
  s.tapBtn(B_SOFT3); CHECK(s.m().ringActive[3]); s.tapBtn(B_SOFT3);
  s.tapBtn(B_SOFT0); CHECK(!s.m().ringActive[0]);

  // PIANO: keys sound, CHORD / SUS / octave, timbre < >
  s.mode(Mode::PIANO);
  {
    int x, y, w, h;
    pianoKeyRect(0, x, y, w, h, s.m().pianoSize);
    s.hold(x + w / 2, y + h - 10, 3);
    CHECK(s.m().note == s.m().pianoBase && s.m().keyLit[0] == 255);
    pianoKeyRect(1, x, y, w, h, s.m().pianoSize);
    s.hold(x + w / 2, y + 20, 3);  // slide to the black key
    CHECK(s.m().note == s.m().pianoBase + 1);
    s.idle(2);
    CHECK(s.m().note < 0);
    int base = s.m().pianoBase;
    s.tapBtn(B_SOFT0); CHECK(s.m().pianoBase == base + 12);
    s.tapBtn(B_SOFT3); CHECK(s.m().pianoBase == base);
    s.tapBtn(B_SOFT1); CHECK(!strcmp(s.m().chordModeName, "TRIAD"));
    pianoKeyRect(0, x, y, w, h, s.m().pianoSize);
    s.hold(x + w / 2, y + h - 10, 3);
    int litKeys = 0;
    for (int i = 0; i < kPianoKeys; ++i) litKeys += s.m().keyLit[i] == 255;
    CHECK(litKeys == 3);
    s.idle(2);
    s.tapBtn(B_SOFT1); s.tapBtn(B_SOFT1);
    s.tapBtn(B_SOFT2); CHECK(s.m().sustainOn); s.tapBtn(B_SOFT2);
    int tb = s.m().program;
    s.tapBtn(B_PREV); CHECK(s.m().program == (tb + 2) % 3); s.tapBtn(B_NEXT); CHECK(s.m().program == tb);
  }

  // GUITAR: pick a chord (both columns), strum, one finger; then two fingers at once
  s.mode(Mode::GUITAR);
  for (int i = 7; i >= 0; --i) {
    Rect r = guitarChipRect(i);
    s.tap(r.x + r.w / 2, r.y + r.h / 2);
    CHECK(s.m().chordSel == i);
  }
  for (int y = kPlayY + 5; y < kH - 5; y += 24) s.hold(240, y, 1);
  s.idle(1);
  { int lit = 0; for (int i = 0; i < 6; ++i) lit += s.m().stringLit[i] > 0; CHECK(lit >= 3); CHECK(s.m().strumDir == 1); }
  {
    Rect r = guitarChipRect(3);
    App::TouchPt two[2] = {{1, r.x + 20, r.y + 20}, {2, 240, (int)guitarStringY(4)}};
    s.frame(two, 2); s.frame(two, 2);
    CHECK(s.m().chordSel == 3 && s.m().stringLit[4] > 0);
    s.idle(2);
  }
  s.tapBtn(B_SOFT1); CHECK(s.m().palmMute); s.tapBtn(B_SOFT1);
  s.tapBtn(B_SOFT2); CHECK(s.m().capo == 1);
  s.tapBtn(B_NEXT); CHECK(!strcmp(s.m().toneName, "NYLON")); s.tapBtn(B_PREV); CHECK(!strcmp(s.m().toneName, "STEEL"));

  // GRID: a scene button launches the row at the next bar; a cell toggles; REC + empty cell records one bar of the pad
  s.mode(Mode::GRID);
  { Rect r = gridSceneRect(1); s.tap(r.x + r.w / 2, r.y + r.h / 2); }
  s.idle(70);
  CHECK(s.m().gridScene == 1);
  { int playing = 0; for (int t = 0; t < 5; ++t) playing += s.m().cellState[t][1] == 2; CHECK(playing >= 3); }
  {
    int t = 0;
    while (t < 5 && s.m().cellState[t][1] != 2) ++t;
    Rect r = gridCellRect(t, 1);
    s.tap(r.x + r.w / 2, r.y + r.h / 2);
    CHECK(s.m().cellState[t][1] == 4);  // queued to stop
  }
  s.tapBtn(B_SOFT1); s.idle(3);          // STOP
  CHECK(!s.m().ringActive[1]);
  {
    int et = -1, es = -1;
    for (int t = 0; t < 5 && et < 0; ++t)
      for (int sc = 0; sc < 4; ++sc)
        if (s.m().cellState[t][sc] == 0) { et = t; es = sc; break; }
    if (et < 0) {  // the PARTY grid is full: clear one first (CLEAR, then the cell)
      s.tapBtn(B_SOFT2); CHECK(s.m().gridClearArm);
      Rect r = gridCellRect(3, 3); s.tap(r.x + 20, r.y + 20); s.idle(3);
      et = 3; es = 3;
    }
    CHECK(s.m().cellState[et][es] == 0);
    s.tapBtn(B_SOFT0); CHECK(s.m().gridRecArm);
    Rect r = gridCellRect(et, es);
    s.tap(r.x + 20, r.y + 20);
    s.idle(2);
    CHECK(s.m().gridRecPhase != 0 && !strcmp(s.m().ringLabel[0], "CANCEL"));
    for (int i = 0; i < 140 && s.m().gridRecPhase != 0; ++i) s.hold(120 + i, 100 + (i % 40), 1);  // draw on the pad
    s.idle(12);
    CHECK(s.m().gridRecPhase == 0 && s.m().cellKind[et][es] == 2);
    CHECK(s.plat.blobSaves > 0);  // the recorded clip was saved
  }
  s.tapBtn(B_SOFT3); CHECK(s.m().gridAuto); s.tapBtn(B_SOFT3);

  // REC: one tap starts sampling, a tap anywhere stops it; the sample is there and SAMPLE mode plays it
  s.mode(Mode::KAOS);
  s.tapBtn(B_REC);
  CHECK(screenOf(s.m()) == SCR_REC && s.plat.begins == 1);
  s.idle(30);
  CHECK(s.m().recProgress > 0.1f);
  s.tap(160, 120);
  CHECK(s.plat.ends == 1 && screenOf(s.m()) == SCR_PLAY && s.m().hasSample && s.m().mode == Mode::SAMPLE);
  CHECK(s.m().sampleSeconds > 0.7f && s.m().sampleSeconds < 1.6f);
  CHECK(noteWhile(200, 150) >= 0); s.idle(2);
  // ... the power key stops a recording as well, and it ends by itself after 6 s
  s.tapBtn(B_REC); s.idle(5);
  s.app.onKey(Key::PWR, true); s.app.onKey(Key::PWR, false); s.idle(2);
  CHECK(s.plat.ends == 2 && screenOf(s.m()) == SCR_PLAY);
  s.tapBtn(B_REC); s.idle(200);
  CHECK(screenOf(s.m()) == SCR_PLAY && s.m().sampleSeconds > 5.5f);

  // SETUP: pages, value down / up, hold = repeat, destructive rows need two taps and never repeat, DONE saves
  s.tapBtn(B_HOME); s.tapBtn(B_SETUP);
  CHECK(screenOf(s.m()) == SCR_MENU && s.m().s3Page == 0 && s.m().menuCount >= 16);
  auto find = [&](const char* label) {
    for (int i = 0; i < s.m().menuCount; ++i)
      if (!strcmp(s.m().menu[i].label, label)) return i;
    return -1;
  };
  CHECK(find("MOTION") < 0 && find("TAP SND") < 0 && find("PIANO") < 0 && find("GUITAR") < 0 && find("GRID") < 0 && find("LAUNCHER") < 0);
  auto cell = [&](const char* label, int dir, int frames = 2) {
    int row = find(label);
    if (row < 0) { printf("no row %s\n", label); ++g_fail; return; }
    int guard = 0;
    while ((int)s.m().s3Page != row / kMenuPerPage && guard++ < 8) s.tapBtn(B_PGNEXT);
    Rect r;
    buttonRect(SCR_MENU, (Btn)(B_CELL0 + row % kMenuPerPage), r);
    s.hold(dir < 0 ? r.x + 20 : r.x + r.w - 20, r.y + r.h / 2, frames);
    s.idle(1);
  };
  auto val = [&](const char* label) { int row = find(label); return std::string(row >= 0 ? s.m().menu[row].value : "?"); };
  CHECK(val("BPM") == "124");
  cell("BPM", 1); CHECK(val("BPM") == "125" && s.m().bpm == 125);
  cell("BPM", -1); CHECK(val("BPM") == "120");
  cell("BPM", -1); CHECK(val("BPM") == "115");
  cell("BPM", 1, 40); CHECK(atoi(val("BPM").c_str()) >= 140);       // held: keeps stepping
  cell("KEY", 1); CHECK(val("KEY") == "D#"); cell("KEY", -1); cell("KEY", -1); CHECK(val("KEY") == "C#");
  cell("VOLUME", -1); CHECK(val("VOLUME") == "7"); cell("VOLUME", 1); CHECK(val("VOLUME") == "8");
  cell("OCTAVE", -1); CHECK(val("OCTAVE") == "1"); cell("OCTAVE", -1); CHECK(val("OCTAVE") == "4"); cell("OCTAVE", 1); cell("OCTAVE", 1); CHECK(val("OCTAVE") == "2");
  cell("THEME", 1); CHECK(val("THEME") == "DAY" && (int)s.m().theme == 1);
  cell("THEME", 1); CHECK(val("THEME") == "NIGHT");
  cell("PIANO SZ", 1); CHECK(val("PIANO SZ") == "FULL"); cell("PIANO SZ", -1); CHECK(val("PIANO SZ") == "BIG");
  cell("SMP SET", -1); CHECK(val("SMP SET") != "PARTY"); cell("SMP SET", 1); CHECK(val("SMP SET") == "PARTY");
  cell("TILT", 1); CHECK(val("TILT") == "ON"); cell("TILT", 1);
  CHECK(s.m().s3Page == find("TILT") / kMenuPerPage);
  cell("DEL LOOP", 1, 60);                                          // a long press arms it, nothing more
  CHECK(val("DEL LOOP") == "SURE?");
  s.idle(100); CHECK(val("DEL LOOP") == "TAP");                    // ... and the question times out
  cell("DEL SMPL", 1); CHECK(val("DEL SMPL") == "SURE?"); cell("DEL SMPL", 1);
  CHECK(val("DEL SMPL") == "TAP" && s.m().sampleSeconds < 4.5f);   // the recording is gone, the built-in sample is back
  int pages = menuPages(s.m().menuCount), pg = s.m().s3Page;
  s.tapBtn(B_PGPREV); CHECK((int)s.m().s3Page == (pg + pages - 1) % pages);
  for (int i = 0; i < pages; ++i) s.tapBtn(B_PGNEXT);
  CHECK((int)s.m().s3Page == (pg + pages - 1) % pages);
  int saves = s.plat.saves;
  s.tapBtn(B_CLOSE);
  CHECK(screenOf(s.m()) == SCR_PLAY && s.plat.saves == saves + 1);
  // ... what was saved comes back in a new App (same blob format as the watch)
  {
    Sim s2;
    s2.plat.settings = s.plat.settings;
    s2.plat.grid = s.plat.grid;
    s2.init(); s2.idle(2);
    CHECK(s2.m().bpm == s.m().bpm && !strcmp(s2.m().keyName, "C#") && (int)s2.m().theme == 0);
    CHECK(s2.m().mode == Mode::KAOS);
  }
  // PRESET: PARTY <-> EMPTY with a second tap
  s.tapBtn(B_HOME); s.tapBtn(B_SETUP);
  cell("PRESET", 1); CHECK(val("PRESET") == "->EMPTY"); cell("PRESET", 1); CHECK(val("PRESET") == "EMPTY" && s.m().bpm == 120);
  cell("RESET", 1); cell("RESET", 1); CHECK(val("PRESET") == "PARTY" && s.m().bpm == 124);
  // HELP from SETUP (first row) and from HOME: pages both ways, DONE leaves
  cell("HELP", 1);
  CHECK(screenOf(s.m()) == SCR_HELP && s.m().helpPages == 7 && s.m().helpLineCount >= 6);
  int hp = s.m().helpPage;
  s.tapBtn(B_PGNEXT); CHECK(s.m().helpPage == (hp + 1) % 7);
  s.tapBtn(B_PGPREV); s.tapBtn(B_PGPREV); CHECK(s.m().helpPage == (hp + 6) % 7);
  s.tapBtn(B_CLOSE); CHECK(screenOf(s.m()) == SCR_PLAY);
  s.mode(Mode::GUITAR);
  s.tapBtn(B_HOME); s.tapBtn(B_HELP);
  CHECK(screenOf(s.m()) == SCR_HELP && !strcmp(s.m().helpTitle, "GUITAR"));
  for (int pgi = 0; pgi < 7; ++pgi) {  // every help line fits the screen at the size it is drawn (2 x 6 px per letter)
    for (int i = 0; i < s.m().helpLineCount; ++i) CHECK(strlen(s.m().helpLine[i]) <= 25);
    s.tapBtn(B_PGNEXT);
  }
  s.app.onKey(Key::PWR, true); s.app.onKey(Key::PWR, false); s.idle(1);
  CHECK(screenOf(s.m()) == SCR_PLAY);

  // LAUNCHER row only when the platform has a way back; two taps run it
  {
    Sim s3;
    s3.plat.launcher = true;
    s3.init(); s3.idle(2);
    s3.tapBtn(B_HOME); s3.tapBtn(B_SETUP);
    int row = -1;
    for (int i = 0; i < s3.m().menuCount; ++i)
      if (!strcmp(s3.m().menu[i].label, "LAUNCHER")) row = i;
    CHECK(row >= 0);
    while ((int)s3.m().s3Page != row / kMenuPerPage) s3.tapBtn(B_PGNEXT);
    s3.tapBtn((Btn)(B_CELL0 + row % kMenuPerPage)); CHECK(!s3.plat.wentBack);
    s3.tapBtn((Btn)(B_CELL0 + row % kMenuPerPage)); CHECK(s3.plat.wentBack);
  }
}

// ------------------------------------------------------------------------------------------------ scenes (previews + drawing tests)
struct Scene { const char* name; bool day; };
static const char* const kScenes[] = {"kaos", "kaos_idle", "kaos_fx", "toast", "pads", "sample", "piano", "piano_chord_full", "piano_huge", "guitar",
                                      "grid", "grid_rec", "home", "setup1", "setup2", "setup_sure", "help", "rec"};
constexpr int kNumScenes = sizeof(kScenes) / sizeof(kScenes[0]);

static void setTheme(Sim& s, int theme) {
  if ((int)s.m().theme == theme) return;
  s.tapBtn(B_HOME); s.tapBtn(B_SETUP);
  for (int i = 0; i < s.m().menuCount; ++i)
    if (!strcmp(s.m().menu[i].label, "THEME")) {
      while ((int)s.m().s3Page != i / kMenuPerPage) s.tapBtn(B_PGNEXT);
      s.tapBtn((Btn)(B_CELL0 + i % kMenuPerPage));
    }
  s.tapBtn(B_CLOSE);
}
static void setRow(Sim& s, const char* label, const char* want) {
  for (int i = 0; i < s.m().menuCount; ++i)
    if (!strcmp(s.m().menu[i].label, label)) {
      while ((int)s.m().s3Page != i / kMenuPerPage) s.tapBtn(B_PGNEXT);
      for (int k = 0; k < 40 && strcmp(s.m().menu[i].value, want); ++k) s.tapBtn((Btn)(B_CELL0 + i % kMenuPerPage));
    }
}

// Bring a fresh App into the scene with real touches and draw it. Returns the model that was drawn.
static UiModel playScene(int sc, int theme, SoftGfx& g) {
  Sim s;
  s.init();
  s.idle(2);
  setTheme(s, theme);
  std::string n = kScenes[sc];
  App::TouchPt hold{9, 0, 0};
  bool holding = false;
  if (n == "kaos" || n == "kaos_fx" || n == "toast") {
    s.tapBtn(B_SOFT0);                                         // LOOP: record a little gesture
    for (int i = 0; i < 50; ++i) s.hold(110 + i * 3, 150 - (int)(40 * sinf(i * 0.2f)), 1);
    s.idle(4);
    s.tapBtn(B_SOFT0);
    s.idle(20);
    if (n == "kaos_fx") s.tapBtn(B_FX);
    if (n == "toast") { s.idle(30); s.tapBtn(B_NEXT); s.idle(4); }
    else {
      for (int i = 0; i < 26; ++i) s.hold(120 + i * 5, 190 - i * 3 + (int)(22 * sinf(i * 0.45f)), 1);
      hold.x = 250; hold.y = 112; holding = true;
    }
  } else if (n == "kaos_idle") {
    s.idle(40);
  } else if (n == "pads") {
    s.mode(Mode::PADS);
    if (!s.m().ringActive[0]) s.tapBtn(B_SOFT0);  // PLAY the PARTY demo pattern (App.cpp keeps the sequencer flags in file statics: a new App inherits them)
    s.idle(46);
    Rect r = padRect(9);
    hold.x = r.x + r.w / 2; hold.y = r.y + r.h / 2; holding = true;
  } else if (n == "sample") {
    s.mode(Mode::SAMPLE);
    for (int i = 0; i < 20; ++i) s.hold(100 + i * 6, 170 - i * 2, 1);
    hold.x = 220; hold.y = 130; holding = true;
  } else if (n == "piano" || n == "piano_chord_full" || n == "piano_huge") {
    if (n != "piano") { s.tapBtn(B_HOME); s.tapBtn(B_SETUP); setRow(s, "PIANO SZ", n == "piano_huge" ? "HUGE" : "FULL"); s.tapBtn(B_CLOSE); }
    s.mode(Mode::PIANO);
    if (n == "piano_chord_full") { s.tapBtn(B_SOFT1); s.tapBtn(B_SOFT2); s.idle(30); }
    int x, y, w, h;
    pianoKeyRect(n == "piano" ? 7 : 2, x, y, w, h, s.m().pianoSize);
    s.hold(x + w / 2, y + h - 12, 6);
    s.idle(4);
    pianoKeyRect(n == "piano" ? 10 : 4, x, y, w, h, s.m().pianoSize);
    hold.x = x + w / 2; hold.y = y + h - 20; holding = true;
  } else if (n == "guitar") {
    s.mode(Mode::GUITAR);
    Rect r = guitarChipRect(3);
    s.tap(r.x + 20, r.y + 20);
    s.tapBtn(B_SOFT2); s.tapBtn(B_SOFT2);  // capo 2
    s.idle(30);
    for (int y = kPlayY + 6; y < 190; y += 14) s.hold(232, y, 1);
    hold.x = 232; hold.y = 190; holding = true;
  } else if (n == "grid" || n == "grid_rec") {
    s.mode(Mode::GRID);
    Rect r = gridSceneRect(1);
    s.tap(r.x + 20, r.y + 20);
    s.idle(75);
    if (n == "grid") {
      Rect c0 = gridCellRect(2, 2);
      s.tap(c0.x + 20, c0.y + 20);   // queue one from another row
      s.idle(9);
    } else {
      s.tapBtn(B_SOFT2); Rect c0 = gridCellRect(3, 3); s.tap(c0.x + 20, c0.y + 20); s.idle(3);
      s.tapBtn(B_SOFT0); s.tap(c0.x + 20, c0.y + 20);
      for (int i = 0; i < 90 && s.m().gridRecPhase != 2; ++i) s.idle(1);
      for (int i = 0; i < 22; ++i) s.hold(100 + i * 7, 180 - i * 4, 1);
      hold.x = 254; hold.y = 96; holding = true;
    }
  } else if (n == "home") {
    s.mode(Mode::GUITAR);
    s.tapBtn(B_HOME);
    s.idle(31);
  } else if (n == "setup1" || n == "setup2" || n == "setup_sure") {
    s.tapBtn(B_HOME); s.tapBtn(B_SETUP);
    if (n != "setup1") s.tapBtn(B_PGNEXT);
    if (n == "setup_sure") setRow(s, "DEL LOOP", "SURE?");
    s.idle(12);
  } else if (n == "help") {
    s.tapBtn(B_HOME); s.tapBtn(B_HELP);
    s.idle(10);
  } else if (n == "rec") {
    s.tapBtn(B_REC);
    s.idle(70);
  }
  if (holding) s.frame(&hold, 1);
  if (n != "toast" && s.m().toast && s.m().toast[0]) {  // (a toast is its own scene: let it pass)
    for (int i = 0; i < 30; ++i) s.frame(holding ? &hold : nullptr, holding ? 1 : 0);
  }
  UiModel m = s.m();
  g.fillScreen(0);
  s3::render(g, m);
  return m;
}

static void savePng(const SoftGfx& g, const std::string& path) {
  std::vector<uint8_t> rgb;
  g.toRGB(rgb, false);
  if (!writePng(path.c_str(), g.width(), g.height(), rgb)) { fprintf(stderr, "cannot write %s\n", path.c_str()); exit(1); }
}
static void blit(SoftGfx& dst, const SoftGfx& src, int dx, int dy, int scale) {
  for (int y = 0; y < src.height(); ++y)
    for (int x = 0; x < src.width(); ++x) dst.fillRect(dx + x * scale, dy + y * scale, scale, scale, src.pixels()[y * src.width() + x]);
}

static void previews(const std::string& dir) {
  SoftGfx g(kW, kH);
  const int cols = 4, rows = (kNumScenes + cols - 1) / cols, gap = 8;
  for (int th = 0; th < kSkins; ++th) {
    SoftGfx sheet(cols * (kW + gap) + gap, rows * (kH + gap) + gap);
    sheet.fillScreen(rgb565(60, 60, 66));
    for (int sc = 0; sc < kNumScenes; ++sc) {
      playScene(sc, th, g);
      char name[96];
      snprintf(name, sizeof name, "%s/%s_%02d_%s.png", dir.c_str(), th ? "day" : "night", sc + 1, kScenes[sc]);
      savePng(g, name);
      blit(sheet, g, gap + (sc % cols) * (kW + gap), gap + (sc / cols) * (kH + gap), 1);
    }
    savePng(sheet, dir + (th ? "/sheet_day.png" : "/sheet_night.png"));
  }
  // one sheet with everything: NIGHT on top, DAY below
  {
    const int c2 = 6, r1 = (kNumScenes + c2 - 1) / c2;
    SoftGfx all(c2 * (kW + gap) + gap, 2 * r1 * (kH + gap) + gap);
    all.fillScreen(rgb565(60, 60, 66));
    for (int th = 0; th < kSkins; ++th)
      for (int sc = 0; sc < kNumScenes; ++sc) {
        playScene(sc, th, g);
        blit(all, g, gap + (sc % c2) * (kW + gap), gap + (th * r1 + sc / c2) * (kH + gap), 1);
      }
    savePng(all, dir + "/sheet.png");
  }
  // 2x close-ups for checking details (3 per image)
  for (int th = 0; th < kSkins; ++th)
    for (int k = 0; k * 3 < kNumScenes; ++k) {
      SoftGfx z(3 * (2 * kW + gap) + gap, 2 * kH + 2 * gap);
      z.fillScreen(rgb565(60, 60, 66));
      for (int i = 0; i < 3 && k * 3 + i < kNumScenes; ++i) {
        playScene(k * 3 + i, th, g);
        blit(z, g, gap + i * (2 * kW + gap), gap, 2);
      }
      char name[96];
      snprintf(name, sizeof name, "%s/zoom_%s_%d.png", dir.c_str(), th ? "day" : "night", k + 1);
      savePng(z, name);
    }
  printf("previews written to %s\n", dir.c_str());
}

// ------------------------------------------------------------------------------------------------ drawing
static void testDraw() {
  SoftGfx g(kW, kH), h(kW, kH);
  std::vector<SoftGfx> night;
  for (int sc = 0; sc < kNumScenes; ++sc) {
    UiModel m = playScene(sc, 0, g);
    // something is drawn everywhere: every 40 x 40 block of the screen has more than one colour or is not black
    CHECK(colors(g) >= 5);
    long black = 0;
    for (int i = 0; i < kW * kH; ++i) black += g.pixels()[i] == 0;
    CHECK(black < kW * kH / 50);  // the whole screen is painted (nothing left from the cleared buffer)
    // deterministic: the same model gives the same picture
    h.fillScreen(0); s3::render(h, m);
    CHECK(diffPx(g, h) == 0);
    // the DAY skin is a different picture of the same thing
    m.theme = (Theme)1;
    h.fillScreen(0); s3::render(h, m);
    CHECK(diffPx(g, h) > kW * kH / 12);
    night.push_back(g);
  }
  // the scenes differ from each other where they must
  auto idx = [&](const char* n) { for (int i = 0; i < kNumScenes; ++i) if (!strcmp(kScenes[i], n)) return i; return 0; };
  CHECK(diffPx(night[idx("kaos")], night[idx("kaos_idle")], kPlayX, kPlayY) > 300);       // cursor + trail
  CHECK(diffPx(night[idx("kaos")], night[idx("kaos_fx")], kPlayX, kPlayY) > 1500);        // FX frame
  CHECK(diffPx(night[idx("setup1")], night[idx("setup2")]) > 2000);
  CHECK(diffPx(night[idx("setup2")], night[idx("setup_sure")]) > 1000);                   // the armed row turns red
  CHECK(diffPx(night[idx("piano")], night[idx("piano_huge")], kPlayX, kPlayY) > 5000);

  // a pressed button looks pressed (the cap moves), and the press animation ends
  Sim s;
  s.init(); s.idle(3);
  g.fillScreen(0); s3::render(g, s.m());
  Rect r;
  for (Btn b : {B_HOME, B_PREV, B_NEXT, B_FX, B_REC, B_SOFT0, B_SOFT1, B_SOFT2, B_SOFT3}) {
    if (b == B_REC || b == B_HOME) continue;  // these change the screen
    buttonRect(SCR_PLAY, b, r);
    s.hold(r.x + r.w / 2, r.y + r.h / 2, 1);
    h.fillScreen(0); s3::render(h, s.m());
    CHECK(diffPx(g, h, r.x, r.y, r.x + r.w - 1, r.y + r.h - 1) > 60);
    s.idle(1);
    if (b == B_FX) s.tapBtn(B_FX);
    if (b >= B_SOFT0) s.tapBtn(b);  // toggle back
    if (b == B_NEXT) s.tapBtn(B_PREV);
    if (b == B_PREV) s.tapBtn(B_NEXT);
    s.idle(40);
  }
  // the face looks at the finger
  s.idle(40);
  s.hold(310, 45, 2);
  g.fillScreen(0); s3::render(g, s.m());
  s.hold(50, 235, 2);
  h.fillScreen(0); s3::render(h, s.m());
  CHECK(diffPx(g, h, 0, 0, 47, 39) > 10);
}

// ------------------------------------------------------------------------------------------------ retained mode at 320x240
static void testRetained() {
  const int kCmds = 4096;  // the device's command buffer (src/hal/DisplayHal.cpp)
  static std::vector<char> cmdMem(TileGfx::kCmdBytes * kCmds);
  long frames = 0, bad = 0, twoPass = 0;
  int maxCmds = 0;
  struct Acc { const char* name; double px = 0; long n = 0; long worst = 0; };
  Acc acc[] = {{"KAOS idle (loop running)"}, {"KAOS finger moving"}, {"PADS sequencer + hits"}, {"SAMPLE finger moving"}, {"PIANO playing"},
               {"GUITAR strumming"}, {"GRID scene playing"}, {"HOME"}, {"SETUP"}, {"HELP"}, {"recording"}};
  // Band configurations (every one must give exactly the pixels of a full redraw): 0 = no band buffer (rectangles drawn straight into
  // the target), 320 x 24 = the device's two internal-RAM bands (src/hal/DisplayHal.cpp CW_STRIP_ROWS), 3000 = an odd size (partial bands,
  // narrow rectangles get many lines; a rectangle narrower than 320 px is cut into bands of other heights).
  static const int kBandCfg[] = {0, kW * 24, 3000};
  long bandFrames[3] = {0, 0, 0};
  for (int cfg = 0; cfg < 3; ++cfg)
  for (int th = 0; th < kSkins; ++th) {
    Sim s;
    s.init();
    s.idle(2);
    setTheme(s, th);
    SoftGfx target(kW, kH), ref(kW, kH);
    target.setBandPixels(kBandCfg[cfg]);
    TileGfx tile(target, nullptr, kW, kH);
    CHECK(tile.tilesX() == 20 && tile.tilesY() == 15 && tile.tiles() == 300);
    tile.setCommandBuffer(cmdMem.data(), kCmds);
    int cur = -1;
    auto check = [&]() {
      UiModel m = s.m();
      ref.fillScreen(0); renderUi(ref, m);          // the firmware's entry point (CW_UI_CORES3 -> s3::render)
      tile.frame([&] { renderUi(tile, m); });
      ++frames;
      const auto& st = tile.stats();
      if (st.bands > 0) ++bandFrames[cfg];
      if (st.passes == 2) { ++twoPass; if (st.cmds > maxCmds) maxCmds = st.cmds; }
      if (diffPx(ref, target)) { ++bad; if (bad < 5) printf("MISMATCH band cfg %d frame %ld passes %d dirty %d screen %d mode %d\n", kBandCfg[cfg], frames, st.passes, st.dirtyTiles, (int)screenOf(m), (int)m.mode); }
      if (cur >= 0 && st.passes == 2) { acc[cur].px += st.pushPx; ++acc[cur].n; if ((long)st.pushPx > acc[cur].worst) acc[cur].worst = st.pushPx; }
    };
    auto idle = [&](int n) { for (int i = 0; i < n; ++i) { s.idle(1); check(); } };
    auto hold = [&](int x, int y, int n) { for (int i = 0; i < n; ++i) { s.hold(x, y, 1); check(); } };
    auto tapB = [&](Btn b) { Rect r; if (buttonRect(screenOf(s.m()), b, r)) { hold(r.x + r.w / 2, r.y + r.h / 2, 2); idle(1); } };
    auto mode = [&](Mode md) { cur = -1; if (screenOf(s.m()) != SCR_HOME) tapB(B_HOME); tapB((Btn)(B_MODE0 + (int)md)); idle(8); };

    cur = -1; idle(5);
    tapB(B_SOFT0);
    for (int i = 0; i < 40; ++i) hold(100 + i * 4, 140 + (int)(40 * sinf(i * 0.3f)), 1);
    idle(2); tapB(B_SOFT0); idle(8);
    cur = 0; idle(60);
    cur = 1; for (int i = 0; i < 60; ++i) hold(80 + i * 4, 140 + (int)(60 * sinf(i * 0.21f)), 1);
    cur = -1; idle(4); tapB(B_FX); for (int i = 0; i < 12; ++i) hold(100 + i * 8, 100 + i * 5, 1);
    idle(2); tapB(B_FX); tapB(B_NEXT); idle(30);
    mode(Mode::PADS); tapB(B_SOFT0); idle(6);
    cur = 2; for (int i = 0; i < 60; ++i) { if (i % 9 < 2) { Rect r = padRect((i * 7) % 16); hold(r.x + 20, r.y + 20, 1); } else idle(1); }
    mode(Mode::SAMPLE);
    cur = 3; for (int i = 0; i < 60; ++i) hold(80 + i * 4, 140 + (int)(60 * sinf(i * 0.21f)), 1);
    mode(Mode::PIANO);
    cur = 4;
    for (int i = 0; i < 60; ++i) {
      int x, y, w, hh;
      pianoKeyRect((i / 6) % 12, x, y, w, hh, s.m().pianoSize);
      if (w && i % 6 < 4) hold(x + w / 2, y + hh / 2, 1); else idle(1);
    }
    mode(Mode::GUITAR);
    cur = 5; for (int i = 0; i < 60; ++i) { int ph = i % 20; if (ph < 12) hold(230, kPlayY + 8 + ph * 16, 1); else idle(1); }
    mode(Mode::GRID);
    { Rect r = gridSceneRect(0); hold(r.x + 20, r.y + 20, 2); }
    idle(70);
    cur = 6; idle(60);
    cur = -1; tapB(B_HOME); idle(4);
    cur = 7; idle(40);
    cur = -1; tapB(B_SETUP); idle(4);
    cur = 8; idle(20); cur = -1; tapB(B_CELL5); tapB(B_PGNEXT); tapB(B_CELL2); cur = 8; idle(20);
    cur = -1; tapB(B_PGPREV); tapB(B_CELL0); idle(4);   // HELP row
    cur = 9; idle(20);
    cur = -1; tapB(B_PGNEXT); tapB(B_CLOSE); idle(6);
    mode(Mode::KAOS);
    tapB(B_REC); idle(4);
    cur = 10; idle(40);
    cur = -1; hold(160, 120, 2); idle(10);
  }
  printf("retained 320x240: %ld frames, %ld mismatching, %ld two-pass, most drawing calls in a frame %d (buffer %d)\n", frames, bad, twoPass, maxCmds, kCmds);
  printf("  frames drawn through bands: cfg 0 (no band buffer) %ld, cfg 320x24 %ld, cfg 3000 px %ld\n", bandFrames[0], bandFrames[1], bandFrames[2]);
  CHECK(bandFrames[0] == 0 && bandFrames[1] > frames / 6 && bandFrames[2] > frames / 6);  // the band path was really taken
  printf("  what is sent to the panel per frame (a full screen = 76800 px = about 30 ms of SPI):\n");
  for (const Acc& a : acc) {
    double avg = a.n ? a.px / a.n : 0;
    printf("  %-26s avg %6.0f px (%4.1f%%, ~%4.1f ms)   worst %6ld px (~%4.1f ms)\n", a.name, avg, avg * 100 / 76800, avg * 30.7 / 76800, a.worst, a.worst * 30.7 / 76800);
    CHECK(a.n > 10);
    CHECK(avg < 76800 * 0.45);  // on average under half a screen: SPI under ~14 ms, leaving room for the drawing itself
  }
  CHECK(bad == 0);
  CHECK(twoPass > frames * 3 / 4);
  CHECK(maxCmds > 0 && maxCmds < kCmds * 3 / 4);  // never near the buffer's end (an overflow = a full redraw + full push)
}

int main(int argc, char** argv) {
  if (argc >= 3 && !strcmp(argv[1], "preview")) { previews(argv[2]); return 0; }
  testLayout();
  testOperate();
  testDraw();
  testRetained();
  printf("cores3_native: %d checks, %d failed\n", g_checks, g_fail);
  printf(g_fail ? "cores3_native: FAILED\n" : "cores3_native: all passed\n");
  return g_fail ? 1 : 0;
}
