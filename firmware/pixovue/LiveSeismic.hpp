#pragma once
#include <memory>
#include "DisasterTelegram.hpp"
#include "DisasterSnapshot.hpp"

namespace pixovue::ambient {
struct LiveSeismic {
  bool valid=false, tsunami=false, canceled=false, forecastAuthoritative=false;
  int64_t reported=0;
  Quake quake{};
  std::array<Tsunami,kTsunamiRegions> areas{};
  size_t areaCount=0;
  bool major=false;
};
namespace live_detail {
struct Xml {
  XML_Parser parser=nullptr;
  std::vector<eew::detail::Node> stack;
  LiveSeismic* result=nullptr;
  Region region{};
  std::string status,kind,id,report,code,areaCode,areaName,areaIntensity,cityCode,cityName,cityIntensity,kindCode;
  Tsunami area{};
  size_t nodes=0;
  bool bad=false;
  void reject(){bad=true;XML_StopParser(parser,XML_FALSE);}
  bool path(std::initializer_list<const char*> names) const {
    if(stack.size()!=names.size())return false;
    size_t i=0;for(auto name:names)if(stack[i++].name!=name)return false;
    return true;
  }
  bool tail(std::initializer_list<const char*> names) const {
    if(stack.size()<names.size())return false;
    size_t i=stack.size()-names.size();for(auto name:names)if(stack[i++].name!=name)return false;
    return true;
  }
};
inline void start(void* arg,const XML_Char* name,const XML_Char** attrs){
  auto& x=*static_cast<Xml*>(arg);if(x.stack.size()>=40||++x.nodes>100000){x.reject();return;}
  eew::detail::Node c;const char* sep=strchr(name,' ');if(sep){c.ns.assign(name,sep-name);c.name=sep+1;}else c.name=name;
  if(x.stack.empty()&&(c.name!="Report"||c.ns!=eew::detail::rootNs)){x.reject();return;}
  for(;attrs&&*attrs;attrs+=2)if(!strcmp(attrs[0],"description"))c.type=attrs[1];
  x.stack.push_back(std::move(c));
  if(x.path({"Report","Body","Tsunami","Forecast","Item"})||x.path({"Report","Body","Tsunami","Observation","Item"})){x.area={};x.code.clear();x.kindCode.clear();}
  if(x.path({"Report","Body","Intensity","Observation","Pref","Area"})){x.areaCode.clear();x.areaName.clear();x.areaIntensity.clear();}
  if(x.path({"Report","Body","Intensity","Observation","Pref","Area","City"})){x.cityCode.clear();x.cityName.clear();x.cityIntensity.clear();}
}
inline void text(void* arg,const XML_Char* value,int length){auto& x=*static_cast<Xml*>(arg);if(x.stack.empty())return;if(x.stack.back().text.size()+size_t(length)>8192){x.reject();return;}x.stack.back().text.append(value,length);}
inline void copy(char* out,size_t cap,const std::string& value){size_t n=std::min(cap-1,value.size());while(n<value.size()&&n&&(uint8_t(value[n])&0xc0)==0x80)--n;memcpy(out,value.data(),n);out[n]=0;}
inline std::string intensity(const std::string& v){if(v=="5-")return "5弱";if(v=="5+")return "5強";if(v=="6-")return "6弱";if(v=="6+")return "6強";return eew::intensityRank(v)>=0?v:"";}
inline void end(void* arg,const XML_Char*){
  auto& x=*static_cast<Xml*>(arg);if(x.stack.empty()){x.reject();return;}const auto& c=x.stack.back();auto& q=x.result->quake;
  if(c.ns==eew::detail::rootNs&&x.path({"Report","Control","Status"}))x.status=c.text;
  if(c.ns==eew::detail::headNs){
    if(x.path({"Report","Head","EventID"}))x.id=c.text;
    if(x.path({"Report","Head","InfoType"}))x.kind=c.text;
    if(x.path({"Report","Head","ReportDateTime"}))x.report=c.text;
  }
  if(c.ns==eew::detail::bodyNs){
    if(x.path({"Report","Body","Earthquake","OriginTime"}))copy(q.occurredAt,sizeof(q.occurredAt),c.text);
    if(x.path({"Report","Body","Earthquake","Hypocenter","Area","Name"}))copy(q.hypocenter,sizeof(q.hypocenter),c.text);
    if(x.path({"Report","Body","Intensity","Observation","MaxInt"}))copy(q.maxIntensity,sizeof(q.maxIntensity),intensity(c.text));
    const bool areaPath=x.stack.size()>=6&&x.stack[2].name=="Intensity"&&x.stack[3].name=="Observation"&&x.stack[4].name=="Pref";
    if(areaPath&&x.tail({"Area","Code"}))x.areaCode=c.text;
    if(areaPath&&x.tail({"Area","Name"}))x.areaName=c.text;
    if(areaPath&&x.tail({"Area","MaxInt"}))x.areaIntensity=intensity(c.text);
    if(areaPath&&x.tail({"City","Code"}))x.cityCode=c.text;
    if(areaPath&&x.tail({"City","Name"}))x.cityName=c.text;
    if(areaPath&&x.tail({"City","MaxInt"}))x.cityIntensity=intensity(c.text);
    const auto match=[&](const std::string& code,const std::string& name,const std::string& intensity){
      if(!strcmp(x.region.observed,"resolved")&&matchesRegion(code.c_str(),x.region.observedCode,x.region.observedCount)&&!intensity.empty()){
        q.localObserved=true;copy(q.localIntensity,sizeof(q.localIntensity),intensity);copy(q.localName,sizeof(q.localName),name);
      }
    };
    if(x.path({"Report","Body","Intensity","Observation","Pref","Area"}))match(x.areaCode,x.areaName,x.areaIntensity);
    if(x.path({"Report","Body","Intensity","Observation","Pref","Area","City"}))match(x.cityCode,x.cityName,x.cityIntensity);
    if(x.path({"Report","Body","Tsunami","Observation","Item","Area","Code"}))x.code=c.text;
    if(x.path({"Report","Body","Tsunami","Observation","Item","Area","Name"}))copy(x.area.name,sizeof(x.area.name),c.text);
    if(x.path({"Report","Body","Tsunami","Observation","Item","Station","Name"})&&!x.area.stationWave[0])copy(x.area.station,sizeof(x.area.station),c.text);
    if(x.path({"Report","Body","Tsunami","Observation","Item","Station","MaxHeight","DateTime"})&&!x.area.stationWave[0])copy(x.area.stationTime,sizeof(x.area.stationTime),c.text);
    if(x.path({"Report","Body","Tsunami","Observation","Item"})&&x.area.station[0]&&x.area.stationWave[0]&&x.result->areaCount<x.result->areas.size()){
      copy(x.area.code,sizeof(x.area.code),x.code);x.result->areas[x.result->areaCount++]=x.area;
    }
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Area","Code"}))x.code=c.text;
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Area","Name"}))copy(x.area.name,sizeof(x.area.name),c.text);
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Category","Kind","Name"}))copy(x.area.kind,sizeof(x.area.kind),c.text);
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Category","Kind","Code"}))x.kindCode=c.text;
    if(x.path({"Report","Body","Tsunami","Forecast","Item","FirstHeight","ArrivalTime"})||x.path({"Report","Body","Tsunami","Forecast","Item","FirstHeight","Condition"}))copy(x.area.arrival,sizeof(x.area.arrival),c.text);
    if(x.path({"Report","Body","Tsunami","Forecast","Item"})){
      bool active=x.kindCode=="51"||x.kindCode=="52"||x.kindCode=="53"||x.kindCode=="62";
      bool inactive=x.kindCode=="00"||x.kindCode=="50"||x.kindCode=="60"||x.kindCode=="71";
      bool local=matchesRegion(x.code.c_str(),x.region.tsunamiCode,x.region.tsunamiCount);
      if((active||inactive)&&x.code.size()==3&&x.area.name[0]&&x.area.kind[0]&&x.result->areaCount<x.result->areas.size()){
        copy(x.area.code,sizeof(x.area.code),x.code);copy(x.area.kindCode,sizeof(x.area.kindCode),x.kindCode);
        x.area.active=active;x.area.local=local;
        x.result->areas[x.result->areaCount++]=x.area;x.result->major|=active;
      }
    }
  }
  if(c.ns==std::string(eew::detail::rootNs)+"elementBasis1/"){
    if(x.path({"Report","Body","Tsunami","Observation","Item","Station","MaxHeight","TsunamiHeight"})&&!x.area.stationWave[0])copy(x.area.stationWave,sizeof(x.area.stationWave),c.type.empty()?c.text:c.type);
    if(x.path({"Report","Body","Tsunami","Forecast","Item","MaxHeight","TsunamiHeight"}))copy(x.area.wave,sizeof(x.area.wave),c.type.empty()?c.text:c.type);
    if(x.path({"Report","Body","Earthquake","Magnitude"})){char* tail=nullptr;float value=strtof(c.text.c_str(),&tail);if(tail&&!*tail&&std::isfinite(value)&&value>=0&&value<=10)q.magnitude=value;}
  }
  x.stack.pop_back();
}
inline void doctype(void* arg,const XML_Char*,const XML_Char*,const XML_Char*,int){static_cast<Xml*>(arg)->reject();}
}
inline bool parseLiveSeismic(const uint8_t* bytes,size_t length,const char* type,const Region& region,int64_t now,LiveSeismic& out){
  bool tsunami=!strcmp(type,"VTSE41")||!strcmp(type,"VTSE51")||!strcmp(type,"VTSE52");
  bool quake=!strcmp(type,"VXSE51")||!strcmp(type,"VXSE52")||!strcmp(type,"VXSE53")||!strcmp(type,"VXSE61");
  if((!tsunami&&!quake)||!bytes||!length||length>2*1024*1024)return false;
  out.~LiveSeismic();new(&out)LiveSeismic{};
  auto x=std::make_unique<live_detail::Xml>();x->region=region;x->result=&out;
  int64_t until=0;if(!isoEpoch(region.validUntil,until)||now>until)x->region={};
  auto p=XML_ParserCreateNS(nullptr,' ');if(!p)return false;x->parser=p;
  XML_SetUserData(p,x.get());XML_SetElementHandler(p,live_detail::start,live_detail::end);XML_SetCharacterDataHandler(p,live_detail::text);XML_SetStartDoctypeDeclHandler(p,live_detail::doctype);
  bool ok=XML_Parse(p,reinterpret_cast<const char*>(bytes),int(length),XML_TRUE)==XML_STATUS_OK&&!x->bad;XML_ParserFree(p);
  if(!ok||x->status!="通常"||x->id.empty()||x->id.size()>31||!eew::detail::epoch(x->report,out.reported)||out.reported>now||(x->kind!="発表"&&x->kind!="訂正"&&x->kind!="取消"))return false;
  out.valid=true;out.tsunami=tsunami;out.canceled=x->kind=="取消";out.forecastAuthoritative=!strcmp(type,"VTSE41");
  live_detail::copy(out.quake.id,sizeof(out.quake.id),x->id);live_detail::copy(out.quake.reportedAt,sizeof(out.quake.reportedAt),x->report);
  for(size_t i=0;i<out.areaCount;++i){live_detail::copy(out.areas[i].id,sizeof(out.areas[i].id),x->id);live_detail::copy(out.areas[i].reportedAt,sizeof(out.areas[i].reportedAt),x->report);out.areas[i].cancel=out.canceled;}
  if(quake)out.major=eew::intensityRank(out.quake.maxIntensity)>=5||(out.quake.localObserved&&eew::intensityRank(out.quake.localIntensity)>=4);
  return true;
}

inline int tsunamiSeverity(const Tsunami& area){
  if(!area.active||area.cancel)return 0;
  if(!strcmp(area.kindCode,"52")||!strcmp(area.kindCode,"53"))return 3;
  if(!strcmp(area.kindCode,"51"))return 2;
  return !strcmp(area.kindCode,"62")?1:0;
}
inline int64_t tsunamiTime(const Tsunami& area){int64_t value=0;return eew::detail::epoch(area.reportedAt,value)?value:0;}
// Merge explicit updates by official forecast-area code. A partial response or
// missing area never removes the last-known alert. The input is immutable.
inline bool mergeTsunamiArea(LiveSeismic& ledger,const Tsunami& next){
  if(!next.code[0]||!tsunamiTime(next))return false;
  for(size_t i=0;i<ledger.areaCount;++i){auto& old=ledger.areas[i];if(strcmp(old.code,next.code))continue;
    if(tsunamiTime(next)<=tsunamiTime(old)){
      // Recovery can carry a newer measurement with the same forecast version.
      // Update the observation alone; the warning state stays authoritative.
      if(tsunamiTime(next)==tsunamiTime(old)&&!strcmp(next.id,old.id)&&next.station[0]&&next.stationWave[0]){
        int64_t incoming=0,previous=0;
        eew::detail::epoch(next.stationTime,incoming);eew::detail::epoch(old.stationTime,previous);
        if(incoming>=previous&&(!old.stationWave[0]||strcmp(old.stationWave,next.stationWave)||strcmp(old.stationTime,next.stationTime))){
          live_detail::copy(old.station,sizeof(old.station),next.station);live_detail::copy(old.stationWave,sizeof(old.stationWave),next.stationWave);live_detail::copy(old.stationTime,sizeof(old.stationTime),next.stationTime);
          return true;
        }
      }
      return false;
    }
    if(next.cancel&&strcmp(old.id,next.id))return false;
    old=next;if(next.cancel)old.active=false;return true;
  }
  if(ledger.areaCount>=ledger.areas.size()||next.cancel)return false;
  ledger.areas[ledger.areaCount++]=next;return true;
}
inline bool mergeTsunamiObservation(LiveSeismic& ledger,const Tsunami& next){
 if(next.cancel||!next.station[0]||!next.stationWave[0])return false;
 for(size_t i=0;i<ledger.areaCount;++i){
   auto& old=ledger.areas[i];if(strcmp(old.code,next.code)||strcmp(old.id,next.id)||tsunamiTime(next)<tsunamiTime(old))continue;
   int64_t newer=0,prior=0;eew::detail::epoch(next.stationTime,newer);eew::detail::epoch(old.stationTime,prior);if(newer<prior)return false;
   live_detail::copy(old.station,sizeof(old.station),next.station);live_detail::copy(old.stationWave,sizeof(old.stationWave),next.stationWave);live_detail::copy(old.stationTime,sizeof(old.stationTime),next.stationTime);return true;
 }
 return false;
}
inline void normalizeTsunamiLedger(LiveSeismic& ledger,const Region& region,int64_t now){
  int64_t until=0;const bool valid=region.meta.available&&isoEpoch(region.validUntil,until)&&now<until;
  ledger.major=false;ledger.tsunami=true;ledger.valid=true;ledger.canceled=false;
  for(size_t i=0;i<ledger.areaCount;++i){auto& area=ledger.areas[i];area.local=valid&&matchesRegion(area.code,region.tsunamiCode,region.tsunamiCount);ledger.major|=tsunamiSeverity(area)>0;}
  std::stable_sort(ledger.areas.begin(),ledger.areas.begin()+ledger.areaCount,[](const Tsunami& a,const Tsunami& b){return tsunamiSeverity(a)>tsunamiSeverity(b);});
}
}
