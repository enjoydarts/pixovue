#pragma once
#include "InternetHealthData.hpp"
#include "InfraWorldMap.hpp"
#include "DisasterMap.hpp"
#include "render.hpp"
#include "HomeRender.hpp"
#include "HomeGlobe.hpp"
#include "ObservatoryStyle.hpp"
#include <ctime>

namespace pixovue::internet_health {
inline constexpr const char* kTargetCountries[]={"JP","KR","TW","SG","AU","US"};
struct MapControlRect{
  int x,y,w,h;
  constexpr bool contains(int px,int py) const {
    return px>=x&&px<x+w&&py>=y&&py<y+h;
  }
};
inline constexpr MapControlRect kMapRect{48,165,760,470};
inline constexpr MapControlRect kPortraitMapRect{36,165,728,400};
inline bool homeEvidenceAt(int x,int y,bool portrait) {
  const MapControlRect readings=portrait?MapControlRect{48,629,704,198}:MapControlRect{839,165,393,245};
  return (portrait?kPortraitMapRect:kMapRect).contains(x,y)||readings.contains(x,y);
}
inline constexpr MapControlRect kAfControl{48,654,182,48};
inline constexpr MapControlRect kRootControls[]={{248,654,182,48},{448,654,182,48},{648,654,160,48}};
inline constexpr infra_world::CountryPoint kSupplementalWorldPoints[]={
  {"BQ",310,240,true},{"BV",505,450,true},{"CC",767,340,true},{"CX",793,335,true},
  {"GF",353,285,true},{"GI",487,181,true},{"GP",334,230,true},{"MQ",335,235,true},
  {"RE",655,378,true},{"SJ",555,40,true},{"TK",22,330,true},{"UM",8,205,true},{"YT",626,340,true}
};
inline constexpr MapControlRect homeProtocolControl(int index,bool portrait=false) {
  const int width=portrait?704:1184;
  const int x=width*index/3;
  return {48+x,portrait?1129:649,width*(index+1)/3-x,52};
}
inline int homeProtocolAt(int x,int y,bool portrait=false) {
  for(int i=0;i<3;++i){
    const auto box=homeProtocolControl(i,portrait);
    if(box.contains(x,y))return i;
  }
  return -1;
}
inline void drawHomeProtocols(Canvas& c,bool ipv6,bool portrait=false) {
  const auto p=observatory::palette(true);
  constexpr std::string_view labels[]={"IPv4","IPv6","ルートDNS"};
  for(int i=0;i<3;++i){
    const auto box=homeProtocolControl(i,portrait);
    c.rect(box.x,box.y,box.w,1,p.rule);
    if(i)c.rect(box.x,box.y+9,1,box.h-18,p.rule);
    if(i==(ipv6?1:0))c.rect(box.x+box.w/2-27,box.y+box.h-3,54,2,p.accent);
    observatory::label(c,box.x,box.y+35,box.w,labels[i],22,p.accent,true);
  }
}
struct MapControlHit{bool family=false;int root=-1;};
inline MapControlHit mapControlAt(int x,int y){if(x>=kAfControl.x&&x<kAfControl.x+kAfControl.w&&y>=kAfControl.y&&y<kAfControl.y+kAfControl.h)return {true,-1};for(size_t i=0;i<3;++i)if(x>=kRootControls[i].x&&x<kRootControls[i].x+kRootControls[i].w&&y>=kRootControls[i].y&&y<kRootControls[i].y+kRootControls[i].h)return {false,int(i)};return {};}
inline bool targetCountry(const char* code){for(const auto* target:kTargetCountries)if(code&&!strcmp(code,target))return true;return false;}
inline const Family* family(const Country* c,bool ipv6){if(!c)return nullptr;return ipv6?&c->v6:&c->v4;}
enum class MapMarker:uint8_t{Unobserved,Partial,BaselineWarming,WithinBaseline,Watch,Suspected,Stale};
inline MapMarker mapMarker(const Snapshot& s,const char* code,bool ipv6,bool stale){if(s.unavailable)return MapMarker::Unobserved;const auto* row=find(s,code);const Family* f=family(row,ipv6);if(!f||!(ipv6?row->v6Supported:row->v4Supported))return MapMarker::Unobserved;if(stale||f->quality==Quality::Stale)return MapMarker::Stale;bool hasReports=false;for(const auto& root:f->roots)hasReports|=root.reporting>0;if(!hasReports)return MapMarker::Unobserved;if(f->quality==Quality::Partial||f->quality==Quality::Unknown)return MapMarker::Partial;if(f->quality!=Quality::Fresh)return MapMarker::Unobserved;if(f->state==State::WithinBaseline)return MapMarker::WithinBaseline;if(f->state==State::Watch)return MapMarker::Watch;if(f->state==State::SuspectedDegradation)return MapMarker::Suspected;return MapMarker::BaselineWarming;}
inline Color qualityColor(Quality q,State s){if(q!=Quality::Fresh)return rgb(0x778493);switch(s){case State::WithinBaseline:return rgb(0x58b69a);case State::Watch:return rgb(0xd6ad58);case State::SuspectedDegradation:return rgb(0xe08d57);default:return rgb(0x778493);}}
inline const char* stateText(State s){switch(s){case State::WithinBaseline:return "通常範囲（観測対象）";case State::Watch:return "観測上の変動";case State::SuspectedDegradation:return "観測上の変動疑い";default:return "状態未判定";}}
inline const char* reasonText(Reason r){switch(r){case Reason::LowCoverage:return "対象Probeの観測率不足";case Reason::TooFewAsns:return "観測網の多様性不足";case Reason::NoSamples:return "この期間の観測なし";case Reason::FetchFailed:return "取得失敗";case Reason::SchemaInvalid:return "データ形式を確認できません";case Reason::BaselineWarming:return "比較基準を作成中";case Reason::MetadataStale:return "Probe情報が古い";case Reason::CohortChanged:return "対象集合が変更され基準を再作成中";case Reason::Unsupported:return "このアドレスファミリーは未対応";case Reason::Budget:return "観測枠のため一時停止中";case Reason::Stale:return "過去の観測";case Reason::DuplicateConflict:return "重複データに不整合";case Reason::TargetChanged:return "観測対象が変更されました";default:return "";}}
inline const char* familyStateText(const Family& f){
  if(f.state!=State::Unknown)return stateText(f.state);
  if(f.quality==Quality::Fresh&&!f.baselineReady)return "基準作成中";
  const auto reason=reasonText(f.reason);
  return reason[0]?reason:"状態未判定";
}
inline const Root* selectedRoot(const Family* f,size_t index){return f&&index<kRoots?&f->roots[index]:nullptr;}
inline std::string lossText(const Root* r){if(!r||!r->sent)return "--";char out[24]{};snprintf(out,sizeof(out),"%.1f%%",100.0*(r->sent-r->received)/r->sent);return out;}
inline void panelText(Canvas& c,int y,int px,std::string_view value,Color color){
  paragraph(c,48,y,px,324,1,value,color);
}
inline std::string atText(int64_t value){if(!value)return "時刻未確認";const time_t t=static_cast<time_t>(value+9*3600);struct tm tm{};gmtime_r(&t,&tm);char out[32]{};strftime(out,sizeof(out),"%m/%d %H:%M JST",&tm);return out;}
inline Color markerColor(MapMarker marker){switch(marker){case MapMarker::Partial:return rgb(0xc1a362);case MapMarker::BaselineWarming:return rgb(0x75b4d0);case MapMarker::WithinBaseline:return rgb(0x58b69a);case MapMarker::Watch:return rgb(0xd6ad58);case MapMarker::Suspected:return rgb(0xe08d57);case MapMarker::Stale:return rgb(0x7d8992);default:return rgb(0x9fb5c4);}}
inline void legendItem(Canvas& c,int x,int y,MapMarker marker,std::string_view label){const Color sea=rgb(0x172633),color=markerColor(marker);c.circle({x+6,y},6,color);if(marker==MapMarker::Unobserved||marker==MapMarker::Partial||marker==MapMarker::Stale){c.circle({x+6,y},3,sea);if(marker==MapMarker::Partial||marker==MapMarker::Stale)c.circle({x+6,y},1,color);}c.text(x+19,y+6,15,label,rgb(0xc4d0d8));}
inline void legend(Canvas& c,int x,int y,bool recent){constexpr int step=202;legendItem(c,x,y,MapMarker::Unobserved,"未観測");legendItem(c,x+step,y,MapMarker::Partial,"部分取得");legendItem(c,x+step*2,y,MapMarker::BaselineWarming,"基準作成中");legendItem(c,x+step*3,y,MapMarker::WithinBaseline,"通常範囲");legendItem(c,x,y+24,MapMarker::Watch,"観測上の変動");legendItem(c,x+step,y+24,MapMarker::Suspected,"変動疑い");legendItem(c,x+step*2,y+24,MapMarker::Stale,"過去の観測");if(recent){c.circle({x+step*3+6,y+24},6,rgb(0x75b4d0));c.circle({x+step*3+6,y+24},3,rgb(0x172633));c.text(x+step*3+19,y+30,15,"最近観測・判定中",rgb(0xc4d0d8));}}
inline const infra_world::CountryPoint* countryPoint(const char* code){for(const auto& point:infra_world::countries)if(code&&!strcmp(code,point.country))return &point;return nullptr;}
inline bool mapCountry(const Snapshot& s,const char* code){return targetCountry(code)||find(s,code)!=nullptr;}
inline const char* markerCountryAt(const Snapshot& s,int touchX,int touchY,bool ipv6,int x,int y,int w,int h,int radius=16){if(touchX<x||touchY<y||touchX>=x+w||touchY>=y+h||w<=0||h<=0)return nullptr;const infra_world::CountryPoint* nearest=nullptr;int best=radius*radius;for(const auto& point:infra_world::countries)if(mapCountry(s,point.country)){const int px=x+point.x*w/1000,py=y+point.y*h/600,dx=touchX-px,dy=touchY-py,distance=dx*dx+dy*dy;if(distance<=best){best=distance;nearest=&point;}}(void)ipv6;return nearest?nearest->country:nullptr;}
inline const char* mapCountryAt(const WorldSnapshot& s,int touchX,int touchY,int x=kMapRect.x,int y=kMapRect.y,int w=kMapRect.w,int h=kMapRect.h,int radius=16){if(touchX<x||touchY<y||touchX>=x+w||touchY>=y+h||w<=0||h<=0)return nullptr;const char* polygon=infra_world::countryAt(touchX,touchY,x,y,w,h);if(polygon&&find(s,polygon))return polygon;const infra_world::CountryPoint* nearest=nullptr;int best=radius*radius;const auto consider=[&](const infra_world::CountryPoint& point){if(!point.tiny||!find(s,point.country))return;const int px=x+point.x*w/1000,py=y+point.y*h/600,dx=touchX-px,dy=touchY-py,d=dx*dx+dy*dy;if(d<=best){best=d;nearest=&point;}};for(const auto& p:infra_world::countries)consider(p);for(const auto& p:kSupplementalWorldPoints)consider(p);return nearest?nearest->country:nullptr;}
inline uint64_t mapBaseCacheKey(const Snapshot& s,bool ipv6,bool stale){uint64_t key=1469598103934665603ULL;auto add=[&](uint8_t byte){key=(key^byte)*1099511628211ULL;};for(const char* p=s.revision;*p;++p)add(uint8_t(*p));add(ipv6?1:0);add(stale?1:0);add(s.unavailable?1:0);for(size_t i=0;i<s.count;++i){const auto& c=s.countries[i];for(const char* p=c.code;*p;++p)add(uint8_t(*p));const auto* f=family(&c,ipv6);if(f){add(uint8_t(f->quality));add(uint8_t(f->state));}}return key;}
inline void targetMarker(Canvas& c,const infra_world::CountryPoint& point,MapMarker marker,bool selected,int x,int y,int w,int h){const Point at{x+point.x*w/1000,y+point.y*h/600};const Color sea=rgb(0x172633),color=markerColor(marker);if(selected)c.circle(at,13,rgb(0xeaf1f5));if(marker==MapMarker::Unobserved||marker==MapMarker::Partial||marker==MapMarker::Stale){c.circle(at,9,color);c.circle(at,5,sea);if(marker==MapMarker::Partial||marker==MapMarker::Stale)c.circle(at,2,color);}else c.circle(at,selected?9:7,color);
  int dx=10,dy=-8;if(!strcmp(point.country,"US")){dx=-28;dy=-8;}else if(!strcmp(point.country,"KR")){dx=10;dy=14;}else if(!strcmp(point.country,"TW")){dx=-27;dy=17;}else if(!strcmp(point.country,"SG")){dx=-27;dy=16;}else if(!strcmp(point.country,"AU")){dx=10;dy=17;}
  c.text(at.x+dx,at.y+dy,15,point.country,selected?rgb(0xffffff):rgb(0xc4d0d8));
}
inline void worldMap(Canvas& c,const Snapshot& s,const char* selected,bool ipv6,bool stale,int x,int y,int w,int h){
  const auto sea=rgb(0x172633),land=rgb(0x2b3b48),edge=rgb(0x556878);
  const auto rect=disaster_map::Rect{x,y,w,h};
  const uint64_t cacheKey=mapBaseCacheKey(s,ipv6,stale);const bool cached=c.restoreCachedRegion(cacheKey,x,y,w,h);
  std::vector<disaster_map::ScreenPoint> points;
  if(!cached){
    c.rect(x,y,w,h,sea);
    const auto grid=rgb(0x253336);
    for(int i=1;i<6;++i)c.line({x+i*w/6,y},{x+i*w/6,y+h-1},grid,1);
    for(int i=1;i<4;++i)c.line({x,y+i*h/4},{x+w-1,y+i*h/4},grid,1);
    for(int pass=0;pass<2;++pass)for(const auto& path:infra_world::paths){if(int(path.hole)!=pass)continue;c.renderCheckpoint();points.clear();points.reserve(path.count);for(size_t i=0;i<path.count;++i){const auto p=infra_world::vertices[path.offset+i];points.push_back({double(p.x*w/1000),double(p.y*h/600)});}
    Color color=land;if(!path.hole){const auto* row=find(s,path.country);const auto* f=family(row,ipv6);if(f&&!(ipv6?row->v6Supported:row->v4Supported))f=nullptr;if(f)color=stale?rgb(0x707b84):qualityColor(f->quality,f->state);}disaster_map::fillPolygon(c,rect,points,path.hole?sea:color);for(size_t i=1;i<points.size();++i){disaster_map::clippedLine(c,rect,points[i-1],points[i],edge,1);if((i&127)==0)c.renderCheckpoint();}
  }
  if(!cached)c.captureCachedRegion(cacheKey,x,y,w,h);}
  for(const auto& point:infra_world::countries)if(mapCountry(s,point.country))targetMarker(c,point,mapMarker(s,point.country,ipv6,stale),selected&&!strcmp(selected,point.country),x,y,w,h);
}
inline const infra_world::CountryPoint* worldPoint(const char* code){for(const auto& point:infra_world::countries)if(code&&!strcmp(code,point.country))return &point;for(const auto& point:kSupplementalWorldPoints)if(code&&!strcmp(code,point.country))return &point;return nullptr;}
inline Color summaryColor(const WorldSummaryFamily* f,int64_t now){if(!f||!f->supported||!f->windowEnd)return rgb(0x354550);if(now-f->windowEnd>1800)return rgb(0x7d8992);if(!f->reporting)return rgb(0x354550);if(f->quality==Quality::Partial||f->quality==Quality::Unknown)return rgb(0x687d94);if(f->quality==Quality::Fresh&&f->state==State::Unknown&&!f->baselineReady)return rgb(0x75b4d0);return qualityColor(f->quality,f->state);}
inline bool recentCoverageOnly(const WorldSummaryFamily* f,int64_t now){return f&&f->supported&&f->windowEnd&&now>=f->windowEnd&&now-f->windowEnd<=1800&&f->reporting>0&&(f->quality==Quality::Partial||f->quality==Quality::Unknown||(f->quality==Quality::Fresh&&f->state==State::Unknown&&!f->baselineReady));}
inline size_t recentReportingCountries(const WorldSnapshot& s,bool ipv6,int64_t now){size_t count=0;for(size_t i=0;i<s.count;++i){const auto& f=ipv6?s.countries[i].v6:s.countries[i].v4;if(f.supported&&f.windowEnd&&now>=f.windowEnd&&now-f.windowEnd<=1800&&f.reporting>0)++count;}return count;}
inline uint64_t worldStaleKey(const WorldSnapshot& s,int64_t now){uint64_t key=1469598103934665603ULL;auto add=[&](uint8_t b){key=(key^b)*1099511628211ULL;};for(size_t i=0;i<s.count;++i){const auto& c=s.countries[i];for(const char* p=c.code;*p;++p)add(uint8_t(*p));for(const auto* f:{&c.v4,&c.v6})add(uint8_t(f->windowEnd&&now-f->windowEnd>1800));}return key;}
inline uint64_t worldCacheKey(const WorldSnapshot& s,bool ipv6,int64_t now){uint64_t key=1469598103934665603ULL;auto add=[&](uint8_t b){key=(key^b)*1099511628211ULL;};for(size_t i=0;i<s.count;++i){const auto& c=s.countries[i];for(const char* p=c.code;*p;++p)add(uint8_t(*p));const auto& f=ipv6?c.v6:c.v4;add(uint8_t(f.quality));add(uint8_t(f.state));add(uint8_t(f.supported));add(uint8_t(f.baselineReady));add(uint8_t(f.windowEnd!=0));add(uint8_t(f.reporting!=0));add(uint8_t(bool(f.windowEnd&&now-f.windowEnd>1800)));}return key;}
inline void worldMap(Canvas& c,const WorldSnapshot& s,const char* selected,bool ipv6,int64_t now,int x,int y,int w,int h){
  const auto sea=rgb(0x111d20),land=rgb(0x354443),edge=rgb(0x596b67);const auto rect=disaster_map::Rect{x,y,w,h};const auto key=worldCacheKey(s,ipv6,now);const bool cached=c.restoreCachedRegion(key,x,y,w,h);std::vector<disaster_map::ScreenPoint> points;
  if(!cached){
    c.rect(x,y,w,h,sea);
    const auto grid=rgb(0x253336);
    for(int i=1;i<6;++i)c.line({x+i*w/6,y},{x+i*w/6,y+h-1},grid,1);
    for(int i=1;i<4;++i)c.line({x,y+i*h/4},{x+w-1,y+i*h/4},grid,1);
    for(int pass=0;pass<2;++pass)for(const auto& path:infra_world::paths){if(int(path.hole)!=pass)continue;c.renderCheckpoint();points.clear();points.reserve(path.count);for(size_t i=0;i<path.count;++i){const auto v=infra_world::vertices[path.offset+i];points.push_back({double(v.x*w/1000),double(v.y*h/600)});}const auto* country=find(s,path.country);const auto* f=country?(ipv6?&country->v6:&country->v4):nullptr;const Color color=path.hole?sea:f?mix(land,summaryColor(f,now),.21f):land;disaster_map::fillPolygon(c,rect,points,color);for(size_t i=1;i<points.size();++i){disaster_map::clippedLine(c,rect,points[i-1],points[i],edge,1);if((i&127)==0)c.renderCheckpoint();}}
    c.captureCachedRegion(key,x,y,w,h);}
  const auto drawPoint=[&](const infra_world::CountryPoint& point){const auto* row=find(s,point.country);const auto* f=row?(ipv6?&row->v6:&row->v4):nullptr;const bool isSelected=selected&&!strcmp(selected,point.country);const bool observed=f&&f->supported&&f->windowEnd&&f->reporting;if(!point.tiny&&!observed&&!isSelected)return;const Point at{x+point.x*w/1000,y+point.y*h/600};const Color color=summaryColor(f,now);if(isSelected)c.circle(at,12,rgb(0xeaf1f5));if(recentCoverageOnly(f,now)){c.circle(at,isSelected?8:5,rgb(0x75b4d0));c.circle(at,isSelected?5:2,sea);}else c.circle(at,isSelected?8:(observed?4:3),color);if(isSelected){int dx=10,dy=-8;if(!strcmp(point.country,"US")){dx=-28;}else if(!strcmp(point.country,"KR")){dy=14;}else if(!strcmp(point.country,"TW")||!strcmp(point.country,"SG")){dx=-27;dy=17;}else if(!strcmp(point.country,"AU")){dy=17;}c.text(at.x+dx,at.y+dy,15,point.country,rgb(0xffffff));}};
  for(const auto& point:infra_world::countries)drawPoint(point);
  for(const auto& point:kSupplementalWorldPoints)drawPoint(point);
  (void)sea;
}
inline int otherRoot(size_t current,int offset) {
  if(offset<0 || offset>=int(kRoots)-1)return -1;
  return offset>=int(current)?offset+1:offset;
}
inline constexpr const char* rootNames[]={"Root A","Root F","Root K"};
inline std::string roundTrip(const Root* r){
  return r&&r->hasP50?std::to_string(int(r->p50+.5f))+" ms":"未取得";
}
inline std::string percentile(const Root& r){
  return r.hasP95?std::to_string(int(r.p95+.5f))+" ms":"--";
}
struct Reading {
  const Family* values;
  const Root* probe;
  int64_t window;
  std::string status;
};
inline Reading reading(const WorldSnapshot& s,const WorldDetail* detail,const char* country,
                       bool ipv6,size_t index,bool trusted,int64_t now){
  const auto* row=country?find(s,country):nullptr;
  const auto* sf=row?(ipv6?&row->v6:&row->v4):nullptr;
  const auto* df=detail&&country&&!strcmp(detail->code,country)?(ipv6?&detail->v6:&detail->v4):nullptr;
  const auto end=sf?sf->windowEnd:0;
  const Family* family=trusted&&!s.unavailable&&sf&&sf->supported&&df&&df->supported&&end&&end==df->windowEnd?
    &df->region:nullptr;
  const std::string status=!trusted?"時刻未同期 / 状態未確認":s.unavailable?"世界一覧を取得中":
    !sf?"一覧情報なし":!sf->supported?"このAFの観測なし":!end?"基準を準備中":
    now-end>1800||sf->quality==Quality::Stale||(family&&family->quality==Quality::Stale)?"過去の観測":
    sf->quality==Quality::Partial||(family&&family->quality==Quality::Partial)?"一部取得":
    family?familyStateText(*family):"国別詳細を取得中";
  return {family,selectedRoot(family,index),end,status};
}
inline std::string countryLine(const char* selected,bool ipv6,size_t root){
  return std::string(selected&&*selected?selected:"国未選択")+"　・　"+(ipv6?"IPv6":"IPv4")+"　・　"+rootNames[root];
}
inline std::pair<std::string,std::string> measureAt(const Reading& r,size_t root,int index){
  if(index==0)return {"パケット損失",r.probe&&r.probe->sent?lossText(r.probe):"未取得"};
  if(index==1)return {"応答プローブ",r.probe?std::to_string(r.probe->reporting)+" / "+std::to_string(r.probe->expected):"未取得"};
  const int other=otherRoot(root,index-2);
  return {rootNames[other],roundTrip(selectedRoot(r.values,other))};
}
inline bool renderHome(Canvas& c,const WorldSnapshot& s,const WorldDetail* detail,const char* selected,
                       bool ipv6,size_t root,bool clockSynced,int64_t now,bool notificationVisible=false){
  constexpr auto p=observatory::palette(true);
  root=std::min(root,kRoots-1);
  const auto r=reading(s,detail,selected,ipv6,root,clockSynced,now);
  observatory::header(c,p,false,"通信実測","世界の観測　・　RIPE Atlas (RIPE NCC)",!clockSynced||s.unavailable);
  worldMap(c,s,selected,ipv6,now,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);
  c.rect(839,166,393,1,p.rule);
  observatory::label(c,839,204,251,countryLine(selected,ipv6,root),25,p.ink);
  observatory::label(c,1094,204,138,roundTrip(r.probe),31,p.ink,false,true);
  const auto response=measureAt(r,root,1),loss=measureAt(r,root,0);
  observatory::label(c,839,249,393,response.second+" プローブ　・　損失 "+loss.second,21,p.muted);
  observatory::label(c,839,286,393,r.status+"　・　"+atText(r.window),19,r.values?p.secondary:p.warn);
  c.rect(839,314,393,1,p.rule);
  const auto alternate=reading(s,detail,selected,!ipv6,root,clockSynced,now);
  observatory::label(c,839,352,251,countryLine(selected,!ipv6,root),25,p.ink);
  observatory::label(c,1094,352,138,roundTrip(alternate.probe),31,p.ink,false,true);
  observatory::label(c,839,394,393,alternate.status,19,p.muted);
  drawHomeProtocols(c,ipv6);
  home::footer(c,std::string("RIPE Atlas (RIPE NCC)　・　公開Probeによる観測値。障害判定ではありません")+
               (s.synthetic?"　合成データ":""),notificationVisible);
  return true;
}
inline void drawControls(Canvas& c,bool ipv6,size_t root){
  constexpr auto p=observatory::palette(true);
  const auto tab=[&](MapControlRect box,const char* label,bool active){
    c.rect(box.x,box.y,box.w,1,p.rule);
    if(active)c.rect(box.x,box.y+box.h-2,box.w,2,p.accent);
    c.text(box.x+box.w/2,box.y+box.h/2+7,20,label,active?p.accent:p.muted,false,true);
  };
  tab(kAfControl,ipv6?"IPv6 → IPv4":"IPv4 → IPv6",true);
  for(size_t i=0;i<kRoots;++i)tab(kRootControls[i],rootNames[i],root==i);
}
inline void detailPanel(Canvas& c,const Reading& r,const char* selected,bool ipv6,size_t root){
  constexpr auto p=observatory::palette(true);
  const auto* probe=r.probe;
  const auto evidence=[&](int y,std::string_view name,std::string_view value){
    c.rect(839,y,393,1,p.rule);
    observatory::label(c,839,y+35,222,name,24,p.ink);
    observatory::label(c,1069,y+35,163,value,27,p.ink,false,true);
  };
  evidence(166,countryLine(selected,ipv6,root),roundTrip(probe));
  observatory::label(c,839,233,393,probe?std::to_string(probe->reporting)+" / "+std::to_string(probe->expected)+
    " 観測点　・　"+std::to_string(probe->asns)+" AS":r.status,19,p.muted);
  evidence(258,"損失率",probe&&probe->sent?lossText(probe):"未取得");
  evidence(328,"集計終了",atText(r.window));
  evidence(398,"観測範囲","国・地域の代表点");
  observatory::label(c,839,466,393,probe&&probe->reason!=Reason::None?reasonText(probe->reason):r.status,18,p.muted);
  for(size_t i=0;i<kRoots&&r.values;++i){
    const auto& item=r.values->roots[i];
    const int y=495+int(i)*49;
    c.rect(839,y,393,1,p.rule);
    observatory::label(c,839,y+33,100,rootNames[i],20,i==root?p.accent:p.ink);
    observatory::label(c,946,y+33,286,roundTrip(&item)+"　・　損失 "+lossText(&item),18,p.muted,false,true);
  }
  if(r.values&&r.values->hasLastKnown)
    observatory::label(c,839,682,393,std::string("最終確認 ")+stateText(r.values->lastKnownState)+
                       " "+atText(r.values->lastKnownAt),16,p.muted);
}
inline void renderWorld(Canvas& c,const WorldSnapshot& s,const WorldDetail* detail,const char* selected,
                        bool ipv6,size_t root,bool clockSynced,int64_t now,int=1280,int=800){
  constexpr auto p=observatory::palette(true);
  root=std::min(root,kRoots-1);
  observatory::header(c,p,false,"通信実測","RIPE Atlas　・　国別詳細",!clockSynced||s.unavailable,true);
  drawControls(c,ipv6,root);
  c.text(1232,100,18,"観測 "+std::to_string(recentReportingCountries(s,ipv6,now))+" / "+std::to_string(s.count),p.muted,true);
  worldMap(c,s,selected,ipv6,now,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);
  observatory::label(c,48,648,760,"国・地域の代表点　・　緑 通常範囲 ／ 黄 観測上の変動 ／ 灰 未観測・過去",15,p.muted);
  detailPanel(c,reading(s,detail,selected,ipv6,root,clockSynced,now),selected,ipv6,root);
  observatory::footer(c,p,false,false,"RIPE Atlas (RIPE NCC)　・　一覧取得 "+atText(s.fetchedAt)+
                      "　・　障害判定ではありません"+(s.synthetic?"　合成データ":""));
}
// The compact snapshot is still consumed by tools/internet-health-preview.cpp.
inline void render(Canvas& c,const Snapshot& s,const char* selected,bool ipv6,size_t root,bool synced,
                   int64_t now,int=1280,int=800){
  constexpr auto p=observatory::palette(true);
  root=std::min(root,kRoots-1);
  const auto* country=selected?find(s,selected):nullptr;
  const auto* f=country&&(ipv6?country->v6Supported:country->v4Supported)&&synced&&!s.unavailable?family(country,ipv6):nullptr;
  const bool stale=s.stale||(s.expiresAt&&now>s.expiresAt);
  observatory::header(c,p,false,"通信実測","RIPE Atlas　・　国別詳細",!synced||stale,true);
  drawControls(c,ipv6,root);
  worldMap(c,s,selected,ipv6,stale,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);
  legend(c,kMapRect.x,661,false);
  const auto status=!synced?"時刻未同期":s.unavailable?"観測データ未取得":!f?"このAFの観測なし":
                    stale?"過去の観測":familyStateText(*f);
  detailPanel(c,{f,selectedRoot(f,root),s.windowEnd,status},selected,ipv6,root);
  observatory::footer(c,p,false,false,"RIPE Atlas (RIPE NCC)　・　取得 "+atText(s.fetchedAt)+
                      "　・　障害判定ではありません"+(s.synthetic?"　合成データ":""));
}
} // namespace pixovue::internet_health
