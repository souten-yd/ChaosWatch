// Feature checks of the 0.3 additions (ctest "features"): silent start, HELP pages, PIANO SZ, SMP SET and the V4
// settings blob (plus loading a V3 blob). Runs the real App + Engine.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

#include "app/App.h"
#include "engine/Engine.h"
#include "ui/Ui.h"
#include "SoftGfx.h"

using namespace cw;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

struct Plat : Platform {
  std::vector<uint8_t> saved;
  bool launcher = true, back = false;
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  void vibrate(int, uint8_t) override {}
  void saveSettings(const void* d, int n) override { saved.assign((const uint8_t*)d, (const uint8_t*)d + n); }
  int loadSettings(void* d, int n) override {
    if (saved.empty() || (int)saved.size() > n) return 0;
    memcpy(d, saved.data(), saved.size());
    return (int)saved.size();
  }
  std::map<std::string, std::vector<uint8_t>> blobs;
  void saveBlob(const char* k, const void* d, int n) override { blobs[k].assign((const uint8_t*)d, (const uint8_t*)d + n); }
  int loadBlob(const char* k, void* d, int n) override {
    auto it = blobs.find(k);
    if (it == blobs.end() || (int)it->second.size() > n) return 0;
    memcpy(d, it->second.data(), it->second.size());
    return (int)it->second.size();
  }
  bool canReturnToLauncher() const override { return launcher; }
  void returnToLauncher() override { back = true; }
};

struct Rig {
  Engine e;
  App app;
  Plat plat;
  std::vector<int16_t> audio;
  uint32_t ms = 1;
  double carry = 0;
  void init() { e.init(); app.init(&e, &plat); }
  void run(float s, bool touch = false, int x = 233, int y = 233) {
    int frames = (int)(s * 30);
    for (int f = 0; f < frames; ++f) {
      app.onTouch(touch, x, y);
      app.update(ms);
      ms += 33;
      carry += kSampleRate / 30.0;
      int n = (int)carry; carry -= n;
      int16_t b[kBlock];
      while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); audio.insert(audio.end(), b, b + c); n -= c; }
    }
  }
  void drag(float s, float x0, float y0, float x1, float y1) {
    int frames = (int)(s * 30);
    for (int f = 0; f < frames; ++f) {
      float t = frames > 1 ? (float)f / (frames - 1) : 0;
      run(1.f / 30.f, true, (int)(x0 + (x1 - x0) * t), (int)(y0 + (y1 - y0) * t));
    }
    run(1.f / 30.f, false);
  }
  int rowOf(const char* label) {
    const UiModel& m = app.model();
    for (int i = 0; i < m.menuCount; ++i) if (!strcmp(m.menu[i].label, label)) return i;
    return -1;
  }
  const char* val(const char* label) { int r = rowOf(label); return r < 0 ? "" : app.model().menu[r].value; }
  void chord() { app.onKey(Key::A, true); app.onKey(Key::B, true); run(0.1f); app.onKey(Key::A, false); app.onKey(Key::B, false); run(0.1f); }
  void selectRow(int r) { while (app.model().menuSel != r) { app.onKey(Key::A, true); app.onKey(Key::A, false); run(0.05f); } }
  void tapSel() { app.onKey(Key::B, true); app.onKey(Key::B, false); run(0.05f); }
  double rms(size_t from, size_t to) const {
    double s = 0; size_t n = 0;
    for (size_t i = from; i < to && i < audio.size(); ++i, ++n) s += (double)audio[i] * audio[i];
    return n ? sqrt(s / n) / 32768.0 : 0;
  }
  void toMode(Mode m) { for (int i = 0; i < 8 && app.model().mode != m; ++i) { app.onKey(Key::B, true); app.onKey(Key::B, false); run(0.05f); } }
  void tapXY(int x, int y) { run(0.05f, true, x, y); run(0.05f); }
};

static bool anyInk(const SoftGfx& g) {  // the frame is not blank
  const uint16_t* p = g.pixels(); uint16_t c0 = p[233 * 466 + 233]; long diff = 0;
  for (int i = 0; i < 466 * 466; i += 7) diff += p[i] != c0;
  return diff > 200;
}

int main(int argc, char** argv) {
  const char* outDir = argc > 1 ? argv[1] : nullptr;
  // ---- silent start ----
  for (int wake = 0; wake < 3; ++wake) {
    Rig r;
    r.init();
    r.run(1.5f);
    CHECK(r.rms(0, r.audio.size()) < 0.0005);
    CHECK(r.app.model().loopLayers == 2 && !r.app.model().loopPlay);
    size_t at = r.audio.size();
    if (wake == 0) r.run(0.3f, true, 233, 200);                 // a touch on the face
    if (wake == 1) { r.run(0.2f, true, 233, 10); r.run(0.1f); }  // LOOP (12 o'clock bezel)
    if (wake == 2) { r.toMode(Mode::GRID); r.tapXY(layout::kGridX0 + 30, layout::kGridY0 + 20); }  // a GRID cell
    r.run(3.f);
    printf("wake %d: rms %.4f\n", wake, r.rms(at, r.audio.size()));
    CHECK(r.rms(at, r.audio.size()) > 0.01);
  }
  {  // power-key / menu / modes do not start anything
    Rig r; r.init(); r.chord(); r.chord(); r.toMode(Mode::PIANO); r.toMode(Mode::KAOS); r.run(2.f);
    CHECK(r.rms(0, r.audio.size()) < 0.0005);
  }

  // ---- HELP ----
  {
    Rig r; r.init(); r.run(0.1f);
    r.toMode(Mode::GUITAR);
    r.chord();
    CHECK(r.app.model().overlay == Overlay::MENU && r.rowOf("HELP") == 0);
    r.selectRow(r.rowOf("HELP")); r.tapSel();
    const UiModel& m = r.app.model();
    CHECK(m.overlay == Overlay::HELP && m.helpPage == (int)Mode::GUITAR && m.helpPages == 10);
    CHECK(!strcmp(m.helpTitle, "GUITAR") && m.helpLineCount >= 6);
    for (int i = 0; i < m.helpLineCount; ++i) CHECK(strlen(m.helpLine[i]) <= 22);
    r.app.onKey(Key::A, true); r.app.onKey(Key::A, false); r.run(0.05f);
    CHECK(r.app.model().helpPage == (int)Mode::GRID);
    r.app.onKey(Key::B, true); r.app.onKey(Key::B, false); r.app.onKey(Key::B, true); r.app.onKey(Key::B, false); r.run(0.05f);
    CHECK(r.app.model().helpPage == (int)Mode::PIANO);
    r.tapXY(233, 380);  // lower half = next page
    CHECK(r.app.model().helpPage == (int)Mode::GUITAR);
    r.tapXY(233, 100);  // upper half = previous
    CHECK(r.app.model().helpPage == (int)Mode::PIANO);
    // the last page (settings) and wrap
    for (int i = 0; i < 6; ++i) r.tapXY(233, 380);
    // nothing reaches the engine: touching inside HELP plays no note
    CHECK(r.app.model().note < 0);
    // every theme draws every real help page (PPM files when an output folder is given)
    for (int pg = 0; pg < 10; ++pg) {
      while (r.app.model().helpPage != pg) { r.app.onKey(Key::A, true); r.app.onKey(Key::A, false); r.run(0.05f); }
      for (int th = 0; th < (int)Theme::COUNT; ++th) {
        UiModel mm = r.app.model(); mm.theme = (Theme)th;
        SoftGfx g(466, 466); renderUi(g, mm);
        CHECK(anyInk(g));
        if (outDir) { char fn[200]; snprintf(fn, sizeof fn, "%s/help_%02d_%d.ppm", outDir, th, pg); g.savePPM(fn); }
      }
    }
    while (r.app.model().helpPage != (int)Mode::PIANO) { r.app.onKey(Key::B, true); r.app.onKey(Key::B, false); r.run(0.05f); }
    for (int th = 0; th < (int)Theme::COUNT; ++th) {
      UiModel mm = r.app.model(); mm.theme = (Theme)th;
      SoftGfx g(466, 466); renderUi(g, mm);
      CHECK(anyInk(g));
    }
    r.tapXY(233, 8);  // the bezel: back to the menu
    CHECK(r.app.model().overlay == Overlay::MENU);
    r.chord();
    CHECK(r.app.model().overlay == Overlay::NONE);
  }

  // ---- PIANO SZ + SMP SET + V4 blob ----
  {
    Rig r; r.init(); r.run(0.1f);
    r.chord();
    CHECK(!strcmp(r.val("PIANO SZ"), "BIG"));
    r.selectRow(r.rowOf("PIANO SZ")); r.tapSel();
    CHECK(!strcmp(r.val("PIANO SZ"), "FULL"));
    r.tapSel();
    CHECK(!strcmp(r.val("PIANO SZ"), "HUGE"));
    CHECK(!strcmp(r.val("SMP SET"), "PARTY"));
    r.selectRow(r.rowOf("SMP SET")); r.tapSel();
    CHECK(strcmp(r.val("SMP SET"), "PARTY") != 0);
    std::string name2 = r.val("SMP SET");
    int n, sr;
    const int16_t* d = r.e.defaultSample(n, sr);
    std::vector<int16_t> set1(d, d + n);
    CHECK(r.e.samplePresetIndex() == 1);
    r.tapSel();
    d = r.e.defaultSample(n, sr);
    CHECK(r.e.samplePresetIndex() == 2 && memcmp(set1.data(), d, n * 2) != 0);
    r.chord();  // saves
    Rig b; b.plat.saved = r.plat.saved; b.init(); b.run(0.1f);
    b.chord();
    CHECK(!strcmp(b.val("PIANO SZ"), "HUGE"));
    CHECK(b.e.samplePresetIndex() == 2 && !strcmp(b.val("SMP SET"), Engine::samplePresetName(2)));
    // a recorded sample wins over the chosen set; DEL SMPL goes back to the set
    std::vector<int16_t> rec(24000, 1000);
    for (size_t i = 0; i < rec.size(); ++i) rec[i] = (int16_t)(8000 * sin(i * 0.05));
    b.app.onSampleRecorded(rec.data(), (int)rec.size(), 24000);
    b.chord();
    b.selectRow(b.rowOf("SMP SET")); b.tapSel();
    CHECK(b.e.samplePresetIndex() == 2);  // untouched while the recording is loaded
    b.selectRow(b.rowOf("DEL SMPL")); b.tapSel(); b.tapSel();
    CHECK(b.app.model().hasSample);
    // a V3 blob (before this change) loads: piano BIG, sample set 0
    struct V3 { uint32_t magic; uint8_t theme, motion, scale, key, oct, fx, tilt, vol; uint16_t bpm; uint8_t prog[3], preset, seedLoop, rsv2[2];
                uint16_t modeMask; uint8_t pt, po, cm, gt, gc, gs, ga, tap, rs[2]; };
    V3 v{}; v.magic = 0xC0DE0104; v.theme = 2; v.scale = 2; v.oct = 2; v.vol = 8; v.bpm = 124; v.modeMask = 0x3F; v.po = 1;
    Rig c; c.plat.saved.assign((uint8_t*)&v, (uint8_t*)&v + sizeof v); c.init(); c.run(0.1f);
    CHECK(c.app.model().theme == Theme::GAMEWATCH && c.e.samplePresetIndex() == 0);
    c.chord();
    CHECK(!strcmp(c.val("PIANO SZ"), "BIG") && !strcmp(c.val("SMP SET"), "PARTY"));
  }

  // ---- PIANO plays through the bigger hit area ----
  {
    Rig r; r.init(); r.toMode(Mode::PIANO); r.run(0.1f);
    int x, y, w, h;
    layout::pianoKeyRect(0, x, y, w, h, layout::kPianoBig);
    r.run(0.2f, true, x + w / 2, 300);
    CHECK(r.app.model().note >= 0);
    r.run(0.1f);
    // the (old) dead band between the two rows plays a key now
    r.run(0.2f, true, 233, 210);
    CHECK(r.app.model().note >= 0);
  }

  // ---- ORGAN (and every PIANO timbre): every way of letting go must silence every voice ----
  for (int timbre = 0; timbre < 3; ++timbre)
    for (int scenario = 0; scenario < 5; ++scenario) {
      Rig r; r.init(); r.run(0.1f);
      r.chord(); r.selectRow(r.rowOf("DEL LOOP")); r.tapSel(); r.tapSel(); r.chord();  // no PARTY loop: only the keys can sound
      r.toMode(Mode::PIANO);
      for (int i = 0; i < timbre; ++i) { r.app.onKey(Key::A, true); r.app.onKey(Key::A, false); r.run(0.05f); }
      int x0, y0, w0, h0, x1, y1, w1, h1;
      layout::pianoKeyRect(2, x0, y0, w0, h0, layout::kPianoBig);
      layout::pianoKeyRect(5, x1, y1, w1, h1, layout::kPianoBig);
      int ax = x0 + w0 / 2, ay = y0 + h0 * 3 / 4, bx = x1 + w1 / 2, by = y1 + h1 * 3 / 4;
      if (scenario == 0) { r.run(0.5f, true, ax, ay); }                                   // press, hold
      if (scenario == 1) { r.run(0.5f, true, ax, ay); r.run(0.5f, true, bx, by); }        // press, slide to the next key, hold
      if (scenario == 2) { for (int k = 0; k < 24; ++k) { r.run(0.07f, true, k & 1 ? ax : bx, k & 1 ? ay : by); r.run(0.03f); } }  // fast repeated taps
      if (scenario == 3) { for (int k = 0; k < 40; ++k) { r.run(0.04f, true, ax + (bx - ax) * (k % 10) / 9, ay); } }              // wiggle across keys
      if (scenario == 4) { for (int k = 0; k < 12; ++k) { for (int q = 0; q < 8; ++q) r.app.onTouch(true, q & 1 ? ax : bx, ay); r.run(0.04f, true, ax, ay); r.app.onTouch(false, ax, ay); r.run(0.02f); } }  // several polls per frame
      r.run(0.1f, false);                                                                   // let go
      size_t at = r.audio.size();
      r.run(3.0f);  // the delay line (PARTY: long feedback) rings out first
      double tail = r.rms(at + (size_t)(2.0 * kSampleRate), r.audio.size());
      printf("piano timbre %d scenario %d: tail RMS %.6f, voices still active %d\n", timbre, scenario, tail, r.e.keyVoicesActive());
      CHECK(r.e.keyVoicesActive() == 0);
    }

  printf(g_fail ? "features: %d FAILED\n" : "features: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
