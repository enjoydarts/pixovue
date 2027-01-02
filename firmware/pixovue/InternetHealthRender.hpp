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
struct MapControlRect{int x,y,w,h;};
inline constexpr MapControlRect kMapRect{48,165,760,470};
inline constexpr MapControlRect kAfControl{660,60,116,52};
inline constexpr MapControlRect kRootControls[]={{784,60,68,52},{856,60,68,52},{928,60,68,52}};
inline constexpr infra_world::CountryPoint kSupplementalWorldPoints[]={
  {"BQ",310,240,true},{"BV",505,450,true},{"CC",767,340,true},{"CX",793,335,true},
  {"GF",353,285,true},{"GI",487,181,true},{"GP",334,230,true},{"MQ",335,235,true},
  {"RE",655,378,true},{"SJ",555,40,true},{"TK",22,330,true},{"UM",8,205,true},{"YT",626,340,true}
};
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
inline void panelText(Canvas& c,int y,int px,std::string_view value,Color color){paragraph(c,48,y,px,324,1,value,color);}
inline void rootComparison(Canvas& c,int y,const char* label,const Root* r,bool selected){
  const Color color=selected?rgb(0xffffff):rgb(0xc4d0d8);
  c.alphaRect(42,y-19,336,39,rgb(0x142437),selected?230:150);
  c.text(54,y+5,17,std::string("Root ")+label,selected?home::normal:home::muted);
  c.text(132,y+5,17,r&&r->hasP50?std::to_string(int(r->p50+0.5f))+" ms":"未取得",color);
  c.text(220,y+5,15,std::string("損失 ")+lossText(r),home::muted);
  const char* quality=!r||r->quality==Quality::Unknown?"不明":r->quality==Quality::Fresh?"確認":r->quality==Quality::Partial?"一部":"過去";
  c.text(368,y+5,14,quality,selected?home::normal:home::muted,true);
}
inline void detailFacts(Canvas& c,const Root* r,int y){
  panelText(c,y,17,r&&r->hasP95?std::string("95%値　")+std::to_string(int(r->p95+0.5f))+" ms":"95%値　未取得",home::ink);
  panelText(c,y+30,16,r?std::string("応答 ")+std::to_string(r->reporting)+" / "+std::to_string(r->expected)+"　AS "+std::to_string(r->asns):"応答数　未取得",home::muted);
  if(r&&r->reason!=Reason::None)panelText(c,y+58,15,std::string("注記　")+reasonText(r->reason),home::muted);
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
  if(!cached){c.rect(x,y,w,h,sea);for(int pass=0;pass<2;++pass)for(const auto& path:infra_world::paths){if(int(path.hole)!=pass)continue;c.renderCheckpoint();points.clear();points.reserve(path.count);for(size_t i=0;i<path.count;++i){const auto p=infra_world::vertices[path.offset+i];points.push_back({double(p.x*w/1000),double(p.y*h/600)});}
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
  const auto sea=rgb(0x172633),land=rgb(0x2b3b48),edge=rgb(0x556878);const auto rect=disaster_map::Rect{x,y,w,h};const auto key=worldCacheKey(s,ipv6,now);const bool cached=c.restoreCachedRegion(key,x,y,w,h);std::vector<disaster_map::ScreenPoint> points;
  if(!cached){c.rect(x,y,w,h,sea);for(int pass=0;pass<2;++pass)for(const auto& path:infra_world::paths){if(int(path.hole)!=pass)continue;c.renderCheckpoint();points.clear();points.reserve(path.count);for(size_t i=0;i<path.count;++i){const auto v=infra_world::vertices[path.offset+i];points.push_back({double(v.x*w/1000),double(v.y*h/600)});}const auto* country=find(s,path.country);const auto* f=country?(ipv6?&country->v6:&country->v4):nullptr;const Color color=path.hole?sea:f?summaryColor(f,now):land;disaster_map::fillPolygon(c,rect,points,color);for(size_t i=1;i<points.size();++i){disaster_map::clippedLine(c,rect,points[i-1],points[i],edge,1);if((i&127)==0)c.renderCheckpoint();}}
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
inline bool renderHome(Canvas& c,const WorldSnapshot& s,const WorldDetail* detail,const char* selected,
                       bool ipv6,size_t root,bool clockSynced,int64_t now,bool notificationVisible=false){
  const auto p=observatory::palette(true);
  const auto* row=selected?find(s,selected):nullptr;
  const WorldSummaryFamily* summary=row?(ipv6?&row->v6:&row->v4):nullptr;
  const WorldDetailFamily* familyDetail=detail&&selected&&!strcmp(detail->code,selected)?(ipv6?&detail->v6:&detail->v4):nullptr;
  const bool matching=familyDetail&&familyDetail->supported&&summary&&summary->supported&&summary->windowEnd==familyDetail->windowEnd;
  const Root* probe=matching&&root<kRoots?&familyDetail->region.roots[root]:nullptr;
  std::string status="国を選択";
  if(!clockSynced)status="時刻未同期 / 状態未確認";
  else if(s.unavailable)status="世界一覧を取得中";
  else if(!summary||!summary->supported)status="このAFの観測なし";
  else if(summary->windowEnd&&now-summary->windowEnd>1800)status="過去の観測";
  else if(matching&&familyDetail->region.quality==Quality::Partial)status="一部取得";
  else if(matching&&familyDetail->region.quality==Quality::Stale)status="過去の観測";
  else if(matching&&familyDetail->region.quality==Quality::Fresh&&familyDetail->region.state==State::Unknown&&!familyDetail->region.baselineReady)status="基準作成中";
  else if(matching)status=familyStateText(familyDetail->region);
  else if(summary->quality==Quality::Partial)status="一部取得";
  else if(summary->quality!=Quality::Fresh)status="データ不足";
  else status="国別詳細を取得中";
  const char* country=selected&&*selected?selected:"国未選択";
  observatory::header(c,p,false,"通信実測","世界の観測　・　RIPE Atlas (RIPE NCC)",!clockSynced||s.unavailable);
  worldMap(c,s,selected,ipv6,now,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);
  const std::string familyName=ipv6?"IPv6":"IPv4";
  observatory::label(c,840,190,392,std::string(country)+"　・　"+familyName+"　・　Root "+char('A'+(root==0?0:root==1?5:10)),24,p.ink);
  observatory::label(c,840,220,392,status,16,matching?qualityColor(familyDetail->region.quality,familyDetail->region.state):p.warn);
  const bool hasRtt=probe&&probe->hasP50;
  observatory::label(c,840,291,392,"RTT 中央値",17,p.muted);
  observatory::label(c,840,350,392,hasRtt?std::to_string(int(probe->p50+0.5f))+" ms":"未取得",42,hasRtt?p.ink:p.warn);
  observatory::label(c,840,396,392,"パケット損失",17,p.muted);
  observatory::label(c,840,435,392,probe&&probe->sent?lossText(probe):"未取得",24,probe&&probe->sent?p.ink:p.warn);
  c.line({840,466},{1232,466},p.rule,1);
  observatory::label(c,840,500,392,"観測Probe",17,p.muted);
  observatory::label(c,840,539,392,probe?std::to_string(probe->reporting)+" / "+std::to_string(probe->expected):"未取得",23,p.ink);
  observatory::label(c,840,578,392,summary&&summary->windowEnd?atText(summary->windowEnd):"集計時刻未確認",16,p.faint);
  c.line({48,649},{1232,649},p.rule,1);
  constexpr const char* actions[]={"IPv4","IPv6","ルートDNS"};
  for(int i=0;i<3;++i){const int x=48+i*395;if(i)c.line({x,663},{x,708},p.rule,1);
    observatory::label(c,x,694,395,actions[i],19,p.accent,true);}
  observatory::footer(c,p,false,notificationVisible,"RIPE Atlas (RIPE NCC)　・　DNS root宛Probe観測。障害判定ではありません");
  if(s.synthetic)observatory::label(c,1000,738,232,"合成データ",16,p.warn,false,true);
  return true;
}
inline int homeRootActionAt(int x,int y,size_t current){
  return otherRoot(current,pixovue::home::detailRegionAt(SceneId::InternetHealth,x,y)-3);
}
inline void renderWorld(Canvas& c,const WorldSnapshot& s,const WorldDetail* detail,const char* selected,bool ipv6,size_t root,bool clockSynced,int64_t now,int width=1280,int height=800){
  const auto p=observatory::palette(true);
  const char* country=selected&&*selected?selected:"国を選択";
  const auto* row=selected?find(s,selected):nullptr;
  const WorldSummaryFamily* summary=row?(ipv6?&row->v6:&row->v4):nullptr;
  const WorldDetailFamily* current=detail&&selected&&!strcmp(detail->code,selected)?(ipv6?&detail->v6:&detail->v4):nullptr;
  const bool matching=current&&current->supported&&summary&&summary->supported&&summary->windowEnd==current->windowEnd;
  const Root* probe=matching&&root<kRoots?&current->region.roots[root]:nullptr;
  observatory::header(c,p,false,"通信実測","国別詳細　・　RIPE Atlas (RIPE NCC)",!clockSynced||s.unavailable,true);
  worldMap(c,s,selected,ipv6,now,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);
  observatory::label(c,840,186,width-888,std::string(country)+"　・　"+(ipv6?"IPv6":"IPv4"),24,p.ink);
  observatory::label(c,840,214,width-888,std::string("Root ")+char('A'+(root==0?0:root==1?5:10))+"　・　"+
    (matching?familyStateText(current->region):clockSynced?"詳細を取得中":"時刻未同期"),16,p.muted);
  const bool rtt=probe&&probe->hasP50;
  observatory::label(c,840,282,width-888,"往復時間の中央値",17,p.muted);
  observatory::label(c,840,333,width-888,rtt?std::to_string(int(probe->p50+0.5f))+" ms":"未取得",36,rtt?p.ink:p.warn);
  c.line({840,368},{width-48,368},p.rule,1);
  observatory::label(c,840,403,width-888,"パケット損失",17,p.muted);
  observatory::label(c,840,449,width-888,probe&&probe->sent?lossText(probe):"未取得",27,p.ink);
  c.line({840,476},{width-48,476},p.rule,1);
  observatory::label(c,840,510,width-888,"集計終了",17,p.muted);
  observatory::label(c,840,552,width-888,current&&current->windowEnd?atText(current->windowEnd):"未確認",22,p.ink);
  c.line({840,578},{width-48,578},p.rule,1);
  observatory::label(c,840,613,width-888,"観測範囲　国・地域の代表点",16,p.muted);
  c.line({48,649},{width-48,649},p.rule,1);
  observatory::label(c,48,692,365,"前へ",18,p.accent,true);
  observatory::label(c,455,692,370,"戻る",18,p.accent,true);
  observatory::label(c,855,692,377,"次へ",18,p.accent,true);
  observatory::footer(c,p,false,false,"RIPE Atlas (RIPE NCC)　・　Probe観測値で障害判定ではありません");
  if(s.synthetic)observatory::label(c,1000,738,232,"合成データ",16,p.warn,false,true);
  (void)height;
}

}
