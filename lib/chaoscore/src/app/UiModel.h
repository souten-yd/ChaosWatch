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
  PIANO = 3,   // 2 octaves of keys (EPIANO / GRAND / ORGAN), optional triad / 7th chord button
  GUITAR = 4,  // 6 Karplus-Strong strings, strum by dragging across them, 8 chord chips
  GRID = 5,    // clip launcher: 5 tracks x 4 scenes
  STEP = 6,    // circular 16-step sequencer: angle = step, distance from the centre = pitch
  HARP = 7,    // 12 vertical strings, swipe = glissando
  KALIMBA = 8, // thumb-piano tines (11 keys, lowest in the middle), KALIMBA / MARIMBA sounds
  COUNT
};

enum class Overlay : uint8_t {
  NONE = 0,
  MENU,       // settings menu (theme, motion, scale, key, bpm, arp, tilt ...)
  RECORDING,  // mic is capturing (speaker muted - hardware is half-duplex)
  HELP,       // short how-to pages, one per mode (opened from the settings menu)
};

// Display themes - selectable in the settings menu.
enum class Theme : uint8_t {
  SEGMENT = 0,  // super-segment hybrid LCD: colorful segments + ghosted unlit segments on black
  CALC,         // desktop calculator: warm off-white body, black digit window, orange accents
  GAMEWATCH,    // reflective grey-green LCD, black pre-drawn figures, frame-skipped animation
  NEON,         // vector-scope / neon rings, glow trails, max motion
  BLUEPRINT,    // technical-drawing look: thin lines, measurements, cyan on navy
  VAPOR,        // sunset gradient: violet to magenta to orange, soft sun, grid floor
  TERMINAL,     // green phosphor CRT: scanlines, block cursor, all text
  PAPER,        // paper and ink: bright, hand-drawn style strokes, one red stamp colour
  AURORA,       // dark sky with drifting green / teal / violet light ribbons
  CANDY,        // pastel and round: big soft shapes, bright background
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

constexpr int kMaxMenuItems = 28;
constexpr int kHelpLines = 8;
constexpr int kNumPads = 16;
constexpr int kNumSteps = 16;
constexpr int kWaveOverview = 96;  // points in sample waveform overview
constexpr int kTrailLen = 24;      // recent touch points (newest first)
constexpr int kPianoKeys = 24;     // 2 octaves drawn on the face
constexpr int kNumChips = 8;       // GUITAR chord chips
constexpr int kGridRows = 5, kGridCols = 4;
// CALM views (KAOS / SAMPLE / PADS in smooth motion): the decorative clock and the audio meters (level, spectrum) advance in steps of
// this many ms (15 Hz; the meters at half that). Frames in between repeat the previous drawing calls and cost nothing (see ui::Frame, TileGfx).
constexpr uint32_t kUiCalmMs = 66;
constexpr int kStepRows = 6;        // STEP: pitch rows (centre = low)
constexpr int kHarpStrings = 12;    // HARP
constexpr int kKalKeys = 11;        // KALIMBA tines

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

  // ---- PIANO ----
  int pianoBase = 48;                 // MIDI note of the lower row's C (the upper row is +12)
  uint8_t keyLit[kPianoKeys] = {};    // 0..255 flash per key (index = semitone above pianoBase)
  uint8_t keyRole[kPianoKeys] = {};   // 0 out of scale, 1 in scale, 2 key root
  int pianoSize = 0;                  // 0 BIG (5+5 keys), 1 FULL (7+7), 2 HUGE (4+4): layout::kPiano*
  const char* chordModeName = "OFF";  // OFF / TRIAD / 7TH
  bool sustainOn = false;

  // ---- GUITAR ----
  int chordSel = 0;
  char chordLabel[kNumChips][5] = {};  // "D", "G", "B-" (minor), "A7"
  uint8_t chordQual[kNumChips] = {};   // 0 major, 1 minor, 2 dominant 7
  int8_t chordFret[6] = {};            // fingering of the selected chord, -1 = not played
  uint8_t stringLit[6] = {};           // pluck flash per string (0 = low E)
  int8_t strumDir = 0;                 // last stroke: +1 down, -1 up
  bool palmMute = false;
  int capo = 0;
  const char* toneName = "STEEL";

  // ---- GRID ----
  uint8_t cellState[kGridRows][kGridCols] = {};  // 0 empty 1 stop 2 play 3 queued start 4 queued stop
  uint8_t cellKind[kGridRows][kGridCols] = {};   // 0 none 1 notes 2 recorded gesture
  int gridScene = -1;                            // last launched scene
  int gridRecTrack = -1, gridRecScene = -1;
  int gridRecPhase = 0;                          // 0 idle, 1 waits for the bar, 2 recording
  bool gridRecArm = false, gridClearArm = false, gridAuto = false;
  float barPos = 0;                              // 0..1 inside the bar

  // ---- STEP ----
  uint8_t stepRow[kNumSteps] = {};    // 0 = rest, 1..kStepRows = pitch row + 1 (1 = innermost = lowest)
  int stepLen = 16;                   // 16 or 8 steps in use
  int stepPos = 0;                    // playing step 0..stepLen-1 (the hand)
  bool stepPlaying = false;

  // ---- HARP ----
  uint8_t harpLit[kHarpStrings] = {};   // pluck flash per string, 0 = low
  uint8_t harpRole[kHarpStrings] = {};  // 0 other scale tone, 1 chord tone, 2 chord root / key root
  const char* harpChordName = "";       // "SCALE" or the chord ("I", "IV", "V", "VI" ...)
  bool harpChordMode = false;
  bool harpSus = false;
  int harpOct = 1;
  uint8_t harpNote[kHarpStrings] = {};  // MIDI note of every string (the chord harp lists chord tones only)

  // ---- KALIMBA ----
  uint8_t kalLit[kKalKeys] = {};        // flash per tine, index = pitch rank (0 = lowest = middle tine)
  uint8_t kalRole[kKalKeys] = {};       // 0 scale tone, 2 key root
  uint8_t kalNote[kKalKeys] = {};       // MIDI note of every tine (by rank)
  int kalOct = 1;
  bool kalSus = false;

  // ---- effects of STEP / HARP / KALIMBA (drawing only). Times are the nowMs of the event, 0 = never: the picture stays a pure
  // function of the model, and an effect whose time is long past costs nothing. ----
  uint32_t stepHitMs = 0;                   // the hand entered stepPos (0 while stopped)
  uint32_t stepLapMs = 0;                   // the hand last entered step 0 (start of a lap; 0 while stopped)
  uint32_t stepPlayMs = 0;                  // playback started
  uint32_t stepEditMs[kNumSteps] = {};      // a note was put on / moved inside the step
  uint32_t stepEraseMs = 0;                 // a note was erased ...
  uint8_t stepErasePos = 0, stepEraseRow = 0;  // ... from this step / row
  uint32_t harpHitMs[kHarpStrings] = {};    // pluck
  uint8_t harpVel[kHarpStrings] = {};       // how hard (0..255; a fast glissando plucks harder)
  uint8_t harpHitY[kHarpStrings] = {};      // where on the string (y / 2 px)
  uint32_t kalHitMs[kKalKeys] = {};         // the tine sounded (touched, or a tone of the chord played with it)
  uint8_t kalVel[kKalKeys] = {};            // how hard (0..255)
  uint8_t kalPart[kKalKeys] = {};           // 0 = the touched tine, 1 = sounded as a chord tone of another tine

  // overlays
  Overlay overlay = Overlay::NONE;
  int menuCount = 0;
  int menuSel = 0;
  MenuItemView menu[kMaxMenuItems] = {};

  // HELP overlay: one page per mode (+ one for the menu). Lines are static text, <= 22 characters.
  int helpPage = 0, helpPages = 0;
  const char* helpTitle = "";
  const char* helpLine[kHelpLines] = {};
  int helpLineCount = 0;

  // toast (short message after a key press), e.g. "ACID" / "KIT 909"
  const char* toast = "";
  uint32_t toastMs = 0;  // nowMs when toast was set (show ~900 ms)

  // battery
  int batteryPct = 100;
  bool charging = false;

  // ---- CoreS3 native UI (ui/s3, 320x240). Filled only by the CW_UI_CORES3 build; the round UI never reads these. ----
  uint8_t s3Panel = 0;        // 0 = play screen, 1 = HOME (mode picker)
  uint8_t s3Held = 0;         // on-screen button under a finger right now (s3::Btn), 0 = none
  uint8_t s3Last = 0;         // last on-screen button pressed + when (press / bounce animation)
  uint32_t s3LastMs = 0;
  uint8_t s3Page = 0;         // SETUP page (8 items per page)
  bool fxArmed = false;       // FX latched: touches on the play surface drive the punch-in FX
  int programCount = 0;       // number of sounds in the current mode ("05/36")
  uint32_t touchDownMs = 0;   // when the current / last play-surface touch began (ripple)
};

}  // namespace cw
