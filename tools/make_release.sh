#!/bin/sh
# ランチャー用の配布物を作る（ControlDeck の目録が読む形）:
#   release/chaoswatch-launcher.bin         StopWatch（env m5stack-stopwatch-launcher）
#   release/chaoswatch-cores3-launcher.bin  CoreS3（env m5stack-cores3-launcher）
#   release/manifest.json  上の段は StopWatch 用（古い ControlDeck はここだけ読む）・boards に機種ごとの file・sha256・size
# 使い方: tools/make_release.sh 0.4.0（タグ以外の CI は 0.0.0-<sha>）  （PIO で pio の場所を変えられる）
set -e
cd "$(dirname "$0")/.."
VER="${1:?版を x.y.z で渡す}"
PIO="${PIO:-pio}"
PLATFORMIO_BUILD_FLAGS="-DCW_VERSION=\\\"${VER}\\\"" "$PIO" run -e m5stack-stopwatch-launcher -e m5stack-cores3-launcher
mkdir -p release
SW=chaoswatch-launcher.bin
S3=chaoswatch-cores3-launcher.bin
cp .pio/build/m5stack-stopwatch-launcher/firmware.bin "release/$SW"
cp .pio/build/m5stack-cores3-launcher/firmware.bin "release/$S3"
SW_SIZE=$(stat -c %s "release/$SW"); SW_SHA=$(sha256sum "release/$SW" | cut -d' ' -f1)
S3_SIZE=$(stat -c %s "release/$S3"); S3_SHA=$(sha256sum "release/$S3" | cut -d' ' -f1)
printf '{"id":"chaoswatch","version":"%s","size":%s,"sha256":"%s","file":"%s","boards":{"stopwatch":{"file":"%s","size":%s,"sha256":"%s"},"cores3":{"file":"%s","size":%s,"sha256":"%s"}}}\n' \
  "$VER" "$SW_SIZE" "$SW_SHA" "$SW" "$SW" "$SW_SIZE" "$SW_SHA" "$S3" "$S3_SIZE" "$S3_SHA" > release/manifest.json
cat release/manifest.json
# StopWatch のアプリ面は 4MB（余裕を見て 3MB まで）。ControlDeck が受け付けるのは 4MiB まで
test "$SW_SIZE" -le 3145728 || { echo "StopWatch 用が 3MB を超えました"; exit 1; }
test "$S3_SIZE" -le 4194304 || { echo "CoreS3 用が 4MiB（ControlDeck の上限）を超えました"; exit 1; }
# shim の目印（無いとランチャーへ戻れない。CoreS3 のランチャーは起動の前に警告する）
for f in "$SW" "$S3"; do grep -qa "CDLAUNCHER-SHIM:1" "release/$f" || { echo "$f に shim の目印がありません"; exit 1; }; done
