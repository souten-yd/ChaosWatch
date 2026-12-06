// ChaosWatch - sound program / kit / scale / pattern tables.
#pragma once
#include <stdint.h>

namespace cw {

// ---------- KAOS synth programs ----------
enum Osc : uint8_t {
  O_SAW, O_SQR, O_FM, O_SUPER, O_PLUCK, O_FORMANT, O_RING, O_NOISE, O_ORGAN,
  O_GLITCH, O_WOBBLE, O_PWMPAD, O_CHIP, O_SAMPLE, O_DRUMS, O_ACID,
  // added with the sound library (programs 16..35, appended so saved indices stay valid)
  O_SYNC, O_SUB, O_REESE, O_FMBASS, O_STRINGS, O_DRONE, O_SHIMMER, O_TINES, O_CLAV, O_MALLET,
  O_GAMELAN, O_BRASS, O_WHISPER, O_CHOIR, O_WIND, O_LASER, O_BOOM, O_TOM, O_BITWAVE, O_STEPTRI
};

struct SynthProg {
  const char* name;  // <= 8 chars
  uint8_t osc;
  int8_t octave;     // offset in octaves from the base note (C3 + key)
  float cutoff;      // Hz at y = 0
  float cutoffTop;   // Hz at y = 1 (for programs where Y sweeps the filter)
  float res;         // filter Q
  float atk, rel;    // amp attack / release (s)
  float fDecay;      // filter env decay (s)
  float envAmt;      // filter env amount in octaves
  float glide;       // portamento time (s)
  float drive;       // pre-clip drive
  float delay;       // delay send 0..1
  uint8_t arpPat;    // gate-arp pattern used when ARP is on
  float gain;
};

// name, osc, oct, cut, cutTop, res, atk, rel, fdec, env, glide, drive, delay, arp, gain
static constexpr SynthProg kSynthProgs[] = {
  {"SAWLEAD", O_SAW, 0, 300, 9000, 1.2f, 0.005f, 0.25f, 0.3f, 1.0f, 0.04f, 1.2f, 0.25f, 0, 0.413f},
  {"ACID", O_ACID, -1, 180, 4200, 7.0f, 0.002f, 0.12f, 0.18f, 3.0f, 0.06f, 2.2f, 0.20f, 1, 0.232f},
  {"SQRBASS", O_SQR, -1, 150, 3000, 1.8f, 0.003f, 0.10f, 0.15f, 1.5f, 0.02f, 1.6f, 0.05f, 2, 0.259f},
  {"FMBELL", O_FM, 1, 8000, 12000, 0.7f, 0.002f, 0.9f, 0.5f, 0.0f, 0.0f, 1.0f, 0.35f, 3, 0.495f},
  {"SUPRSAW", O_SUPER, 0, 900, 12000, 1.0f, 0.01f, 0.40f, 0.6f, 0.5f, 0.03f, 1.0f, 0.30f, 4, 0.482f},
  {"WOBBLE", O_WOBBLE, -1, 120, 2600, 5.0f, 0.005f, 0.15f, 0.2f, 0.0f, 0.05f, 2.0f, 0.10f, 2, 0.231f},
  {"CHIP", O_CHIP, 1, 12000, 12000, 0.7f, 0.001f, 0.08f, 0.2f, 0.0f, 0.0f, 1.0f, 0.20f, 5, 0.532f},
  {"PLUCK", O_PLUCK, 0, 9000, 9000, 0.7f, 0.001f, 0.6f, 0.3f, 0.0f, 0.0f, 1.0f, 0.35f, 6, 1.24f},
  {"VOX", O_FORMANT, 0, 9000, 9000, 0.7f, 0.04f, 0.30f, 0.3f, 0.0f, 0.08f, 1.0f, 0.25f, 3, 0.275f},
  {"PWMPAD", O_PWMPAD, 0, 400, 7000, 1.0f, 0.30f, 1.20f, 0.8f, 0.6f, 0.10f, 1.0f, 0.40f, 7, 0.643f},
  {"RINGMOD", O_RING, 0, 9000, 9000, 0.7f, 0.004f, 0.30f, 0.3f, 0.0f, 0.02f, 1.2f, 0.30f, 1, 0.445f},
  {"GLITCH", O_GLITCH, 0, 12000, 12000, 0.7f, 0.001f, 0.10f, 0.2f, 0.0f, 0.0f, 1.5f, 0.15f, 5, 0.8f},
  {"NOISE", O_NOISE, 1, 0, 0, 2.0f, 0.05f, 0.50f, 0.3f, 0.0f, 0.15f, 1.0f, 0.35f, 4, 0.319f},
  {"ORGAN", O_ORGAN, 0, 9000, 9000, 0.7f, 0.01f, 0.08f, 0.3f, 0.0f, 0.0f, 1.3f, 0.20f, 0, 0.661f},
  {"DRUMKAOS", O_DRUMS, 0, 0, 0, 1.0f, 0, 0, 0, 0, 0, 1.0f, 0.10f, 0, 0.89f},
  {"MICSYNTH", O_SAMPLE, 0, 300, 12000, 1.4f, 0.005f, 0.25f, 0.3f, 0.0f, 0.0f, 1.0f, 0.25f, 3, 1.269f},

  // ---- sound library (appended: indices 16..35). Y axis in the comment. ----
  // lead
  {"SYNCLEAD", O_SYNC, 0, 7000, 7000, 0.8f, 0.004f, 0.20f, 0.25f, 0.0f, 0.05f, 1.0f, 0.25f, 0, 0.695f},     // Y = slave pitch ratio 1..5
  // bass
  {"SUBBASS", O_SUB, -1, 2000, 2000, 0.7f, 0.004f, 0.12f, 0.20f, 0.0f, 0.03f, 1.0f, 0.05f, 2, 0.6f},      // Y = saturation (sine -> square-ish)
  {"REESE", O_REESE, -1, 250, 2500, 1.4f, 0.010f, 0.20f, 0.40f, 1.0f, 0.05f, 1.6f, 0.08f, 2, 0.336f},      // Y = detune + brightness
  {"FMBASS", O_FMBASS, -1, 5000, 5000, 0.7f, 0.002f, 0.10f, 0.18f, 0.0f, 0.02f, 1.0f, 0.05f, 2, 0.71f},   // Y = modulation index
  // pad / strings
  {"STRINGS", O_STRINGS, 0, 500, 6000, 0.9f, 0.35f, 0.80f, 0.50f, 0.0f, 0.06f, 1.0f, 0.35f, 7, 0.72f},    // Y = brightness
  {"CHOIR", O_CHOIR, 0, 9000, 9000, 0.7f, 0.40f, 0.90f, 0.30f, 0.0f, 0.08f, 1.0f, 0.40f, 7, 0.486f},       // Y = vowel AH - OH - OO
  // ambient
  {"DRONE", O_DRONE, -1, 200, 3000, 1.2f, 0.90f, 1.80f, 0.50f, 0.0f, 0.25f, 1.0f, 0.45f, 7, 0.84f},       // Y = filter + fifth
  {"SHIMMER", O_SHIMMER, 0, 12000, 12000, 0.7f, 0.50f, 1.50f, 0.50f, 0.0f, 0.20f, 1.0f, 0.55f, 7, 0.9f}, // Y = octave / fifth partials
  {"WIND", O_WIND, 1, 0, 0, 3.5f, 0.60f, 1.00f, 0.30f, 0.0f, 0.30f, 1.0f, 0.45f, 7, 0.6f},               // Y = wander speed
  // keys / pluck / mallet / metal
  {"TINES", O_TINES, 0, 12000, 12000, 0.7f, 0.002f, 0.35f, 0.60f, 0.0f, 0.0f, 1.0f, 0.30f, 6, 0.565f},     // Y = bark + tine
  {"CLAV", O_CLAV, 0, 1800, 1800, 1.0f, 0.001f, 0.08f, 0.18f, 3.0f, 0.0f, 1.2f, 0.20f, 6, 0.605f},          // Y = pickup comb position
  {"MARIMBA", O_MALLET, 0, 12000, 12000, 0.7f, 0.001f, 0.15f, 0.45f, 0.0f, 0.0f, 1.0f, 0.30f, 6, 0.486f},  // Y = mallet hardness
  {"GAMELAN", O_GAMELAN, 0, 12000, 12000, 0.7f, 0.001f, 0.60f, 1.10f, 0.0f, 0.0f, 1.0f, 0.40f, 3, 0.535f}, // Y = bar brightness
  // brass / voice
  {"BRASS", O_BRASS, 0, 500, 6000, 1.2f, 0.050f, 0.15f, 0.12f, 2.0f, 0.03f, 1.3f, 0.15f, 0, 0.526f},       // Y = brightness
  {"WHISPER", O_WHISPER, 0, 9000, 9000, 0.7f, 0.08f, 0.40f, 0.30f, 0.0f, 0.10f, 1.0f, 0.40f, 7, 0.941f},   // Y = vowel A-E-I-O-U
  // fx / drum-ish / retro
  {"LASER", O_LASER, 0, 9000, 9000, 0.7f, 0.001f, 0.12f, 0.14f, 0.0f, 0.0f, 1.0f, 0.30f, 5, 0.8f},       // Y = dive depth
  {"BOOM", O_BOOM, -1, 3000, 3000, 0.7f, 0.001f, 0.10f, 0.50f, 0.0f, 0.0f, 1.8f, 0.05f, 2, 0.658f},         // Y = decay length
  {"SYNTOM", O_TOM, 0, 6000, 6000, 0.7f, 0.001f, 0.05f, 0.25f, 0.0f, 0.0f, 1.5f, 0.15f, 0, 0.728f},        // Y = decay length
  {"BITWAVE", O_BITWAVE, 0, 12000, 12000, 0.7f, 0.002f, 0.08f, 0.20f, 0.0f, 0.0f, 1.0f, 0.20f, 5, 0.7f}, // Y = bit-pattern morph
  {"STEPTRI", O_STEPTRI, -1, 12000, 12000, 0.7f, 0.002f, 0.06f, 0.20f, 0.0f, 0.0f, 1.0f, 0.05f, 2, 0.795f}, // Y = bit depth 2..4
};
constexpr int kNumSynthProgs = sizeof(kSynthProgs) / sizeof(kSynthProgs[0]);
// SAMPLE mode renders through this entry (MICSYNTH). New programs are appended after it.
constexpr int kSampleSynthProg = 15;
static_assert(kSynthProgs[kSampleSynthProg].osc == O_SAMPLE, "MICSYNTH must stay at index 15");
// Programs that are struck (envelope restarts on every note change / arp step).
constexpr bool isStruckOsc(int o) {
  return o == O_PLUCK || o == O_ACID || o == O_FM || o == O_TINES || o == O_CLAV || o == O_MALLET || o == O_GAMELAN ||
         o == O_LASER || o == O_BOOM || o == O_TOM || o == O_FMBASS;
}

// ---------- SAMPLE mode programs ----------
enum SampleAlgo : uint8_t { S_MELODY, S_GRAIN, S_REVERSE, S_STUTTER, S_SCRUB, S_LOFI, S_CHORD, S_OCTAVE };
static const char* const kSampleProgNames[] = {"MELODY", "GRAIN", "REVERSE", "STUTTER",
                                                "SCRUB", "LOFI", "CHORD", "OCTAVE"};
constexpr int kNumSampleProgs = 8;

// ---------- drum kits ----------
enum DrumType : uint8_t {
  D_KICK, D_SNARE, D_CLAP, D_HAT, D_OHAT, D_TOM, D_RIM, D_COWBELL, D_CYMBAL,
  D_ZAP, D_SHAKER, D_BLIP, D_STAB, D_SLICE, D_NONE
};
struct DrumPad {
  uint8_t type;
  float pitch;  // type specific (Hz or semitone offset)
  float decay;  // seconds
  float level;
};
struct DrumKit {
  const char* name;
  bool crush;  // chip-style 4-bit / downsampled
  DrumPad pads[16];
};
// Pad roles (same index in every kit so patterns stay musical):
// 0 kick 1 kick2 2 snare 3 clap 4 closed hat 5 open hat 6 tom lo 7 tom mid
// 8 tom hi 9 rim 10 cowbell 11 cymbal 12 zap 13 shaker 14 blip 15 stab
static const DrumKit kKits[] = {
  {"ANALOG", false, {{D_KICK, 50, 0.55f, 1.0f}, {D_KICK, 62, 0.25f, 0.9f}, {D_SNARE, 185, 0.18f, 0.8f}, {D_CLAP, 1100, 0.25f, 0.8f},
                  {D_HAT, 0, 0.045f, 0.45f}, {D_OHAT, 0, 0.35f, 0.4f}, {D_TOM, 90, 0.35f, 0.8f}, {D_TOM, 130, 0.3f, 0.8f},
                  {D_TOM, 180, 0.25f, 0.8f}, {D_RIM, 1700, 0.03f, 0.6f}, {D_COWBELL, 540, 0.25f, 0.45f}, {D_CYMBAL, 0, 0.9f, 0.35f},
                  {D_ZAP, 1800, 0.12f, 0.6f}, {D_SHAKER, 0, 0.06f, 0.4f}, {D_BLIP, 0, 0.15f, 0.5f}, {D_STAB, 0, 0.3f, 0.45f}}},
  {"HOUSE", false, {{D_KICK, 55, 0.35f, 1.0f}, {D_KICK, 70, 0.18f, 0.9f}, {D_SNARE, 230, 0.14f, 0.85f}, {D_CLAP, 1300, 0.2f, 0.8f},
                  {D_HAT, 0, 0.03f, 0.5f}, {D_OHAT, 0, 0.25f, 0.45f}, {D_TOM, 110, 0.25f, 0.8f}, {D_TOM, 150, 0.22f, 0.8f},
                  {D_TOM, 210, 0.2f, 0.8f}, {D_RIM, 2000, 0.025f, 0.6f}, {D_COWBELL, 600, 0.18f, 0.45f}, {D_CYMBAL, 0, 1.2f, 0.4f},
                  {D_ZAP, 2600, 0.08f, 0.6f}, {D_SHAKER, 0, 0.05f, 0.45f}, {D_BLIP, 7, 0.12f, 0.5f}, {D_STAB, 3, 0.25f, 0.45f}}},
  {"CHIP", true, {{D_KICK, 60, 0.2f, 1.0f}, {D_ZAP, 900, 0.1f, 0.8f}, {D_SNARE, 300, 0.12f, 0.8f}, {D_SHAKER, 0, 0.12f, 0.7f},
                  {D_HAT, 0, 0.03f, 0.5f}, {D_OHAT, 0, 0.15f, 0.45f}, {D_BLIP, -12, 0.12f, 0.7f}, {D_BLIP, -5, 0.12f, 0.7f},
                  {D_BLIP, 0, 0.12f, 0.7f}, {D_BLIP, 7, 0.08f, 0.6f}, {D_BLIP, 12, 0.08f, 0.6f}, {D_CYMBAL, 0, 0.5f, 0.35f},
                  {D_ZAP, 3000, 0.2f, 0.6f}, {D_RIM, 1000, 0.04f, 0.6f}, {D_BLIP, 19, 0.1f, 0.5f}, {D_STAB, 12, 0.2f, 0.5f}}},
  {"METAL", false, {{D_KICK, 42, 0.7f, 1.0f}, {D_TOM, 60, 0.5f, 0.9f}, {D_CLAP, 800, 0.35f, 0.8f}, {D_SNARE, 160, 0.3f, 0.8f},
                    {D_COWBELL, 1200, 0.06f, 0.4f}, {D_CYMBAL, 0, 0.5f, 0.35f}, {D_COWBELL, 330, 0.5f, 0.45f}, {D_COWBELL, 440, 0.5f, 0.45f},
                    {D_COWBELL, 660, 0.5f, 0.45f}, {D_RIM, 900, 0.08f, 0.6f}, {D_COWBELL, 880, 0.8f, 0.4f}, {D_CYMBAL, 0, 2.0f, 0.4f},
                    {D_ZAP, 600, 0.3f, 0.6f}, {D_SHAKER, 0, 0.15f, 0.45f}, {D_STAB, -12, 0.4f, 0.5f}, {D_STAB, -5, 0.4f, 0.5f}}},
  {"MIC", false, {{D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1},
                  {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1},
                  {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1},
                  {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}, {D_SLICE, 0, 0, 1}}},
};
constexpr int kNumKits = sizeof(kKits) / sizeof(kKits[0]);

// ---------- scales (semitone sets) ----------
struct Scale { const char* name; uint8_t n; uint8_t iv[12]; };
static const Scale kScales[] = {
  {"MINPENT", 5, {0, 3, 5, 7, 10}},
  {"MAJPENT", 5, {0, 2, 4, 7, 9}},
  {"MAJOR", 7, {0, 2, 4, 5, 7, 9, 11}},
  {"MINOR", 7, {0, 2, 3, 5, 7, 8, 10}},
  {"DORIAN", 7, {0, 2, 3, 5, 7, 9, 10}},
  {"PHRYGIAN", 7, {0, 1, 3, 5, 7, 8, 10}},
  {"LYDIAN", 7, {0, 2, 4, 6, 7, 9, 11}},
  {"MIXOLYD", 7, {0, 2, 4, 5, 7, 9, 10}},
  {"HARMMIN", 7, {0, 2, 3, 5, 7, 8, 11}},
  {"BLUES", 6, {0, 3, 5, 6, 7, 10}},
  {"INSEN", 5, {0, 1, 5, 7, 10}},
  {"HIRAJOSI", 5, {0, 2, 3, 7, 8}},
  {"RYUKYU", 5, {0, 4, 5, 7, 11}},
  {"ARABIC", 7, {0, 1, 4, 5, 7, 8, 11}},
  {"WHOLETON", 6, {0, 2, 4, 6, 8, 10}},
  {"CHROMA", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
};
constexpr int kNumScales = sizeof(kScales) / sizeof(kScales[0]);

// ---------- gate arpeggiator patterns: 8 steps of (scale-degree offset, gate) ----------
// gate: 0 = rest, 1..4 = length in quarters of a 16th step (4 = tie/legato)
struct ArpPat { int8_t deg[8]; uint8_t gate[8]; uint8_t div; };  // div: steps per arp step (1 = 16th, 2 = 8th)
static const ArpPat kArps[] = {
  {{0, 0, 0, 0, 0, 0, 0, 0}, {2, 2, 2, 2, 2, 2, 2, 2}, 1},          // 0 straight 16th gate
  {{0, 0, 7, 0, 0, 3, 0, 5}, {3, 1, 2, 2, 3, 2, 1, 2}, 1},          // 1 acid line (octave jumps via deg 5 ~ 1 oct in pent)
  {{0, -5, 0, 0, -5, 0, 0, 2}, {2, 2, 0, 2, 2, 0, 2, 2}, 1},        // 2 bass bounce
  {{0, 2, 4, 7, 4, 2, 0, 2}, {2, 2, 2, 2, 2, 2, 2, 2}, 1},          // 3 up/down
  {{0, 0, 0, 0, 0, 0, 0, 0}, {4, 0, 3, 0, 4, 1, 3, 1}, 1},          // 4 trance gate
  {{0, 2, 4, 6, 0, 2, 4, 6}, {1, 1, 1, 1, 1, 1, 1, 1}, 1},          // 5 chip run
  {{0, 4, 2, 5, 0, 4, 2, 7}, {2, 2, 2, 2, 2, 2, 2, 2}, 1},          // 6 pluck pattern
  {{0, 0, 2, 2, 4, 4, 2, 2}, {4, 4, 4, 4, 4, 4, 4, 4}, 2},          // 7 slow pad steps
};
constexpr int kNumArps = sizeof(kArps) / sizeof(kArps[0]);

// ---------- DRUMKAOS patterns: X picks one of 8, bits per lane over 16 steps ----------
// lanes: kick(pad0) snare(pad2) closed hat(pad4) open hat(pad5)
struct DrumPat { uint16_t kick, snare, hat, ohat; };
static const DrumPat kDrumPats[] = {
  {0x1111, 0x0000, 0x5555, 0x0000},  // four on the floor + 8ths... (bit0 = step 0)
  {0x1111, 0x1010, 0x4444, 0x0000},
  {0x1111, 0x1010, 0xFFFF, 0x4444},
  {0x0425, 0x1010, 0x5555, 0x0000},  // broken beat
  {0x2491, 0x9248, 0xAAAA, 0x0000},  // shuffle-ish
  {0x0109, 0x1010, 0x5555, 0x8080},  // hip hop
  {0x5555, 0x1010, 0xFFFF, 0x0000},  // gabber-ish 8ths
  {0x1249, 0xA4A4, 0xFFFF, 0x2222},  // chaos
};
constexpr int kNumDrumPats = sizeof(kDrumPats) / sizeof(kDrumPats[0]);

// ---------- punch-in FX ----------
enum FxType : uint8_t { FX_FILTER, FX_STUTTER, FX_CRUSH, FX_TAPESTOP, FX_DELAY, FX_REVERSE, FX_PITCH, FX_GATE };
static const char* const kFxNames[] = {"FILTER", "STUTTER", "CRUSH", "TAPESTOP", "DELAY", "REVERSE", "PITCH", "GATE"};
constexpr int kNumFx = 8;

}  // namespace cw
