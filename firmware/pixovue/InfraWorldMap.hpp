#pragma once
#include "InfraMonitor.hpp"
#include "InfraWorldData.hpp"
#include "DisasterMap.hpp"

namespace pixovue::infra_world {
inline bool contains(const Path& path,double x,double y){
  bool inside=false;
  for(size_t i=1;i<path.count;++i){
    const auto a=vertices[path.offset+i-1],b=vertices[path.offset+i];
    if((a.y>y)!=(b.y>y)&&x<(double(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x))inside=!inside;
  }
  return inside;
}
inline const char* countryAt(int touchX,int touchY,int x,int y,int w,int h){
  if(touchX<x||touchY<y||touchX>=x+w||touchY>=y+h||w<=0||h<=0)return nullptr;
  const double px=(touchX-x)*1000./w,py=(touchY-y)*600./h;
  const Path* selected=nullptr;
  for(const auto& path:paths){
    if(!contains(path,px,py))continue;
    if(!path.hole)selected=&path;
    else if(selected&&!strcmp(path.country,selected->country))selected=nullptr;
  }
  if(selected&&strcmp(selected->country,"??"))return selected->country;
  // Only offer tiny countries as a selection target when their location could
  // not be represented by a polygon at the display's map resolution.
  const CountryPoint* nearest=nullptr;
  double distance=36;
  for(const auto& point:countries)if(point.tiny){
    const double dx=(point.x-px)*w/1000.,dy=(point.y-py)*h/600.;
    if(dx*dx+dy*dy<distance){distance=dx*dx+dy*dy;nearest=&point;}
  }
  return nearest?nearest->country:nullptr;
}
enum WorldStatus : int {None=0,ActiveAnomaly=1,ActiveOutage=2,ProviderRegion=4,RecentReport=8};
inline int statusFor(const infra::Snapshot& snapshot,const char* code){
  int state=None;
  for(size_t i=0;i<snapshot.eventCount;++i){
    const auto& event=snapshot.events[i];
    for(size_t j=0;j<event.countryCount;++j)if(!strcmp(event.countries[j],code)){
      if(event.endedAt[0])state|=RecentReport;
      else if(!strcmp(event.kind,"provider"))state|=ProviderRegion;
      else if(!strcmp(event.kind,"outage"))state|=ActiveOutage;
      else if(!strcmp(event.kind,"anomaly"))state|=ActiveAnomaly;
    }
  }
  return state;
}
inline Color markerColor(int state){
  return state&ActiveOutage?rgb(0xc74e55):state&ActiveAnomaly?rgb(0xf0d06a):state&ProviderRegion?rgb(0x9d8aef):rgb(0x7cbfb9);
}
inline void renderWorldMap(Canvas& canvas,const infra::Snapshot& snapshot,int x,int y,int w,int h){
  if(w<=0||h<=0)return;
  const disaster_map::Rect rect{x,y,w,h};
  const Color sea=rgb(0x132a3d),land=rgb(0x345265);
  canvas.rect(x,y,w,h,sea);
  std::vector<disaster_map::ScreenPoint> points;
  for(int pass=0;pass<2;++pass)for(const auto& path:paths){
    if(int(path.hole)!=pass)continue;
    const int state=statusFor(snapshot,path.country);
    points.clear();points.reserve(path.count);
    for(size_t i=0;i<path.count;++i){const auto v=vertices[path.offset+i];points.push_back({v.x*w/1000.,v.y*h/600.});}
    disaster_map::fillPolygon(canvas,rect,points,path.hole?sea:land);
    if(!path.hole&&state)for(size_t i=1;i<points.size();++i)disaster_map::clippedLine(canvas,rect,points[i-1],points[i],markerColor(state),2);
  }
  // Geographic selection dots for isolated, subpixel country shapes. They are
  // neutral and deliberately do not describe an event's precise location.
  for(const auto& point:countries){
    const int state=statusFor(snapshot,point.country);
    if(state)canvas.circle({x+point.x*w/1000,y+point.y*h/600},3,markerColor(state));
    else if(point.tiny)canvas.circle({x+point.x*w/1000,y+point.y*h/600},1,land);
  }
  canvas.text(x+12,y+h-8,15,"Natural Earth / Cloudflare Radar / AWS",rgb(0xb6c7d0));
}
}
