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
  bool home = false;
  bool detail = false;
  bool lte = false;
  bool limited = false;
  bool cappedOffline = false;
  bool dataWarning = false;
  bool settingsHeader = false;

  bool operator==(const StatusOverlayState& other) const {
    return batteryPercent == other.batteryPercent && charging == other.charging &&
           wifiConnected == other.wifiConnected && wifiBars == other.wifiBars && time == other.time &&
           showTime == other.showTime && dim == other.dim && home == other.home && detail == other.detail && settingsHeader == other.settingsHeader &&
           lte == other.lte && limited == other.limited && cappedOffline == other.cappedOffline &&
           dataWarning == other.dataWarning;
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

inline StatusOverlayRect statusOverlayRect(int width, int height, bool home = false, bool settingsHeader = false) {
  if (width == 800 && height == 1280 && settingsHeader) return {470, 24, 294, 64};
  if (width == 800 && height == 1280) return {394, 1216, 370, 52};
  if (home && width >= 394 && height >= 96) return {width - 394, 40, 330, 56};
  const int w = std::min(370, std::max(0, width));
  const int h = std::min(40, std::max(0, height));
  return {std::max(0, width - w - 12), std::min(8, std::max(0, height - h)), w, h};
}

inline void drawStatusOverlay(Canvas& c, const StatusOverlayState& state, int width, int height) {
  if (state.dim && !state.showTime) return;
  const auto box = statusOverlayRect(width, height, state.home, state.settingsHeader);
  const char* cellular = state.cappedOffline ? "受信停止" :
                         state.lte ? (state.limited ? "LTE 制限" : state.dataWarning ? "LTE 警告" : "LTE") : nullptr;
  const bool warn = state.cappedOffline || (state.lte && (state.limited || state.dataWarning));
  if (state.settingsHeader && width < height) {
    const auto fg = rgb(0xd6e1ec);
    if (state.showTime) c.text(478,65,22,state.time.empty()?"--:--":state.time,fg);
    c.text(614,65,19,cellular?cellular:state.wifiConnected?"Wi-Fi":"未接続",
           warn ? rgb(0xf0cb91) : fg,false,true);
    c.text(764,65,21,std::string(state.charging?"+ ":"")+
        (state.batteryPercent<0?"--":std::to_string(std::clamp(state.batteryPercent,0,100)))+"%",fg,true);
    return;
  }
  if ((state.home || state.detail) && box.w >= 330) {
    const bool large = state.home;
    const auto fg = rgb(0xf3f5f6), muted = rgb(0x8095a7);
    const int end = box.x + box.w;
    const int cy = box.y + box.h / 2;
    const int baseline = cy + (large ? 12 : 8);
    if (state.showTime)
      c.text(end - (large ? 318 : 234), baseline, large ? 34 : 23,
             state.time.empty() ? "--:--" : state.time, fg);
    const int wx = end - (large ? 177 : 145);
    if (cellular) {
      c.text(wx - 3, baseline, large ? 16 : 10, cellular, warn ? rgb(0xf0cb91) : fg, false, true);
    } else if (state.wifiConnected) {
      c.circle({wx, cy + 9}, 3, fg);
      for (int i = 1; i <= 3; ++i) {
        const int r = i * 7;
        const Color color = state.wifiBars > i ? fg : muted;
        Point prev{wx - r, cy + 9 - r / 2};
        for (int j = -7; j <= 8; ++j) {
          const Point next{wx + j * r / 8, cy + 9 - r + j * j * r / 128};
          c.line(prev, next, color, 2);
          prev = next;
        }
      }
    } else {
      c.line({wx - 9, cy - 9}, {wx + 9, cy + 9}, fg, 3);
      c.line({wx - 9, cy + 9}, {wx + 9, cy - 9}, fg, 3);
    }
    const int bx = end - (large ? 125 : 106);
    c.rect(bx, cy - 10, 36, 2, fg);
    c.rect(bx, cy + 8, 36, 2, fg);
    c.rect(bx, cy - 8, 2, 16, fg);
    c.rect(bx + 34, cy - 8, 2, 16, fg);
    c.rect(bx + 37, cy - 4, 3, 8, fg);
    const int percent = std::clamp(state.batteryPercent, 0, 100);
    if (percent > 0) c.rect(bx + 4, cy - 6, std::max(1, 28 * percent / 100), 12,
                            state.charging ? rgb(0x89dfae) : fg);
    if (state.charging) c.text(bx - 18, cy + 7, 19, "+", fg);
    c.text(end, baseline, large ? 28 : 21,
           state.batteryPercent < 0 ? "--%" : std::to_string(percent) + "%", fg, true);
    return;
  }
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
  if (cellular) {
    c.text(wifiX, baseline, 16, cellular, warn ? accent : foreground);
    return;
  }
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
