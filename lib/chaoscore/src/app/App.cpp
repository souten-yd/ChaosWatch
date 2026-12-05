// ChaosWatch - application controller.
#include "app/App.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "engine/Engine.h"
#include "ui/Ui.h"

namespace cw {

namespace {
constexpr uint32_t kHoldMs = 420;
constexpr uint32_t kTrailLifeMs = 650;
constexpr float kMaxRecSeconds = 6.f;
constexpr uint32_t kSettingsMagicV1 = 0xC0DE0102;  // before presets existed
constexpr uint32_t kSettingsMagic = 0xC0DE0103;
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

const char* const kModeNames[] = {"KAOS", "PADS", "SAMPLE"};
const char* const kThemeNames[] = {"SEGMENT", "CALC", "GAMEWTCH", "NEON", "BLUEPRNT"};
const char* const kMotionNames[] = {"SMOOTH", "STEPPED"};

enum MenuItem {
  MI_THEME, MI_MOTION, MI_SCALE, MI_KEY, MI_OCT, MI_BPM, MI_FX, MI_TILT, MI_VOL,
  MI_PRESET, MI_DELSMPL, MI_DELLOOP, MI_RESET, MI_LAUNCH, MI_COUNT
};
const char* const kMenuLabels[MI_COUNT] = {"THEME", "MOTION", "SCALE", "KEY", "OCTAVE", "BPM", "FX", "TILT", "VOLUME",
                                           "PRESET", "DEL SMPL", "DEL LOOP", "RESET", "LAUNCHER"};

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
  useDefaultSample();
  rebuildMenu();
}

// ---------------------------------------------------------------- presets
// PARTY: bright, thick and busy as soon as it boots - D major at house tempo, NEON look, SUPRSAW
// with the gate-arp on, HOUSE drum kit, a four-on-the-floor + bass loop already running and a
// little more delay. EMPTY: the original blank slate (C minor pentatonic, 120 BPM, nothing playing).
void App::presetVars(int preset) {
  preset_ = preset == PRESET_EMPTY ? PRESET_EMPTY : PRESET_PARTY;
  bool party = preset_ == PRESET_PARTY;
  m_.theme = party ? Theme::NEON : Theme::SEGMENT;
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
}

void App::pushToEngine(bool seed) {
  e_->setScale(scaleIdx_, key_, octaves_);
  e_->setBpm(bpm_);
  e_->setFxType(gFxType);
  e_->setTiltEnabled(tiltOn_);
  e_->setMasterVolume(gVol / 10.f);
  e_->setSpace(preset_ == PRESET_PARTY ? 0.75f : 0.5f);
  for (int md = 0; md < 3; ++md) e_->setProgram(md, programIdx_[md]);
  e_->setMode((int)m_.mode);
  e_->setArp(gArp);
  e_->setHold(gHold);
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
  if (recording_) return;
  if (k == Key::PWR) { openMenu(m_.overlay != Overlay::MENU); return; }
  if (m_.overlay == Overlay::MENU) {
    if (k == Key::A) m_.menuSel = (m_.menuSel + 1) % m_.menuCount;
    else menuTap(m_.menuSel);
    return;
  }
  int md = (int)m_.mode;
  if (k == Key::A) {
    programIdx_[md] = (programIdx_[md] + 1) % Engine::numPrograms(md);
    applyProgram();
    toast(Engine::programName(md, programIdx_[md]));
    p_->vibrate(18, 160);
  } else {
    md = (md + 1) % (int)Mode::COUNT;
    m_.mode = (Mode)md;
    e_->setMode(md);
    e_->touch(false, m_.tx, 1.f - m_.ty);
    lastPad_ = -1;
    toast(kModeNames[md]);
    p_->vibrate(28, 200);
  }
}

void App::keyHoldStart(Key k) {
  if (m_.overlay == Overlay::MENU || recording_) return;
  if (k == Key::A) {
    fxHeld_ = true;
    e_->touch(false, m_.tx, 1.f - m_.ty);
    toast(Engine::fxName(gFxType));
    p_->vibrate(12, 120);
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
    m_.hasSample = false;
    p_->vibrate(40, 255);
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
  bool edgeDown = down && !touchWasDown_;
  bool edgeUp = !down && touchWasDown_;
  touchWasDown_ = down;
  float tx = px / (float)layout::kW, ty = py / (float)layout::kH;
  tx = tx < 0 ? 0 : (tx > 1 ? 1 : tx);
  ty = ty < 0 ? 0 : (ty > 1 ? 1 : ty);
  m_.touchDown = down;
  if (down) { m_.tx = tx; m_.ty = ty; }

  if (m_.overlay == Overlay::RECORDING) return;
  if (m_.overlay == Overlay::MENU) {
    if (edgeDown) {
      int it = layout::menuItemAt(px, py, m_);
      if (it >= 0) { m_.menuSel = it; menuTap(it); p_->vibrate(8, 100); }
      else openMenu(false);
    }
    return;
  }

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
    touchStartRing_ = layout::ringButtonAt(px, py);
    if (touchStartRing_ >= 0) { ringPress(touchStartRing_); p_->vibrate(10, 140); return; }
  }
  if (touchStartRing_ >= 0) {
    if (edgeUp) touchStartRing_ = -1;
    return;
  }

  if (m_.mode == Mode::PADS) {
    if (down) {
      int pad = layout::padAt(px, py);
      if (pad >= 0 && pad != lastPad_) {
        e_->padHit(pad, 0.95f);
        m_.selectedPad = pad;
        gFillStep = -1;
        p_->vibrate(6, 90);
      }
      lastPad_ = pad;
    } else {
      lastPad_ = -1;
    }
    return;
  }

  // KAOS / SAMPLE: XY pad. Engine Y is "up = more".
  if (down || edgeUp) e_->touch(down, tx, 1.f - ty);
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
  if (!data || samples < sampleRate / 20) { useDefaultSample(); toast("TOO SHORT"); return; }
  e_->setSample(data, samples, sampleRate);
  m_.hasSample = true;
  m_.sampleSeconds = samples / (float)sampleRate;
  setWave(data, samples);
  // make the new sound immediately playable
  if (m_.mode == Mode::PADS) {
    programIdx_[1] = Engine::numPrograms(1) - 1;  // MIC kit
    e_->setProgram(1, programIdx_[1]);
  } else if (m_.mode == Mode::KAOS) {
    m_.mode = Mode::SAMPLE;
    e_->setMode(2);
  }
  static char t[16];
  snprintf(t, sizeof t, "SMPL %.1fS", m_.sampleSeconds);
  toast(t);
  p_->vibrate(30, 200);
}

void App::setBattery(int pct, bool charging) { m_.batteryPct = pct; m_.charging = charging; }
void App::setFps(float fps) { m_.fps = fps; }

// ---------------------------------------------------------------- ring buttons
void App::ringPress(int idx) {
  if (m_.mode == Mode::PADS) {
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
    return;
  }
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
    e_->touch(false, m_.tx, 1.f - m_.ty);
    e_->fx(false, 0, 0);
    fxHeld_ = false;
    m_.fxActive = false;
    m_.overlay = Overlay::MENU;
    armedItem_ = -1;
    rebuildMenu();
  } else if (m_.overlay == Overlay::MENU) {
    m_.overlay = Overlay::NONE;
    armedItem_ = -1;
    saveSettings();
  }
}

void App::menuTap(int row) {
  if (row < 0 || row >= m_.menuCount) return;
  int item = menuItems_[row];
  if (item != armedItem_) armedItem_ = -1;  // moving on cancels a pending confirmation
  switch (item) {
    case MI_THEME: m_.theme = (Theme)(((int)m_.theme + 1) % (int)Theme::COUNT); break;
    case MI_MOTION: m_.motion = (Motion)(((int)m_.motion + 1) % (int)Motion::COUNT); break;
    case MI_SCALE: scaleIdx_ = (scaleIdx_ + 1) % Engine::numScales(); e_->setScale(scaleIdx_, key_, octaves_); break;
    case MI_KEY: key_ = (key_ + 1) % 12; e_->setScale(scaleIdx_, key_, octaves_); break;
    case MI_OCT: octaves_ = octaves_ % 4 + 1; e_->setScale(scaleIdx_, key_, octaves_); break;
    case MI_BPM: bpm_ = (floorf(bpm_ / 5.f) + 1.f) * 5.f; if (bpm_ > 200) bpm_ = 70; e_->setBpm(bpm_); break;
    case MI_FX: gFxType = (gFxType + 1) % Engine::numFx(); e_->setFxType(gFxType); break;
    case MI_TILT: tiltOn_ = !tiltOn_; e_->setTiltEnabled(tiltOn_); break;
    case MI_VOL: gVol = gVol % 10 + 1; e_->setMasterVolume(gVol / 10.f); break;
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
    case MI_RESET:  // everything back to the factory state (PARTY, built-in sample, demo pad pattern)
      e_->setSample(nullptr, 0, 0);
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
    char* v = menuVals_[n];
    bool armed = it == armedItem_;
    switch (it) {
      case MI_THEME: snprintf(v, 12, "%s", kThemeNames[(int)m_.theme]); break;
      case MI_MOTION: snprintf(v, 12, "%s", kMotionNames[(int)m_.motion]); break;
      case MI_SCALE: snprintf(v, 12, "%s", Engine::scaleName(scaleIdx_)); break;
      case MI_KEY: snprintf(v, 12, "%s", Engine::noteName(key_)); break;
      case MI_OCT: snprintf(v, 12, "%d", octaves_); break;
      case MI_BPM: snprintf(v, 12, "%d", (int)bpm_); break;
      case MI_FX: snprintf(v, 12, "%s", Engine::fxName(gFxType)); break;
      case MI_TILT: snprintf(v, 12, "%s", tiltOn_ ? "ON" : "OFF"); break;
      case MI_VOL: snprintf(v, 12, "%d", gVol); break;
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

// ---------------------------------------------------------------- misc
void App::applyProgram() {
  int md = (int)m_.mode;
  e_->setProgram(md, programIdx_[md]);
}

void App::toast(const char* t) {
  m_.toast = t;
  m_.toastMs = nowMs_ ? nowMs_ : 1;
}

void App::saveSettings() {
  Settings s{};
  s.magic = kSettingsMagic;
  s.theme = (uint8_t)m_.theme; s.motion = (uint8_t)m_.motion;
  s.scale = (uint8_t)scaleIdx_; s.key = (uint8_t)key_; s.oct = (uint8_t)octaves_;
  s.fx = (uint8_t)gFxType; s.tilt = tiltOn_; s.vol = (uint8_t)gVol;
  s.bpm = (uint16_t)bpm_;
  for (int i = 0; i < 3; ++i) s.prog[i] = (uint8_t)programIdx_[i];
  s.preset = (uint8_t)preset_;
  s.seedLoop = seedLoop_ ? 1 : 0;
  p_->saveSettings(&s, sizeof s);
}

bool App::loadSettings() {
  alignas(4) uint8_t buf[sizeof(Settings)] = {};
  int n = p_->loadSettings(buf, (int)sizeof buf);
  const SettingsV1& s = *(const SettingsV1*)buf;  // common prefix of V1 and V2
  bool v1 = n == (int)sizeof(SettingsV1) && s.magic == kSettingsMagicV1;
  bool v2 = n == (int)sizeof(Settings) && s.magic == kSettingsMagic;
  if (!v1 && !v2) return false;
  m_.theme = (Theme)(s.theme % (int)Theme::COUNT);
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
    useDefaultSample();
    toast("MIC ERR");
  }

  // pending menu confirmation times out
  if (armedItem_ >= 0 && nowMs - armedMs_ >= kConfirmMs) {
    armedItem_ = -1;
    if (m_.overlay == Overlay::MENU) rebuildMenu();
  }

  // engine meters
  EngineMeters em;
  e_->meters(em);
  m_.level = em.level;
  for (int b = 0; b < 8; ++b) m_.spectrum[b] = em.spectrum[b];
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

  // FILL: note-repeat the held pad on every 16th
  if (m_.mode == Mode::PADS && gFill && touchWasDown_ && lastPad_ >= 0 && touchStartRing_ < 0 && !fxHeld_) {
    if (em.step != gFillStep) {
      if (gFillStep >= 0) e_->padHit(lastPad_, 0.7f);
      gFillStep = em.step;
    }
  } else {
    gFillStep = -1;
  }

  // names / musical state
  int md = (int)m_.mode;
  m_.program = programIdx_[md];
  m_.programName = Engine::programName(md, programIdx_[md]);
  m_.kit = programIdx_[1];
  m_.kitName = Engine::programName(1, programIdx_[1]);
  m_.bpm = bpm_;
  m_.scaleName = Engine::scaleName(scaleIdx_);
  m_.keyName = Engine::noteName(key_);
  m_.arpOn = gArp;
  m_.holdOn = gHold;
  m_.fxName = Engine::fxName(gFxType);
  m_.tiltOn = tiltOn_;

  // ring buttons
  if (m_.mode == Mode::PADS) {
    static const char* const l[4] = {"PLAY", "REC", "CLEAR", "FILL"};
    for (int i = 0; i < 4; ++i) m_.ringLabel[i] = l[i];
    m_.ringActive[0] = gSeqPlay;
    m_.ringActive[1] = gSeqRec;
    m_.ringActive[2] = false;
    m_.ringActive[3] = gFill;
  } else {
    static const char* const l[4] = {"LOOP", "ARP", "HOLD", "CLEAR"};
    for (int i = 0; i < 4; ++i) m_.ringLabel[i] = l[i];
    m_.ringActive[0] = em.loopRec;
    m_.ringActive[1] = gArp;
    m_.ringActive[2] = gHold;
    m_.ringActive[3] = false;
  }

  // trail ages
  for (int i = 0; i < kTrailLen; ++i) {
    if (!gTrailMs[i]) { m_.trailAge[i] = 255; continue; }
    uint32_t age = nowMs - gTrailMs[i];
    m_.trailAge[i] = age >= kTrailLifeMs ? 255 : (uint8_t)(age * 254 / kTrailLifeMs);
  }

  // expire toast
  if (m_.toast && m_.toast[0] && nowMs - m_.toastMs > 900) m_.toast = "";
}

}  // namespace cw
