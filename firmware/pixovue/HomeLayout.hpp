#pragma once

#include "core.hpp"

namespace pixovue::home {
struct Rect {
  int x,y,w,h;
  constexpr bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
namespace update {
inline constexpr Rect check{80,352,320,70},install{430,352,360,70},rollback{820,352,360,70};
inline constexpr Rect stop{80,568,340,64},confirm{400,400,220,62},cancel{660,400,220,62};
}
inline constexpr Rect primaryRegion{64,145,1152,340};
// Clock digits + date and the inner disk share one aligned LCD transfer.
inline constexpr Rect landscapeClockDigits{536,136,528,300};
inline constexpr Rect portraitClockDigits{136,124,528,328};
inline constexpr Rect landscapeClockTimeRect{120,136,944,376};
inline constexpr Rect portraitClockTimeRect{136,124,528,712};
inline constexpr Rect portraitNightTimeRect{48,396,704,432};
inline constexpr Rect landscapeNightTimeRect{288,192,704,340};
inline constexpr Rect trafficAction(bool portrait) {
  return portrait?Rect{48,1116,704,62}:Rect{48,650,638,60};
}
inline constexpr Rect lowerRegion{64,525,1152,178};
inline constexpr Rect closeRegion{32,16,128,68};
inline constexpr int edge=64, right=1216, contentWidth=1152;
constexpr bool usesServiceLayout(SceneId scene){
  return scene==SceneId::Journey||scene==SceneId::Cost||scene==SceneId::MyInfra;
}

namespace serviceLayout {
inline constexpr Rect rows{712,199,504,50};
inline constexpr int rowPitch=54, homeRows=5, detailRows=8;
inline constexpr Rect detailRowsStart{64,190,1152,52};
inline constexpr int detailRowPitch=61;
inline constexpr Rect previous{1070,92,64,48}, next{1152,92,64,48};
inline constexpr Rect altitude{942,665,274,49};
constexpr Rect column(int index){return {edge+384*index,lowerRegion.y,360,lowerRegion.h};}
constexpr Rect row(int index,bool home){
  const auto r=home?rows:detailRowsStart;
  return {r.x,r.y+index*(home?rowPitch:detailRowPitch),r.w,r.h};
}
}

constexpr bool hasDetail(SceneId scene){
  switch(scene){
    // Opt in only for incident lists, selectable breakdowns or additional series.
    case SceneId::Traffic:case SceneId::Infra:case SceneId::InfraWorld:
    case SceneId::InternetHealth:case SceneId::Earth:case SceneId::AirQuality:
    case SceneId::SpaceWeather:case SceneId::Transit:case SceneId::FuelPrices:
    case SceneId::CostOfLiving:case SceneId::OutdoorConditions:
    case SceneId::Journey:case SceneId::Cost:case SceneId::MyInfra:return true;
    default:return false;
  }
}
// Only columns with an actual target are touchable. Regions and gaps use the
// same half-open bounds as the renderer; non-actionable columns leave pause alone.
constexpr int detailColumns(SceneId scene){
  switch(scene){
    case SceneId::Transit:case SceneId::CostOfLiving:case SceneId::AirQuality:
    case SceneId::Earth:case SceneId::OutdoorConditions:return 3;
    case SceneId::FuelPrices:case SceneId::InternetHealth:return 4;
    default:return 0;
  }
}
constexpr Rect columnRect(int index,int count){
  if(count<=0||index<0||index>=count)return {edge,lowerRegion.y,0,lowerRegion.h};
  const int width=contentWidth/count;
  return {edge+index*width,lowerRegion.y,width,lowerRegion.h};
}
constexpr bool metricGrid(SceneId scene){
  return scene==SceneId::CostOfLiving||scene==SceneId::FuelPrices||scene==SceneId::OutdoorConditions;
}
constexpr Rect metricTile(bool portrait,int index){
  const int step=portrait?352:275;
  return {48+index%2*step,443+index/2*118,step-12,113};
}
constexpr int metricAt(SceneId scene,bool portrait,int x,int y){
  for(int i=0;i<detailColumns(scene);++i)if(metricTile(portrait,i).contains(x,y))return i+1;
  if(Rect{48,150,portrait?704:1184,288}.contains(x,y))return 0;
  return (portrait?Rect{48,680,704,420}:Rect{635,438,597,192}).contains(x,y)?0:-1;
}
constexpr Rect airTile(bool portrait,int i) {
  const int w=portrait?352:275;
  return {48+w*i,443,w-12,99};
}
constexpr int detailRegionAt(SceneId scene,int x,int y){
  // Space Weather uses its own fixed rows and currently displayed family.
  if(!hasDetail(scene)||scene==SceneId::SpaceWeather||usesServiceLayout(scene))return -1;
  if(scene==SceneId::Traffic&&trafficAction(false).contains(x,y))return 0;
  if((scene==SceneId::Infra||scene==SceneId::InfraWorld)&&Rect{48,145,1184,565}.contains(x,y))return 0;
  if(metricGrid(scene))return metricAt(scene,false,x,y);
  if(scene==SceneId::AirQuality){
    for(int i=0;i<2;++i)if(airTile(false,i).contains(x,y))return i+1;
    return Rect{48,150,1184,288}.contains(x,y)||Rect{635,440,597,170}.contains(x,y)?0:-1;
  }
  if(primaryRegion.contains(x,y))return 0;
  const int count=detailColumns(scene);
  for(int i=0;i<count;++i){
    if(scene==SceneId::AirQuality&&i==2)continue;
    const auto cell=columnRect(i,count);
    if(Rect{cell.x,cell.y,cell.w-8,cell.h}.contains(x,y))return i+1;
  }
  return -1;
}
// Resolve against what the user actually saw. A changed card during the tap
// must not open an unrelated detail after a refresh or a seasonal transition.
constexpr int tapMetric(SceneId scene, SceneId drawn, int region,
                        const std::array<int,4>& pressed,const std::array<int,4>& released) {
  return scene==drawn && region>=0 && region<4 && pressed[region]==released[region]
         ? released[region] : -1;
}
struct DetailState {
  bool active=false;
  SceneId scene=SceneId::Clock;
  uint32_t lastInteractionAt=0;
  constexpr bool activeFor(SceneId current)const{return active&&scene==current;}
  constexpr bool enter(SceneId current,uint32_t now=0){if(!hasDetail(current))return false;scene=current;active=true;lastInteractionAt=now;return true;}
  constexpr void touch(uint32_t now){if(active)lastInteractionAt=now;}
  constexpr bool expired(uint32_t now,uint32_t timeoutMs)const{return active&&now-lastInteractionAt>=timeoutMs;}
  constexpr void close(){active=false;}
  constexpr void sceneChanged(SceneId current){if(active&&scene!=current)active=false;}
};
} // namespace pixovue::home
