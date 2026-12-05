// Output headroom check (ctest headroom): every mode, PARTY and the busiest combinations at MAXIMUM volume (VOLUME 10) and at the
// default (8). Reports, from the engine's own output-stage meters: highest |mix| before the limiter, how often the mix went past full
// scale, how often the soft knee (above 0.7) was reached, the highest output, and the number of int16 samples at / near full scale.
//   headroom_demo
#include <math.h>
#include <stdio.h>
#include <vector>
#include "engine/Engine.h"
namespace cw { extern double gRmsOld, gRmsNew; }
using namespace cw;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

struct R {
  Engine e;
  std::vector<int16_t> out;
  void run(float sec) { int n = (int)(sec * kSampleRate); int16_t b[kBlock]; while (n > 0) { int c = n > kBlock ? kBlock : n; e.render(b, c); out.insert(out.end(), b, b + c); n -= c; } }
  void drag(float sec, float x0, float y0, float x1, float y1) {
    int fr = (int)(sec * 60);
    for (int i = 0; i < fr; ++i) { float t = fr > 1 ? (float)i / (fr - 1) : 0; e.touch(true, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t); run(1.f / 60.f); }
    e.touch(false, x1, y1);
  }
};

static void scenario(int id, float vol, const char* name) {
  R r; r.e.init(); r.e.setMasterVolume(vol); r.e.setScale(2, 2, 2); r.e.setBpm(124);
  r.e.seedPartyLoop(); r.e.setSpace(0.75f);   // PARTY as shipped
  r.e.setMode(0); r.e.setProgram(0, 4); r.e.setArp(true); r.e.setFxType(4);
  r.drag(0.3f, 0.3f, 0.5f, 0.3f, 0.5f);  // first touch wakes the loop
  float a, b, c, d; r.e.limiterReport(a, b, c, d);
  switch (id) {
    case 0: r.drag(3, 0.2f, 0.9f, 0.9f, 0.1f); r.drag(3, 0.9f, 0.2f, 0.1f, 0.8f); break;                                   // PARTY + KAOS SUPRSAW arp
    case 1: r.e.setMode(1); r.e.setProgram(1, 1); r.e.seqPlay(true); for (int i = 0; i < 40; ++i) { r.e.padHit(i % 16, 1.f); r.run(0.12f); } break;  // PADS
    case 2: r.e.setMode(2); r.e.setProgram(2, 0); r.drag(3, 0.2f, 0.2f, 0.8f, 0.8f); r.drag(3, 0.8f, 0.3f, 0.2f, 0.7f); break;       // SAMPLE
    case 3: for (int k = 0; k < 20; ++k) { int n0 = 48 + (k * 5) % 24; r.e.keyOn(n0, 1.f, 2); r.e.keyOn(n0 + 4, 1.f, 2); r.e.keyOn(n0 + 7, 1.f, 2); r.e.keyOn(n0 + 11, 1.f, 2); r.run(0.25f); r.e.keysAllOff(); } break;  // PIANO ORGAN 7th
    case 4: r.e.gtrSetTone(2); for (int k = 0; k < 12; ++k) { for (int s = 0; s < 6; ++s) r.e.gtrPluck(s, 40 + 5 * s + (s > 3), 1.f, s * 8, 0); r.run(0.4f); } break;  // GUITAR ELEC strums
    case 5: r.e.gridAuto(true); r.e.gridScene(2); r.run(10.f); break;                                                         // GRID scene C + auto
    case 6:  // everything at once
      r.e.gridAuto(true); r.e.gridScene(2);
      for (int k = 0; k < 16; ++k) {
        r.e.keyOn(52 + k % 8, 1.f, 2); r.e.keyOn(56 + k % 8, 1.f, 2); r.e.keyOn(59 + k % 8, 1.f, 2);
        for (int s = 0; s < 6; ++s) r.e.gtrPluck(s, 40 + 5 * s, 1.f, s * 6, 0);
        r.e.padHit(k % 16, 1.f);
        r.drag(0.3f, 0.2f + 0.05f * (k % 10), 0.8f, 0.8f, 0.2f);
      }
      break;
  }
  r.e.limiterReport(a, b, c, d);
  double rOld = gRmsOld, rNew = gRmsNew;
  int clipped = 0, near = 0; for (int16_t v : r.out) { if (abs(v) >= 32700) ++clipped; else if (abs(v) >= 29500) ++near; }
  printf("%-26s vol %.1f | pre-limiter peak %.2f, mix > FS %5.2f %% of samples, soft knee %5.2f %% | out peak %.3f | int16 full-scale %d, > 0.9 FS %d | RMS old stage %.3f -> new %.3f (%+.1f dB)\n",
         name, vol, a, c, d, b, clipped, near, rOld * vol, rNew * vol, 20 * log10(rNew / rOld));
  CHECK(clipped == 0);
  CHECK(b <= vol + 0.001f);
}

int main() {
  static const char* names[] = {"PARTY + KAOS arp", "PADS HOUSE + seq", "SAMPLE melody", "PIANO ORGAN 7th chords", "GUITAR ELEC strums", "GRID scene C auto", "everything at once"};
  for (int v = 0; v < 2; ++v)
    for (int i = 0; i < 7; ++i) scenario(i, v ? 0.8f : 1.0f, names[i]);
  printf(g_fail ? "headroom: %d FAILED\n" : "headroom: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
