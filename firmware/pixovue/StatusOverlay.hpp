#pragma once

#include <algorithm>
#include <string>

#include "render.hpp"

namespace pixovue {

struct StatusOverlayState {
  int batteryPercent = -1;
  bool charging = false;
  bool wifiConnected = false;
  int wifiBars = 0;
  std::string time;
  bool showTime = false;
  bool dim = false;

  bool operator==(const StatusOverlayState& other) const {
    return batteryPercent == other.batteryPercent && charging == other.charging &&
           wifiConnected == other.wifiConnected && wifiBars == other.wifiBars && time == other.time &&
           showTime == other.showTime && dim == other.dim;
  }
  bool operator!=(const StatusOverlayState& other) const { return !(*this == other); }
};

struct StatusOverlayRect {
  int x = 0, y = 0, w = 0, h = 0;
};

inline int wifiSignalBars(int rssi) {
  if (rssi >= 0 || rssi < -127) return 0;
  if (rssi >= -60) return 4;
  if (rssi >= -70) return 3;
  if (rssi >= -80) return 2;
  return 1;
}

inline StatusOverlayRect statusOverlayRect(int width, int height) {
  const int w = std::min(370, std::max(0, width));
  const int h = std::min(40, std::max(0, height));
  return {std::max(0, width - w - 12), std::min(8, std::max(0, height - h)), w, h};
}

inline void drawStatusOverlay(Canvas& c, const StatusOverlayState& state, int width, int height) {
  const auto box = statusOverlayRect(width, height);
  if (box.w < 370 || box.h < 32) return;

  const Color foreground = state.dim ? rgb(0x8996a1) : rgb(0xc1ced8);
  const Color muted = state.dim ? rgb(0x52606b) : rgb(0x71818e);
  const Color accent = state.dim ? rgb(0x8e9a88) : rgb(0xd0bd83);
  const int baseline = box.y + 29;
  if (state.showTime) {
    const auto time = state.time.empty() ? std::string("--:--") : state.time;
    c.text(box.x + 10, baseline, 20, time, foreground);
  }

  const int batteryX = box.x + 150;
  const int batteryY = box.y + 11;
  // Draw only the battery outline. Leaving its interior untouched keeps the
  // overlay transparent over every scene and avoids a faint rectangular patch.
  c.rect(batteryX, batteryY, 27, 2, muted);
  c.rect(batteryX, batteryY + 15, 27, 2, muted);
  c.rect(batteryX, batteryY + 2, 2, 13, muted);
  c.rect(batteryX + 25, batteryY + 2, 2, 13, muted);
  c.rect(batteryX + 27, batteryY + 5, 3, 7, muted);
  if (state.batteryPercent >= 0) {
    const int percent = std::clamp(state.batteryPercent, 0, 100);
    if (percent > 0) c.rect(batteryX + 3, batteryY + 3, std::max(1, 21 * percent / 100), 11, accent);
  }
  if (state.charging) {
    // A subdued foreground remains legible over the accent fill and the scene
    // visible through the unfilled part of the battery.
    const Color bolt = foreground;
    c.line({batteryX + 15, batteryY + 2}, {batteryX + 11, batteryY + 9}, bolt, 2);
    c.line({batteryX + 11, batteryY + 9}, {batteryX + 16, batteryY + 9}, bolt, 2);
    c.line({batteryX + 16, batteryY + 9}, {batteryX + 12, batteryY + 14}, bolt, 2);
  }
  const std::string percentage = state.batteryPercent < 0 ? "--%" : std::to_string(std::clamp(state.batteryPercent, 0, 100)) + "%";
  c.text(batteryX + 38, baseline, 18, percentage, foreground);

  const int wifiX = box.x + 285;
  if (state.wifiConnected) {
    const int bars = std::clamp(state.wifiBars, 0, 4);
    for (int i = 0; i < 4; ++i) {
      const int barHeight = 5 + i * 3;
      const int x = wifiX + i * 7;
      const int y = box.y + 28 - barHeight;
      c.rect(x, y, 5, barHeight, i < bars ? accent : muted);
    }
  } else {
    c.line({wifiX, box.y + 13}, {wifiX + 20, box.y + 29}, foreground, 2);
    c.line({wifiX + 20, box.y + 13}, {wifiX, box.y + 29}, foreground, 2);
  }
  c.text(wifiX + 34, baseline, 17, "WiFi", state.wifiConnected ? foreground : muted);
}

}  // namespace pixovue
