#include "ClassicHome.hpp"
#include "ClassicHomeModel.hpp"
#include "Diagnostic.hpp"
#include "ObservatoryIndoor.hpp"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <set>
using namespace pixovue;
struct Mock : Canvas {
  struct TextCall { int x, y, px; std::string value; };
  int w = 1280, h = 800, calls = 0, mapCalls = 0, lineCalls = 0, circleCalls = 0;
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
    ++circleCalls;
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
// Check the actual drawing calls. Text-only clipping checks cannot catch an
// icon painted on top of a signed temperature or the Celsius suffix.
struct WeatherBounds : Mock {
  int unitEnd=0,iconStart=10000;
  void text(int x,int y,int px,std::string_view value,Color color,bool right,bool center)override{
    Mock::text(x,y,px,value,color,right,center);
    if(value=="°C"&&y<365)unitEnd=x+home::advance(value,px);
  }
  void sample(int x,int y){
    if(y>140&&y<355&&x<(w==800?790:615))iconStart=std::min(iconStart,x);
  }
  void circle(Point p,int r,Color color)override{
    sample(p.x-r,p.y);Mock::circle(p,r,color);
  }
  void line(Point a,Point b,Color color,int thickness)override{
    sample(a.x-thickness,a.y);sample(b.x-thickness,b.y);
    Mock::line(a,b,color,thickness);
  }
  void rect(int x,int y,int width,int height,Color color)override{
    sample(x,y);Mock::rect(x,y,width,height,color);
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
    for(bool portrait:{false,true})for(float reading:{-19.8f,-32.f,0.f,42.1f}){
      WeatherBounds bounds;
      if(portrait){bounds.w=800;bounds.h=1280;}
      auto data=fixtureData();
      data.weatherCode=code;data.temperature=reading;data.weatherHumidity=100;
      observatory::weather(bounds,data,portrait,true);
      assert(bounds.unitEnd>0&&bounds.iconStart<10000&&bounds.iconStart>bounds.unitEnd);
    }
  }
  assert(weatherShapes.size() >= 25);
  c.shape = 0;
  weatherIcon(c, {200, 200}, 100, 0, false, rgb(0x142433));
  const auto sun = c.shape;
  c.shape = 0;
  weatherIcon(c, {200, 200}, 100, 0, true, rgb(0x142433));
  assert(c.shape != sun && weatherVisual(94).kind == WeatherKind::Unknown);
  auto fixture = fixtureData();
  const auto visible = [&](std::string_view fragment) {
    return std::any_of(c.texts.begin(), c.texts.end(), [fragment](const Mock::TextCall& call) {
      return call.value.find(fragment)!=std::string::npos;
    });
  };
  // 2026-12-31 13:41 JST. Missing hours keep their original slots.
  Data homeData{};
  homeData.nowEpoch=1798692060;
  homeData.time="13:41";homeData.trusted=true;homeData.minuteOfDay=13*60+41;
  homeData.location="合成北市";
  homeData.condition="晴れ";
  homeData.weatherCode=0;
  homeData.weatherValid=true;
  homeData.temperature=-12;
  homeData.weatherModelAt=homeData.nowEpoch-11*60;
  homeData.weatherFetchedAt=homeData.nowEpoch-6*60;
  const auto next=classic::nextHour(homeData.nowEpoch);
  homeData.weatherHours[0]={"", -12, 0, true, 0, next};
  homeData.weatherHours[1]={"", -11, 60, true, 0, next+2*3600};
  homeData.weatherHours[2]={"", -8, 80, true, 0, next+6*3600};
  homeData.weatherHours[3]={"", NAN, 80, true, 0, next+7*3600};
  const auto hours=classic::hourWindow(homeData);
  assert(hours[0] && !hours[1] && hours[2] && hours[6] && !hours[11]);
  const auto peak=classic::rainPeak(hours);
  assert(peak.count==4 && peak.index==6 && peak.value==80);
  assert(classic::hourLabel(homeData.nowEpoch,next+10*3600)=="翌0時");
  assert(classic::rainInterval(homeData.nowEpoch, next+6*3600)=="19〜20時");
  assert(classic::rainInterval(homeData.nowEpoch, next+10*3600)=="23〜翌0時");
  assert(classic::hourWindow(Data{})[0]==nullptr);

  c.texts.clear();
  assert(renderHome(c,SceneId::Weather,homeData));
  assert(visible("合成北市") && visible("晴れ") && visible("-12") && visible("°C"));
  assert(visible("13:30") && visible("13:35") && visible("19〜20時") && visible("取得分"));
  assert(visible("60%") && visible("80%") && !visible("北の風"));
  homeData.weatherHours[1].rainPct=homeData.weatherHours[2].rainPct=homeData.weatherHours[3].rainPct=0;
  assert(classic::rainPeak(classic::hourWindow(homeData)).index==0);
  c.texts.clear();
  assert(renderHome(c,SceneId::Weather,homeData));
  assert(visible("0%") && visible("表示期間内"));
  c.texts.clear();
  assert(renderHome(c,SceneId::Clock,homeData));
  assert(visible("14:00") && visible("15:00") && visible("16:00") && visible("17:00") && visible("予報なし"));
  assert(!visible("20:00"));
  auto evening=*hours[6];
  assert(classic::isNight(evening));
  evening.daylightKnown=evening.daylight=true;
  assert(!classic::isNight(evening));

  homeData.weatherLocation=home::locationFreshness(homeData.nowEpoch,homeData.nowEpoch-4*3600);
  c.texts.clear();
  assert(renderHome(c,SceneId::Weather,homeData));
  assert(visible("最終確認地点") && visible("現在地未確認") && visible("-12") && visible("13:30"));
  homeData.weatherLocation=home::locationFreshness(homeData.nowEpoch,homeData.nowEpoch-24*3600);
  c.texts.clear();
  assert(renderHome(c,SceneId::Weather,homeData));
  assert(visible("位置の再取得待ち") && !visible("-12") && !visible("合成北市"));
  homeData.weatherLocation={};
  homeData.location="非常に長い自治体名を使用した合成データの監視地域";
  c.texts.clear();
  assert(renderHome(c,SceneId::Weather,homeData));
  assert(visible(homeData.location));

  homeData.forecast[1]={"", "晴れ", 10, 10, true, 0, "2027-01-01", 70, 3};
  homeData.forecast[2]={"", "曇り", 9, -2, true, 3, "2027-01-02", 0, 2};
  homeData.weatherForecastDays=7;
  c.texts.clear();
  assert(renderHome(c,SceneId::Forecast,homeData));
  assert(visible("最低 〜 最高") && visible("今日の予報未取得") && visible("1/1") && visible("一部未取得"));
  homeData.forecast[0]={"", "雪", 16, 5, true, 71, "2026-12-31", 90, 5.1};
  c.texts.clear();
  assert(renderHome(c,SceneId::Forecast,homeData));
  assert(visible("90%") && visible("日較差 11°C") && !visible("今日の予報未取得"));

  for (auto& day:homeData.forecast) day=homeData.forecast[0];
  homeData.forecast[4].high=NAN;
  c.texts.clear();
  assert(renderHome(c,SceneId::Forecast,homeData)&&visible("一部未取得"));
  homeData.forecast[4].high=17;
  c.texts.clear();
  assert(renderHome(c,SceneId::Forecast,homeData)&&!visible("一部未取得"));

  Data indoor{};
  indoor.nowEpoch=homeData.nowEpoch;
  indoor.indoorObserved="13:40 観測";
  indoor.indoorValid=true;
  indoor.indoorTemperature=22.4f;
  indoor.humidityValid=true;
  indoor.humidity=53;
  indoor.indoorSeries.fill(NAN);
  indoor.indoorSeries[23]=22.4f;
  indoor.indoorTimes[23]=indoor.nowEpoch-60;
  indoor.indoorSeriesCount=24;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor));
  assert(visible("13:40") && visible("22.4") && visible("°C") && visible("53") && visible("%"));
  assert(visible("履歴を蓄積中"));
  indoor.indoorSeries.fill(NAN);
  indoor.indoorTimes.fill(0);
  indoor.indoorSeries[0]=21;
  indoor.indoorSeries[2]=21.5f;
  indoor.indoorSeries[10]=22;
  indoor.indoorTimes[0]=indoor.nowEpoch-4*3600;
  indoor.indoorTimes[2]=indoor.nowEpoch-3*3600-30*60;
  indoor.indoorTimes[10]=indoor.nowEpoch-3600;
  indoor.indoorSeriesCount=24;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor));
  assert(visible("22.4") && visible("53") && visible("屋外との比較は保留"));
  assert(visible("破線は未観測区間　・　欠測あり"));
  const auto latestTemperature = std::find_if(c.texts.begin(),c.texts.end(),[](const Mock::TextCall& call) {
    return call.value=="22.0";
  });
  assert(latestTemperature!=c.texts.end());
  const int latestPointX=746+(1198-746)*(indoor.indoorTimes[10]-(indoor.nowEpoch-6*3600))/21600;
  assert(latestTemperature->x==latestPointX-4);

  indoor.indoorComparison=home::ComparisonStatus::Ready;
  indoor.weatherValid=true;
  indoor.temperature=15.2f;
  indoor.indoorOutdoorDelta=8.4f;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor));
  assert(visible("+8.4°C") && visible("外気は Open-Meteo モデル値"));
  indoor.indoorOutdoorDelta=0;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor) && visible("0.0°C"));

  indoor.indoorComparison=home::ComparisonStatus::MissingWeather;
  indoor.indoorOutdoorDelta=-2;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor)&&visible("外気温未取得")&&!visible("-2.0°C"));
  indoor.indoorComparison=home::ComparisonStatus::ChangedSite;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor));
  assert(visible("地点が変わりました") && !visible("-2.0°C"));
  indoor.indoorComparison=home::ComparisonStatus::Ready;
  indoor.indoorStale=true;
  indoor.indoorObserved="13:40 旧データ";
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor));
  assert(visible("旧データ") && !visible("-2.0°C"));
  indoor.indoorStale=false;
  indoor.indoorObserved="13:40 観測";
  indoor.indoorValid=false;
  c.texts.clear();
  assert(renderHome(c,SceneId::Indoor,indoor));
  assert(visible("室温未取得") && visible("53") && !visible("0.0°C"));
  c.w=800;c.h=1280;c.texts.clear();
  observatory::indoor(c,indoor,true,false);
  assert(visible("室内環境") && visible("13:40") && visible("53") && visible("%"));
  c.w=1280;c.h=800;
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
    c.h = 800;
    for (unsigned i = 0; i < static_cast<unsigned>(SceneId::Night); ++i) {
      assert(renderHome(c, static_cast<SceneId>(i), fixture));
      assert(renderHome(c, static_cast<SceneId>(i), Data{}));
    }
    c.h = h;
    render(c, SceneId::Night, fixture, 1280, h);
    render(c, SceneId::Night, Data{}, 1280, h);
  }
  fixture.series.fill(123);
  fixture.seriesCount = 20;
  fixture.marketValid=true;fixture.marketValue=12345678.9;c.texts.clear();c.h=800;
  assert(renderHome(c,SceneId::Markets,fixture));
  const auto largeMarket=std::find_if(c.texts.begin(),c.texts.end(),[](const Mock::TextCall& call){return call.value=="12,345,678.90";});
  assert(largeMarket!=c.texts.end());
  Data trafficLocation{};
  trafficLocation.trafficOverviewValid=true;
  trafficLocation.trafficArea="現在地周辺";
  trafficLocation.traffic="渋滞\n現在地周辺";
  trafficLocation.trafficLocation=home::locationFreshness(0,0);
  c.texts.clear();
  assert(renderHome(c,SceneId::Traffic,trafficLocation));
  assert(!visible("現在地周辺") && visible("対象地点未確認"));
  trafficLocation.trafficLocation=home::locationFreshness(homeData.nowEpoch,homeData.nowEpoch-4*3600);
  c.texts.clear();
  assert(renderHome(c,SceneId::Traffic,trafficLocation));
  assert(!visible("現在地周辺") && visible("最終確認地点周辺"));
  trafficLocation.trafficLocation=home::locationFreshness(homeData.nowEpoch,homeData.nowEpoch-24*3600);
  c.texts.clear();
  render(c,SceneId::Traffic,trafficLocation);
  assert(!visible("個別の交通事象") && visible("位置の再取得待ち"));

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
  const auto assertTrafficTextVisible = [&](int width, int height, int px) {
    c.w = width;
    c.h = height;
    c.texts.clear();
    render(c, SceneId::Traffic, fixture, width, height);
    assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
      return call.value == "個別の交通事象";
    }));
    assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
      return call.value == "首都高速中央環状線";
    }));
    assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
      return call.value == "事象の詳細";
    }));
    assert(std::any_of(c.texts.begin(), c.texts.end(), [&](const Mock::TextCall& call) {
      return call.px == px && call.x == (width==1280?756:80) && call.y + px <= height;
    }));
  };
  assertTrafficTextVisible(1280, 800, 25);
  assertTrafficTextVisible(1280, 720, 25);
  assertTrafficTextVisible(800, 480, 12);
  const std::string maxBoundPlace(32, 'x');
  const std::string maxBoundJapanese = [] {
    std::string value;
    for (int i = 0; i < 32; ++i) value += "東";
    return value;
  }();
  fixture.traffic = "渋滞　常磐道 " + maxBoundPlace + "\n" + maxBoundJapanese + " → " + maxBoundJapanese +
                    "\n遅延 99分　影響 45.6 km\n12/23 23:59 確認";
  assertTrafficTextVisible(1280, 800, 25);
  assertTrafficTextVisible(1280, 720, 25);
  assertTrafficTextVisible(800, 480, 12);
  c.w = 1280;
  c.h = 800;
  c.texts.clear();
  render(c, SceneId::Traffic, fixture, 1280, 800, true);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "個別の交通事象";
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
  fixture.series[2] = NAN;
  assert(renderHome(c, SceneId::Markets, fixture));
  auto png = std::make_shared<std::array<uint8_t, 8>>();
  fixture.journeyMap = std::shared_ptr<const uint8_t>(png, png->data());
  fixture.journeyMapSize = 8;
  fixture.journeyMapId = "map-1";
  fixture.journeyRouteStatus = "available";
  fixture.journeyDistanceValid = true;
  fixture.journeyDistanceKm = 12.4;
  c.h = 800;
  const int linesBeforeMap = c.lineCalls;
  assert(renderHome(c, SceneId::Journey, fixture));
  assert(c.mapCalls == 1 && c.lineCalls > linesBeforeMap);
  fixture.journeyPath = {{500, 500}};
  const int linesBeforeSingleton = c.lineCalls;
  const int circlesBeforeSingleton = c.circleCalls;
  assert(renderHome(c, SceneId::Journey, fixture));
  assert(c.lineCalls == linesBeforeSingleton && c.circleCalls == circlesBeforeSingleton + 1);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "表示中";
  }));
  fixture.journeyPath.clear();
  const int linesBeforeEmpty = c.lineCalls;
  assert(renderHome(c, SceneId::Journey, fixture));
  assert(c.mapCalls == 3 && c.lineCalls == linesBeforeEmpty); // The main view keeps its divider without a route.
  fixture.journeyRouteStatus = "insufficient";
  c.texts.clear();
  assert(renderHome(c, SceneId::Journey, fixture));
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "表示できる移動区間なし";
  }));
  assert(std::none_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value.find("プライバシー保護") != std::string::npos;
  }));
  fixture.journeyRouteStatus.clear();
  c.texts.clear();
  assert(renderHome(c, SceneId::Journey, fixture));
  fixture.journeyMap.reset();
  c.mapAvailable = false;
  const int linesBeforeFallback = c.lineCalls;
  const int mapsBeforeFallback = c.mapCalls;
  c.h = 800;
  assert(renderHome(c, SceneId::Journey, fixture));
  assert(c.mapCalls == mapsBeforeFallback && c.lineCalls == linesBeforeFallback);
  assert(std::any_of(c.texts.begin(), c.texts.end(), [](const Mock::TextCall& call) {
    return call.value == "地図未取得";
  }));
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
