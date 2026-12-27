#pragma once
#include "InfraMonitor.hpp"
#include "render.hpp"
#include "InfraWorldMap.hpp"
#include "InfraBrandLogos.hpp"
#include "HomeRender.hpp"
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
inline constexpr home::Rect awsLink{420,12,96,52},returnLink{462,12,160,52};
inline void navButton(Canvas& c,home::Rect rect,const char* label) {
  c.alphaRect(rect.x,rect.y+5,rect.w,rect.h-10,accent,22);
  c.alphaRect(rect.x+8,rect.y+rect.h-4,rect.w-16,2,accent,150);
  c.text(rect.x+rect.w/2,rect.y+35,20,label,ink,false,true);
}
inline void shell(Canvas& c,const char* title,const char* quality,const char* at,int w,int h) {
  home::background(c,home::Tone::Blue);
  home::label(c,184,60,254,title,34,ink);
  home::label(c,184,88,w-216,std::string(qualityLabel(quality))+"　最終確認 "+timestamp(at),18,sub);
  c.alphaRect(32,h-96,w-64,1,sub,38);
}
inline void renderServices(Canvas& c,const Snapshot& s,int w,int h,size_t offset=0,const uint8_t* const* cached=nullptr,const size_t* cachedSize=nullptr,bool stale=false) {
  shell(c,"サービス稼働",stale?"stale":s.quality,s.lastSuccess,w,h);
  navButton(c,awsLink,"AWS");
  if(!s.available||!s.serviceCount){c.text(64,170,36,s.available?"登録サービスなし":"サービス状況を取得できません",ink);return;}
  const Service* important=nullptr;
  for(size_t i=0;i<s.serviceCount;++i)if(!strcmp(s.services[i].severity,"major_outage")&&strcmp(s.services[i].observationKind,"fetch_error")&&strcmp(s.services[i].observationKind,"stale")){important=&s.services[i];break;}
  for(size_t i=0;i<12&&offset+i<s.serviceCount;++i){
    const auto& q=s.services[offset+i];const int col=int(i%4),row=int(i/4),x=32+col*308,y=96+row*200;
    bool drawn=false;
    const uint8_t* logo=cached&&cachedSize?cached[i]:nullptr;const size_t size=cached&&cachedSize?cachedSize[i]:0;
    if(logo&&size){drawn=c.logoPng(x+16,y+16,56,logo,size);}
    if(!drawn){if(const auto* brand=logos::find(q.id)){c.rect(x+12,y+12,64,64,rgb(0xe8eef1));drawn=c.logoPng(x+16,y+16,56,brand->png,brand->size);}}
    if(!drawn){c.circle({x+44,y+42},30,home::info);const auto label=std::string(q.id).substr(0,3);c.text(x+44,y+49,20,label,background,false,true);}
    paragraph(c,x+88,y+36,24,192,2,q.name[0]?q.name:q.id,ink);
    c.circle({x+23,y+103},8,serviceColor(q));c.text(x+42,y+111,q.observationKind[0]?21:26,serviceLabel(q),ink);
    const char* displayScope=q.observationScope[0]?q.observationScope:q.scope[0]?q.scope:"対象範囲未確認";
    paragraph(c,x+16,y+143,19,260,1,displayScope,sub);
    std::string footer=stale?"更新停止":std::string(qualityLabel(q.quality))+" "+timestamp(q.observationAt[0]?q.observationAt:q.lastSuccess);
    if(!stale&&q.passiveStatus[0]&&strcmp(q.observationKind,"passive"))footer=std::string(!strcmp(q.passiveStatus,"responding")?"API実績あり":"実測異常")+" "+timestamp(q.passiveAt);
    c.text(x+16,y+174,18,footer,stale||!strcmp(q.quality,"stale")?home::caution:ink);
    if(i<11&&offset+i+1<s.serviceCount)c.alphaRect(x+8,y+188,276,1,sub,32);
  }
  if(important)paragraph(c,32,h-62,20,500,1,std::string(important->name)+"　重大障害",rgb(0xee9294));
  if(s.serviceCount>12)c.text(w-32,h-62,20,std::to_string(offset/12+1)+" / "+std::to_string((s.serviceCount+11)/12)+"　次の一覧",accent,true);

}
inline int serviceCardAt(int x,int y) {
  for(int i=0;i<12;++i){const int left=32+(i%4)*308,top=96+(i/4)*200;if(x>=left&&x<left+292&&y>=top&&y<top+188)return i;}
  return -1;
}
inline const char* awsRegionLabel(const Region& region) {
  if(!strcmp(region.severity,"unknown")&&region.covered&&!region.eventId[0])return "公表なし";
  return severityLabel(region.severity);
}
inline size_t nextAwsPage(size_t offset,size_t count) {
  if(count<=8)return 0;
  if(offset==0)return 8;
  return offset+6<count?offset+6:0;
}
inline void renderAws(Canvas& c,const Snapshot& s,int w,int h,bool stale=false,size_t offset=0) {
  if(offset>=s.regionCount)offset=0;
  const Region* first=s.regionCount?&s.regions[0]:nullptr;
  shell(c,"AWS　リージョン",stale?"stale":first?first->quality:s.quality,first?first->lastSuccess:s.lastSuccess,w,h);
  if(!s.available||!s.regionCount){c.text(64,170,30,"AWS の地域状況を取得できません",ink);return;}
  const size_t count=std::min<size_t>(6,s.regionCount-offset);
  for(size_t i=0;i<count;++i){
    const auto& r=s.regions[offset+i];const int col=int(i%2),row=int(i/2),x=32+col*608,y=96+row*200;
    c.circle({x+30,y+35},12,severityColor(r.severity));
    paragraph(c,x+54,y+44,30,510,1,r.name,ink);c.text(x+54,y+75,20,r.id,ink);
    paragraph(c,x+20,y+123,27,548,1,awsRegionLabel(r),ink);
    paragraph(c,x+20,y+163,19,395,1,std::to_string(r.affected)+" 影響サービス　取得対象 "+std::to_string(r.covered),sub);
    c.text(x+570,y+163,19,stale?"更新停止":qualityLabel(r.quality),sub,true);
  }
  if(s.regionCount>6){
    const auto& global=s.regions[6];c.text(32,h-62,20,std::string("グローバル　")+awsRegionLabel(global),severityColor(global.severity));
  }
  if(s.regionCount>7&&s.regions[7].eventId[0])paragraph(c,376,h-62,18,300,1,std::string("未特定　")+severityLabel(s.regions[7].severity),severityColor(s.regions[7].severity));
  if(s.regionCount>8){
    const Region* major=nullptr;for(size_t i=8;i<s.regionCount;++i)if(!strcmp(s.regions[i].severity,"major_outage")){major=&s.regions[i];break;}
    if(offset==0){paragraph(c,w-390,h-62,18,358,1,std::string("その他 ")+std::to_string(s.regionCount-8)+"地域　"+(major?"重大障害":"障害公表あり"),major?severityColor(major->severity):accent);}
    else {c.text(w-32,h-62,22,nextAwsPage(offset,s.regionCount)?"次の地域一覧":"優先6地域に戻る",accent,true);}
  }
  navButton(c,returnLink,"一覧に戻る");
}
inline int awsCardAt(int x,int y) {
  for(int i=0;i<6;++i){const int left=32+(i%2)*608,top=96+(i/2)*200;if(x>=left&&x<left+592&&y>=top&&y<top+188)return i;}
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
inline constexpr int worldMapX=424;
inline void renderWorld(Canvas& c,const Snapshot& s,int w,int h,const char* country="",bool stale=false,size_t offset=0) {
  shell(c,"世界の通信障害",stale?"stale":s.worldQuality,s.worldLastSuccess,w,h);
  infra_world::renderWorldMap(c,s,worldMapX,96,824,h-192);
  c.rect(411,96,2,h-192,rgb(0x415269));
  WorldRow rows[infra::kEvents]{};const size_t count=worldRows(s,country,rows,infra::kEvents);
  const size_t shown=std::min<size_t>(5,count>offset?count-offset:0);
  for(size_t i=0;i<shown;++i){
    const auto& e=*rows[offset+i].event;
    const bool anomaly=!strcmp(e.kind,"anomaly"),provider=!strcmp(e.kind,"provider");
    const int y=100+int(i)*108;
    const Color marker=e.endedAt[0]?rgb(0x7cbfb9):provider?rgb(0x9d8aef):anomaly?rgb(0xf0d35e):severityColor(e.severity);
    c.circle({55,y+23},9,marker);
    c.text(73,y+29,20,provider?"公式地域障害":anomaly?(e.relatedReport?"Radar関連異常":"Radar通信異常"):"Radar障害",ink);
    paragraph(c,48,y+57,18,336,1,e.title,ink);
    std::string state=worldEventState(e);
    if(anomaly&&e.endedAt[0]&&!strcmp(e.verification,"UNVERIFIED"))state+="・未検証";
    std::string countries;for(size_t k=0;k<e.countryCount&&k<3;++k){if(k)countries+="/";countries+=e.countries[k];}
    const std::string when=timestamp(e.endedAt[0]?e.endedAt:e.updatedAt);
    paragraph(c,48,y+83,15,336,1,countries+"　"+state+"　"+when,sub);
  }
  const size_t active=std::count_if(rows,rows+count,[](const WorldRow& row){return !row.event->endedAt[0];});
  if(!count)c.text(48,172,20,country&&*country?"選択地域の公表なし":!strcmp(s.worldQuality,"fresh")?"対象の進行中・過去7日公表なし": "Radar情報を取得できていません",sub);
  const std::string countLabel="進行中公表 "+std::to_string(active)+"　終了7日 "+std::to_string(count-active);
  paragraph(c,32,690,17,300,1,countLabel,accent);
  if(count>5)c.text(400,690,18,std::to_string(offset/5+1)+" / "+std::to_string((count+4)/5),accent,true);
  c.circle({worldMapX+12,h-67},7,rgb(0xc74e55));c.text(worldMapX+26,h-62,18,"通信障害",sub);
  c.circle({worldMapX+170,h-67},7,rgb(0xf0d06a));c.text(worldMapX+184,h-62,18,"通信異常",sub);
  c.circle({worldMapX+328,h-67},7,rgb(0x9d8aef));c.text(worldMapX+342,h-62,18,"公式地域障害",sub);
  c.circle({worldMapX+528,h-67},7,rgb(0x7cbfb9));c.text(worldMapX+542,h-62,18,"終了7日以内",sub);
  paragraph(c,32,h-62,18,340,1,country&&*country?std::string("絞込 ")+country:"国を選択して絞込",accent);
}
inline int worldCardAt(int x,int y) {
  for(int i=0;i<5;++i){const int top=100+i*108;if(x>=32&&x<400&&y>=top&&y<top+100)return i;}
  return -1;
}
inline void renderDetailPending(Canvas& c,int w,int h,bool failed=false) {
  (void)h;
  home::background(c,home::Tone::Blue);home::label(c,184,64,w-216,"障害の詳細",34,ink);
  home::label(c,184,88,w-216,failed?"接続を確認して再取得します":"公式発表の内容を取得しています",20,sub);
  c.text(52,180,34,failed?"詳細を取得できませんでした":"詳細を読み込んでいます",ink);
  c.text(52,240,24,failed?"接続を確認して再取得します":"公式発表の内容を取得しています",sub);
  navButton(c,returnLink,"戻る");
}
inline bool detailMatchesSelection(const Detail* detail,const char* selectedId,bool ready) {
  return ready&&detail&&selectedId&&selectedId[0]&&strcmp(detail->event.id,selectedId)==0;
}
inline void renderDetail(Canvas& c,const Detail& d,int w,int h) {
  shell(c,"障害の詳細","fresh",d.event.observedAt[0]?d.event.observedAt:d.event.updatedAt,w,h);
  const int split=w/2, left=52, right=split+36;
  const int col=split-left-26;
  c.rect(split,130,2,h-255,rgb(0x384f63));
  c.circle({left+10,140},10,severityColor(d.event.severity));
  home::label(c,left+34,152,col-34,severityLabel(d.event.severity),34,mix(severityColor(d.event.severity),ink,.45f));
  paragraph(c,left,206,30,col,2,d.event.title,ink);
  c.text(left,294,23,std::string("進行状況　")+phaseLabel(d.event.phase),sub);
  c.text(left,352,22,"継続時間",sub);
  home::label(c,left+135,354,col-135,elapsed(d.event),39,ink);
  std::string published=d.event.providerTimeLabel[0]?d.event.providerTimeLabel:d.event.publishedDate;
  if(!published.empty())paragraph(c,left,400,20,col,1,std::string(d.event.providerTimeLabel[0]?"公式発表　":"掲載日　")+published,sub);
  else home::label(c,left,400,col,std::string("発生 ")+timestamp(d.event.startedAt)+"　更新 "+timestamp(d.event.updatedAt),20,sub);
  c.text(left,464,22,"対象地域",accent);
  std::string region;for(size_t i=0;i<d.event.regionCount;++i){if(i)region+=" / ";region+=d.event.regions[i];}
  paragraph(c,left,502,24,col,2,region.empty()?"地域未特定":region,ink);
  c.text(left,589,22,"対象サービス",accent);
  std::string services;for(size_t i=0;i<d.event.serviceCount;++i){if(i)services+=" / ";services+=d.event.services[i];}
  paragraph(c,left,627,24,col,2,services.empty()?"対象未確認":services,ink);
  c.text(right,152,29,"更新履歴",ink);
  if(!d.count)c.text(right,215,23,"更新履歴なし",sub);
  for(size_t i=0;i<std::min<size_t>(d.count,3);++i){
    const int y=202+int(i)*169;
    c.text(right,y,21,timestamp(d.updates[i].at),accent);
    paragraph(c,right,y+38,23,w-right-left,4,d.updates[i].text,ink);
  }
  if(d.event.sourceUrl[0])home::label(c,left,h-60,w-360,std::string("公式情報　")+d.event.sourceUrl,20,sub);
  if(d.nextCursor[0])navButton(c,{w-262,h-97,230,50},"次の更新");
  navButton(c,returnLink,"戻る");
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
inline bool renderHome(Canvas& c,const Snapshot& s,View view,bool notificationVisible=false,size_t page=0,bool stale=false,const uint8_t* logo=nullptr,size_t logoBytes=0){
  using namespace pixovue::home;
  pixovue::home::background(c,Tone::Blue);
  if(view==View::World){
    const bool known=s.worldLastSuccess[0]!=0;size_t official=0,radar=0,endedOfficial=0,endedRadar=0;
    for(size_t i=0;i<s.eventCount;++i){const auto& e=s.events[i];const bool provider=!strcmp(e.kind,"provider");if(e.endedAt[0]){if(provider)++endedOfficial;else ++endedRadar;}else{if(provider)++official;else ++radar;}}
    header(c,"世界の通信・地域障害",known?std::string("公式発表 / Cloudflare Radar / ")+timestamp(s.worldLastSuccess):"公式発表とRadarの観測");
    infra_world::renderWorldMap(c,s,596,124,620,372);const size_t active=official+radar;
    metric(c,known?std::to_string(active):"未取得",known?"件":"",64,367,520,176,known?(active?issue:normal):muted);
    label(c,70,430,520,known?"進行中の公表・異常":"世界情報を取得できません",28);divider(c);
    column(c,0,3,"公式発表",known?std::to_string(official)+"件":"未取得",known?std::to_string(endedOfficial)+"件 終了":"状態未確認",official?issue:known?ink:muted);
    column(c,1,3,"Radar観測",known?std::to_string(radar)+"件":"未取得",known?std::to_string(endedRadar)+"件 終了":"状態未確認",radar?caution:known?ink:muted);
    column(c,2,3,"対象",known?std::to_string(s.eventCount)+"件":"未取得",known?qualityLabel(s.worldQuality):"世界情報未取得",known?ink:muted);
    footer(c,"公式発表 / Cloudflare Radarの観測情報",notificationVisible);return true;
  }
  if(view==View::Aws){
    size_t major=0,affected=0;for(size_t i=0;i<s.regionCount;++i){major+=!strcmp(s.regions[i].severity,"major_outage");affected+=s.regions[i].affected;}
    header(c,"AWS リージョン",s.available?qualityLabel(s.quality):"状況を取得できません");
    const bool known=s.available&&s.regionCount;metric(c,known?std::to_string(major):"—",known?"件":"",64,367,500,190,major?issue:known?normal:muted);label(c,70,430,500,known?"重大障害":"状態未確認",28);
    c.circle({1010,290},104,rgb(0x263b4a));c.circle({1010,290},73,rgb(0x3a5968));c.text(1010,318,42,"AWS",ink,false,true);divider(c);
    column(c,0,3,"リージョン",known?std::to_string(s.regionCount):"—",known?"確認対象":"取得できません",known?ink:muted);column(c,1,3,"影響",known?std::to_string(affected):"—",known?"影響サービス":"データ未取得",known?ink:muted);column(c,2,3,"重大障害",known?std::to_string(major):"—",known?qualityLabel(s.quality):"状態未確認",major?issue:known?normal:muted);
    footer(c,"AWS Health / 公式ステータス",notificationVisible);return true;
  }
  stale=stale||!strcmp(s.quality,"stale");
  const bool known=!stale&&serviceSnapshotCurrent(s);
  const size_t incidents=known?incidentCount(s):0;
  const auto* incident=page&&page<=incidents?incidentAt(s,page-1):nullptr;
  const auto ring=[&](Color color){serviceRing(c,{960,292},color);};
  if(incident){
    const auto tone=!strcmp(incident->severity,"major_outage")?issue:caution;
    header(c,"サービス稼働","進行中の障害　"+std::to_string(page)+" / "+std::to_string(incidents));
    home::label(c,64,304,690,incident->name,90,ink);
    home::label(c,64,423,690,severityLabel(incident->severity),64,tone);
    if(!logo||!logoBytes)if(const auto* brand=logos::find(incident->id)){
      logo=brand->png;logoBytes=brand->size;
      const auto color=rgb(std::strtoul(brand->hex,nullptr,16));
      // Dark built-in marks need contrast against the navy background.
      if(54*color.r+183*color.g+19*color.b < 64*256)c.circle({960,292},76,rgb(0x6b8298));
    }
    if(!logo||!logoBytes||!c.logoPng(896,228,128,logo,logoBytes)){
      ring(tone);
      c.circle({960,292},118,rgb(0x263b4a));
      c.text(960,333,108,"!",tone,false,true);
    }
    divider(c);
    const char* impact=incident->observationScope[0]?incident->observationScope:incident->scope;
    column(c,0,3,"影響範囲",impact[0]?impact:"未確認","公式発表");
    column(c,1,3,"最終確認",timestamp(incident->observationAt[0]?incident->observationAt:incident->lastSuccess),"JST");
    column(c,2,3,"監視対象",std::to_string(s.serviceCount),"サービス");
    footer(c,"サービス提供元の公式発表",notificationVisible);
    return true;
  }
  const auto summary=incidentCounts(s,known);
  const auto major=summary.major,partial=summary.partial;
  header(c,"サービス稼働",stale?"更新停止":known?"最終確認 "+timestamp(s.lastSuccess)+" JST":"状態未確認");
  const auto tone=!known?muted:major?issue:incidents?caution:normal;
  metric(c,known?std::to_string(incidents):"--",known?"件":"",64,365,600,198,tone);
  home::label(c,64,442,675,stale?"最新のサービス状況を確認できません":
              known?"障害・性能低下を公表中":"サービスデータを取得できません",34,ink);
  ring(tone);
  c.text(960,257,28,"監視対象",muted,false,true);
  c.text(960,358,88,s.serviceCount?std::to_string(s.serviceCount):"--",ink,false,true);
  divider(c);
  const char* kinds[]={"重大障害","一部障害","性能低下"};
  const size_t counts[]={major,partial,summary.degraded};
  for(int i=0;i<3;++i)column(c,i,3,kinds[i],known?std::to_string(counts[i])+"件":"未確認",{},
                            counts[i]?(i?caution:issue):ink);
  footer(c,"サービス提供元の公開情報 / 状態が未公表の場合があります",notificationVisible);
  return true;
}
}
