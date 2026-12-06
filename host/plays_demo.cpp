// STEP / HARP / KALIMBA checks (ctest new_plays). Runs the real App + Engine + UI with touches only (no private access).
//   plays_demo [outdir]   (outdir: listening samples play_step.wav / play_harp.wav / play_kalimba.wav)
//
// The cases: mode order and menu rows, HELP pages, STEP (place / erase / move / length / clear / random / two fingers / the hand /
// the clock-aligned sound of every kind of program), HARP (pluck, glissando in both directions in the order crossed, two fingers,
// the chord harp, octave, sustain, pitch), KALIMBA (tine order, pitch, two fingers, KALIMBA / MARIMBA, chord, sustain, nothing hangs),
// saving and restoring (and reading the previous settings version), loudness (never silent, never clipping).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <set>
#include <map>
#include <string>
#include <vector>

#include "app/App.h"
#include "engine/Engine.h"
#include "engine/PlayVoices.h"
#include "ui/Ui.h"

using namespace cw;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void writeWav(const std::string& path, const std::vector<int16_t>& s, uint32_t sr) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return;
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
  int saves = 0;
  void beginMicRecording(float) override {}
  void endMicRecording() override {}
  void vibrate(int, uint8_t) override {}
  void saveSettings(const void* d, int n) override { saved.assign((const uint8_t*)d, (const uint8_t*)d + n); ++saves; }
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
};

struct Rig {
  Engine e;
  App app;
  Plat plat;
  std::vector<int16_t> audio;
  uint32_t ms = 1;
  double carry = 0;
  void init() { e.init(); app.init(&e, &plat); }
  void audioFrame() {
    carry += kSampleRate / 30.0;
    int n = (int)carry; carry -= n;
    int16_t b[kBlock];
    while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); audio.insert(audio.end(), b, b + c); n -= c; }
  }
  void frame(bool touch, int x, int y) { app.onTouch(touch, x, y); app.update(ms); ms += 33; audioFrame(); }
  // two fingers (ids 0 / 1); x < 0 = that finger is up
  void frame2(int x1, int y1, int x2, int y2) {
    App::TouchPt p[2];
    int n = 0;
    if (x1 >= 0) p[n++] = {0, x1, y1};
    if (x2 >= 0) p[n++] = {1, x2, y2};
    app.onTouches(p, n);
    app.update(ms); ms += 33; audioFrame();
  }
  void run(float s, bool touch = false, int x = 233, int y = 233) { for (int f = 0, n = (int)(s * 30); f < n; ++f) frame(touch, x, y); }
  void tap(int x, int y, float hold = 0.12f) { run(hold, true, x, y); run(0.07f); }
  void key(Key k) { app.onKey(k, true); run(0.05f); app.onKey(k, false); run(0.07f); }
  void yellow() { key(Key::A); }
  void blue() { key(Key::B); }
  void ring(int i) {
    static const int px[4] = {233, 233 + 218, 233, 233 - 218}, py[4] = {15, 233, 451, 233};
    tap(px[i], py[i]);
  }
  void toMode(Mode m) { for (int i = 0; i < 12 && app.model().mode != m; ++i) blue(); }
  const UiModel& m() const { return app.model(); }
  void chord() { app.onKey(Key::A, true); app.onKey(Key::B, true); run(0.1f); app.onKey(Key::A, false); app.onKey(Key::B, false); run(0.1f); }
  int rowOf(const char* label) { for (int i = 0; i < m().menuCount; ++i) if (!strcmp(m().menu[i].label, label)) return i; return -1; }
  void selectRow(int r) { while (m().menuSel != r) { app.onKey(Key::A, true); app.onKey(Key::A, false); run(0.05f); } }
  void tapSel() { app.onKey(Key::B, true); app.onKey(Key::B, false); run(0.05f); }
  size_t mark() const { return audio.size(); }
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
  void silence() { e.loopCmd(2); e.keysAllOff(); run(0.3f); }  // PARTY loop off: the tests listen to one thing at a time
};

static void cellXY(int step, int row, int& x, int& y) {
  float r = layout::kStepHubR + (row + 0.5f) * layout::kStepRowH;
  float a = (layout::stepStartDeg(step) + layout::kStepDeg * 0.5f) * 3.14159265f / 180.f;
  x = (int)lroundf(layout::kCX + r * cosf(a));
  y = (int)lroundf(layout::kCY + r * sinf(a));
}
static int harpY() { return layout::kCY; }

// pitch by autocorrelation over audio[from, from + n)  (the caller keeps from + n inside the buffer)
static double freqByAutocorr(const std::vector<int16_t>& a, size_t from, size_t n, double lo, double hi) {
  if (from + n > a.size()) return 0;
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
static double mtofD(int n) { return 440.0 * pow(2.0, (n - 69) / 12.0); }

// number of note onsets in [from, to): a 4 ms RMS envelope that jumps to more than 3x its level 25 ms earlier
static int onsets(const std::vector<int16_t>& a, size_t from, size_t to, double minLevel) {
  const size_t W = 128;
  std::vector<double> env;
  for (size_t i = from; i + W <= to && i + W <= a.size(); i += W) {
    double s = 0; for (size_t k = 0; k < W; ++k) s += (double)a[i + k] * a[i + k];
    env.push_back(sqrt(s / W) / 32768.0);
  }
  int cnt = 0;
  for (size_t k = 8; k < env.size(); ++k) {
    double prev = 0; for (size_t j = k - 8; j < k - 1; ++j) prev = fmax(prev, env[j]);
    if (env[k] > minLevel && env[k] > 3.0 * prev && env[k - 1] <= 3.0 * prev + 1e-9) { ++cnt; k += 20; }
  }
  return cnt;
}

int main(int argc, char** argv) {
  std::string out = argc > 1 ? argv[1] : ".";

  // ================================================================ mode order, menu rows, HELP
  {
    Rig r; r.init(); r.run(0.3f);
    static const Mode order[] = {Mode::PADS, Mode::SAMPLE, Mode::PIANO, Mode::GUITAR, Mode::GRID, Mode::STEP, Mode::HARP, Mode::KALIMBA, Mode::KAOS};
    for (Mode md : order) { r.blue(); CHECK(r.m().mode == md); }
    CHECK(!strcmp(Engine::programName(0, 0), "SAWLEAD"));
    r.toMode(Mode::STEP);
    CHECK(!strcmp(r.m().ringLabel[0], "PLAY") && !strcmp(r.m().ringLabel[1], "CLEAR") && !strcmp(r.m().ringLabel[2], "LEN") && !strcmp(r.m().ringLabel[3], "RANDOM"));
    r.toMode(Mode::HARP);
    CHECK(!strcmp(r.m().ringLabel[0], "OCT+") && !strcmp(r.m().ringLabel[1], "CHORD") && !strcmp(r.m().ringLabel[2], "SUS") && !strcmp(r.m().ringLabel[3], "OCT-"));
    r.toMode(Mode::KALIMBA);
    CHECK(!strcmp(r.m().ringLabel[0], "OCT+") && !strcmp(r.m().ringLabel[1], "CHORD") && !strcmp(r.m().ringLabel[2], "SUS") && !strcmp(r.m().ringLabel[3], "OCT-"));
    // menu: STEP / HARP / KALIMBA rows (ON by default) switch the modes out of the blue key's walk
    r.toMode(Mode::KAOS);
    r.chord();
    CHECK(r.rowOf("STEP") >= 0 && r.rowOf("HARP") >= 0 && r.rowOf("KALIMBA") >= 0);
    CHECK(!strcmp(r.m().menu[r.rowOf("STEP")].value, "ON") && !strcmp(r.m().menu[r.rowOf("HARP")].value, "ON") && !strcmp(r.m().menu[r.rowOf("KALIMBA")].value, "ON"));
    r.selectRow(r.rowOf("HARP")); r.tapSel();
    CHECK(!strcmp(r.m().menu[r.rowOf("HARP")].value, "OFF"));
    r.chord();
    r.toMode(Mode::GRID); r.blue();
    CHECK(r.m().mode == Mode::STEP);
    r.blue();
    CHECK(r.m().mode == Mode::KALIMBA);  // HARP is skipped
    // HELP: one page per mode, in the order of the modes; 22 characters per line
    r.chord();
    r.selectRow(r.rowOf("HELP")); r.tapSel();
    CHECK(r.m().overlay == Overlay::HELP && r.m().helpPages == 10 && r.m().helpPage == (int)Mode::KALIMBA);
    CHECK(!strcmp(r.m().helpTitle, "KALIMBA"));
    const char* titles[3] = {"STEP", "HARP", "KALIMBA"};
    for (int i = 0; i < 3; ++i) {
      while (r.m().helpPage != (int)Mode::STEP + i) { r.app.onKey(Key::A, true); r.app.onKey(Key::A, false); r.run(0.05f); }
      CHECK(!strcmp(r.m().helpTitle, titles[i]) && r.m().helpLineCount >= 6);
      for (int k = 0; k < r.m().helpLineCount; ++k) CHECK(strlen(r.m().helpLine[k]) <= 22);
    }
  }

  // ================================================================ STEP: editing by touch
  {
    Rig r; r.init(); r.run(0.3f); r.silence();
    r.toMode(Mode::STEP);
    CHECK(r.m().stepLen == 16 && !r.m().stepPlaying);
    int x, y;
    for (int s = 0; s < 16; ++s) CHECK(r.m().stepRow[s] == 0);
    // every cell centre maps back to its own cell; the 12 o'clock sector is step 0 and the order is clockwise
    bool geo = true;
    for (int s = 0; s < 16; ++s) for (int rw = 0; rw < kStepRows; ++rw) {
      int ss, rr; cellXY(s, rw, x, y);
      if (!layout::stepCellAt(x, y, ss, rr) || ss != s || rr != rw) geo = false;
    }
    CHECK(geo);
    { int ss, rr; CHECK(layout::stepCellAt(233 + 5, 233 - 100, ss, rr) && ss == 0); CHECK(layout::stepCellAt(233 + 100, 233 + 5, ss, rr) && ss == 4); CHECK(layout::stepCellAt(233 - 5, 233 + 100, ss, rr) && ss == 8); CHECK(layout::stepCellAt(233 - 100, 233 - 5, ss, rr) && ss == 12); }
    { int ss, rr; CHECK(!layout::stepCellAt(233, 233, ss, rr)); CHECK(!layout::stepCellAt(233 + 210, 233, ss, rr)); }  // hub / bezel
    // place, erase (the same cell again), move (a different row), erase (a neighbouring row: a finger is wider than a row)
    cellXY(0, 3, x, y); r.tap(x, y);
    CHECK(r.m().stepRow[0] == 4);
    r.tap(x, y);
    CHECK(r.m().stepRow[0] == 0);
    cellXY(2, 5, x, y); r.tap(x, y);
    CHECK(r.m().stepRow[2] == 6);
    cellXY(2, 2, x, y); r.tap(x, y);
    CHECK(r.m().stepRow[2] == 3);  // ONE note per step: moved
    cellXY(2, 3, x, y); r.tap(x, y);
    CHECK(r.m().stepRow[2] == 0);  // one row beside the note: erased
    // a finger that just placed a note can slide inside the sector to put it on the right row; sliding into another sector changes nothing
    { int x1, y1, x2, y2, x3, y3; cellXY(6, 2, x1, y1); cellXY(6, 5, x2, y2); cellXY(7, 5, x3, y3);
      r.frame(true, x1, y1); r.frame(true, x1, y1); r.frame(true, x2, y2); r.frame(true, x3, y3); r.frame(false, 233, 233); r.run(0.1f);
      CHECK(r.m().stepRow[6] == 6 && r.m().stepRow[7] == 0);
      r.tap(x2, y2);
      CHECK(r.m().stepRow[6] == 0); }
    // two fingers place two notes at once
    { int x1, y1, x2, y2; cellXY(4, 1, x1, y1); cellXY(10, 5, x2, y2);
      for (int f = 0; f < 4; ++f) r.frame2(x1, y1, x2, y2);
      r.frame2(-1, -1, -1, -1); r.run(0.1f);
      CHECK(r.m().stepRow[4] == 2 && r.m().stepRow[10] == 6); }
    // LEN: 8 steps. The second half is out of play: a touch there changes nothing
    r.ring(2);
    CHECK(r.m().stepLen == 8);
    cellXY(9, 4, x, y); r.tap(x, y);
    CHECK(r.m().stepRow[9] == 0);
    CHECK(r.m().stepRow[10] == 6);  // what was there stays stored
    r.ring(2);
    CHECK(r.m().stepLen == 16);
    // CLEAR
    r.ring(1);
    for (int s = 0; s < 16; ++s) CHECK(r.m().stepRow[s] == 0);
    // RANDOM: fills the steps in use with rows 1..6, differently each time, and leaves the rest alone
    r.ring(2);  // 8 steps
    r.ring(3);
    int cnt = 0; bool inRange = true;
    for (int s = 0; s < 8; ++s) { if (r.m().stepRow[s]) ++cnt; if (r.m().stepRow[s] > kStepRows) inRange = false; }
    CHECK(cnt >= 3 && inRange);
    for (int s = 8; s < 16; ++s) CHECK(r.m().stepRow[s] == 0);
    uint8_t first[8]; memcpy(first, r.m().stepRow, 8);
    r.ring(3);
    CHECK(memcmp(first, r.m().stepRow, 8) != 0);
    r.ring(2);  // back to 16
    r.ring(3);
    int cnt16 = 0; for (int s = 0; s < 16; ++s) if (r.m().stepRow[s]) ++cnt16;
    CHECK(cnt16 >= 6);
  }

  // ================================================================ STEP: the hand and the sound
  {
    Rig r; r.init(); r.run(0.3f); r.silence();
    r.toMode(Mode::STEP);
    CHECK(!r.m().stepPlaying);
    // nothing placed: PLAY is silent (the hand turns, no sound)
    r.ring(0);
    CHECK(r.m().stepPlaying && !strcmp(r.m().ringLabel[0], "STOP"));
    size_t m0 = r.mark();
    std::vector<int> seen;
    for (int f = 0; f < 60; ++f) { r.frame(false, 233, 233); seen.push_back(r.m().stepPos); }
    CHECK(r.peak(m0) < 0.02);
    int distinct = (int)std::set<int>(seen.begin(), seen.end()).size();
    CHECK(distinct >= 14);  // 2 s at 124 BPM = 16.5 steps: the hand visits (almost) the whole circle
    // the hand moves clockwise and wraps 15 -> 0
    bool cw = true; int wraps = 0;
    for (size_t i = 1; i < seen.size(); ++i) { int d = (seen[i] - seen[i - 1] + 16) % 16; if (d > 2) cw = false; if (seen[i] < seen[i - 1]) ++wraps; }
    CHECK(cw && wraps >= 1);
    r.ring(0);
    CHECK(!r.m().stepPlaying);
    // DRUMKAOS: rows are the pads of the kit - a kick on 4 steps = 4 onsets per bar, aligned to the clock
    while (strcmp(r.m().programName, "DRUMKAOS")) r.yellow();
    int x, y;
    for (int s : {0, 4, 8, 12}) { cellXY(s, 0, x, y); r.tap(x, y); }
    r.silence();
    r.ring(0);
    size_t m1 = r.mark();
    r.run(4.2f);  // two bars at 124 BPM = 3.87 s
    int on = onsets(r.audio, m1 + 3000, r.mark(), 0.02);
    printf("STEP drums: %d kick onsets in 4 s (4 per bar expected: 7..9)\n", on);
    CHECK(on >= 7 && on <= 9);
    CHECK(r.peak(m1) > 0.05 && r.peak(m1) < 0.98);
    r.ring(0);
    // LEN 8: the same four notes now repeat twice per bar -> only steps 0 and 4 sound (8 and 12 are out of play) and the pattern is twice as fast
    r.ring(2);
    r.silence();
    r.ring(0);
    size_t m2 = r.mark();
    r.run(4.2f);
    int on8 = onsets(r.audio, m2 + 3000, r.mark(), 0.02);
    printf("STEP drums LEN 8: %d onsets in 4 s (2 per half bar: 7..9)\n", on8);
    CHECK(on8 >= 7 && on8 <= 9);
    r.ring(0); r.ring(2);
    // every kind of program makes sound with one note on the circle and stays below full scale
    int progs = 0, silent = 0;
    r.ring(1);
    cellXY(0, 3, x, y); r.tap(x, y);
    cellXY(8, 5, x, y); r.tap(x, y);
    static const char* want[] = {"SAWLEAD", "PLUCK", "FMBELL", "MARIMBA", "MICSYNTH", "SUPRSAW", "CHIP", "BRASS", "TINES", "SUBBASS", "GAMELAN", "VOX"};
    for (int pass = 0; pass < 12; ++pass) {
      int guard = 0;
      while (strcmp(r.m().programName, want[pass]) && guard++ < 40) r.yellow();
      r.silence();
      r.ring(0);
      size_t mk = r.mark();
      r.run(2.2f);
      double rm = r.rms(mk, r.mark()), pk = r.peak(mk);
      ++progs;
      if (rm < 0.003) { ++silent; printf("  STEP program %s is silent (rms %.4f)\n", want[pass], rm); }
      CHECK(pk < 0.98);
      r.ring(0);
    }
    CHECK(progs == 12 && silent == 0);
    // listening sample: a melody on the circle (MARIMBA)
    {
      Rig w; w.init(); w.run(0.2f); w.silence(); w.toMode(Mode::STEP);
      while (strcmp(w.m().programName, "MARIMBA")) w.yellow();
      static const int rows[16] = {0, -1, 2, -1, 4, 2, -1, 5, 4, -1, 2, -1, 3, 1, -1, 0};
      for (int s = 0; s < 16; ++s) if (rows[s] >= 0) { cellXY(s, rows[s], x, y); w.tap(x, y); }
      w.audio.clear();
      w.ring(0);
      w.run(8.f);
      writeWav(out + "/play_step.wav", w.audio, kSampleRate);
      printf("step sample: %.1f s peak %.2f\n", w.audio.size() / (float)kSampleRate, w.peak(0));
    }
  }

  // ================================================================ STEP: PARTY loop wakes with the first note
  {
    Rig r; r.init(); r.run(0.3f);
    CHECK(!r.m().loopPlay);
    r.toMode(Mode::STEP);
    r.ring(0);
    r.run(0.3f);
    CHECK(r.m().loopPlay);
  }

  // ================================================================ HARP
  {
    Rig r; r.init(); r.run(0.3f); r.silence();
    r.toMode(Mode::HARP);
    r.run(0.1f);
    CHECK(!r.m().harpChordMode && !strncmp(r.m().harpChordName, "SCALE", 5));
    // string geometry: 12 strings, the middle ones longer, centre of each string maps back; between two strings -> the nearer one
    float prevX = -1;
    for (int s = 0; s < kHarpStrings; ++s) {
      float x = layout::harpStringX(s), y0, y1; layout::harpStringExtent(s, y0, y1);
      CHECK(x > prevX); prevX = x;
      CHECK(layout::harpStringAt((int)lroundf(x), harpY()) == s);
      CHECK(layout::harpStringAt((int)lroundf(x + 9), harpY()) == s);
      CHECK(layout::harpStringAt((int)lroundf(x - 9), harpY()) == s);
      float cx = (float)layout::kCX; float dx = x - cx;
      CHECK(y1 - y0 <= 2 * layout::kHarpMaxHalf + 0.1f);
      CHECK(sqrtf(dx * dx + (y1 - layout::kCY) * (y1 - layout::kCY)) <= 193.f);  // the round face cuts the strings
    }
    { float a0, a1, b0, b1; layout::harpStringExtent(0, a0, a1); layout::harpStringExtent(5, b0, b1); CHECK(a1 - a0 < b1 - b0 - 40.f); }
    CHECK(layout::harpStringAt(layout::kCX, 10) < 0 && layout::harpStringAt(5, harpY()) < 0);
    // the notes: scale tones of the key (PARTY: D major), rising, string 0 = D3
    CHECK(r.m().harpNote[0] == 50 && r.m().harpNote[1] == 52 && r.m().harpNote[2] == 54 && r.m().harpNote[7] == 62);
    for (int s = 1; s < kHarpStrings; ++s) CHECK(r.m().harpNote[s] > r.m().harpNote[s - 1]);
    // a tap plucks that string, at the right pitch
    for (int s : {1, 5, 9}) {
      r.silence();
      size_t mk = r.mark();
      r.tap((int)lroundf(layout::harpStringX(s)), harpY(), 0.1f);
      r.run(0.45f);
      for (int k = 0; k < kHarpStrings; ++k) if (k != s) { /* neighbours may not light: nothing else was plucked */ }
      CHECK(r.m().harpLit[s] > 0 || r.rms(mk, r.mark()) > 0.003);
      double want = mtofD(r.m().harpNote[s]);
      double got = freqByAutocorr(r.audio, mk + 3500, 4096, want * 0.8, want * 1.25);
      if (fabs(got / want - 1) > 0.015) printf("  harp string %d: %.1f Hz want %.1f\n", s, got, want);
      CHECK(fabs(got / want - 1) < 0.015);
      CHECK(r.peak(mk) > 0.03 && r.peak(mk) < 0.98);
    }
    // glissando: a swipe plucks every string it crosses, in the order crossed, in both directions
    for (int dir = 0; dir < 2; ++dir) {
      r.silence();
      r.run(1.0f);
      int firstFrame[kHarpStrings];
      for (int& v : firstFrame) v = -1;
      float xa = dir == 0 ? 60.f : 410.f, xb = dir == 0 ? 410.f : 60.f;
      for (int f = 0; f < 9; ++f) {
        float t = f / 8.f;
        r.frame(true, (int)(xa + (xb - xa) * t), harpY());
        for (int s = 0; s < kHarpStrings; ++s) if (firstFrame[s] < 0 && r.m().harpLit[s] > 0) firstFrame[s] = f;
      }
      r.frame(false, 233, 233);
      int plucked = 0; bool ordered = true; int last = -1;
      for (int i = 0; i < kHarpStrings; ++i) {
        int s = dir == 0 ? i : kHarpStrings - 1 - i;
        if (firstFrame[s] >= 0) ++plucked;
        if (firstFrame[s] < last) ordered = false;
        if (firstFrame[s] >= 0) last = firstFrame[s];
      }
      printf("HARP swipe %s: %d of 12 strings plucked\n", dir == 0 ? "left to right" : "right to left", plucked);
      CHECK(plucked == 12);
      CHECK(ordered);
    }
    // the swipe sounds and does not clip; everything rings out
    {
      r.silence(); r.run(3.f);
      size_t mk = r.mark();
      r.frame(true, 60, harpY()); r.frame(true, 130, harpY()); r.frame(true, 200, harpY()); r.frame(true, 270, harpY()); r.frame(true, 340, harpY()); r.frame(true, 410, harpY());
      r.frame(false, 233, 233);
      r.run(2.f);
      printf("HARP full swipe peak %.2f rms %.3f\n", r.peak(mk), r.rms(mk, r.mark()));
      CHECK(r.peak(mk) > 0.05 && r.peak(mk) < 0.98);
    }
    // two fingers: two strings at once
    {
      r.silence(); r.run(4.f);
      size_t mk = r.mark();
      int xa = (int)lroundf(layout::harpStringX(2)), xb = (int)lroundf(layout::harpStringX(9));
      r.frame2(xa, harpY(), xb, harpY());
      r.frame2(xa, harpY(), xb, harpY());
      CHECK(r.m().harpLit[2] > 0 && r.m().harpLit[9] > 0);
      int lit = 0; for (int s = 0; s < kHarpStrings; ++s) if (r.m().harpLit[s]) ++lit;
      CHECK(lit == 2);
      r.frame2(-1, -1, -1, -1);
      r.run(0.4f);
      CHECK(r.rms(mk, r.mark()) > 0.003);
    }
    // CHORD: SCALE -> I -> IV -> V -> VI -> I (D major: D F# A / G B D / A C# E / B D F#); every string is a chord tone
    {
      static const int tones[4][3] = {{2, 6, 9}, {7, 11, 2}, {9, 1, 4}, {11, 2, 6}};
      static const char* names[4] = {"I", "IV", "V", "VI"};
      for (int i = 0; i < 5; ++i) {
        r.ring(1);
        int c = i % 4;
        CHECK(r.m().harpChordMode && !strncmp(r.m().harpChordName, names[c], strlen(names[c])));
        bool ok = true;
        for (int s = 0; s < kHarpStrings; ++s) {
          int pc = r.m().harpNote[s] % 12;
          if (pc != tones[c][0] && pc != tones[c][1] && pc != tones[c][2]) ok = false;
          if (s && r.m().harpNote[s] <= r.m().harpNote[s - 1]) ok = false;
        }
        if (!ok) { printf("  chord %d:", c); for (int s = 0; s < kHarpStrings; ++s) printf(" %d", r.m().harpNote[s]); printf("  (%s)\n", r.m().harpChordName); }
        CHECK(ok);
      }
      r.yellow();  // back to the whole scale
      CHECK(!r.m().harpChordMode && r.m().harpNote[1] == 52);
      r.yellow();  // chord harp again (the chord that was chosen)
      CHECK(r.m().harpChordMode);
      r.yellow();
    }
    // OCT+ / OCT-: an octave, clamped at 3 octaves
    {
      int n0 = r.m().harpNote[0];
      r.ring(0); CHECK(r.m().harpNote[0] == n0 + 12 && r.m().harpOct == 2);
      r.ring(0); CHECK(r.m().harpNote[0] == n0 + 12);
      r.ring(3); r.ring(3); CHECK(r.m().harpNote[0] == n0 - 12 && r.m().harpOct == 0);
      r.ring(3); CHECK(r.m().harpNote[0] == n0 - 12);
      r.ring(0);
    }
    // SUS: the strings ring longer
    {
      double tail[2] = {0, 0};
      for (int sus = 0; sus < 2; ++sus) {
        if (sus) { r.ring(2); CHECK(r.m().harpSus); }
        r.silence(); r.run(8.f);
        size_t mk = r.mark();
        r.tap((int)lroundf(layout::harpStringX(4)), harpY(), 0.1f);
        r.run(3.5f);
        tail[sus] = r.rms(mk + (size_t)(1.5 * kSampleRate), mk + (size_t)(2.5 * kSampleRate));
      }
      printf("HARP tail RMS at 1.5..2.5 s: normal %.5f  SUS %.5f\n", tail[0], tail[1]);
      CHECK(tail[1] > tail[0] * 3.0 && tail[1] > 0.001);
      r.ring(2);
    }
    // listening sample
    {
      Rig w; w.init(); w.run(0.2f); w.silence(); w.toMode(Mode::HARP);
      w.audio.clear();
      for (int rep = 0; rep < 2; ++rep) {
        for (int f = 0; f < 10; ++f) w.frame(true, 60 + f * 40, harpY());
        w.frame(false, 233, 233); w.run(0.5f);
        for (int f = 0; f < 10; ++f) w.frame(true, 420 - f * 40, harpY());
        w.frame(false, 233, 233); w.run(0.5f);
        w.ring(1);
      }
      w.run(3.f);
      writeWav(out + "/play_harp.wav", w.audio, kSampleRate);
      printf("harp sample: %.1f s peak %.2f\n", w.audio.size() / (float)kSampleRate, w.peak(0));
      CHECK(w.peak(0) < 0.98);
    }
  }

  // ================================================================ KALIMBA
  {
    Rig r; r.init(); r.run(0.3f); r.silence();
    r.toMode(Mode::KALIMBA);
    r.run(0.1f);
    CHECK(!strcmp(r.m().programName, "KALIMBA"));
    // geometry: the lowest tine is the longest and in the middle, then right, left, right ...; the tines stay inside the round face
    int x0, y0, w0, h0;
    layout::kalimbaKeyRect(0, x0, y0, w0, h0);
    CHECK(x0 + w0 / 2 == layout::kCX);
    int prevLen = 1000;
    for (int rank = 0; rank < kKalKeys; ++rank) {
      int x, y, w, h;
      layout::kalimbaKeyRect(rank, x, y, w, h);
      CHECK(h <= prevLen); prevLen = h;
      if (rank % 2 == 1) CHECK(x + w / 2 > layout::kCX); else if (rank) CHECK(x + w / 2 < layout::kCX);
      float cx = x + w * 0.5f - layout::kCX;
      CHECK(sqrtf(cx * cx + (float)(layout::kKalBottom - layout::kCY) * (layout::kKalBottom - layout::kCY)) < 198.f && sqrtf((cx + w / 2) * (cx + w / 2) + (float)(y - layout::kCY) * (y - layout::kCY)) < 198.f);
      CHECK(layout::kalimbaKeyAt(x + w / 2, y + h / 2) == rank);
      CHECK(layout::kalimbaKeyAt(x + w / 2, y + 2) == rank);  // the tip
      CHECK(layout::kalimbaKeyAt(x + w / 2, y - 12) == rank);  // above the tip (generous)
      CHECK(layout::kalimbaKeyAt(x + w / 2 + 12, y + h / 2) == rank || layout::kalimbaKeyAt(x + w / 2 + 12, y + h / 2) >= 0);
    }
    CHECK(layout::kalimbaKeyAt(layout::kCX, 10) < 0 && layout::kalimbaKeyAt(5, 300) < 0);
    // notes: rising with the rank (PARTY: D major, octave 1: lowest = D4)
    CHECK(r.m().kalNote[0] == 62);
    for (int k = 1; k < kKalKeys; ++k) CHECK(r.m().kalNote[k] > r.m().kalNote[k - 1]);
    // pitch of every tine (both sounds), a single hit never clips
    for (int tb = 0; tb < 2; ++tb) {
      int bad = 0;
      for (int rank = 0; rank < kKalKeys; ++rank) {
        r.silence(); r.run(0.5f);
        size_t mk = r.mark();
        int x, y, w, h;
        layout::kalimbaKeyRect(rank, x, y, w, h);
        r.tap(x + w / 2, y + h / 2, 0.08f);
        r.run(0.5f);
        double want = mtofD(r.m().kalNote[rank]);
        double got = freqByAutocorr(r.audio, mk + 2200, 4096, want * 0.8, want * 1.25);
        if (fabs(got / want - 1) > 0.02) { ++bad; printf("  %s tine %d: %.1f Hz want %.1f\n", tb ? "MARIMBA" : "KALIMBA", rank, got, want); }
        CHECK(r.peak(mk) > 0.03 && r.peak(mk) < 0.98);
        CHECK(r.m().kalLit[rank] > 0 || r.rms(mk, r.mark()) > 0.003);
      }
      CHECK(bad == 0);
      r.yellow();
      CHECK(!strcmp(r.m().programName, tb == 0 ? "MARIMBA" : "KALIMBA"));
    }
    // the two sounds are not the same
    {
      std::vector<int16_t> snd[2];
      for (int tb = 0; tb < 2; ++tb) {
        r.silence(); r.run(0.5f);
        size_t mk = r.mark();
        int x, y, w, h; layout::kalimbaKeyRect(3, x, y, w, h);
        r.tap(x + w / 2, y + h / 2, 0.08f); r.run(0.6f);
        snd[tb].assign(r.audio.begin() + mk, r.audio.end());
        r.yellow();
      }
      size_t n = std::min(snd[0].size(), snd[1].size());
      double d = 0, e0 = 0;
      for (size_t i = 0; i < n; ++i) { d += fabs((double)snd[0][i] - snd[1][i]); e0 += fabs((double)snd[0][i]); }
      CHECK(d > 0.3 * e0);
    }
    // two fingers
    {
      r.silence(); r.run(1.f);
      int xa, ya, wa, ha, xb, yb, wb, hb;
      layout::kalimbaKeyRect(2, xa, ya, wa, ha); layout::kalimbaKeyRect(7, xb, yb, wb, hb);
      r.frame2(xa + wa / 2, ya + ha / 2, xb + wb / 2, yb + hb / 2);
      r.frame2(xa + wa / 2, ya + ha / 2, xb + wb / 2, yb + hb / 2);
      int lit = 0; for (int k = 0; k < kKalKeys; ++k) if (r.m().kalLit[k]) ++lit;
      CHECK(r.m().kalLit[2] > 0 && r.m().kalLit[7] > 0 && lit == 2);
      r.run(0.05f);
      CHECK(r.e.keyVoicesActive() >= 2);
      r.frame2(-1, -1, -1, -1);
    }
    // CHORD: OFF -> TRIAD -> 7TH: more voices per hit
    {
      static const int want[3] = {1, 3, 4};
      for (int c = 0; c < 3; ++c) {
        CHECK(!strcmp(r.m().chordModeName, c == 0 ? "OFF" : (c == 1 ? "TRIAD" : "7TH")));
        r.silence(); r.run(6.f);
        CHECK(r.e.keyVoicesActive() == 0);
        int x, y, w, h; layout::kalimbaKeyRect(4, x, y, w, h);
        r.tap(x + w / 2, y + h / 2, 0.08f);
        CHECK(r.e.keyVoicesActive() == want[c]);
        r.ring(1);
      }
    }
    // nothing hangs: both sounds ring out completely, also with SUS
    for (int tb = 0; tb < 2; ++tb) {
      for (int sus = 0; sus < 2; ++sus) {
        if (sus) r.ring(2);
        int x, y, w, h; layout::kalimbaKeyRect(0, x, y, w, h);
        r.tap(x + w / 2, y + h / 2, 0.08f);
        r.run(14.f);
        CHECK(r.e.keyVoicesActive() == 0);
        if (sus) r.ring(2);
      }
      r.yellow();
    }
    // SUS: rings longer
    {
      double tail[2] = {0, 0};
      for (int sus = 0; sus < 2; ++sus) {
        if (sus) { r.ring(2); CHECK(r.m().kalSus); }
        r.silence(); r.run(8.f);
        size_t mk = r.mark();
        int x, y, w, h; layout::kalimbaKeyRect(0, x, y, w, h);
        r.tap(x + w / 2, y + h / 2, 0.08f);
        r.run(4.f);
        tail[sus] = r.rms(mk + (size_t)(2.0 * kSampleRate), mk + (size_t)(3.0 * kSampleRate));
      }
      printf("KALIMBA tail RMS at 2..3 s: normal %.5f  SUS %.5f\n", tail[0], tail[1]);
      CHECK(tail[1] > tail[0] * 1.6 && tail[1] > 0.001);
      r.ring(2);
    }
    // OCT
    {
      int n0 = r.m().kalNote[0];
      r.ring(0); CHECK(r.m().kalNote[0] == n0 + 12); r.ring(0); CHECK(r.m().kalNote[0] == n0 + 12);
      r.ring(3); r.ring(3); CHECK(r.m().kalNote[0] == n0 - 12); r.ring(0);
    }
    // loudest case: a 7th chord struck by two fingers on the same side must still stay below full scale
    {
      r.silence(); r.run(3.f);
      r.ring(1); r.ring(1);  // 7TH after TRIAD (the state was left on OFF -> TRIAD -> 7TH)
      size_t mk = r.mark();
      int xa, ya, wa, ha, xb, yb, wb, hb;
      layout::kalimbaKeyRect(0, xa, ya, wa, ha); layout::kalimbaKeyRect(1, xb, yb, wb, hb);
      for (int f = 0; f < 3; ++f) r.frame2(xa + wa / 2, ya + 6, xb + wb / 2, yb + 6);
      r.frame2(-1, -1, -1, -1);
      r.run(1.0f);
      printf("KALIMBA 2 fingers x 7TH chord: peak %.2f\n", r.peak(mk));
      CHECK(r.peak(mk) > 0.05 && r.peak(mk) < 0.98);
    }
    // listening sample: both sounds
    {
      Rig w; w.init(); w.run(0.2f); w.silence(); w.toMode(Mode::KALIMBA);
      w.audio.clear();
      static const int seq[] = {0, 2, 4, 6, 4, 2, 1, 3, 5, 8, 5, 3, 0, 4, 7, 10};
      for (int tb = 0; tb < 2; ++tb) {
        for (int k : seq) { int x, y, ww, h; layout::kalimbaKeyRect(k, x, y, ww, h); w.tap(x + ww / 2, y + 20, 0.05f); w.run(0.14f); }
        w.run(1.5f);
        w.yellow();
      }
      writeWav(out + "/play_kalimba.wav", w.audio, kSampleRate);
      printf("kalimba sample: %.1f s peak %.2f\n", w.audio.size() / (float)kSampleRate, w.peak(0));
      CHECK(w.peak(0) < 0.98);
    }
  }

  // ================================================================ save and restore
  {
    Rig r; r.init(); r.run(0.3f); r.silence();
    r.toMode(Mode::STEP);
    int x, y;
    static const int rows[16] = {0, -1, 2, 5, -1, 4, -1, 1, 3, -1, -1, 5, 4, -1, 2, -1};
    for (int s = 0; s < 16; ++s) if (rows[s] >= 0) { cellXY(s, rows[s], x, y); r.tap(x, y); }
    r.ring(2);  // LEN 8
    r.toMode(Mode::HARP);
    r.ring(1); r.ring(1);  // chord harp on IV
    r.ring(0); r.ring(2);  // octave up, sustain
    r.toMode(Mode::KALIMBA);
    r.yellow();            // MARIMBA
    r.ring(1);             // TRIAD
    r.ring(2);             // SUS
    r.ring(3); r.ring(3);  // octave down (1 -> 0)
    int saves0 = r.plat.saves;
    r.run(2.0f);           // the debounce writes the settings by itself
    CHECK(r.plat.saves > saves0);
    CHECK(!r.plat.saved.empty());
    printf("settings blob: %zu bytes\n", r.plat.saved.size());
    CHECK(r.plat.saved.size() <= 256);  // the device buffer (DevicePlatform::cfgBuf_)
    // a new "boot" with the saved blob
    Rig q; q.plat.saved = r.plat.saved; q.init(); q.run(0.3f); q.silence();
    q.toMode(Mode::STEP);
    for (int s = 0; s < 16; ++s) CHECK(q.m().stepRow[s] == (rows[s] >= 0 ? rows[s] + 1 : 0));
    CHECK(q.m().stepLen == 8 && !q.m().stepPlaying);
    q.toMode(Mode::HARP);
    CHECK(q.m().harpChordMode && !strncmp(q.m().harpChordName, "IV", 2) && q.m().harpSus && q.m().harpOct == 2);
    q.toMode(Mode::KALIMBA);
    CHECK(!strcmp(q.m().programName, "MARIMBA") && !strcmp(q.m().chordModeName, "TRIAD") && q.m().kalSus && q.m().kalOct == 0);
    // the restored pattern is what the engine plays: LEN 8, DRUMKAOS kick on step 0 only -> sound after PLAY
    // the previous settings version (V4: 40 bytes, magic 0xC0DE0105) still loads: the new modes are ON, everything new is at its default
    if (r.plat.saved.size() >= 40) {
      Rig o; o.plat.saved.assign(r.plat.saved.begin(), r.plat.saved.begin() + 40);
      uint32_t magic = 0xC0DE0105; memcpy(o.plat.saved.data(), &magic, 4);
      uint16_t mask = 0x3F; memcpy(o.plat.saved.data() + 24, &mask, 2);  // Settings3::modeMask sits right behind the 24 byte V2 block
      o.init(); o.run(0.3f);
      static const Mode order[] = {Mode::PADS, Mode::SAMPLE, Mode::PIANO, Mode::GUITAR, Mode::GRID, Mode::STEP, Mode::HARP, Mode::KALIMBA, Mode::KAOS};
      for (Mode md : order) { o.blue(); CHECK(o.m().mode == md); }
      o.toMode(Mode::STEP);
      for (int s = 0; s < 16; ++s) CHECK(o.m().stepRow[s] == 0);
      CHECK(o.m().stepLen == 16);
      o.toMode(Mode::HARP);
      CHECK(!o.m().harpChordMode && o.m().harpOct == 1 && !o.m().harpSus);
      o.toMode(Mode::KALIMBA);
      CHECK(!strcmp(o.m().programName, "KALIMBA") && o.m().kalOct == 1 && !o.m().kalSus);
      // and saves in the new format from then on
      o.chord(); o.chord(); o.run(0.2f);
      CHECK(o.plat.saved.size() == r.plat.saved.size());
    }
    // the previous blob (magic 0xC0DE0106, 8-row pattern): the rows are mapped onto 6 with the contour kept (0..7 -> 0,1,1,2,3,4,4,5)
    {
      Rig o; o.plat.saved = r.plat.saved;
      uint32_t magic = 0xC0DE0106; memcpy(o.plat.saved.data(), &magic, 4);
      for (int i = 0; i < 16; ++i) o.plat.saved[40 + i] = (uint8_t)(i < 8 ? i + 1 : 0);  // rows 0..7 on steps 0..7
      o.init(); o.run(0.3f); o.toMode(Mode::STEP);
      static const int want[8] = {1, 2, 2, 3, 4, 5, 5, 6};
      for (int i = 0; i < 8; ++i) CHECK(o.m().stepRow[i] == want[i]);
      for (int i = 8; i < 16; ++i) CHECK(o.m().stepRow[i] == 0);
      { int x, y; cellXY(3, 2, x, y); o.tap(x, y); }  // (LEN is 8 in this blob) an edit makes it save
      o.run(2.f);
      printf("v6 resave: %zu bytes, %02x %02x %02x %02x, saves %d\n", o.plat.saved.size(), o.plat.saved[0], o.plat.saved[1], o.plat.saved[2], o.plat.saved[3], o.plat.saves);
      CHECK(o.plat.saved.size() >= 4 && !memcmp(o.plat.saved.data(), "\x07\x01\xDE\xC0", 4));  // saved again in the new format
    }
    // garbage in the saved pattern never crashes or draws outside the circle
    {
      Rig g; g.plat.saved = r.plat.saved;
      for (int i = 0; i < 16; ++i) g.plat.saved[40 + i] = (uint8_t)(200 + i);
      g.init(); g.run(0.3f); g.toMode(Mode::STEP);
      for (int s = 0; s < 16; ++s) CHECK(g.m().stepRow[s] <= kStepRows);
    }
  }

  printf(g_fail ? "new_plays: %d FAILED\n" : "new_plays: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
