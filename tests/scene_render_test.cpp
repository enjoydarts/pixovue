#include "SceneRender.hpp"
#include <cassert>
#include <cstring>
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
}
