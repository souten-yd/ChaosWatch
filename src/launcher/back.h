// ランチャーへ戻る（音を止めてから）。設計 7.3 章: 戻る前に M5.Speaker.stop()。
// 電源キーのリセットでも戻れるので、現状は呼び出し元は無い（将来の「ランチャーへ」項目用）。
#pragma once
#include <M5Unified.h>
#include "launcher_shim.h"

namespace cwlauncher {
[[noreturn]] inline void backToLauncher() {
  M5.Speaker.stop();
  launcher::back();
}
}  // namespace cwlauncher
