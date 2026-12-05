// Latency of a note from the engine's point of view (host).
//   latency
// For each voice: post the command, render, and report how many samples (ms) after the START of the
// block that applied the command the first audible sample (> -40 dB) appears. On the device a command
// additionally waits for the next block start (0 .. kBlock samples), then the block sits in the
// speaker queue (2 blocks) and the I2S DMA ring - see the table printed at the end.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "engine/Engine.h"
using namespace cw;

static int onset(Engine& e, void (*cmd)(Engine&)) {
  int16_t b[kBlock];
  for (int i = 0; i < 400; ++i) e.render(b, kBlock);  // settle / silence
  cmd(e);
  int first = -1;
  for (int blk = 0; blk < 8 && first < 0; ++blk) {
    e.render(b, kBlock);
    for (int i = 0; i < kBlock; ++i) if (abs((int)b[i]) > 330) { first = blk * kBlock + i; break; }
  }
  return first;
}

int main() {
  struct Case { const char* name; void (*cmd)(Engine&); };
  static const Case cases[] = {
    {"E.PIANO C4 v0.8", [](Engine& e) { e.keyOn(60, 0.8f, 0); }},
    {"GRAND   C4 v0.8", [](Engine& e) { e.keyOn(60, 0.8f, 1); }},
    {"ORGAN   C4 v0.8", [](Engine& e) { e.keyOn(60, 0.8f, 2); }},
    {"E.PIANO C2 v0.8", [](Engine& e) { e.keyOn(36, 0.8f, 0); }},
    {"GUITAR  string 3", [](Engine& e) { e.gtrPluck(3, 55, 0.8f, 0, 0); }},
  };
  printf("kBlock = %d samples = %.2f ms\n", (int)kBlock, 1000.0 * kBlock / kSampleRate);
  for (const Case& c : cases) {
    Engine e;
    e.init();
    int n = onset(e, c.cmd);
    printf("  %-18s first audible sample %4d samples after the block start = %.2f ms\n", c.name, n, n * 1000.0 / kSampleRate);
  }
  return 0;
}
