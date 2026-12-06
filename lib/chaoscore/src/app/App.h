// ChaosWatch - application controller: maps keys/touch/IMU to engine commands
// and builds the UiModel each frame. Runs on the UI task.
//
// Modes are table driven (App.cpp kModes[]): every mode has a name, the engine performer mode it
// runs on, its four bezel labels and handlers for touch, bezel buttons, yellow tap, entering /
// leaving and the per-frame model update. Adding a mode = one enum value + one table row.
#pragma once
#include <stdint.h>
#include "app/UiModel.h"
#include "app/Platform.h"
#include "engine/Engine.h"

namespace cw {

enum class Key : uint8_t { A = 0, B = 1, PWR = 2 };  // A = yellow, B = blue
enum class KeyEvent : uint8_t { DOWN, UP, TAP, HOLD_START, HOLD_END };

class App {
 public:
  void init(Engine* engine, Platform* platform);

  // Called once per UI frame with the raw touch state (pixels, 466x466).
  void onTouch(bool down, int px, int py);
  // Several fingers (the CST9217 panel reports 2; the CST820 variant only 1). The first point drives
  // the bezel buttons / menu / the single-finger modes; GUITAR uses both (left = chord, right = strings).
  struct TouchPt { int id, x, y; };
  void onTouches(const TouchPt* pts, int n);
  // Raw key edges; App derives TAP / HOLD itself from DOWN/UP + update().
  void onKey(Key k, bool down);
  // IMU tilt, -1..1 each axis (gravity projected on screen plane).
  void onTilt(float x, float y);
  // Mic recording progress from the HAL (level 0..1, progress 0..1).
  void onRecProgress(float level, float progress);
  // Mic recording finished. data stays owned by the HAL and must remain
  // valid until the next beginMicRecording().
  void onSampleRecorded(const int16_t* data, int samples, int sampleRate);
  void setBattery(int pct, bool charging);
  void setFps(float fps);

  // Advance timers, pull meters from the engine, rebuild the model.
  void update(uint32_t nowMs);
  const UiModel& model() const { return m_; }

  struct TouchEv { bool down, edgeDown, edgeUp; int px, py; float tx, ty; };
  struct ModeDesc {
    const char* name;
    int engineMode;           // engine performer mode (0 KAOS, 1 PADS, 2 SAMPLE)
    const char* labels[4];    // bezel labels
    void (App::*touch)(const TouchEv&);
    void (App::*ringBtn)(int idx);
    void (App::*yellow)();    // yellow tap
    void (App::*enter)();
    void (App::*leave)();
    void (App::*update)(const EngineMeters&);
  };

 // per-mode handlers: public only so the mode table in App.cpp can point at them
  void touchXY(const TouchEv&);   void ringXY(int);   void yellowXY();   void updXY(const EngineMeters&);
  void touchPads(const TouchEv&); void ringPads(int); void yellowPads(); void updPads(const EngineMeters&);
  void touchPiano(const TouchEv&); void ringPiano(int); void yellowPiano(); void leavePiano(); void updPiano(const EngineMeters&);
  void touchGuitar(const TouchEv&); void ringGuitar(int); void yellowGuitar(); void leaveGuitar(); void updGuitar(const EngineMeters&);
  void touchGrid(const TouchEv&); void ringGrid(int); void updGrid(const EngineMeters&); void leaveGrid();
  void touchStep(const TouchEv&); void ringStep(int); void yellowStep(); void leaveFingers(); void updStep(const EngineMeters&);
  void touchHarp(const TouchEv&); void ringHarp(int); void yellowHarp(); void updHarp(const EngineMeters&);
  void touchKal(const TouchEv&); void ringKal(int); void yellowKal(); void updKal(const EngineMeters&);

 private:
  // mode machinery
  const ModeDesc& desc(Mode md) const;
  bool modeEnabled(int md) const;
  void setMode(Mode md);
  void nextMode();
  // piano / guitar / grid helpers
  void pianoPlay(int semi, float vel);
  void pianoStop();
  void guitarPluck(int s, float vel, int delayMs, bool dead);
  void rebuildChords();
  void buzz(int ms, uint8_t strength) { if (tapSnd_) p_->vibrate(ms, strength); }  // haptic buzz = audible 2 kHz beep: off by default
  void guitarFinger(const TouchPt& pt, int slot, bool isNew);
  void selectChordRow(int row);
  void saveGrid();
  void loadGrid();
  // STEP / HARP / KALIMBA helpers
  struct PFinger { bool on = false, live = false, nw = false; int id = 0; float x = 0, y = 0, ox = 0, oy = 0; int placed = -1; };
  void trackFingers();
  void stepSend();
  bool stepToggle(int step, int row);  // true = a note was placed (false: erased / nothing)
  void stepRandom();
  void harpRebuild();
  void harpPluckString(int s, float vel, int delayMs, float y);
  void kalNotes(uint8_t out[kKalKeys]);
  void kalPluck(int rank, float vel);
  void markDirty() { dirty_ = true; dirtyMs_ = nowMs_ ? nowMs_ : 1; }

  void keyTap(Key k);
  void keyHoldStart(Key k);
  void keyHoldEnd(Key k);
  void ringPress(int idx);
  void menuTap(int item, int dir = 1);  // dir: +1 next value, -1 previous (the round face only steps forward)
  void openMenu(bool open);
  void applyProgram();
  void toast(const char* t);
  void rebuildMenu();
  void saveSettings();
  bool loadSettings();  // false = nothing usable saved (first boot)
  void presetVars(int preset);        // set the app variables for a preset (no engine calls)
  void pushToEngine(bool seed);       // send every variable to the engine (+ optional PARTY loop)
  void applyPreset(int preset);
  void useDefaultSample();
  void setWave(const int16_t* data, int samples);
  void menuAction(int item);
  void setSamplePreset(int p);
  void openHelp(int page);
  void setHelpPage(int page);

  Engine* e_ = nullptr;
  Platform* p_ = nullptr;
  UiModel m_;

  struct KeyState { bool down = false; uint32_t downMs = 0; bool holding = false; };
  KeyState keys_[3];
  bool comboUsed_ = false;  // A+B pressed together -> menu, suppress taps

  bool touchWasDown_ = false;
  int touchStartRing_ = -1;
  int lastPad_ = -1;
  int progDir_ = 1;         // direction of the "next sound" step (yellow tap): +1, or -1 for the CoreS3's "previous" button
  bool fxHeld_ = false;
  bool recording_ = false;
  uint32_t lastTrailMs_ = 0;

  int programIdx_[3] = {0, 0, 0};
  int scaleIdx_ = 0, key_ = 0, octaves_ = 2;
  bool tiltOn_ = false;
  float bpm_ = 120;
  int preset_ = 0;         // 0 PARTY, 1 EMPTY
  bool seedLoop_ = true;   // PARTY loop is (re)loaded at boot
  int armedItem_ = -1;     // menu item waiting for a confirming second tap
  uint32_t armedMs_ = 0;
  uint32_t meterSlot_ = 0xFFFFFFFFu;  // CALM views: the 66 ms slot in which level / spectrum were last copied to the model
  int menuItems_[kMaxMenuItems];  // menu row -> item id (LAUNCHER row only exists on the launcher)
  char menuVals_[kMaxMenuItems][12];
  uint32_t nowMs_ = 0;

  // play modes
  bool tapSnd_ = false;      // haptic buzz on touches (it sounds like a beep); default OFF
  TouchPt pts_[2] = {};
  int nPts_ = 0, lastPx_ = 233, lastPy_ = 233;
  struct GFinger { bool on = false; int id = 0; bool left = false; float lastY = -1; };
  GFinger gf_[2];
  int pianoSz_ = 0;          // PIANO SZ: layout::kPianoBig (default) / kPianoFull / kPianoHuge
  int samplePreset_ = 0;     // synthesized sample set (SMP SET)
  bool recordedSample_ = false;  // a mic recording is loaded (it wins over the synthesized set)
  uint16_t modeMask_ = 0x1FF;  // bit per Mode: which modes the blue key cycles through
  int pianoTimbre_ = 0, pianoOct_ = 1, chordMode_ = 0;
  bool pedal_ = false;
  int pianoSemi_ = -1, pianoNotes_[4] = {}, pianoNoteCount_ = 0;
  uint32_t keyHitMs_[kPianoKeys] = {};
  bool keyHeld_[kPianoKeys] = {};
  int gtrTone_ = 0, gtrCapo_ = 0, gtrSpeed_ = 1, chordSel_ = 0;
  bool palmMute_ = false;
  float gtrLastY_ = 0;
  uint32_t strHitMs_[6] = {}, strPluckMs_[6] = {};
  bool gridAuto_ = false, recArm_ = false, clearArm_ = false;
  int lastRecPhase_ = 0;
  int lastRecT_ = -1, lastRecS_ = -1;
  bool gridSavePending_ = false;
  uint32_t gridSaveMs_ = 0;
  GridView gv_ = {};

#ifdef CW_UI_CORES3
  // ---- M5Stack CoreS3 (320x240, touch only): on-screen controls, see app/App_cores3.inc and ui/s3/S3Layout.h ----
  int s3Filter(const TouchPt* in, int n, TouchPt* out);  // takes the fingers on buttons / panels, returns the ones that play
  void s3Press(int btn, int px, bool repeat);
  void s3Update();
  void s3Power();
  struct S3Finger { bool on = false, seen = false, play = false; int id = 0; uint8_t btn = 0; };
  S3Finger s3f_[4];
  uint8_t s3Panel_ = 0, s3Held_ = 0, s3Last_ = 0, s3Page_ = 0;
  int s3HeldX_ = 0;
  uint32_t s3LastMs_ = 0, s3RepeatMs_ = 0, s3DownMs_ = 0;
#endif
  // STEP: the pattern lives here (it is saved with the settings) and is mirrored into the engine
  uint8_t stepRow_[kNumSteps] = {};  // 0 = rest, 1..8 = row + 1
  int stepLen_ = 16;
  bool stepPlay_ = false;
  uint32_t rnd_ = 0x2545F491u;
  // HARP
  int harpOct_ = 1, harpChord_ = 0;  // octave 0..2, chord 0..3 (I IV V VI)
  bool harpChordMode_ = false, harpSus_ = false;
  uint8_t harpNote_[kHarpStrings] = {}, harpRole_[kHarpStrings] = {};
  uint32_t harpHitMs_[kHarpStrings] = {}, harpPluckMs_[kHarpStrings] = {};
  char harpChordBuf_[16] = {};
  // KALIMBA
  int kalOct_ = 1, kalTimbre_ = 0, kalChord_ = 0;  // octave 0..2, 0 KALIMBA / 1 MARIMBA, chord 0 OFF / 1 TRIAD / 2 7TH
  bool kalSus_ = false;
  uint32_t kalHitMs_[kKalKeys] = {};
  // effects only (see UiModel): when / how hard / where things were played
  uint8_t kalVel_[kKalKeys] = {}, kalPart_[kKalKeys] = {};
  uint8_t harpVel_[kHarpStrings] = {}, harpHitY_[kHarpStrings] = {};
  uint32_t stepHitMs_ = 0, stepLapMs_ = 0, stepPlayMs_ = 0, stepEditMs_[kNumSteps] = {}, stepEraseMs_ = 0;
  uint8_t stepErasePos_ = 0, stepEraseRow_ = 0;
  int stepSeen_ = -1;
  PFinger pf_[2];
  bool dirty_ = false;       // a play-mode setting changed: saved shortly after (debounced)
  uint32_t dirtyMs_ = 0;
};

}  // namespace cw
