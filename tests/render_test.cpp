#include "render.hpp"
#include "Diagnostic.hpp"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <set>
using namespace pixovue;
struct Mock : Canvas {
  struct TextCall { int x, y, px; std::string value; };
  int w = 1280, h = 800, calls = 0, mapCalls = 0, lineCalls = 0;
  std::vector<TextCall> texts;
  uint64_t shape = 0;
  void record(int v) { shape = (shape ^ static_cast<uint32_t>(v)) * 1099511628211ULL; }
  bool mapAvailable = true;
  void point(int x, int y) { assert(x >= 0 && x <= w && y >= 0 && y <= h); }
  void fill(Color) override { ++calls; }
  void rect(int x, int y, int width, int height, Color) override {
    point(x, y);
    point(x + width, y + height);
    ++calls;
    record(1); record(x); record(y); record(width); record(height);
  }
  void line(Point a, Point b, Color color, int width) override {
    point(a.x, a.y);
    point(b.x, b.y);
    ++calls;
    ++lineCalls;
    record(2); record(a.x); record(a.y); record(b.x); record(b.y); record(width); record(color.r);
  }
  void circle(Point c, int r, Color color) override {
    point(c.x - r, c.y - r);
    point(c.x + r, c.y + r);
    ++calls;
    record(3); record(c.x); record(c.y); record(r); record(color.r);
  }
  void text(int x, int y, int px, std::string_view value, Color, bool, bool) override {
    point(x, y);
    assert(y >= px);
    ++calls;
    texts.push_back({x, y, px, std::string(value)});
  }
  bool mapPng(int x, int y, int width, int height, const uint8_t* data, size_t size) override {
    assert(x >= 0 && y >= 0 && width > 0 && height > 0 && data && size);
    ++mapCalls;
    return mapAvailable;
  }
};
int main() {
  Mock c;
  std::set<uint64_t> weatherShapes;
  for (int code : {0,1,2,3,45,48,51,53,55,56,57,61,63,65,66,67,71,73,75,77,80,81,82,85,86,95,96,97,99}) {
    assert(weatherVisual(code).kind != WeatherKind::Unknown);
    c.shape = 0;
    weatherIcon(c, {200, 200}, 100, code, false, rgb(0x142433));
    weatherShapes.insert(c.shape);
  }
  assert(weatherShapes.size() >= 25);
  c.shape = 0;
  weatherIcon(c, {200, 200}, 100, 0, false, rgb(0x142433));
  const auto sun = c.shape;
  c.shape = 0;
  weatherIcon(c, {200, 200}, 100, 0, true, rgb(0x142433));
  assert(c.shape != sun && weatherVisual(94).kind == WeatherKind::Unknown);
  auto fixture = fixtureData();
  fixture.location = "非常に長い自治体名を使用した合成データの監視地域";
  fixture.observedAt = "13:10 観測";
  c.texts.clear();
  c.w = 1280;
  c.h = 800;
  render(c, SceneId::Weather, fixture, 1280, 800);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.y == 64 && call.value == "非常に長い自治体名を使用した合成データの監視地域" && call.px <= 36;
  }));
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.y == 86 && call.value.find("現在の天気") == 0;
  }));
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.y == 86 && call.value.find("13:10 観測") != std::string::npos;
  }));
  assert(std::none_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.y == 64 && call.value.find("13:10 観測") != std::string::npos;
  }));
  std::array<float, 24> sparseIndoor;
  sparseIndoor.fill(NAN);
  sparseIndoor[3] = 18.0f;
  sparseIndoor[9] = 19.5f;
  sparseIndoor[21] = 18.8f;
  const int beforeSparse = c.lineCalls;
  assert(!graph(c, sparseIndoor, sparseIndoor.size(), 80, 180, 1100, 200, rgb(0x73e2bf)));
  assert(c.lineCalls == beforeSparse); // Other scene graphs still preserve gaps.
  assert(graph(c, sparseIndoor, sparseIndoor.size(), 80, 180, 1100, 200, rgb(0x73e2bf), true));
  assert(c.lineCalls > beforeSparse); // Indoor shows dashed connections between measured points.
  for (int h : {800, 720}) {
    c.h = h;
    for (unsigned i = 0; i <= static_cast<unsigned>(SceneId::Night); ++i) {
      render(c, static_cast<SceneId>(i), fixture, 1280, h);
      render(c, static_cast<SceneId>(i), Data{}, 1280, h);
    }
  }
  fixture.series.fill(123);
  fixture.seriesCount = 20;
  render(c, SceneId::Markets, fixture, 1280, 720);
  fixture.marketValid=true;fixture.marketValue=12345678.9;c.texts.clear();c.h=800;
  render(c,SceneId::Markets,fixture,1280,800);
  const auto largeMarket=std::find_if(c.texts.begin(),c.texts.end(),[](const Mock::TextCall& call){return call.value=="12345678.90";});
  assert(largeMarket!=c.texts.end()&&largeMarket->x==80&&largeMarket->px<=164);
  fixture.costValid = true;
  fixture.todayUsd = 0.42;
  fixture.monthUsd = 12.35;
  fixture.todayCalls = 37;
  fixture.monthCalls = 810;
  fixture.costObserved = "10:00";
  c.texts.clear();
  c.w = 1280;
  c.h = 800;
  render(c, SceneId::Cost, fixture, 1280, 800);
  bool largeToday = false, largeMonth = false;
  for (const auto& text : c.texts) {
    if (text.value == "0.42" && text.px == 240) largeToday = true;
    if (text.value == "12.35" && text.px == 160) largeMonth = true;
  }
  assert(largeToday && largeMonth);
  fixture.todayUsd = 9999999.99;
  c.texts.clear();
  render(c, SceneId::Cost, fixture, 1280, 720);
  bool boundedMaximum = false;
  for (const auto& text : c.texts)
    if (text.value == "9999999.99" && text.px <= 174 && text.px >= 48) boundedMaximum = true;
  assert(boundedMaximum);
  fixture.todayUsd = 0.42;
  fixture.trafficOverviewValid = true;
  fixture.trafficArea = "東京・主要道路";
  fixture.trafficObserved = "12/20 10:00";
  fixture.trafficCongestion = 2;
  fixture.trafficAccident = 1;
  fixture.trafficRestrictionCountValid = true;
  fixture.trafficRestrictions = 3;
  fixture.trafficClosures = 0;
  fixture.trafficRoadTotal = 7;
  fixture.trafficRoadsTruncated = true;
  fixture.traffic = "首都高速中央環状線　事故による渋滞、内回りで車線規制";
  fixture.trafficAttribution = "出典: 交通情報";
  fixture.trafficRoads = {{"首都高速中央環状線", 2, 1, 1, 0, true, true, 12, 4.5},
                          {"国道246号", 1, 0, 1, 0, true, false, 5, 0},
                          {"環七通り", 0, 0, 0, 0, false, false, 0, 0},
                          {"中央自動車道", 1, 0, 1, 0, false, true, 0, 2.2},
                          {"第三京浜道路", 0, 0, 0, 0, false, false, 0, 0}};
  c.h = 800;
  render(c, SceneId::Traffic, fixture, 1280, 800);
  c.h = 720;
  render(c, SceneId::Traffic, fixture, 1280, 720);
  fixture.traffic = "通行止め　高速道路・中央環状線　外回り\n"
                    "東京都千代田区の入口から神奈川県横浜市の出口まで\n"
                    "詳細　事故による複数車線規制、現場確認中\n"
                    "遅延 123分　影響 45.6 km\n"
                    "2026/12/23 23:59 確認";
  const auto assertTrafficTextVisible = [&](int width, int height, int px, int textX) {
    c.w = width;
    c.h = height;
    c.texts.clear();
    render(c, SceneId::Traffic, fixture, width, height);
    const int actualTextWidth=width==800?width-2*80-36:width-2*80-150;
    const auto lines = uitext::wrapPixels(fixture.traffic,actualTextWidth,px,64);
    assert(!lines.empty());
    for (const auto& line : lines) {
      assert(!line.empty() && (line.size() < 3 || line.substr(line.size() - 3) != "…"));
      assert(std::any_of(c.texts.begin(), c.texts.end(), [&](const Mock::TextCall& call) {
        return call.x == textX && call.px == px && call.value == line;
      }));
    }
    const auto last = std::find_if(c.texts.begin(), c.texts.end(), [&](const Mock::TextCall& call) {
      return call.x == textX && call.px == px && call.value == lines.back();
    });
    assert(last != c.texts.end() && last->y + px <= height - 52);
  };
  assertTrafficTextVisible(1280, 800, 17, 80 + 150);
  assertTrafficTextVisible(1280, 720, 17, 80 + 150);
  assertTrafficTextVisible(800, 480, 12, 80 + 18);
  const std::string maxBoundPlace(32, 'x');
  const std::string maxBoundJapanese = [] {
    std::string value;
    for (int i = 0; i < 32; ++i) value += "東";
    return value;
  }();
  fixture.traffic = "渋滞　常磐道 " + maxBoundPlace + "\n" + maxBoundJapanese + " → " + maxBoundJapanese +
                    "\n遅延 99分　影響 45.6 km\n12/23 23:59 確認";
  assertTrafficTextVisible(1280, 800, 17, 80 + 150);
  assertTrafficTextVisible(1280, 720, 17, 80 + 150);
  assertTrafficTextVisible(800, 480, 12, 80 + 18);
  c.w = 1280;
  c.h = 800;
  c.texts.clear();
  render(c, SceneId::Traffic, fixture, 1280, 800, true);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "道路別の状況（影響上位）";
  }));
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "出典: 交通情報" && call.y == 736;
  }));
  assert(std::none_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.y >= 745;
  }));
  fixture.traffic.clear();
  c.texts.clear();
  c.w = 1280;
  c.h = 800;
  render(c, SceneId::Traffic, fixture, 1280, 800);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "5/7路線";
  }));
  fixture.trafficRoads.clear();
  fixture.trafficRoadTotal = 0;
  fixture.traffic.clear();
  render(c, SceneId::Traffic, fixture, 1280, 720);
  fixture.trafficOverviewValid = false;
  render(c, SceneId::Traffic, Data{}, 1280, 720);
  Data rateLimited{};
  rateLimited.trafficWait = "共有APIの取得制限中　次回確認 23:45";
  c.texts.clear();
  render(c, SceneId::Traffic, rateLimited, 1280, 720);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [&](const Mock::TextCall& call) {
    return call.value == rateLimited.trafficWait;
  }));
  c.h = 800;
  render(c, SceneId::Cost, fixture, 1280, 800);
  c.h = 720;
  render(c, SceneId::Cost, Data{}, 1280, 720);
  fixture.series[2] = NAN;
  render(c, SceneId::Markets, fixture, 1280, 720);
  auto png = std::make_shared<std::array<uint8_t, 8>>();
  fixture.journeyMap = std::shared_ptr<const uint8_t>(png, png->data());
  fixture.journeyMapSize = 8;
  fixture.journeyMapId = "map-1";
  fixture.journeyRouteStatus = "available";
  fixture.journeyDistanceValid = true;
  fixture.journeyDistanceKm = 12.4;
  c.h = 800;
  const int linesBeforeMap = c.lineCalls;
  render(c, SceneId::Journey, fixture, 1280, 800);
  assert(c.mapCalls == 1 && c.lineCalls > linesBeforeMap);
  fixture.journeyPath.clear();
  const int linesBeforeEmpty = c.lineCalls;
  render(c, SceneId::Journey, fixture, 1280, 800);
  assert(c.mapCalls == 2 && c.lineCalls == linesBeforeEmpty + 1); // The divider remains when no route exists.
  fixture.journeyMap.reset();
  c.mapAvailable = false;
  const int linesBeforeFallback = c.lineCalls;
  c.h = 720;
  render(c, SceneId::Journey, fixture, 1280, 720);
  assert(c.mapCalls == 2 && c.lineCalls == linesBeforeFallback + 1);
  c.w = 800;
  c.h = 480;
  render(c, SceneId::Cost, fixture, 800, 480);
  render(c, SceneId::Indoor, fixture, 800, 480);
  render(c, SceneId::Indoor, Data{}, 800, 480);
  render(c, SceneId::News, fixture, 800, 480);
  render(c, SceneId::News, Data{}, 800, 480);
  DiagnosticInfo diagnostic;
  diagnostic.version = "2.0.0";
  c.texts.clear();
  c.w = 1280;
  c.h = 800;
  renderDiagnostic(c, 2, 1280, 800, diagnostic);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "アプリ版 2.0.0";
  }));
  c.w = 1280;
  assert(wrap("長い文章長い文章長い文章", 6, 2).size() == 2);
  assert(c.calls > 100);
  std::cout << "render: ok\n";
}
