// ChaosWatch - services the App needs from the hardware layer.
// Implemented by src/hal (device) and host/ (simulator).
#pragma once
#include <stdint.h>

namespace cw {

class Platform {
 public:
  virtual ~Platform() {}
  // Mic sampling. The StopWatch codec is half-duplex: the HAL must stop the
  // speaker, start the mic, and when finished restart the speaker and call
  // App::onSampleRecorded(). Max length is given in seconds.
  virtual void beginMicRecording(float maxSeconds) = 0;
  virtual void endMicRecording() = 0;  // stop early (key released)
  // Haptics: short buzz. strength 0..255.
  virtual void vibrate(int ms, uint8_t strength) = 0;
  // Persist small settings blob (theme etc). Optional.
  virtual void saveSettings(const void* data, int len) { (void)data; (void)len; }
  virtual int loadSettings(void* data, int maxLen) { (void)data; (void)maxLen; return 0; }
  // Larger named blobs (GRID clips, own NVS key). Optional; the default keeps nothing.
  virtual void saveBlob(const char* key, const void* data, int len) { (void)key; (void)data; (void)len; }
  virtual int loadBlob(const char* key, void* data, int maxLen) { (void)key; (void)data; (void)maxLen; return 0; }
  // ControlDeck launcher: true only when this firmware was started from the launcher.
  virtual bool canReturnToLauncher() const { return false; }
  virtual void returnToLauncher() {}  // does not return when canReturnToLauncher()
};

}  // namespace cw
