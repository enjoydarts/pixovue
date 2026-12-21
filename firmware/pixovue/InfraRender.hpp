#pragma once
#include "InfraMonitor.hpp"
#include "render.hpp"
#include "InfraWorldMap.hpp"
#include "InfraBrandLogos.hpp"
#include <ctime>

namespace pixovue::infra {
enum class View:uint8_t {Services,World,Aws,Detail};
inline const Color background=rgb(0x101923),panel=rgb(0x182835),ink=rgb(0xeaf1f5),sub=rgb(0x9fb5c4),accent=rgb(0x73d9c7);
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
  if(strcmp(s.severity,"unknown"))return severityLabel(s.severity);
  if(!s.lastSuccess[0])return "未取得";
  if(!strcmp(s.monitoring,"publication"))return s.eventId[0]?"公表あり":"公表なし";
  if(!strcmp(s.monitoring,"page"))return s.eventId[0]?"公表あり":"公開ページ確認";
  return "状態未公表";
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
inline std::string elapsed(const Event& e){
  int64_t start=0,end=0;if(e.startedAt[0]&&!ambient::isoEpoch(e.startedAt,start))return "時刻未確認";
  if(!start)return "発生時刻未確認";
  if(!e.endedAt[0]||!ambient::isoEpoch(e.endedAt,end))end=time(nullptr);
  if(end<start)return "時刻未確認";
  const auto minutes=(end-start)/60;
  if(minutes>=1440)return std::to_string(minutes/1440)+"日 "+std::to_string((minutes%1440)/60)+"時間";
  if(minutes>=60)return std::to_string(minutes/60)+"時間 "+std::to_string(minutes%60)+"分";
  return std::to_string(minutes)+"分";
}
inline void shell(Canvas& c,const char* title,const char* quality,const char* at,int w,int h) {
  c.fill(background);c.text(32,54,38,title,ink);
  c.line({32,80},{w-32,80},rgb(0x34495b),1);
  c.line({32,h-96},{w-32,h-96},rgb(0x34495b),1);
  c.text(32,h-28,20,std::string(qualityLabel(quality))+"　最終確認 "+timestamp(at),sub);
}
inline void renderServices(Canvas& c,const Snapshot& s,int w,int h,size_t offset=0,const uint8_t* const* cached=nullptr,const size_t* cachedSize=nullptr,bool stale=false) {
  shell(c,"サービス稼働",stale?"stale":s.quality,s.lastSuccess,w,h);
  if(!s.available||!s.serviceCount){c.text(64,170,36,s.available?"登録サービスなし":"サービス状況を取得できません",ink);return;}
  const Service* important=nullptr;
  for(size_t i=0;i<s.serviceCount;++i)if(!strcmp(s.services[i].severity,"major_outage")){important=&s.services[i];break;}
  for(size_t i=0;i<12&&offset+i<s.serviceCount;++i){
    const auto& q=s.services[offset+i];const int col=int(i%4),row=int(i/4),x=32+col*308,y=96+row*200;
    c.rect(x,y,292,188,panel);
    bool drawn=false;
    const uint8_t* logo=cached&&cachedSize?cached[i]:nullptr;const size_t size=cached&&cachedSize?cachedSize[i]:0;
    if(logo&&size){c.rect(x+12,y+12,64,64,rgb(0x263645));drawn=c.logoPng(x+16,y+16,56,logo,size);}
    if(!drawn){if(const auto* brand=logos::find(q.id)){c.rect(x+12,y+12,64,64,rgb(0xe8eef1));drawn=c.logoPng(x+16,y+16,56,brand->png,brand->size);}}
    if(!drawn){c.rect(x+12,y+12,64,64,rgb(0x2d4352));const auto label=std::string(q.id).substr(0,3);c.text(x+44,y+53,20,label,ink,false,true);}
    paragraph(c,x+88,y+36,24,192,2,q.name[0]?q.name:q.id,ink);
    c.circle({x+23,y+103},8,severityColor(q.severity));c.text(x+42,y+111,26,serviceLabel(q),ink);
    paragraph(c,x+16,y+143,20,260,1,q.scope[0]?q.scope:"対象範囲未確認",sub);
    c.text(x+16,y+174,18,stale?"更新停止":std::string(qualityLabel(q.quality))+" "+timestamp(q.lastSuccess),sub);
  }
  if(important)c.text(32,h-62,22,std::string(important->name)+"　重大障害",rgb(0xee9294));
  if(s.serviceCount>12)c.text(w-32,h-62,20,std::to_string(offset/12+1)+" / "+std::to_string((s.serviceCount+11)/12)+"　次の一覧",accent,true);
  c.text(w-32,h-28,20,"AWS　世界地図",accent,true);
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
  shell(c,offset?"AWS　その他リージョン":"AWS　リージョン",stale?"stale":first?first->quality:s.quality,first?first->lastSuccess:s.lastSuccess,w,h);
  if(!s.available||!s.regionCount){c.text(64,170,30,"AWS の地域状況を取得できません",ink);return;}
  const size_t count=std::min<size_t>(6,s.regionCount-offset);
  for(size_t i=0;i<count;++i){
    const auto& r=s.regions[offset+i];const int col=int(i%2),row=int(i/2),x=32+col*608,y=96+row*200;
    c.rect(x,y,592,188,panel);c.circle({x+30,y+35},12,severityColor(r.severity));
    paragraph(c,x+54,y+44,30,510,1,r.name,ink);c.text(x+54,y+75,20,r.id,sub);
    c.text(x+20,y+123,29,awsRegionLabel(r),ink);
    c.text(x+20,y+163,21,std::to_string(r.affected)+" 影響サービス　取得対象 "+std::to_string(r.covered),sub);
    c.text(x+570,y+163,19,stale?"更新停止":qualityLabel(r.quality),sub,true);
  }
  if(s.regionCount>6){
    const auto& global=s.regions[6];c.text(32,h-62,20,std::string("グローバル　")+awsRegionLabel(global),severityColor(global.severity));
  }
  if(s.regionCount>7&&s.regions[7].eventId[0])c.text(376,h-62,20,std::string("未特定　")+severityLabel(s.regions[7].severity),severityColor(s.regions[7].severity));
  if(s.regionCount>8){
    const Region* major=nullptr;for(size_t i=8;i<s.regionCount;++i)if(!strcmp(s.regions[i].severity,"major_outage")){major=&s.regions[i];break;}
    if(offset==0){c.text(w-32,h-62,22,std::string("その他 ")+std::to_string(s.regionCount-8)+"地域　"+(major?"重大障害":"障害公表あり"),major?severityColor(major->severity):accent,true);}
    else {c.text(w-32,h-62,22,nextAwsPage(offset,s.regionCount)?"次の地域一覧":"優先6地域に戻る",accent,true);}
  }
  c.text(w-32,h-28,22,"一覧に戻る",accent,true);
}
inline void renderWorld(Canvas& c,const Snapshot& s,int w,int h,const char* country="",bool stale=false) {
  shell(c,"世界の通信障害",stale?"stale":s.worldQuality,s.worldLastSuccess,w,h);
  infra_world::renderWorldMap(c,s,32,96,824,h-192);
  size_t shown=0;
  for(size_t i=0;i<s.eventCount&&shown<3;++i){
    const auto& e=s.events[i];
    if(country&&*country){bool hit=false;for(size_t k=0;k<e.countryCount;++k)if(!strcmp(e.countries[k],country))hit=true;if(!hit)continue;}
    const bool anomaly=!strcmp(e.kind,"anomaly");
    const int y=100+int(shown++)*184;c.rect(880,y,368,172,panel);
    c.circle({903,y+26},9,anomaly?rgb(0xf0d35e):severityColor(e.severity));
    c.text(921,y+33,21,anomaly?"通信異常":"公表障害",ink);
    paragraph(c,896,y+65,22,336,2,e.title,ink);
    std::string state=anomaly?(e.verification[0]?e.verification:"検証状況未確認"):phaseLabel(e.phase);
    c.text(896,y+121,18,state,sub);
    std::string places;for(size_t j=0;j<e.countryCount&&j<3;++j){if(j)places+="　";places+=e.countries[j];}if(e.asnCount)places+="　国内一部網";
    c.text(896,y+150,19,places.empty()?"対象地域未特定":places,sub);
  }
  if(!shown)c.text(896,172,24,country&&*country?"対象の発表なし":"公表事象なし／未確認",sub);
  const int japan=infra_world::statusFor(s,"JP");
  c.text(32,h-62,22,std::string("日本　")+(japan==2?"公表障害あり":japan==1?"通信異常":!strcmp(s.worldQuality,"fresh")?"公表なし":"不明"),ink);
  c.text(880,h-62,20,country&&*country?std::string("絞込 ")+country:"国を選択して絞込",accent);
  c.text(w-32,h-28,20,"一覧に戻る",accent,true);
}
inline void renderDetailPending(Canvas& c,int w,int h,bool failed=false) {
  c.fill(background);c.text(32,54,38,"障害の詳細",ink);c.line({32,80},{w-32,80},rgb(0x34495b),1);c.line({32,h-96},{w-32,h-96},rgb(0x34495b),1);
  c.text(52,180,34,failed?"詳細を取得できませんでした":"詳細を読み込んでいます",ink);
  c.text(52,240,24,failed?"接続を確認して再取得します":"公式発表の内容を取得しています",sub);
  c.text(w-32,h-28,22,"戻る",accent,true);
}
inline bool detailMatchesSelection(const Detail* detail,const char* selectedId,bool ready) {
  return ready&&detail&&selectedId&&selectedId[0]&&strcmp(detail->event.id,selectedId)==0;
}
inline void renderDetail(Canvas& c,const Detail& d,int w,int h) {
  shell(c,"障害の詳細","fresh",d.event.updatedAt,w,h);
  c.rect(32,96,576,h-192,panel);c.rect(624,96,w-656,h-192,panel);
  c.circle({58,126},10,severityColor(d.event.severity));paragraph(c,80,134,30,500,2,d.event.title,ink);
  c.text(52,218,28,severityLabel(d.event.severity),severityColor(d.event.severity));
  c.text(52,255,21,phaseLabel(d.event.phase),sub);
  c.text(52,320,22,"経過時間",sub);c.text(52,374,48,elapsed(d.event),ink);
  c.text(52,422,21,std::string("発生 ")+timestamp(d.event.startedAt)+"　更新 "+timestamp(d.event.updatedAt),sub);
  c.text(52,474,21,"対象地域",sub);
  std::string region;for(size_t i=0;i<d.event.regionCount;++i){if(i)region+=" / ";region+=d.event.regions[i];}
  paragraph(c,52,514,23,536,2,region.empty()?"地域未特定":region,ink);
  c.text(52,577,21,"対象サービス",sub);
  std::string services;for(size_t i=0;i<d.event.serviceCount;++i){if(i)services+=" / ";services+=d.event.services[i];}
  paragraph(c,52,613,23,536,2,services.empty()?"対象未確認":services,ink);
  if(d.event.sourceUrl[0])paragraph(c,52,674,18,536,1,d.event.sourceUrl,sub);
  c.text(648,141,30,"更新履歴",ink);
  for(size_t i=0;i<std::min<size_t>(d.count,3);++i){
    const int y=186+int(i)*166;c.text(648,y,21,timestamp(d.updates[i].at),accent);
    paragraph(c,648,y+36,22,w-696,4,d.updates[i].text,ink);
    if(i<2)c.line({648,y+142},{w-52,y+142},rgb(0x34495b),1);
  }
  if(d.nextCursor[0])c.text(w-32,h-62,22,"次の更新",accent,true);
  c.text(w-32,h-28,22,"戻る",accent,true);
}
}
