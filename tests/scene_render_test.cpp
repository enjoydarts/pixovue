#include "SceneRender.hpp"
#include "DailyRender.hpp"
#include "DisasterRender.hpp"
#include "SmoothFont.hpp"
#include <algorithm>
#include <cassert>
#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace pixovue;

class RecordingCanvas final : public Canvas {
 public:
  struct TextRecord { int x,y,size; Color color; std::string value; bool right; };
  std::vector<std::string> labels;
  std::vector<TextRecord> texts;
  std::vector<std::array<int,4>> rectangles;
  bool mapPngSucceeds=false;
  int mapPngCalls=0,lineCount=0;
  std::array<int,4> cache{};
  void captureCachedRegion(uint64_t,int x,int y,int w,int h) override {cache={x,y,w,h};}
  void fill(Color) override {}
  void rect(int x,int y,int w,int h,Color) override {
    assert(x>=0&&y>=0&&w>=0&&h>=0&&x+w<=1280&&y+h<=800);
    rectangles.push_back({x,y,w,h});
  }
  void alphaRect(int x,int y,int w,int h,Color color,uint8_t) override {rect(x,y,w,h,color);}
  bool hasButton(int x,int y,int w,int h) const {
    return h>=44 && (hasRect(x,y,w,1)||hasRect(x,y,w,3));
  }
  void line(Point,Point,Color,int) override {++lineCount;}
  void circle(Point,int,Color) override {}
  void text(int x,int y,int size,std::string_view value,Color color,bool right,bool) override {
    labels.emplace_back(value);texts.push_back({x,y,size,color,std::string(value),right});
  }
  bool mapPng(int x,int y,int w,int h,const uint8_t*,size_t) override {assert(w==h&&w<=704&&x>=0&&y>=0&&x+w<=1280&&y+h<=800);++mapPngCalls;return mapPngSucceeds;}
  bool contains(std::string_view value) const {
    for(const auto& label:labels) if(label.find(value)!=std::string::npos)return true;
    return false;
  }
  bool hasRect(int x,int y,int w,int h) const {
    for(const auto& r:rectangles)if(r==std::array<int,4>{x,y,w,h})return true;
    return false;
  }
  bool hasTextAt(std::string_view value,int y) const {
    for(const auto& row:texts)if(row.y==y&&row.value.find(value)!=std::string::npos)return true;
    return false;
  }
};

int main() {
  using namespace scenerender;
  using disaster_render::BulletinCoverage;
  using disaster_render::tsunamiStatusText;
  using disaster_render::weatherStatusText;
  assert(tsunamiStatusText(BulletinCoverage::Complete, false) == "津波警報・注意報 発表なし");
  assert(tsunamiStatusText(BulletinCoverage::Partial, false) == "確認範囲では発表なし・一部未確認");
  assert(tsunamiStatusText(BulletinCoverage::Unavailable, false) == "最新情報未取得");
  assert(tsunamiStatusText(BulletinCoverage::Complete, true) == "津波警報・注意報 発表中");
  assert(tsunamiStatusText(BulletinCoverage::Partial, true) == "発表あり・一部未確認");
  assert(tsunamiStatusText(BulletinCoverage::Unavailable, true) == "最終確認時の発表");
  assert(weatherStatusText(true, false, false, false) == "気象警報・注意報 発表なし");
  assert(weatherStatusText(true, true, false, false) == "確認範囲では発表なし・一部未確認");
  assert(weatherStatusText(false, false, false, false) == "気象警報・注意報 最新情報未取得");
  assert(weatherStatusText(true, false, true, true) == "気象警報 発表中");
  assert(weatherStatusText(true, false, true, false) == "気象注意報 発表中");
  assert(weatherStatusText(false, false, true, true) == "気象警報 最終確認時の発表");
  constexpr int64_t now=1798005600;
  const Rect firstTab=rowButton(tabs,0,3),lastTab=rowButton(tabs,2,3);
  assert(firstTab.x==32&&lastTab.x+lastTab.w==1248);
  assert(tabAt(32,704,3)==0&&tabAt(434,704,3)==-1&&tabAt(1247,704,3)==2&&tabAt(1248,704,3)==-1);
  for(const std::string& label:{std::string(48,'W'),std::string("生鮮食品及びエネルギーを除く総合指数の長い表示サンプル"),std::string("長い Latin WM blend with Japanese 表示サンプル")}){
    const auto fitted=fitText(label,128);
    const auto measured=aa::SmoothFont::measureScaled(fitted.value,fitted.size,aa::SmoothFont::kUiSize);
    assert(measured.complete?measured.advance<=108:conservativeTextAdvance(fitted.value,fitted.size)<=108);
    assert(fitted.size>=16&&fitted.value.size()<=label.size());
  }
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
  static_assert(earthMap.x+earthMap.w<eventList.x&&earthMap.w==2*earthMap.h);
  const auto secondCategory=rowButton(categoryRow,1,6);
  EarthUi categoryUi;assert(!touchEarth(events,categoryUi,secondCategory.x-1,580));
  assert(touchEarth(events,categoryUi,secondCategory.x,580)&&categoryUi.category==1);
  const Point marker=project(earthMap,event.latitude,event.longitude);
  assert(touchEarth(events,eu,marker.x,marker.y)&&eu.selected==0);
  assert(!touchEarth(events,eu,450,725)&&eu.view==0);
  assert(!touchEarth(events,eu,500,300));
  eu={};
  RecordingCanvas earthCanvas;
  earth(earthCanvas,events,eu,now,true);
  assert(earthCanvas.contains("Synthetic wildfire")&&earthCanvas.contains("EONET"));
  static_assert(satelliteFrame(false,false).w==1184&&satelliteFrame(false,false).h==520);
  static_assert(satelliteFrame(true,false).w==704&&satelliteFrame(true,false).h==840);
  for(bool vertical:{false,true}){
    const auto all=satelliteFrame(vertical,true);
    assert(all.w==all.h&&all.x*2+all.w==(vertical?800:1280));
    assert(!satelliteFrame(vertical,false).contains(47,188));
  }
  auto pages=events;pages.count=4;pages.events[3]=event;pages.events[3].longitude=-101;
  const auto distant=project(earthMap,event.latitude,-101);
  assert(touchEarth(pages,eu,distant.x,distant.y)&&eu.page==1&&eu.selected==3);
  assert(touchEarth(pages,eu,nextEvents.x,nextEvents.y)&&eu.page==0&&eu.selected==-1);
  assert(touchEarth(pages,eu,previousEvents.x,previousEvents.y)&&eu.page==1&&eu.selected==-1);
  assert(touchEarth(pages,eu,previousEvents.x,previousEvents.y)&&eu.page==0);
  assert(touchEarth(pages,eu,eventList.x,eventList.y+84)&&eu.selected==1);
  eu={};
  assert(earthHomeActionAt(200,580)==0&&earthHomeActionAt(1100,634)==0);
  assert(earthHomeActionAt(100,648)==-1&&earthHomeActionAt(100,705)==-1);
  for(int i=0;i<3;++i){
    const auto button=observatory::detailAction(false,i);
    assert(earthHomeActionAt(button.x,button.y)==i+1);
    assert(earthHomeActionAt(button.x+button.w-1,button.y+button.h-1)==i+1);
  }
  RecordingCanvas earthHomeCanvas;earthHome(earthHomeCanvas,events,eu,now,false);
  assert(earthHomeCanvas.contains("地球観測")&&earthHomeCanvas.contains("公開事象"));
  assert((earthHomeCanvas.cache==std::array<int,4>{48,165,760,470}));
  assert(earthHomeMap.w==760&&earthHomeMap.h==470&&earthHomeMap.y+earthHomeMap.h<649);
  RecordingCanvas expired;
  earth(expired,events,eu,now+86401,false);
  assert(expired.contains("自然現象データ未取得")&&!expired.contains("Synthetic wildfire"));
  RecordingCanvas imageMissing;
  eu.view=1;earthHome(imageMissing,events,eu,now,true);
  assert(imageMissing.contains("画像未取得"));
  assert(imageMissing.contains("観測時刻")&&imageMissing.contains("未確認")&&imageMissing.contains("ひまわり"));
  scenedata::Satellite satellite{};satellite.available=true;satellite.observedAt=now-60;satellite.expiresAt=now+3600;
  events.satellite=satellite;
  assert(satelliteImageState(satellite,now,false,false)==SatelliteImageState::Loading);
  assert(satelliteImageState(satellite,now,true,false)==SatelliteImageState::DisplayFailed);
  assert(satelliteImageState(satellite,now,true,true)==SatelliteImageState::Current);
  satellite.observedAt=now-5401;
  assert(satelliteImageState(satellite,now,true,true)==SatelliteImageState::Past);
  satellite.expiresAt=now-1;
  events.satellite=satellite;
  assert(satelliteImageState(satellite,now,true,true)==SatelliteImageState::Unavailable);
  satellite.observedAt=now-60;satellite.expiresAt=now+3600;events.satellite=satellite;
  const uint8_t imageBytes[]={0x89,0x50,0x4e,0x47};
  RecordingCanvas satelliteLoading;earthHome(satelliteLoading,events,eu,now,false);
  assert(satelliteLoading.contains("衛星画像を取得中")&&!satelliteLoading.contains("画像表示中"));
  assert(satelliteLoading.mapPngCalls==0);
  RecordingCanvas satelliteBroken;satelliteBroken.mapPngSucceeds=false;
  earthHome(satelliteBroken,events,eu,now,false,imageBytes,sizeof imageBytes);
  assert(satelliteBroken.contains("画像を表示できません")&&!satelliteBroken.contains("画像表示中"));
  assert(satelliteBroken.mapPngCalls==1);
  RecordingCanvas satelliteShown;satelliteShown.mapPngSucceeds=true;
  earthHome(satelliteShown,events,eu,now,false,imageBytes,sizeof imageBytes);
  assert(!satelliteShown.contains("画像表示中")&&!satelliteShown.contains("画像を取得中"));
  assert(satelliteShown.contains("アジア・西太平洋")&&!satelliteShown.contains("日本周辺"));
  assert(satelliteShown.contains("観測時刻")&&satelliteShown.contains("NASA GIBS"));
  assert(satelliteShown.mapPngCalls==1);
  satellite.japanRegion=true;
  events.satellite=satellite;
  RecordingCanvas japanSatelliteShown;japanSatelliteShown.mapPngSucceeds=true;
  earthHome(japanSatelliteShown,events,eu,now,false,imageBytes,sizeof imageBytes);
  assert(japanSatelliteShown.contains("日本周辺")&&!japanSatelliteShown.contains("アジア・西太平洋"));
  assert(japanSatelliteShown.contains("観測時刻")&&japanSatelliteShown.mapPngCalls==1);
  satellite.expiresAt=now-1;events.satellite=satellite;
  RecordingCanvas satelliteExpired;
  earthHome(satelliteExpired,events,eu,now,false,imageBytes,sizeof imageBytes);
  assert(satelliteExpired.contains("衛星画像の有効期限切れ")&&satelliteExpired.mapPngCalls==0);
  EarthUi dayUi;dayUi.view=2;RecordingCanvas dayNight;
  earthHome(dayNight,events,dayUi,now,true);
  assert(dayNight.contains("昼夜境界")&&dayNight.contains("太陽直下点"));
  assert(dayNight.contains("太陽位置から算出")&&dayNight.contains("Equal Earth"));
  scenedata::AirQuality aq{};
  const auto slot=home::hourStart(now);
  aq.meta.available=true;
  aq.meta.fetchedAt=now;
  aq.meta.expiresAt=now+3600;
  aq.validAt=slot;
  aq.locationAt=now-32*60;
  std::strcpy(aq.location,"合成地点");
  aq.aqiValid=true;
  aq.aqiUs=101;
  AirUi au;assert(touchAir(au,600,720)&&au.metric==1);assert(!touchAir(au,20,100));
  RecordingCanvas airCanvas;
  air(airCanvas,aq,au,now,true);
  assert(airCanvas.contains("敏感な人には注意")&&airCanvas.contains("モデル")&&airCanvas.contains("現在の米国 AQI"));
  const auto aqiNumber=std::find_if(airCanvas.texts.begin(),airCanvas.texts.end(),[](const auto& row){return row.value=="101";});
  const auto aqiInk=palette(true).ink;
  assert(aqiNumber!=airCanvas.texts.end()&&aqiNumber->color.r==aqiInk.r&&aqiNumber->color.g==aqiInk.g&&aqiNumber->color.b==aqiInk.b);
  RecordingCanvas airMissing;
  air(airMissing,aq,au,now+3600,true);
  assert(airMissing.contains("現在値未取得"));
  RecordingCanvas airHomeCanvas;airHome(airHomeCanvas,aq,au,now,false);
  assert(airHomeCanvas.contains("101")&&airHomeCanvas.contains("敏感な人には注意")&&airHomeCanvas.contains("PM2.5")&&airHomeCanvas.contains("予報データ未取得"));
  assert(airHomeCanvas.contains("位置更新 32分前"));
  aq.count=4;
  aq.hourly[0]={slot,0,7.1f,0,true,true,false,48.0f,0,0,0,true};
  aq.hourly[1]={slot+3600,126,46.1f,0,true,true,false,59.1f,0,0,0,true};
  aq.hourly[2]={slot+7200,0,0,0,false,false,false};
  aq.hourly[3]={slot+10800,500,0,0,true,false,false};
  assert(airCurrent(aq,now).aqiValid&&airCurrent(aq,now).aqiUs==0);
  assert(airCurrent(aq,slot+3600).aqiUs==126&&airCurrent(aq,slot+3600).ozone>59.0f);
  assert(airHomeMetric(aq,now,0)==0&&airHomeMetric(aq,now,1)==1&&airHomeMetric(aq,now,2)==-1&&airHomeMetric(aq,now,3)==-1);
  assert(home::detailRegionAt(SceneId::AirQuality,318,525)==-1);
  assert(home::detailRegionAt(SceneId::AirQuality,325,525)==2);
  RecordingCanvas partial;
  airHome(partial,aq,au,slot+3600,true,true);
  assert(partial.hasTextAt("126",349)&&partial.contains("500")&&partial.contains("欠測あり"));
  assert(partial.contains("オゾン")&&partial.contains("59.1")&&partial.hasTextAt("CAMS Global",739));
  assert(partial.lineCount>0); // Forecast grid
  RecordingCanvas fineDust;
  air(fineDust,aq,{1},slot+3600,true);
  assert(fineDust.hasTextAt("46.1",349)&&fineDust.contains("PM2.5")&&!fineDust.hasTextAt("126",349));
  aq.hourly[1].pm10Valid=true;aq.hourly[1].pm10=60;
  RecordingCanvas dust;
  air(dust,aq,{2},slot+3600,true);
  assert(dust.hasTextAt("60.0",349)&&dust.contains("PM10"));
  aq.meta.expiresAt=slot+3*3600;
  RecordingCanvas forecastOnly;
  airHome(forecastOnly,aq,au,slot+7200,true);
  assert(forecastOnly.hasTextAt("--",349)&&forecastOnly.contains("現在値未取得")&&forecastOnly.contains("500"));
  assert(airHomeMetric(aq,slot+7200,0)==0);
  RecordingCanvas staleAirHome;
  airHome(staleAirHome,aq,au,slot+3*3600+1,false);
  assert(staleAirHome.contains("データが古いため未表示")&&!staleAirHome.contains("500"));
  assert(airHomeMetric(aq,slot+3*3600+1,0)==-1);
  aq.locationAt=now-24*3600;
  RecordingCanvas oldAirPlace;
  airHome(oldAirPlace,aq,au,now,false);
  assert(oldAirPlace.contains("地点を再取得待ち")&&!oldAirPlace.contains("合成地点"));
  assert(!airCurrent(aq,now).aqiValid&&airHomeMetric(aq,now,0)==-1);
  const ChartPoint points[]={{now-60,0,true,false},{now,1e-6f,true,false},{now+60,2e-6f,true,true}};
  RecordingCanvas graph;
  chart(graph,palette(true),{0,0,600,280},points,3,now,-9,-3,rgb(0xffffff),true);
  assert(graph.contains("10^"));
  scenedata::SpaceWeather sw{};
  SpaceUi spaceUi;assert(touchSpace(spaceUi,400,725)&&spaceUi.view==1);
  RecordingCanvas auroraMissing;
  space(auroraMissing,sw,spaceUi,now,false);
  assert(auroraMissing.contains("予測データなし")&&auroraMissing.contains("Kp・X線")&&auroraMissing.contains("オーロラ"));
  sw.auroraValid=true;sw.auroraAt=now;sw.auroraRows=1;sw.auroraColumns=2;
  sw.aurora[0]=255;sw.aurora[1]=74;
  RecordingCanvas forecast;space(forecast,sw,spaceUi,now,false);
  assert(forecast.contains("74")&&forecast.contains("%")&&!forecast.contains("255"));
  sw.aurora[1]=255;
  RecordingCanvas missingCells;space(missingCells,sw,spaceUi,now,false);
  assert(missingCells.contains("予測データなし"));
  RecordingCanvas spaceHomeCanvas;spaceHome(spaceHomeCanvas,sw,spaceUi,now,false);
  assert(spaceHomeCanvas.contains("現況未確認")&&spaceHomeCanvas.contains("太陽風速度")&&
         spaceHomeCanvas.contains("磁場 Bz")&&spaceHomeCanvas.contains("陽子フラックス")&&
         spaceHomeCanvas.contains("履歴未取得"));
  using spacehome::DetailTarget;
  using spacehome::Family;
  const DetailTarget rowTargets[]={DetailTarget::Flare,DetailTarget::Geomagnetic,DetailTarget::Radio,
                                   DetailTarget::Radiation,DetailTarget::Ionosphere};
  for(int i=0;i<5;++i) {
    assert(spacehome::detailAt(Family::Flare,900,165+70*i)==rowTargets[i]);
    assert(spacehome::detailAt(Family::Radiation,900,165+70*i)==rowTargets[i]);
  }
  assert(spacehome::detailAt(Family::Radio,120,460)==DetailTarget::Radio);
  assert(spacehome::detailAt(Family::Geomagnetic,200,600)==DetailTarget::Wind);
  assert(spacehome::detailAt(Family::Geomagnetic,575,600)==DetailTarget::Magnetic);
  assert(spacehome::detailAt(Family::Geomagnetic,960,600)==DetailTarget::None);
  assert(spacehome::detailAt(Family::Geomagnetic,1090,742)==DetailTarget::AlertsHistory);
  assert(spacehome::detailAt(Family::Geomagnetic,1100,70)==DetailTarget::None);
  assert(spacehome::detailAt(Family::Geomagnetic,false,120,460)==DetailTarget::None);
  assert(spacehome::detailAt(Family::Geomagnetic,true,true,900,600)==DetailTarget::Radiation);
  assert(spacehome::detailAt(Family::Geomagnetic,true,false,900,600)==DetailTarget::None);
  spacehome::Model hitModel{};
  hitModel.primary.family=Family::Geomagnetic;hitModel.primary.state=spacehome::ValueState::Current;
  const Family allFamilies[]={Family::Flare,Family::Geomagnetic,Family::Radio,Family::Radiation,Family::Ionosphere};
  for(size_t i=0;i<std::size(hitModel.rows);++i){hitModel.rows[i].family=allFamilies[i];hitModel.rows[i].state=spacehome::ValueState::Current;}
  for(auto& item:hitModel.auxiliary)item.state=spacehome::ValueState::Current;
  assert(spacehome::detailAt(hitModel,200,300)==DetailTarget::Geomagnetic);
  const DetailTarget metricTargets[]={DetailTarget::Flare,DetailTarget::Wind,DetailTarget::Magnetic,DetailTarget::Radiation};
  for(size_t i=0;i<spacehome::observatoryMetrics.size();++i){
    const auto r=spacehome::observatoryMetrics[i];
    assert(spacehome::detailAt(hitModel,r.x+r.w/2,r.y+r.h/2)==metricTargets[i]);
  }
  const DetailTarget compactTargets[]={DetailTarget::Radio,DetailTarget::Geomagnetic,DetailTarget::Ionosphere};
  for(size_t i=0;i<spacehome::observatoryOtherRows.size();++i){
    const auto r=spacehome::observatoryOtherRows[i];
    assert(spacehome::detailAt(hitModel,r.x+r.w/2,r.y+r.h/2)==compactTargets[i]);
  }
  assert(spacehome::detailAt(hitModel,spacehome::observatoryNav[1].x+10,670)==DetailTarget::Aurora);
  assert(spacehome::detailAt(hitModel,spacehome::observatoryNav[2].x+10,670)==DetailTarget::AlertsHistory);
  spacehome::Focus spaceFocus{};
  const auto missingHome=spacehome::select(sw,nullptr,spacealert::Coverage::Unknown,now,0,spaceFocus);
  RecordingCanvas spaceBody;
  spacehome::renderContent(spaceBody,missingHome,false,true);
  assert(!spaceBody.contains("宇宙天気")&&spaceBody.hasTextAt("NOAA SWPC",739));
  for(const auto& record:spaceBody.texts)assert(record.y>=spacehome::bodyRegion.y&&record.y<=739);
  auto xrayHome=missingHome;
  xrayHome.primary.family=Family::Flare;
  xrayHome.trendCount=5;
  xrayHome.trend[0]={now-8*3600,2e-6f,true,false};
  xrayHome.trend[1]={now-7*3600,3e-6f,true,false};
  xrayHome.trend[2]={now-3*3600,1e-5f,true,false};
  xrayHome.trend[3]={now-2*3600,0,true,false};
  xrayHome.trend[4]={now-3600,2e-5f,true,false};
  RecordingCanvas xrayTrend;
  spacehome::trend(xrayTrend,xrayHome);
  assert(xrayTrend.lineCount>1&&xrayTrend.contains("X線の推移 / 24時間"));
  assert(setSpaceDetail(spaceUi,DetailTarget::Wind)&&spaceUi.observation==SpaceObservation::Solar);
  RecordingCanvas solarDetail;space(solarDetail,sw,spaceUi,now,false);
  assert(solarDetail.contains("過去24時間")&&solarDetail.contains("太陽風速度"));
  assert(setSpaceDetail(spaceUi,DetailTarget::Magnetic)&&spaceUi.observation==SpaceObservation::Geomagnetic);
  RecordingCanvas magneticDetail;space(magneticDetail,sw,spaceUi,now,false);
  assert(magneticDetail.contains("過去48時間")&&magneticDetail.contains("惑星間磁場"));
  assert(setSpaceDetail(spaceUi,DetailTarget::Radiation)&&spaceUi.observation==SpaceObservation::Radiation);
  RecordingCanvas radiationDetail;space(radiationDetail,sw,spaceUi,now,false);
  assert(radiationDetail.contains("観測履歴未取得")&&radiationDetail.contains("速報・履歴"));
  auto protonSpace=sw;protonSpace.meta.available=true;protonSpace.meta.stale=false;protonSpace.protonValid=true;
  protonSpace.protonPfu=0;protonSpace.protonObservedAt=now;protonSpace.protonHistoryCount=3;
  protonSpace.protonHistory[0]={now-7200,0,true};protonSpace.protonHistory[1]={now-3600,2.5f,true};
  protonSpace.protonHistory[2]={now,5.0f,true};
  RecordingCanvas measuredRadiation;space(measuredRadiation,protonSpace,spaceUi,now,false);
  assert(!measuredRadiation.contains("観測履歴未取得"));
  assert(measuredRadiation.contains("0.0"));
  assert(measuredRadiation.lineCount>=6);  // logarithmic grid and a valid positive-PFU segment
  assert(setSpaceDetail(spaceUi,DetailTarget::Ionosphere)&&spaceUi.view==4);
  assert(setSpaceDetail(spaceUi,DetailTarget::Aurora)&&spaceUi.view==1);
  assert(setSpaceDetail(spaceUi,DetailTarget::AlertsHistory)&&spaceUi.view==3);
  spacealert::Snapshot spaceAlerts{};
  spaceAlerts.valid=true;
  spaceAlerts.synthetic=true;
  spaceAlerts.coverage=spacealert::Coverage::Partial;
  spaceAlerts.snapshotAt=now-120;
  spaceAlerts.activeCount=1;
  spaceAlerts.active[0].family[0]='f';
  std::strcpy(spaceAlerts.active[0].summaryJa,"合成フレア");
  assert(touchSpace(spaceUi,640,725)&&spaceUi.view==2);
  RecordingCanvas staleSpace;
  space(staleSpace,sw,spaceUi,now,false,&spaceAlerts,spacealert::Coverage::Unknown);
  assert(staleSpace.contains("合成フレア")&&staleSpace.contains("現況未確認"));
  assert(spaceAlerts.coverage==spacealert::Coverage::Partial);
  assert(touchSpace(spaceUi,890,725)&&spaceUi.view==3);
  assert(touchSpace(spaceUi,1120,725)&&spaceUi.view==4);
  auto nictSpace=sw;nictSpace.nict.valid=true;nictSpace.nict.sourceCount=1;
  std::strcpy(nictSpace.nict.sources[0].id,"nict_wdc_archive");std::strcpy(nictSpace.nict.sources[0].state,"imported");
  nictSpace.nict.stationCount=4;
  const char* stationIds[]={"WK546","TO536","YG431","OK426"};
  for(size_t i=0;i<4;++i){auto& station=nictSpace.nict.stations[i];std::strcpy(station.station,stationIds[i]);
    std::strcpy(station.quality,"valid");station.observedAt=now-10*3600;station.hasFoF2=true;station.foF2MHz=2.54f;
    station.pointCount=3;station.points[0]={now-32*3600,2.4f,true};station.points[1]={now-30*3600,0,false};
    station.points[2]={now-10*3600,2.54f,true};}
  RecordingCanvas domesticSpace;
  space(domesticSpace,nictSpace,spaceUi,now,false,&spaceAlerts);
  assert(domesticSpace.contains("アーカイブ / 4観測点")&&domesticSpace.contains("大宜味 OK426")&&
         domesticSpace.contains("2.54 MHz")&&domesticSpace.contains("アーカイブ / 前回")&&
         domesticSpace.contains("12/23")&&domesticSpace.contains("SEDA の観測値は未取得")&&
         domesticSpace.contains("メール配信データは未取得"));
  auto dailyReportSpace=nictSpace;
  dailyReportSpace.nict.reportCount=1;
  std::strcpy(dailyReportSpace.nict.reports[0].label,"宇宙天気情報");
  std::strcpy(dailyReportSpace.nict.reports[0].category,"daily");
  dailyReportSpace.nict.reports[0].issuedAt=now-3600;
  dailyReportSpace.nict.reports[0].receivedAt=now-1800;
  RecordingCanvas dailyReportCanvas;space(dailyReportCanvas,dailyReportSpace,spaceUi,now,false,&spaceAlerts);
  assert(dailyReportCanvas.contains("宇宙天気情報")&&dailyReportCanvas.contains("日報")&&
         dailyReportCanvas.contains("発表 12/23")&&dailyReportCanvas.contains("受信 12/23"));
  const auto reportTime = [&](std::string_view prefix) {
    return std::find_if(dailyReportCanvas.texts.begin(),dailyReportCanvas.texts.end(),
        [&](const auto& row){return std::string_view(row.value).substr(0,prefix.size())==prefix;});
  };
  const auto issued=reportTime("発表 "),received=reportTime("受信 ");
  assert(issued!=dailyReportCanvas.texts.end()&&received!=dailyReportCanvas.texts.end());
  assert(issued->y==received->y&&!issued->right&&received->right);
  constexpr int reportCardLeft=652,reportCardWidth=572,reportCardInset=20;
  const int reportCardMiddle=reportCardLeft+reportCardWidth/2;
  assert(issued->x+home::advance(issued->value,issued->size)<=reportCardMiddle);
  assert(received->x-home::advance(received->value,received->size)>=reportCardMiddle);
  assert(received->x==reportCardLeft+reportCardWidth-reportCardInset);
  auto syntheticNictSpace=nictSpace;syntheticNictSpace.nict.synthetic=true;
  RecordingCanvas syntheticDomestic;space(syntheticDomestic,syntheticNictSpace,spaceUi,now,false,&spaceAlerts);
  assert(syntheticDomestic.contains("合成データ")&&syntheticDomestic.contains("2.54 MHz"));
  assert(polarPoint({320,320},200,true,90,0).x==320);
  assert(polarPoint({320,320},200,false,-90,0).y==320);

  auto railway=std::make_unique<dailydata::Railway>();
  railway->region.pageCount=3;railway->region.routeCount=1;
  std::strcpy(railway->region.routes[0].routeName,"合成鉄道本線");
  daily_render::RailUi railUi;railUi.view=1;
  assert(daily_render::touchRailway(*railway,railUi,100,226)&&railUi.selected==0);
  assert(daily_render::touchRailway(*railway,railUi,100,568)&&railUi.favoriteToggle);
  assert(daily_render::touchRailway(*railway,railUi,1190,568)&&railUi.page==1&&railUi.selected==-1);
  assert(daily_render::railHomeRouteAt(*railway,railUi,0)==-1);
  RecordingCanvas railwayHomeCanvas;daily_render::railwayHome(railwayHomeCanvas,*railway,railUi,now,false);
  assert(railwayHomeCanvas.contains("滞在地域未確認")&&railwayHomeCanvas.contains("運行状態未確認"));
  assert(std::count(railwayHomeCanvas.labels.begin(),railwayHomeCanvas.labels.end(),"合成鉄道本線")==1);
  RecordingCanvas waiting;
  daily_render::RailUi mapUi;RecordingCanvas railMapCanvas;
  RecordingCanvas nationwide;
  daily_render::railway(nationwide,*railway,mapUi,now,true);
  assert(nationwide.contains("全国掲載情報")&&nationwide.contains("取得状況の地図"));
  assert(!nationwide.hasRect(768,165,480,460));
  assert(daily_render::touchRailway(*railway,mapUi,1050,159)&&mapUi.expanded);
  daily_render::railway(railMapCanvas,*railway,mapUi,now,false);
  assert(railMapCanvas.hasRect(768,165,480,460)&&railMapCanvas.hasRect(558,165,210,460));
  assert(railMapCanvas.hasRect(32,165,502,460));
  daily_render::railway(waiting,*railway,railUi,now,false);
  assert(waiting.contains("路線一覧を取得中")&&!waiting.contains("合成鉄道本線"));
  railway->region.page=1;
  RecordingCanvas railPage;
  daily_render::railway(railPage,*railway,railUi,now,true);
  assert(railPage.contains("合成鉄道本線"));
  dailydata::Railway noRegion{};noRegion.region.pageCount=3;noRegion.region.page=0;
  noRegion.region.meta.status=dailydata::Status::OutOfCoverage;
  std::strcpy(noRegion.region.meta.attribution,"合成鉄道情報の出典");
  daily_render::RailUi noRegionUi;noRegionUi.view=1;RecordingCanvas noRegionCanvas;
  daily_render::railway(noRegionCanvas,noRegion,noRegionUi,now,false);
  assert(noRegionCanvas.hasButton(756,546,152,48)&&noRegionCanvas.hasButton(1080,546,152,48));
  assert(noRegionCanvas.hasTextAt("合成鉄道情報の出典",748));
  assert(!noRegionCanvas.hasTextAt("合成鉄道情報の出典",689));
  int paginationPage=1;assert(daily_render::pageTouch(paginationPage,939,670,3)&&paginationPage==0);
  assert(!daily_render::pageTouch(paginationPage,940,670,3));
  assert(daily_render::pageTouch(paginationPage,1247,670,3)&&paginationPage==1);
  assert(!daily_render::pageTouch(paginationPage,1248,670,3));

  auto fuel=std::make_unique<dailydata::FuelPrices>();
  fuel->meta.expiresAt=now-1;
  fuel->meta.source.status=dailydata::Status::Fresh;fuel->meta.source.expiresAt=now-1;fuel->meta.source.expiresAtValid=true;
  fuel->productCount=fuel->nationalCount=4;
  constexpr dailydata::FuelKind fuelKinds[]={dailydata::FuelKind::Regular,dailydata::FuelKind::Premium,dailydata::FuelKind::Diesel,dailydata::FuelKind::Kerosene};
  constexpr double fuelMax[]={171,500,500,10000};
  for(size_t i=0;i<4;++i){fuel->products[i].product=fuel->national[i].product=fuelKinds[i];fuel->products[i].value=fuel->national[i].value=fuelMax[i];fuel->products[i].valueValid=fuel->national[i].valueValid=true;
    std::strcpy(fuel->products[i].unit,i==3?"円/18L":"円/L");std::strcpy(fuel->national[i].unit,i==3?"円/18L":"円/L");}
  daily_render::FuelUi fuelUi;
  const auto product=daily_render::fuelProductsRow;
  const auto premium=rowButton(product,1,4,8);
  fuelUi.product=0;assert(!daily_render::touchFuel(fuelUi,product.x-1,product.y));
  assert(daily_render::touchFuel(fuelUi,premium.x,premium.y)&&fuelUi.product==1);
  daily_render::FuelUi compareUi;compareUi.view=1;
  assert(!daily_render::touchFuel(compareUi,premium.x-1,premium.y));
  assert(daily_render::touchFuel(compareUi,premium.x,premium.y)&&compareUi.product==1);
  const auto nextComparison=daily_render::comparisonPage(false,true);
  assert(daily_render::touchFuel(compareUi,nextComparison.x,nextComparison.y,6)&&compareUi.page==1);
  assert(daily_render::touchFuel(compareUi,nextComparison.x,nextComparison.y,6)&&compareUi.page==0);
  assert(!daily_render::touchFuel(compareUi,nextComparison.x,nextComparison.y,5));
  RecordingCanvas fuelCanvas;
  daily_render::fuelPrices(fuelCanvas,*fuel,fuelUi,now,false);
  assert(daily_render::fuelHomeProductAt(fuelUi,0)==1&&daily_render::fuelHomeProductAt(fuelUi,1)==0);
  RecordingCanvas fuelHomeCanvas;daily_render::fuelHome(fuelHomeCanvas,*fuel,fuelUi,now,false);
  assert(fuelHomeCanvas.contains("燃料価格")&&fuelHomeCanvas.contains("全国平均")&&fuelHomeCanvas.contains("旧情報"));
  assert(fuelCanvas.hasButton(803,468,138,48)&&fuelCanvas.hasButton(1095,468,137,48));
  assert(fuelCanvas.contains("171.0")&&fuelCanvas.contains("旧情報"));
  for(int i=0;i<4;++i){daily_render::FuelUi maxUi;maxUi.product=i;RecordingCanvas maxCanvas;daily_render::fuelPrices(maxCanvas,*fuel,maxUi,now,false);
    const std::string value=i==3?"10000":i==0?"171.0":"500.0";const std::string unit=i==3?"円/18L":"円/L";
    assert(maxCanvas.contains(value)&&maxCanvas.contains(unit));
    assert(maxCanvas.contains("週次価格推移"));
  }
  assert(fuelCanvas.contains("週次価格推移"));
  assert(!fuelCanvas.hasTextAt("500.0",270));
  assert(daily_render::touchFuel(fuelUi,1050,590)&&fuelUi.product==3);
  assert(daily_render::touchFuel(fuelUi,875,483)&&fuelUi.period==0);

  auto costData=std::make_unique<dailydata::CostOfLiving>();
  costData->cardCount=1;auto& card=costData->cards[0];card.frequency=dailydata::Frequency::Daily;
  std::strcpy(card.itemLabel,"合成野菜");std::strcpy(card.geographyLabel,"合成卸売市場");
  card.meta.status=dailydata::Status::Fresh;card.meta.expiresAt=now-1;card.meta.expiresAtValid=true;
  std::strcpy(card.meta.attribution,"MAFF卸売統計");
  daily_render::CostUi costUi;
  assert(daily_render::costCpiNeedsRefresh(0,2,0));
  assert(!daily_render::costCpiNeedsRefresh(2,2,0)&&!daily_render::costCpiNeedsRefresh(0,2,1));
  assert(!daily_render::costCpiNeedsRefresh(2,1,0));
  assert(costUi.view==2);
  costUi.view=1;
  RecordingCanvas costCanvas;
  daily_render::cost(costCanvas,*costData,costUi,now,true);
  assert(costCanvas.contains("日次")&&costCanvas.contains("合成卸売市場"));
  assert(costCanvas.contains("旧情報"));
  assert(daily_render::effectiveStatus(card.meta,now)==dailydata::Status::Stale);
  assert(std::strcmp(daily_render::costListStatus(*costData,now),"旧情報あり")==0);
  assert(daily_render::costHomeSeriesAt(costUi,0,costData->cardCount)==0);
  RecordingCanvas costHomeCanvas;daily_render::costHome(costHomeCanvas,*costData,costUi,now,false);
  assert(costHomeCanvas.contains("CPIデータ未取得")&&costHomeCanvas.contains("総合指数の推移"));
  card.meta.expiresAt=now;
  assert(std::strcmp(daily_render::costListStatus(*costData,now),"全件最新")==0);
  card.meta.expiresAt=now-1;
  costData->cards[1].meta.status=dailydata::Status::Fresh;
  costData->cardCount=2;
  assert(std::strcmp(daily_render::costListStatus(*costData,now),"旧情報あり")==0);
  costData->cardCount=1;
  costUi.view=0;
  assert(!daily_render::touchCost(*costData,costUi,435,200)&&!daily_render::touchCost(*costData,costUi,100,375));
  assert(daily_render::touchCost(*costData,costUi,640,200)&&costUi.view==1);
  assert(daily_render::touchCost(*costData,costUi,870,480)&&costUi.period==0);
  costUi.view=1;RecordingCanvas retailTrend;
  daily_render::cost(retailTrend,*costData,costUi,now,true);
  assert(retailTrend.contains("比較できる履歴なし"));
  std::strcpy(card.surveyMethod,"長い調査方法の説明を安全に折り返すための合成ストレス表示テキスト");
  std::strcpy(card.itemLabel,"東京都中央卸売市場の長い商品名称と追加説明を含む合成データ表示サンプル");
  card.value=999999999;card.valueValid=true;
  RecordingCanvas longRetail;daily_render::cost(longRetail,*costData,costUi,now,true);
  const auto longTitle=std::find_if(longRetail.texts.begin(),longRetail.texts.end(),[](const auto& row){return row.x==48&&row.y==188;});
  assert(longTitle!=longRetail.texts.end());
  const auto titleMetrics=aa::SmoothFont::measureScaled(longTitle->value,longTitle->size,aa::SmoothFont::kUiSize);
  assert(titleMetrics.complete&&titleMetrics.advance<=535);
  assert(longRetail.hasTextAt("長い調査方法",527)&&!longRetail.hasTextAt("長い調査方法",522));
  costData->cpiSeriesCount=1;auto& cpi=costData->cpiSeries[0];std::strcpy(cpi.seriesId,"estat:monthly:all");
  std::strcpy(cpi.itemLabel,"総合");std::strcpy(cpi.unit,"2025年=100");std::strcpy(cpi.geographyLabel,"全国");
  std::strcpy(cpi.surveyMethod,"消費者物価指数");cpi.value=111.2;cpi.valueValid=true;cpi.yearOverYearPct=2.8;cpi.yearOverYearValid=true;
  cpi.baseYear=2025;cpi.baseYearValid=true;cpi.periodEnd=now;cpi.frequency=dailydata::Frequency::Monthly;
  std::strcpy(costData->cpiSelectedSeriesId,"estat:monthly:all");costData->cpiSelectedSeriesValid=true;
  costData->cpiHistoryCount=1;costData->cpiHistory[0].periodEnd=now;costData->cpiHistory[0].value=111.2;costData->cpiHistory[0].valueValid=true;
  costData->cpiHistory[0].yearOverYearPct=2.8;costData->cpiHistory[0].yearOverYearValid=true;
  costData->meta.source.status=dailydata::Status::Stale;std::strcpy(costData->meta.source.attribution,"MAFF卸売統計");
  cpi.meta.status=dailydata::Status::Fresh;cpi.meta.issuedAt=now;cpi.meta.issuedAtValid=true;
  cpi.meta.expiresAt=now+86400;cpi.meta.expiresAtValid=true;std::strcpy(cpi.meta.attribution,"e-Stat / 総務省統計局");
  constexpr std::array<const char*,6> cpiIds={"estat:cpi:2025:overall","estat:cpi:2025:excluding-fresh-food","estat:cpi:2025:food","estat:cpi:2025:rice","estat:cpi:2025:utilities-water","estat:cpi:2025:excluding-fresh-food-energy"};
  constexpr std::array<const char*,6> cpiNames={"総合","生鮮食品を除く総合","食料","米類","光熱・水道","生鮮食品及びエネルギーを除く総合"};
  costData->cpiSeriesCount=6;
  for(size_t i=0;i<cpiIds.size();++i){auto& item=costData->cpiSeries[i];std::strcpy(item.seriesId,cpiIds[i]);std::strcpy(item.itemLabel,cpiNames[i]);
    std::strcpy(item.unit,"2025年=100");std::strcpy(item.geographyLabel,"全国");item.value=100+i;item.valueValid=true;item.frequency=dailydata::Frequency::Monthly;item.meta=cpi.meta;}
  cpi.value=111.2;std::strcpy(cpi.itemLabel,cpiNames[0]);
  assert(daily_render::costHomeCpiSeriesIndex(*costData)==0);
  RecordingCanvas cpiHome;daily_render::costHome(cpiHome,*costData,costUi,now,true);
  assert(cpiHome.contains("総合")&&cpiHome.contains("前年比")&&cpiHome.contains("111.2"));
  costUi.view=2;costUi.selected=0;RecordingCanvas cpiCanvas;
  const auto secondSeries=rowButton(daily_render::priceSeries,1,6);
  assert(!daily_render::touchCost(*costData,costUi,secondSeries.x-1,590));
  assert(daily_render::touchCost(*costData,costUi,secondSeries.x,590)&&costUi.selected==1);
  assert(daily_render::touchCost(*costData,costUi,1231,590)&&costUi.selected==5);
  assert(!daily_render::touchCost(*costData,costUi,1232,590));
  costUi.selected=0;
  daily_render::cost(cpiCanvas,*costData,costUi,now,true);
  assert(cpiCanvas.hasButton(48,449,146,48)&&cpiCanvas.hasButton(202,449,146,48));
  assert(cpiCanvas.hasButton(803,468,211,48)&&cpiCanvas.hasButton(1022,468,210,48));
  assert(cpiCanvas.hasTextAt("消費者物価指数",527));
  assert(cpiCanvas.contains("111.2")&&cpiCanvas.contains("2025 年基準")&&cpiCanvas.contains("指数"));
  assert(cpiCanvas.contains("e-Stat")&&cpiCanvas.contains("公表 2026/12/23")&&!cpiCanvas.contains("MAFF卸売統計"));
  assert(cpiCanvas.contains("生鮮食品除く")&&cpiCanvas.contains("生鮮・エネ除く"));
  assert(cpiCanvas.contains("比較できる履歴なし"));
  assert(daily_render::touchCost(*costData,costUi,1150,590)&&costUi.selected==5);
  RecordingCanvas longName;daily_render::cost(longName,*costData,costUi,now,true);
  assert(longName.contains("生鮮食品及びエネルギーを除く総合"));
  costUi.selected=0;
  assert(daily_render::touchCost(*costData,costUi,230,465)&&costUi.cpiMetric==1);
  RecordingCanvas yoyCanvas;daily_render::cost(yoyCanvas,*costData,costUi,now,true);
  assert(yoyCanvas.contains("2.8")&&yoyCanvas.contains("前年比")&&yoyCanvas.contains("%"));
  costUi.view=1;RecordingCanvas maffTrend;
  daily_render::cost(maffTrend,*costData,costUi,now,true);
  assert(maffTrend.contains("MAFF卸売統計"));
  costData->meta.source.status=dailydata::Status::Fresh;std::strcpy(costData->meta.source.attribution,"e-Stat root selected");
  costData->cards[0].meta.status=dailydata::Status::Stale;std::strcpy(costData->cards[0].meta.attribution,"MAFF card source");
  RecordingCanvas switchedBackToMaff;daily_render::cost(switchedBackToMaff,*costData,costUi,now,true);
  assert(switchedBackToMaff.contains("MAFF card source")&&switchedBackToMaff.contains("旧情報")&&!switchedBackToMaff.contains("e-Stat root selected"));
  costUi.view=2;RecordingCanvas switchedBackToCpi;daily_render::cost(switchedBackToCpi,*costData,costUi,now,true);
  assert(switchedBackToCpi.contains("e-Stat / 総務省統計局")&&!switchedBackToCpi.contains("MAFF card source"));
  auto noCpi=*costData;noCpi.cpiSeriesCount=0;costUi.view=2;RecordingCanvas unavailableCpi;
  daily_render::cost(unavailableCpi,noCpi,costUi,now,true);
  assert(unavailableCpi.contains("CPI未取得")&&unavailableCpi.contains("CPIデータ未取得")&&!unavailableCpi.contains("MAFF卸売統計"));
  const daily_render::PriceSample negativeYoy[]={{now-30*86400LL,-4,true},{now,-2,true}};
  RecordingCanvas negativeChart;
  daily_render::priceChart(negativeChart,scenerender::palette(true),{80,400,1120,250},negativeYoy,2,32,"%");
  assert(negativeChart.contains("-4.0")&&negativeChart.contains("-2.0"));
  assert(std::strcmp(daily_render::wbgtLabel(24.9),"注意")==0);
  assert(std::strcmp(daily_render::wbgtLabel(25),"警戒")==0);
  assert(std::strcmp(daily_render::wbgtLabel(28),"厳重警戒")==0);
  assert(std::strcmp(daily_render::wbgtLabel(31),"危険")==0);
  using dailydata::Status;
  using namespace daily_render;
  dailydata::OutdoorConditions outside{};
  outside.meta.expiresAt=now+24*3600;
  outside.weather.status=outside.weather.meta.status=Status::Fresh;
  outside.weather.meta.fetchedAt=now;
  outside.locationAt=now-8*60;
  outside.wbgtMeta.status=Status::OutOfSeason;
  std::strcpy(outside.wbgtMeta.reasonCode,"season_closed");
  std::strcpy(outside.wbgtMeta.revision,"wbgt-2026");
  OutdoorUi outsideUi;RecordingCanvas outsideCanvas;
  outdoor(outsideCanvas,outside,outsideUi,now,true);
  assert(std::count(outsideCanvas.labels.begin(),outsideCanvas.labels.end(),"提供期間外")==1);
  assert(outsideCanvas.contains("突風")&&outsideCanvas.contains("降水")&&outsideCanvas.contains("今日の最大予報"));
  std::strcpy(outside.wbgtMeta.revision,"wbgt-seasonal");
  assert(std::strcmp(outdoorWbgtStatus(outside,now,true),"提供期間未確認")==0);
  std::strcpy(outside.wbgtMeta.revision,"wbgt-2026");
  outside.wbgtMeta.status=Status::Unavailable;
  std::strcpy(outside.wbgtMeta.reasonCode,"provider_not_configured");
  assert(std::strcmp(outdoorWbgtStatus(outside,now,true),"未接続")==0);
  assert(std::strcmp(outdoorWbgtStatus(outside,now,false),"設定OFF")==0);
  assert(outdoorHomeMetric(outside,now,0,true)==-1);
  assert(outdoorHomeMetric(outside,now,1,true)==-1);
  assert(outdoorHomeMetric(outside,now,2,true)==-1);
  assert(outdoorHomeMetric(outside,now,3,true)==-1);

  auto& weather=outside.weather;
  weather.currentValid=true;
  weather.current.time=now;
  weather.current.temperatureValid=true;weather.current.temperatureC=-12;
  weather.current.humidityValid=true;weather.current.humidityPct=58;
  weather.current.windValid=true;weather.current.windKmh=11.52;
  weather.current.windGustValid=true;weather.current.windGustKmh=24.48;
  weather.current.uvIndexValid=true;weather.current.uvIndex=2.1;
  weather.hourCount=2;
  weather.hourly[0].time=slot;weather.hourly[0].humidityValid=true;weather.hourly[0].humidityPct=52;
  weather.hourly[0].apparentTemperatureValid=true;weather.hourly[0].apparentTemperatureC=-12;
  weather.hourly[1].time=slot+3600;weather.hourly[1].humidityValid=true;weather.hourly[1].humidityPct=63;
  weather.hourly[1].apparentTemperatureValid=true;weather.hourly[1].apparentTemperatureC=-15;
  outsideUi.metric=3;RecordingCanvas humidityCanvas;
  outdoor(humidityCanvas,outside,outsideUi,now,true);
  assert(humidityCanvas.contains("相対湿度（%）"));
  for(const char* tick:{"100","75","50","25","0"})
    assert(std::find(humidityCanvas.labels.begin(),humidityCanvas.labels.end(),tick)!=humidityCanvas.labels.end());
  assert(humidityCanvas.contains("58%"));
  assert(touchOutdoor(outsideUi,32+3*304+10,710)&&outsideUi.metric==3);
  assert(outdoorHomeMetric(outside,now,0,true)==0);
  assert(outdoorHomeMetric(outside,now,1,true)==-1);
  assert(outdoorHomeMetric(outside,now,2,true)==1);
  assert(outdoorHomeMetric(outside,now,3,true)==3);
  RecordingCanvas outdoorHomeCanvas;
  outdoorHome(outdoorHomeCanvas,outside,outsideUi,now,true);
  assert(outdoorHomeCanvas.contains("体感温度の予報")&&outdoorHomeCanvas.contains("湿度 58%"));
  assert(outdoorHomeCanvas.contains("風速")&&outdoorHomeCanvas.contains("3.2 m/s")&&outdoorHomeCanvas.contains("突風 6.8 m/s"));
  assert(outdoorHomeCanvas.hasTextAt("--",346)&&outdoorHomeCanvas.contains("外気 -12°C"));
  weather.current.apparentTemperatureValid=true;weather.current.apparentTemperatureC=-12;
  RecordingCanvas cold;
  outdoorHome(cold,outside,outsideUi,now,false);
  assert(cold.hasTextAt("-12",346)&&cold.contains("°C"));
  assert(outdoorRenderState(outside,now,true)!=outdoorRenderState(outside,now+3601,true));

  outside.wbgtMeta.status=Status::Fresh;
  outside.wbgtMeta.fetchedAt=now;
  outside.wbgtMeta.expiresAtValid=true;
  outside.wbgtMeta.expiresAt=now+60;
  auto& wbgt=outside.wbgtObserved;
  wbgt.value=28;wbgt.valueValid=true;
  wbgt.meta.status=Status::Fresh;wbgt.meta.fetchedAt=now;wbgt.meta.observedAt=now-300;wbgt.meta.observedAtValid=true;
  assert(outdoorHomeMetric(outside,now,3,true)==2&&outdoorHomeMetric(outside,now,3,false)==3);
  assert(outdoorHomeMetric(outside,now+61,3,true)==3);
  RecordingCanvas wbgtCanvas;outdoorHome(wbgtCanvas,outside,outsideUi,now,false);
  assert(wbgtCanvas.contains("28.0 °C")&&wbgtCanvas.contains("環境省 WBGT"));
  RecordingCanvas offCanvas;outdoorHome(offCanvas,outside,outsideUi,now,false,false,false);
  assert(!offCanvas.contains("暑さ指数")&&offCanvas.contains("相対湿度"));

  int64_t opening=0,closing=0,nextYear=0;
  assert(ambient::isoEpoch("2026-04-22T00:00:00Z",outside.wbgtMeta.periodStart));
  assert(ambient::isoEpoch("2026-10-21T00:00:00Z",outside.wbgtMeta.periodEnd));
  outside.wbgtMeta.periodStartValid=outside.wbgtMeta.periodEndValid=true;
  assert(ambient::isoEpoch("2026-04-21T15:00:00Z",opening));
  assert(ambient::isoEpoch("2026-10-21T15:00:00Z",closing));
  assert(ambient::isoEpoch("2026-12-31T15:00:00Z",nextYear));
  assert(outdoorWbgtPeriod(outside.wbgtMeta,opening-1)==WbgtPeriod::Closed);
  assert(outdoorWbgtPeriod(outside.wbgtMeta,opening)==WbgtPeriod::Open);
  assert(outdoorWbgtPeriod(outside.wbgtMeta,closing-1)==WbgtPeriod::Open);
  assert(outdoorWbgtPeriod(outside.wbgtMeta,closing)==WbgtPeriod::Closed);
  assert(outdoorWbgtPeriod(outside.wbgtMeta,nextYear)==WbgtPeriod::Unconfirmed);

  int64_t april=0,march=0;
  assert(ambient::isoEpoch("2026-03-31T15:00:00Z",april)); // 00:00 JST April 1.
  march=april-1;
  auto& first=weather.hourly[0];auto& second=weather.hourly[1];
  first.time=april+15*3600;first.apparentTemperatureC=38;
  second.time=april+16*3600;second.apparentTemperatureC=38;
  auto extreme=outdoorExtreme(weather,april);
  assert(extreme.warm&&extreme.value==38&&extreme.first==first.time&&extreme.last==second.time&&extreme.partial);
  assert(outdoorExtremeHours(extreme,april)=="今日 15〜16時の予報 / 取得分");
  assert(!outdoorExtreme(weather,march).first);
  first.time=april+6*3600;first.apparentTemperatureC=-1;
  second.time=april+7*3600;second.apparentTemperatureC=2;
  extreme=outdoorExtreme(weather,march);
  assert(!extreme.warm&&extreme.value==-1&&extreme.first==first.time);
  assert(outdoorExtremeHours(extreme,march)=="明日 6時の予報 / 取得分");
  assert(!outdoorExtreme(weather,april).first);
}
