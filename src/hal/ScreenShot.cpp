#include "ScreenShot.h"
#include <Arduino.h>
#include <M5Unified.h>
#include <string.h>

namespace cwhal {

static void writeAll(const char* p, size_t n) {
  size_t off = 0;
  uint32_t stall = millis();
  while (off < n) {
    size_t k = Serial.write((const uint8_t*)p + off, n - off);
    if (k) { off += k; stall = millis(); }
    else { delay(1); if (millis() - stall > 3000) return; }  // the host went away
  }
}

static void dump() {
  int w = (int)M5.Display.width(), h = (int)M5.Display.height();
  uint16_t* row = (uint16_t*)heap_caps_malloc((size_t)w * 2, MALLOC_CAP_8BIT);
  char* line = (char*)heap_caps_malloc((size_t)w * 4 + 2, MALLOC_CAP_8BIT);
  if (!row || !line) {
    Serial.println("SHOT 0 0");
    Serial.println("END");
    free(row); free(line);
    return;
  }
  char head[40];
  int hl = snprintf(head, sizeof head, "SHOT %d %d\n", w, h);
  writeAll(head, (size_t)hl);
  static const char hex[] = "0123456789abcdef";
  for (int y = 0; y < h; ++y) {
    M5.Display.readRect(0, y, w, 1, row);  // uint16_t overload = swap565: the bytes in memory are the big-endian RGB565 value
    const uint8_t* b = (const uint8_t*)row;
    for (int x = 0; x < w; ++x) {
      line[x * 4 + 0] = hex[b[x * 2] >> 4];
      line[x * 4 + 1] = hex[b[x * 2] & 15];
      line[x * 4 + 2] = hex[b[x * 2 + 1] >> 4];
      line[x * 4 + 3] = hex[b[x * 2 + 1] & 15];
    }
    line[w * 4] = '\n';
    writeAll(line, (size_t)w * 4 + 1);
  }
  writeAll("END\n", 4);
  free(row);
  free(line);
}

void serviceShot() {
  static char buf[16];
  static int n = 0;
  while (Serial.available()) {
    int c = Serial.read();
    if (c == '\n' || c == '\r') {
      buf[n] = 0;
      if (n && !strcmp(buf, "shot")) dump();
      n = 0;
    } else if (n < (int)sizeof buf - 1) {
      buf[n++] = (char)c;
    }
  }
}

}  // namespace cwhal
