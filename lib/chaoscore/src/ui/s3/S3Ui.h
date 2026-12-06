// ChaosWatch - M5Stack CoreS3 native UI (320x240): renderer entry point. See S3Layout.h for the screen map.
//
// Look: "keycaps" - every control is a chunky cap sitting on its own darker side wall; a press pushes the cap down onto the
// wall, a release lets it spring 1 px past its rest position. Each mode has its own colour (KAOS pink, PADS orange, SAMPLE
// lime, PIANO cyan, GUITAR yellow, GRID violet). The FACE in the top-left corner (the HOME button) watches the finger, blinks,
// opens its mouth with the output level and nods on the beat. Two skins: NIGHT (dark) and DAY (cream paper, ink outlines).
//
// Drawing cost: everything is flat fills through cw::Gfx; what moves per frame is small (cursor, spectrum bars, step lamp,
// the face, the caps being pressed), so the retained-mode TileGfx only redraws / sends those rectangles.
// Deterministic: the picture is a pure function of the UiModel.
#pragma once
#include "app/UiModel.h"
#include "gfx/Gfx.h"

namespace cw {
namespace s3 {

// Draw one complete 320x240 frame.
void render(Gfx& g, const UiModel& m);

}  // namespace s3
}  // namespace cw
