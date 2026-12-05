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
constexpr int kBlock = 256;         // samples per render() call on device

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
  void loopCmd(int cmd);                  // 0 toggle rec/overdub, 1 toggle play, 2 clear
  void setSample(const int16_t* data, int samples, int sampleRate);  // nullptr = none
  void setMasterVolume(float v);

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
