#pragma once

#include <algorithm>
#include <string>
#include <string_view>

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
  bool cellularSignalVisible = false;
  int cellularSignalBars = -1;
  std::string cellularCarrier;
  bool settingsHeader = false;

  bool operator==(const StatusOverlayState& other) const {
    return batteryPercent == other.batteryPercent && charging == other.charging &&
           wifiConnected == other.wifiConnected && wifiBars == other.wifiBars && time == other.time &&
           showTime == other.showTime && dim == other.dim && home == other.home && detail == other.detail && settingsHeader == other.settingsHeader &&
           lte == other.lte && limited == other.limited && cappedOffline == other.cappedOffline &&
           dataWarning == other.dataWarning && cellularSignalVisible == other.cellularSignalVisible &&
           (!cellularSignalVisible || (cellularSignalBars == other.cellularSignalBars &&
                                      cellularCarrier == other.cellularCarrier));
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

inline int cellularSignalBarsForCsq(int csq) {
  if (csq < 0 || csq > 31) return -1;
  // CSQ is reported in 2 dB steps starting at -113 dBm.
  if (csq >= 22) return 4;
  if (csq >= 17) return 3;
  if (csq >= 12) return 2;
  return csq >= 7 ? 1 : 0;
}

inline StatusOverlayRect statusOverlayRect(int width, int height, bool home = false, bool settingsHeader = false) {
  if (width == 800 && height == 1280 && settingsHeader) return {470, 24, 294, 64};
  if (width == 800 && height == 1280) return {394, 1216, 370, 52};
  if (home && width >= 394 && height >= 96) return {width - 394, 40, 330, 56};
  const int w = std::min(370, std::max(0, width));
  const int h = std::min(40, std::max(0, height));
  return {std::max(0, width - w - 12), std::min(8, std::max(0, height - h)), w, h};
}

inline void drawStatusBolt(Canvas& c, int x, int y, Color color) {
  c.line({x + 15, y + 2}, {x + 11, y + 9}, color, 2);
  c.line({x + 11, y + 9}, {x + 16, y + 9}, color, 2);
  c.line({x + 16, y + 9}, {x + 12, y + 14}, color, 2);
}

inline void drawCellularStatus(Canvas& c, const StatusOverlayState& state, int x, int width,
                               int baseline, Color foreground, Color muted, Color caution) {
  const char* alert = state.cappedOffline ? "受信停止" :
                      state.lte && state.limited ? "LTE 制限" :
                      state.lte && state.dataWarning ? "LTE 警告" : nullptr;
  if (!state.cellularSignalVisible) {
    if (alert || state.lte) c.text(x, baseline, 13, alert ? alert : "LTE", alert ? caution : foreground);
    return;
  }

  const bool showRoute = state.lte && !state.cellularCarrier.empty() && state.cellularCarrier != "LTE";
  const int signalBaseline = baseline - (alert || showRoute ? 9 : 0);
  if (state.cellularSignalBars < 0) {
    c.rect(x + 3, signalBaseline - 8, 12, 2, muted);
  } else {
    const int bottom = signalBaseline - 3;
    for (int i = 0; i < 4; ++i) {
      const int h = 4 + i * 3;
      c.rect(x + i * 5, bottom - h, 3, h, i < state.cellularSignalBars ? foreground : muted);
    }
  }
  std::string_view label = state.cellularCarrier;
  if (label.empty()) label = "LTE";
  const auto carrier = uitext::fitText(label, width - 22, 14, 12, 0);
  c.text(x + 22, signalBaseline, carrier.size, carrier.value, foreground);
  if (alert) c.text(x, baseline + 8, 13, alert, caution);
  else if (showRoute) c.text(x, baseline + 8, 12, "LTE", foreground);
}

inline void drawStatusOverlay(Canvas& c, const StatusOverlayState& state, int width, int height) {
  if (state.dim && !state.showTime) return;
  const auto box = statusOverlayRect(width, height, state.home, state.settingsHeader);
  if (box.h < 32) return;
  const bool showCellular = state.cellularSignalVisible || state.lte || state.cappedOffline;
  if (state.settingsHeader && width == 800 && height == 1280) {
    const auto fg = rgb(0xd6e1ec), muted = rgb(0x8095a7);
    if (state.showTime) c.text(478, 65, 22, state.time.empty() ? "--:--" : state.time, fg);
    if (showCellular) {
      if (state.wifiConnected) c.text(546, 62, 12, "Wi-Fi", fg);
      drawCellularStatus(c, state, 580, 106, 62, fg, muted, rgb(0xf0cb91));
    } else {
      c.text(614, 65, 19, state.wifiConnected ? "Wi-Fi" : "未接続", fg, false, true);
    }
    c.text(764, 65, 21, std::string(state.charging ? "+ " : "") +
        (state.batteryPercent < 0 ? "--" : std::to_string(std::clamp(state.batteryPercent, 0, 100))) + "%", fg, true);
    return;
  }
  if ((state.home || state.detail) && box.w >= 330) {
    const bool large = state.home && box.h >= 52;
    const auto fg = rgb(0xf3f5f6), muted = rgb(0x8095a7);
    const int end = box.x + box.w;
    const int cy = box.y + box.h / 2;
    const int baseline = std::min(cy + (large ? 12 : 8), box.y + box.h - 8);
    const int timeX = showCellular ? box.x + (large ? 12 : 34) : end - (large ? 318 : 234);
    if (state.showTime)
      c.text(timeX, baseline, large ? 34 : 23, state.time.empty() ? "--:--" : state.time, fg);
    const int wx = showCellular ? box.x + 117 : end - (large ? 177 : 145);
    if (state.wifiConnected) {
      const int dotY = cy + (showCellular ? 7 : 9);
      c.circle({wx, dotY}, 3, fg);
      for (int i = 1; i <= 3; ++i) {
        const int r = i * (showCellular ? 5 : 7);
        const Color color = state.wifiBars > i ? fg : muted;
        Point prev{wx - r, dotY - r / 2};
        for (int j = -7; j <= 8; ++j) {
          const Point next{wx + j * r / 8, dotY - r + j * j * r / 128};
          c.line(prev, next, color, 2);
          prev = next;
        }
      }
    } else {
      c.line({wx - 9, cy - 9}, {wx + 9, cy + 9}, fg, 3);
      c.line({wx - 9, cy + 9}, {wx + 9, cy - 9}, fg, 3);
    }
    const int bx = end - (showCellular ? 108 : large ? 125 : 106);
    const int batteryWidth = showCellular ? 27 : 36;
    const int batteryY = cy - (showCellular ? 9 : 10);
    const int batteryHeight = showCellular ? 17 : 20;
    if (showCellular) {
      const int cellX = box.x + 141;
      drawCellularStatus(c, state, cellX, bx - cellX - 6, baseline, fg, muted, rgb(0xf0cb91));
    }
    c.rect(bx, batteryY, batteryWidth, 2, fg);
    c.rect(bx, batteryY + batteryHeight - 2, batteryWidth, 2, fg);
    c.rect(bx, batteryY + 2, 2, batteryHeight - 4, fg);
    c.rect(bx + batteryWidth - 2, batteryY + 2, 2, batteryHeight - 4, fg);
    c.rect(bx + batteryWidth + (showCellular ? 0 : 1), cy - 4, 3, showCellular ? 7 : 8, fg);
    const int percent = std::clamp(state.batteryPercent, 0, 100);
    const int inset = showCellular ? 3 : 4;
    if (percent > 0)
      c.rect(bx + inset, cy - 6, std::max(1, (batteryWidth - 2 * inset) * percent / 100),
             showCellular ? 11 : 12, state.charging ? rgb(0x89dfae) : fg);
    if (state.charging) {
      if (showCellular) drawStatusBolt(c, bx, batteryY, muted);
      else c.text(bx - 18, cy + 7, 19, "+", fg);
    }
    c.text(end, baseline, large ? (showCellular ? 26 : 28) : 21,
           state.batteryPercent < 0 ? "--%" : std::to_string(percent) + "%", fg, true);
    return;
  }
  if (box.w < 370) return;

  const Color foreground = state.dim ? rgb(0x8996a1) : rgb(0xc1ced8);
  const Color muted = state.dim ? rgb(0x52606b) : rgb(0x71818e);
  const Color accent = state.dim ? rgb(0x8e9a88) : rgb(0xd0bd83);
  const int baseline = box.y + std::min(29, box.h - 8);
  if (state.showTime) {
    const auto time = state.time.empty() ? std::string("--:--") : state.time;
    c.text(box.x + 10, baseline, 20, time, foreground);
  }

  const int batteryX = box.x + (showCellular ? 93 : 150);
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
    drawStatusBolt(c, batteryX, batteryY, foreground);
  }
  const std::string percentage = state.batteryPercent < 0 ? "--%" : std::to_string(std::clamp(state.batteryPercent, 0, 100)) + "%";
  c.text(batteryX + 38, baseline, 18, percentage, foreground);

  const int wifiX = box.x + (showCellular ? 187 : 285);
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
  if (showCellular) drawCellularStatus(c, state, box.x + 265, 91, baseline, foreground, muted, accent);
}

}  // namespace pixovue
