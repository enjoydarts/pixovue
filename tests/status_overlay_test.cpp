#include "StatusOverlay.hpp"
#include "BatteryIndicator.hpp"

#include <cassert>
#include <string>
#include <tuple>
#include <vector>

using namespace pixovue;

struct Mock : Canvas {
  struct Text {
    int x, y, px;
    std::string value;
    bool right, center;
  };
  int width = 1280, height = 800, calls = 0;
  std::vector<std::string> texts;
  std::vector<Text> textPositions;
  std::vector<std::tuple<int, int, int, int>> rects;
  std::vector<Color> rectColors;
  void check(int x, int y, int w, int h) {
    assert(x >= 0 && y >= 0 && w >= 0 && h >= 0);
    assert(x + w <= width && y + h <= height);
    ++calls;
  }
  void fill(Color) override { ++calls; }
  void rect(int x, int y, int w, int h, Color color) override {
    check(x, y, w, h);
    rects.emplace_back(x, y, w, h);
    rectColors.push_back(color);
  }
  void line(Point a, Point b, Color, int) override {
    assert(a.x >= 0 && a.x <= width && a.y >= 0 && a.y <= height);
    assert(b.x >= 0 && b.x <= width && b.y >= 0 && b.y <= height);
    ++calls;
  }
  void circle(Point p, int r, Color) override { check(p.x - r, p.y - r, r * 2, r * 2); }
  void text(int x, int y, int px, std::string_view value, Color, bool right, bool center) override {
    assert(x >= 0 && x < width && y >= px && y <= height);
    texts.emplace_back(value);
    textPositions.push_back({x, y, px, std::string(value), right, center});
    ++calls;
  }
  bool hasText(std::string_view value) const {
    return std::find(texts.begin(), texts.end(), value) != texts.end();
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
  assert(cellularSignalBarsForCsq(-1) == -1 && cellularSignalBarsForCsq(99) == -1);
  assert(cellularSignalBarsForCsq(0) == 0 && cellularSignalBarsForCsq(6) == 0);
  assert(cellularSignalBarsForCsq(7) == 1 && cellularSignalBarsForCsq(11) == 1);
  assert(cellularSignalBarsForCsq(12) == 2 && cellularSignalBarsForCsq(16) == 2);
  assert(cellularSignalBarsForCsq(17) == 3 && cellularSignalBarsForCsq(21) == 3);
  assert(cellularSignalBarsForCsq(22) == 4 && cellularSignalBarsForCsq(31) == 4);
  assert(cellularSignalBarsForCsq(32) == -1);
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
      assert(canvas.texts[0] == "12:34");
      assert(canvas.hasText("100%") && canvas.hasText(expected));
      if (layout == 0) assert(canvas.hasText("WiFi"));
    }

    auto offline = capped;
    offline.home = layout == 1;
    offline.detail = layout == 2;
    offline.lte = false;
    offline.limited = false;
    offline.wifiConnected = false;
    canvas.texts.clear();
    drawStatusOverlay(canvas, offline, canvas.width, canvas.height);
    assert(canvas.hasText("受信停止"));

    auto live = capped;
    live.home = layout == 1;
    live.detail = layout == 2;
    live.cellularSignalVisible = true;
    live.cellularSignalBars = 2;
    live.cellularCarrier = "SoftBank";
    Mock liveCanvas;
    drawStatusOverlay(liveCanvas, live, liveCanvas.width, liveCanvas.height);
    assert(liveCanvas.hasText("12:34") && liveCanvas.hasText("100%"));
    assert(liveCanvas.hasText("SoftBank") && liveCanvas.hasText("受信停止"));
    if (layout == 0) assert(liveCanvas.hasText("WiFi"));
    const auto box = statusOverlayRect(liveCanvas.width, liveCanvas.height, live.home);
    const int cellX = box.x + (layout == 0 ? 265 : 141);
    const auto bar = std::find_if(liveCanvas.rects.begin(), liveCanvas.rects.end(), [cellX](const auto& r) {
      return std::get<0>(r) == cellX;
    });
    assert(std::distance(bar, liveCanvas.rects.end()) >= 4);
    const auto first = std::distance(liveCanvas.rects.begin(), bar);
    auto packedColor = [](Color color) { return (color.r << 16) | (color.g << 8) | color.b; };
    for (int i = 0; i < 4; ++i) {
      const auto& [x, y, w, h] = bar[i];
      assert(x == cellX + i * 5 && w == 3 && h == 4 + i * 3);
      assert(y + h == std::get<1>(bar[0]) + std::get<3>(bar[0]));
      assert(packedColor(liveCanvas.rectColors[first + i]) == packedColor(liveCanvas.rectColors[first + (i < 2 ? 0 : 2)]));
    }
    assert(packedColor(liveCanvas.rectColors[first]) != packedColor(liveCanvas.rectColors[first + 2]));
    for (const auto& text : liveCanvas.textPositions) {
      const int advance = aa::SmoothFont::measureScaled(text.value, text.px, aa::SmoothFont::kUiSize).advance;
      const int left = text.x - (text.right ? advance : text.center ? advance / 2 : 0);
      assert(left >= box.x && left + advance <= box.x + box.w);
      assert(text.y - text.px >= box.y && text.y <= box.y + box.h);
      if (text.value == "SoftBank") {
        const int slotEnd = layout == 0 ? box.x + box.w - 14 : box.x + box.w - 114;
        assert(left == cellX + 22 && left + advance <= slotEnd);
      }
      if (text.value == "100%") {
        const int batteryRight = layout == 0 ? box.x + 123 : box.x + box.w - 78;
        assert(left > batteryRight);
        if (layout == 0) assert(left + advance < box.x + 187);
      }
    }

    auto active = live;
    active.cappedOffline = false;
    active.limited = false;
    active.dataWarning = false;
    Mock activeCanvas;
    drawStatusOverlay(activeCanvas, active, activeCanvas.width, activeCanvas.height);
    assert(activeCanvas.hasText("SoftBank") && activeCanvas.hasText("LTE"));
    active.lte = false;
    Mock idleCanvas;
    drawStatusOverlay(idleCanvas, active, idleCanvas.width, idleCanvas.height);
    assert(idleCanvas.hasText("SoftBank") && !idleCanvas.hasText("LTE"));

    auto unknownSignal = live;
    unknownSignal.cellularSignalBars = -1;
    unknownSignal.cellularCarrier.clear();
    assert(unknownSignal != live);
    Mock unknownCanvas;
    drawStatusOverlay(unknownCanvas, unknownSignal, unknownCanvas.width, unknownCanvas.height);
    assert(unknownCanvas.hasText("LTE"));
    assert(std::any_of(unknownCanvas.rects.begin(), unknownCanvas.rects.end(), [cellX](const auto& r) {
      return std::get<0>(r) == cellX + 3 && std::get<2>(r) == 12 && std::get<3>(r) == 2;
    }));
    unknownSignal.cellularSignalVisible = false;
    assert(unknownSignal != live);
    auto hidden = live;
    hidden.cellularSignalVisible = false;
    assert(unknownSignal == hidden);
    Mock hiddenCanvas;
    drawStatusOverlay(hiddenCanvas, hidden, hiddenCanvas.width, hiddenCanvas.height);
    assert(!hiddenCanvas.hasText("SoftBank") && hiddenCanvas.hasText("受信停止"));

    auto wifiOnly = full;
    wifiOnly.home = layout == 1;
    wifiOnly.detail = layout == 2;
    Mock wifiCanvas;
    drawStatusOverlay(wifiCanvas, wifiOnly, wifiCanvas.width, wifiCanvas.height);
    const int batteryX = layout == 0 ? box.x + 150 : box.x + box.w - (layout == 1 ? 125 : 106);
    assert(std::any_of(wifiCanvas.rects.begin(), wifiCanvas.rects.end(), [batteryX, layout](const auto& r) {
      return std::get<0>(r) == batteryX && std::get<2>(r) == (layout == 0 ? 27 : 36);
    }));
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
    portrait.dataWarning=header;
    portrait.cellularSignalVisible=true;
    portrait.cellularSignalBars=4;
    portrait.cellularCarrier="SoftBank";
    const auto box=statusOverlayRect(800,1280,portrait.home,header);
    assert(box.x>=0 && box.x+box.w<=800 && box.y>=0 && box.y+box.h<=1280);
    assert(header ? box.y+box.h<116 : box.y>1192);
    Mock portraitCanvas;
    portraitCanvas.width=800;
    portraitCanvas.height=1280;
    portraitCanvas.rects.clear();
    portraitCanvas.texts.clear();
    portraitCanvas.textPositions.clear();
    drawStatusOverlay(portraitCanvas,portrait,800,1280);
    assert(portraitCanvas.hasText("SoftBank"));
    assert(portraitCanvas.hasText(header?"LTE 警告":"LTE"));
    for(const auto& text:portraitCanvas.textPositions){
      assert(text.x>=box.x && text.x<=box.x+box.w);
      assert(text.y>=box.y && text.y<=box.y+box.h);
    }
    bool fullBars=false;
    for(const auto& rect:portraitCanvas.rects){
      const int x=std::get<0>(rect),y=std::get<1>(rect),w=std::get<2>(rect),h=std::get<3>(rect);
      assert(x>=box.x && y>=box.y && x+w<=box.x+box.w && y+h<=box.y+box.h);
      if(w!=3 || h!=4)continue;
      bool nextThree[3]{};
      for(const auto& candidate:portraitCanvas.rects){
        const int barX=std::get<0>(candidate),barW=std::get<2>(candidate),barH=std::get<3>(candidate);
        if(barW!=3)continue;
        for(int i=1;i<=3;++i)if(barX==x+i*5&&barH==4+i*3)nextThree[i-1]=true;
      }
      fullBars=fullBars||(nextThree[0]&&nextThree[1]&&nextThree[2]);
    }
    assert(fullBars);
  }
  for(bool header:{true,false}){
    auto portrait=full;
    portrait.home=!header;
    portrait.settingsHeader=header;
    portrait.lte=true;
    portrait.dataWarning=true;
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
