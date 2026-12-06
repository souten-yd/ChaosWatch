// ChaosWatch - 20 synthesized sample sets (see SamplePresets.h).
#include "engine/SamplePresets.h"

#include <math.h>
#include <string.h>

#include "engine/SampleParts.h"

namespace cw {

using namespace dsp;
using namespace smp;

namespace {

constexpr int N = kSliceN;
// Pitches (Hz), D minor centred.
const float D1 = 36.71f, A1 = 55.f, F1 = 43.65f, G1 = 49.f;
const float D2 = 73.42f, F2 = 87.31f, G2 = 98.f, A2 = 110.f;
const float D3 = 146.83f, D4 = 293.66f, D5 = 587.33f, F4 = 349.23f, A4 = 440.f, C5 = 523.25f;
inline float H(float midi) { return mtof(midi); }

const char* const kNames[kNumSamplePresets] = {
    "PARTY",  "VOCAL",  "STABS",  "BREAKS",  "LOFIKEY", "SUBKIT",  "PUNCHKIT", "BLIPS",   "CINEMA", "AMBIENT",
    "DNB",    "TRAP",   "DISCO",  "AFRO",    "GAMELAN", "SYNTHWAV", "DUBTECH",  "MALLETS", "GLITCH", "NATURE"};

// Chord note sets (semitones from the root passed in).
const float Dm7[] = {0, 3, 7, 10}, Gm7[] = {-7, -4, 0, 3}, Am7[] = {-5, -2, 2, 5}, Cmaj7[] = {-2, 2, 5, 9};
const float Bbmaj7[] = {-4, 0, 3, 7}, Fmaj7[] = {-9, -5, -2, 2}, Dm9[] = {0, 3, 7, 10, 14}, Dsus[] = {0, 5, 7, 12};
const float Dmin[] = {0, 3, 7}, Gmin[] = {-7, -4, 0}, Amaj[] = {-5, -1, 2}, Bbmaj[] = {-4, 0, 3};
const float Pow[] = {0, 7, 12}, Oct[] = {0, 12, 24}, Cluster[] = {0, 1, 6, 7, 13}, Fifth[] = {-24, -17, -12};

void preset0(int s, float* b) {  // PARTY (the original default sample, unchanged)
  const float D3_ = 146.83f, D4_ = 293.66f;
  switch (s) {
    case 0: vocal(b, D4_ * 0.95f, D4_ * 1.12f, 600, 750, 1900, 1200, 0.01f, 5.f); break;
    case 1: vocal(b, D4_ * 1.12f, D4_ * 0.8f, 450, 800, 2000, 1250, 0.012f, 4.f); break;
    case 2: vocal(b, D4_, D4_, 320, 350, 800, 760, 0.02f, 1.5f); break;
    case 3: vocal(b, D4_ * 1.5f, D4_ * 1.5f, 800, 780, 1200, 1150, 0.018f, 2.f); break;
    case 4: { static const float n[] = {0, 3, 7, 10}; stab(b, n, 4, D3_ * 2.f, 7.f); break; }
    case 5: { static const float n[] = {-7, -3, 0}; stab(b, n, 3, D3_ * 2.f, 7.f); break; }
    case 6: { static const float n[] = {-5, -2, 2, 5}; stab(b, n, 4, D3_ * 2.f, 7.f); break; }
    case 7: { static const float n[] = {-2, 2, 5, 12}; stab(b, n, 4, D3_ * 2.f, 7.f); break; }
    case 8: brass(b, D3_ * 2.f, 0.f, 3.f); break;
    case 9: brass(b, D3_ * 3.f, 0.f, 3.f); break;
    case 10: brass(b, D3_ * 2.378f, 0.f, 5.f); break;
    case 11: brass(b, D3_ * 4.f, 1.f, 2.f); break;
    case 12: zap(b); break;
    case 13: riser(b); break;
    case 14: bell(b); break;
    case 15: cheer(b); break;
  }
}

void preset1(int s, float* b) {  // VOCAL
  struct V { float f0a, f0b, f1a, f1b, f2a, f2b, vib, dec; };
  static const V v[] = {
      {1.0f, 1.0f, 730, 730, 1090, 1090, 0.012f, 2.5f},  // AH
      {1.0f, 1.0f, 530, 530, 1840, 1840, 0.012f, 2.5f},  // EH
      {1.1f, 1.1f, 270, 270, 2290, 2290, 0.012f, 2.5f},  // EE
      {0.9f, 0.9f, 570, 570, 840, 840, 0.012f, 2.5f},    // OH
      {0.9f, 0.9f, 300, 300, 870, 870, 0.016f, 2.0f},    // OO
      {1.0f, 1.15f, 270, 730, 2290, 1090, 0.01f, 3.5f},  // YA
      {0.85f, 1.0f, 300, 570, 870, 840, 0.01f, 3.5f},    // WO
      {1.1f, 1.25f, 530, 270, 1840, 2290, 0.008f, 6.f},  // HEY
      {1.0f, 0.9f, 400, 730, 1500, 1090, 0.01f, 4.f},    // NA
      {0.95f, 0.9f, 350, 700, 1200, 1100, 0.012f, 3.5f}, // MA
      {1.0f, 0.95f, 450, 650, 1700, 1100, 0.006f, 9.f},  // DA
      {0.9f, 0.85f, 380, 600, 1000, 1000, 0.006f, 9.f},  // BA
      {1.0f, 1.0f, 730, 730, 1090, 1090, 0.004f, 7.f},   // HA (breathy)
      {1.0f, 1.0f, 500, 500, 1500, 1500, 0.f, 6.f},      // SHH (noise only)
      {1.1f, 0.8f, 730, 270, 1090, 2290, 0.012f, 3.f},   // AYE
      {1.0f, 0.8f, 600, 570, 1500, 840, 0.012f, 3.f},    // UH-OH
  };
  const V& x = v[s];
  if (s != 13) vocal(b, D4 * x.f0a, D4 * x.f0b, x.f1a, x.f1b, x.f2a, x.f2b, x.vib, x.dec);
  if (s == 8 || s == 9) noiseSweep(b, 0, 0.03f, 300, 300, 2.f, 0.3f, 0.35f);
  if (s == 10 || s == 11) noiseSweep(b, 0, 0.02f, s == 10 ? 3500.f : 400.f, 1000, 1.5f, 0.2f, 0.6f);
  if (s == 12) noiseSweep(b, 0, 0.2f, 1500, 2500, 1.f, 0.3f, 0.45f);
  if (s == 13) noiseSweep(b, 0, 0.23f, 5500, 4500, 1.2f, 0.3f, 0.7f);
  if (s == 15) gate(b, 0.11f, 0.135f);
}

void preset2(int s, float* b) {  // STABS
  const float r = D3 * 2.f;
  switch (s) {
    case 0: stab(b, Dm7, 4, r, 7.f); break;
    case 1: stab(b, Gm7, 4, r, 7.f); break;
    case 2: stab(b, Am7, 4, r, 7.f); break;
    case 3: stab(b, Cmaj7, 4, r, 7.f); break;
    case 4: stab(b, Bbmaj7, 4, r, 7.f); break;
    case 5: stab(b, Fmaj7, 4, r, 7.f); break;
    case 6: case 7: case 8: {  // organ stabs: drawbar sines
      const float* ch = s == 6 ? Dmin : (s == 7 ? Gmin : Amaj);
      for (int k = 0; k < 3; ++k) {
        float hz = r * exp2f(ch[k] / 12.f);
        for (int h = 1; h <= 4; ++h) tone(b, 0, hz * h, hz * h, 0.2f, 0.004f, 0.08f, 1.f / h);
      }
      break;
    }
    case 9: stab(b, Pow, 3, D3, 6.f); break;
    case 10: { static const float n[] = {-7, 0, 5}; stab(b, n, 3, D3, 6.f); break; }
    case 11: { static const float n[] = {-5, 2, 7}; stab(b, n, 3, D3, 6.f); break; }
    case 12: stab(b, Dm7, 4, r, 10.f); echo(b, 0.0625f, 0.5f); break;
    case 13: stab(b, Dm9, 5, r, 6.f); break;
    case 14: stab(b, Dsus, 4, r, 7.f); break;
    case 15: stab(b, Oct, 3, D3, 7.f); break;
  }
}

void preset3(int s, float* b) {  // BREAKS
  const int q = 1000, e8 = 500;
  switch (s) {
    case 0: kick(b, 0, 140, 50, 0.025f, 0.12f, 1.8f, 0.3f); hat(b, 2 * q, 0.03f, 6000, 0.5f); break;
    case 1: snare(b, 0, 200, 0.05f, 0.09f, 1500, 1.f); break;
    case 2: snare(b, 0, 190, 0.03f, 0.04f, 1800, 0.25f); snare(b, 1800, 190, 0.03f, 0.05f, 1800, 0.3f); break;
    case 3: kick(b, 0, 140, 50, 0.025f, 0.1f, 1.8f, 0.3f); snare(b, 2 * q, 200, 0.05f, 0.09f, 1500, 0.9f); break;
    case 4: tom(b, 0, 220, 150, 0.12f, 1.f); break;
    case 5: tom(b, 0, 130, 80, 0.16f, 1.f); break;
    case 6: kick(b, 0, 140, 50, 0.025f, 0.1f, 1.8f, 0.3f);
            hat(b, 0, 0.025f, 6000, 0.4f); hat(b, 1333, 0.025f, 6000, 0.3f); hat(b, 2000, 0.025f, 6000, 0.4f); hat(b, 3333, 0.025f, 6000, 0.3f); break;
    case 7: cymbal(b, 0, 0.14f, 1.f); break;
    case 8: cymbal(b, 0, 0.12f, 1.f); reverse(b, 0, N); break;
    case 9: for (int k = 0; k < 4; ++k) snare(b, k * 700, 200, 0.04f, 0.06f, 1500, 0.4f + 0.2f * k); break;
    case 10: hat(b, 0, 0.12f, 5000, 0.8f); break;
    case 11: kick(b, 0, 140, 50, 0.025f, 0.09f, 1.8f, 0.3f); kick(b, 1400, 135, 50, 0.025f, 0.09f, 1.8f, 0.3f, 0.8f); break;
    case 12: kick(b, 0, 140, 50, 0.025f, 0.08f, 1.8f, 0.3f); snare(b, q, 190, 0.03f, 0.04f, 1800, 0.3f);
             snare(b, 2 * q, 200, 0.05f, 0.09f, 1500, 0.9f); kick(b, 3 * q, 130, 50, 0.025f, 0.08f, 1.8f, 0.3f, 0.8f); break;
    case 13: click(b, 0, 1700, 0.015f, 0.9f); hat(b, e8, 0.04f, 6000, 0.6f); break;
    case 14: tom(b, 0, 240, 170, 0.07f, 1.f); tom(b, 1300, 180, 120, 0.07f, 1.f); tom(b, 2600, 130, 80, 0.09f, 1.f); break;
    case 15: kick(b, 0, 140, 50, 0.025f, 0.1f, 1.8f, 0.3f); snare(b, 2 * q, 200, 0.05f, 0.09f, 1500, 0.9f); crush(b, 5, 3); break;
  }
}

void preset4(int s, float* b) {  // LOFIKEY
  const float* chs[] = {Dm9, Gm7, Am7, Cmaj7, Bbmaj7, Fmaj7, Dm7, Dsus};
  if (s < 8 || s == 12 || s == 13) {
    const float* ch = s < 8 ? chs[s] : (s == 12 ? Dm9 : Am7);
    int nn = (s == 0 || s == 12) ? 5 : 4;
    for (int k = 0; k < nn; ++k) fmTone(b, k * 40, D3 * 2.f * exp2f(ch[k] / 12.f), 1.f, 1.1f, 0.12f, 0.35f, 0.5f);
  } else if (s < 12) {
    static const float n[] = {D4, F4, A4, C5};
    fmTone(b, 0, n[s - 8], 1.f, 1.3f, 0.1f, 0.3f, 1.f);
  } else if (s == 14) {
    fmTone(b, 0, D2, 1.f, 0.8f, 0.1f, 0.3f, 1.f);
  } else {
    dust(b, 0, 0.25f, 120, 0.2f, 3);
  }
  wow(b, 0.006f, 4.f);
  lowpass(b, s == 15 ? 6000.f : 2600.f);
  if (s != 15) dust(b, 0, 0.25f, 40, 0.05f, 7 + s);
}

void preset5(int s, float* b) {  // SUBKIT (long analog kits)
  switch (s) {
    case 0: kick(b, 0, 130, 46, 0.05f, 0.22f, 1.2f, 0.06f); break;
    case 1: snare(b, 0, 185, 0.06f, 0.1f, 1000, 1.f); break;
    case 2: clap(b, 0, 0.1f, 1300, 1.f); break;
    case 3: hat(b, 0, 0.03f, 7000, 1.f); break;
    case 4: hat(b, 0, 0.14f, 6000, 1.f); break;
    case 5: tom(b, 0, 210, 140, 0.16f, 1.f); break;
    case 6: tom(b, 0, 150, 100, 0.18f, 1.f); break;
    case 7: tom(b, 0, 115, 68, 0.2f, 1.f); break;
    case 8: click(b, 0, 1750, 0.012f, 1.f); break;
    case 9: cowbell(b, 0, 560, 0.1f, 1.f); break;
    case 10: conga(b, 0, 300, 0.12f, 0.6f, 1.f); break;
    case 11: shaker(b, 0, 0.1f, 0.03f, 6000, 1.f); break;
    case 12: click(b, 0, 2500, 0.03f, 1.f); break;
    case 13: tone(b, 0, D1, D1, 0.25f, 0.003f, 0.35f, 1.f); break;
    case 14: tone(b, 0, A1, A1, 0.25f, 0.003f, 0.3f, 1.f); break;
    case 15: kick(b, 0, 110, 38, 0.07f, 0.3f, 1.6f, 0.15f); break;
  }
}

void preset6(int s, float* b) {  // PUNCHKIT (hard, short)
  switch (s) {
    case 0: kick(b, 0, 220, 58, 0.012f, 0.07f, 3.f, 0.7f); break;
    case 1: kick(b, 0, 260, 70, 0.01f, 0.05f, 4.f, 0.8f); break;
    case 2: snare(b, 0, 220, 0.025f, 0.05f, 1800, 1.f); break;
    case 3: snare(b, 0, 250, 0.02f, 0.035f, 2500, 1.f); break;
    case 4: clap(b, 0, 0.06f, 1600, 1.f); break;
    case 5: hat(b, 0, 0.018f, 7500, 1.f); break;
    case 6: hat(b, 0, 0.012f, 6500, 1.f); break;
    case 7: hat(b, 0, 0.08f, 7000, 1.f); break;
    case 8: tom(b, 0, 240, 170, 0.06f, 1.f); break;
    case 9: tom(b, 0, 170, 110, 0.07f, 1.f); break;
    case 10: tom(b, 0, 120, 75, 0.08f, 1.f); break;
    case 11: click(b, 0, 1900, 0.008f, 1.f); break;
    case 12: cowbell(b, 0, 600, 0.05f, 1.f); break;
    case 13: click(b, 0, 2800, 0.015f, 1.f); break;
    case 14: shaker(b, 0, 0.05f, 0.012f, 7000, 1.f); break;
    case 15: kick(b, 0, 220, 58, 0.012f, 0.07f, 3.f, 0.7f); snare(b, 2000, 220, 0.025f, 0.05f, 1800, 0.9f); break;
  }
}

void preset7(int s, float* b) {  // BLIPS
  switch (s) {
    case 0: blip(b, 0, 220, 880, 0.16f, 0.5f, 0, 1.f); break;
    case 1: blip(b, 0, 988, 988, 0.05f, 0.5f, 0, 1.f); blip(b, 800, 1319, 1319, 0.18f, 0.5f, 0, 1.f); break;
    case 2: blip(b, 0, 2400, 220, 0.2f, 0.25f, 0, 1.f); break;
    case 3: { static const float n[] = {D4, F4, A4, D5}; for (int k = 0; k < 4; ++k) blip(b, k * 900, n[k], n[k], 0.05f, 0.5f, 0, 1.f); break; }
    case 4: lfsrNoise(b, 0, 0.22f, 9000, false, 0.1f, 1.f); break;
    case 5: lfsrNoise(b, 0, 0.22f, 4000, true, 0.1f, 1.f); break;
    case 6: blip(b, 0, 330, 330, 0.11f, 0, 4, 1.f); blip(b, 1800, 440, 440, 0.11f, 0, 4, 1.f); break;
    case 7: blip(b, 0, 150, 150, 0.1f, 0.5f, 0, 1.f); blip(b, 1800, 105, 105, 0.15f, 0.5f, 0, 1.f); break;
    case 8: { static const float n[] = {D4, F4, A4, D5, F4 * 2.f, A4 * 2.f}; for (int k = 0; k < 6; ++k) blip(b, k * 600, n[k], n[k], 0.04f, 0.25f, 0, 1.f); break; }
    case 9: lfsrNoise(b, 0, 0.1f, 6000, false, 0.03f, 0.8f); blip(b, 0, 600, 100, 0.12f, 0.5f, 0, 0.7f); break;
    case 10: blip(b, 0, 880, 880, 0.08f, 0.5f, 0, 1.f); break;
    case 11: lfsrNoise(b, 0, 0.24f, 3500, false, 0.08f, 1.f); lowpass(b, 1800); break;
    case 12: blip(b, 0, D2, D2, 0.23f, 0.25f, 0, 1.f); break;
    case 13: blip(b, 0, D5, D5 * 1.03f, 0.22f, 0.125f, 4, 1.f); break;
    case 14: { static const float n[] = {D5, A4, F4, D4}; for (int k = 0; k < 4; ++k) blip(b, k * 900, n[k], n[k], 0.05f, 0.5f, 0, 1.f); break; }
    case 15: blip(b, 0, D4, D4, 0.22f, 0.5f, 0, 0.7f); blip(b, 0, A4, A4, 0.22f, 0.5f, 0, 0.7f); break;
  }
}

void preset8(int s, float* b) {  // CINEMA
  switch (s) {
    case 0: kick(b, 0, 120, 28, 0.08f, 0.2f, 1.5f, 0.2f); noiseSweep(b, 0, 0.15f, 900, 150, 0.8f, 0.05f, 0.7f); break;
    case 1: brass(b, 73.4f, 0.f, 1.5f); brass(b, 73.4f * 1.5f, 0.f, 1.5f); break;
    case 2: modalBar(b, 0, 440, 0.18f, kRatioGamelan, 4, 1.f); noiseSweep(b, 0, 0.01f, 4000, 4000, 1.f, 0.1f, 0.5f); break;
    case 3: riser(b); break;
    case 4: noiseSweep(b, 0, 0.24f, 5000, 300, 2.5f, 0.1f, 1.f); break;
    case 5: cymbal(b, 0, 0.12f, 1.f); reverse(b, 0, N); break;
    case 6: padChord(b, 0, Dmin, 3, D3 * 2.f, 0.23f, 0.01f, 0.05f, 3500, 1.f); break;
    case 7: tone(b, 0, 90, 25, 0.24f, 0.003f, 0.25f, 1.f); break;
    case 8: noiseSweep(b, 0, 0.24f, 200, 3000, 1.5f, 0.5f, 1.f); break;
    case 9: kick(b, 0, 70, 42, 0.03f, 0.05f, 1.f, 0.f); kick(b, 1800, 70, 42, 0.03f, 0.06f, 1.f, 0.f, 0.8f); lowpass(b, 200); break;
    case 10: padChord(b, 0, Cluster, 5, D4, 0.23f, 0.03f, 0.06f, 3000, 1.f); break;
    case 11: noiseSweep(b, 0, 0.24f, 110, 90, 1.2f, 0.3f, 1.f); lowpass(b, 200); break;
    case 12: tom(b, 0, 110, 55, 0.14f, 1.f); echo(b, 0.07f, 0.45f); break;
    case 13: modalBar(b, 0, 1568, 0.15f, kRatioBell, 4, 1.f); echo(b, 0.05f, 0.5f); break;
    case 14: brass(b, D3 * 2.f, 0.f, 4.f); kick(b, 0, 100, 35, 0.05f, 0.08f, 1.5f, 0.1f, 0.8f); break;
    case 15: noiseSweep(b, 0, 0.24f, 3000, 200, 1.5f, 0.3f, 1.f); break;
  }
}

void preset9(int s, float* b) {  // AMBIENT
  Rng r;
  r.s = 0x9ABCu + s;
  switch (s) {
    case 0: padChord(b, 0, Dm7, 4, D3, 0.25f, 0.1f, 0.1f, 900, 1.f); break;
    case 1: padChord(b, 0, Dsus, 4, D3, 0.25f, 0.1f, 0.1f, 1100, 1.f); break;
    case 2: padChord(b, 0, Amaj, 3, A2 * 2.f, 0.25f, 0.1f, 0.1f, 1000, 1.f); break;
    case 3: fmTone(b, 0, D5, 3.5f, 1.2f, 0.5f, 0.5f, 1.f, 0.08f); break;
    case 4: noiseSweep(b, 0, 0.25f, 400, 900, 2.f, 0.5f, 1.f); break;
    case 5: for (int k = 0; k < 14; ++k) tone(b, (int)(r.uni() * 3500), 1500 + r.uni() * 3000, 1500 + r.uni() * 3000, 0.02f, 0.004f, 0.01f, 0.5f); break;
    case 6: padChord(b, 0, Fifth, 3, D2, 0.25f, 0.08f, 0.08f, 400, 1.f); break;
    case 7: for (int k = 0; k < 3; ++k) { float h = 500 + 300 * k; tone(b, k * 1100, h, h * 1.6f, 0.07f, 0.004f, 0.03f, 1.f); } break;
    case 8: for (int k = 0; k < 5; ++k) modalBar(b, (int)(r.uni() * 3000), 1568 * (1.f + (k % 3) * 0.25f), 0.08f, kRatioBell, 3, 0.5f); break;
    case 9: { static const float n[] = {0, 4, 7, 11}; padChord(b, 0, n, 4, A2 * 2.f, 0.25f, 0.1f, 0.1f, 1300, 1.f); break; }
    case 10: padChord(b, 0, Fifth, 3, D3, 0.25f, 0.12f, 0.1f, 600, 1.f); break;
    case 11: noiseSweep(b, 0, 0.25f, 1500, 1500, 0.7f, 0.5f, 1.f); lowpass(b, 1200); break;
    case 12: fmTone(b, 0, 659.25f, 2.f, 1.f, 0.4f, 0.5f, 1.f, 0.08f); break;
    case 13: modalBar(b, 0, 880, 0.2f, kRatioBell, 4, 1.f); echo(b, 0.07f, 0.55f); break;
    case 14: padChord(b, 0, Dm7, 4, D3, 0.25f, 0.2f, 0.05f, 1400, 1.f); break;
    case 15: padChord(b, 0, Fifth, 3, D1 * 2.f, 0.25f, 0.1f, 0.1f, 300, 1.f); break;
  }
}

void preset10(int s, float* b) {  // DNB
  switch (s) {
    case 0: reese(b, 0, D2, 0.24f, 500, 1500, 1.f); break;
    case 1: tone(b, 0, D1, D1, 0.24f, 0.003f, 0.5f, 1.f); break;
    case 2: snare(b, 0, 220, 0.03f, 0.06f, 1800, 1.f); break;
    case 3: kick(b, 0, 170, 52, 0.015f, 0.1f, 2.f, 0.4f); break;
    case 4: hat(b, 0, 0.02f, 7000, 1.f); break;
    case 5: cymbal(b, 0, 0.08f, 0.7f); tone(b, 0, 3200, 3200, 0.1f, 0.001f, 0.03f, 0.3f); break;
    case 6: kick(b, 0, 170, 52, 0.015f, 0.08f, 2.f, 0.4f); hat(b, 1000, 0.02f, 7000, 0.4f); snare(b, 2000, 220, 0.03f, 0.06f, 1800, 0.9f); hat(b, 3000, 0.02f, 7000, 0.4f); break;
    case 7: for (int k = 0; k < 5; ++k) snare(b, k * 700, 220, 0.02f, 0.035f, 1800, 0.35f + 0.15f * k); break;
    case 8: reese(b, 0, F2, 0.24f, 400, 2000, 1.f); break;
    case 9: reese(b, 0, G2, 0.24f, 1800, 400, 1.f); break;
    case 10: kick(b, 0, 100, 44, 0.03f, 0.18f, 1.5f, 0.1f); break;
    case 11: snare(b, 0, 220, 0.03f, 0.06f, 1800, 0.9f); cymbal(b, 0, 0.1f, 0.5f); break;
    case 12: hat(b, 0, 0.015f, 7000, 0.8f); hat(b, 1000, 0.015f, 7000, 0.6f); break;
    case 13: reese(b, 0, D2, 0.1f, 600, 1800, 1.f); break;
    case 14: kick(b, 0, 170, 52, 0.015f, 0.08f, 2.f, 0.4f); snare(b, 1300, 220, 0.03f, 0.06f, 1800, 0.9f);
             kick(b, 2000, 160, 52, 0.015f, 0.07f, 2.f, 0.4f, 0.8f); snare(b, 3000, 220, 0.02f, 0.04f, 1800, 0.3f); break;
    case 15: snare(b, 0, 220, 0.06f, 0.12f, 1500, 1.f); reverse(b, 0, N); break;
  }
}

void preset11(int s, float* b) {  // TRAP
  auto roll = [&](int hits, float a0, float a1) {
    int sp = 3900 / hits;
    for (int k = 0; k < hits; ++k) hat(b, k * sp, 0.015f, 7000, lerpf(a0, a1, hits > 1 ? (float)k / (hits - 1) : 0.f));
  };
  switch (s) {
    case 0: roll(3, 0.6f, 1.f); break;
    case 1: roll(4, 0.5f, 1.f); break;
    case 2: roll(5, 0.4f, 1.f); break;
    case 3: roll(6, 0.4f, 1.f); break;
    case 4: roll(6, 1.f, 0.4f); break;
    case 5: roll(3, 1.f, 1.f); hat(b, 3300, 0.12f, 6000, 0.8f); break;
    case 6: for (int k = 0; k < 3; ++k) hat(b, k * 1333, 0.02f, 7000, 1.f - 0.2f * k); break;
    case 7: roll(5, 0.3f, 1.f); roll(1, 0.f, 0.f); break;
    case 8: kick(b, 0, D1 * 1.8f, D1, 0.06f, 0.5f, 2.5f, 0.05f); break;
    case 9: kick(b, 0, F1 * 0.8f, A1, 0.1f, 0.5f, 2.5f, 0.05f); break;
    case 10: kick(b, 0, A1 * 1.6f, A1, 0.04f, 0.25f, 2.5f, 0.1f); break;
    case 11: clap(b, 0, 0.12f, 1400, 1.f); break;
    case 12: modalBar(b, 0, 587.33f, 0.4f, kRatioBell, 4, 1.f); lowpass(b, 3500); break;
    case 13: snare(b, 0, 200, 0.04f, 0.08f, 1500, 1.f); break;
    case 14: hat(b, 0, 0.15f, 6000, 1.f); break;
    case 15: kick(b, 0, D1 * 2.f, D1, 0.08f, 0.6f, 6.f, 0.05f); break;
  }
}

void preset12(int s, float* b) {  // DISCO
  const float r = D3 * 2.f;
  switch (s) {
    case 0: padChord(b, 0, Dm7, 4, r, 0.2f, 0.01f, 0.08f, 4500, 1.f); break;
    case 1: padChord(b, 0, Gm7, 4, r, 0.2f, 0.01f, 0.08f, 4500, 1.f); break;
    case 2: padChord(b, 0, Am7, 4, r, 0.2f, 0.01f, 0.08f, 4500, 1.f); break;
    case 3: padChord(b, 0, Bbmaj7, 4, r, 0.2f, 0.01f, 0.08f, 4500, 1.f); break;
    case 4: case 5: {
      const float* ch = s == 4 ? Dm7 : Gm7;
      for (int k = 0; k < 4; ++k) pluck(b, k * 30, D4 * exp2f(ch[k] / 12.f), 0.03f, 0.8f, 1.f);
      noiseSweep(b, 0, 0.02f, 4000, 4000, 1.f, 0.2f, 0.5f);
      break;
    }
    case 6: pluck(b, 0, D2, 0.35f, 0.5f, 1.f); break;
    case 7: pluck(b, 0, A2, 0.3f, 0.5f, 1.f); break;
    case 8: pluck(b, 0, D2, 0.2f, 0.5f, 1.f); pluck(b, 2000, D3, 0.2f, 0.5f, 1.f); break;
    case 9: clap(b, 0, 0.1f, 1500, 1.f); break;
    case 10: hat(b, 0, 0.12f, 6000, 1.f); break;
    case 11: hat(b, 0, 0.025f, 6500, 1.f); break;
    case 12: conga(b, 0, 320, 0.1f, 0.5f, 1.f); break;
    case 13: tone(b, 0, 2300, 2500, 0.2f, 0.01f, 0.4f, 1.f, 28.f, 0.02f); break;
    case 14: kick(b, 0, 140, 50, 0.03f, 0.12f, 1.4f, 0.15f); break;
    case 15: padChord(b, 0, Dm7, 4, r * 2.f, 0.2f, 0.01f, 0.08f, 5500, 1.f); break;
  }
}

void preset13(int s, float* b) {  // AFRO
  switch (s) {
    case 0: conga(b, 0, 330, 0.13f, 0.3f, 1.f); break;
    case 1: conga(b, 0, 250, 0.16f, 0.3f, 1.f); break;
    case 2: conga(b, 0, 300, 0.03f, 1.2f, 1.f); break;
    case 3: conga(b, 0, 480, 0.07f, 0.5f, 1.f); break;
    case 4: conga(b, 0, 370, 0.08f, 0.5f, 1.f); break;
    case 5: tone(b, 0, 170, 330, 0.24f, 0.004f, 0.2f, 1.f, 14.f, 0.03f); noiseSweep(b, 0, 0.02f, 1500, 1500, 1.f, 0.2f, 0.3f); break;
    case 6: shaker(b, 0, 0.12f, 0.03f, 6500, 1.f); break;
    case 7: click(b, 0, 2500, 0.03f, 1.f); break;
    case 8: cowbell(b, 0, 740, 0.09f, 1.f); break;
    case 9: cowbell(b, 0, 540, 0.09f, 1.f); break;
    case 10: modalBar(b, 0, 523.25f, 0.25f, kRatioKalimba, 3, 1.f); break;
    case 11: modalBar(b, 0, 392.f, 0.25f, kRatioKalimba, 3, 1.f); break;
    case 12: for (int k = 0; k < 3; ++k) conga(b, k * 450, 330, 0.07f, 0.4f, 0.8f); break;
    case 13: conga(b, 0, 480, 0.06f, 0.5f, 1.f); conga(b, 1200, 370, 0.07f, 0.5f, 1.f); break;
    case 14: shaker(b, 0, 0.22f, 0.04f, 6000, 1.f); break;
    case 15: tom(b, 0, 130, 85, 0.1f, 1.f); noiseSweep(b, 0, 0.02f, 2500, 2500, 1.f, 0.2f, 0.3f); break;
  }
}

void preset14(int s, float* b) {  // GAMELAN
  if (s < 8) {
    float hz = 293.66f * exp2f(s / 5.f);
    modalBar(b, 0, hz, 0.3f, kRatioGamelan, 4, 1.f);
    modalBar(b, 0, hz * 1.012f, 0.3f, kRatioGamelan, 4, 0.8f);
    return;
  }
  switch (s) {
    case 8: modalBar(b, 0, 73.42f, 0.6f, kRatioGong, 5, 1.f); modalBar(b, 0, 73.42f * 1.008f, 0.6f, kRatioGong, 5, 0.6f); break;
    case 9: modalBar(b, 0, 110.f, 0.5f, kRatioGong, 5, 1.f); break;
    case 10: modalBar(b, 0, 440.f, 0.12f, kRatioPot, 3, 1.f); break;
    case 11: modalBar(b, 0, 587.33f, 0.1f, kRatioPot, 3, 1.f); break;
    case 12: modalBar(b, 0, 220.f, 0.2f, kRatioPot, 3, 1.f); break;
    case 13: modalBar(b, 0, 349.f, 0.4f, kRatioGamelan, 4, 1.f); modalBar(b, 0, 349.f * 1.025f, 0.4f, kRatioGamelan, 4, 1.f); break;
    case 14: for (int k = 0; k < 3; ++k) modalBar(b, k * 700, 293.66f * exp2f((k + 2) / 5.f), 0.1f, kRatioGamelan, 4, 1.f); break;
    case 15: modalBar(b, 0, 147.f, 0.35f, kRatioGong, 5, 1.f); break;
  }
}

void preset15(int s, float* b) {  // SYNTHWAV
  const float r = D3 * 2.f;
  switch (s) {
    case 0: stab(b, Dm7, 4, r, 6.f); break;
    case 1: stab(b, Bbmaj7, 4, r, 6.f); break;
    case 2: stab(b, Fmaj7, 4, r, 6.f); break;
    case 3: case 4: {
      static const float n[] = {0, 3, 7, 12};
      for (int k = 0; k < 4; ++k) padChord(b, k * 1000, &n[s == 3 ? k : 3 - k], 1, D4, 0.055f, 0.003f, 0.02f, 3500, 1.f);
      break;
    }
    case 5: snare(b, 0, 190, 0.06f, 0.14f, 1500, 1.f); gate(b, 0.12f, 0.25f); break;
    case 6: tom(b, 0, 260, 140, 0.12f, 1.f); break;
    case 7: tom(b, 0, 190, 100, 0.14f, 1.f); break;
    case 8: tom(b, 0, 140, 70, 0.16f, 1.f); break;
    case 9: { static const float z[] = {0}; padChord(b, 0, z, 1, D2, 0.2f, 0.003f, 0.04f, 900, 1.f); break; }
    case 10: { static const float z[] = {0}; padChord(b, 0, z, 1, F2, 0.2f, 0.003f, 0.04f, 900, 1.f); break; }
    case 11: { static const float z[] = {0, 7}; padChord(b, 0, z, 2, D5, 0.23f, 0.02f, 0.05f, 4500, 1.f); break; }
    case 12: { static const float z[] = {0}; padChord(b, 0, z, 1, A4, 0.23f, 0.02f, 0.05f, 4500, 1.f); break; }
    case 13: { static const float z[] = {0, 12}; padChord(b, 0, z, 2, D4, 0.23f, 0.01f, 0.05f, 3000, 1.f); break; }
    case 14: clap(b, 0, 0.1f, 1500, 1.f); echo(b, 0.08f, 0.4f); break;
    case 15: noiseSweep(b, 0, 0.24f, 400, 5000, 2.5f, 0.9f, 1.f); break;
  }
}

void preset16(int s, float* b) {  // DUBTECH
  const float r = D3 * 2.f;
  const float* chs[] = {Dm7, Gm7, Am7, Bbmaj7, Dsus, Fmaj7};
  if (s < 6) {
    padChord(b, 0, chs[s], 4, r, 0.12f, 0.004f, 0.04f, 2500, 1.f);
    highpass(b, 400);
    echo(b, 0.0625f, 0.55f);
    return;
  }
  switch (s) {
    case 6: tone(b, 0, 600, 1200, 0.24f, 0.01f, 0.f, 1.f, 5.f, 0.1f); break;
    case 7: tone(b, 0, 1200, 600, 0.24f, 0.01f, 0.f, 1.f, 5.f, 0.1f); break;
    case 8: click(b, 0, 1800, 0.012f, 1.f); break;
    case 9: click(b, 0, 1800, 0.012f, 1.f); echo(b, 0.06f, 0.6f); break;
    case 10: hat(b, 0, 0.02f, 7000, 1.f); echo(b, 0.0625f, 0.5f); break;
    case 11: noiseSweep(b, 0, 0.24f, 500, 3500, 3.f, 0.5f, 1.f); break;
    case 12: { static const float z[] = {0}; padChord(b, 0, z, 1, D4, 0.1f, 0.004f, 0.04f, 2000, 1.f); highpass(b, 300); echo(b, 0.0625f, 0.65f); break; }
    case 13: modalBar(b, 0, 880, 0.15f, kRatioBell, 4, 1.f); echo(b, 0.0625f, 0.6f); break;
    case 14: kick(b, 0, 130, 50, 0.03f, 0.1f, 1.5f, 0.1f); break;
    case 15: padChord(b, 0, Dm7, 4, r, 0.06f, 0.004f, 0.02f, 2500, 1.f); highpass(b, 400); echo(b, 0.0625f, 0.8f); break;
  }
}

void preset17(int s, float* b) {  // MALLETS
  static const float n[] = {D4, F4, A4, C5};
  float hz = n[s & 3];
  switch (s >> 2) {
    case 0: modalBar(b, 0, hz, 0.12f, kRatioMarimba, 3, 1.f); break;
    case 1: modalBar(b, 0, hz, 0.4f, kRatioVibes, 3, 1.f); tone(b, 0, hz, hz, 0.24f, 0.002f, 0.4f, 0.2f, 5.f, 0.01f); break;
    case 2: modalBar(b, 0, hz * 0.5f * 2.f, 0.25f, kRatioKalimba, 3, 1.f); break;
    case 3: modalBar(b, 0, hz * 2.f, 0.22f, kRatioBell, 4, 1.f); break;
  }
}

void preset18(int s, float* b) {  // GLITCH
  switch (s) {
    case 0: click(b, 0, 3500, 0.002f, 1.f); break;
    case 1: click(b, 0, 1200, 0.004f, 1.f); break;
    case 2: padChord(b, 0, Pow, 1, D3, 0.2f, 0.002f, 0.02f, 6000, 1.f); crush(b, 3, 4); break;
    case 3: tone(b, 0, 400, 700, 0.05f, 0.002f, 0.f, 1.f); stutter(b, 0, 480); break;
    case 4: snare(b, 0, 200, 0.03f, 0.05f, 1500, 1.f); stutter(b, 0, 700); break;
    case 5: dcpop(b, 0, 0.1f, 1.f); break;
    case 6: for (int k = 0; k < 6; ++k) tone(b, k * 600, k & 1 ? 2200.f : 1200.f, k & 1 ? 2200.f : 1200.f, 0.035f, 0.002f, 0.f, 1.f); break;
    case 7: lfsrNoise(b, 0, 0.24f, 7000, true, 0.f, 1.f); highpass(b, 1200); gate(b, 0.06f, 0.08f); gate(b, 0.15f, 0.17f); break;
    case 8: tone(b, 0, 150, 1500, 0.22f, 0.01f, 0.f, 1.f, 9.f, 0.3f); break;
    case 9: tone(b, 0, 1200, 120, 0.22f, 0.01f, 0.f, 1.f, 7.f, 0.4f); break;
    case 10: hat(b, 0, 0.05f, 6000, 1.f); crush(b, 3, 5); break;
    case 11: blip(b, 0, 100, 100, 0.22f, 0.5f, 3, 1.f); break;
    case 12: lfsrNoise(b, 0, 0.1f, 12000, true, 0.04f, 1.f); lfsrNoise(b, 2000, 0.1f, 3000, false, 0.04f, 0.8f); break;
    case 13: for (int k = 0; k < 3; ++k) tone(b, k * 1200, 6000.f + k * 1000, 6000.f + k * 1000, 0.04f, 0.001f, 0.015f, 1.f); break;
    case 14: click(b, 0, 2000, 0.006f, 1.f); click(b, 2000, 1500, 0.006f, 0.8f); break;
    case 15: dust(b, 0, 0.25f, 1500, 1.f, 11); highpass(b, 2000); break;
  }
}

void preset19(int s, float* b) {  // NATURE
  switch (s) {
    case 0: noiseSweep(b, 0, 0.25f, 500, 1000, 1.6f, 0.5f, 1.f); break;
    case 1: noiseSweep(b, 0, 0.25f, 300, 1600, 1.3f, 0.35f, 1.f); break;
    case 2: noiseSweep(b, 0, 0.25f, 5000, 5000, 0.7f, 0.5f, 0.6f); dust(b, 0, 0.25f, 2500, 0.6f, 5); break;
    case 3: dust(b, 0, 0.25f, 500, 1.f, 6); noiseSweep(b, 0, 0.25f, 4000, 4000, 0.7f, 0.5f, 0.2f); break;
    case 4: tone(b, 0, 900, 1900, 0.07f, 0.002f, 0.03f, 1.f); echo(b, 0.04f, 0.4f); break;
    case 5: tone(b, 0, 700, 1500, 0.06f, 0.002f, 0.025f, 1.f); tone(b, 2000, 800, 1700, 0.06f, 0.002f, 0.025f, 0.7f); echo(b, 0.05f, 0.4f); break;
    case 6: for (int k = 0; k < 3; ++k) tone(b, k * 1100, 3000, 4500, 0.07f, 0.005f, 0.03f, 1.f, 30.f, 0.03f); break;
    case 7: tone(b, 0, 4600, 4300, 0.23f, 0.01f, 0.f, 1.f, 38.f, 0.06f); break;
    case 8: for (int k = 0; k < 5; ++k) tone(b, k * 750, 4300, 4300, 0.025f, 0.005f, 0.f, 1.f); break;
    case 9: noiseSweep(b, 0, 0.25f, 150, 70, 0.9f, 0.1f, 1.f); lowpass(b, 250); echo(b, 0.06f, 0.5f); break;
    case 10: noiseSweep(b, 0, 0.25f, 700, 300, 0.9f, 0.7f, 1.f); lowpass(b, 900); break;
    case 11: dust(b, 0, 0.25f, 150, 1.f, 9); noiseSweep(b, 0, 0.25f, 150, 150, 0.8f, 0.5f, 0.3f); lowpass(b, 1500); break;
    case 12: tone(b, 0, 420, 360, 0.1f, 0.03f, 0.f, 1.f); tone(b, 2200, 420, 340, 0.15f, 0.03f, 0.f, 1.f); break;
    case 13: tone(b, 0, 800, 600, 0.22f, 0.01f, 0.f, 1.f, 45.f, 0.25f); break;
    case 14: noiseSweep(b, 0, 0.25f, 2500, 3000, 1.5f, 0.5f, 1.f); dust(b, 0, 0.25f, 300, 0.3f, 12); break;
    case 15: noiseSweep(b, 0, 0.25f, 200, 400, 1.3f, 0.5f, 1.f); lowpass(b, 600); break;
  }
}

}  // namespace

const char* samplePresetName(int p) { return (p >= 0 && p < kNumSamplePresets) ? kNames[p] : "?"; }

void generateSamplePreset(int preset, int16_t* out) {
  if (preset < 0 || preset >= kNumSamplePresets) preset = 0;
  dsp::initTables();
  static float buf[N];
  typedef void (*Fn)(int, float*);
  static const Fn fns[kNumSamplePresets] = {preset0, preset1,  preset2,  preset3,  preset4,  preset5,  preset6,
                                            preset7, preset8,  preset9,  preset10, preset11, preset12, preset13,
                                            preset14, preset15, preset16, preset17, preset18, preset19};
  for (int s = 0; s < 16; ++s) {
    memset(buf, 0, sizeof buf);
    fns[preset](s, buf);
    // same normalisation as the party kit: common peak, short fades at both ends
    float pk = 1e-6f;
    for (int i = 0; i < N; ++i) { float a = fabsf(buf[i]); if (a > pk) pk = a; }
    float g = 0.85f / pk;
    const int fin = preset == 0 ? 32 : 8;  // party kit keeps its historical 2 ms fade-in; the others keep sharp attacks
    for (int i = 0; i < N; ++i) {
      float fade = 1.f;
      if (i < fin) fade = (float)i / fin;
      else if (N - i < 96) fade = (N - i) / 96.f;
      out[s * N + i] = (int16_t)(clampf(buf[i] * g * fade, -1.f, 1.f) * 30000.f);
    }
  }
}

}  // namespace cw
