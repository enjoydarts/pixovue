#include "StatusOverlay.hpp"
#include "BatteryIndicator.hpp"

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
  {
    BatteryIndicator indicator;
    assert(indicator.update(80, false, false, 0) == 80);
    assert(indicator.update(81, true, false, 5000) == 81);
    for (uint32_t now = 10000; now <= 80000; now += BatteryIndicator::sampleIntervalMs)
      assert(indicator.update(98, true, false, now) < 100);
  }

  {
    BatteryIndicator indicator;
    assert(indicator.update(70, false, false, 100) == 70);
    assert(indicator.update(72, true, true, 5100) == 71);
    assert(indicator.update(90, true, true, 10100) == 72);
    assert(indicator.update(98, true, false, 15100) == 73);  // Charge completion starts debounce.
    for (uint32_t now = 20100; now < 75100; now += BatteryIndicator::sampleIntervalMs)
      indicator.update(98, true, false, now);
    assert(indicator.update(98, true, false, 75100) == 100);
    assert(indicator.update(70, false, false, 80100) == 99);  // Detach is rate limited too.
    assert(indicator.update(70, false, false, 85100) == 98);
  }

  {
    BatteryIndicator indicator;
    assert(indicator.update(60, false, false, 0) == 60);
    assert(indicator.update(90, true, true, 5000) == 61);
    assert(indicator.update(4, false, false, 6000) == 4);  // Show a low estimate immediately.
    assert(indicator.update(-1, false, false, 7000) == -1);
    assert(indicator.update(44, false, false, 8000) == 44);  // Invalid input resets history.
  }

  {
    BatteryIndicator indicator;
    assert(indicator.update(100, true, true, 0) == 99);
    assert(indicator.update(97, true, false, 5000) == 98);
    assert(indicator.update(94, true, false, 60000) == 97);  // A dip restarts the full check.
    assert(indicator.update(97, true, false, 65000) == 97);
    assert(indicator.update(97, true, false, 120000) == 97);
    assert(indicator.update(97, true, false, 125000) == 100);
    assert(indicator.update(100, true, true, 130000) == 99);
  }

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

  auto lte = full;
  lte.lte = true;
  assert(lte != full);
  auto warning = lte;
  warning.dataWarning = true;
  assert(warning != lte);
  auto limited = warning;
  limited.limited = true;
  assert(limited != warning);
  auto capped = limited;
  capped.cappedOffline = true;
  assert(capped != limited);

  for (const auto layout : {0, 1, 2}) {
    for (auto state : {lte, warning, limited, capped}) {
      state.home = layout == 1;
      state.detail = layout == 2;
      canvas.texts.clear();
      drawStatusOverlay(canvas, state, canvas.width, canvas.height);
      const std::string expected = state.cappedOffline ? "受信停止" :
                                   state.limited ? "LTE 制限" : state.dataWarning ? "LTE 警告" : "LTE";
      assert(canvas.texts.size() == (layout == 0 ? 3 : 4));
      assert(canvas.texts[0] == "12:34");
      assert(canvas.texts[layout == 0 ? 1 : 3] == "100%");
      assert(canvas.texts[layout == 0 ? 2 : 1] == expected);
    }

    auto offline = capped;
    offline.home = layout == 1;
    offline.detail = layout == 2;
    offline.lte = false;
    offline.limited = false;
    offline.wifiConnected = false;
    canvas.texts.clear();
    drawStatusOverlay(canvas, offline, canvas.width, canvas.height);
    assert(canvas.texts[layout == 0 ? 2 : 1] == "受信停止");
  }

  auto wifiAfterWarning = warning;
  wifiAfterWarning.lte = false;
  canvas.texts.clear();
  drawStatusOverlay(canvas, wifiAfterWarning, canvas.width, canvas.height);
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

  canvas.width=800;
  canvas.height=1280;
  for(bool header:{true,false}){
    auto portrait=full;
    portrait.home=!header;
    portrait.settingsHeader=header;
    portrait.lte=true;
    portrait.dataWarning=true;
    const auto box=statusOverlayRect(800,1280,portrait.home,header);
    assert(box.x>=0 && box.x+box.w<=800 && box.y>=0 && box.y+box.h<=1280);
    assert(header ? box.y+box.h<116 : box.y>1192);
    canvas.texts.clear();
    drawStatusOverlay(canvas,portrait,800,1280);
    assert(std::find(canvas.texts.begin(),canvas.texts.end(),"LTE 警告")!=canvas.texts.end());
  }
  for (const auto& dims : {std::pair<int, int>{1280, 800}, {1280, 720}, {800, 480}}) {
    const auto box = statusOverlayRect(dims.first, dims.second);
    assert(box.x >= 0 && box.y >= 0 && box.x + box.w <= dims.first && box.y + box.h <= dims.second);
    canvas.width = dims.first;
    canvas.height = dims.second;
    drawStatusOverlay(canvas, full, dims.first, dims.second);
  }
}
