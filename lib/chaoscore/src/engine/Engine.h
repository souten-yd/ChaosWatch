// ChaosWatch - portable audio engine (no Arduino deps).
//
// Thread model: all control methods are called from the UI task and are
// pushed into a lock-free SPSC command queue. render() is called from the
// audio task and drains that queue at the start of every block. Meter
// getters read plain floats written by the audio task (benign races).
#pragma once
#include <stdint.h>

namespace cw {

constexpr int kSampleRate = 32000;  // engine output rate (Hz)
constexpr int kBlock = 128;         // samples per render() call on device (4 ms: a command waits at most one block)

struct EngineMeters {
  float level;       // smoothed output RMS 0..1
  float spectrum[8];  // 8 band envelopes 0..1
  int step;          // 0..15 current 16th step
  int bar;           // 0..3
  float beatPhase;   // 0..1
  int note;          // current MIDI note or -1
  uint8_t padFlash[16];
  float loopPos;     // 0..1
  int loopLayers;
  bool loopRec, loopPlay;
  float playhead;    // sampler playhead 0..1 or -1
};

// ---- GRID (clip launcher) ----
constexpr int kGridTracks = 5;  // rows: DRUMS, BASS, CHORD, MELODY, SAMPLE
constexpr int kGridScenes = 4;  // columns: scenes A..D
constexpr int kGridCells = kGridTracks * kGridScenes;
enum GridCellState : uint8_t { GC_EMPTY = 0, GC_STOP, GC_PLAY, GC_QSTART, GC_QSTOP };
enum GridClipKind : uint8_t { GK_NONE = 0, GK_NOTES = 1, GK_GESTURE = 2 };
struct GridView {
  uint8_t state[kGridTracks][kGridScenes];  // GridCellState
  uint8_t kind[kGridTracks][kGridScenes];   // GridClipKind
  int scene;        // last launched scene (-1 none)
  int recTrack, recScene;  // cell being recorded, -1 none
  int recPhase;     // 0 idle, 1 armed (waits for the next bar), 2 recording
  int freeSlots;    // gesture clips that can still be recorded
  bool autoOn;
  bool anyPlaying;
  float barPos;     // 0..1 position inside the bar
};
constexpr int kGridMaxSave = 8 + 4 * 411;  // worst case size of Engine::gridSave()

class Engine {
 public:
  void init();

  // ---- control (UI task) ----
  void setMode(int mode);                 // 0 KAOS, 1 PADS, 2 SAMPLE
  void setProgram(int mode, int program); // KAOS program / PADS kit / SAMPLE program
  void touch(bool down, float x, float y);  // XY 0..1, y=0 top
  void padHit(int pad, float velocity);   // PADS
  void setScale(int scale, int key, int octaves);
  void setBpm(float bpm);
  void setArp(bool on);
  void setHold(bool on);
  void fx(bool active, float x, float y);  // punch-in FX XY
  void setFxType(int type);
  void tilt(float x, float y);            // -1..1, modulates filter/vibrato when enabled
  void setTiltEnabled(bool on);
  void seqPlay(bool on);
  void seqRecord(bool on);                // live-record pad hits into the 16-step pattern
  void seqClear();
  void seqReset();                        // back to the factory demo pattern (not playing)
  void loopCmd(int cmd);                  // 0 toggle rec/overdub, 1 toggle play, 2 clear
  void setSample(const int16_t* data, int samples, int sampleRate);  // nullptr = none
  void setMasterVolume(float v);
  // PARTY preset: replace all loop layers with a house drum groove + bass riff (call after
  // setScale / setProgram so it follows the key). Clear with loopCmd(2).
  void seedPartyLoop();
  void setSpace(float s);                 // 0..1 delay feedback/return (0.5 = classic sound)
  // Built-in synthesized sample used when nothing was recorded (owned by the engine).
  const int16_t* defaultSample(int& samples, int& sampleRate) const;
  // Which synthesized set the built-in sample is (0 = PARTY kit). Builds the set on the calling (UI) task, a few
  // ten ms on the host, and switches the audio task to it; call only while no recording is in use.
  void setSamplePreset(int preset);
  int samplePresetIndex() const;
  // Output-stage meters since the last call (then reset): highest |mix| before the limiter, highest output, % of samples whose mix
  // exceeded full scale, % of samples that reached the soft knee. For [stat] and the host headroom test.
  void limiterReport(float& maxPre, float& maxOut, float& overFsPct, float& kneePct);
  // Load shedding (audio task only, between two render() calls): 0 = full sound, 1 = GRID tails end sooner and ringing PIANO / GRID voices
  // are cut earlier, 2 = also GRID chords are root + fifth and no new bell while 3 GRID voices sound. LoadGovernor picks the level.
  void setShed(int level);
  int shedLevel() const;
  int keyVoicesActive() const;  // PIANO / GRID voices still sounding (tests: nothing may hang)
  static int numSamplePresets();
  static const char* samplePresetName(int preset);

  // ---- PIANO ----
  // timbre 0 EPIANO 1 GRAND 2 ORGAN (3 STAB, 4 BELL: GRID); 5 MARIMBA, 6 KALIMBA: struck, they ring out on their own (longRing = SUS)
  void keyOn(int note, float velocity, int timbre, bool longRing = false);
  void keyOff(int note);
  void keysAllOff();
  void keysSustain(bool on);
  // ---- GUITAR ----
  // Pluck one string (0 = low E .. 5 = high E) at MIDI note `midi`, `delayMs` from now.
  // flags: 1 = palm (bridge) mute, 2 = dead / percussive mute.
  void gtrPluck(int string, int midi, float velocity, int delayMs, int flags);
  void gtrDamp();                 // finger on all strings
  void gtrSetTone(int tone);      // 0 STEEL 1 NYLON 2 ELEC
  // ---- HARP (12 strings, index 0 = lowest) ----
  void harpPluck(int string, int midi, float velocity, int delayMs, bool sus);  // sus = long decay
  void harpDamp();
  // ---- STEP (16-step circular sequencer; pattern entry 0 = rest, 1..8 = row + 1 = scale degree) ----
  void stepSet(int idx, int row1);
  void stepPlay(bool on);                 // plays on the shared clock: position = clock step % length
  void stepLen(int len);                  // 16 or 8
  void stepNote(int row, float velocity); // audition one row with the current KAOS program
  // ---- GRID ----
  void gridToggle(int track, int scene);  // queue start / stop at the next bar
  void gridScene(int scene);              // launch a whole column at the next bar
  void gridStopAll();
  void gridRecord(int track, int scene);  // empty cell: record the next bar of live XY touch into it
  void gridCancelRecord();
  void gridClear(int track, int scene);
  void gridReset();                       // the PARTY scenes
  void gridAuto(bool on);                 // advance A->B->C->D every 4 bars
  void gridView(GridView& out) const;
  int gridSave(uint8_t* out, int maxLen) const;   // user clips + which PARTY cells were cleared
  void gridLoad(const uint8_t* data, int len);     // false-safe: bad data = PARTY scenes
  // Bytes of engine state: [0] whole Impl, [1] PIANO/GUITAR voices + string delay lines, [2] GRID clips + gesture slots
  static void memoryReport(int out[3]);
  static uint16_t scaleMask(int scale);            // 12-bit pitch-class mask of a scale (bit 0 = key)
  // Chord on `note` built from the scale (count 3 = triad, 4 = seventh); returns notes written.
  static int chordNotes(int scale, int note, int key, int count, int* out);

  // ---- audio (audio task) ----
  void render(int16_t* out, int n);

  // ---- meters / state (any task) ----
  void meters(EngineMeters& out) const;
  uint16_t seqRow(int pad) const;          // 16-step pattern bits for pad
  bool seqPlaying() const;
  static int numPrograms(int mode);
  static const char* programName(int mode, int program);
  static int numScales();
  static const char* scaleName(int scale);
  static int numFx();
  static const char* fxName(int type);
  static const char* noteName(int key);   // 0..11 -> "C".."B"

  struct Impl;
 private:
  Impl* impl_ = nullptr;
};

}  // namespace cw
