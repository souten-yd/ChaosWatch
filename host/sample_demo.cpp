#include <stdlib.h>
// Generates all 20 sample sets, checks them (non-silent, deterministic, ends at zero,
// kick low / hat high / decaying) and writes WAVs + an analysis report.
//   sample_demo <outdir>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "engine/SamplePresets.h"

using namespace cw;

static int fails = 0;
#define CHECK(c, ...)                                  \
  do {                                                 \
    if (!(c)) { ++fails; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } \
  } while (0)

static void writeWav(const std::string& path, const std::vector<int16_t>& d) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) { printf("cannot write %s\n", path.c_str()); ++fails; return; }
  uint32_t n = (uint32_t)(d.size() * 2), sr = kDefaultSampleRate, br = sr * 2, v;
  uint16_t s;
  fwrite("RIFF", 1, 4, f); v = 36 + n; fwrite(&v, 4, 1, f);
  fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
  s = 1; fwrite(&s, 2, 1, f); fwrite(&s, 2, 1, f);
  fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
  s = 2; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&n, 4, 1, f);
  fwrite(d.data(), 2, d.size(), f);
  fclose(f);
}

struct Stat { float peak, rms, zcrHz, tailRatio, endAbs; };

static Stat analyse(const int16_t* x, int n) {
  double e = 0, pk = 0;
  int zc = 0;
  for (int i = 0; i < n; ++i) {
    double v = x[i] / 32768.0;
    e += v * v;
    if (fabs(v) > pk) pk = fabs(v);
    if (i && ((x[i] >= 0) != (x[i - 1] >= 0))) ++zc;
  }
  auto rms = [&](int a, int b) { double s = 0; for (int i = a; i < b; ++i) { double v = x[i] / 32768.0; s += v * v; } return sqrt(s / (b - a)); };
  Stat s;
  s.peak = (float)pk;
  s.rms = (float)sqrt(e / n);
  s.zcrHz = zc * 0.5f * kDefaultSampleRate / n;  // ~ dominant frequency for tonal, brightness for noise
  double head = rms(0, n / 4), tail = rms(3 * n / 4, n);
  s.tailRatio = (float)(tail / (head + 1e-9));
  double endMax = 0;
  for (int i = n - 1; i < n; ++i) endMax = fmax(endMax, fabs(x[i] / 32768.0));
  s.endAbs = (float)endMax;
  return s;
}

int main(int argc, char** argv) {
  std::string out = argc > 1 ? argv[1] : "out/audio";
  std::filesystem::create_directories(out);
  const int L = kDefaultSampleLen, N = kDefaultSampleSlice;
  static int16_t a[kNumSamplePresets][kDefaultSampleLen];
  static int16_t b[kDefaultSampleLen];
  Stat st[kNumSamplePresets][16];
  double ms[kNumSamplePresets];

  for (int p = 0; p < kNumSamplePresets; ++p) {
    double best = 1e9;
    for (int rep = 0; rep < 5; ++rep) {
      auto t0 = std::chrono::steady_clock::now();
      generateSamplePreset(p, a[p]);
      double d = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      if (d < best) best = d;
    }
    ms[p] = best;
    CHECK(strlen(samplePresetName(p)) <= 8 && strlen(samplePresetName(p)) > 0, "name of %d", p);
    for (int s = 0; s < 16; ++s) st[p][s] = analyse(a[p] + s * N, N);
  }

  // (2) deterministic, and independent of what was generated before
  for (int p = kNumSamplePresets - 1; p >= 0; --p) {
    generateSamplePreset(p, b);
    CHECK(memcmp(a[p], b, sizeof b) == 0, "preset %d (%s) is not deterministic", p, samplePresetName(p));
  }

  // (4) preset 0 == the historical default sample (FNV-1a of the pre-refactor output)
  {
    int16_t d[kDefaultSampleLen];
    generateDefaultSample(d);
    CHECK(memcmp(d, a[0], sizeof d) == 0, "generateDefaultSample != preset 0");
    unsigned long long h = 1469598103934665603ull;
    for (int i = 0; i < L; ++i) { h ^= (uint16_t)d[i]; h *= 1099511628211ull; }
    // The golden hash depends on the C library's float math (sinf/expf...): it matches the development machine, not every CI
    // runner. Determinism (2) and preset 0 == the default sample (above) are checked everywhere; the golden value only with
    // CW_STRICT_GOLDEN=1 in the environment, otherwise a mismatch is reported as a warning.
    if (h != 10935263357312262150ull) {
      if (getenv("CW_STRICT_GOLDEN")) CHECK(false, "party kit changed: hash %llu", h);
      else printf("WARNING party kit hash %llu differs from the development machine (float math of this C library?)\n", h);
    }
  }

  // (1) per-slice sanity, (decay) ends at zero
  for (int p = 0; p < kNumSamplePresets; ++p)
    for (int s = 0; s < 16; ++s) {
      const Stat& x = st[p][s];
      CHECK(x.rms > 0.02f, "%d:%d %s rms %.4f too quiet", p, s, samplePresetName(p), x.rms);
      CHECK(x.peak > 0.45f && x.peak < 0.8f, "%d:%d peak %.3f", p, s, x.peak);
      CHECK(x.rms == x.rms && x.peak == x.peak, "NaN %d:%d", p, s);
      CHECK(x.endAbs < 0.01f, "%d:%d does not end at zero (%.3f)", p, s, x.endAbs);
      CHECK(a[p][s * N] == 0, "%d:%d does not start at zero", p, s);
      // no DC carried between slices: mean of the slice stays small vs. rms
      double mean = 0;
      for (int i = 0; i < N; ++i) mean += a[p][s * N + i] / 32768.0;
      mean /= N;
      CHECK(fabs(mean) < 0.5 * st[p][s].rms + 0.01, "%d:%d DC %.3f", p, s, mean);
    }

  // drum kits decay: the last quarter is quieter than the first quarter
  for (int p : {3, 5, 6, 10, 12, 13, 17})
    for (int s = 0; s < 16; ++s) {
      if (p == 3 && (s == 8 || s == 9 || s == 14 || s == 6 || s == 12)) continue;  // reversed / rolls / multi-hit
      if (p == 10 && (s == 7 || s == 14 || s == 15 || s == 6)) continue;
      if (p == 12 && (s == 8 || s == 13)) continue;
      if (p == 13 && (s == 12 || s == 13 || s == 14)) continue;
      CHECK(st[p][s].tailRatio < 0.8f, "%d:%d %s not decaying (tail/head %.2f)", p, s, samplePresetName(p), st[p][s].tailRatio);
    }

  // low / high character
  CHECK(st[5][0].zcrHz < 450.f, "SUBKIT kick should be low (%.0f Hz)", st[5][0].zcrHz);
  CHECK(st[5][7].zcrHz < 450.f, "SUBKIT tom lo should be low (%.0f Hz)", st[5][7].zcrHz);
  CHECK(st[5][13].zcrHz < 120.f, "SUBKIT sub should be low (%.0f Hz)", st[5][13].zcrHz);
  CHECK(st[6][0].zcrHz < 600.f, "PUNCHKIT kick low (%.0f Hz)", st[6][0].zcrHz);
  CHECK(st[11][8].zcrHz < 150.f, "TRAP 808 low (%.0f Hz)", st[11][8].zcrHz);
  CHECK(st[10][1].zcrHz < 120.f, "DNB sub low (%.0f Hz)", st[10][1].zcrHz);
  CHECK(st[3][0].zcrHz < st[3][10].zcrHz, "BREAKS kick below hat");
  for (int p : {5, 6, 10, 12})
    for (int s : {p == 5 ? 3 : (p == 6 ? 5 : (p == 10 ? 4 : 11))})
      CHECK(st[p][s].zcrHz > 2500.f, "%s hat should be bright (%.0f Hz)", samplePresetName(p), st[p][s].zcrHz);
  CHECK(st[5][4].zcrHz > 2500.f, "SUBKIT open hat bright");
  for (int s = 0; s < 6; ++s) CHECK(st[11][s].zcrHz > 2500.f, "TRAP roll %d bright (%.0f)", s, st[11][s].zcrHz);

  // (3) timing
  double tot = 0;
  for (int p = 0; p < kNumSamplePresets; ++p) {
    printf("preset %2d %-8s %6.2f ms\n", p, samplePresetName(p), ms[p]);
    tot += ms[p];
    CHECK(ms[p] < 15.0, "%s generation %.1f ms (>15 ms host target)", samplePresetName(p), ms[p]);
  }
  printf("total %.1f ms\n", tot);

  // (5) WAVs and report
  FILE* rep = fopen((out + "/sample_sets_report.txt").c_str(), "w");
  std::vector<int16_t> all;
  for (int p = 0; p < kNumSamplePresets; ++p) {
    char nm[96];
    snprintf(nm, sizeof nm, "/sample_set_%02d_%s.wav", p, samplePresetName(p));
    writeWav(out + nm, std::vector<int16_t>(a[p], a[p] + L));
    all.insert(all.end(), a[p], a[p] + L);
    all.insert(all.end(), (size_t)(0.3 * kDefaultSampleRate), 0);
    if (rep) {
      fprintf(rep, "== %02d %s  (%.2f ms)\n slice   peak    rms  zcr_Hz tail/head\n", p, samplePresetName(p), ms[p]);
      for (int s = 0; s < 16; ++s)
        fprintf(rep, "  %2d   %.3f  %.3f  %6.0f  %.2f\n", s, st[p][s].peak, st[p][s].rms, st[p][s].zcrHz, st[p][s].tailRatio);
    }
  }
  writeWav(out + "/sample_sets_all.wav", all);
  if (rep) fclose(rep);

  printf(fails ? "sample_demo: %d FAILURES\n" : "sample_demo: ok (%d)\n", fails ? fails : kNumSamplePresets);
  return fails ? 1 : 0;
}
