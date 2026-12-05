// ChaosWatch - read-only snapshot handed to the UI renderer every frame.
//
// The App (controller) fills this struct; the UI draws it. The UI must never
// mutate engine state - it only reads UiModel and answers hit-tests (Layout.h).
#pragma once
#include <stdint.h>

namespace cw {

enum class Mode : uint8_t {
  KAOS = 0,    // XY touch synth: X = pitch on scale, Y = timbre
  PADS = 1,    // 16 drum pads + 16-step sequencer (live record)
  SAMPLE = 2,  // mic sampler: X = pitch, Y = grain / start position
  COUNT
};

enum class Overlay : uint8_t {
  NONE = 0,
  MENU,       // settings menu (theme, motion, scale, key, bpm, arp, tilt ...)
  RECORDING,  // mic is capturing (speaker muted - hardware is half-duplex)
};

// Display themes - selectable in the settings menu.
enum class Theme : uint8_t {
  SEGMENT = 0,  // super-segment hybrid LCD: colorful segments + ghosted unlit segments on black
  CALC,         // desktop calculator: warm off-white body, black digit window, orange accents
  GAMEWATCH,    // reflective grey-green LCD, black pre-drawn figures, frame-skipped animation
  NEON,         // vector-scope / neon rings, glow trails, max motion
  BLUEPRINT,    // technical-drawing look: thin lines, measurements, cyan on navy
  COUNT
};

// Motion style - selectable in the settings menu.
enum class Motion : uint8_t {
  SMOOTH = 0,  // every frame interpolated, easing, trails (as fast as the panel allows)
  STEPPED,     // deliberately choppy: animation time quantized to ~8 fps like a segment LCD
  COUNT
};

struct MenuItemView {
  const char* label;  // <= 8 chars, uppercase
  const char* value;  // <= 8 chars, uppercase
};

constexpr int kMaxMenuItems = 16;
constexpr int kNumPads = 16;
constexpr int kNumSteps = 16;
constexpr int kWaveOverview = 96;  // points in sample waveform overview
constexpr int kTrailLen = 24;      // recent touch points (newest first)

struct UiModel {
  // time
  uint32_t nowMs = 0;  // monotonic ms
  float fps = 0;       // measured render fps (debug / for the UI to show off)

  // look
  Theme theme = Theme::SEGMENT;
  Motion motion = Motion::SMOOTH;

  // mode / sound
  Mode mode = Mode::KAOS;
  int program = 0;               // 0..15 within mode
  const char* programName = "";  // <= 8 chars uppercase, e.g. "ACID"
  int kit = 0;                   // PADS: kit index
  const char* kitName = "";

  // musical state
  float bpm = 120;
  int step = 0;          // 0..15 current 16th step
  int bar = 0;           // 0..3 bar within loop
  float beatPhase = 0;   // 0..1 within current beat (for pulsing)
  bool playing = true;   // clock running
  const char* scaleName = "";  // <= 8 chars e.g. "MINPENT"
  const char* keyName = "";    // e.g. "C", "F#"
  int note = -1;               // currently sounding MIDI note in KAOS/SAMPLE, -1 = none
  bool arpOn = false;
  bool holdOn = false;  // latch (sound keeps going after release)

  // touch (normalized 0..1 over the 466x466 square, origin top-left)
  bool touchDown = false;
  float tx = 0.5f, ty = 0.5f;
  float trailX[kTrailLen] = {};  // newest first
  float trailY[kTrailLen] = {};
  uint8_t trailAge[kTrailLen] = {};  // 0 = fresh, 255 = invalid/expired

  // audio meters
  float level = 0;        // output level 0..1 (smoothed)
  float spectrum[8] = {};  // 8 rough bands 0..1 (cheap filter bank), for visualizers

  // pads / sequencer
  uint8_t padFlash[kNumPads] = {};    // 255 = just hit, decays to 0
  uint16_t seq[kNumPads] = {};        // bit s set = pad triggers on step s
  int selectedPad = -1;

  // loop recorder (gesture loop, Kaossilator-style overdub)
  bool loopRec = false;      // currently recording/overdubbing
  bool loopPlay = false;     // loop playback on
  int loopLayers = 0;        // number of overdub layers
  float loopPos = 0;         // 0..1 position in loop

  // sampler
  bool hasSample = false;
  float sampleSeconds = 0;
  float recLevel = 0;              // live mic level while recording
  float recProgress = 0;           // 0..1 of max length while recording
  int8_t wave[kWaveOverview] = {};  // sample waveform overview (-127..127 peak)
  float playhead = -1;              // 0..1 position of grain/playback, <0 = none

  // punch-in FX (hold yellow key, drag)
  bool fxActive = false;
  float fxX = 0, fxY = 0;
  const char* fxName = "";  // e.g. "STUTTER"

  // tilt (IMU)
  bool tiltOn = false;
  float tiltX = 0, tiltY = 0;  // -1..1

  // ring buttons: 4 touch zones on the outer bezel ring (r > ~205 px).
  // index 0 = top (12 o'clock), 1 = right, 2 = bottom, 3 = left.
  // Labels/active state depend on mode (e.g. KAOS: LOOP / ARP / HOLD / CLEAR).
  const char* ringLabel[4] = {"", "", "", ""};
  bool ringActive[4] = {};

  // overlays
  Overlay overlay = Overlay::NONE;
  int menuCount = 0;
  int menuSel = 0;
  MenuItemView menu[kMaxMenuItems] = {};

  // toast (short message after a key press), e.g. "ACID" / "KIT 909"
  const char* toast = "";
  uint32_t toastMs = 0;  // nowMs when toast was set (show ~900 ms)

  // battery
  int batteryPct = 100;
  bool charging = false;
};

}  // namespace cw
