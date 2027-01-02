#pragma once
#include "InfraMonitor.hpp"
#include "render.hpp"
#include "InfraWorldMap.hpp"
#include "InfraBrandLogos.hpp"
#include "HomeRender.hpp"
#include "ObservatoryStyle.hpp"
#include <cstdlib>
#include <ctime>



namespace pixovue::infra {
enum class View:uint8_t {Services,World,Aws,Detail};
inline const Color background=rgb(0x0e1929),ink=home::ink,sub=home::muted,accent=home::normal;
inline Color severityColor(const char* s) {
  return !strcmp(s,"major_outage")?rgb(0xe74c4c):!strcmp(s,"partial_outage")?rgb(0xf29d49):
         !strcmp(s,"degraded")?rgb(0xf0d35e):!strcmp(s,"operational")?rgb(0x55b989):rgb(0x788899);
}
inline const char* severityLabel(const char* s) {
  return !strcmp(s,"major_outage")?"重大障害":!strcmp(s,"partial_outage")?"一部障害":
         !strcmp(s,"degraded")?"性能低下":!strcmp(s,"operational")?"正常":
         !strcmp(s,"maintenance")?"メンテナンス":"状態不明";
}
inline const char* serviceLabel(const Service& s) {
  if(!strcmp(s.observationKind,"fetch_error"))return "取得失敗";
  if(!strcmp(s.observationKind,"stale"))return "更新停止";
  if(!strcmp(s.observationKind,"official_status"))return !strcmp(s.observationStatus,"under_maintenance")?"メンテナンス":"正常（公式）";
  if(!strcmp(s.observationKind,"official_incident")){
    if(!strcmp(s.severity,"major_outage"))return "重大障害（公式）";
    if(!strcmp(s.severity,"partial_outage"))return "一部障害（公式）";
    if(!strcmp(s.severity,"degraded"))return "性能低下（公式）";
    return severityLabel(s.severity);
  }
  if(!strcmp(s.observationKind,"no_report"))return "障害公表なし";
  if(!strcmp(s.observationKind,"report_only"))return "告知あり・状態不明";
  if(!strcmp(s.observationKind,"page_only"))return "サイト応答・状態不明";
  if(!strcmp(s.observationKind,"passive")){
    if(!strcmp(s.observationStatus,"responding"))return "API応答確認（実績）";
    if(!strcmp(s.observationStatus,"self_observed_degraded"))return "実測異常";
    if(!strcmp(s.observationStatus,"auth_or_quota"))return "認証・利用枠要確認";
    return "実績不足・状態不明";
  }
  if(strcmp(s.severity,"unknown"))return severityLabel(s.severity);
  if(!s.lastSuccess[0])return "未取得";
  if(!strcmp(s.monitoring,"publication"))return s.eventId[0]?"公表あり":"公表なし";
  if(!strcmp(s.monitoring,"page"))return s.eventId[0]?"公表あり":"公開ページ確認";
  return "状態未公表";
}
inline Color serviceColor(const Service& s){
  if(!strcmp(s.observationKind,"passive"))return !strcmp(s.observationStatus,"responding")||!strcmp(s.observationStatus,"self_observed_degraded")?rgb(0x6ea7cf):rgb(0x788899);
  if(s.observationKind[0]&&strcmp(s.observationKind,"official_status")&&strcmp(s.observationKind,"official_incident"))return rgb(0x788899);
  return severityColor(s.severity);
}
inline bool serviceSnapshotCurrent(const Snapshot& s);
inline const char* qualityLabel(const char* s) {
  return !strcmp(s,"fresh")?"確認済み":!strcmp(s,"partial")?"一部未取得":!strcmp(s,"stale")?"更新停止":
         !strcmp(s,"unavailable")?"取得失敗":"状態不明";
}
inline const char* phaseLabel(const char* s){
  return !strcmp(s,"investigating")?"調査中":!strcmp(s,"identified")?"原因特定":
         !strcmp(s,"monitoring")?"復旧確認中":!strcmp(s,"resolved")||!strcmp(s,"completed")?"復旧":
         !strcmp(s,"scheduled")?"予定":!strcmp(s,"active")||!strcmp(s,"reported")?"発表中":"状態未確定";
}
inline std::string timestamp(const char* at){
  int64_t value=0;if(!at||!*at||!ambient::isoEpoch(at,value))return "未確認";
  const time_t jst=static_cast<time_t>(value+9*3600);struct tm t{};gmtime_r(&jst,&t);
  char result[32]{};strftime(result,sizeof(result),"%m/%d %H:%M",&t);return result;
}
inline std::string elapsed(const Event& e,int64_t asOf=0){
  if(!e.endedAt[0]&&(!strcmp(e.phase,"resolved")||!strcmp(e.phase,"completed")))return "終了時刻未公表";
  int64_t start=0,end=0;if(e.startedAt[0]&&!ambient::isoEpoch(e.startedAt,start))return "時刻未確認";
  if(!start)return "発生時刻未確認";
  if(!e.endedAt[0]||!ambient::isoEpoch(e.endedAt,end))end=asOf?asOf:time(nullptr);
  if(end<start)return "時刻未確認";
  const auto minutes=(end-start)/60;
  if(minutes>=1440)return std::to_string(minutes/1440)+"日 "+std::to_string((minutes%1440)/60)+"時間";
  if(minutes>=60)return std::to_string(minutes/60)+"時間 "+std::to_string(minutes%60)+"分";
  return std::to_string(minutes)+"分";
}
inline constexpr size_t kServicesPerPage=7,kRegionsPerPage=4,kWorldRows=2,kDetailRows=2;
inline constexpr size_t awsGlobalIndex=6,awsUnknownIndex=7,awsExpandedStart=8;
inline constexpr home::Rect navigation(int index,bool portrait=false) {
  const int width=portrait?704:1184;
  const int x=width*index/3;
  return {48+x,portrait?1129:649,width*(index+1)/3-x,52};
}
inline int navigationAt(int x,int y,bool portrait) {
  for(int i=0;i<3;++i)if(navigation(i,portrait).contains(x,y))return i;
  return -1;
}
inline int homeActionAt(int x,int y,bool portrait=false) { return navigationAt(x,y,portrait); }
inline bool retryDetailAt(int x,int y,bool portrait=false) { return navigationAt(x,y,portrait)==0; }
inline int worldPageAt(int x,int y,bool portrait=false) {
  constexpr int actions[]={1,0,2};
  const int nav=navigationAt(x,y,portrait);
  return nav<0?-1:actions[nav];
}
inline constexpr home::Rect serviceNext{948,654,284,56};
inline constexpr home::Rect awsNext=navigation(2),awsBack=navigation(0),detailNext=navigation(2),detailBack=navigation(0);
inline constexpr home::Rect awsGlobal{48,578,302,56},awsUnknown{360,578,266,56};
inline constexpr home::Rect detailMap{48,165,760,470};
inline constexpr home::Rect serviceRow(int i){return {48,202+i*60,1184,60};}
inline constexpr home::Rect awsRow(int i){return {48,215+i*84,1184,84};}
inline constexpr home::Rect eventRow(int i){return {840,176+i*150,392,150};}
inline constexpr home::Rect awsLink{48,654,118,56},returnLink{462,12,160,52};
inline constexpr home::Rect portraitReturnLink{536,132,216,56};
inline bool returnAt(int x,int y,bool portrait=false) {
  return (portrait?portraitReturnLink:returnLink).contains(x,y)||navigation(1,portrait).contains(x,y);
}
inline bool pendingReturnAt(int x,int y,bool portrait=false) { return returnAt(x,y,portrait); }
inline void footerNav(Canvas& c,std::array<std::string_view,3> labels,bool portrait=false) {
  const auto p=observatory::palette(true);
  for(int i=0;i<3;++i) {
    const auto rect=navigation(i,portrait);
    c.rect(rect.x,rect.y,rect.w,1,p.rule);
    if(i)c.rect(rect.x,rect.y+10,1,rect.h-16,p.rule);
    observatory::label(c,rect.x,rect.y+35,rect.w,labels[i],22,p.accent,true);
  }
}
inline void navButton(Canvas& c,home::Rect rect,const char* label) {
  c.alphaRect(rect.x,rect.y+5,rect.w,rect.h-10,accent,22);
  c.alphaRect(rect.x+8,rect.y+rect.h-4,rect.w-16,2,accent,150);
  c.text(rect.x+rect.w/2,rect.y+35,20,label,ink,false,true);
}
inline void shell(Canvas& c,const char* title,const char* quality,const char* at,int w,int h) {
  const auto p=observatory::palette(true);
  std::string subtitle=quality?quality:"状態未確認";
  if(at&&*at)subtitle+="　・　"+timestamp(at);
  observatory::header(c,p,false,title,subtitle,quality&&!strcmp(quality,"stale"));
  (void)w;(void)h;
}
inline void renderServices(Canvas& c,const Snapshot& s,int w,int h,size_t offset=0,const uint8_t* const* cached=nullptr,const size_t* cachedSize=nullptr,bool stale=false) {
  const auto p=observatory::palette(true);
  const bool known=!stale&&serviceSnapshotCurrent(s);
  observatory::header(c,p,false,"サービス稼働",stale?"一覧　・　更新停止":known?std::string("一覧　・　更新 ")+timestamp(s.lastSuccess):"一覧　・　状態未確認",!known,true);
  navButton(c,awsLink,"AWS");
  observatory::label(c,48,183,w-96,"サービス一覧",25,p.ink);
  if(!s.available||!s.serviceCount){
    observatory::label(c,48,287,w-96,s.available?"登録サービスなし":"サービス状況を取得できません",25,p.warn);
    observatory::footer(c,p,false,false,"サービス公式情報");return;
  }
  const size_t shown=std::min<size_t>(kServicesPerPage,offset<s.serviceCount?s.serviceCount-offset:0);
  for(size_t i=0;i<shown;++i){
    const auto& service=s.services[offset+i];const int y=serviceRow(i).y;
    c.line({48,y},{w-48,y},p.rule,1);
    const uint8_t* logo=cached?cached[i]:nullptr;const size_t bytes=cachedSize?cachedSize[i]:0;
    bool drawn=logo&&bytes&&c.logoPng(54,y+12,30,logo,bytes);
    if(!drawn)if(const auto* brand=logos::find(service.id))drawn=c.logoPng(54,y+12,30,brand->png,brand->size);
    const int textX=drawn?108:48;
    observatory::label(c,textX,y+31,650-textX,service.name[0]?service.name:service.id,22,p.ink);
    observatory::label(c,textX,y+55,650-textX,service.observationScope[0]?service.observationScope:
      service.scope[0]?service.scope:"対象範囲未確認",15,p.muted);
    const bool unknown=!strcmp(service.severity,"unknown")||!strcmp(service.quality,"unavailable")||stale;
    observatory::label(c,790,y+34,w-838,stale?"更新停止":serviceLabel(service),20,
      unknown?p.warn:serviceColor(service),false,true);
  }
  c.line({48,638},{w-48,638},p.rule,1);
  if(s.serviceCount>kServicesPerPage)observatory::label(c,527,693,250,std::to_string(offset/kServicesPerPage+1)+" / "+
    std::to_string((s.serviceCount+kServicesPerPage-1)/kServicesPerPage)+"　一覧",16,p.muted);
  if(s.serviceCount>kServicesPerPage)navButton(c,serviceNext,s.serviceCount>offset+shown?"次へ":"先頭へ");
  observatory::footer(c,p,false,false,"サービス提供元の公式情報　・　範囲と更新時刻は行ごとに異なります");
  (void)h;
}
inline int serviceCardAt(int x,int y) {
  for(size_t i=0;i<kServicesPerPage;++i)if(serviceRow(i).contains(x,y))return int(i);
  return -1;
}
inline const char* awsRegionLabel(const Region& region) {
  if(!strcmp(region.severity,"unknown")&&region.covered&&!region.eventId[0])return "公表なし";
  return severityLabel(region.severity);
}
inline size_t awsPageRows(size_t offset,size_t count) {
  if(offset>=count)return 0;
  const size_t stop=offset<awsGlobalIndex?std::min(count,awsGlobalIndex):count;
  return offset<stop?std::min(kRegionsPerPage,stop-offset):0;
}
inline size_t nextAwsPage(size_t offset,size_t count) {
  if(offset>=count)return offset;
  const auto following=offset+awsPageRows(offset,count);
  if(following<awsGlobalIndex||offset>=awsExpandedStart)return following<count?following:offset;
  return awsExpandedStart<count?awsExpandedStart:offset;
}
inline size_t previousAwsPage(size_t offset,size_t count) {
  if(offset==0||offset>=count)return 0;
  if(offset<=kRegionsPerPage)return 0;
  if(offset<=awsExpandedStart)return kRegionsPerPage;
  return (offset-awsExpandedStart)<kRegionsPerPage?awsExpandedStart:offset-kRegionsPerPage;
}
inline void renderAws(Canvas& c,const Snapshot& s,int w,int h,bool stale=false,size_t offset=0) {
  const auto p=observatory::palette(true);
  if(offset>=s.regionCount)offset=0;
  const Region* first=s.regionCount?&s.regions[offset]:nullptr;
  observatory::header(c,p,false,"サービス稼働",std::string("AWS リージョン　・　")+
    (stale?"更新停止":first?std::string(qualityLabel(first->quality))+"　"+timestamp(first->lastSuccess):"状態未確認"),stale||!first,true);
  observatory::label(c,48,183,w-96,"AWS リージョン",25,p.ink);
  navButton(c,returnLink,"戻る");
  if(!s.available||!s.regionCount){observatory::label(c,48,276,w-96,"AWS の地域状況を取得できません",24,p.warn);
    observatory::footer(c,p,false,false,"AWS Health　・　公式ステータス");return;}
  const size_t shown=awsPageRows(offset,s.regionCount);
  for(size_t i=0;i<shown;++i){
    const auto& region=s.regions[offset+i];
    const int y=awsRow(i).y;
    c.rect(48,y,w-96,1,p.rule);
    observatory::label(c,48,y+34,570,region.id,28,p.ink);
    observatory::label(c,48,y+62,570,region.name,20,p.muted);
    observatory::label(c,643,y+48,260,"対象 "+std::to_string(region.covered)+"　・　影響 "+std::to_string(region.affected),18,p.muted);
    observatory::label(c,930,y+36,w-978,awsRegionLabel(region),28,severityColor(region.severity),false,true);
    observatory::label(c,930,y+63,w-978,stale?"更新停止":qualityLabel(region.quality),17,p.muted,false,true);
  }
  const auto shortcut=[&](size_t i,home::Rect b,const char* title){
    if(i>=s.regionCount)return;
    const auto& region=s.regions[i];
    if(region.eventId[0])c.rect(b.x,b.y,b.w,b.h,p.soft);
    observatory::label(c,b.x,b.y+35,b.w,std::string(title)+"　"+awsRegionLabel(region),18,p.ink,true);
  };
  shortcut(awsGlobalIndex,awsGlobal,"グローバル");
  shortcut(awsUnknownIndex,awsUnknown,"未特定");
  footerNav(c,{offset?"前へ":"","戻る",nextAwsPage(offset,s.regionCount)!=offset?"次へ":""});
  observatory::footer(c,p,false,false,"AWS Health　・　公式ステータス");
  (void)h;
}
inline int awsCardAt(int x,int y) {
  for(size_t i=0;i<kRegionsPerPage;++i)if(awsRow(i).contains(x,y))return int(i);
  return -1;
}
struct WorldRow {const Event* event;size_t index;};
inline size_t worldRows(const Snapshot& snapshot,const char* country,WorldRow* rows,size_t capacity){
  size_t count=0;
  for(size_t i=0;i<snapshot.eventCount&&count<capacity;++i){
    const auto& event=snapshot.events[i];
    if(country&&*country){bool matches=false;for(size_t k=0;k<event.countryCount;++k)if(!strcmp(event.countries[k],country))matches=true;if(!matches)continue;}
    rows[count++]={&event,i};
  }
  return count;
}
inline const char* worldEventState(const Event& event){
  if(!strcmp(event.kind,"anomaly"))return event.endedAt[0]?"観測終了":event.verification[0]?event.verification:"検証状況未確認";
  if(event.endedAt[0]||!strcmp(event.phase,"resolved"))return "復旧";
  return phaseLabel(event.phase);
}
inline void renderWorld(Canvas& c,const Snapshot& s,int w,int h,const char* country="",bool stale=false,size_t offset=0) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,false,"世界の通信障害",stale?"世界の掲載観測　・　更新停止":
    std::string("世界の掲載観測　・　")+timestamp(s.worldLastSuccess),stale||!s.worldLastSuccess[0],true);
  infra_world::renderWorldMap(c,s,detailMap.x,detailMap.y,detailMap.w,detailMap.h);
  WorldRow rows[infra::kEvents]{};const size_t count=worldRows(s,country,rows,infra::kEvents);
  const size_t shown=std::min<size_t>(kWorldRows,count>offset?count-offset:0);
  for(size_t i=0;i<shown;++i){const auto& e=*rows[offset+i].event;const int y=eventRow(i).y+20;
    c.line({840,y-20},{w-48,y-20},p.rule,1);
    const bool provider=!strcmp(e.kind,"provider"),anomaly=!strcmp(e.kind,"anomaly");
    const Color type=provider?p.accent:anomaly?p.warn:severityColor(e.severity);
    observatory::label(c,840,y+9,240,e.countryCount?e.countries[0]:"地域未特定",23,p.ink);
    observatory::label(c,1080,y+9,w-1128,provider?"公式発表":anomaly?"Radar異常":"Radar障害",16,type,false,true);
    observatory::label(c,840,y+42,w-888,e.title,18,p.ink);
    const std::string state=worldEventState(e);
    observatory::label(c,840,y+71,w-888,state+"　"+timestamp(e.endedAt[0]?e.endedAt:e.updatedAt),15,p.muted);
    std::string countries;for(size_t k=0;k<e.countryCount&&k<3;++k){if(k)countries+=" / ";countries+=e.countries[k];}
    if(!countries.empty())observatory::label(c,840,y+98,w-888,countries,14,p.faint);
  }
  if(!count)observatory::label(c,840,258,w-888,country&&*country?"選択地域の掲載なし":
    "進行中・過去7日の掲載なし",20,p.muted);
  footerNav(c,{offset>0?"前へ":"","戻る",offset+shown<count?"次へ":""});
  observatory::footer(c,p,false,false,"公式発表 / Cloudflare Radar　・　対象期間内の掲載情報");
  (void)h;
}
inline int worldCardAt(int x,int y) {
  for(size_t i=0;i<kWorldRows;++i)if(eventRow(i).contains(x,y))return int(i);
  return -1;
}
inline void renderDetailPending(Canvas& c,int,int,bool failed=false,bool retryAvailable=true) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,false,"サービス稼働",failed?"詳細取得失敗":"詳細の取得中",failed,true);
  observatory::emptyState(c,p,false,failed?"詳細を取得できませんでした":"障害詳細を取得中",
    failed?retryAvailable?"既知の障害状態は維持します。":"既知の障害状態は維持し、自動再取得を待ちます。":
      "掲載情報を確認しています。");
  footerNav(c,{failed&&retryAvailable?"再取得":"","戻る",""});
  observatory::footer(c,p,false,false,"サービス提供元の公式情報");
}
inline bool detailMatchesSelection(const Detail* detail,const char* selectedId,bool ready) {
  return ready&&detail&&selectedId&&selectedId[0]&&strcmp(detail->event.id,selectedId)==0;
}
inline void renderDetail(Canvas& c,const Detail& d,int w,int h,size_t offset=0) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,false,"サービス稼働","障害の詳細　・　"+
    timestamp(d.event.observedAt[0]?d.event.observedAt:d.event.updatedAt),false,true);
  const int left=48,col=w-96;
  const size_t count=std::min(d.count,kUpdates);
  offset=count?std::min(offset,count-1):0;
  const size_t startIndex=offset/kDetailRows*kDetailRows;
  observatory::label(c,left,178,col,"障害の更新履歴",34,p.ink);
  for(size_t i=0;i<kDetailRows&&startIndex+i<count;++i){
    const auto& update=d.updates[startIndex+i];
    const int y=213+int(i)*112;
    c.line({left,y},{left+col,y},p.rule,1);
    observatory::label(c,left,y+34,col,timestamp(update.at),24,p.accent);
    paragraph(c,left,y+61,22,col-24,2,update.text,ink);
  }
  if(!count)observatory::label(c,left,306,col,"更新履歴なし",25,p.muted);
  std::string scope,services;
  for(size_t i=0;i<d.event.regionCount;++i){if(i)scope+=" / ";scope+=d.event.regions[i];}
  for(size_t i=0;i<d.event.serviceCount;++i){if(i)services+=" / ";services+=d.event.services[i];}
  const auto published=d.event.providerTimeLabel[0]?d.event.providerTimeLabel:d.event.publishedDate;
  observatory::label(c,left,502,col,d.event.title,23,p.ink);
  observatory::label(c,left,542,col,std::string(severityLabel(d.event.severity))+"　・　"+phaseLabel(d.event.phase)+
    "　・　継続 "+elapsed(d.event)+"　・　"+(published[0]?std::string(published):timestamp(d.event.startedAt)),20,severityColor(d.event.severity));
  observatory::label(c,left,580,col/2-20,"対象地域　"+(scope.empty()?"地域未特定":scope),19,p.muted);
  observatory::label(c,left+col/2,580,col/2,"対象サービス　"+(services.empty()?"対象未確認":services),19,p.muted);
  footerNav(c,{startIndex?"前へ":"","戻る",startIndex+kDetailRows<count||d.nextCursor[0]?"次へ":""});
  if(d.event.sourceUrl[0])observatory::label(c,left,h-48,w-96,std::string("公式情報　")+d.event.sourceUrl,17,p.faint);
}
inline bool currentServiceIncident(const Service& service) {
  const bool explicitIncident=!strcmp(service.observationKind,"official_incident");
  const bool legacyIncident=!service.observationKind[0]&&service.eventId[0];
  if(!explicitIncident&&!legacyIncident)return false;
  if(!strcmp(service.quality,"stale")||!strcmp(service.quality,"unavailable"))return false;
  return !strcmp(service.severity,"major_outage")||!strcmp(service.severity,"partial_outage")||!strcmp(service.severity,"degraded");
}
inline bool serviceSnapshotCurrent(const Snapshot& s){
  return s.available&&s.serviceCount&&strcmp(s.quality,"stale")&&strcmp(s.quality,"unavailable");
}
inline size_t incidentCount(const Snapshot& snapshot) {
  if(!serviceSnapshotCurrent(snapshot))return 0;
  size_t count=0;
  for(size_t i=0;i<std::min(snapshot.serviceCount,kServices);++i)count+=currentServiceIncident(snapshot.services[i]);
  return count;
}
inline const Service* incidentAt(const Snapshot& snapshot,size_t index) {
  if(!serviceSnapshotCurrent(snapshot))return nullptr;
  const char* priorities[]={"major_outage","partial_outage","degraded"};
  for(const char* severity:priorities)for(size_t i=0;i<std::min(snapshot.serviceCount,kServices);++i){
    const auto& service=snapshot.services[i];
    if(currentServiceIncident(service)&&!strcmp(service.severity,severity)){if(!index)return &service;--index;}
  }
  return nullptr;
}
inline const Service* homeIncidentTarget(const Snapshot& snapshot,const char* displayedService,
                                        const char* displayedEvent,bool stale) {
  if(stale||!serviceSnapshotCurrent(snapshot))return nullptr;
  if(!displayedService[0])return incidentAt(snapshot,0);
  for(size_t i=0;i<std::min(snapshot.serviceCount,kServices);++i){
    const auto& service=snapshot.services[i];
    if(!strcmp(service.id,displayedService)&&!strcmp(service.eventId,displayedEvent)&&currentServiceIncident(service))
      return &service;
  }
  return nullptr;
}
inline void serviceRing(Canvas& c,Point center,Color color) {
  for(int i=0;i<90;++i){
    const float a=i*.06981317f;
    c.line({center.x+int(150*std::cos(a)),center.y+int(150*std::sin(a))},
           {center.x+int(164*std::cos(a)),center.y+int(164*std::sin(a))},color,5);
  }
}
struct IncidentCounts {
  size_t major=0,partial=0,degraded=0;
  size_t total()const{return major+partial+degraded;}
};
inline IncidentCounts incidentCounts(const Snapshot& s,bool known) {
  IncidentCounts counts;
  if(known)for(size_t i=0;i<s.serviceCount;++i){
    const auto& service=s.services[i];
    if(!currentServiceIncident(service))continue;
    if(!strcmp(service.severity,"major_outage"))++counts.major;
    else if(!strcmp(service.severity,"partial_outage"))++counts.partial;
    else ++counts.degraded;
  }
  return counts;
}
inline const char* priorServiceLabel(const Service& service) {
  if(!service.severity[0]||!strcmp(service.severity,"unknown"))return "未確認";
  return severityLabel(service.severity);
}
inline IncidentCounts previousIncidents(const Snapshot& snapshot) {
  IncidentCounts counts;
  for(size_t i=0;i<std::min(snapshot.serviceCount,kServices);++i){
    const auto& item=snapshot.services[i];
    if(strcmp(item.observationKind,"official_incident")&&(!item.eventId[0]||item.observationKind[0]))continue;
    if(!strcmp(item.severity,"major_outage"))++counts.major;
    else if(!strcmp(item.severity,"partial_outage"))++counts.partial;
    else if(!strcmp(item.severity,"degraded"))++counts.degraded;
  }
  return counts;
}
inline bool renderHome(Canvas& c,const Snapshot& s,View view,bool notificationVisible=false,size_t page=0,bool stale=false,const uint8_t* logo=nullptr,size_t logoBytes=0){
  const auto p=observatory::palette(true);
  if(view==View::World){
    const bool known=s.worldLastSuccess[0]!=0&&!stale;
    size_t official=0,radar=0,ended=0;
    for(size_t i=0;i<s.eventCount;++i){const auto& e=s.events[i];if(e.endedAt[0])++ended;else if(!strcmp(e.kind,"provider"))++official;else ++radar;}
    observatory::header(c,p,false,"世界の通信障害",known?std::string("掲載観測　・　")+timestamp(s.worldLastSuccess):"掲載観測　・　世界情報未取得",!known);
    infra_world::renderWorldMap(c,s,48,165,760,470);
    WorldRow rows[infra::kEvents]{};const size_t count=worldRows(s,"",rows,infra::kEvents);
    for(size_t i=0;i<std::min<size_t>(2,count);++i){
      const auto& e=*rows[i].event;const int y=194+int(i)*135;
      c.line({840,y-22},{1232,y-22},p.rule,1);
      const Color tone=severityColor(e.severity);
      observatory::label(c,840,y+8,270,e.countryCount?e.countries[0]:"地域未特定",23,p.ink);
      observatory::label(c,1110,y+8,122,severityLabel(e.severity),20,tone,false,true);
      observatory::label(c,840,y+40,392,e.title,17,p.muted);
      observatory::label(c,840,y+70,392,std::string(e.kind[0]?e.kind:"掲載事象")+"　"+timestamp(e.updatedAt),15,p.faint);
    }
    if(!count)observatory::label(c,840,252,392,known?"進行中・過去7日の掲載なし":"通信障害情報を取得できません",20,known?p.muted:p.warn);
    c.line({48,649},{1232,649},p.rule,1);
    observatory::label(c,840,581,392,"進行中　公式 "+std::to_string(official)+"　Radar "+std::to_string(radar),17,p.muted);
    observatory::label(c,840,618,392,"終了7日以内　"+std::to_string(ended),17,p.muted);
    footerNav(c,{"","地域別一覧",""});
    observatory::footer(c,p,false,notificationVisible,"公式発表 / Cloudflare Radar　・　対象期間内の掲載情報");
    return true;
  }
  if(view==View::Aws){
    size_t major=0,affected=0;
    for(size_t i=0;i<s.regionCount;++i){major+=!strcmp(s.regions[i].severity,"major_outage");affected+=s.regions[i].affected;}
    const bool known=s.available&&s.regionCount&&!stale;
    observatory::header(c,p,false,"サービス稼働",known?"AWSリージョン　・　"+timestamp(s.regions[0].lastSuccess):"AWSリージョン　・　状態未確認",!known);
    observatory::label(c,48,193,520,"対象リージョンの重大障害",23,p.muted);
    observatory::label(c,48,355,290,known?std::to_string(major):"--",126,major?p.alert:p.ink);
    observatory::label(c,312,355,160,known?"件":"",24,p.muted);
    observatory::label(c,48,410,500,known?"影響サービス　"+std::to_string(affected):"AWS Health の状況を確認できません",19,known?p.muted:p.warn);
    for(size_t i=0;i<std::min<size_t>(3,s.regionCount);++i){
      const auto& region=s.regions[i];const int y=186+int(i)*124;
      c.line({620,y-14},{1232,y-14},p.rule,1);
      observatory::label(c,620,y+14,380,region.name,23,p.ink);
      observatory::label(c,1000,y+14,232,severityLabel(region.severity),21,severityColor(region.severity),false,true);
      observatory::label(c,620,y+43,612,region.id+std::string("　・　対象 ")+std::to_string(region.covered)+"　影響 "+std::to_string(region.affected),15,p.muted);
    }
    c.line({48,649},{1232,649},p.rule,1);
    observatory::label(c,48,692,1184,"AWSリージョン一覧　・　稼働状態は提供元の公表範囲",19,p.accent,true);
    observatory::footer(c,p,false,notificationVisible,"AWS Health　・　公式ステータス");
    return true;
  }
  stale=stale||!strcmp(s.quality,"stale");
  const bool known=!stale&&serviceSnapshotCurrent(s);
  const bool hasPrior=stale&&s.available&&s.lastSuccess[0]&&s.serviceCount;
  const auto counts=incidentCounts(s,known);
  const auto prior=hasPrior?previousIncidents(s):IncidentCounts{};
  const size_t incidents=counts.total();
  const Service* incident=page&&page<=incidents?incidentAt(s,page-1):nullptr;
  std::string subtitle=stale?"更新停止　・　最新状態を確認できません":known?"更新 "+timestamp(s.lastSuccess)+"　・　掲載情報":"掲載サービスの状態未確認";
  observatory::header(c,p,false,"サービス稼働",subtitle,!known);
  const auto shown=hasPrior?prior:counts;
  const Color tone=!known?p.muted:shown.major?p.alert:incidents?p.warn:p.ink;
  observatory::label(c,48,191,540,hasPrior?"前回取得した状態":incident?"障害発生":"公表中の障害・性能低下",25,p.muted);
  observatory::hero(c,p,48,352,540,known||hasPrior?std::to_string(shown.total()):"--",known||hasPrior?"件":"",166);
  observatory::label(c,48,392,540,hasPrior?"更新待ち　・　前回観測 "+timestamp(s.lastSuccess):
    incident?std::string(incident->name)+"　・　"+severityLabel(incident->severity):
    known?"公表中の状態":"サービスデータを取得できません",23,tone);
  if(incident){
    if((!logo||!logoBytes)&&logos::find(incident->id)){const auto* brand=logos::find(incident->id);logo=brand->png;logoBytes=brand->size;}
    if(logo&&logoBytes)c.logoPng(510,410,46,logo,logoBytes);
  }
  const Service* listed[3]{};size_t listedCount=0;
  if(known||hasPrior)for(size_t i=0;i<s.serviceCount&&listedCount<3;++i){
    const auto& item=s.services[i];
    if(known&&item.observationKind[0]&&!strcmp(item.observationKind,"stale"))continue;
    listed[listedCount++]=&item;
  }
  for(size_t i=0;i<listedCount;++i){const auto& item=*listed[i];const int y=198+int(i)*126;
    c.line({620,y-16},{1232,y-16},p.rule,1);
    observatory::label(c,620,y+14,370,item.name,23,p.ink);
    observatory::label(c,990,y+14,242,hasPrior?priorServiceLabel(item):serviceLabel(item),20,hasPrior?p.muted:serviceColor(item),false,true);
    observatory::label(c,620,y+43,612,item.observationScope[0]?item.observationScope:item.scope,16,p.muted);
  }
  if(!listedCount)observatory::label(c,620,252,612,stale?"更新停止":"公表情報を取得できません",20,p.warn);
  const size_t unknown=std::count_if(s.services,s.services+std::min(s.serviceCount,kServices),[](const auto& item){
    return !strcmp(item.severity,"unknown")||!strcmp(item.quality,"unavailable");
  });
  const std::array<std::pair<std::string_view,size_t>,4> summary{{
    {"重大障害",shown.major},{"一部障害",shown.partial},{"性能低下",shown.degraded},{"未確認",unknown},
  }};
  for(size_t i=0;i<summary.size();++i){
    const int x=48+int(i%2)*270,y=449+int(i/2)*91;
    observatory::metric(c,p,x,y,255,summary[i].first,known||hasPrior?std::to_string(summary[i].second)+" 件":"未確認",p.ink);
  }
  c.line({48,649},{1232,649},p.rule,1);
  footerNav(c,{"サービス一覧",s.regionCount?"AWS":"",incidents?"障害詳細":""});
  observatory::footer(c,p,false,notificationVisible,"サービス公式情報　・　状態が未公表のサービスがあります");
  return true;
}

}
