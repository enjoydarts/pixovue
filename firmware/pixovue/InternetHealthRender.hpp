#pragma once
#include "InternetHealthData.hpp"
#include "InfraWorldMap.hpp"
#include "DisasterMap.hpp"
#include "render.hpp"
#include "HomeRender.hpp"
#include "HomeGlobe.hpp"
#include <ctime>

namespace pixovue::internet_health {
inline constexpr const char* kTargetCountries[]={"JP","KR","TW","SG","AU","US"};
struct MapControlRect{int x,y,w,h;};
inline constexpr MapControlRect kMapRect{416,126,832,470};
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
  using namespace pixovue::home;
  pixovue::home::background(c,Tone::Blue);
  constexpr const char* roots[]={"Root A","Root F","Root K"};
  const auto* row=selected?find(s,selected):nullptr;const auto* summary=row?(ipv6?&row->v6:&row->v4):nullptr;
  const auto* familyDetail=detail&&selected&&!strcmp(detail->code,selected)?(ipv6?&detail->v6:&detail->v4):nullptr;
  const bool matching=familyDetail&&familyDetail->supported&&summary&&summary->supported&&summary->windowEnd==familyDetail->windowEnd;
  const Root* selectedProbe=matching&&root<kRoots?&familyDetail->region.roots[root]:nullptr;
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
  const std::string country=selected&&*selected?selected:"国未選択";
  header(c,country=="JP"?"日本":country,std::string("通信実測　")+(ipv6?"IPv6":"IPv4")+"　"+roots[std::min(root,kRoots-1)]);
  const bool hasRtt=selectedProbe&&selectedProbe->hasP50;
  metric(c,hasRtt?std::to_string(int(selectedProbe->p50+0.5f)):"--","ms",64,360,600,206,hasRtt?ink:muted);
  label(c,68,423,575,hasRtt?"往復時間の中央値":"RTT 未取得",34,ink);
  c.circle({78,461},6,info);
  label(c,98,474,575,status,26,info);
  pixovue::home::globe(c,selected);
  divider(c);
  column(c,0,4,"パケット損失",selectedProbe&&selectedProbe->sent?lossText(selectedProbe):"未取得");
  column(c,1,4,"プローブ",selectedProbe?std::to_string(selectedProbe->reporting)+" / "+
         std::to_string(selectedProbe->expected):"未取得");
  for(int col=2;col<4;++col) {
    const int id=otherRoot(root,col-2);
    const auto* probe=matching?&familyDetail->region.roots[id]:nullptr;
    column(c,col,4,roots[id],probe&&probe->hasP50?std::to_string(int(probe->p50+0.5f))+" ms":"未取得");
  }
  const auto time=summary&&summary->windowEnd?atText(summary->windowEnd):"時刻未確認";
  footer(c,std::string("RIPE Atlas (RIPE NCC)　")+time+" 観測　障害判定ではありません",notificationVisible);
  if(s.synthetic)c.text(1216,notificationVisible?739:757,20,"合成データ",caution,true);
  return true;
}
inline int homeRootActionAt(int x,int y,size_t current){
  return otherRoot(current,pixovue::home::detailRegionAt(SceneId::InternetHealth,x,y)-3);
}
inline void renderWorld(Canvas& c,const WorldSnapshot& s,const WorldDetail* detail,const char* selected,bool ipv6,size_t root,bool clockSynced,int64_t now,int width=1280,int height=800){
  using namespace pixovue::home;
  const auto ink=home::ink,sub=home::muted,accent=home::normal;home::background(c,Tone::Blue);
  home::label(c,184,62,650,"通信実測",34,ink);home::label(c,184,86,650,"RIPE Atlas 公開ProbeによるDNS root宛ICMP観測",19,sub);
  constexpr const char* labels[]={"A","F","K"};
  auto tab=[&](MapControlRect box,const char* label,bool active){c.alphaRect(box.x,box.y+3,box.w,box.h-6,accent,active?48:14);if(active)c.alphaRect(box.x+6,box.y+box.h-4,box.w-12,2,accent,180);c.text(box.x+box.w/2,box.y+box.h/2+7,20,label,active?accent:sub,false,true);};
  tab(kAfControl,ipv6?"IPv6":"IPv4",true);for(size_t i=0;i<3;++i)tab(kRootControls[i],labels[i],root==i);
  worldMap(c,s,selected,ipv6,now,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);legend(c,kMapRect.x,614,true);
  c.text(1248,100,18,std::string("観測 ")+std::to_string(recentReportingCountries(s,ipv6,now))+" / "+std::to_string(s.count),ink,true);
  const auto* summary=find(s,selected);const auto* sf=summary?(ipv6?&summary->v6:&summary->v4):nullptr;const auto* df=detail&&selected&&!strcmp(detail->code,selected)?(ipv6?&detail->v6:&detail->v4):nullptr;const bool matching=df&&df->supported&&sf&&sf->supported&&sf->windowEnd&&sf->windowEnd==df->windowEnd;
  c.rect(394,126,2,562,rgb(0x415269));
  panelText(c,156,30,summary?std::string(summary->code)+(ipv6?" / IPv6":" / IPv4"):"国を選択",ink);
  if(!clockSynced)panelText(c,204,21,"時刻未同期",sub);else if(s.unavailable)panelText(c,204,23,"世界一覧を取得中",sub);else if(!summary)panelText(c,204,22,"一覧情報なし",sub);else if(!sf||!sf->supported)panelText(c,204,21,"このAFの情報なし",sub);else if(!sf->windowEnd)panelText(c,204,21,"基準を準備中",sub);else if(!matching)panelText(c,204,21,"国別詳細を取得中",sub);else panelText(c,204,22,familyStateText(df->region),ink);
  if(matching&&clockSynced&&!s.unavailable&&root<kRoots){
    const auto& r=df->region.roots[root];
    panelText(c,276,22,std::string("Root ")+labels[root]+" / 往復時間の中央値",accent);
    panelText(c,356,54,r.hasP50?std::to_string(int(r.p50+.5f))+" ms":"未取得",ink);
    panelText(c,398,20,"応答 "+std::to_string(r.reporting)+" / "+std::to_string(r.expected)+"　AS "+std::to_string(r.asns),sub);
    panelText(c,431,19,"観測 "+atText(df->windowEnd),sub);
    if(now-df->windowEnd>1800)panelText(c,462,19,"過去の観測です",caution);
    for(size_t i=0;i<kRoots;++i){
      const int y=482+int(i)*74;
      const auto& item=df->region.roots[i];
      c.alphaRect(48,y,326,68,rgb(0x142437),i==root?230:150);
      c.text(60,y+27,20,std::string("Root ")+labels[i],i==root?accent:ink);
      c.text(362,y+27,22,item.hasP50?std::to_string(int(item.p50+.5f))+" ms":"未取得",ink,true);
      home::label(c,60,y+55,302,std::string("95%値 ")+(item.hasP95?std::to_string(int(item.p95+.5f))+" ms":"--")+"　損失 "+lossText(&item),18,sub);
    }
  }else{panelText(c,276,22,"RTT",accent);panelText(c,356,54,"--",muted);panelText(c,398,20,"選択した国のRoot観測を取得中",sub);}
  home::label(c,48,height-34,std::min(1180,width-96),"RIPE Atlas (RIPE NCC) / 公開測定データ　一覧取得 "+atText(s.fetchedAt)+"　障害判定ではありません",18,sub);
  if(s.synthetic)c.text(width-32,height-34,18,"合成データ",caution,true);
}
inline void render(Canvas& c,const Snapshot& s,const char* selected,bool ipv6,size_t root,bool clockSynced,int64_t now,int width=1280,int height=800){
  using namespace pixovue::home;
  const auto ink=home::ink,sub=home::muted,accent=home::normal;home::background(c,Tone::Blue);
  home::label(c,184,62,650,"通信実測",34,ink);home::label(c,184,86,650,"RIPE Atlas 公開ProbeによるDNS root宛ICMP観測",19,sub);
  constexpr const char* labels[]={"A","F","K"};
  const auto* country=find(s,selected);const Family* f=family(country,ipv6);const auto* r=selectedRoot(f,root);
  const bool stale=s.stale||(s.expiresAt&&now>s.expiresAt);worldMap(c,s,selected,ipv6,stale,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h);legend(c,kMapRect.x,614,false);
  auto tab=[&](MapControlRect box,const char* label,bool active){c.alphaRect(box.x,box.y+3,box.w,box.h-6,accent,active?48:14);if(active)c.alphaRect(box.x+6,box.y+box.h-4,box.w-12,2,accent,180);c.text(box.x+box.w/2,box.y+box.h/2+7,20,label,active?accent:sub,false,true);};
  tab(kAfControl,ipv6?"IPv6":"IPv4",true);for(size_t i=0;i<3;++i)tab(kRootControls[i],labels[i],root==i);
  panelText(c,142,31,country?std::string(country->code)+(ipv6?" / IPv6":" / IPv4"):"国を選択",ink);
  if(!clockSynced){panelText(c,190,22,"時刻未同期のため状態は未確認",sub);}
  else if(s.unavailable){panelText(c,194,28,"観測データ未取得",sub);panelText(c,236,20,"取得設定・接続を確認",sub);}
  else if(!f){panelText(c,194,25,"この国は未観測",sub);}
  else if(country&&!(ipv6?country->v6Supported:country->v4Supported)){panelText(c,194,25,"このAFの観測情報なし",sub);panelText(c,232,19,"未対応または対象未選定",sub);}
  else {
    panelText(c,184,22,familyStateText(*f),ink);
    if(stale||f->quality==Quality::Stale)panelText(c,214,17,"過去の観測です",rgb(0xb7c0c8));
    for(size_t i=0;i<kRoots;++i)rootComparison(c,260+42*int(i),labels[i],selectedRoot(f,i),i==root);
    if(r){panelText(c,412,17,std::string("選択中　Root ")+labels[root],accent);panelText(c,458,42,r->hasP50?std::to_string(int(r->p50+0.5f))+" ms":"未取得",ink);panelText(c,481,15,"往復時間の中央値",sub);detailFacts(c,r,522);}
    if(f->hasLastKnown)panelText(c,606,16,std::string("最終確認時: ")+stateText(f->lastKnownState)+" / "+atText(f->lastKnownAt),sub);
  else panelText(c,606,16,std::string("取得　")+atText(s.fetchedAt),sub);
  }
  paragraph(c,32,672,16,820,1,"窓 "+atText(s.windowStart)+" – "+atText(s.windowEnd)+"　取得 "+atText(s.fetchedAt),sub);
  paragraph(c,32,700,16,820,1,"表示対象 "+std::to_string(s.count)+"か国 / IPv4/IPv6別。障害判定ではありません。",sub);
  paragraph(c,32,742,16,s.synthetic?940:1200,1,s.synthetic?"RIPE Atlas (RIPE NCC) / SYNTHETIC FIXTURE":"RIPE Atlas (RIPE NCC) / 公開測定データ",accent);
  if(s.synthetic)c.rect(1000,710,248,48,rgb(0x69582f)),c.text(1124,742,20,"合成データ",rgb(0xffe4a6),false,true);
  if(stale)c.text(width-32,height-28,17,"過去値・更新されていません",rgb(0xc0c7ce),true);
  (void)now;
}
}
