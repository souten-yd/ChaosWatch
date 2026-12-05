// ChaosWatch host simulator: runs the REAL App + Engine + UI code with a
// scripted performance and writes an MP4 (video + audio) via ffmpeg, plus
// optional PNG snapshots.
//
//   app_sim [--theme N] [--motion M] [--seconds S] [--out demo.mp4] [--snap dir]
//
// The script exercises every feature: XY synth, program changes, arp, gesture
// loop overdub, drum pads + sequencer live record, punch-in FX, mic sampling
// (fake mic), SAMPLE mode, and the settings menu.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <functional>
#include <string>
#include <vector>

#include "SoftGfx.h"
#include "app/App.h"
#include "engine/Engine.h"
#include "ui/Ui.h"

using namespace cw;

static const int kFps = 30;

// ------------------------------------------------------------ fake hardware
struct HostPlatform : Platform {
  App* app = nullptr;
  bool rec = false;
  float recT = 0, recMax = 6;
  std::vector<int16_t> buf;
  int vib = 0;
  std::vector<uint8_t> settings;
  void beginMicRecording(float maxSeconds) override { rec = true; recT = 0; recMax = maxSeconds; buf.clear(); }
  void endMicRecording() override { if (rec) finish(); }
  void vibrate(int ms, uint8_t) override { vib = ms; }
  bool launcher = false;
  bool canReturnToLauncher() const override { return launcher; }
  void returnToLauncher() override { wentBack = true; }
  bool wentBack = false;
  void saveSettings(const void* d, int n) override { settings.assign((const uint8_t*)d, (const uint8_t*)d + n); }
  int loadSettings(void* d, int n) override {
    if (settings.empty() || (int)settings.size() > n) return 0;
    memcpy(d, settings.data(), settings.size());
    return (int)settings.size();
  }
  // Synthesize "someone beatboxing and singing into the mic" at 24 kHz.
  void step(float dt) {
    if (!rec) return;
    const int sr = 24000;
    int n = (int)(dt * sr);
    float lvl = 0;
    for (int i = 0; i < n; ++i) {
      float t = (float)buf.size() / sr;
      float beat = fmodf(t, 0.5f);
      int hit = (int)(t / 0.25f) % 4;
      float s = 0;
      if (hit == 0) s += sinf(6.2832f * (55.f + 120.f * expf(-beat * 30.f)) * beat) * expf(-beat * 9.f);
      if (hit == 2) s += ((rand() / (float)RAND_MAX) * 2.f - 1.f) * expf(-fmodf(t, 0.25f) * 18.f) * 0.7f;
      float f0 = 196.f * (1.f + 0.03f * sinf(6.2832f * 5.f * t));
      float ph = fmodf(f0 * t, 1.f);
      s += (2.f * ph - 1.f) * 0.25f * (0.5f + 0.5f * sinf(6.2832f * 0.7f * t));
      buf.push_back((int16_t)(fmaxf(-1.f, fminf(1.f, s)) * 26000.f));
      lvl = fmaxf(lvl, fabsf(s));
    }
    recT += dt;
    app->onRecProgress(fminf(1.f, lvl), fminf(1.f, recT / recMax));
    if (recT >= recMax) finish();
  }
  void finish() {
    rec = false;
    app->onSampleRecorded(buf.data(), (int)buf.size(), 24000);
  }
};

// ------------------------------------------------------------ helpers
// Find the pixel centroid of a layout region (so the script follows the
// designer's geometry instead of hard-coding coordinates).
static bool centroid(const std::function<bool(int, int)>& in, int& cx, int& cy) {
  long sx = 0, sy = 0, n = 0;
  for (int y = 0; y < layout::kH; y += 3)
    for (int x = 0; x < layout::kW; x += 3)
      if (in(x, y)) { sx += x; sy += y; ++n; }
  if (!n) return false;
  cx = (int)(sx / n); cy = (int)(sy / n);
  // make sure the centroid itself is inside (rings/sectors may be concave)
  if (!in(cx, cy)) {
    for (int y = 0; y < layout::kH; y += 3)
      for (int x = 0; x < layout::kW; x += 3)
        if (in(x, y)) { cx = x; cy = y; return true; }
  }
  return true;
}

struct Sim {
  Engine engine;
  App app;
  HostPlatform plat;
  SoftGfx gfx{466, 466};
  uint32_t ms = 0;
  bool down = false;
  int tx = 233, ty = 233;
  double audioCarry = 0;
  std::vector<int16_t> audio;
  FILE* video = nullptr;
  std::string snapDir;
  int frame = 0;
  std::vector<float> frameTimes;

  void init() {
    engine.init();
    plat.app = &app;
    app.init(&engine, &plat);
  }

  void frameStep() {
    plat.step(1.f / kFps);
    app.onTouch(down, tx, ty);
    app.update(ms);
    // audio for this frame
    audioCarry += (double)kSampleRate / kFps;
    int n = (int)audioCarry;
    audioCarry -= n;
    std::vector<int16_t> b(n);
    int off = 0;
    while (off < n) { int c = n - off > kBlock ? kBlock : n - off; engine.render(&b[off], c); off += c; }
    audio.insert(audio.end(), b.begin(), b.end());
    // video
    renderUi(gfx, app.model());
    if (video) {
      std::vector<uint8_t> rgb;
      gfx.toRGB(rgb);
      fwrite(rgb.data(), 1, rgb.size(), video);
    }
    ++frame;
    ms += 1000 / kFps;
  }

  void wait(float s) { int f = (int)(s * kFps); for (int i = 0; i < f; ++i) frameStep(); }
  void snap(const char* name) {
    if (snapDir.empty()) return;
    std::string p = snapDir + "/" + name + ".ppm";
    gfx.savePPM(p.c_str());
  }
  // Drag along a curve: fn(t) -> (x,y) in pixels.
  void drag(float s, const std::function<void(float, int&, int&)>& fn) {
    int f = (int)(s * kFps);
    for (int i = 0; i < f; ++i) { down = true; fn(f > 1 ? (float)i / (f - 1) : 0.f, tx, ty); frameStep(); }
    down = false; frameStep();
  }
  void tap(int x, int y, float hold = 0.08f) {
    tx = x; ty = y; down = true;
    wait(hold);
    down = false; frameStep();
  }
  void key(Key k, float hold = 0.06f) {
    app.onKey(k, true); wait(hold); app.onKey(k, false); frameStep();
  }
  void chord() {  // A+B -> menu
    app.onKey(Key::A, true); app.onKey(Key::B, true); wait(0.1f);
    app.onKey(Key::A, false); app.onKey(Key::B, false); frameStep();
  }
  void ring(int idx) {
    int cx, cy;
    if (centroid([&](int x, int y) { return layout::ringButtonAt(x, y) == idx; }, cx, cy)) tap(cx, cy);
  }
  void pad(int idx, float hold = 0.06f) {
    int cx, cy;
    if (centroid([&](int x, int y) { return layout::padAt(x, y) == idx; }, cx, cy)) tap(cx, cy, hold);
  }
  void menuItem(int idx) {
    int cx, cy;
    const UiModel& m = app.model();
    if (centroid([&](int x, int y) { return layout::menuItemAt(x, y, m) == idx; }, cx, cy)) tap(cx, cy);
  }
  void setTheme(int theme, int motion) {
    // walk the real menu until theme/motion match
    chord();
    wait(0.3f);
    for (int i = 0; i < 6 && (int)app.model().theme != theme; ++i) { menuItem(0); wait(0.25f); }
    for (int i = 0; i < 3 && (int)app.model().motion != motion; ++i) { menuItem(1); wait(0.25f); }
    wait(0.4f);
    chord();
  }
};

static void writeWav(const std::string& path, const std::vector<int16_t>& s) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return;
  uint32_t dataBytes = (uint32_t)s.size() * 2, sr = kSampleRate, br = sr * 2, riff = 36 + dataBytes, fl = 16;
  uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&fl, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f);
  fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f); fwrite(s.data(), 2, s.size(), f);
  fclose(f);
}

int main(int argc, char** argv) {
  int theme = -1, motion = 0;
  std::string out = "out/demo.mp4", snap;
  std::string script = "full";
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--theme" && i + 1 < argc) theme = atoi(argv[++i]);
    else if (a == "--motion" && i + 1 < argc) motion = atoi(argv[++i]);
    else if (a == "--out" && i + 1 < argc) out = argv[++i];
    else if (a == "--snap" && i + 1 < argc) snap = argv[++i];
    else if (a == "--script" && i + 1 < argc) script = argv[++i];
  }
  Sim sim;
  sim.init();
  sim.snapDir = snap;
  std::string rawVideo = out + ".rgb";
  sim.video = fopen(rawVideo.c_str(), "wb");

  const float C = 233;
  auto circle = [&](float r, float turns, float phase) {
    return [=](float t, int& x, int& y) {
      float a = phase + t * turns * 6.2832f;
      x = (int)(C + r * cosf(a)); y = (int)(C + r * sinf(a));
    };
  };

  if (theme >= 0) sim.setTheme(theme, motion);

  if (script == "short") {
    // ~12 s showcase for per-theme clips
    sim.drag(2.0f, circle(120, 1.0f, 3.14f));
    sim.ring(1);  // arp
    sim.drag(2.0f, [&](float t, int& x, int& y) { x = (int)(90 + 290 * t); y = (int)(300 - 160 * t); });
    sim.ring(1);
    sim.key(Key::B);  // -> PADS
    sim.ring(0);      // play
    for (int i = 0; i < 12; ++i) { sim.pad((i * 5) % 16); sim.wait(0.12f); }
    sim.snap("pads");
    sim.wait(1.0f);
    sim.key(Key::B);  // -> SAMPLE
    sim.drag(2.0f, circle(90, 1.5f, 0));
    sim.snap("sample");
    sim.key(Key::B);  // -> KAOS
    sim.key(Key::B);
    sim.key(Key::B);
    sim.ring(0);
  } else {
    // ---- full tour ----
    sim.wait(0.8f);
    sim.snap("01_kaos_idle");
    sim.drag(2.5f, [&](float t, int& x, int& y) { x = (int)(70 + 320 * t); y = (int)(233 + 120 * sinf(t * 9.f)); });
    sim.key(Key::A);  // ACID
    sim.drag(2.5f, circle(130, 1.25f, 0));
    sim.snap("02_kaos_touch");
    sim.ring(1);      // ARP on
    sim.ring(0);      // loop record 1 bar
    sim.drag(2.2f, [&](float t, int& x, int& y) { x = (int)(120 + 80 * t); y = (int)(330 - 200 * t); });
    sim.ring(1);      // ARP off
    sim.key(Key::A); sim.key(Key::A); sim.key(Key::A);  // -> SUPRSAW
    sim.ring(0);      // overdub
    sim.drag(2.2f, circle(100, 2.f, 1.f));
    sim.snap("03_kaos_loop");
    sim.wait(1.5f);
    // punch-in FX
    sim.app.onKey(Key::A, true);
    sim.wait(0.6f);
    sim.drag(2.0f, [&](float t, int& x, int& y) { x = (int)(80 + 300 * t); y = (int)(150 + 150 * t); });
    sim.snap("04_fx");
    sim.app.onKey(Key::A, false);
    sim.wait(0.5f);
    sim.ring(3);  // clear loop
    // PADS
    sim.key(Key::B);
    sim.ring(0);  // play
    sim.wait(1.0f);
    sim.ring(1);  // live record
    for (int i = 0; i < 16; ++i) { sim.pad(i, 0.05f); sim.wait(0.09f); }
    sim.snap("05_pads");
    sim.ring(1);
    sim.key(Key::A);  // next kit
    sim.ring(3);      // fill
    sim.pad(4, 1.2f);
    sim.ring(3);
    sim.wait(1.0f);
    // sample from the (fake) mic: hold blue
    sim.app.onKey(Key::B, true);
    sim.wait(1.2f);
    sim.snap("06_recording");
    sim.wait(1.3f);
    sim.app.onKey(Key::B, false);
    sim.wait(0.5f);
    sim.ring(0);  // stop sequencer
    sim.pad(0); sim.wait(0.2f); sim.pad(3); sim.wait(0.2f); sim.pad(7); sim.wait(0.2f); sim.pad(12);
    sim.wait(0.5f);
    // SAMPLE mode
    sim.key(Key::B);
    sim.drag(2.0f, [&](float t, int& x, int& y) { x = (int)(80 + 300 * t); y = (int)(300 - 100 * t); });
    sim.key(Key::A);  // GRAIN
    sim.drag(2.5f, circle(110, 1.f, 2.f));
    sim.snap("07_sample");
    // menu: cycle through every theme
    sim.chord();
    sim.wait(0.6f);
    sim.snap("08_menu");
    for (int t = 0; t < 5; ++t) { sim.menuItem(0); sim.wait(0.5f); }
    sim.chord();
    sim.wait(0.5f);
  }

  fclose(sim.video);
  std::string wav = out + ".wav";
  writeWav(wav, sim.audio);
  char cmd[1024];
  snprintf(cmd, sizeof cmd,
           "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s 466x466 -r %d -i '%s' -i '%s' "
           "-c:v libx264 -pix_fmt yuv420p -crf 20 -preset veryfast -c:a aac -b:a 128k -shortest '%s'",
           kFps, rawVideo.c_str(), wav.c_str(), out.c_str());
  int rc = system(cmd);
  remove(rawVideo.c_str());
  printf("frames=%d audio=%.1fs -> %s (ffmpeg rc=%d)\n", sim.frame, sim.audio.size() / (float)kSampleRate, out.c_str(), rc);
  return rc == 0 ? 0 : 1;
}
