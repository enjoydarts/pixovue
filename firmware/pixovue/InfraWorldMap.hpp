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
inline size_t countryIndex(const char* code){
  if(!code||code[0]<'A'||code[0]>'Z'||code[1]<'A'||code[1]>'Z'||code[2])return 676;
  return size_t(code[0]-'A')*26+size_t(code[1]-'A');
}
inline std::array<uint8_t,676> countryStatuses(const infra::Snapshot& snapshot){
  std::array<uint8_t,676> states{};
  for(size_t i=0;i<snapshot.eventCount;++i){
    const auto& event=snapshot.events[i];
    for(size_t j=0;j<event.countryCount;++j){
      const auto index=countryIndex(event.countries[j]); if(index>=states.size())continue;
      if(event.endedAt[0])states[index]|=RecentReport;
      else if(!strcmp(event.kind,"provider"))states[index]|=ProviderRegion;
      else if(!strcmp(event.kind,"outage"))states[index]|=ActiveOutage;
      else if(!strcmp(event.kind,"anomaly"))states[index]|=ActiveAnomaly;
    }
  }
  return states;
}
inline int countryStatus(const std::array<uint8_t,676>& states,const char* code){
  const auto index=countryIndex(code);return index<states.size()?int(states[index]):int(None);
}
inline Color markerColor(int state){
  return state&ActiveOutage?rgb(0xc74e55):state&ActiveAnomaly?rgb(0xf0d06a):state&ProviderRegion?rgb(0x9d8aef):rgb(0x7cbfb9);
}
inline uint64_t worldMapCacheKey(const std::array<uint8_t,676>& states){
  uint64_t key=1469598103934665603ULL;
  auto add=[&](uint32_t value){key=(key^value)*1099511628211ULL;};
  for(const auto& path:paths){for(const char* p=path.country;*p;++p)add(uint8_t(*p));add(uint32_t(countryStatus(states,path.country)));}
  for(const auto& point:countries){for(const char* p=point.country;*p;++p)add(uint8_t(*p));add(uint32_t(countryStatus(states,point.country)));}
  return key;
}
inline void renderWorldMap(Canvas& canvas,const infra::Snapshot& snapshot,int x,int y,int w,int h){
  if(w<=0||h<=0)return;
  // Freshness timestamps and separately rendered event lists do not affect map pixels.
  const auto states=countryStatuses(snapshot);
  const uint64_t key=worldMapCacheKey(states);
  if(canvas.restoreCachedRegion(key,x,y,w,h))return;
  const disaster_map::Rect rect{x,y,w,h};
  const Color sea=rgb(0x111d20),land=rgb(0x354443),grid=rgb(0x253336);
  const Color outline=rgb(0x596b67);
  canvas.rect(x,y,w,h,sea);
  for(int i=1;i<6;++i)canvas.line({x+i*w/6,y},{x+i*w/6,y+h-1},grid,1);
  for(int i=1;i<4;++i)canvas.line({x,y+i*h/4},{x+w-1,y+i*h/4},grid,1);
  std::vector<disaster_map::ScreenPoint> points;
  for(int pass=0;pass<2;++pass)for(const auto& path:paths){
    canvas.renderCheckpoint();
    if(int(path.hole)!=pass)continue;
    const int state=countryStatus(states,path.country);
    points.clear();points.reserve(path.count);
    for(size_t i=0;i<path.count;++i){const auto v=vertices[path.offset+i];points.push_back({v.x*w/1000.,v.y*h/600.});}
    disaster_map::fillPolygon(canvas,rect,points,path.hole?sea:land);
    if(!path.hole)for(size_t i=1;i<points.size();++i){
      disaster_map::clippedLine(canvas,rect,points[i-1],points[i],state?markerColor(state):outline,state?2:1);
      if((i&127)==0)canvas.renderCheckpoint();
    }
  }
  // Geographic selection dots for isolated, subpixel country shapes. They are
  // neutral and deliberately do not describe an event's precise location.
  for(const auto& point:countries){
    const int state=countryStatus(states,point.country);
    if(state)canvas.circle({x+point.x*w/1000,y+point.y*h/600},3,markerColor(state));
    else if(point.tiny)canvas.circle({x+point.x*w/1000,y+point.y*h/600},1,land);
  }
  canvas.rect(x,y+h-22,std::min(w,320),22,rgb(0x111d20));
  canvas.text(x+12,y+h-7,15,"Natural Earth / Cloudflare Radar / AWS",rgb(0xc8d1c9));
  canvas.captureCachedRegion(key,x,y,w,h);
}
}
