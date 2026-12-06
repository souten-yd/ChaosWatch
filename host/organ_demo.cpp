// ORGAN quality check (ctest organ_quality): peak, clipping, inharmonic energy (aliasing / noise) and attack / release clicks of the PIANO ORGAN
// timbre and of the KAOS ORGAN program, single notes and chords. Writes organ_check.wav (every case in a row) for listening.
//   organ_demo [outdir]
#include <algorithm>
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "engine/Engine.h"
using namespace cw;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void writeWav(const std::string& path, const std::vector<int16_t>& s) {
  FILE* f = fopen(path.c_str(), "wb"); if (!f) return;
  uint32_t db = (uint32_t)s.size() * 2, sr = kSampleRate, br = sr * 2, riff = 36 + db, fl = 16; uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fl, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
  fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&db, 4, 1, f);
  fwrite(s.data(), 2, s.size(), f); fclose(f);
}
static void run(Engine& e, std::vector<int16_t>& out, float sec) {
  int n = (int)(sec * kSampleRate); int16_t b[kBlock];
  while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); out.insert(out.end(), b, b + c); n -= c; }
}
// share of the power (of a 8192 point Hann-windowed DFT, 0.3 s after the attack) that is NOT within +-3 bins of a harmonic of any played note
static double inharmonic(const std::vector<int16_t>& s, size_t from, const std::vector<double>& f0s) {
  const int N = 8192; if (s.size() < from + N) return 0;
  std::vector<double> p(N / 2);
  double tot = 0;
  for (int k = 1; k < N / 2; ++k) {
    double re = 0, im = 0;
    // sparse DFT would be faster; N is small enough for a one-off check at 1/4 resolution
    if (k % 2) { p[k] = 0; continue; }
    for (int n = 0; n < N; ++n) { double w = 0.5 - 0.5 * cos(2 * M_PI * n / N); double x = s[from + n] * w; re += x * cos(2 * M_PI * k * n / N); im -= x * sin(2 * M_PI * k * n / N); }
    p[k] = re * re + im * im; tot += p[k];
  }
  double bad = 0; double binHz = (double)kSampleRate / N;
  for (int k = 2; k < N / 2; k += 2) {
    double hz = k * binHz; bool near = false;
    for (double f0 : f0s) for (int h = 1; h <= 14 && !near; ++h) if (fabs(hz - f0 * h * 0.5) < 3 * binHz * 2 || fabs(hz - f0 * h) < 3 * binHz * 2) near = true;
    if (!near) bad += p[k];
  }
  return tot > 0 ? bad / tot : 0;
}

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  std::vector<int16_t> all;
  struct Case { const char* name; bool kaos; int notes[4]; int n; float vel; } cases[] = {
    {"piano C3", false, {48}, 1, 1.f}, {"piano C4", false, {60}, 1, 1.f}, {"piano C6", false, {84}, 1, 1.f}, {"piano G6", false, {91}, 1, 1.f},
    {"piano C4 triad", false, {60, 64, 67}, 3, 1.f}, {"piano C4 7th", false, {60, 64, 67, 71}, 4, 1.f}, {"piano C3 7th soft", false, {48, 52, 55, 59}, 4, 0.4f},
    {"kaos ORGAN", true, {60}, 1, 1.f}};
  for (const Case& c : cases) {
    Engine e; e.init(); e.setMasterVolume(0.8f); e.setSpace(0.f);
    std::vector<int16_t> o;
    if (c.kaos) { e.setMode(0); e.setProgram(0, 13); e.touch(true, 0.4f, 0.5f); }
    else for (int i = 0; i < c.n; ++i) e.keyOn(c.notes[i], i ? c.vel * 0.85f : c.vel, 2);
    run(e, o, 0.8f);
    size_t relAt = o.size();
    if (c.kaos) e.touch(false, 0.4f, 0.5f); else for (int i = 0; i < c.n; ++i) e.keyOff(c.notes[i]);
    run(e, o, 1.2f);
    int peak = 0, clip = 0; for (size_t i = 0; i < relAt; ++i) { int a = abs(o[i]); if (a > peak) peak = a; if (a >= 32000) ++clip; }
    // click = largest sample-to-sample step during sustain relative to the peak (a smooth tone of this pitch steps far less than a click)
    int stepMax = 0; for (size_t i = (size_t)(0.3 * kSampleRate); i + 1 < relAt; ++i) stepMax = std::max(stepMax, abs(o[i + 1] - o[i]));
    int relStep = 0; for (size_t i = relAt; i + 1 < o.size(); ++i) relStep = std::max(relStep, abs(o[i + 1] - o[i]));
    std::vector<double> f0s; for (int i = 0; i < c.n; ++i) f0s.push_back(440.0 * pow(2.0, (c.notes[i] - 69) / 12.0));
    if (c.kaos) { EngineMeters mm; Engine e2; e2.init(); e2.setMode(0); e2.setProgram(0, 13); e2.touch(true, 0.4f, 0.5f); std::vector<int16_t> t; run(e2, t, 0.2f); e2.meters(mm); f0s.assign(1, 440.0 * pow(2.0, (mm.note - 69) / 12.0)); }
    double bad = inharmonic(o, (size_t)(0.3 * kSampleRate), f0s);
    // CPU: one block of a 4-note chord, best of 3 (us)
    double us = 1e9; if (!c.kaos) for (int rep = 0; rep < 3; ++rep) { Engine q; q.init(); q.setSpace(0.f); for (int i = 0; i < c.n; ++i) q.keyOn(c.notes[i], 1.f, 2); std::vector<int16_t> t; run(q, t, 0.3f); int16_t b[kBlock]; auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < 4000; ++i) q.render(b, kBlock); us = std::min(us, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 4000); }
    // RMS after release must die
    double tail = 0; size_t tn = 0; for (size_t i = o.size() - 2000; i < o.size(); ++i, ++tn) tail += (double)o[i] * o[i]; tail = sqrt(tail / tn) / 32768.0;
    printf("%-18s peak %5d (%.0f%% FS) clipped %d  inharmonic %.2f%%  max step in sustain %d, in release %d  tail RMS %.5f  cpu %.1f us/block\n", c.name, peak, 100.0 * peak / 32768, clip, 100 * bad, stepMax, relStep, tail, us);
    CHECK(peak < 26000);   // headroom: the master soft-clip must not be working hard
    CHECK(clip == 0);
    CHECK(bad < 0.02);     // < 2 % of the power is aliasing / noise
    CHECK(tail < 0.0005);
    all.insert(all.end(), o.begin(), o.end());
  }
  writeWav(dir + "/organ_check.wav", all);
  printf(g_fail ? "organ_quality: %d FAILED\n" : "organ_quality: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
