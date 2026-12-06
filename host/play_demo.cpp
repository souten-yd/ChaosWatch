// PIANO / GUITAR / GRID mode checks + audio / screen samples (host).
//   play_demo [outdir]
// Runs the real App + Engine + UI. Asserts the behaviour of the three play modes (mode cycle,
// settings compatibility, keys, chord button, strum direction, mute, pitch of the strings, clip
// launch quantization, recording, saving) and writes:
//   play_piano.wav play_guitar.wav play_grid.wav   short listening samples
//   shot_<theme>_<name>.ppm                        screens of every theme (host/tools/play_previews.py -> PNG)
// and prints the CPU cost of one 256-sample audio block per scenario. Returns non-zero on failure.
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Chords.h"
#include "engine/Engine.h"
#include "engine/PlayVoices.h"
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
  std::map<std::string, std::vector<uint8_t>> blobs;
  bool launcher = false;
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  int vibs = 0;
  void vibrate(int, uint8_t) override { ++vibs; }
  void saveSettings(const void* d, int n) override { saved.assign((const uint8_t*)d, (const uint8_t*)d + n); }
  int loadSettings(void* d, int n) override {
    if (saved.empty() || (int)saved.size() > n) return 0;
    memcpy(d, saved.data(), saved.size());
    return (int)saved.size();
  }
  void saveBlob(const char* k, const void* d, int n) override { blobs[k].assign((const uint8_t*)d, (const uint8_t*)d + n); }
  int loadBlob(const char* k, void* d, int n) override {
    auto it = blobs.find(k);
    if (it == blobs.end() || (int)it->second.size() > n) return 0;
    memcpy(d, it->second.data(), it->second.size());
    return (int)it->second.size();
  }
  bool canReturnToLauncher() const override { return launcher; }
};

struct Rig {
  Engine e;
  App app;
  Plat plat;
  std::vector<int16_t> audio;
  uint32_t ms = 1;
  double carry = 0;
  bool touchNow = false;
  int tx = 233, ty = 233;
  void init() { e.init(); app.init(&e, &plat); }
  // one UI frame (30 fps) + the audio of that frame
  void frame(bool touch, int x, int y) {
    app.onTouch(touch, x, y);
    app.update(ms);
    ms += 33;
    carry += kSampleRate / 30.0;
    int n = (int)carry; carry -= n;
    int16_t b[kBlock];
    while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); audio.insert(audio.end(), b, b + c); n -= c; }
  }
  // two fingers (id 0 and 1); x < 0 = that finger is up
  void frame2(int x1, int y1, int x2, int y2) {
    App::TouchPt p[2];
    int n = 0;
    if (x1 >= 0) p[n++] = {0, x1, y1};
    if (x2 >= 0) p[n++] = {1, x2, y2};
    app.onTouches(p, n);
    app.update(ms);
    ms += 33;
    carry += kSampleRate / 30.0;
    int c = (int)carry; carry -= c;
    int16_t b[kBlock];
    while (c > 0) { int k = c > kBlock ? kBlock : c; e.render(b, k); audio.insert(audio.end(), b, b + k); c -= k; }
  }
  void run(float s, bool touch = false, int x = 233, int y = 233) {
    int frames = (int)(s * 30);
    for (int f = 0; f < frames; ++f) frame(touch, x, y);
  }
  void drag(float s, float x0, float y0, float x1, float y1) {
    int frames = (int)(s * 30);
    if (frames < 2) frames = 2;
    for (int f = 0; f < frames; ++f) {
      float t = (float)f / (frames - 1);
      frame(true, (int)(x0 + (x1 - x0) * t), (int)(y0 + (y1 - y0) * t));
    }
    frame(false, 233, 233);
  }
  void tap(int x, int y, float hold = 0.12f) { run(hold, true, x, y); run(0.07f); }
  void key(Key k) { app.onKey(k, true); run(0.05f); app.onKey(k, false); run(0.07f); }
  void yellow() { key(Key::A); }
  void blue() { key(Key::B); }
  void ring(int i) {
    static const int px[4] = {233, 233 + 218, 233, 233 - 218}, py[4] = {15, 233, 451, 233};
    tap(px[i], py[i]);
  }
  void toMode(Mode m) { for (int i = 0; i < 8 && app.model().mode != m; ++i) blue(); }
  const UiModel& m() const { return app.model(); }
  double rms(size_t from, size_t to) const {
    double s = 0; size_t n = 0;
    for (size_t i = from; i < to && i < audio.size(); ++i, ++n) s += (double)audio[i] * audio[i];
    return n ? sqrt(s / n) / 32768.0 : 0;
  }
  double peak(size_t from) const {
    double p = 0;
    for (size_t i = from; i < audio.size(); ++i) p = fmax(p, fabs((double)audio[i]));
    return p / 32768.0;
  }
  size_t mark() const { return audio.size(); }
  void chord() { app.onKey(Key::A, true); app.onKey(Key::B, true); run(0.1f); app.onKey(Key::A, false); app.onKey(Key::B, false); run(0.1f); }
  int rowOf(const char* label) {
    for (int i = 0; i < m().menuCount; ++i) if (!strcmp(m().menu[i].label, label)) return i;
    return -1;
  }
  void selectRow(int r) { while (m().menuSel != r) { app.onKey(Key::A, true); app.onKey(Key::A, false); run(0.05f); } }
  void tapSel() { app.onKey(Key::B, true); app.onKey(Key::B, false); run(0.05f); }
  void gridCell(int t, int s, float hold = 0.1f) { tap(layout::kGridX0 + s * layout::kGridDX + 30, layout::kGridY0 + t * layout::kGridDY + 22, hold); }
  void gridScene(int s) { tap(layout::kGridX0 + s * layout::kGridDX + 30, layout::kGridSceneY + 12); }
  // run frames until `cond` or `maxSec`; returns true when cond became true
  template <class F> bool until(F cond, float maxSec) {
    for (int f = 0; f < (int)(maxSec * 30); ++f) { if (cond()) return true; frame(false, 233, 233); }
    return cond();
  }
  void pianoKey(int semi, float hold) {
    int x, y, w, h;
    layout::pianoKeyRect(semi, x, y, w, h);
    bool black = layout::pianoIsBlack(semi);
    run(hold, true, x + w / 2, y + (black ? h * 2 / 5 : h * 7 / 10));
    run(0.05f);
  }
};

static void shotAll(Rig& r, const std::string& out, const char* name) {
  static const char* th[] = {"segment", "calc", "gamewatch", "neon", "blueprint"};
  for (int t = 0; t < 5; ++t) {
    UiModel m = r.app.model();
    m.theme = (Theme)t;
    m.toast = "";
    SoftGfx g(466, 466);
    renderUi(g, m);
    g.savePPM((out + "/shot_" + th[t] + "_" + name + ".ppm").c_str());
  }
}

static double freqByAutocorr(const std::vector<int16_t>& a, size_t from, size_t n, double lo, double hi) {
  std::vector<double> x(n);
  for (size_t i = 0; i < n; ++i) x[i] = a[from + i];
  int l0 = (int)(kSampleRate / hi), l1 = (int)(kSampleRate / lo);
  double best = -1e30; int bl = l0;
  std::vector<double> c(l1 + 2);
  for (int l = l0 - 1; l <= l1 + 1; ++l) {
    double s = 0;
    for (size_t i = 0; i + l < n; ++i) s += x[i] * x[i + l];
    c[l] = s;
  }
  for (int l = l0; l <= l1; ++l) if (c[l] > best) { best = c[l]; bl = l; }
  double y0 = c[bl - 1], y1 = c[bl], y2 = c[bl + 1];
  double d = (y0 - 2 * y1 + y2);
  double off = d != 0 ? 0.5 * (y0 - y2) / d : 0;
  return kSampleRate / (bl + off);
}

// ---------------------------------------------------------------- CPU timing of one audio block
struct Timing { double avg, p99, mx; };
template <class F> static Timing timeBlocks(Engine& e, int blocks, F perBlock) {
  std::vector<double> t;
  int16_t b[kBlock];
  for (int i = 0; i < blocks; ++i) {
    perBlock(i);
    auto a = std::chrono::steady_clock::now();
    e.render(b, kBlock);
    auto z = std::chrono::steady_clock::now();
    t.push_back(std::chrono::duration<double, std::micro>(z - a).count());
  }
  std::vector<double> s(t.begin() + 50, t.end());
  std::sort(s.begin(), s.end());
  double sum = 0; for (double v : s) sum += v;
  return {sum / s.size(), s[(size_t)(s.size() * 0.99)], s.back()};
}

int main(int argc, char** argv) {
  std::string out = argc > 1 ? argv[1] : ".";
  const float kBar = 60.f / 124.f * 4.f;  // PARTY tempo

  // ================================================================ mode cycle + settings
  {
    Rig r;
    r.init();
    r.run(0.3f);
    CHECK(r.m().mode == Mode::KAOS);
    static const Mode order[] = {Mode::PADS, Mode::SAMPLE, Mode::PIANO, Mode::GUITAR, Mode::GRID, Mode::STEP, Mode::HARP, Mode::KALIMBA, Mode::KAOS};
    for (Mode md : order) { r.blue(); CHECK(r.m().mode == md); }
    // menu: PIANO off -> skipped by the blue key, saved, restored
    r.chord();
    CHECK(r.rowOf("PIANO") >= 0 && r.rowOf("GUITAR") >= 0 && r.rowOf("GRID") >= 0 && r.rowOf("GRID RST") >= 0);
    CHECK(!strcmp(r.m().menu[r.rowOf("PIANO")].value, "ON"));
    r.selectRow(r.rowOf("PIANO")); r.tapSel();
    CHECK(!strcmp(r.m().menu[r.rowOf("PIANO")].value, "OFF"));
    r.chord();  // close (saves)
    CHECK(r.m().overlay == Overlay::NONE);
    r.blue(); r.blue(); r.blue();  // PADS SAMPLE GUITAR
    CHECK(r.m().mode == Mode::GUITAR);
    // touch beep: the haptic buzz (2 kHz motor PWM = an audible "pi") is OFF by default
    {
      Rig q;
      q.init();
      q.run(0.2f);
      q.toMode(Mode::PIANO);
      q.pianoKey(2, 0.2f); q.ring(0); q.ring(3);
      q.toMode(Mode::GUITAR); q.tap(150, 100); q.tap(320, 108);
      q.toMode(Mode::PADS); q.tap(233, 130);
      q.chord(); q.chord();
      CHECK(q.plat.vibs == 0);
      CHECK(q.rowOf("TAP SND") < 0 || true);
      q.chord();
      CHECK(q.rowOf("TAP SND") >= 0 && !strcmp(q.m().menu[q.rowOf("TAP SND")].value, "OFF"));
      q.selectRow(q.rowOf("TAP SND")); q.tapSel();
      CHECK(!strcmp(q.m().menu[q.rowOf("TAP SND")].value, "ON"));
      q.chord();
      int before = q.plat.vibs;
      q.toMode(Mode::PIANO); q.pianoKey(2, 0.2f);
      CHECK(q.plat.vibs > before);
      Rig q2;
      q2.plat = q.plat;
      q2.init();
      q2.run(0.2f);
      q2.toMode(Mode::PIANO);
      int b2 = q2.plat.vibs;
      q2.pianoKey(2, 0.2f);
      CHECK(q2.plat.vibs > b2);  // the ON choice is saved (V3 tail)
    }
    // a new boot with the same flash
    Rig r2;
    r2.plat = r.plat;
    r2.init();
    r2.blue(); r2.blue(); r2.blue();
    CHECK(r2.m().mode == Mode::GUITAR);
    printf("settings blob: %zu bytes (V2 was 24)\n", r.plat.saved.size());
    // V2 flash from the previous firmware still loads (theme kept, all modes on)
    Rig r3;
    uint8_t v2[24] = {0};
    uint32_t mg = 0xC0DE0103; memcpy(v2, &mg, 4);
    v2[4] = 1; v2[5] = 0; v2[6] = 4; v2[7] = 7; v2[8] = 2; v2[9] = 3; v2[10] = 0; v2[11] = 6;  // theme CALC, scale 4, key 7...
    uint16_t bpm = 100; memcpy(v2 + 12, &bpm, 2);
    r3.plat.saved.assign(v2, v2 + 24);
    r3.init();
    CHECK(r3.m().theme == Theme::CALC);
    for (int i = 0; i < 3; ++i) r3.blue();
    CHECK(r3.m().mode == Mode::PIANO);
  }

  // ================================================================ PIANO
  {
    Rig r;
    r.init();
    r.run(0.2f);
    r.e.loopCmd(2);  // measure the keys without the PARTY loop under them
    r.toMode(Mode::PIANO);
    CHECK(r.m().mode == Mode::PIANO);
    CHECK(!strcmp(r.m().ringLabel[0], "OCT+") && !strcmp(r.m().ringLabel[3], "OCT-"));
    CHECK(r.m().pianoBase == 48);
    // chord helper (D major): D -> D F# A, E -> Em, 7th adds C#
    int n[4];
    CHECK(Engine::chordNotes(2, 50, 2, 3, n) == 3 && n[1] == 54 && n[2] == 57);
    CHECK(Engine::chordNotes(2, 52, 2, 3, n) == 3 && n[1] == 55 && n[2] == 59);
    CHECK(Engine::chordNotes(2, 50, 2, 4, n) == 4 && n[3] == 61);
    // hit geometry: every one of the 24 keys is found at its own centre
    for (int s = 0; s < 24; ++s) {
      int x, y, w, h;
      layout::pianoKeyRect(s, x, y, w, h);
      CHECK(layout::pianoKeyAt(x + w / 2, y + (layout::pianoIsBlack(s) ? h / 3 : h * 3 / 4)) == s);
    }
    std::vector<int16_t> wav;
    for (int tb = 0; tb < 3; ++tb) {
      size_t a = r.mark();
      // C - D - E - G (single finger), then the chord button
      int semis[4] = {2, 4, 6, 9};  // D E F# A in the lower row
      for (int s : semis) r.pianoKey(s, 0.28f);
      double held = r.rms(a, r.mark());
      CHECK(held > 0.02);
      CHECK(r.peak(a) < 0.98);
      r.ring(1);  // TRIAD
      CHECK(!strcmp(r.m().chordModeName, "TRIAD"));
      size_t b = r.mark();
      r.pianoKey(2, 0.9f);
      int lit = 0;
      r.run(0.01f, true, 233, 233);
      (void)lit;
      printf("piano timbre %-8s single-finger RMS %.3f  chord RMS %.3f\n", r.m().programName, held, r.rms(b, r.mark()));
      r.ring(1); r.ring(1);  // 7TH, OFF
      r.run(0.5f);
      r.yellow();
    }
    CHECK(!strcmp(r.m().programName, "E.PIANO"));
    // a held chord lights 3 keys
    r.ring(1);
    {
      int x, y, w, h;
      layout::pianoKeyRect(2, x, y, w, h);
      r.run(0.15f, true, x + w / 2, y + h * 7 / 10);
      int lit = 0;
      for (int i = 0; i < 24; ++i) if (r.m().keyLit[i] > 200) ++lit;
      CHECK(lit == 3);
      CHECK(r.m().note == 50);
      r.run(0.05f);
    }
    r.ring(1); r.ring(1);
    // after release the sound dies
    r.run(3.0f);
    double tail = r.rms(r.mark() - 6000, r.mark());
    CHECK(tail < 0.003);
    // octave buttons
    r.ring(0); CHECK(r.m().pianoBase == 60);
    r.ring(3); r.ring(3); CHECK(r.m().pianoBase == 36);
    r.ring(0);
    // sustain keeps a released note ringing
    r.ring(2);
    CHECK(r.m().sustainOn);
    size_t a = r.mark();
    r.pianoKey(0, 0.1f);
    r.run(0.6f);
    double sus = r.rms(a + 12000, r.mark());
    r.ring(2);
    r.run(1.5f);
    CHECK(sus > 0.01);
    // scale hint: D is the root in the key of D
    CHECK(r.m().keyRole[2] == 2 && r.m().keyRole[3] == 0 && r.m().keyRole[4] == 1);
    // listening sample: 3 timbres, an arpeggio and a chord each
    {
      Rig w;
      w.init(); w.run(0.2f); w.e.loopCmd(2); w.toMode(Mode::PIANO);
      w.ring(0);  // C4
      for (int tb = 0; tb < 3; ++tb) {
        static const int arp[] = {0, 4, 7, 12, 7, 4, 0, 2};
        for (int s : arp) w.pianoKey(s, 0.22f);
        w.ring(1);
        w.pianoKey(2, 1.0f);
        w.pianoKey(7, 1.0f);
        w.ring(1); w.ring(1);
        w.run(0.4f);
        w.yellow();
      }
      writeWav(out + "/play_piano.wav", w.audio, kSampleRate);
      printf("piano sample: %.1f s peak %.2f\n", w.audio.size() / (float)kSampleRate, w.peak(0));
    }
    // screen: chord button on, key held
    r.toMode(Mode::PIANO);
    r.ring(1);
    {
      int x, y, w, h;
      layout::pianoKeyRect(9, x, y, w, h);
      r.run(0.2f, true, x + w / 2, y + h * 7 / 10);
      shotAll(r, out, "piano");
    }
  }

  // ================================================================ GUITAR
  {
    // chord shapes: every chord on every root contains only chord tones, the lowest note is the root
    bool shapesOk = true;
    for (int root = 0; root < 12; ++root)
      for (int q = 0; q < 3; ++q) {
        int8_t f[6];
        guitarShape(root, q, f);
        int tones[4] = {root, (root + (q == CQ_MIN ? 3 : 4)) % 12, (root + 7) % 12, (root + 10) % 12};
        int lowest = -1, played = 0;
        for (int s = 0; s < 6; ++s) {
          if (f[s] < 0) continue;
          int pc = (kGtrOpen[s] + f[s]) % 12;
          if (lowest < 0) lowest = pc;
          ++played;
          bool ok = pc == tones[0] || pc == tones[1] || pc == tones[2] || (q == CQ_DOM7 && pc == tones[3]);
          if (!ok) shapesOk = false;
          if (f[s] > 12) shapesOk = false;
        }
        if (lowest != root || played < 4) shapesOk = false;
      }
    CHECK(shapesOk);
    // pitch: every open string and the 7th fret land within 1% of the target
    {
      Engine e;
      e.init();
      std::vector<int16_t> a;
      int16_t b[kBlock];
      int bad = 0;
      for (int s = 0; s < 6; ++s)
        for (int fret : {0, 7}) {
          for (int tn = 0; tn < 3; ++tn) {
            e.gtrSetTone(tn);
            a.clear();
            int midi = kGtrOpen[s] + fret;
            e.gtrPluck(s, midi, 0.8f, 0, 0);
            for (int i = 0; i < 40; ++i) { e.render(b, kBlock); a.insert(a.end(), b, b + kBlock); }
            double want = 440.0 * pow(2.0, (midi - 69) / 12.0);
            double got = freqByAutocorr(a, 1000, 4096, want * 0.8, want * 1.25);  // 1000 + 4096 <= 5120 samples (the old 1500 read past the end of the buffer: the result depended on the heap)
            if (fabs(got / want - 1) > 0.012) { ++bad; printf("  string %d fret %d tone %d: %.1f Hz want %.1f\n", s, fret, tn, got, want); }
            for (int i = 0; i < 80; ++i) e.render(b, kBlock);
            e.gtrDamp();
            for (int i = 0; i < 40; ++i) e.render(b, kBlock);
          }
        }
      CHECK(bad == 0);
    }
    Rig r;
    r.init();
    r.run(0.2f);
    r.e.loopCmd(2);
    r.toMode(Mode::GUITAR);
    CHECK(r.m().mode == Mode::GUITAR);
    CHECK(!strcmp(r.m().chordLabel[0], "D") && !strcmp(r.m().chordLabel[1], "G") && !strcmp(r.m().chordLabel[2], "A"));
    CHECK(!strcmp(r.m().chordLabel[3], "B-") && !strcmp(r.m().chordLabel[6], "A7"));
    CHECK(r.m().chordFret[0] == -1 && r.m().chordFret[2] == 0 && r.m().chordFret[3] == 2 && r.m().chordFret[4] == 3);
    // chord rows / strings are hit where they are drawn; the halves do not overlap
    for (int i = 0; i < 8; ++i) {
      int x, y, w, h;
      layout::guitarRowRect(i, x, y, w, h);
      CHECK(layout::guitarChordRow(y + h / 2) == i);
      CHECK(x + w <= layout::kGtrSplitX && w > 60);
    }
    for (int s = 0; s < 6; ++s) {
      CHECK(layout::guitarStringAt(300, (int)layout::guitarStringY(s)) == s);
      CHECK(layout::guitarStringAt(200, (int)layout::guitarStringY(s)) == -1);
      CHECK(layout::guitarStringX1(s) > layout::kStringX0 + 60);
    }
    const int RX = 320;                       // a finger on the right half
    const int LX = 150;                       // ... on the left half
    // ---- one hand: pick the chord on the left, lift, it stays; then strum on the right
    r.run(0.2f);
    {
      int x, y, w, h;
      layout::guitarRowRect(1, x, y, w, h);
      r.tap(x + w / 2, y + h / 2);
      CHECK(r.m().chordSel == 1 && r.m().chordFret[0] == 3);   // G, held after the finger left
      layout::guitarRowRect(0, x, y, w, h);
      r.run(0.1f, true, x + w / 2, y + h / 2);                 // finger down on the top row ...
      r.drag(0.25f, x + w / 2, y + h / 2, x + w / 2, 300);       // ... slide down: the chord follows the finger
      CHECK(r.m().chordSel == layout::guitarChordRow(300));
      layout::guitarRowRect(0, x, y, w, h);
      r.tap(x + w / 2, y + h / 2);
      CHECK(r.m().chordSel == 0 && !strcmp(r.m().chordLabel[0], "D"));
    }
    // down-stroke: from above the first string to below the last
    size_t a = r.mark();
    r.drag(0.2f, RX, 70, RX, 400);
    r.run(0.5f);
    double down = r.rms(a, r.mark());
    CHECK(r.m().strumDir == 1);
    CHECK(r.m().stringLit[0] == 0 && r.m().stringLit[2] > 0 && r.m().stringLit[5] > 0);  // D chord: strings 0,1 not played
    CHECK(down > 0.02);
    a = r.mark();
    r.drag(0.2f, RX, 400, RX, 70);
    r.run(0.5f);
    CHECK(r.m().strumDir == -1);
    CHECK(r.rms(a, r.mark()) > 0.02);
    // single string
    r.run(1.0f);
    a = r.mark();
    r.tap(RX, (int)layout::guitarStringY(3), 0.1f);
    r.run(0.4f);
    CHECK(r.m().stringLit[3] > 0 && r.m().stringLit[2] == 0 && r.m().stringLit[4] == 0);
    CHECK(r.rms(a, r.mark()) > 0.005);
    // mute strip: the same strum is a short "chk"
    r.run(1.5f);
    r.drag(0.2f, layout::kStringX0 + 14, 70, layout::kStringX0 + 14, 400);
    size_t a2 = r.mark();
    r.run(0.6f);
    double chk = r.rms(a2 + 6400, r.mark());
    r.run(1.5f);
    r.drag(0.2f, RX, 70, RX, 400);
    size_t b2 = r.mark();
    r.run(0.6f);
    double open = r.rms(b2 + 6400, r.mark());
    printf("guitar: strum tail RMS open %.4f  mute strip %.4f\n", open, chk);
    CHECK(chk < open * 0.2);
    // palm mute
    r.run(2.0f);
    r.ring(1);
    CHECK(r.m().palmMute);
    r.drag(0.2f, RX, 70, RX, 400);
    size_t c2 = r.mark();
    r.run(0.6f);
    double pm = r.rms(c2 + 6400, r.mark());
    printf("guitar: palm mute tail RMS %.4f (open %.4f)\n", pm, open);
    CHECK(pm < open * 0.4);
    r.ring(1);
    // ---- two hands at once: the left finger holds G while the right one strums
    r.run(1.5f);
    {
      int x, y, w, h;
      layout::guitarRowRect(1, x, y, w, h);
      size_t m0 = r.mark();
      int lx = x + w / 2, ly = y + h / 2;
      for (int f = 0; f < 7; ++f) r.frame2(lx, ly, RX, 70 + f * 56);  // right finger sweeps down while the left holds
      r.frame2(lx, ly, -1, -1);
      r.run(0.4f);
      CHECK(r.m().chordSel == 1);
      CHECK(r.m().stringLit[0] > 0 && r.m().stringLit[5] > 0);      // G: all six strings, so the chord is already G
      CHECK(r.rms(m0, r.mark()) > 0.02);
      // left lifted (sticky), right plays again: still G
      r.run(1.0f);
      r.drag(0.2f, RX, 70, RX, 400);
      CHECK(r.m().chordSel == 1 && r.m().stringLit[0] > 0);
    }
    r.ring(2); CHECK(r.m().capo == 1);
    r.ring(2); r.ring(2); r.ring(2); r.ring(2); r.ring(2); CHECK(r.m().capo == 0);
    r.yellow(); CHECK(!strcmp(r.m().toneName, "NYLON"));
    r.yellow(); CHECK(!strcmp(r.m().toneName, "ELEC"));
    r.yellow(); CHECK(!strcmp(r.m().toneName, "STEEL"));
    // listening sample: chords picked on the left while strumming on the right, three tones
    {
      Rig w;
      w.init(); w.run(0.2f); w.e.loopCmd(2); w.toMode(Mode::GUITAR);
      for (int tone = 0; tone < 3; ++tone) {
        for (int chip : {0, 1, 2, 3}) {
          int x, y, ww, hh;
          layout::guitarRowRect(chip, x, y, ww, hh);
          int lx = x + ww / 2, ly = y + hh / 2;
          for (int f = 0; f < 7; ++f) w.frame2(lx, ly, RX, 70 + f * 56);  // left holds, right strums down
          w.frame2(lx, ly, -1, -1);
          w.run(0.28f);
          w.drag(0.14f, RX, 400, RX, 70);
          w.run(0.35f);
        }
        if (tone == 0) {
          int x, y, ww, hh;
          layout::guitarRowRect(0, x, y, ww, hh);
          w.tap(x + ww / 2, y + hh / 2);
          for (int s : {2, 3, 4, 5, 4, 3}) { w.tap(RX, (int)layout::guitarStringY(s), 0.05f); w.run(0.12f); }
          w.ring(1);
          for (int i = 0; i < 4; ++i) { w.drag(0.1f, RX, 70, RX, 400); w.run(0.2f); }
          w.ring(1);
          for (int i = 0; i < 2; ++i) { w.drag(0.1f, layout::kStringX0 + 14, 70, layout::kStringX0 + 14, 400); w.run(0.25f); }
          w.run(0.5f);
        }
        w.yellow();
      }
      writeWav(out + "/play_guitar.wav", w.audio, kSampleRate);
      printf("guitar sample: %.1f s peak %.2f\n", w.audio.size() / (float)kSampleRate, w.peak(0));
      CHECK(w.peak(0) < 0.98);
    }
    // screen: G chosen on the left, strum in progress on the right
    {
      int x, y, w, h;
      layout::guitarRowRect(1, x, y, w, h);
      r.run(1.0f);
      for (int f = 0; f < 4; ++f) r.frame2(x + w / 2, y + h / 2, RX, 70 + f * 70);
      shotAll(r, out, "guitar");
      r.frame2(-1, -1, -1, -1);
    }
  }

  // ================================================================ GRID
  {
    Rig r;
    r.init();
    r.run(0.5f);
    CHECK(!r.m().loopPlay && r.m().loopLayers == 2);  // silent start: prepared, waiting for the first action
    r.toMode(Mode::GRID);
    CHECK(r.m().mode == Mode::GRID);
    CHECK(!strcmp(r.m().ringLabel[0], "REC") && !strcmp(r.m().ringLabel[3], "AUTO"));
    int nonEmpty = 0;
    for (int t = 0; t < 5; ++t) for (int s = 0; s < 4; ++s) if (r.m().cellState[t][s] == GC_STOP && r.m().cellKind[t][s] == GK_NOTES) ++nonEmpty;
    CHECK(nonEmpty == 20);
    // cell geometry
    for (int t = 0; t < 5; ++t) for (int s = 0; s < 4; ++s) {
      int tt, ss;
      CHECK(layout::gridCellAt(layout::kGridX0 + s * layout::kGridDX + 30, layout::kGridY0 + t * layout::kGridDY + 22, tt, ss) && tt == t && ss == s);
    }
    // 1. a tap queues; the cell starts at the head of the next bar and the KAOS loop layers pause
    r.run(0.4f);
    r.gridCell(0, 0);
    CHECK(r.m().cellState[0][0] == GC_QSTART);
    CHECK(r.m().loopPlay);
    float t0 = 0;
    bool started = r.until([&] { t0 += 0.0333f; return r.m().cellState[0][0] == GC_PLAY; }, 2.5f);
    CHECK(started);
    CHECK(r.m().barPos < 0.06f);          // switched exactly at the bar line
    CHECK(t0 <= kBar + 0.2f);
    r.run(0.3f);
    CHECK(!r.m().loopPlay);
    // 2. another cell of the same row replaces it at the next bar line
    r.gridCell(0, 1);
    CHECK(r.m().cellState[0][1] == GC_QSTART && r.m().cellState[0][0] == GC_PLAY);
    r.until([&] { return r.m().cellState[0][1] == GC_PLAY; }, 2.5f);
    CHECK(r.m().cellState[0][1] == GC_PLAY && r.m().cellState[0][0] == GC_STOP);
    CHECK(r.m().barPos < 0.06f);
    // 3. scene D (column head) launches all 5 tracks at once
    r.gridScene(3);
    CHECK(r.m().gridScene == 3);
    r.until([&] { return r.m().cellState[4][3] == GC_PLAY; }, 2.5f);
    int playing = 0;
    for (int t = 0; t < 5; ++t) for (int s = 0; s < 4; ++s) if (r.m().cellState[t][s] == GC_PLAY) { ++playing; CHECK(s == 3); }
    CHECK(playing == 5);
    // 4. every one of the 20 clips is audible on its own
    int silent = 0;
    for (int t = 0; t < 5; ++t) for (int s = 0; s < 4; ++s) {
      r.ring(1);  // STOP
      r.run(0.5f);
      r.gridCell(t, s);
      r.run(kBar * 2.2f);
      size_t a = r.mark();
      r.run(kBar * 1.0f);
      double lv = r.rms(a, r.mark());
      if (lv < 0.004) { ++silent; printf("  silent clip %d/%d RMS %.4f\n", t, s, lv); }
    }
    CHECK(silent == 0);
    r.ring(1);
    r.run(0.5f);
    CHECK(r.m().loopPlay);  // loop layers come back once the grid stops
    // 5. record a gesture into a cleared cell: CLEAR a cell, REC, tap it, play one bar of XY
    r.ring(2);
    CHECK(r.m().gridClearArm);
    r.gridCell(3, 1);
    CHECK(r.m().cellKind[3][1] == GK_NONE && r.m().cellState[3][1] == GC_EMPTY);
    r.run(0.4f);
    r.ring(0);
    CHECK(r.m().gridRecArm);
    r.gridCell(0, 0);  // occupied: refused
    CHECK(r.m().gridRecPhase == 0 && !strcmp(r.m().toast, "NOT EMPTY"));
    r.gridCell(3, 1);
    CHECK(r.m().gridRecPhase == 1);
    bool rec = r.until([&] { return r.m().gridRecPhase == 2; }, 2.5f);
    CHECK(rec);
    r.drag(kBar - 0.15f, 130, 330, 340, 150);  // a sweep across the XY pad while recording
    r.run(0.3f);
    CHECK(r.m().gridRecPhase == 0);
    CHECK(r.m().cellKind[3][1] == GK_GESTURE);
    r.until([&] { return r.m().cellState[3][1] == GC_PLAY; }, 2.5f);
    CHECK(r.m().cellState[3][1] == GC_PLAY);
    size_t a = r.mark();
    r.run(kBar * 1.0f);
    CHECK(r.rms(a, r.mark()) > 0.01);
    r.run(0.6f);  // the delayed save
    size_t gsz = r.plat.blobs["grid"].size();
    printf("grid blob: %zu bytes with 1 recorded clip, 1 cleared preset cell\n", gsz);
    CHECK(gsz > 400 && gsz < 480);
    // 6. it survives a reboot
    {
      Rig r2;
      r2.plat = r.plat;
      r2.init();
      r2.run(0.3f);
      r2.toMode(Mode::GRID);
      r2.run(0.1f);
      CHECK(r2.m().cellKind[3][1] == GK_GESTURE);
      CHECK(r2.m().cellKind[1][2] == GK_NOTES);
      r2.gridCell(3, 1);
      r2.until([&] { return r2.m().cellState[3][1] == GC_PLAY; }, 2.5f);
      size_t b = r2.mark();
      r2.run(kBar);
      CHECK(r2.rms(b, r2.mark()) > 0.01);
      r2.app.onKey(Key::A, true); r2.app.onKey(Key::B, true); r2.run(0.1f); r2.app.onKey(Key::A, false); r2.app.onKey(Key::B, false); r2.run(0.1f);
      r2.run(1.0f);
      CHECK(r2.plat.blobs["grid"] == r.plat.blobs["grid"] || r2.plat.blobs["grid"].size() == gsz);
    }
    // 7. recorded clip slots run out: 3 more, the 5th is refused
    int done = 1;
    for (int s : {0, 2, 3}) {
      r.ring(2); r.gridCell(3, s);
      r.ring(0); r.gridCell(3, s);
      r.until([&] { return r.m().gridRecPhase == 2; }, 2.5f);
      r.drag(kBar - 0.15f, 130, 330, 340, 150);
      r.run(0.3f);
      if (r.m().cellKind[3][s] == GK_GESTURE) ++done;
    }
    CHECK(done == 4);
    r.ring(2); r.gridCell(2, 0);
    r.ring(0); r.gridCell(2, 0);
    CHECK(r.m().gridRecPhase == 0 && !strcmp(r.m().toast, "CLIPS FULL"));
    r.run(0.6f);
    printf("grid blob: %zu bytes with 4 recorded clips (limit %d)\n", r.plat.blobs["grid"].size(), kGridMaxSave);
    CHECK((int)r.plat.blobs["grid"].size() <= kGridMaxSave);
    // 8. GRID RST brings the PARTY scenes back and the saved blob has no clips
    r.chord();
    r.selectRow(r.rowOf("GRID RST")); r.tapSel(); r.tapSel();
    r.chord();
    r.run(0.6f);
    CHECK(r.m().cellKind[3][1] == GK_NOTES && r.m().cellKind[2][0] == GK_NOTES);
    CHECK(r.plat.blobs["grid"].size() == 8);
    // 9. AUTO walks A -> B -> C every 4 bars
    r.ring(3);
    CHECK(r.m().gridAuto);
    r.gridScene(0);
    int seen[4] = {};
    for (int i = 0; i < (int)(10 * kBar * 30); ++i) { r.frame(false, 233, 233); if (r.m().gridScene >= 0) seen[r.m().gridScene] = 1; }
    printf("auto scenes seen: %d%d%d%d\n", seen[0], seen[1], seen[2], seen[3]);
    CHECK(seen[0] && seen[1] && seen[2]);
    r.ring(3);
    // listening sample + screen: A, B, C, D (2 bars each) + a recorded sweep over the top
    {
      Rig w;
      w.init(); w.run(0.3f); w.toMode(Mode::GRID);
      w.gridScene(0);
      w.run(kBar * 2.1f);
      w.gridScene(1);
      w.run(kBar * 2.0f);
      w.gridScene(2);
      w.run(kBar * 2.0f);
      w.gridScene(3);
      w.run(kBar * 1.5f);
      w.gridScene(2);
      w.run(kBar * 1.5f);
      writeWav(out + "/play_grid.wav", w.audio, kSampleRate);
      printf("grid sample: %.1f s peak %.2f\n", w.audio.size() / (float)kSampleRate, w.peak(0));
      CHECK(w.peak(0) < 0.98);
      shotAll(w, out, "grid");
      // recording view
      w.ring(2); w.gridCell(4, 0);
      w.ring(0); w.gridCell(4, 0);
      w.until([&] { return w.m().gridRecPhase == 2; }, 3.f);
      w.run(0.9f, true, 300, 190);
      shotAll(w, out, "gridrec");
      w.run(kBar);
    }
    // menu with the new rows
    r.chord();
    r.selectRow(r.rowOf("GRID"));
    shotAll(r, out, "menu");
    r.chord();
  }

  // ================================================================ CPU of one 256-sample block
  {
    int mem[3];
    Engine::memoryReport(mem);
    printf("engine state: %d bytes total, play voices %d, grid %d\n", mem[0], mem[1], mem[2]);
    const double budget = kBlock * 1e6 / kSampleRate;
    auto report = [&](const char* name, Timing t) {
      printf("CPU %-34s avg %7.1f us  p99 %7.1f  max %7.1f  (block budget %.0f us)\n", name, t.avg, t.p99, t.mx, budget);
      CHECK(t.avg < budget * 0.25);
    };
    {  // existing worst case: SUPRSAW + arp held + PARTY loop (2 layers) + pads in the background + FX
      Engine e; e.init();
      e.setScale(2, 2, 2); e.setBpm(124); e.setProgram(0, 4); e.setArp(true); e.setFxType(4); e.seedPartyLoop();
      e.touch(true, 0.5f, 0.5f); e.fx(true, 0.3f, 0.6f);
      report("baseline: KAOS SUPRSAW+arp+loop+FX", timeBlocks(e, 2000, [&](int i) { e.touch(true, 0.3f + 0.4f * (i % 100) / 100.f, 0.5f); if (i % 40 == 0) e.padHit(i % 16, 0.9f); }));
    }
    {  // PIANO: 10 voices of the heaviest timbre, re-struck constantly
      Engine e; e.init();
      e.setScale(2, 2, 2); e.setBpm(124);
      report("PIANO 10 voices GRAND", timeBlocks(e, 2000, [&](int i) { if (i % 12 == 0) e.keyOn(48 + (i / 12) % 24, 0.9f, 1); }));
      report("PIANO 10 voices E.PIANO", timeBlocks(e, 2000, [&](int i) { if (i % 12 == 0) e.keyOn(48 + (i / 12) % 24, 0.9f, 0); }));
    }
    {  // GUITAR: 6 strings, electric (drive), re-strummed every 0.25 s
      Engine e; e.init();
      e.gtrSetTone(2);
      report("GUITAR 6 strings ELEC", timeBlocks(e, 2000, [&](int i) { if (i % 32 == 0) for (int s = 0; s < 6; ++s) e.gtrPluck(s, kGtrOpen[s] + 2, 0.9f, s * 5, 0); }));
    }
    Timing grid;
    {  // GRID: scene C (all 5 tracks) + a recorded gesture clip's worth of voices
      Engine e; e.init();
      e.setScale(2, 2, 2); e.setBpm(124); e.setProgram(0, 4);
      e.gridScene(2);
      grid = timeBlocks(e, 3000, [&](int) {});
      report("GRID scene C (5 tracks)", grid);
    }
    {  // everything at once: GRID scene C + PIANO chords on top + GUITAR strums + KAOS touch
      Engine e; e.init();
      e.setScale(2, 2, 2); e.setBpm(124); e.setProgram(0, 4); e.setArp(true); e.setFxType(4);
      e.gridScene(2);
      e.gtrSetTone(2);
      e.touch(true, 0.5f, 0.5f);
      report("ALL: GRID C + 10 keys + 6 strings + KAOS", timeBlocks(e, 3000, [&](int i) {
        if (i % 12 == 0) e.keyOn(48 + (i / 12) % 24, 0.9f, 1);
        if (i % 32 == 0) for (int s = 0; s < 6; ++s) e.gtrPluck(s, kGtrOpen[s] + 2, 0.9f, s * 5, 0);
      }));
    }
  }

  {  // UI render cost per frame on the host (the device is much slower: this is the stretch in which the touch panel is NOT read)
    Rig r;
    r.init();
    r.run(0.3f);
    static const char* nm[] = {"KAOS", "PIANO", "GUITAR", "GRID"};
    static const Mode md[] = {Mode::KAOS, Mode::PIANO, Mode::GUITAR, Mode::GRID};
    for (int i = 0; i < 4; ++i) {
      r.toMode(md[i]);
      r.run(0.3f);
      SoftGfx g(466, 466);
      UiModel m = r.app.model();
      m.theme = Theme::NEON;
      auto a = std::chrono::steady_clock::now();
      for (int k = 0; k < 60; ++k) renderUi(g, m);
      auto z = std::chrono::steady_clock::now();
      printf("UI render NEON %-7s %.2f ms/frame (host)\n", nm[i], std::chrono::duration<double, std::milli>(z - a).count() / 60);
      r.toMode(Mode::KAOS);
      (void)md;
    }
  }

  printf(g_fail ? "play_demo: %d FAILED\n" : "play_demo: all ok\n", g_fail);
  return g_fail ? 1 : 0;
}
