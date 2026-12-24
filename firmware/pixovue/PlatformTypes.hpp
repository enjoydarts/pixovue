#pragma once

#include <stdint.h>

namespace miruba {
struct TouchSample {
  int x = -1, y = -1;
  int rawX = -1, rawY = -1;
  int x2 = -1, y2 = -1;
  unsigned count = 0;
  bool pressed = false, released = false;
};

struct BatteryState {
  int percent = -1;
  bool charging = false;
  int millivolts = 0;
  int usbMillivolts = 0;
  bool externalPower = false;
};

struct KeyboardStatus {
  bool ready = false;
  int mode = -1, ledMode = -1, pending = -1;
};

struct KeyEvent {
  uint8_t key = 0;
  uint32_t modifier = 0;
};
}  // namespace miruba
