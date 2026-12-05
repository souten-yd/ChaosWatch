// ChaosWatch - umbrella header (added by the HAL owner).
//
// Arduino IDE / arduino-cli only discover a library through a header that sits
// directly in the library's src/ folder; "app/App.h" alone would not be found.
// The firmware includes this first, after which the sub-folder includes resolve.
#pragma once
#include "gfx/Gfx.h"
#include "engine/Engine.h"
#include "app/UiModel.h"
#include "app/Platform.h"
#include "app/App.h"
#include "ui/Ui.h"
