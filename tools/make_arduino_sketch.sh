#!/usr/bin/env bash
# Assemble an Arduino IDE / arduino-cli sketch from this repo.
#
#   tools/make_arduino_sketch.sh [OUT_DIR] [ARDUINO_LIBRARIES_DIR]
#
# Creates OUT_DIR/ChaosWatch/ (default: build/arduino/ChaosWatch) containing ChaosWatch.ino +
# a copy of src/ (the IDE compiles a sketch's src/ folder recursively), and links lib/chaoscore
# into the Arduino libraries folder (default: ~/Arduino/libraries) so that <chaoscore.h> and
# "app/App.h" etc. resolve.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$ROOT/build/arduino}"
LIBS="${2:-$HOME/Arduino/libraries}"
SKETCH="$OUT/ChaosWatch"

rm -rf "$SKETCH"
mkdir -p "$SKETCH" "$LIBS"
cp -R "$ROOT/src" "$SKETCH/src"
cat > "$SKETCH/ChaosWatch.ino" <<'INO'
// ChaosWatch CW-01 - Arduino IDE entry. setup() and loop() live in src/main.cpp.
// These includes make the IDE discover the libraries before src/ is compiled.
#include <M5Unified.h>
#include <Preferences.h>
#include <chaoscore.h>
INO

if [ -e "$LIBS/chaoscore" ] && [ ! -L "$LIBS/chaoscore" ]; then
  echo "NOTE: $LIBS/chaoscore exists and is not a symlink; leaving it alone (update it manually)."
else
  ln -sfn "$ROOT/lib/chaoscore" "$LIBS/chaoscore" 2>/dev/null || cp -R "$ROOT/lib/chaoscore" "$LIBS/chaoscore"
fi
echo "Sketch: $SKETCH/ChaosWatch.ino"
echo "Library: $LIBS/chaoscore"
