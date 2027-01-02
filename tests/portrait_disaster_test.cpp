#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "PortraitDisaster.hpp"

namespace {

using namespace pixovue;
namespace disaster = pixovue::disaster_render;
namespace portrait = pixovue::disaster_render::portrait;

struct RecordingCanvas final : Canvas {
  explicit RecordingCanvas(int width = 800, int height = 1280) : width_(width), height_(height) {}

  int width() const override { return width_; }
  int height() const override { return height_; }

  void fill(Color) override {
    rectangles.clear();
    labels.clear();
    textCalls.clear();
    lines.clear();
  }

  void rect(int x, int y, int w, int h, Color) override {
    assert(x >= 0 && y >= 0 && w >= 0 && h >= 0);
    assert(x + w <= width() && y + h <= height());
    rectangles.push_back({x, y, w, h});
  }

  void line(Point start, Point end, Color, int) override {
    assert(onScreen(start) && onScreen(end));
    lines.push_back({start, end});
  }

  void circle(Point center, int radius, Color) override {
    assert(onScreen({center.x - radius, center.y - radius}));
    assert(onScreen({center.x + radius, center.y + radius}));
  }

  void text(int x, int baseline, int size, std::string_view text, Color, bool rightAligned,
            bool centered) override {
    assert(onScreen({x, baseline}));
    labels.emplace_back(text);
    textCalls.push_back({x, baseline, size, std::string(text), rightAligned, centered});
  }

  bool draws(std::string_view label) const {
    return std::any_of(labels.begin(), labels.end(), [label](const std::string& text) {
      return text.find(label) != std::string::npos;
    });
  }

  bool drawsAccent(disaster::UiRect box) const {
    return std::any_of(rectangles.begin(), rectangles.end(), [box](disaster::UiRect drawn) {
      return drawn.x == box.x && drawn.y == box.y + box.h - 2 && drawn.w == box.w && drawn.h == 2;
    });
  }

  bool onScreen(Point point) const {
    return point.x >= 0 && point.y >= 0 && point.x < width() && point.y < height();
  }

  std::vector<disaster::UiRect> rectangles;
  std::vector<std::string> labels;
  struct TextCall { int x, baseline, size; std::string text; bool rightAligned, centered; };
  std::vector<TextCall> textCalls;
  std::vector<std::pair<Point, Point>> lines;
  int width_, height_;
};

struct View {
  int tab = 0;
  int page = 0;
  bool eew = false;
  bool historyMap = false;
  bool weatherMap = false;
  bool typhoonMap = false;

  Point tap(int x, int y) const {
    return portrait::action(x, y, eew, tab, page, historyMap, weatherMap, typhoonMap);
  }
};

bool samePoint(Point a, Point b) {
  return a.x == b.x && a.y == b.y;
}

Point mapped(const View& view, const portrait::Control& control) {
  const auto box = control.box;
  assert(box.x >= 0 && box.y >= 0 && box.w >= 56 && box.h >= 56);
  assert(box.x + box.w <= 800 && box.y + box.h <= 1280);
  for (const int x : {box.x, box.x + box.w / 2, box.x + box.w - 1})
    for (const int y : {box.y, box.y + box.h / 2, box.y + box.h - 1})
      assert(samePoint(view.tap(x, y), control.destination));

  const int x = box.x + box.w / 2;
  const int y = box.y + box.h / 2;
  assert(!samePoint(view.tap(box.x - 1, y), control.destination));
  assert(!samePoint(view.tap(box.x + box.w, y), control.destination));
  assert(!samePoint(view.tap(x, box.y - 1), control.destination));
  assert(!samePoint(view.tap(x, box.y + box.h), control.destination));
  return view.tap(x, y);
}

void checkNavigation(const RecordingCanvas& canvas, const View& view) {
  for (int tab = 0; tab < 4; ++tab) {
    const auto button = portrait::nav(tab);
    assert(canvas.drawsAccent(button.box));
    const auto hit = mapped(view, button);
    assert(disaster::navigationTabAt(hit.x, hit.y) == tab);
  }
  assert(canvas.drawsAccent(portrait::close.box));
  const auto close = mapped(view, portrait::close);
  assert(disaster::navigationCloseAt(close.x, close.y));
  assert(view.tap(0, 0).x < 0);
  assert(view.tap(-1, close.y).x < 0);
  assert(view.tap(800, 1279).x < 0);
}

std::string weatherStamp(time_t) {
  return "12:34";
}

std::string seismicStamp(const char*) {
  return "12:34";
}

void earthquakeAlert() {
  RecordingCanvas canvas;
  View view;
  view.eew = true;
  disaster::EewNotice notice;
  notice.kind = eew::Kind::Forecast;
  notice.target = eew::Target::In;
  notice.activeCount = 2;
  notice.serial=3;
  std::strcpy(notice.receivedTime,"12:35");
  std::strcpy(notice.intensity, "5-");
  portrait::eewDetail(canvas, notice, true, true, "12:34", true);

  assert(canvas.draws("監視地域が対象"));
  assert(canvas.draws("予想震度"));
  assert(canvas.draws("第3報"));
  assert(canvas.draws("受信 12:35"));
  assert(canvas.draws("未受信区間"));
  assert(canvas.draws("津波情報発表中"));
  for (const auto& button : {portrait::mute, portrait::nextEew, portrait::closeEew})
    assert(canvas.drawsAccent(button.box));
  const auto mute = mapped(view, portrait::mute);
  const auto next = mapped(view, portrait::nextEew);
  const auto close = mapped(view, portrait::closeEew);
  assert(disaster::contains({40, 682, 720, 94}, mute.x, mute.y));
  assert(disaster::contains({780, 682, 208, 94}, next.x, next.y));
  assert(disaster::contains({1008, 682, 232, 94}, close.x, close.y));
  assert(view.tap(400, 1025).x < 0);
  assert(view.tap(400, 1250).x < 0);

  notice.muted=true;
  notice.training=true;
  portrait::eewDetail(canvas,notice,true,false,"12:34",false);
  assert(canvas.draws("消音済み")&&canvas.draws("訓練"));
  notice.activeCount = 1;
  notice.canceled = true;
  portrait::eewDetail(canvas, notice, false, false, "12:34", false);
  assert(canvas.draws("発表取消")&&!canvas.draws("消音済み"));
  assert(!canvas.draws("予想震度"));
  assert(canvas.draws("切断・復旧待ち"));
  assert(!canvas.drawsAccent(portrait::nextEew.box));
  assert(!canvas.draws("津波情報発表中"));

  notice.activeCount=2;
  RecordingCanvas landscape(1280,800);
  portrait::eewDetail(canvas,notice,false,true,"12:34",false);
  disaster::renderEewDetail(landscape,0,notice,false,true,"12:34",false);
  for(const auto* drawn:{&canvas,&landscape}){
    const auto find=[&](std::string_view text)->const RecordingCanvas::TextCall& {
      const auto call=std::find_if(drawn->textCalls.begin(),drawn->textCalls.end(),
          [text](const auto& item){return item.text==text;});
      assert(call!=drawn->textCalls.end());
      return *call;
    };
    const auto& count=find("2 件の速報");
    const auto& received=find("受信");
    const auto& network=find("切断・復旧待ち");
    const auto& tsunami=find(drawn==&canvas?"津波情報発表中":"津波情報発表中　海岸・河川の周辺では公式情報を確認");
    assert(count.baseline<received.baseline-received.size);
    assert(network.baseline<tsunami.baseline-tsunami.size);
    assert(drawn->draws("次の速報"));
  }

  notice.canceled=false;
  notice.kind=eew::Kind::Warning;
  portrait::eewDetail(canvas,notice,true,false,"12:34",false);
  assert(canvas.draws("対象地域") && !canvas.draws("予想震度") && !canvas.draws("5弱"));
  assert(canvas.draws("消音済み") && canvas.draws("訓練"));
}

void weatherWarning() {
  RecordingCanvas canvas;
  View view;
  ambient::WeatherAlerts alerts;
  alerts.count = 5;
  alerts.alerts[0].severity = 2;
  std::strcpy(alerts.alerts[0].name, "大雨警報");
  portrait::warnings(canvas, alerts, true, 0, weatherStamp);
  assert(canvas.draws("大雨警報"));
  checkNavigation(canvas, view);
  assert(canvas.drawsAccent(portrait::toggle.box));
  assert(canvas.drawsAccent(portrait::next.box));
  const auto map = mapped(view, portrait::toggle);
  const auto next = mapped(view, portrait::next);
  assert(disaster::contains({1010, 675, 230, 35}, map.x, map.y));
  assert(disaster::contains({1060, 625, 180, 44}, next.x, next.y));

  view.weatherMap = true;
  const disaster_map::Viewport viewport;
  portrait::weatherArea(canvas, alerts, true, "監視地域", viewport, nullptr, 0, 2);
  assert(canvas.drawsAccent(portrait::toggle.box));
  assert(!canvas.drawsAccent(portrait::next.box));
  assert(view.tap(portrait::next.box.x, portrait::next.box.y).x < 0);
  assert(view.tap(portrait::weather.x + 40, portrait::weather.y + 40).x < 0);
}

void earthquakeHistory() {
  RecordingCanvas canvas;
  View view;
  view.tab = 2;
  history::Page earthquakes;
  earthquakes.meta.available = true;
  earthquakes.count = 7;
  std::strcpy(earthquakes.entries[0].hypocenter, "震央の履歴");
  portrait::historyList(canvas, &earthquakes, seismicStamp, 0, false, true, 7, false, 3, false, false);
  assert(canvas.draws("震央の履歴"));
  assert(portrait::newHistory.box.y == 48);
  assert(portrait::newHistory.box.y >= 43 + 5);
  assert(portrait::navTop == 1134);
  assert(portrait::nav(0).box.y + portrait::nav(0).box.h <= disaster::bannerTop(true) - 18);
  assert(portrait::more.box.y - portrait::event(4).box.y - portrait::event(4).box.h >= 0);
  checkNavigation(canvas, view);
  for (const auto& button : {portrait::newHistory, portrait::localFilter, portrait::intensityFilter, portrait::more}) {
    assert(canvas.drawsAccent(button.box));
    mapped(view, button);
  }
  assert(!canvas.drawsAccent(portrait::previous.box));
  mapped(view, portrait::latest);
  for (int i = 0; i < 3; ++i) {
    const auto period = portrait::period(i);
    assert(canvas.drawsAccent(period.box));
    const auto hit = mapped(view, period);
    assert((hit.x - 30) / 145 == i && hit.y >= 241 && hit.y <= 307);
  }
  for (int i = 0; i < 5; ++i) {
    const auto hit = mapped(view, portrait::event(i));
    assert((hit.y - 360) / 59 == i);
  }

  view.historyMap = true;
  const disaster_map::Viewport viewport;
  history::Detail detail;
  detail.count = 3;
  detail.observations[0].name[0] = 'A';
  portrait::quake(canvas, earthquakes.entries[0], &detail, viewport, {}, nullptr, 0, false, false,
                  true, false, "12:34");
  assert(canvas.draws("発表取消"));
  for (int i = 0; i < 4; ++i) {
    const auto button = portrait::quakeView(i);
    assert(canvas.drawsAccent(button.box));
    mapped(view, button);
  }
  assert(canvas.drawsAccent(portrait::observations.box));
  const auto observations = mapped(view, portrait::observations);
  assert(disaster::contains(disaster::quakeNext, observations.x, observations.y));
  assert(view.tap(portrait::seismic.x + 40, portrait::seismic.y + 40).x < 0);
}

void tsunamiBulletin() {
  RecordingCanvas canvas;
  View view;
  view.tab = 3;
  std::array<ambient::Tsunami, 7> areas{};
  for (auto& area : areas) area.active = true;
  areas[1].cancel = true;
  std::strcpy(areas[0].name, "沿岸の津波警報");
  std::strcpy(areas[0].kind, "津波警報");
  std::strcpy(areas[0].kindCode, "51");
  std::strcpy(areas[0].wave, "3 m");
  std::strcpy(areas[2].name, "沿岸の津波注意報");
  std::strcpy(areas[2].kind, "津波注意報");
  std::strcpy(areas[2].kindCode, "62");
  std::strcpy(areas[2].wave, "1 m");
  const unsigned counts[] = {0, 0, 6, 0};
  const disaster_map::Viewport viewport;
  assert(portrait::tsunamiControls[0].box.y == 1034);
  assert(portrait::nav(0).box.y - portrait::tsunamiControls[0].box.y - portrait::tsunamiControls[0].box.h == 36);
  portrait::tsunami(canvas, &areas[0], counts, {}, viewport, nullptr, false, true, true, seismicStamp,
                   disaster::BulletinCoverage::Partial);
  assert(canvas.draws("沿岸の津波警報"));
  assert(canvas.draws("海岸や川から離れ"));
  assert(canvas.draws("未確認区域は解除を意味しません"));
  checkNavigation(canvas, view);
  using Action = disaster::TsunamiMapAction;
  constexpr Action actions[] = {Action::Mute, Action::Acknowledge, Action::NationalView,
                                Action::ShowAreas, Action::ShowHistory};
  static_assert(std::size(actions) == std::size(portrait::tsunamiControls));
  for (size_t i = 0; i < std::size(actions); ++i) {
    const auto button = portrait::tsunamiControls[i];
    assert(canvas.drawsAccent(button.box));
    const auto hit = mapped(view, button);
    assert(disaster::tsunamiMapActionAt(hit.x, hit.y) == actions[i]);
  }

  view.page = 2;
  portrait::tsunamiAreas(canvas, areas.data(), areas.size(), 0, disaster::BulletinCoverage::Partial);
  assert(canvas.draws("沿岸の津波警報")&&canvas.draws("沿岸の津波注意報"));
  assert(canvas.draws("予想最大波高　3 m")&&canvas.draws("予想最大波高　1 m"));
  assert(canvas.draws("未確認区域は解除を意味しません"));
  assert(canvas.drawsAccent(portrait::nextCoasts.box));
  assert(!canvas.drawsAccent(portrait::prevCoasts.box));
  const auto next = mapped(view, portrait::nextCoasts);
  assert(disaster::contains(disaster::kTsunamiAreasNextButton, next.x, next.y));
  for (int i = 0; i < 5; ++i) {
    const auto coast = mapped(view, portrait::coast(i));
    assert((coast.y - 150) / 96 == i);
  }
  portrait::tsunamiAreas(canvas, areas.data(), areas.size(), 5, disaster::BulletinCoverage::Partial);
  assert(!canvas.drawsAccent(portrait::nextCoasts.box));
  assert(canvas.drawsAccent(portrait::prevCoasts.box));
  const auto previous = mapped(view, portrait::prevCoasts);
  assert(disaster::contains(disaster::kTsunamiAreasPreviousButton, previous.x, previous.y));

  view.page = 1;
  history::TsunamiPage history;
  history.meta.available = true;
  history.count = 1;
  history.entries[0].canceled = true;
  std::strcpy(history.nextCursor, "more");
  portrait::tsunamiHistory(canvas, &history, seismicStamp, 0, false, false);
  assert(canvas.draws("発表取消"));
  const auto historyNext = mapped(view, portrait::nextCoasts);
  assert(canvas.drawsAccent(portrait::nextCoasts.box));
  assert(disaster::contains(disaster::kTsunamiHistoryNextButton, historyNext.x, historyNext.y));
  assert(canvas.drawsAccent(portrait::backMap.box));
  const auto back = mapped(view, portrait::backMap);
  assert(disaster::contains(disaster::kTsunamiReturnMapButton, back.x, back.y));
  assert(view.tap(portrait::coast(0).box.x, portrait::coast(0).box.y).x < 0);
}

void typhoonMapValues() {
  ambient::TyphoonStorm storm{};
  storm.count=1;
  std::strcpy(storm.points[0].label,"実況");
  for(const bool vertical:{true,false}){
    RecordingCanvas canvas(vertical?800:1280,vertical?1280:800);
    const auto draw=[&](){
      if(vertical)portrait::typhoon(canvas,&storm,seismicStamp,true);
      else disaster::renderTyphoonMap(canvas,storm,seismicStamp);
    };
    draw();
    assert(!canvas.draws("中心気圧")&&!canvas.draws("最大風速"));
    storm.points[0].pressure=980;
    storm.points[0].wind=30;
    draw();
    assert(canvas.draws("中心気圧")&&canvas.draws("980 hPa"));
    assert(canvas.draws("最大風速")&&canvas.draws("30 m/s"));
    storm.points[0].pressure=storm.points[0].wind=-1;
  }
}

void disasterBannerLine() {
  using disaster::Reception;
  const std::string warning = "気象警報　大雨警報・洪水警報　監視地域で発表中";
  const std::string region = "大雨警報　土砂災害・浸水害　合成市沿岸部・山間部・川沿いの地域　ほか3件";
  const auto accent = rgb(0xb64c40);
  for (const bool vertical : {true, false}) {
    RecordingCanvas c(vertical ? 800 : 1280, vertical ? 1280 : 800);
    const int top = disaster::bannerTop(vertical);
    const auto checkText = [&](const std::string& summary, Reception reception, std::string_view expected) {
      c.fill({});
      disaster::drawBanner(c, accent, summary, reception);
      assert(c.lines.empty() && c.textCalls.size() == 2);
      const auto& first = c.textCalls[0];
      const auto& last = c.textCalls[1];
      assert(first.text.find("気象警報") == 0 && last.text == expected && last.rightAligned);
      assert(first.baseline == last.baseline && first.baseline - first.size >= top);
      assert(first.x + disaster::bannerTextAdvance(first.text, first.size) + 12 <=
             last.x - disaster::bannerTextAdvance(last.text, last.size));
    };
    for(const auto& summary:{warning,region}){
      c.fill({});
      disaster::drawBanner(c,accent,summary,Reception::Receiving);
      assert(c.textCalls.size()==1&&c.draws(summary)&&!c.lines.empty());
      const auto& text=c.textCalls.front();
      const int end=text.x+disaster::bannerTextAdvance(text.text,text.size);
      for(const auto& [from,to]:c.lines){
        assert(from.x>=end+12&&to.x>=end+12);
        assert(from.y>=top&&to.y>=top);
      }
    }
    checkText(warning, Reception::Disconnected, "速報 未接続・復旧待ち");
    checkText(warning + region + region, Reception::Disconnected, "未接続");
    checkText(warning + region + region, Reception::Subscribing, "購読中");
    c.fill({});
    disaster::drawBanner(c, accent, warning, Reception::Disabled);
    assert(c.lines.empty() && c.textCalls.size() == 1 && c.draws(warning));
  }
}

}  // namespace

int main() {
  earthquakeAlert();
  weatherWarning();
  earthquakeHistory();
  tsunamiBulletin();
  typhoonMapValues();
  disasterBannerLine();
}
