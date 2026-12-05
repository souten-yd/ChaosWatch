// Sound library check (ctest sound_library): every KAOS program plays a 2 s phrase (4 notes, Y sweeping 0.1 -> 0.9) and
// is written to ONE WAV (kaos_library_all.wav, 2 s per program, in program order, kaos_library_index.txt lists the offsets).
// Checks: audible, not clipped, no runaway level at Y = 0 / 1; CPU of one voice per 128-sample block relative to SUPRSAW
// (the heaviest of the old programs): a program above 2.5x would have to use fewer voices.
//   library_demo [outdir]
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "engine/Engine.h"

using namespace cw;
using Clk = std::chrono::steady_clock;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void writeWav(const std::string& path, const std::vector<int16_t>& s) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) { perror(path.c_str()); return; }
  uint32_t db = (uint32_t)s.size() * 2, sr = kSampleRate, br = sr * 2, riff = 36 + db, fl = 16;
  uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&fl, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f);
  fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&db, 4, 1, f); fwrite(s.data(), 2, s.size(), f);
  fclose(f);
}

struct R {
  Engine e;
  std::vector<int16_t> out;
  void run(float sec) {
    int n = (int)(sec * kSampleRate);
    int16_t b[kBlock];
    while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); out.insert(out.end(), b, b + c); n -= c; }
  }
  double rms(size_t from) const {
    double s = 0; size_t n = 0;
    for (size_t i = from; i < out.size(); ++i, ++n) s += (double)out[i] * out[i];
    return n ? sqrt(s / n) / 32768.0 : 0;
  }
  int peak(size_t from) const { int p = 0; for (size_t i = from; i < out.size(); ++i) { int a = abs(out[i]); if (a > p) p = a; } return p; }
};

// us per 128-sample block with one voice held (Y 0.5), arp off, nothing else running
static double cpuUs(int prog) {
  R r; r.e.init(); r.e.setMode(0); r.e.setProgram(0, prog);
  r.e.setFxType(0);
  r.e.touch(true, 0.3f, 0.5f);
  r.run(0.5f);
  int16_t b[kBlock];
  const int blocks = 6000;
  auto t0 = Clk::now();
  for (int i = 0; i < blocks; ++i) r.e.render(b, kBlock);
  return std::chrono::duration<double, std::micro>(Clk::now() - t0).count() / blocks;
}

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  std::vector<int16_t> all;
  std::string index;
  double base = 0;
  int supr = 4;
  for (int rep = 0; rep < 3; ++rep) { double c = cpuUs(supr); if (rep == 0 || c < base) base = c; }
  printf("%-3s %-9s %7s %7s %9s %9s %s\n", "#", "program", "peak", "rms", "us/block", "x SUPRSAW", "");
  for (int p = 0; p < Engine::numPrograms(0); ++p) {
    R r; r.e.init(); r.e.setMode(0); r.e.setProgram(0, p); r.e.setBpm(110);
    static const float xs[4] = {0.2f, 0.35f, 0.5f, 0.35f};
    for (int k = 0; k < 4; ++k) {
      float y = 0.1f + 0.8f * k / 3.f;
      r.e.touch(true, xs[k], y);
      r.run(0.38f);
      r.e.touch(false, xs[k], y);
      r.run(0.12f);
    }
    double rms = r.rms(0);
    int pk = r.peak(0);
    // Y at both ends, held note: must not be silent or run away
    double lo, hi;
    for (int end = 0; end < 2; ++end) {
      R q; q.e.init(); q.e.setMode(0); q.e.setProgram(0, p);
      q.e.touch(true, 0.3f, end ? 1.f : 0.f);
      q.run(0.6f);
      (end ? hi : lo) = q.rms(q.out.size() / 4);
      if (p != 14) CHECK((end ? hi : lo) > 0.002);   // DRUMKAOS needs the sequencer, skip it
      CHECK(q.peak(0) < 32000);
    }
    double us = cpuUs(p);
    for (int rep = 0; rep < 2; ++rep) { double c = cpuUs(p); if (c < us) us = c; }  // best of 3: the host clock is noisy at this scale
    char row[160];
    snprintf(row, sizeof row, "%-3d %-9s %7d %7.3f %9.1f %8.2fx  Y0 %.3f Y1 %.3f\n", p, Engine::programName(0, p), pk, rms, us, us / base, lo, hi);
    printf("%s", row);
    CHECK(pk > 1500 && rms < 0.6 && rms > 0.02);
    if (p >= 16) CHECK(us / base < 2.5);  // host timing at the microsecond level is noisy: this only catches a runaway
    char line[96];
    snprintf(line, sizeof line, "%2d %-9s %6.1f s\n", p, Engine::programName(0, p), all.size() / (double)kSampleRate);
    index += line;
    r.out.resize(2 * kSampleRate, 0);  // exactly 2 s per program
    all.insert(all.end(), r.out.begin(), r.out.end());
  }
  writeWav(dir + "/kaos_library_all.wav", all);
  FILE* f = fopen((dir + "/kaos_library_index.txt").c_str(), "w");
  if (f) { fputs(index.c_str(), f); fclose(f); }
  printf("SUPRSAW reference %.1f us / block (budget 4000 us)\n", base);
  printf(g_fail ? "sound_library: %d FAILED\n" : "sound_library: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
