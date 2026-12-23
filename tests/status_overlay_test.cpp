#include "StatusOverlay.hpp"

#include <cassert>
#include <string>
#include <tuple>
#include <vector>

using namespace pixovue;

struct Mock : Canvas {
  int width = 1280, height = 800, calls = 0;
  std::vector<std::string> texts;
  std::vector<std::tuple<int, int, int, int>> rects;
  void check(int x, int y, int w, int h) {
    assert(x >= 0 && y >= 0 && w >= 0 && h >= 0);
    assert(x + w <= width && y + h <= height);
    ++calls;
  }
  void fill(Color) override { ++calls; }
  void rect(int x, int y, int w, int h, Color) override {
    check(x, y, w, h);
    rects.emplace_back(x, y, w, h);
  }
  void line(Point a, Point b, Color, int) override {
    assert(a.x >= 0 && a.x <= width && a.y >= 0 && a.y <= height);
    assert(b.x >= 0 && b.x <= width && b.y >= 0 && b.y <= height);
    ++calls;
  }
  void circle(Point p, int r, Color) override { check(p.x - r, p.y - r, r * 2, r * 2); }
  void text(int x, int y, int px, std::string_view value, Color, bool, bool) override {
    assert(x >= 0 && x < width && y >= px && y <= height);
    texts.emplace_back(value);
    ++calls;
  }
};

int main() {
  assert(wifiSignalBars(-50) == 4 && wifiSignalBars(-65) == 3 && wifiSignalBars(-75) == 2);
  assert(wifiSignalBars(-90) == 1 && wifiSignalBars(0) == 0 && wifiSignalBars(-128) == 0);
  Mock canvas;
  const auto rect = statusOverlayRect(1280, 800);
  assert(rect.x == 898 && rect.y == 8 && rect.w == 370 && rect.h == 40);
  const HeaderUiRect smartReason=kSmartReasonRect;
  const HeaderUiRect pauseMark{rect.x-38,rect.y,22,rect.h};
  const HeaderUiRect fixtureLabel{70,13,500,25};
  const HeaderUiRect status{rect.x,rect.y,rect.w,rect.h};
  assert(!headerRectsOverlap(smartReason,pauseMark));
  assert(!headerRectsOverlap(smartReason,status));
  assert(!headerRectsOverlap(smartReason,fixtureLabel));
  assert(!headerRectsOverlap(pauseMark,status));

  StatusOverlayState unknown;
  unknown.showTime = true;
  unknown.time = "12:34";
  drawStatusOverlay(canvas, unknown, canvas.width, canvas.height);
  assert(canvas.calls > 0);
  for (const auto& [x, y, w, h] : canvas.rects) {
    assert(w < rect.w || h < rect.h || x > rect.x || y > rect.y);
  }
  assert(canvas.texts.size() == 3 && canvas.texts[0] == "12:34" && canvas.texts[1] == "--%" &&
         canvas.texts[2] == "WiFi");

  canvas.calls = 0;
  canvas.rects.clear();
  canvas.texts.clear();
  auto full = unknown;
  full.batteryPercent = 100;
  full.charging = true;
  full.wifiConnected = true;
  full.wifiBars = 4;
  drawStatusOverlay(canvas, full, canvas.width, canvas.height);
  assert(canvas.calls > 0);
  for (const auto& [x, y, w, h] : canvas.rects) {
    assert(w < rect.w || h < rect.h || x > rect.x || y > rect.y);
  }
  assert(canvas.texts.size() == 3 && canvas.texts[1] == "100%");
  assert(full != unknown && full == full);

  auto zero = full;
  zero.batteryPercent = 0;
  zero.charging = false;
  drawStatusOverlay(canvas, zero, canvas.width, canvas.height);
  assert(canvas.texts.back() == "WiFi");

  auto noMiniClock = unknown;
  noMiniClock.showTime = false;
  canvas.texts.clear();
  drawStatusOverlay(canvas, noMiniClock, canvas.width, canvas.height);
  assert(canvas.texts.size() == 2);
  noMiniClock.dim = true;  // Dedicated night mode leaves only the dim clock.
  assert(noMiniClock != unknown);
  const int beforeNight = canvas.calls;
  drawStatusOverlay(canvas, noMiniClock, canvas.width, canvas.height);
  assert(canvas.calls == beforeNight);

  for (const auto& dims : {std::pair<int, int>{1280, 800}, {1280, 720}, {800, 480}}) {
    const auto box = statusOverlayRect(dims.first, dims.second);
    assert(box.x >= 0 && box.y >= 0 && box.x + box.w <= dims.first && box.y + box.h <= dims.second);
    canvas.width = dims.first;
    canvas.height = dims.second;
    drawStatusOverlay(canvas, full, dims.first, dims.second);
  }
}
