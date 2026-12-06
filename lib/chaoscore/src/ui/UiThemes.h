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
void renderPlayLive(const Frame& f, const PlayPal& p);  // PlayLive.cpp: STEP / HARP / KALIMBA and their effects (called by renderPlay)
inline bool isPlayMode(Mode m) { return (int)m >= (int)Mode::PIANO; }
void renderHelp(const Frame& f);       // HelpView.cpp (HELP overlay, all themes)
void renderSegment(const Frame& f);    // ThemeSegment.cpp
void renderCalc(const Frame& f);       // ThemeCalc.cpp
void renderGameWatch(const Frame& f);  // ThemeGameWatch.cpp
void renderNeon(const Frame& f);       // ThemeNeon.cpp
void renderBlueprint(const Frame& f);  // ThemeBlueprint.cpp
void renderVapor(const Frame& f);      // ThemeStyled.cpp (five themes on one skeleton)
void renderTerminal(const Frame& f);
void renderPaper(const Frame& f);
void renderAurora(const Frame& f);
void renderCandy(const Frame& f);
void styledHelpColors(Theme t, Col& bg, Col& panel, Col& line, Col& dim, Col& ink, Col& accent, Col& hot);
}  // namespace ui
}  // namespace cw
