// ChaosWatch - screen dump over the serial port (for checking the real display without a camera).
//
// Send the line "shot" -> the device answers
//   SHOT <w> <h>
//   <h lines, each w*4 hex digits: the pixels of one LCD row as RGB565, big-endian hex, left to right>
//   END
// tools/serial_shot.py turns that into a PNG. serviceShot() is called from loop() (the drawing task) after the frame, so nothing
// draws while the rows are read back (M5.Display.readRect). Works on the StopWatch (panel framebuffer) and the CoreS3 (SPI read).
#pragma once

namespace cwhal {
void serviceShot();
}
