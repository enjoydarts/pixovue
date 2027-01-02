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

inline StatusOverlayRect statusOverlayRect(int width, int height, bool = false, bool = false) {
  if (width <= 0 || height <= 6) return {};
  const bool portrait = height > width;
  const int x = std::max(0, width - 300);
  const int y = portrait ? 6 : 5;
  const int h = std::min(portrait ? 38 : 35, height - y);
  return {x, y, std::max(0, width - x), h};
}

inline void drawStatusBolt(Canvas& c, int x, int y, Color color) {
  c.line({x + 15, y + 2}, {x + 11, y + 9}, color, 2);
  c.line({x + 11, y + 9}, {x + 16, y + 9}, color, 2);
  c.line({x + 16, y + 9}, {x + 12, y + 14}, color, 2);
}

inline const char* cellularAlert(const StatusOverlayState& state) {
  return state.cappedOffline ? "受信停止" :
         state.lte && state.limited ? "LTE 制限" :
         state.lte && state.dataWarning ? "LTE 警告" : nullptr;
}

inline void drawWifiFan(Canvas& c, bool connected, int bars, int x, int y, Color foreground, Color muted) {
  const int cx = x + 12, cy = y + 26;
  if (!connected) bars = 0;
  c.circle({cx, cy}, 2, bars > 0 ? foreground : muted);
  for (int i = 1; i <= 3; ++i) {
    const int r = i * 5;
    const Color color = bars > i ? foreground : muted;
    Point previous{cx - r, cy - r / 2};
    for (int j = -7; j <= 8; ++j) {
      const Point next{cx + j * r / 8, cy - r + j * j * r / 128};
      c.line(previous, next, color, 2);
      previous = next;
    }
  }
  if (!connected) c.line({cx - 11, cy - 17}, {cx + 10, cy + 2}, foreground, 2);
}

inline void drawCellularStatusRow(Canvas& c, const StatusOverlayState& state, int x, int right,
                                  int top, Color foreground, Color muted, Color caution) {
  const auto* alert = cellularAlert(state);
  const int baseline = top + 26;
  int labelX = x;
  std::string_view carrier;
  if (state.cellularSignalVisible) {
    if (state.cellularSignalBars < 0) {
      c.rect(x + 2, top + 15, 12, 2, muted);
    } else {
      const int bottom = top + 29;
      for (int i = 0; i < 4; ++i) {
        const int h = 4 + i * 3;
        c.rect(x + i * 5, bottom - h, 3, h, i < state.cellularSignalBars ? foreground : muted);
      }
    }
    labelX += 21;
    if (state.cellularCarrier != "LTE") carrier = state.cellularCarrier;
  }

  if (state.home && state.cappedOffline && carrier.empty()) {
    c.text(labelX, top+14, 13, "LTE 上限", caution);
    c.text(labelX, top+31, 14, "受信停止", caution);
    return;
  }
  if (state.home && !carrier.empty() && aa::SmoothFont::measureScaled(carrier,14,aa::SmoothFont::kUiSize).advance > right-labelX-33) {
    // The two lines stay inside the same partial-update region as the icons.
    if (alert || state.lte) c.text(labelX, top+14, 13, alert ? alert : "LTE", alert ? caution : foreground);
    const auto name=uitext::fitText(carrier,right-labelX,13,10,0);
    c.text(labelX, top+31, name.size, name.value, foreground);
    return;
  }
  if (alert || state.lte || (state.cellularSignalVisible && carrier.empty())) {
    const int statusSize = alert && !carrier.empty() ? 11 : state.home && !alert ? 15 : 13;
    const auto status = uitext::fitText(alert ? alert : "LTE", right - labelX, statusSize, 11, 0);
    c.text(labelX, baseline, status.size, status.value, alert ? caution : foreground);
    const auto advance = aa::SmoothFont::measureScaled(status.value, status.size, aa::SmoothFont::kUiSize);
    labelX += (advance.complete ? advance.advance :
               uitext::conservativeTextAdvance(status.value, status.size)) + 5;
  }
  if (!carrier.empty() && labelX < right) {
    const auto name = uitext::fitText(carrier, right - labelX, 14, 11, 0);
    c.text(labelX, baseline, name.size, name.value, foreground);
  }
}

inline void drawStatusOverlay(Canvas& c, const StatusOverlayState& state, int width, int height) {
  if (state.dim && !state.showTime) return;
  const auto box = statusOverlayRect(width, height, state.home, state.settingsHeader);
  if (box.w < 300 || box.h < 35) return;

  const Color foreground = state.dim ? rgb(0x9ba8b0) : rgb(0xf3f5f6);
  const Color muted = state.dim ? rgb(0x67747b) : rgb(0x8fa3b2);
  const Color caution = state.dim ? rgb(0xb39c6b) : rgb(0xf0cb91);
  const bool showCellular = state.cellularSignalVisible || state.lte || state.cappedOffline;
  const int baseline = box.y + 26;
  const bool chargeText=state.home&&state.charging&&!showCellular;
  const int timeX = box.x + (showCellular ? 5 : chargeText ? 48 : 102);
  const int wifiBaseX = box.x + (showCellular ? 62 : chargeText ? 105 : 159);

  if (state.showTime) {
    const std::string_view timeValue = state.time.empty() ? std::string_view("--:--") : std::string_view(state.time);
    const auto time = uitext::fitText(timeValue, 54, 18, 14, 0);
    c.text(timeX, baseline, time.size, time.value, foreground);
  }

  drawWifiFan(c, state.wifiConnected, std::clamp(state.wifiBars, 0, 4), wifiBaseX,
              box.y, foreground, muted);
  if (showCellular)
    drawCellularStatusRow(c, state, box.x + 94, box.x + 210, box.y, foreground, muted, caution);

  if (chargeText) c.text(box.x+151,baseline,16,"充電",foreground);
  const int batteryX = box.x + 218;
  const int batteryY = box.y + 11;
  constexpr int batteryWidth = 23, batteryHeight = 16;
  c.rect(batteryX, batteryY, batteryWidth - 2, 2, muted);
  c.rect(batteryX, batteryY + batteryHeight - 2, batteryWidth - 2, 2, muted);
  c.rect(batteryX, batteryY + 2, 2, batteryHeight - 4, muted);
  c.rect(batteryX + batteryWidth - 3, batteryY + 2, 2, batteryHeight - 4, muted);
  c.rect(batteryX + batteryWidth - 1, batteryY + 5, 3, 6, muted);
  if (state.batteryPercent >= 0) {
    const int percent = std::clamp(state.batteryPercent, 0, 100);
    if (percent > 0)
      c.rect(batteryX + 3, batteryY + 3, std::max(1, 15 * percent / 100), 10,
             state.charging ? rgb(0x89dfae) : foreground);
  }
  if (state.charging) drawStatusBolt(c, batteryX, batteryY,
      state.batteryPercent >= 75 ? rgb(0x17342c) : foreground);

  const std::string percentage = state.batteryPercent < 0 ? "--%" :
      std::to_string(std::clamp(state.batteryPercent, 0, 100)) + "%";
  c.text(width - 8, baseline, 17, percentage, foreground, true);
}

}  // namespace pixovue
