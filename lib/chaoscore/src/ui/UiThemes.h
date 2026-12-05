// ChaosWatch UI - one full-frame renderer per theme (internal).
#pragma once
#include "ui/UiCore.h"
#include "ui/UiPicto.h"

namespace cw {
namespace ui {
// PIANO / GUITAR / GRID faces (PlayViews.cpp): one layout, five colour sets.
struct PlayPal {
  Col bg, panel, line, dim, ink, hot, keyW, keyB;
  Col trk[5];  // DRUMS BASS CHORD MELODY SAMPLE  (also major / minor / dom7 / ...)
  bool inkOnTrack;  // true: text on a lit track colour is the bg colour
};
void renderPlay(const Frame& f, const PlayPal& p);
inline bool isPlayMode(Mode m) { return (int)m >= (int)Mode::PIANO; }
void renderSegment(const Frame& f);    // ThemeSegment.cpp
void renderCalc(const Frame& f);       // ThemeCalc.cpp
void renderGameWatch(const Frame& f);  // ThemeGameWatch.cpp
void renderNeon(const Frame& f);       // ThemeNeon.cpp
void renderBlueprint(const Frame& f);  // ThemeBlueprint.cpp
}  // namespace ui
}  // namespace cw
