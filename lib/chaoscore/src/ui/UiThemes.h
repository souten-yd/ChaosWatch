// ChaosWatch UI - one full-frame renderer per theme (internal).
#pragma once
#include "ui/UiCore.h"
#include "ui/UiPicto.h"

namespace cw {
namespace ui {
void renderSegment(const Frame& f);    // ThemeSegment.cpp
void renderCalc(const Frame& f);       // ThemeCalc.cpp
void renderGameWatch(const Frame& f);  // ThemeGameWatch.cpp
void renderNeon(const Frame& f);       // ThemeNeon.cpp
void renderBlueprint(const Frame& f);  // ThemeBlueprint.cpp
}  // namespace ui
}  // namespace cw
