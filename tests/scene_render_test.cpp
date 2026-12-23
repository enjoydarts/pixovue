#include "SceneRender.hpp"
#include "DailyRender.hpp"
#include <cassert>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace pixovue;

class RecordingCanvas final : public Canvas {
 public:
  std::vector<std::string> labels;
  void fill(Color) override {}
  void rect(int x,int y,int w,int h,Color) override {
    assert(x>=0&&y>=0&&w>=0&&h>=0&&x+w<=1280&&y+h<=800);
  }
  void line(Point,Point,Color,int) override {}
  void circle(Point,int,Color) override {}
  void text(int,int,int,std::string_view value,Color,bool,bool) override { labels.emplace_back(value); }
  bool contains(std::string_view value) const {
    for(const auto& label:labels) if(label.find(value)!=std::string::npos)return true;
    return false;
  }
};

int main() {
  using namespace scenerender;
  constexpr int64_t now=1798005600;
  const equalearth::Viewport projection(824,412);
  for(double latitude:{-90.0,-60.0,-23.4,0.0,36.2,60.0,90.0}){
    const auto projected=equalearth::atLatitude(latitude);
    const auto inverted=equalearth::atNorthing(projected.north);
    assert(std::abs(inverted.latitude-latitude)<0.00001);
    assert(std::abs(inverted.longitudeScale-projected.longitudeScale)<1e-9);
  }
  const auto reference=equalearth::atLatitude(47);
  // PROJ's documented spherical example at 122° E, 47° N.
  assert(std::abs(reference.longitudeScale*122*equalearth::radians-1.55)<0.01);
  assert(std::abs(reference.north-0.89)<0.01);
  assert(projection.x(equalearth::atLatitude(70),180)<projection.x(equalearth::atLatitude(0),180));
  assert(std::strcmp(aqiLabel(50),"良好")==0&&std::strcmp(aqiLabel(51),"中程度")==0);
  assert(std::strcmp(aqiLabel(100),"中程度")==0&&std::strcmp(aqiLabel(101),"敏感な人には注意")==0);
  assert(std::strcmp(aqiLabel(150),"敏感な人には注意")==0&&std::strcmp(aqiLabel(151),"不健康")==0);
  assert(std::strcmp(aqiLabel(200),"不健康")==0&&std::strcmp(aqiLabel(201),"非常に不健康")==0);
  assert(std::strcmp(aqiLabel(300),"非常に不健康")==0&&std::strcmp(aqiLabel(301),"危険")==0);
  scenedata::Earth events{};
  events.meta.available=true;events.meta.fetchedAt=now;events.count=2;events.total=2;
  auto& event=events.events[0];std::strcpy(event.title,"Synthetic wildfire");std::strcpy(event.category,"wildfires");
  event.latitude=36;event.longitude=139;event.latitudeValid=event.longitudeValid=true;event.observedAt=now-60;
  std::strcpy(events.events[1].category,"volcanoes");
  EarthUi eu;
  const Point marker=project(earthMap,event.latitude,event.longitude);
  assert(touchEarth(events,eu,marker.x,marker.y)&&eu.selected==0);
  assert(touchEarth(events,eu,450,725)&&eu.view==1);
  assert(touchEarth(events,eu,1000,725)&&eu.view==2);
  assert(!touchEarth(events,eu,500,300));
  eu={};
  RecordingCanvas earthCanvas;
  earth(earthCanvas,events,eu,now,true);
  assert(earthCanvas.contains("Synthetic wildfire")&&earthCanvas.contains("EONET"));
  RecordingCanvas expired;
  earth(expired,events,eu,now+86401,false);
  assert(expired.contains("自然現象データ未取得")&&!expired.contains("Synthetic wildfire"));
  RecordingCanvas imageMissing;
  eu.view=1;earth(imageMissing,events,eu,now,true);
  assert(imageMissing.contains("衛星画像未取得"));
  scenedata::AirQuality aq{};
  aq.meta.available=true;aq.meta.fetchedAt=now;aq.validAt=now;aq.aqiValid=true;aq.aqiUs=101;
  AirUi au;assert(touchAir(au,600,720)&&au.metric==1);assert(!touchAir(au,20,100));
  RecordingCanvas airCanvas;
  air(airCanvas,aq,au,now,true);
  assert(airCanvas.contains("敏感な人には注意")&&airCanvas.contains("モデル"));
  RecordingCanvas airExpired;
  air(airExpired,aq,au,now+3600,true);
  assert(airExpired.contains("現在値未取得"));
  const ChartPoint points[]={{now-60,0,true,false},{now,1e-6f,true,false},{now+60,2e-6f,true,true}};
  RecordingCanvas graph;
  chart(graph,palette(true),{0,0,600,280},points,3,now,-9,-3,rgb(0xffffff),true);
  assert(graph.contains("10^"));
  scenedata::SpaceWeather sw{};
  SpaceUi spaceUi;assert(touchSpace(spaceUi,1000,725)&&spaceUi.view==1);
  RecordingCanvas auroraMissing;
  space(auroraMissing,sw,spaceUi,now,false);
  assert(auroraMissing.contains("予測データなし"));
  assert(polarPoint({320,320},200,true,90,0).x==320);
  assert(polarPoint({320,320},200,false,-90,0).y==320);

  auto railway=std::make_unique<dailydata::Railway>();
  railway->region.pageCount=3;railway->region.routeCount=1;
  std::strcpy(railway->region.routes[0].routeName,"合成鉄道本線");
  daily_render::RailUi railUi;railUi.view=1;
  assert(daily_render::touchRailway(*railway,railUi,100,180)&&railUi.selected==0);
  assert(daily_render::touchRailway(*railway,railUi,100,670)&&railUi.favoriteToggle);
  assert(daily_render::touchRailway(*railway,railUi,1190,670)&&railUi.page==1&&railUi.selected==-1);
  RecordingCanvas waiting;
  daily_render::railway(waiting,*railway,railUi,now,false);
  assert(waiting.contains("路線一覧を取得中")&&!waiting.contains("合成鉄道本線"));
  railway->region.page=1;
  RecordingCanvas railPage;
  daily_render::railway(railPage,*railway,railUi,now,true);
  assert(railPage.contains("合成鉄道本線"));

  auto fuel=std::make_unique<dailydata::FuelPrices>();
  fuel->meta.expiresAt=now-1;
  fuel->productCount=1;fuel->products[0].product=dailydata::FuelKind::Regular;
  fuel->products[0].value=171;fuel->products[0].valueValid=true;
  std::strcpy(fuel->products[0].unit,"円/L");
  daily_render::FuelUi fuelUi;
  RecordingCanvas fuelCanvas;
  daily_render::fuelPrices(fuelCanvas,*fuel,fuelUi,now,false);
  assert(fuelCanvas.contains("171.0")&&fuelCanvas.contains("旧情報"));
  assert(daily_render::touchFuel(fuelUi,1050,356)&&fuelUi.product==3);
  assert(daily_render::touchFuel(fuelUi,875,415)&&fuelUi.period==0);

  auto costData=std::make_unique<dailydata::CostOfLiving>();
  costData->cardCount=1;auto& card=costData->cards[0];card.frequency=dailydata::Frequency::Daily;
  std::strcpy(card.itemLabel,"合成野菜");std::strcpy(card.geographyLabel,"合成卸売市場");
  daily_render::CostUi costUi;
  RecordingCanvas costCanvas;
  daily_render::cost(costCanvas,*costData,costUi,now,true);
  assert(costCanvas.contains("日次")&&costCanvas.contains("合成卸売市場"));
  assert(daily_render::touchCost(*costData,costUi,100,200)&&costUi.view==1);
  assert(daily_render::touchCost(*costData,costUi,870,310)&&costUi.period==0);
  assert(std::strcmp(daily_render::wbgtLabel(24.9),"注意")==0);
  assert(std::strcmp(daily_render::wbgtLabel(25),"警戒")==0);
  assert(std::strcmp(daily_render::wbgtLabel(28),"厳重警戒")==0);
  assert(std::strcmp(daily_render::wbgtLabel(31),"危険")==0);
}
