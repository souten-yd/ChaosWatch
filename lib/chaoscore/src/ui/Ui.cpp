// ChaosWatch UI - entry point. Builds the per-frame context (which applies
// the SMOOTH / STEPPED motion rules) and hands over to the selected theme.
//
// Determinism: the picture is a pure function of the UiModel. The only
// statics in the UI are a sine lookup table (UiCore.cpp).
#include "ui/Ui.h"
#include "ui/UiThemes.h"

namespace cw {

void renderUi(Gfx& g, const UiModel& m) {
  ui::Frame f(g, m);
  if (m.overlay == Overlay::HELP) { ui::renderHelp(f); return; }
  switch (m.theme) {
    case Theme::CALC: ui::renderCalc(f); break;
    case Theme::GAMEWATCH: ui::renderGameWatch(f); break;
    case Theme::NEON: ui::renderNeon(f); break;
    case Theme::BLUEPRINT: ui::renderBlueprint(f); break;
    case Theme::VAPOR: ui::renderVapor(f); break;
    case Theme::TERMINAL: ui::renderTerminal(f); break;
    case Theme::PAPER: ui::renderPaper(f); break;
    case Theme::AURORA: ui::renderAurora(f); break;
    case Theme::CANDY: ui::renderCandy(f); break;
    case Theme::SEGMENT:
    default: ui::renderSegment(f); break;
  }
}

}  // namespace cw
