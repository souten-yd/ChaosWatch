// Host demo / smoke test for the audio engine: plays scripted gestures
// through every mode and writes WAV files to host/out/audio/.
//   engine_demo [outdir]
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <time.h>
#include <vector>

#include "engine/Engine.h"

using namespace cw;

static void writeWav(const std::string& path, const std::vector<int16_t>& s) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) { perror(path.c_str()); return; }
  uint32_t dataBytes = (uint32_t)s.size() * 2, sr = kSampleRate, br = sr * 2;
  uint32_t riff = 36 + dataBytes, fmtLen = 16;
  uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
  fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
  fwrite(s.data(), 2, s.size(), f);
  fclose(f);
}

struct Runner {
  Engine e;
  std::vector<int16_t> out;
  int peak = 0;
  double sumsq = 0;
  void run(float seconds) {
    int n = (int)(seconds * kSampleRate);
    int16_t buf[kBlock];
    while (n > 0) {
      int c = n < kBlock ? n : kBlock;
      e.render(buf, c);
      for (int i = 0; i < c; ++i) {
        out.push_back(buf[i]);
        int a = buf[i] < 0 ? -buf[i] : buf[i];
        if (a > peak) peak = a;
        sumsq += (double)buf[i] * buf[i];
      }
      n -= c;
    }
  }
  // Drag a finger along a path for `seconds`, updating at 60 Hz like the UI.
  void gesture(float seconds, float x0, float y0, float x1, float y1) {
    int frames = (int)(seconds * 60);
    for (int i = 0; i < frames; ++i) {
      float t = frames > 1 ? (float)i / (frames - 1) : 0;
      e.touch(true, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t);
      run(1.f / 60.f);
    }
    e.touch(false, x1, y1);
  }
  double rms() const { return out.empty() ? 0 : sqrt(sumsq / out.size()) / 32768.0; }
};

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : "out/audio";
  int fails = 0;

  // 1. Every KAOS program: sweep X up while Y goes 0->1, then with arp.
  for (int p = 0; p < Engine::numPrograms(0); ++p) {
    Runner r; r.e.init(); r.e.setMode(0); r.e.setProgram(0, p); r.e.setBpm(124);
    r.gesture(1.6f, 0.1f, 0.1f, 0.9f, 0.9f);
    r.run(0.3f);
    r.e.setArp(true);
    r.gesture(1.6f, 0.3f, 0.8f, 0.6f, 0.2f);
    r.run(0.6f);
    char name[64]; snprintf(name, sizeof name, "/kaos_%02d_%s.wav", p, Engine::programName(0, p));
    writeWav(dir + name, r.out);
    bool ok = r.peak > 1500 && r.rms() < 0.7;
    printf("KAOS %-9s peak=%5d rms=%.3f %s\n", Engine::programName(0, p), r.peak, r.rms(), ok ? "ok" : "FAIL");
    fails += !ok;
  }

  // 2. Every drum kit: play the sequencer + finger drumming.
  for (int k = 0; k < Engine::numPrograms(1); ++k) {
    Runner r; r.e.init(); r.e.setMode(1); r.e.setProgram(1, k); r.e.setBpm(118);
    r.e.seqPlay(true);
    r.run(2.0f);
    for (int i = 0; i < 16; ++i) { r.e.padHit(i, 0.9f); r.run(0.12f); }
    r.run(0.5f);
    char name[64]; snprintf(name, sizeof name, "/pads_%d_%s.wav", k, Engine::programName(1, k));
    writeWav(dir + name, r.out);
    bool ok = r.peak > 1500 && r.rms() < 0.7;
    printf("KIT  %-9s peak=%5d rms=%.3f %s\n", Engine::programName(1, k), r.peak, r.rms(), ok ? "ok" : "FAIL");
    fails += !ok;
  }

  // 3. SAMPLE programs on the built-in default sample.
  for (int p = 0; p < Engine::numPrograms(2); ++p) {
    Runner r; r.e.init(); r.e.setMode(2); r.e.setProgram(2, p);
    r.gesture(1.5f, 0.2f, 0.2f, 0.8f, 0.7f);
    r.run(0.4f);
    char name[64]; snprintf(name, sizeof name, "/sample_%d_%s.wav", p, Engine::programName(2, p));
    writeWav(dir + name, r.out);
    bool ok = r.peak > 800 && r.rms() < 0.7;
    printf("SMPL %-9s peak=%5d rms=%.3f %s\n", Engine::programName(2, p), r.peak, r.rms(), ok ? "ok" : "FAIL");
    fails += !ok;
  }

  // 4. FX on a drum loop.
  for (int fx = 0; fx < Engine::numFx(); ++fx) {
    Runner r; r.e.init(); r.e.setMode(1); r.e.setProgram(1, 1); r.e.seqPlay(true); r.e.setFxType(fx);
    r.run(1.0f);
    for (int i = 0; i < 90; ++i) { float t = i / 89.f; r.e.fx(true, t, 1 - t); r.run(1.f / 60.f); }
    r.e.fx(false, 0, 0);
    r.run(0.8f);
    char name[64]; snprintf(name, sizeof name, "/fx_%d_%s.wav", fx, Engine::fxName(fx));
    writeWav(dir + name, r.out);
    bool ok = r.peak > 1500 && r.rms() < 0.7;
    printf("FX   %-9s peak=%5d rms=%.3f %s\n", Engine::fxName(fx), r.peak, r.rms(), ok ? "ok" : "FAIL");
    fails += !ok;
  }

  // 5. Jam: loop recorder overdub + drums + scale change.
  {
    Runner r; r.e.init(); r.e.setBpm(120); r.e.setScale(0, 9, 2);
    r.e.setMode(1); r.e.setProgram(1, 0); r.e.seqPlay(true);
    r.e.setMode(0); r.e.setProgram(0, 2);
    r.run(0.05f);
    r.e.loopCmd(0);  // record 1 bar of bass
    r.e.setArp(true);
    r.gesture(2.0f, 0.2f, 0.4f, 0.35f, 0.7f);
    r.e.setArp(false);
    r.e.setProgram(0, 4);
    r.e.loopCmd(0);  // overdub a lead
    r.gesture(1.0f, 0.5f, 0.3f, 0.9f, 0.8f);
    r.gesture(1.0f, 0.9f, 0.8f, 0.6f, 0.4f);
    r.run(4.0f);
    r.e.setFxType(1);
    for (int i = 0; i < 60; ++i) { r.e.fx(true, 0.6f, 0.5f); r.run(1.f / 60.f); }
    r.e.fx(false, 0, 0);
    r.run(2.0f);
    writeWav(dir + "/jam_demo.wav", r.out);
    EngineMeters m; r.e.meters(m);
    bool ok = m.loopLayers == 2 && r.peak > 3000;
    printf("JAM  layers=%d peak=%d rms=%.3f %s\n", m.loopLayers, r.peak, r.rms(), ok ? "ok" : "FAIL");
    fails += !ok;
  }

  // 6. Real-time budget on the host (informational).
  {
    Runner r; r.e.init(); r.e.setMode(0); r.e.setProgram(0, 4); r.e.setArp(false);
    r.e.seqPlay(true);
    r.e.touch(true, 0.5f, 0.5f);
    auto t0 = clock();
    r.run(10.f);
    double cpu = (double)(clock() - t0) / CLOCKS_PER_SEC;
    printf("PERF 10 s of SUPRSAW+drums rendered in %.3f s (%.1fx realtime)\n", cpu, 10.0 / cpu);
  }

  printf(fails ? "%d FAILURES\n" : "ALL OK\n", fails);
  return fails ? 1 : 0;
}
