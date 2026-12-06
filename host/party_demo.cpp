// PARTY preset check + audio demo (host).
//   party_demo [outdir]
// Runs the real App + Engine from a blank flash (first boot), asserts the PARTY initial state,
// walks the settings menu (preset / clear sample / clear loops / reset / launcher, each with its
// confirmation) and writes:
//   party_demo.wav    10 s: boot idle (loop only), then a touch performance on top
//   party_sample.wav  the built-in default sample (16 kHz), all 16 slices
// Returns non-zero when an assertion fails (used as a ctest).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

#include "app/App.h"
#include "engine/Engine.h"
#include "ui/Ui.h"

using namespace cw;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void writeWav(const std::string& path, const std::vector<int16_t>& s, uint32_t sr) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) { perror(path.c_str()); return; }
  uint32_t db = (uint32_t)s.size() * 2, br = sr * 2, riff = 36 + db, fl = 16;
  uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&fl, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f);
  fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&db, 4, 1, f); fwrite(s.data(), 2, s.size(), f);
  fclose(f);
}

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
};

int main(int argc, char** argv) {
  std::string out = argc > 1 ? argv[1] : ".";

  // ---- first boot (nothing saved) = PARTY ----
  {
    Rig r;
    r.init();
    r.run(0.2f);
    const UiModel& m = r.app.model();
    CHECK(m.theme == Theme::NEON);
    CHECK(!strcmp(m.keyName, "D"));
    CHECK(!strcmp(m.scaleName, "MAJOR"));
    CHECK((int)m.bpm == 124);
    CHECK(!strcmp(m.programName, "SUPRSAW"));
    CHECK(!strcmp(m.kitName, "HOUSE"));
    CHECK(m.arpOn);
    CHECK(m.hasSample && m.sampleSeconds > 3.9f);
    CHECK(m.loopLayers == 2 && !m.loopPlay);  // prepared, but waiting
    // silent at boot: nothing sounds until the user does something
    r.run(4.f);
    double idle = r.rms(0, r.audio.size());
    printf("idle after boot RMS %.5f (must be silent)\n", idle);
    CHECK(idle < 0.0005);
    CHECK(r.app.model().loopLayers == 2 && !r.app.model().loopPlay);
    // the first touch starts the PARTY loop (and plays the touched note)
    size_t at = r.audio.size();
    r.drag(2.f, 120, 300, 380, 200);
    CHECK(r.app.model().loopPlay);
    CHECK(r.rms(at, r.audio.size()) > 0.05);
    r.run(0.5f, true, 200, 150);
    r.run(0.3f);
    r.drag(2.f, 380, 160, 120, 260);
    r.app.onKey(Key::B, true); r.app.onKey(Key::B, false); r.run(0.1f);  // PADS
    for (int i = 0; i < 6; ++i) { r.run(0.1f, true, 233 + (i % 3 - 1) * 90, 130 + (i % 2) * 220); r.run(0.1f); }
    r.run(1.f);
    writeWav(out + "/party_demo.wav", r.audio, kSampleRate);
    double peak = 0;
    for (int16_t v : r.audio) peak = fmax(peak, fabs((double)v));
    printf("demo peak %.2f\n", peak / 32768.0);
    CHECK(peak < 32767);

    // default sample dump (so it can be listened to / looked at)
    int n, sr;
    const int16_t* d = r.e.defaultSample(n, sr);
    CHECK(d && n == 64000 && sr == 16000);
    if (d) writeWav(out + "/party_sample.wav", std::vector<int16_t>(d, d + n), (uint32_t)sr);
    // every slice must have sound
    for (int s = 0; d && s < 16; ++s) {
      double e2 = 0;
      for (int i = 0; i < 4000; ++i) e2 += (double)d[s * 4000 + i] * d[s * 4000 + i];
      CHECK(sqrt(e2 / 4000) / 32768.0 > 0.02);
    }

    // ---- menu: confirmation, preset, clears ----
    for (int i = 0; i < 12 && r.app.model().mode != Mode::KAOS; ++i) { r.app.onKey(Key::B, true); r.app.onKey(Key::B, false); r.run(0.1f); }  // the blue key walks every mode and returns to KAOS
    CHECK(r.app.model().mode == Mode::KAOS);
    r.chord();
    CHECK(r.app.model().overlay == Overlay::MENU);
    CHECK(r.rowOf("PRESET") >= 0 && r.rowOf("DEL SMPL") >= 0 && r.rowOf("DEL LOOP") >= 0 && r.rowOf("RESET") >= 0);
    CHECK(r.rowOf("LAUNCHER") >= 0);
    CHECK(!strcmp(r.val("PRESET"), "PARTY"));

    // one tap only arms; the loop survives
    r.selectRow(r.rowOf("DEL LOOP")); r.tapSel();
    CHECK(!strcmp(r.val("DEL LOOP"), "SURE?"));
    CHECK(r.app.model().loopLayers == 2);
    r.tapSel();
    r.run(0.1f);
    CHECK(r.app.model().loopLayers == 0);
    // the confirmation times out
    r.selectRow(r.rowOf("RESET")); r.tapSel();
    CHECK(!strcmp(r.val("RESET"), "SURE?"));
    r.run(3.3f);
    CHECK(!strcmp(r.val("RESET"), "TAP"));
    // preset EMPTY
    r.selectRow(r.rowOf("PRESET")); r.tapSel();
    CHECK(!strcmp(r.val("PRESET"), "->EMPTY"));
    r.tapSel();
    r.run(0.1f);
    CHECK(!strcmp(r.val("PRESET"), "EMPTY"));
    CHECK(r.app.model().theme == Theme::SEGMENT && !r.app.model().arpOn && (int)r.app.model().bpm == 120);
    CHECK(r.app.model().loopLayers == 0);
    CHECK(!strcmp(r.app.model().keyName, "C"));
    // RESET -> PARTY with the loop again
    r.selectRow(r.rowOf("RESET")); r.tapSel(); r.tapSel();
    r.run(0.1f);
    CHECK(r.app.model().theme == Theme::NEON && r.app.model().loopLayers == 2 && r.app.model().arpOn);
    // DEL SMPL keeps the (default) sample playable
    r.selectRow(r.rowOf("DEL SMPL")); r.tapSel(); r.tapSel();
    CHECK(r.app.model().hasSample);
    // launcher
    r.selectRow(r.rowOf("LAUNCHER")); r.tapSel();
    CHECK(!r.plat.back);
    r.tapSel();
    CHECK(r.plat.back);
    r.chord();
  }

  // ---- saved settings: V2 round trip, loops cleared stays cleared ----
  {
    Rig a;
    a.init();
    a.run(0.1f);
    a.chord();
    a.selectRow(a.rowOf("DEL LOOP")); a.tapSel(); a.tapSel();
    a.chord();  // closes + saves
    std::vector<uint8_t> blob = a.plat.saved;
    CHECK(!blob.empty());
    Rig b;
    b.plat.saved = blob;
    b.init();
    b.run(0.2f);
    CHECK(b.app.model().loopLayers == 0);
    CHECK(b.app.model().theme == Theme::NEON && b.app.model().arpOn);

    // an old (V1, 20 byte) blob still loads: user's own settings kept, PARTY loop added
    struct V1 { uint32_t magic; uint8_t theme, motion, scale, key, oct, fx, tilt, vol; uint16_t bpm; uint8_t prog[3]; };
    V1 v{}; v.magic = 0xC0DE0102; v.theme = 1; v.scale = 3; v.key = 5; v.oct = 3; v.vol = 6; v.bpm = 100; v.prog[0] = 2;
    Rig c;
    c.plat.saved.assign((uint8_t*)&v, (uint8_t*)&v + sizeof v);
    c.init();
    c.run(0.2f);
    CHECK(c.app.model().theme == Theme::CALC && (int)c.app.model().bpm == 100 && !strcmp(c.app.model().keyName, "F"));
    CHECK(c.app.model().loopLayers == 2);
    // garbage is ignored -> PARTY
    Rig d;
    d.plat.saved.assign(24, 0x5A);
    d.init();
    CHECK(d.app.model().theme == Theme::NEON);
  }

  // ---- no launcher: no LAUNCHER row ----
  {
    Rig r;
    r.plat.launcher = false;
    r.init();
    r.chord();
    CHECK(r.rowOf("LAUNCHER") < 0);
    CHECK(r.app.model().menuCount == 24);
  }

  printf(g_fail ? "party_demo: %d FAILED\n" : "party_demo: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
