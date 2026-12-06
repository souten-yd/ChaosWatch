// ChaosWatch - application controller.
#include "app/App.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "engine/Chords.h"
#include "engine/Engine.h"
#include "engine/PlayVoices.h"
#include "ui/Ui.h"
#ifdef CW_UI_CORES3
#include "ui/s3/S3Layout.h"
#endif

namespace cw {

// Hit-tests / geometry of the screen this firmware is built for: the round 466x466 face (ui/Ui.h lay::) or, with
// CW_UI_CORES3, the 320x240 CoreS3 screen (ui/s3/S3Layout.h s3::). Same function names, chosen at compile time.
#ifdef CW_UI_CORES3
namespace lay = s3;
#else
namespace lay = layout;
#endif

namespace {
constexpr uint32_t kHoldMs = 420;
constexpr uint32_t kTrailLifeMs = 650;
constexpr float kMaxRecSeconds = 6.f;
constexpr uint32_t kSettingsMagicV1 = 0xC0DE0102;  // before presets existed
constexpr uint32_t kSettingsMagicV2 = 0xC0DE0103;  // presets
constexpr uint32_t kSettingsMagicV3 = 0xC0DE0104;  // + play modes
constexpr uint32_t kSettingsMagicV4 = 0xC0DE0105;  // + piano size, sample preset
constexpr uint32_t kSettingsMagicV6 = 0xC0DE0106;  // + STEP / HARP / KALIMBA, STEP pattern of 8 rows (still read: rows are mapped to 6)
constexpr uint32_t kSettingsMagic = 0xC0DE0107;    // STEP pattern of 6 rows (same layout as V6)
constexpr uint32_t kConfirmMs = 3000;
enum Preset { PRESET_PARTY = 0, PRESET_EMPTY = 1 };
const char* const kPresetNames[] = {"PARTY", "EMPTY"};
// PARTY: D major, 124 BPM (house tempo)
constexpr int kPartyScale = 2;   // MAJOR in the scale table
constexpr int kPartyKey = 2;     // D
constexpr int kPartyBpm = 124;
constexpr int kPartyFx = 4;      // DELAY
constexpr int kPartyProg = 4;    // SUPRSAW
constexpr int kPartyKit = 1;     // HOUSE

const char* const kPianoNames[] = {"E.PIANO", "GRAND", "ORGAN"};
const char* const kChordModeNames[] = {"OFF", "TRIAD", "7TH"};
const char* const kToneNames[] = {"STEEL", "NYLON", "ELEC"};
const char* const kPianoSzNames[] = {"BIG", "FULL", "HUGE"};
const char* const kKalNames[] = {"KALIMBA", "MARIMBA"};
const char* const kChordRoman[4] = {"I", "IV", "V", "VI"};
const char* const kSpeedNames[] = {"SLOW", "MID", "FAST"};
constexpr int kStrumMs[3] = {20, 10, 4};
constexpr int kChordCount[3] = {1, 3, 4};
#ifdef CW_UI_CORES3
const char* const kThemeNames[] = {"NIGHT", "DAY"};  // the CoreS3 screen has its own two skins (ui/s3)
constexpr int kThemeCount = s3::kSkins;
#else
const char* const kThemeNames[] = {"SEGMENT", "CALC", "GAMEWTCH", "NEON", "BLUEPRNT", "VAPOR", "TERMINAL", "PAPER", "AURORA", "CANDY"};
constexpr int kThemeCount = (int)Theme::COUNT;
#endif
const char* const kMotionNames[] = {"SMOOTH", "STEPPED"};

enum MenuItem {
  MI_HELP, MI_THEME, MI_MOTION, MI_SCALE, MI_KEY, MI_OCT, MI_BPM, MI_FX, MI_TILT, MI_VOL,
  MI_TAPSND,                     // haptic buzz on touch (audible as a beep) - OFF by default
  MI_PIANO, MI_GUITAR, MI_GRID, MI_STEP, MI_HARP, MI_KALIMBA,  // which of the play modes the blue key cycles through
  MI_PIANOSZ,                    // piano keys: BIG (default) / FULL
  MI_SMPSET,                     // synthesized sample set
  MI_PRESET, MI_DELSMPL, MI_DELLOOP, MI_GRIDRST, MI_RESET, MI_LAUNCH, MI_COUNT
};
const char* const kMenuLabels[MI_COUNT] = {"HELP", "THEME", "MOTION", "SCALE", "KEY", "OCTAVE", "BPM", "FX", "TILT", "VOLUME",
                                           "TAP SND", "PIANO", "GUITAR", "GRID", "STEP", "HARP", "KALIMBA", "PIANO SZ", "SMP SET",
                                           "PRESET", "DEL SMPL", "DEL LOOP", "GRID RST", "RESET", "LAUNCHER"};

// Saved blob (NVS "chaoswatch"/"cfg"). V1 is the original layout; V2 only appends fields,
// so the common prefix can be read through SettingsV1 for both.
struct SettingsV1 {
  uint32_t magic;
  uint8_t theme, motion, scale, key, oct, fx, tilt, vol;
  uint16_t bpm;
  uint8_t prog[3];
};
struct Settings {
  uint32_t magic;
  uint8_t theme, motion, scale, key, oct, fx, tilt, vol;
  uint16_t bpm;
  uint8_t prog[3];
  uint8_t preset;    // PRESET_PARTY / PRESET_EMPTY
  uint8_t seedLoop;  // 1 = load the PARTY loop at boot
  uint8_t rsv[2];
};
// V3 = V2 + the play modes (append-only: the V2 prefix is read through `v2`).
struct Settings3 {
  Settings v2;  // magic = kSettingsMagicV3 (V3 blobs) or kSettingsMagic (inside a V4 blob)
  uint16_t modeMask;
  uint8_t pianoTimbre, pianoOct, chordMode, gtrTone, gtrCapo, gtrSpeed, gridAuto;
  uint8_t tapSound;  // 1 = haptic buzz on touches (was reserved, 0 in older V3 blobs = off)
  uint8_t rsv[2];
};
// V4 = V3 + piano size + sample preset (append-only; magic = kSettingsMagic, the V3 part keeps kSettingsMagicV3's layout).
struct Settings4 {
  Settings3 v3;
  uint8_t pianoFull;     // piano key size: 0 = BIG (default), 1 = FULL, 2 = HUGE  (lay::kPiano*)
  uint8_t samplePreset;  // synthesized sample set 0..kNumSamplePresets-1
  uint8_t rsv[2];
};
// V5 = V4 + STEP pattern, HARP and KALIMBA settings (append-only; magic = kSettingsMagic).
struct Settings5 {
  Settings4 v4;
  uint8_t stepRow[kNumSteps];  // 0 = rest, 1..8 = pitch row + 1
  uint8_t stepLen;             // 16 / 8
  uint8_t harpOct, harpChord, harpChordMode, harpSus;
  uint8_t kalOct, kalTimbre, kalChord, kalSus;
  uint8_t rsv[2];
};


// ---- HELP pages (one per mode + the settings menu). 22 characters per line at most: the round face
// is read at scale 2.4 (see ui/HelpView.cpp). Edge order is 12 / 3 / 6 / 9 o'clock.
struct HelpPage { const char* title; const char* line[kHelpLines]; int n; };
#ifdef CW_UI_CORES3
// CoreS3: no keys, everything is on the screen (top bar, left rail, HOME).
const HelpPage kHelp[] = {
  {"KAOS", {"PAD   X NOTE  Y TONE", "RAIL  LOOP ARP HOLD CLR", "< >   PICK A SOUND", "FX    ON, THEN DRAG PAD", "REC   SAMPLE THE MIC", "FACE  HOME: MODES SETUP", "POWER KEY = HOME TOO"}, 7},
  {"PADS", {"PAD   HIT 16 DRUMS", "RAIL  PLAY REC CLR FILL", "REC ON: HITS ARE KEPT", "FILL ON: HOLD = REPEAT", "< >   PICK A KIT", "FX    ON, THEN DRAG", "FACE  HOME"}, 7},
  {"SAMPLE", {"PAD   X PITCH  Y GRAIN", "RAIL  LOOP ARP HOLD CLR", "< >   PICK A PLAYER", "REC   RECORD, TAP = STOP", "FX    ON, THEN DRAG PAD", "SETUP SMP SET = SOUNDS", "FACE  HOME"}, 7},
  {"PIANO", {"KEYS  TOUCH / SLIDE", "LOW IN A KEY = LOUDER", "RAIL  OCT+ CHD SUS OCT-", "< >   PICK A TIMBRE", "DOTS  NOTES OF THE KEY", "SETUP PIANO SZ = KEYS", "FACE  HOME"}, 7},
  {"GUITAR", {"LEFT  TAP A CHORD", "RIGHT DRAG = STRUM", "TAP A STRING = 1 NOTE", "GREY STRIP = DEAD MUTE", "RAIL  MUTE PM CAPO SPD", "< >   STEEL NYLON ELEC", "FACE  HOME"}, 7},
  {"GRID", {"CELL  START / STOP CLIP", "A-D   START A WHOLE ROW", "ALL CHANGE ON THE BAR", "RAIL  REC STOP CLR AUTO", "REC + EMPTY CELL = DRAW", "< >   SOUND TO RECORD", "FACE  HOME"}, 7},
  {"SETUP", {"TAP LEFT / RIGHT OF A", "BOX = VALUE DOWN / UP", "HOLD = KEEPS GOING", "RED BOX: TAP TWICE", "PAGE  MORE SETTINGS", "X     CLOSE AND SAVE", ""}, 6},
};
#else
const HelpPage kHelp[] = {
  {"KAOS", {"TOUCH  X NOTE Y TONE", "EDGE LOOP ARP HOLD CLR", "YEL TAP  NEXT SOUND", "YEL HOLD+DRAG  FX", "BLU TAP  NEXT MODE", "BLU HOLD  REC SAMPLE", "YEL+BLU  SETTINGS"}, 7},
  {"PADS", {"TOUCH  PLAY 16 PADS", "EDGE PLAY REC CLR FILL", "YEL TAP  NEXT KIT", "YEL HOLD+DRAG  FX", "BLU TAP  NEXT MODE", "BLU HOLD  REC SAMPLE", "YEL+BLU  SETTINGS"}, 7},
  {"SAMPLE", {"TOUCH  X PITCH Y GRAIN", "EDGE LOOP ARP HOLD CLR", "YEL TAP  NEXT PLAYER", "YEL HOLD+DRAG  FX", "BLU TAP  NEXT MODE", "BLU HOLD  REC SAMPLE", "YEL+BLU  SETTINGS"}, 7},
  {"PIANO", {"TOUCH  PLAY KEYS", "EDGE OCT+ CHD SUS OCT-", "YEL TAP  NEXT TIMBRE", "YEL HOLD+DRAG  FX", "BLU TAP  NEXT MODE", "BLU HOLD  REC SAMPLE", "YEL+BLU  SETTINGS"}, 7},
  {"GUITAR", {"TOUCH  L CHORD R STRUM", "EDGE MUTE PM CAPO SPD", "YEL TAP  NEXT TONE", "YEL HOLD+DRAG  FX", "BLU TAP  NEXT MODE", "BLU HOLD  REC SAMPLE", "YEL+BLU  SETTINGS"}, 7},
  {"GRID", {"TOUCH  LAUNCH CLIPS", "EDGE REC STOP CLR AUTO", "YEL TAP  NEXT SOUND", "YEL HOLD+DRAG  FX", "BLU TAP  NEXT MODE", "BLU HOLD  REC SAMPLE", "YEL+BLU  SETTINGS"}, 7},
  {"STEP", {"TOUCH  SET OR CLEAR", "IN LOW  OUT HIGH", "EDGE PLAY CLR LEN RND", "YEL TAP  NEXT SOUND", "BLU TAP  NEXT MODE", "YEL HOLD+DRAG  FX", "YEL+BLU  SETTINGS"}, 7},
  {"HARP", {"TOUCH  PLUCK STRINGS", "SWIPE  GLISSANDO", "EDGE OCT+ CHD SUS OCT-", "YEL TAP  SCALE / CHORD", "BLU TAP  NEXT MODE", "YEL HOLD+DRAG  FX", "YEL+BLU  SETTINGS"}, 7},
  {"KALIMBA", {"TOUCH  PLAY TINES", "TWO FINGERS OK", "EDGE OCT+ CHD SUS OCT-", "YEL TAP  NEXT SOUND", "BLU TAP  NEXT MODE", "YEL HOLD+DRAG  FX", "YEL+BLU  SETTINGS"}, 7},
  {"SETTINGS", {"YEL TAP  NEXT ROW", "BLU TAP  CHANGE / RUN", "TWICE  SURE? ASKS AGAIN", "TOUCH ROW  SELECT + RUN", "TOUCH OUTSIDE  CLOSE", "YEL+BLU  CLOSE", "HELP  YEL NEXT BLU BACK"}, 7},
};
#endif
constexpr int kNumHelpPages = sizeof(kHelp) / sizeof(kHelp[0]);

// Touch trail timestamps are kept outside UiModel (the UI only sees ages).
uint32_t gTrailMs[kTrailLen];
int gFxType = 0;
int gVol = 8;
bool gFill = false;
int gFillStep = -1;
bool gSeqRec = false;
bool gSeqPlay = false;
uint32_t gRecStartMs = 0;
bool gArp = false, gHold = false;
}  // namespace

void App::init(Engine* engine, Platform* platform) {
  e_ = engine;
  p_ = platform;
  for (int i = 0; i < kTrailLen; ++i) { m_.trailAge[i] = 255; gTrailMs[i] = 0; }
  presetVars(PRESET_PARTY);  // first boot (nothing saved) = PARTY
  seedLoop_ = true;
  if (loadSettings()) gArp = preset_ == PRESET_PARTY;  // arp state is part of the preset, not saved
  pushToEngine(preset_ == PRESET_PARTY && seedLoop_);
  e_->setSamplePreset(samplePreset_);  // only the chosen set is synthesized (slot 0 is built at engine init)
  useDefaultSample();
  loadGrid();
  rebuildChords();
  rebuildMenu();
}

// ---------------------------------------------------------------- presets
// PARTY: bright, thick and busy as soon as it boots - D major at house tempo, NEON look, SUPRSAW
// with the gate-arp on, HOUSE drum kit, a four-on-the-floor + bass loop already running and a
// little more delay. EMPTY: the original blank slate (C minor pentatonic, 120 BPM, nothing playing).
void App::presetVars(int preset) {
  preset_ = preset == PRESET_EMPTY ? PRESET_EMPTY : PRESET_PARTY;
  bool party = preset_ == PRESET_PARTY;
#ifdef CW_UI_CORES3
  m_.theme = (Theme)0;  // NIGHT
#else
  m_.theme = party ? Theme::NEON : Theme::SEGMENT;
#endif
  m_.motion = Motion::SMOOTH;
  scaleIdx_ = party ? kPartyScale : 0;
  key_ = party ? kPartyKey : 0;
  octaves_ = 2;
  bpm_ = party ? (float)kPartyBpm : 120.f;
  gFxType = party ? kPartyFx : 0;
  tiltOn_ = false;
  gVol = 8;
  programIdx_[0] = party ? kPartyProg : 0;
  programIdx_[1] = party ? kPartyKit : 0;
  programIdx_[2] = 0;
  gArp = party;
  gHold = false;
  m_.mode = Mode::KAOS;
  // the play modes keep their own settings (they are not part of the preset)
}

void App::pushToEngine(bool seed) {
  e_->setScale(scaleIdx_, key_, octaves_);
  e_->setBpm(bpm_);
  e_->setFxType(gFxType);
  e_->setTiltEnabled(tiltOn_);
  e_->setMasterVolume(gVol / 10.f);
  e_->setSpace(preset_ == PRESET_PARTY ? 0.75f : 0.5f);
  for (int md = 0; md < 3; ++md) e_->setProgram(md, programIdx_[md]);
  e_->setMode(desc(m_.mode).engineMode);
  e_->setArp(gArp);
  e_->gtrSetTone(gtrTone_);
  e_->gridAuto(gridAuto_);
  e_->setHold(gHold);
#ifndef CW_UI_CORES3  // no STEP screen on the CoreS3 yet
  stepSend();
#endif
  if (seed) e_->seedPartyLoop();  // after scale/kit so the bass follows the key
}

void App::applyPreset(int preset) {
  e_->touch(false, m_.tx, 1.f - m_.ty);
  e_->fx(false, 0, 0);
  fxHeld_ = false;
  m_.fxActive = false;
  e_->loopCmd(2);
  e_->seqClear();
  e_->seqPlay(false);
  e_->seqRecord(false);
  gSeqPlay = gSeqRec = gFill = false;
  presetVars(preset);
  seedLoop_ = preset_ == PRESET_PARTY;
  pushToEngine(seedLoop_);
}

void App::useDefaultSample() {
  int n = 0, sr = 1;
  const int16_t* d = e_->defaultSample(n, sr);
  m_.hasSample = d && n > 0;
  m_.sampleSeconds = n > 0 ? n / (float)sr : 0.f;
  setWave(d, n);
}

void App::setWave(const int16_t* data, int samples) {
  for (int b = 0; b < kWaveOverview; ++b) {
    int pk = 0;
    if (data && samples > 0) {
      int s0 = (int)((long long)samples * b / kWaveOverview);
      int s1 = (int)((long long)samples * (b + 1) / kWaveOverview);
      for (int i = s0; i < s1; ++i) { int a = data[i] < 0 ? -data[i] : data[i]; if (a > pk) pk = a; }
    }
    int v = pk >> 8;
    m_.wave[b] = (int8_t)(v > 127 ? 127 : v);
  }
}

// ---------------------------------------------------------------- keys
void App::onKey(Key k, bool down) {
  KeyState& ks = keys_[(int)k];
  if (down == ks.down) return;
  ks.down = down;
  if (down) {
    ks.downMs = nowMs_;
    ks.holding = false;
    if (k == Key::PWR) return;
    // A+B chord -> menu (not while sampling: the mic is still running)
    if (keys_[0].down && keys_[1].down && !recording_) {
      comboUsed_ = true;
      if (keys_[0].holding) keyHoldEnd(Key::A);
      if (keys_[1].holding) keyHoldEnd(Key::B);
      keys_[0].holding = keys_[1].holding = false;
      openMenu(m_.overlay != Overlay::MENU);
    }
    return;
  }
  // key up
  if (ks.holding) {
    ks.holding = false;
    keyHoldEnd(k);
  } else if (!comboUsed_) {
    keyTap(k);
  }
  if (!keys_[0].down && !keys_[1].down) comboUsed_ = false;
}

void App::keyTap(Key k) {
#ifdef CW_UI_CORES3
  if (k == Key::PWR) { s3Power(); return; }  // the only key: HOME / back
#endif
  if (recording_) return;
  if (m_.overlay == Overlay::HELP) {  // A = next page, B = previous page, power = back to the menu
    if (k == Key::PWR) openMenu(true);
    else setHelpPage(m_.helpPage + (k == Key::A ? 1 : -1));
    return;
  }
  if (k == Key::PWR) { openMenu(m_.overlay != Overlay::MENU); return; }
  if (m_.overlay == Overlay::MENU) {
    if (k == Key::A) m_.menuSel = (m_.menuSel + 1) % m_.menuCount;
    else menuTap(m_.menuSel);
    return;
  }
  if (k == Key::A) {
    (this->*desc(m_.mode).yellow)();
    buzz(18, 160);
  } else {
    nextMode();
    buzz(28, 200);
  }
}

// ---------------------------------------------------------------- mode table
// name, engine performer mode, bezel labels (12 / 3 / 6 / 9 o'clock), handlers:
// touch, bezel button, yellow tap, enter, leave, per-frame update.
static const App::ModeDesc kModes[(int)Mode::COUNT] = {
  {"KAOS", 0, {"LOOP", "ARP", "HOLD", "CLEAR"}, &App::touchXY, &App::ringXY, &App::yellowXY, nullptr, nullptr, &App::updXY},
  {"PADS", 1, {"PLAY", "REC", "CLEAR", "FILL"}, &App::touchPads, &App::ringPads, &App::yellowPads, nullptr, nullptr, &App::updPads},
  {"SAMPLE", 2, {"LOOP", "ARP", "HOLD", "CLEAR"}, &App::touchXY, &App::ringXY, &App::yellowXY, nullptr, nullptr, &App::updXY},
  {"PIANO", 0, {"OCT+", "CHORD", "SUS", "OCT-"}, &App::touchPiano, &App::ringPiano, &App::yellowPiano, nullptr, &App::leavePiano, &App::updPiano},
  {"GUITAR", 0, {"MUTE", "PM", "CAPO", "SPEED"}, &App::touchGuitar, &App::ringGuitar, &App::yellowGuitar, nullptr, &App::leaveGuitar, &App::updGuitar},
  {"GRID", 0, {"REC", "STOP", "CLEAR", "AUTO"}, &App::touchGrid, &App::ringGrid, &App::yellowXY, nullptr, &App::leaveGrid, &App::updGrid},
#ifdef CW_UI_CORES3  // STEP / HARP / KALIMBA have no CoreS3 screen yet: never entered (modeEnabled / setMode), the rows only keep the table whole
  {"STEP", 0, {"LOOP", "ARP", "HOLD", "CLEAR"}, &App::touchXY, &App::ringXY, &App::yellowXY, nullptr, nullptr, &App::updXY},
  {"HARP", 0, {"LOOP", "ARP", "HOLD", "CLEAR"}, &App::touchXY, &App::ringXY, &App::yellowXY, nullptr, nullptr, &App::updXY},
  {"KALIMBA", 0, {"LOOP", "ARP", "HOLD", "CLEAR"}, &App::touchXY, &App::ringXY, &App::yellowXY, nullptr, nullptr, &App::updXY},
#else
  {"STEP", 0, {"PLAY", "CLEAR", "LEN", "RANDOM"}, &App::touchStep, &App::ringStep, &App::yellowStep, nullptr, &App::leaveFingers, &App::updStep},
  {"HARP", 0, {"OCT+", "CHORD", "SUS", "OCT-"}, &App::touchHarp, &App::ringHarp, &App::yellowHarp, nullptr, &App::leaveFingers, &App::updHarp},
  {"KALIMBA", 0, {"OCT+", "CHORD", "SUS", "OCT-"}, &App::touchKal, &App::ringKal, &App::yellowKal, nullptr, &App::leaveFingers, &App::updKal},
#endif
};
const App::ModeDesc& App::desc(Mode md) const { return kModes[(int)md < (int)Mode::COUNT ? (int)md : 0]; }
#ifdef CW_UI_CORES3
bool App::modeEnabled(int md) const { return md < (int)Mode::STEP && (md < 3 || ((modeMask_ >> md) & 1)); }  // STEP / HARP / KALIMBA: no CoreS3 screen yet
#else
bool App::modeEnabled(int md) const { return md < 3 || ((modeMask_ >> md) & 1); }
#endif

void App::setMode(Mode md) {
#ifdef CW_UI_CORES3
  if (!modeEnabled((int)md) && (int)md >= (int)Mode::STEP) md = Mode::KAOS;  // a mode the CoreS3 cannot show: back to KAOS
#endif
  if (md == m_.mode) return;
  const ModeDesc& old = desc(m_.mode);
  if (old.leave) (this->*old.leave)();
  m_.mode = md;
  e_->setMode(desc(md).engineMode);
  e_->touch(false, m_.tx, 1.f - m_.ty);
  lastPad_ = -1;
  recArm_ = clearArm_ = false;
  if (desc(md).enter) (this->*desc(md).enter)();
  toast(desc(md).name);
}
void App::nextMode() {
  int md = (int)m_.mode;
  for (int i = 0; i < (int)Mode::COUNT; ++i) {
    md = (md + 1) % (int)Mode::COUNT;
    if (modeEnabled(md)) break;
  }
  setMode((Mode)md);
}

void App::keyHoldStart(Key k) {
  if (m_.overlay == Overlay::MENU || m_.overlay == Overlay::HELP || recording_) return;
  if (k == Key::A) {
    fxHeld_ = true;
    pianoStop();  // the FX layer takes the touches from now on: let go of any PIANO note first
    e_->touch(false, m_.tx, 1.f - m_.ty);
    toast(Engine::fxName(gFxType));
    buzz(12, 120);
  } else if (k == Key::B) {
    recording_ = true;
    m_.overlay = Overlay::RECORDING;
    m_.recLevel = 0;
    m_.recProgress = 0;
    e_->touch(false, m_.tx, 1.f - m_.ty);
    e_->fx(false, 0, 0);
    // The HAL records into the buffer the engine may currently be playing:
    // switch the engine back to the built-in sample first.
    e_->setSample(nullptr, 0, 0);
    recordedSample_ = false;
    m_.hasSample = false;
    buzz(40, 255);
    gRecStartMs = nowMs_;
    p_->beginMicRecording(kMaxRecSeconds);
  }
}

void App::keyHoldEnd(Key k) {
  if (k == Key::A && fxHeld_) {
    fxHeld_ = false;
    m_.fxActive = false;
    e_->fx(false, m_.fxX, m_.fxY);
  } else if (k == Key::B && recording_) {
    p_->endMicRecording();  // HAL calls onSampleRecorded() when done
  }
}

// ---------------------------------------------------------------- touch
void App::onTouch(bool down, int px, int py) {
  TouchPt p{0, px, py};
  onTouches(down ? &p : nullptr, down ? 1 : 0);
}

void App::onTouches(const TouchPt* pts, int n) {
#ifdef CW_UI_CORES3
  TouchPt s3pts[2];
  n = s3Filter(pts, n, s3pts);  // on-screen buttons / panels take their fingers; the rest plays
  pts = s3pts;
#endif
  bool down = n > 0;
  nPts_ = n > 2 ? 2 : (n < 0 ? 0 : n);
  for (int i = 0; i < nPts_; ++i) pts_[i] = pts[i];
  int px = down ? pts[0].x : lastPx_, py = down ? pts[0].y : lastPy_;
  lastPx_ = px; lastPy_ = py;
  bool edgeDown = down && !touchWasDown_;
  bool edgeUp = !down && touchWasDown_;
  touchWasDown_ = down;
  float tx, ty;
  lay::normTouch(px, py, tx, ty);
  m_.touchDown = down;
  if (down) { m_.tx = tx; m_.ty = ty; }

  if (m_.overlay == Overlay::RECORDING) return;
#ifndef CW_UI_CORES3  // (CoreS3: s3Filter handles the panels)
  if (m_.overlay == Overlay::HELP) {  // upper half = previous page, lower half = next, bezel = back
    if (edgeDown) {
      float dx = px - lay::kCX, dy = py - lay::kCY;
      if (dx * dx + dy * dy >= (float)lay::kRingInner * lay::kRingInner) openMenu(true);
      else setHelpPage(m_.helpPage + (py < lay::kCY ? -1 : 1));
    }
    return;
  }
  if (m_.overlay == Overlay::MENU) {
    if (edgeDown) {
      int it = lay::menuItemAt(px, py, m_);
      if (it >= 0) { m_.menuSel = it; menuTap(it); buzz(8, 100); }
      else openMenu(false);
    }
    return;
  }
#endif

  // touch trail (all modes)
  if (down && nowMs_ - lastTrailMs_ >= 16) {
    lastTrailMs_ = nowMs_;
    for (int i = kTrailLen - 1; i > 0; --i) {
      m_.trailX[i] = m_.trailX[i - 1]; m_.trailY[i] = m_.trailY[i - 1]; gTrailMs[i] = gTrailMs[i - 1];
    }
    m_.trailX[0] = tx; m_.trailY[0] = ty; gTrailMs[0] = nowMs_ ? nowMs_ : 1;
  }

  if (fxHeld_) {
    m_.fxActive = down;
    m_.fxX = tx; m_.fxY = 1.f - ty;
    e_->fx(down, tx, 1.f - ty);
    return;
  }

  if (edgeDown) {
    touchStartRing_ = lay::ringButtonAt(px, py);
    // PIANO: a key wins over the bezel buttons up to lay::kPianoReach (keys reach to the edge of the face)
    if (touchStartRing_ >= 0 && m_.mode == Mode::PIANO && lay::pianoKeyAt(px, py, pianoSz_) >= 0) touchStartRing_ = -1;
    if (touchStartRing_ >= 0) { ringPress(touchStartRing_); buzz(10, 140); return; }
  }
  if (touchStartRing_ >= 0) {
    if (edgeUp) touchStartRing_ = -1;
    return;
  }

  TouchEv ev{down, edgeDown, edgeUp, px, py, tx, ty};
  (this->*desc(m_.mode).touch)(ev);
}

// KAOS / SAMPLE (and the GRID recording pad): XY pad. Engine Y is "up = more".
void App::touchXY(const TouchEv& t) {
  if (t.down || t.edgeUp) e_->touch(t.down, t.tx, 1.f - t.ty);
}

void App::touchPads(const TouchEv& t) {
  if (t.down) {
    int pad = lay::padAt(t.px, t.py);
    if (pad >= 0 && pad != lastPad_) {
      e_->padHit(pad, 0.95f);
      m_.selectedPad = pad;
      gFillStep = -1;
      buzz(6, 90);
    }
    lastPad_ = pad;
  } else {
    lastPad_ = -1;
  }
}

void App::onTilt(float x, float y) {
  m_.tiltX = x; m_.tiltY = y;
  if (tiltOn_) e_->tilt(x, y);
}

void App::onRecProgress(float level, float progress) {
  m_.recLevel = level;
  m_.recProgress = progress;
}

void App::onSampleRecorded(const int16_t* data, int samples, int sampleRate) {
  recording_ = false;
  m_.overlay = Overlay::NONE;
  if (!data || samples < sampleRate / 20) { recordedSample_ = false; useDefaultSample(); toast("TOO SHORT"); return; }
  e_->setSample(data, samples, sampleRate);
  recordedSample_ = true;
  m_.hasSample = true;
  m_.sampleSeconds = samples / (float)sampleRate;
  setWave(data, samples);
  // make the new sound immediately playable
  if (m_.mode == Mode::PADS) {
    programIdx_[1] = Engine::numPrograms(1) - 1;  // MIC kit
    e_->setProgram(1, programIdx_[1]);
  } else if (m_.mode == Mode::KAOS) {
    setMode(Mode::SAMPLE);
  }
  static char t[16];
  snprintf(t, sizeof t, "SMPL %.1fS", m_.sampleSeconds);
  toast(t);
  buzz(30, 200);
}

void App::setBattery(int pct, bool charging) { m_.batteryPct = pct; m_.charging = charging; }
void App::setFps(float fps) { m_.fps = fps; }

// ---------------------------------------------------------------- ring buttons
void App::ringPress(int idx) { (this->*desc(m_.mode).ringBtn)(idx); }

void App::ringPads(int idx) {
  {
    switch (idx) {
      case 0: gSeqPlay = !gSeqPlay; e_->seqPlay(gSeqPlay); toast(gSeqPlay ? "PLAY" : "STOP"); break;
      case 1:
        gSeqRec = !gSeqRec;
        e_->seqRecord(gSeqRec);
        if (gSeqRec && !gSeqPlay) { gSeqPlay = true; e_->seqPlay(true); }
        toast(gSeqRec ? "REC ON" : "REC OFF");
        break;
      case 2: e_->seqClear(); toast("CLEAR"); break;
      case 3: gFill = !gFill; toast(gFill ? "FILL ON" : "FILL OFF"); break;
    }
  }
}

void App::ringXY(int idx) {
  switch (idx) {
    case 0: e_->loopCmd(0); toast("LOOP REC"); break;
    case 1: gArp = !gArp; e_->setArp(gArp); toast(gArp ? "ARP ON" : "ARP OFF"); break;
    case 2: gHold = !gHold; e_->setHold(gHold); toast(gHold ? "HOLD ON" : "HOLD OFF"); break;
    case 3: e_->loopCmd(2); toast("CLEAR"); break;
  }
}

// ---------------------------------------------------------------- menu
void App::openMenu(bool open) {
  if (open) {
    pianoStop();
    e_->touch(false, m_.tx, 1.f - m_.ty);
    e_->fx(false, 0, 0);
    fxHeld_ = false;
    m_.fxActive = false;
    m_.overlay = Overlay::MENU;
    armedItem_ = -1;
    rebuildMenu();
  } else if (m_.overlay == Overlay::MENU || m_.overlay == Overlay::HELP) {
    m_.overlay = Overlay::NONE;
    armedItem_ = -1;
    saveSettings();
  }
}

void App::menuTap(int row, int d) {
  if (row < 0 || row >= m_.menuCount) return;
  int item = menuItems_[row];
  if (item != armedItem_) armedItem_ = -1;  // moving on cancels a pending confirmation
  d = d < 0 ? -1 : 1;                       // direction of the change (the round face only ever steps forward)
  switch (item) {
    case MI_HELP: openHelp((int)m_.mode); return;
    case MI_THEME: m_.theme = (Theme)(((int)m_.theme + d + kThemeCount) % kThemeCount); break;
    case MI_MOTION: m_.motion = (Motion)(((int)m_.motion + 1) % (int)Motion::COUNT); break;
    case MI_SCALE: scaleIdx_ = (scaleIdx_ + d + Engine::numScales()) % Engine::numScales(); e_->setScale(scaleIdx_, key_, octaves_); break;
    case MI_KEY: key_ = (key_ + d + 12) % 12; e_->setScale(scaleIdx_, key_, octaves_); break;
    case MI_OCT: octaves_ = (octaves_ - 1 + d + 4) % 4 + 1; e_->setScale(scaleIdx_, key_, octaves_); break;
    case MI_BPM:
      if (d > 0) { bpm_ = (floorf(bpm_ / 5.f) + 1.f) * 5.f; if (bpm_ > 200) bpm_ = 70; }
      else { bpm_ = (ceilf(bpm_ / 5.f) - 1.f) * 5.f; if (bpm_ < 70) bpm_ = 200; }
      e_->setBpm(bpm_);
      break;
    case MI_FX: gFxType = (gFxType + d + Engine::numFx()) % Engine::numFx(); e_->setFxType(gFxType); break;
    case MI_TILT: tiltOn_ = !tiltOn_; e_->setTiltEnabled(tiltOn_); break;
    case MI_VOL: gVol = (gVol - 1 + d + 10) % 10 + 1; e_->setMasterVolume(gVol / 10.f); break;
    case MI_TAPSND: tapSnd_ = !tapSnd_; if (tapSnd_) p_->vibrate(30, 160); break;
    case MI_PIANOSZ: pianoSz_ = (pianoSz_ + d + lay::kPianoSizes) % lay::kPianoSizes; pianoStop(); e_->keysAllOff(); break;
    case MI_SMPSET: setSamplePreset(samplePreset_ + d); break;
    case MI_PIANO: case MI_GUITAR: case MI_GRID: case MI_STEP: case MI_HARP: case MI_KALIMBA: {
      int md = item == MI_PIANO ? (int)Mode::PIANO : item == MI_GUITAR ? (int)Mode::GUITAR : item == MI_GRID ? (int)Mode::GRID
             : item == MI_STEP ? (int)Mode::STEP : item == MI_HARP ? (int)Mode::HARP : (int)Mode::KALIMBA;
      modeMask_ ^= (uint16_t)(1u << md);
      if (!modeEnabled((int)m_.mode)) setMode(Mode::KAOS);
      break;
    }
    default: menuAction(item); break;
  }
  rebuildMenu();
}

// Destructive items need a second tap within kConfirmMs.
void App::menuAction(int item) {
  bool armed = armedItem_ == item && nowMs_ - armedMs_ < kConfirmMs;
  if (!armed) {
    armedItem_ = item;
    armedMs_ = nowMs_;
    toast("TAP AGAIN");
    return;
  }
  armedItem_ = -1;
  switch (item) {
    case MI_PRESET:
      applyPreset(preset_ == PRESET_PARTY ? PRESET_EMPTY : PRESET_PARTY);
      saveSettings();
      toast(kPresetNames[preset_]);
      break;
    case MI_DELSMPL:  // forget the recording: SAMPLE mode / MIC kit go back to the built-in party sample
      e_->setSample(nullptr, 0, 0);
      recordedSample_ = false;
      useDefaultSample();
      toast("SMPL CLR");
      break;
    case MI_DELLOOP:  // loops + pad pattern; PARTY will not reload its loop at the next boot
      e_->loopCmd(2);
      e_->seqClear();
      e_->seqPlay(false);
      e_->seqRecord(false);
      gSeqPlay = gSeqRec = false;
      seedLoop_ = false;
      saveSettings();
      toast("LOOP CLR");
      break;
    case MI_GRIDRST:  // the PARTY scenes again, recorded clips gone
      e_->gridReset();
      gridSavePending_ = true; gridSaveMs_ = nowMs_;  // saved once the audio task has applied it
      toast("GRID RST");
      break;
    case MI_RESET:  // everything back to the factory state (PARTY, built-in sample, demo pad pattern)
      e_->gridReset();
      gridSavePending_ = true; gridSaveMs_ = nowMs_;
      e_->setSample(nullptr, 0, 0);
      recordedSample_ = false;
      samplePreset_ = 0;
      e_->setSamplePreset(0);
      applyPreset(PRESET_PARTY);
      e_->seqReset();
      useDefaultSample();
      saveSettings();
      toast("RESET");
      break;
    case MI_LAUNCH:
      saveSettings();
      p_->returnToLauncher();
      break;
    default: break;
  }
}

void App::rebuildMenu() {
  int n = 0;
  for (int it = 0; it < MI_COUNT; ++it) {
    if (it == MI_LAUNCH && !p_->canReturnToLauncher()) continue;
#ifdef CW_UI_CORES3  // one skin set and no motion style; no motor; HOME shows every mode, so there is nothing to switch off
    if (it == MI_MOTION || it == MI_TAPSND || it == MI_PIANO || it == MI_GUITAR || it == MI_GRID ||
        it == MI_STEP || it == MI_HARP || it == MI_KALIMBA) continue;
#endif
    char* v = menuVals_[n];
    bool armed = it == armedItem_;
    switch (it) {
      case MI_HELP: snprintf(v, 12, "%s", "OPEN"); break;
      case MI_THEME: snprintf(v, 12, "%s", kThemeNames[(int)m_.theme]); break;
      case MI_MOTION: snprintf(v, 12, "%s", kMotionNames[(int)m_.motion]); break;
      case MI_SCALE: snprintf(v, 12, "%s", Engine::scaleName(scaleIdx_)); break;
      case MI_KEY: snprintf(v, 12, "%s", Engine::noteName(key_)); break;
      case MI_OCT: snprintf(v, 12, "%d", octaves_); break;
      case MI_BPM: snprintf(v, 12, "%d", (int)bpm_); break;
      case MI_FX: snprintf(v, 12, "%s", Engine::fxName(gFxType)); break;
      case MI_TILT: snprintf(v, 12, "%s", tiltOn_ ? "ON" : "OFF"); break;
      case MI_VOL: snprintf(v, 12, "%d", gVol); break;
      case MI_TAPSND: snprintf(v, 12, "%s", tapSnd_ ? "ON" : "OFF"); break;
      case MI_PIANO: snprintf(v, 12, "%s", modeEnabled((int)Mode::PIANO) ? "ON" : "OFF"); break;
      case MI_GUITAR: snprintf(v, 12, "%s", modeEnabled((int)Mode::GUITAR) ? "ON" : "OFF"); break;
      case MI_GRID: snprintf(v, 12, "%s", modeEnabled((int)Mode::GRID) ? "ON" : "OFF"); break;
      case MI_STEP: snprintf(v, 12, "%s", modeEnabled((int)Mode::STEP) ? "ON" : "OFF"); break;
      case MI_HARP: snprintf(v, 12, "%s", modeEnabled((int)Mode::HARP) ? "ON" : "OFF"); break;
      case MI_KALIMBA: snprintf(v, 12, "%s", modeEnabled((int)Mode::KALIMBA) ? "ON" : "OFF"); break;
      case MI_PIANOSZ: snprintf(v, 12, "%s", kPianoSzNames[pianoSz_]); break;
      case MI_SMPSET: snprintf(v, 12, "%s", Engine::samplePresetName(samplePreset_)); break;
      case MI_PRESET:
        if (armed) snprintf(v, 12, "->%s", kPresetNames[1 - preset_]);
        else snprintf(v, 12, "%s", kPresetNames[preset_]);
        break;
      default: snprintf(v, 12, "%s", armed ? "SURE?" : "TAP"); break;
    }
    menuItems_[n] = it;
    m_.menu[n].label = kMenuLabels[it];
    m_.menu[n].value = v;
    ++n;
  }
  m_.menuCount = n;
  if (m_.menuSel >= n) m_.menuSel = n - 1;
}

void App::setSamplePreset(int p) {
  samplePreset_ = ((p % Engine::numSamplePresets()) + Engine::numSamplePresets()) % Engine::numSamplePresets();
  if (!recordedSample_) {  // a recorded sample wins; the choice is kept for after DEL SMPL
    e_->setSamplePreset(samplePreset_);
    useDefaultSample();
  }
  toast(Engine::samplePresetName(samplePreset_));
}

void App::openHelp(int page) {
  m_.overlay = Overlay::HELP;
  armedItem_ = -1;
  setHelpPage(page);
}
void App::setHelpPage(int page) {
  page = ((page % kNumHelpPages) + kNumHelpPages) % kNumHelpPages;
  const HelpPage& h = kHelp[page];
  m_.helpPage = page;
  m_.helpPages = kNumHelpPages;
  m_.helpTitle = h.title;
  m_.helpLineCount = h.n;
  for (int i = 0; i < kHelpLines; ++i) m_.helpLine[i] = i < h.n ? h.line[i] : "";
}

// ---------------------------------------------------------------- misc
void App::applyProgram() {
  int md = desc(m_.mode).engineMode;
  e_->setProgram(md, programIdx_[md]);
}
void App::yellowXY() {  // KAOS / SAMPLE (and GRID: the recording instrument = KAOS program)
  int md = m_.mode == Mode::SAMPLE ? 2 : 0;
  programIdx_[md] = (programIdx_[md] + progDir_ + Engine::numPrograms(md)) % Engine::numPrograms(md);
  e_->setProgram(md, programIdx_[md]);
  toast(Engine::programName(md, programIdx_[md]));
}
void App::yellowPads() {
  programIdx_[1] = (programIdx_[1] + progDir_ + Engine::numPrograms(1)) % Engine::numPrograms(1);
  e_->setProgram(1, programIdx_[1]);
  toast(Engine::programName(1, programIdx_[1]));
}

void App::toast(const char* t) {
  m_.toast = t;
  m_.toastMs = nowMs_ ? nowMs_ : 1;
}

void App::saveSettings() {
  Settings5 s5{};
  Settings4& s4 = s5.v4;
  Settings3& s3 = s4.v3;
  Settings& s = s3.v2;
  s.magic = kSettingsMagic;
  s.theme = (uint8_t)m_.theme; s.motion = (uint8_t)m_.motion;
  s.scale = (uint8_t)scaleIdx_; s.key = (uint8_t)key_; s.oct = (uint8_t)octaves_;
  s.fx = (uint8_t)gFxType; s.tilt = tiltOn_; s.vol = (uint8_t)gVol;
  s.bpm = (uint16_t)bpm_;
  for (int i = 0; i < 3; ++i) s.prog[i] = (uint8_t)programIdx_[i];
  s.preset = (uint8_t)preset_;
  s.seedLoop = seedLoop_ ? 1 : 0;
  s3.modeMask = modeMask_;
  s3.pianoTimbre = (uint8_t)pianoTimbre_; s3.pianoOct = (uint8_t)pianoOct_; s3.chordMode = (uint8_t)chordMode_;
  s3.gtrTone = (uint8_t)gtrTone_; s3.gtrCapo = (uint8_t)gtrCapo_; s3.gtrSpeed = (uint8_t)gtrSpeed_;
  s3.gridAuto = gridAuto_ ? 1 : 0;
  s3.tapSound = tapSnd_ ? 1 : 0;
  s4.pianoFull = (uint8_t)pianoSz_;
  s4.samplePreset = (uint8_t)samplePreset_;
  memcpy(s5.stepRow, stepRow_, sizeof stepRow_);
  s5.stepLen = (uint8_t)stepLen_;
  s5.harpOct = (uint8_t)harpOct_; s5.harpChord = (uint8_t)harpChord_; s5.harpChordMode = harpChordMode_ ? 1 : 0; s5.harpSus = harpSus_ ? 1 : 0;
  s5.kalOct = (uint8_t)kalOct_; s5.kalTimbre = (uint8_t)kalTimbre_; s5.kalChord = (uint8_t)kalChord_; s5.kalSus = kalSus_ ? 1 : 0;
  dirty_ = false;
  p_->saveSettings(&s5, sizeof s5);
}

bool App::loadSettings() {
  alignas(4) uint8_t buf[sizeof(Settings5)] = {};
  int n = p_->loadSettings(buf, (int)sizeof buf);
  const SettingsV1& s = *(const SettingsV1*)buf;  // common prefix of V1 .. V4
  bool v1 = n == (int)sizeof(SettingsV1) && s.magic == kSettingsMagicV1;
  bool v6 = n == (int)sizeof(Settings5) && s.magic == kSettingsMagicV6;  // the 8-row STEP pattern
  bool v5 = (n == (int)sizeof(Settings5) && s.magic == kSettingsMagic) || v6;
  bool v4 = (n == (int)sizeof(Settings4) && s.magic == kSettingsMagicV4) || v5;
  bool v3 = (n == (int)sizeof(Settings3) && s.magic == kSettingsMagicV3) || v4;
  bool v2 = (n == (int)sizeof(Settings) && s.magic == kSettingsMagicV2) || v3;
  if (!v1 && !v2) return false;
  m_.theme = (Theme)(s.theme % kThemeCount);
  m_.motion = (Motion)(s.motion % (int)Motion::COUNT);
  scaleIdx_ = s.scale % Engine::numScales();
  key_ = s.key % 12;
  octaves_ = s.oct < 1 || s.oct > 4 ? 2 : s.oct;
  gFxType = s.fx % Engine::numFx();
  tiltOn_ = s.tilt != 0;
  gVol = s.vol < 1 || s.vol > 10 ? 8 : s.vol;
  bpm_ = s.bpm < 40 || s.bpm > 240 ? 120 : s.bpm;
  for (int i = 0; i < 3; ++i) programIdx_[i] = s.prog[i] % Engine::numPrograms(i);
  if (v2) {
    const Settings& s2 = *(const Settings*)buf;
    preset_ = s2.preset == PRESET_EMPTY ? PRESET_EMPTY : PRESET_PARTY;
    seedLoop_ = s2.seedLoop != 0;
    if (v3) {
      const Settings3& s3 = *(const Settings3*)buf;
      modeMask_ = (uint16_t)(s3.modeMask | 0x7 | (v5 ? 0 : 0x1C0));  // an older blob does not know STEP / HARP / KALIMBA: they start ON
      pianoTimbre_ = s3.pianoTimbre % kNumPianoTimbres;
      pianoOct_ = s3.pianoOct > 3 ? 1 : s3.pianoOct;
      chordMode_ = s3.chordMode % 3;
      gtrTone_ = s3.gtrTone % 3;
      gtrCapo_ = s3.gtrCapo > 5 ? 0 : s3.gtrCapo;
      gtrSpeed_ = s3.gtrSpeed % 3;
      gridAuto_ = s3.gridAuto != 0;
      tapSnd_ = s3.tapSound != 0;
      if (v4) {
        const Settings4& s4 = *(const Settings4*)buf;
        pianoSz_ = s4.pianoFull < lay::kPianoSizes ? s4.pianoFull : lay::kPianoBig;
        samplePreset_ = s4.samplePreset % Engine::numSamplePresets();
        if (v5) {
          const Settings5& s5 = *(const Settings5*)buf;
          for (int i = 0; i < kNumSteps; ++i) {
            int r = s5.stepRow[i];
            if (v6) r = r > 8 ? 0 : (r ? 1 + ((r - 1) * 10 + 7) / 14 : 0);  // old row 0..7 -> 0..5, rounded: the contour is kept
            stepRow_[i] = r > kStepRows ? 0 : (uint8_t)r;
          }
          stepLen_ = s5.stepLen == 8 ? 8 : 16;
          harpOct_ = s5.harpOct > 2 ? 1 : s5.harpOct;
          harpChord_ = s5.harpChord % 4;
          harpChordMode_ = s5.harpChordMode != 0;
          harpSus_ = s5.harpSus != 0;
          kalOct_ = s5.kalOct > 2 ? 1 : s5.kalOct;
          kalTimbre_ = s5.kalTimbre % 2;
          kalChord_ = s5.kalChord % 3;
          kalSus_ = s5.kalSus != 0;
        }
      }
    }
  } else {  // saved by an older firmware: keep the user's own settings, add the PARTY loop
    preset_ = PRESET_PARTY;
    seedLoop_ = true;
  }
  return true;
}

// ---------------------------------------------------------------- frame update
void App::update(uint32_t nowMs) {
  nowMs_ = nowMs;
  m_.nowMs = nowMs;

  // safety net: a finger that is no longer down must not leave a PIANO note held (a release edge that was swallowed by
  // a yellow-held FX, a menu / help overlay or a dropped touch report would otherwise hold an ORGAN note for ever)
  if (!m_.touchDown && (pianoSemi_ >= 0 || pianoNoteCount_ > 0)) pianoStop();

  // key holds
  for (int k = 0; k < 2; ++k) {
    KeyState& ks = keys_[k];
    if (ks.down && !ks.holding && !comboUsed_ && nowMs - ks.downMs >= kHoldMs) {
      ks.holding = true;
      keyHoldStart((Key)k);
    }
  }

  // safety net: the HAL failed to start or finish a recording
  if (recording_ && nowMs - gRecStartMs > (uint32_t)(kMaxRecSeconds * 1000.f) + 3000u) {
    recording_ = false;
    m_.overlay = Overlay::NONE;
    e_->setSample(nullptr, 0, 0);
    recordedSample_ = false;
    useDefaultSample();
    toast("MIC ERR");
  }

  // a STEP pattern / HARP / KALIMBA setting changed: save it once the edits have paused (one NVS write per burst)
  if (dirty_ && nowMs - dirtyMs_ > 1500) saveSettings();

  // pending menu confirmation times out
  if (armedItem_ >= 0 && nowMs - armedMs_ >= kConfirmMs) {
    armedItem_ = -1;
    if (m_.overlay == Overlay::MENU) rebuildMenu();
  }

  // engine meters
  EngineMeters em;
  e_->meters(em);
  {  // CALM views show the meters at 7.5 Hz: level / spectrum change on every frame (loud music) and would redraw the whole spectrum ring and figure each time
    const bool calmView = m_.motion == Motion::SMOOTH && m_.overlay == Overlay::NONE &&
                          (m_.mode == Mode::KAOS || m_.mode == Mode::SAMPLE || m_.mode == Mode::PADS);
    const uint32_t slot = nowMs / (2 * kUiCalmMs);  // 7.5 Hz
    if (!calmView || slot != meterSlot_) {
      meterSlot_ = calmView ? slot : 0xFFFFFFFFu;
      m_.level = em.level;
      for (int b = 0; b < 8; ++b) m_.spectrum[b] = em.spectrum[b];
    }
  }
  m_.step = em.step;
  m_.bar = em.bar;
  m_.beatPhase = em.beatPhase;
  m_.note = em.note;
  for (int i = 0; i < kNumPads; ++i) m_.padFlash[i] = em.padFlash[i];
  m_.loopPos = em.loopPos;
  m_.loopLayers = em.loopLayers;
  m_.loopRec = em.loopRec;
  m_.loopPlay = em.loopPlay;
  m_.playhead = em.playhead;
  m_.playing = gSeqPlay || em.loopPlay || m_.note >= 0;
  for (int i = 0; i < kNumPads; ++i) m_.seq[i] = e_->seqRow(i);

  // names / musical state
  m_.bpm = bpm_;
  m_.scaleName = Engine::scaleName(scaleIdx_);
  m_.keyName = Engine::noteName(key_);
  m_.arpOn = gArp;
  m_.holdOn = gHold;
  m_.fxName = Engine::fxName(gFxType);
  m_.tiltOn = tiltOn_;
  m_.kit = programIdx_[1];
  m_.kitName = Engine::programName(1, programIdx_[1]);

  // GRID view (also read by touch handling): states, record phase, delayed save of clip changes
  e_->gridView(gv_);
  for (int t = 0; t < kGridRows; ++t)
    for (int c = 0; c < kGridCols; ++c) { m_.cellState[t][c] = gv_.state[t][c]; m_.cellKind[t][c] = gv_.kind[t][c]; }
  m_.gridScene = gv_.scene;
  m_.gridRecTrack = gv_.recTrack; m_.gridRecScene = gv_.recScene; m_.gridRecPhase = gv_.recPhase;
  m_.gridRecArm = recArm_; m_.gridClearArm = clearArm_; m_.gridAuto = gridAuto_;
  m_.barPos = gv_.barPos;
  if (gv_.recPhase != 0) { lastRecT_ = gv_.recTrack; lastRecS_ = gv_.recScene; }
  if (lastRecPhase_ != 0 && gv_.recPhase == 0) {
    if (lastRecT_ >= 0 && gv_.kind[lastRecT_][lastRecS_] == GK_GESTURE) { toast("CLIP SAVED"); gridSavePending_ = true; gridSaveMs_ = nowMs_; }
    else toast("REC CANCEL");
    if (m_.mode == Mode::GRID) e_->touch(false, 0.5f, 0.5f);
  }
  lastRecPhase_ = gv_.recPhase;
  if (gridSavePending_ && nowMs_ - gridSaveMs_ > 300) { gridSavePending_ = false; saveGrid(); }

  // per-mode part (program names, ring button state, play-mode views)
  const ModeDesc& md = desc(m_.mode);
  for (int i = 0; i < 4; ++i) { m_.ringLabel[i] = md.labels[i]; m_.ringActive[i] = false; }
  (this->*md.update)(em);

  // trail ages
  for (int i = 0; i < kTrailLen; ++i) {
    if (!gTrailMs[i]) { m_.trailAge[i] = 255; continue; }
    uint32_t age = nowMs - gTrailMs[i];
    m_.trailAge[i] = age >= kTrailLifeMs ? 255 : (uint8_t)(age * 254 / kTrailLifeMs);
  }

  // expire toast
  if (m_.toast && m_.toast[0] && nowMs - m_.toastMs > 900) m_.toast = "";
#ifdef CW_UI_CORES3
  s3Update();
#endif
}

// ================================================================ per-mode update / handlers
void App::updXY(const EngineMeters& em) {
  int md = m_.mode == Mode::SAMPLE ? 2 : 0;
  m_.program = programIdx_[md];
  m_.programName = Engine::programName(md, programIdx_[md]);
  m_.ringActive[0] = em.loopRec;
  m_.ringActive[1] = gArp;
  m_.ringActive[2] = gHold;
}

void App::updPads(const EngineMeters& em) {
  m_.program = programIdx_[1];
  m_.programName = Engine::programName(1, programIdx_[1]);
  m_.ringActive[0] = gSeqPlay;
  m_.ringActive[1] = gSeqRec;
  m_.ringActive[3] = gFill;
  // FILL: note-repeat the held pad on every 16th
  if (gFill && touchWasDown_ && lastPad_ >= 0 && touchStartRing_ < 0 && !fxHeld_) {
    if (em.step != gFillStep) {
      if (gFillStep >= 0) e_->padHit(lastPad_, 0.7f);
      gFillStep = em.step;
    }
  } else {
    gFillStep = -1;
  }
}

// ---------------------------------------------------------------- PIANO
// 2 rows of 7 white keys (+ black keys). Touch = one finger (the panel is single-touch), so the
// CHORD button turns one key into a triad / 7th built from the current scale. Sliding the finger
// to another key plays it (glissando). Octave via the bezel, timbre via the yellow key.
void App::pianoStop() {
  for (int i = 0; i < pianoNoteCount_; ++i) e_->keyOff(pianoNotes_[i]);
  pianoNoteCount_ = 0;
  pianoSemi_ = -1;
  for (bool& h : keyHeld_) h = false;
}
void App::pianoPlay(int semi, float vel) {
  pianoStop();
  int base = 36 + 12 * pianoOct_;
  int note = base + semi;
  int cnt = kChordCount[chordMode_];
  int out[4];
  int n = Engine::chordNotes(scaleIdx_, note, key_, cnt, out);
  for (int i = 0; i < n; ++i) {
    int nn = out[i];
    if (nn > 108) nn -= 12;
    e_->keyOn(nn, i == 0 ? vel : vel * 0.85f, pianoTimbre_);
    pianoNotes_[pianoNoteCount_++] = nn;
    int sm = nn - base;
    if (sm >= 0 && sm < kPianoKeys) { keyHitMs_[sm] = nowMs_ ? nowMs_ : 1; keyHeld_[sm] = true; }
  }
  pianoSemi_ = semi;
  m_.note = note;
}
void App::touchPiano(const TouchEv& t) {
  if (!t.down) { if (t.edgeUp) pianoStop(); return; }
  int semi = lay::pianoKeyAt(t.px, t.py, pianoSz_);
  if (semi < 0) { pianoStop(); return; }
  if (semi != pianoSemi_) {
    int x, y, w, h;
    lay::pianoKeyRect(semi, x, y, w, h, pianoSz_);
    float v = 0.55f + 0.45f * ((float)(t.py - y) / (float)h);
    pianoPlay(semi, v < 0.4f ? 0.4f : (v > 1.f ? 1.f : v));
    buzz(5, 80);
  }
}
void App::ringPiano(int idx) {
  switch (idx) {
    case 0: if (pianoOct_ < 3) ++pianoOct_; toast("OCT UP"); break;
    case 1: chordMode_ = (chordMode_ + 1) % 3; toast(kChordModeNames[chordMode_]); break;
    case 2: pedal_ = !pedal_; e_->keysSustain(pedal_); toast(pedal_ ? "SUSTAIN" : "SUS OFF"); break;
    case 3: if (pianoOct_ > 0) --pianoOct_; toast("OCT DOWN"); break;
  }
}
void App::yellowPiano() {
  pianoTimbre_ = (pianoTimbre_ + progDir_ + kNumPianoTimbres) % kNumPianoTimbres;
  toast(kPianoNames[pianoTimbre_]);
}
void App::leavePiano() { pianoStop(); e_->keysAllOff(); if (pedal_) { pedal_ = false; e_->keysSustain(false); } }
void App::updPiano(const EngineMeters&) {
  m_.program = pianoTimbre_;
  m_.programName = kPianoNames[pianoTimbre_];
  m_.pianoBase = 36 + 12 * pianoOct_;
  m_.pianoSize = pianoSz_;
  m_.chordModeName = kChordModeNames[chordMode_];
  m_.sustainOn = pedal_;
  m_.note = pianoSemi_ >= 0 ? m_.pianoBase + pianoSemi_ : -1;
  uint16_t mask = Engine::scaleMask(scaleIdx_);
  for (int i = 0; i < kPianoKeys; ++i) {
    int rel = ((m_.pianoBase + i - key_) % 12 + 12) % 12;
    m_.keyRole[i] = rel == 0 ? 2 : ((mask >> rel) & 1 ? 1 : 0);
    uint32_t age = keyHitMs_[i] ? nowMs_ - keyHitMs_[i] : 100000u;
    int lit = keyHeld_[i] ? 255 : (age < 450u ? (int)(255 - age * 255 / 450u) : 0);
    m_.keyLit[i] = (uint8_t)lit;
  }
  m_.ringActive[1] = chordMode_ != 0;
  m_.ringActive[2] = pedal_;
}

// ---------------------------------------------------------------- GUITAR
// Standard tuning E A D G B E. 8 chord chips (diatonic to the key) set the left hand; dragging
// across the strings strums (down / up by direction, one note per string crossed, the faster the
// louder); touching a string and lifting plays that single note. The left 24% of the strings is the
// mute strip (percussive "chk"), the PM ring button is the palm / bridge mute, MUTE damps everything.
void App::rebuildChords() {
  uint16_t mask = Engine::scaleMask(scaleIdx_);
  bool minorKey = (mask & (1u << 3)) && !(mask & (1u << 4));
  ChordSpec chips[kNumChordChips];
  chordChips(minorKey, chips);
  for (int i = 0; i < kNumChips; ++i) {
    int root = (key_ + chips[i].rootOff) % 12;
    snprintf(m_.chordLabel[i], sizeof m_.chordLabel[i], "%s%s", Engine::noteName(root),
             chips[i].quality == CQ_MIN ? "-" : (chips[i].quality == CQ_DOM7 ? "7" : ""));
    m_.chordQual[i] = chips[i].quality;
    if (i == chordSel_) guitarShape(root, chips[i].quality, m_.chordFret);
  }
}
void App::guitarPluck(int s, float vel, int delayMs, bool dead) {
  if (s < 0 || s > 5) return;
  if (nowMs_ - strPluckMs_[s] < 55 && strPluckMs_[s]) return;  // one touch never double-fires a string
  int fret = m_.chordFret[s];
  if (fret < 0) return;  // string not part of this chord
  strPluckMs_[s] = nowMs_ ? nowMs_ : 1;
  strHitMs_[s] = strPluckMs_[s];
  e_->gtrPluck(s, kGtrOpen[s] + fret + gtrCapo_, vel, delayMs, (palmMute_ ? 1 : 0) | (dead ? 2 : 0));
}
// Two hands: a finger that starts in the LEFT half chooses the chord by its height (the 8 chords
// of the key stacked top to bottom; sliding changes it; the choice stays after the finger leaves).
// A finger that starts in the RIGHT half plays the strings (cross = strum, tap = single note).
// With a 2-point panel (CST9217) both work at once; with a 1-point panel (CST820) the left choice is
// simply held while the right hand plays.
void App::selectChordRow(int row) {
  if (row == chordSel_) return;
  chordSel_ = row;
  rebuildChords();
  buzz(6, 100);
}
void App::guitarFinger(const TouchPt& pt, int slot, bool isNew) {
  GFinger& f = gf_[slot];
  if (isNew) {
    f.left = pt.x < lay::kGtrSplitX;
    f.lastY = (float)pt.y;
    if (f.left) { selectChordRow(lay::guitarChordAt(pt.x, pt.y)); return; }
    int s = lay::guitarStringAt(pt.x, pt.y);
    if (s >= 0) {
      guitarPluck(s, 0.8f, 0, lay::guitarMuteZone(pt.x, s));
      m_.strumDir = 0;
      buzz(6, 90);
    }
    return;
  }
  if (f.left) { selectChordRow(lay::guitarChordAt(pt.x, pt.y)); f.lastY = (float)pt.y; return; }
  float y = (float)pt.y, y0 = f.lastY;
  f.lastY = y;
  if (fabsf(y - y0) < 1.f) return;
  bool down = y > y0;
  m_.strumDir = down ? 1 : -1;
  float vel = 0.5f + fminf(0.5f, fabsf(y - y0) / 70.f);
  bool dead = lay::guitarMuteZone(pt.x, 2);
  int k = 0;
  for (int i = 0; i < 6; ++i) {
    int s = down ? i : 5 - i;
    float ys = lay::guitarStringY(s);
    bool crossed = down ? (y0 < ys && y >= ys) : (y0 > ys && y <= ys);
    if (!crossed) continue;
    guitarPluck(s, vel, k * kStrumMs[gtrSpeed_], dead);
    ++k;
  }
  if (k) buzz(4, 70);
}
void App::touchGuitar(const TouchEv&) {
  bool seen[2] = {false, false};
  for (int i = 0; i < nPts_; ++i) {
    const TouchPt& pt = pts_[i];
    int slot = -1;
    for (int k = 0; k < 2; ++k) if (gf_[k].on && gf_[k].id == pt.id) slot = k;
    bool isNew = slot < 0;
    if (isNew) {
      if (!lay::inXYArea(pt.x, pt.y)) continue;  // bezel
      for (int k = 0; k < 2; ++k) if (!gf_[k].on) { slot = k; break; }
      if (slot < 0) continue;
      gf_[slot].on = true; gf_[slot].id = pt.id;
    }
    seen[slot] = true;
    guitarFinger(pt, slot, isNew);
  }
  for (int k = 0; k < 2; ++k) if (gf_[k].on && !seen[k]) gf_[k].on = false;
}
void App::ringGuitar(int idx) {
  switch (idx) {
    case 0: e_->gtrDamp(); toast("MUTE"); break;
    case 1: palmMute_ = !palmMute_; toast(palmMute_ ? "PALM MUTE" : "PM OFF"); break;
    case 2: gtrCapo_ = (gtrCapo_ + 1) % 6; { static char c[12]; snprintf(c, sizeof c, "CAPO %d", gtrCapo_); toast(c); } break;
    case 3: gtrSpeed_ = (gtrSpeed_ + 1) % 3; toast(kSpeedNames[gtrSpeed_]); break;
  }
}
void App::yellowGuitar() {
  gtrTone_ = (gtrTone_ + progDir_ + 3) % 3;
  e_->gtrSetTone(gtrTone_);
  toast(kToneNames[gtrTone_]);
}
void App::leaveGuitar() { e_->gtrDamp(); gf_[0].on = gf_[1].on = false; }
void App::updGuitar(const EngineMeters&) {
  m_.program = gtrTone_;
  m_.programName = kToneNames[gtrTone_];
  m_.toneName = kToneNames[gtrTone_];
  m_.chordSel = chordSel_;
  m_.palmMute = palmMute_;
  m_.capo = gtrCapo_;
  rebuildChords();
  for (int s = 0; s < 6; ++s) {
    uint32_t age = strHitMs_[s] ? nowMs_ - strHitMs_[s] : 100000u;
    m_.stringLit[s] = age < 700u ? (uint8_t)(255 - age * 255 / 700u) : 0;
  }
  m_.ringActive[1] = palmMute_;
  m_.ringActive[2] = gtrCapo_ > 0;
}

// ---------------------------------------------------------------- GRID
// 5 tracks (rows) x 4 scenes (columns). A tap queues the cell for the next bar; a column head
// launches the whole scene; the same row's other cells stop. REC arms a free cell: the face turns
// into the XY pad for one bar and the gesture is stored (own NVS key "grid").
void App::saveGrid() {
  static uint8_t buf[kGridMaxSave];
  int n = e_->gridSave(buf, (int)sizeof buf);
  if (n > 0) p_->saveBlob("grid", buf, n);
}
void App::loadGrid() {
  static uint8_t buf[kGridMaxSave];
  int n = p_->loadBlob("grid", buf, (int)sizeof buf);
  if (n >= 8) e_->gridLoad(buf, n);
}
void App::touchGrid(const TouchEv& t) {
  if (gv_.recPhase != 0) { touchXY(t); return; }  // recording: the face is the XY pad
  if (!t.edgeDown) return;
  int sc = lay::gridSceneAt(t.px, t.py);
  if (sc >= 0) {
    e_->gridScene(sc);
    static char b[12];
    snprintf(b, sizeof b, "SCENE %c", 'A' + sc);
    toast(b);
    buzz(10, 140);
    return;
  }
  int tr, s;
  if (!lay::gridCellAt(t.px, t.py, tr, s)) return;
  bool empty = gv_.kind[tr][s] == GK_NONE;
  if (clearArm_) {
    clearArm_ = false;
    if (!empty) { e_->gridClear(tr, s); toast("CLEARED"); gridSavePending_ = true; gridSaveMs_ = nowMs_; }
    return;
  }
  if (recArm_) {
    if (!empty) { toast("NOT EMPTY"); return; }
    if (gv_.freeSlots <= 0) { toast("CLIPS FULL"); recArm_ = false; return; }
    recArm_ = false;
    e_->gridRecord(tr, s);
    e_->touch(false, 0.5f, 0.5f);
    toast("REC NEXT BAR");
    buzz(20, 180);
    return;
  }
  if (empty) { toast("EMPTY"); return; }
  e_->gridToggle(tr, s);
  buzz(8, 120);
}
void App::ringGrid(int idx) {
  if (gv_.recPhase != 0) { e_->gridCancelRecord(); e_->touch(false, 0.5f, 0.5f); toast("REC CANCEL"); return; }
  switch (idx) {
    case 0: recArm_ = !recArm_; clearArm_ = false; toast(recArm_ ? "PICK EMPTY" : "REC OFF"); break;
    case 1: e_->gridStopAll(); recArm_ = clearArm_ = false; toast("ALL STOP"); break;
    case 2: clearArm_ = !clearArm_; recArm_ = false; toast(clearArm_ ? "PICK A CLIP" : "CLEAR OFF"); break;
    case 3: gridAuto_ = !gridAuto_; e_->gridAuto(gridAuto_); toast(gridAuto_ ? "AUTO ON" : "AUTO OFF"); break;
  }
}
void App::leaveGrid() {
  if (gv_.recPhase != 0) e_->gridCancelRecord();
  e_->touch(false, 0.5f, 0.5f);
  recArm_ = clearArm_ = false;
}
void App::updGrid(const EngineMeters&) {
  m_.program = programIdx_[0];
  m_.programName = Engine::programName(0, programIdx_[0]);
  m_.ringActive[0] = recArm_ || gv_.recPhase != 0;
  m_.ringActive[1] = gv_.anyPlaying;
  m_.ringActive[2] = clearArm_;
  m_.ringActive[3] = gridAuto_;
  if (gv_.recPhase != 0) { m_.ringLabel[0] = "CANCEL"; }
}

#ifndef CW_UI_CORES3  // STEP / HARP / KALIMBA have no CoreS3 screen yet (they are not offered there)
// ================================================================ STEP / HARP / KALIMBA
// All three read the fingers themselves (two fingers are fine): pf_[] follows the touch points by id, each with its position in the
// previous frame, so a handler sees "new finger" and "moved from .. to ..".
void App::trackFingers() {
  bool seen[2] = {false, false};
  for (int i = 0; i < nPts_; ++i) {
    const TouchPt& pt = pts_[i];
    int slot = -1;
    for (int k = 0; k < 2; ++k) if (pf_[k].on && pf_[k].id == pt.id) slot = k;
    if (slot < 0) {
      float dx = (float)(pt.x - layout::kCX), dy = (float)(pt.y - layout::kCY);
      if (dx * dx + dy * dy >= (float)(layout::kRingInner * layout::kRingInner)) continue;  // starts on the bezel: not ours
      for (int k = 0; k < 2; ++k) if (!pf_[k].on) { slot = k; break; }
      if (slot < 0) continue;
      PFinger& f = pf_[slot];
      f.on = true; f.id = pt.id; f.nw = true;
      f.x = f.ox = (float)pt.x; f.y = f.oy = (float)pt.y;
    } else {
      PFinger& f = pf_[slot];
      f.nw = false; f.ox = f.x; f.oy = f.y; f.x = (float)pt.x; f.y = (float)pt.y;
    }
    pf_[slot].live = true;
    seen[slot] = true;
  }
  for (int k = 0; k < 2; ++k) if (pf_[k].on && !seen[k]) { pf_[k].on = false; pf_[k].live = false; }
}
void App::leaveFingers() { pf_[0] = PFinger(); pf_[1] = PFinger(); }

// ---------------------------------------------------------------- STEP
void App::stepSend() {
  for (int i = 0; i < kNumSteps; ++i) e_->stepSet(i, stepRow_[i]);
  e_->stepLen(stepLen_);
}
bool App::stepToggle(int step, int row) {
  if (step < 0 || step >= stepLen_ || row < 0 || row >= kStepRows) return false;
  int cur = stepRow_[step] - 1;  // -1 = rest
  // a step holds ONE note. Touching a step that has a note erases it when the touch lands on it or one row beside it (a finger is
  // wider than a 20 px row), otherwise the note moves to the touched row.
  if (cur >= 0 && (row - cur == 0 || row - cur == 1 || row - cur == -1)) {
    stepRow_[step] = 0;
    stepEraseMs_ = nowMs_ ? nowMs_ : 1; stepErasePos_ = (uint8_t)step; stepEraseRow_ = (uint8_t)cur;
  } else { stepRow_[step] = (uint8_t)(row + 1); e_->stepNote(row, 0.85f); stepEditMs_[step] = nowMs_ ? nowMs_ : 1; }
  e_->stepSet(step, stepRow_[step]);
  markDirty();
  return stepRow_[step] != 0;
}
void App::stepRandom() {
  int row = 3;
  for (int i = 0; i < stepLen_; ++i) {
    rnd_ = rnd_ * 1664525u + 1013904223u;
    bool on = ((rnd_ >> 24) % 100) < 62 || (i % 4 == 0 && ((rnd_ >> 16) & 3) != 0);
    if (!on) { stepRow_[i] = 0; continue; }
    rnd_ = rnd_ * 1664525u + 1013904223u;
    int move = (int)((rnd_ >> 24) % 5) - 2;  // a walk through the scale: neighbours are likelier than leaps
    row += move;
    if (row < 0) row = 1;
    if (row > kStepRows - 1) row = kStepRows - 2;
    stepRow_[i] = (uint8_t)(row + 1);
  }
  stepSend();
  markDirty();
}
void App::touchStep(const TouchEv&) {
  trackFingers();
  for (int k = 0; k < 2; ++k) {
    PFinger& f = pf_[k];
    if (!f.on || !f.live) continue;
    int st, row;
    bool inCell = layout::stepCellAt((int)f.x, (int)f.y, st, row);
    if (!f.nw) {
      // a row is narrower than a finger: after placing a note the same finger can slide up / down inside the sector to put it on the
      // right row (it sounds again on every change)
      if (f.placed >= 0 && inCell && st == f.placed && stepRow_[st] != row + 1) {
        stepRow_[st] = (uint8_t)(row + 1);
        e_->stepSet(st, stepRow_[st]);
        e_->stepNote(row, 0.85f);
        stepEditMs_[st] = nowMs_ ? nowMs_ : 1;
        markDirty();
      }
      continue;
    }
    f.nw = false;
    f.placed = -1;
    if (!inCell) continue;
    if (st >= stepLen_) { toast("OUT OF LEN"); continue; }
    if (stepToggle(st, row)) f.placed = st;
    buzz(6, 100);
  }
}
void App::ringStep(int idx) {
  switch (idx) {
    case 0: stepPlay_ = !stepPlay_; e_->stepPlay(stepPlay_); toast(stepPlay_ ? "PLAY" : "STOP"); break;
    case 1: memset(stepRow_, 0, sizeof stepRow_); stepSend(); markDirty(); toast("CLEAR"); break;
    case 2: stepLen_ = stepLen_ == 16 ? 8 : 16; e_->stepLen(stepLen_); markDirty(); toast(stepLen_ == 16 ? "16 STEPS" : "8 STEPS"); break;
    case 3: stepRandom(); toast("RANDOM"); break;
  }
}
void App::yellowStep() {  // the KAOS program (shared with KAOS / GRID recording), then a short audition of it
  yellowXY();
  e_->stepNote(3, 0.9f);
}
void App::updStep(const EngineMeters& em) {
  m_.program = programIdx_[0];
  m_.programName = Engine::programName(0, programIdx_[0]);
  memcpy(m_.stepRow, stepRow_, sizeof stepRow_);
  m_.stepLen = stepLen_;
  m_.stepPlaying = stepPlay_;
  m_.stepPos = em.step % stepLen_;
  // effects: when the hand moved on / started a lap (seen here, once per frame: exact enough for a picture)
  if (!stepPlay_) { stepSeen_ = -1; stepHitMs_ = stepLapMs_ = stepPlayMs_ = 0; }
  else if (m_.stepPos != stepSeen_) {
    if (stepSeen_ < 0) stepPlayMs_ = nowMs_ ? nowMs_ : 1;
    stepSeen_ = m_.stepPos;
    stepHitMs_ = nowMs_ ? nowMs_ : 1;
    if (m_.stepPos == 0) stepLapMs_ = stepHitMs_;
  }
  m_.stepHitMs = stepHitMs_; m_.stepLapMs = stepLapMs_; m_.stepPlayMs = stepPlayMs_;
  memcpy(m_.stepEditMs, stepEditMs_, sizeof stepEditMs_);
  m_.stepEraseMs = stepEraseMs_; m_.stepErasePos = stepErasePos_; m_.stepEraseRow = stepEraseRow_;
  m_.ringLabel[0] = stepPlay_ ? "STOP" : "PLAY";
  m_.ringActive[0] = stepPlay_;
  m_.ringActive[2] = stepLen_ == 8;
}

// ---------------------------------------------------------------- HARP
// 12 strings. SCALE: the notes of the scale from the key upwards; CHORD: only the tones of the chord (I IV V VI of the key),
// repeated over the octaves - every string you can touch is in tune with the chord.
void App::harpRebuild() {
  uint16_t mask = Engine::scaleMask(scaleIdx_);
  bool minorKey = (mask & (1u << 3)) && !(mask & (1u << 4));
  int base = 36 + 12 * harpOct_ + key_;
  int n = 0;
  if (!harpChordMode_) {
    for (int o = 0; n < kHarpStrings && o < 6; ++o)
      for (int pc = 0; pc < 12 && n < kHarpStrings; ++pc)
        if ((mask >> pc) & 1) {
          int nn = base + 12 * o + pc;
          harpNote_[n] = (uint8_t)(nn > 100 ? nn - 12 : nn);
          harpRole_[n] = pc == 0 ? 2 : 0;
          ++n;
        }
    snprintf(harpChordBuf_, sizeof harpChordBuf_, "SCALE %s", Engine::noteName(key_));
  } else {
    static const int rootMaj[4] = {0, 5, 7, 9}, rootMin[4] = {0, 5, 7, 8};
    int rpc = (minorKey ? rootMin : rootMaj)[harpChord_];
    int out[4];
    Engine::chordNotes(scaleIdx_, base + rpc, key_, 3, out);
    int shift = 0;
    while (out[2] + 12 * (kHarpStrings / 3 - 1) + shift > 100) shift -= 12;  // keep the top string playable (high roots at OCT+ use the octave below)
    for (int i = 0; i < kHarpStrings; ++i) {
      int nn = out[i % 3] + 12 * (i / 3) + shift;
      harpNote_[i] = (uint8_t)nn;
      harpRole_[i] = (i % 3 == 0) ? 2 : 1;
    }
    snprintf(harpChordBuf_, sizeof harpChordBuf_, "%s  %s", kChordRoman[harpChord_], Engine::noteName(key_ + rpc));
  }
}
void App::harpPluckString(int s, float vel, int delayMs, float y) {
  if (s < 0 || s >= kHarpStrings) return;
  if (harpPluckMs_[s] && nowMs_ - harpPluckMs_[s] < 90) return;  // a finger resting on a string never re-fires it
  harpPluckMs_[s] = harpHitMs_[s] = nowMs_ ? nowMs_ : 1;
  harpVel_[s] = (uint8_t)(fminf(1.f, fmaxf(0.f, vel)) * 255.f);
  harpHitY_[s] = (uint8_t)(fminf(466.f, fmaxf(0.f, y)) * 0.5f);
  e_->harpPluck(s, harpNote_[s], vel, delayMs, harpSus_);
}
void App::touchHarp(const TouchEv&) {
  trackFingers();
  for (int k = 0; k < 2; ++k) {
    PFinger& f = pf_[k];
    if (!f.on || !f.live) continue;
    if (f.nw) {
      f.nw = false;
      int s = layout::harpStringAt((int)f.x, (int)f.y);
      if (s >= 0) { harpPluckString(s, 0.8f, 0, f.y); buzz(5, 80); }
      continue;
    }
    // glissando: every string whose x lies between the previous and the current finger position, in the order crossed
    float x0 = f.ox, x1 = f.x;
    if (fabsf(x1 - x0) < 0.5f) continue;
    bool right = x1 > x0;
    float vel = 0.55f + fminf(0.4f, fabsf(x1 - x0) / 90.f);
    int cnt = 0;
    for (int i = 0; i < kHarpStrings; ++i) {
      int s = right ? i : kHarpStrings - 1 - i;
      float xs = layout::harpStringX(s);
      bool crossed = right ? (x0 < xs && x1 >= xs) : (x0 > xs && x1 <= xs);
      if (!crossed) continue;
      float yy = f.oy + (f.y - f.oy) * ((xs - x0) / (x1 - x0));
      float ya, yb;
      layout::harpStringExtent(s, ya, yb);
      if (yy < ya - 18.f || yy > yb + 18.f) continue;
      harpPluckString(s, vel, cnt++ * 5, yy);
    }
    if (cnt) buzz(4, 70);
  }
}
void App::ringHarp(int idx) {
  switch (idx) {
    case 0: if (harpOct_ < 2) ++harpOct_; harpRebuild(); markDirty(); toast("OCT UP"); break;
    case 1:  // CHORD: from the scale harp to the chord harp on I, then I -> IV -> V -> VI -> I ...
      if (!harpChordMode_) harpChordMode_ = true; else harpChord_ = (harpChord_ + 1) % 4;
      harpRebuild(); markDirty(); toast(kChordRoman[harpChord_]);
      break;
    case 2: harpSus_ = !harpSus_; markDirty(); toast(harpSus_ ? "SUSTAIN" : "SUS OFF"); break;
    case 3: if (harpOct_ > 0) --harpOct_; harpRebuild(); markDirty(); toast("OCT DOWN"); break;
  }
}
void App::yellowHarp() {  // SCALE <-> CHORD HARP
  harpChordMode_ = !harpChordMode_;
  harpRebuild();
  markDirty();
  toast(harpChordMode_ ? "CHORD HARP" : "SCALE");
}
void App::updHarp(const EngineMeters&) {
  harpRebuild();
  m_.program = harpChordMode_ ? 1 : 0;
  m_.programName = harpChordMode_ ? "CHORD" : "SCALE";
  m_.harpChordName = harpChordBuf_;
  m_.harpChordMode = harpChordMode_;
  m_.harpSus = harpSus_;
  m_.harpOct = harpOct_;
  for (int i = 0; i < kHarpStrings; ++i) {
    m_.harpNote[i] = harpNote_[i];
    m_.harpRole[i] = harpRole_[i];
    uint32_t age = harpHitMs_[i] ? nowMs_ - harpHitMs_[i] : 100000u;
    m_.harpLit[i] = age < 900u ? (uint8_t)(255 - age * 255 / 900u) : 0;
    m_.harpHitMs[i] = harpHitMs_[i]; m_.harpVel[i] = harpVel_[i]; m_.harpHitY[i] = harpHitY_[i];
  }
  m_.ringActive[1] = harpChordMode_;
  m_.ringActive[2] = harpSus_;
}

// ---------------------------------------------------------------- KALIMBA
// 11 tines (the middle one is the lowest, the others go up alternately to the right and left): scale tones from the key.
// Yellow = KALIMBA (steel tine) <-> MARIMBA (wooden bar). CHORD = OFF / TRIAD / 7TH like PIANO.
void App::kalNotes(uint8_t out[kKalKeys]) {
  uint16_t mask = Engine::scaleMask(scaleIdx_);
  int base = 48 + 12 * kalOct_ + key_;
  int n = 0;
  for (int o = 0; n < kKalKeys && o < 6; ++o)
    for (int pc = 0; pc < 12 && n < kKalKeys; ++pc)
      if ((mask >> pc) & 1) { int nn = base + 12 * o + pc; out[n++] = (uint8_t)(nn > 100 ? nn - 12 : nn); }
}
void App::kalPluck(int rank, float vel) {
  if (rank < 0 || rank >= kKalKeys) return;
  uint8_t notes[kKalKeys];
  kalNotes(notes);
  int out[4];
  int n = Engine::chordNotes(scaleIdx_, notes[rank], key_, kChordCount[kalChord_], out);
  int timbre = kalTimbre_ == 0 ? 6 : 5;  // KT_KALIMBA / KT_MARIMBA
  for (int i = 0; i < n; ++i) {
    int nn = out[i] > 105 ? out[i] - 12 : out[i];
    e_->keyOn(nn, i == 0 ? vel : vel * 0.8f, timbre, kalSus_);
    // picture only: a chord tone that has a tine of its own lights that tine too
    for (int r = 0; i > 0 && r < kKalKeys; ++r)
      if (r != rank && notes[r] == out[i]) { kalHitMs_[r] = nowMs_ ? nowMs_ : 1; kalVel_[r] = (uint8_t)(vel * 0.8f * 255.f); kalPart_[r] = 1; }
  }
  kalHitMs_[rank] = nowMs_ ? nowMs_ : 1;
  kalVel_[rank] = (uint8_t)(fminf(1.f, vel) * 255.f); kalPart_[rank] = 0;
}
void App::touchKal(const TouchEv&) {
  trackFingers();
  for (int k = 0; k < 2; ++k) {
    PFinger& f = pf_[k];
    if (!f.on || !f.nw) continue;
    f.nw = false;
    int rank = layout::kalimbaKeyAt((int)f.x, (int)f.y);
    if (rank < 0) continue;
    int x, y, w, h;
    layout::kalimbaKeyRect(rank, x, y, w, h);
    float v = 0.95f - 0.4f * fminf(1.f, fmaxf(0.f, ((float)f.y - (float)y) / (float)h));  // nearer the tip = harder
    kalPluck(rank, v);
    buzz(5, 80);
  }
}
void App::ringKal(int idx) {
  switch (idx) {
    case 0: if (kalOct_ < 2) ++kalOct_; markDirty(); toast("OCT UP"); break;
    case 1: kalChord_ = (kalChord_ + 1) % 3; markDirty(); toast(kChordModeNames[kalChord_]); break;
    case 2: kalSus_ = !kalSus_; markDirty(); toast(kalSus_ ? "SUSTAIN" : "SUS OFF"); break;
    case 3: if (kalOct_ > 0) --kalOct_; markDirty(); toast("OCT DOWN"); break;
  }
}
void App::yellowKal() {
  kalTimbre_ = 1 - kalTimbre_;
  markDirty();
  toast(kKalNames[kalTimbre_]);
}
void App::updKal(const EngineMeters&) {
  m_.program = kalTimbre_;
  m_.programName = kKalNames[kalTimbre_];
  m_.kalOct = kalOct_;
  m_.kalSus = kalSus_;
  m_.sustainOn = kalSus_;
  m_.chordModeName = kChordModeNames[kalChord_];
  kalNotes(m_.kalNote);
  uint16_t mask = Engine::scaleMask(scaleIdx_);
  (void)mask;
  for (int r = 0; r < kKalKeys; ++r) {
    m_.kalRole[r] = ((((int)m_.kalNote[r] - key_) % 12 + 12) % 12) == 0 ? 2 : 0;
    uint32_t age = kalHitMs_[r] ? nowMs_ - kalHitMs_[r] : 100000u;
    m_.kalLit[r] = age < 600u ? (uint8_t)(255 - age * 255 / 600u) : 0;
    m_.kalHitMs[r] = kalHitMs_[r]; m_.kalVel[r] = kalVel_[r]; m_.kalPart[r] = kalPart_[r];
  }
  m_.ringActive[1] = kalChord_ != 0;
  m_.ringActive[2] = kalSus_;
}
#endif  // !CW_UI_CORES3

#ifdef CW_UI_CORES3
#include "app/App_cores3.inc"  // the CoreS3 on-screen controls (top bar, rail, HOME, SETUP, HELP): part of this file on purpose
#endif

}  // namespace cw
