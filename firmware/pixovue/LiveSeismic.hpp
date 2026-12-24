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
  std::array<TsunamiEventTombstone,kTsunamiTombstones> tombstones{};
  size_t areaCount=0;
  size_t tombstoneCount=0,duplicateReports=0,duplicateAreas=0,unknownAreas=0,conflicts=0,overflowAreas=0;
  int64_t recoveryWatermark=0;
  bool tombstoneOverflow=false,coveragePartial=false;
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
inline bool validAreaCode(const std::string& code){return code.size()==3&&std::all_of(code.begin(),code.end(),[](char value){return value>='0'&&value<='9';});}
inline bool knownKindCode(const std::string& code){return code=="51"||code=="52"||code=="53"||code=="62"||code=="00"||code=="50"||code=="60"||code=="71";}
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
    if(x.path({"Report","Body","Tsunami","Observation","Item"})){
      if(!validAreaCode(x.code)||!x.area.station[0]||!x.area.stationWave[0]){++x.result->unknownAreas;x.result->coveragePartial=true;}
      else if(x.result->areaCount<x.result->areas.size()){copy(x.area.code,sizeof(x.area.code),x.code);x.result->areas[x.result->areaCount++]=x.area;}
      else{++x.result->overflowAreas;x.result->coveragePartial=true;}
    }
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Area","Code"}))x.code=c.text;
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Area","Name"}))copy(x.area.name,sizeof(x.area.name),c.text);
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Category","Kind","Name"}))copy(x.area.kind,sizeof(x.area.kind),c.text);
    if(x.path({"Report","Body","Tsunami","Forecast","Item","Category","Kind","Code"}))x.kindCode=c.text;
    if(x.path({"Report","Body","Tsunami","Forecast","Item","FirstHeight","ArrivalTime"})||x.path({"Report","Body","Tsunami","Forecast","Item","FirstHeight","Condition"}))copy(x.area.arrival,sizeof(x.area.arrival),c.text);
    if(x.path({"Report","Body","Tsunami","Forecast","Item"})){
      bool active=x.kindCode=="51"||x.kindCode=="52"||x.kindCode=="53"||x.kindCode=="62";
      const bool known=knownTsunamiAreaCode(x.code.c_str());
      bool local=known&&matchesRegion(x.code.c_str(),x.region.tsunamiCode,x.region.tsunamiCount);
      if(!validAreaCode(x.code)||x.area.name[0]==0||x.area.kind[0]==0||!knownKindCode(x.kindCode)){
        ++x.result->unknownAreas;x.result->coveragePartial=true;
      }else{
        if(!known){++x.result->unknownAreas;x.result->coveragePartial=true;}
        Tsunami* duplicate=nullptr;for(size_t i=0;i<x.result->areaCount;++i)if(!strcmp(x.result->areas[i].code,x.code.c_str())){duplicate=&x.result->areas[i];break;}
        if(duplicate){
          if(!strcmp(duplicate->kindCode,x.kindCode.c_str())&&!strcmp(duplicate->name,x.area.name)&&!strcmp(duplicate->kind,x.area.kind))++x.result->duplicateAreas;
          else{duplicate->conflict=true;++x.result->conflicts;x.result->coveragePartial=true;}
        }else if(x.result->areaCount>=x.result->areas.size()){
          ++x.result->overflowAreas;x.result->coveragePartial=true;
        }else{
        copy(x.area.code,sizeof(x.area.code),x.code);copy(x.area.kindCode,sizeof(x.area.kindCode),x.kindCode);
        x.area.active=active;x.area.local=local;
        x.result->areas[x.result->areaCount++]=x.area;x.result->major|=active;
        }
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
inline int64_t tsunamiTime(const char* value){int64_t parsed=0;return value&&eew::detail::epoch(value,parsed)?parsed:0;}
inline const TsunamiEventTombstone* tsunamiTombstone(const LiveSeismic& ledger,const char* eventId){
  for(size_t i=0;i<ledger.tombstoneCount;++i)if(!strcmp(ledger.tombstones[i].id,eventId))return &ledger.tombstones[i];
  return nullptr;
}
inline void applyTsunamiTombstoneAreas(LiveSeismic& ledger,const char* eventId,const char* reportedAt){
  const int64_t cancelAt=tsunamiTime(reportedAt);
  for(size_t i=0;i<ledger.areaCount;++i){auto& area=ledger.areas[i];if(strcmp(area.id,eventId))continue;
    if(tsunamiTime(area)>cancelAt){area.conflict=true;++ledger.conflicts;ledger.coveragePartial=true;continue;}
    area.cancel=true;area.active=false;area.conflict=false;live_detail::copy(area.reportedAt,sizeof(area.reportedAt),reportedAt);
  }
}
// Event cancellation is independent of the forecast-area list. Store it even
// when the official cancel contains no areas, so delayed reports cannot revive
// the event after reconnect or snapshot merge.
inline bool mergeTsunamiTombstone(LiveSeismic& ledger,const char* eventId,const char* reportedAt,const char* reportType="VTSE41",bool recovered=false){
  if(!eventId||!eventId[0]||strlen(eventId)>=32||!reportedAt||!tsunamiTime(reportedAt)||strcmp(reportType,"VTSE41"))return false;
  const int64_t at=tsunamiTime(reportedAt);
  if(at<=ledger.recoveryWatermark&&!recovered){ledger.coveragePartial=true;return false;}
  for(size_t i=0;i<ledger.tombstoneCount;++i){auto& tomb=ledger.tombstones[i];if(strcmp(tomb.id,eventId))continue;
    const int64_t prior=tsunamiTime(tomb.reportedAt);
    if(at<prior)return false;
    if(at==prior){if(strcmp(tomb.reportType,reportType)){tomb.conflict=true;++ledger.conflicts;ledger.coveragePartial=true;return false;}++ledger.duplicateReports;return false;}
    live_detail::copy(tomb.reportedAt,sizeof(tomb.reportedAt),reportedAt);tomb.conflict=false;
    applyTsunamiTombstoneAreas(ledger,eventId,reportedAt);
    return true;
  }
  if(ledger.tombstoneCount==ledger.tombstones.size()){
    ledger.tombstoneOverflow=true;ledger.coveragePartial=true;ledger.recoveryWatermark=std::max(ledger.recoveryWatermark,at);
    applyTsunamiTombstoneAreas(ledger,eventId,reportedAt);return false;
  }
  auto& tomb=ledger.tombstones[ledger.tombstoneCount++];live_detail::copy(tomb.id,sizeof(tomb.id),eventId);live_detail::copy(tomb.reportedAt,sizeof(tomb.reportedAt),reportedAt);live_detail::copy(tomb.reportType,sizeof(tomb.reportType),reportType);
  applyTsunamiTombstoneAreas(ledger,eventId,reportedAt);
  return true;
}
// Merge explicit updates by official forecast-area code. A partial response or
// missing area never removes the last-known alert. The input is immutable.
inline bool mergeTsunamiArea(LiveSeismic& ledger,const Tsunami& next,bool recovered=false){
  if(!next.code[0]||!tsunamiTime(next))return false;
  if(!live_detail::knownKindCode(next.kindCode)){++ledger.unknownAreas;ledger.coveragePartial=true;return false;}
  if(!knownTsunamiAreaCode(next.code)){++ledger.unknownAreas;ledger.coveragePartial=true;}
  if(tsunamiTime(next)<=ledger.recoveryWatermark&&!recovered){ledger.coveragePartial=true;return false;}
  if(ledger.tombstoneOverflow&&!recovered)return false;
  if(const auto* tomb=tsunamiTombstone(ledger,next.id)){
    for(size_t i=0;i<ledger.areaCount;++i)if(!strcmp(ledger.areas[i].id,next.id)&&!strcmp(ledger.areas[i].code,next.code))return false;
    if(ledger.areaCount==ledger.areas.size()){++ledger.overflowAreas;ledger.coveragePartial=true;return false;}
    auto& canceled=ledger.areas[ledger.areaCount++];canceled=next;canceled.cancel=true;canceled.active=false;live_detail::copy(canceled.reportedAt,sizeof(canceled.reportedAt),tomb->reportedAt);return true;
  }
  for(size_t i=0;i<ledger.areaCount;++i){auto& old=ledger.areas[i];if(strcmp(old.code,next.code)||strcmp(old.id,next.id))continue;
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
      if(tsunamiTime(next)==tsunamiTime(old)&&
         (next.active!=old.active||next.cancel!=old.cancel||strcmp(next.kindCode,old.kindCode)||strcmp(next.name,old.name)||strcmp(next.kind,old.kind)||strcmp(next.arrival,old.arrival)||strcmp(next.wave,old.wave))){old.conflict=true;++ledger.conflicts;ledger.coveragePartial=true;}
      else {++ledger.duplicateAreas;if(recovered&&tsunamiTime(next)==tsunamiTime(old))old.conflict=false;}
      return false;
    }
    if(next.cancel&&strcmp(old.id,next.id))return false;
    old=next;if(next.cancel)old.active=false;return true;
  }
  if(ledger.areaCount>=ledger.areas.size()){++ledger.overflowAreas;ledger.coveragePartial=true;return false;}
  ledger.areas[ledger.areaCount++]=next;if(next.cancel)ledger.areas[ledger.areaCount-1].active=false;return true;
}
// A recovery snapshot can establish display state but cannot notify. When the
// corresponding eligible live report arrives afterward, allow that report once
// even if its state is byte-for-byte equal to the snapshot row.
inline bool mergeTsunamiLiveArea(LiveSeismic& ledger,const Tsunami& next){
  if(ledger.tombstoneOverflow||tsunamiTime(next)<=ledger.recoveryWatermark)return false;
  for(size_t i=0;i<ledger.areaCount;++i){auto& old=ledger.areas[i];if(strcmp(old.code,next.code)||strcmp(old.id,next.id))continue;
    if(tsunamiTime(next)<tsunamiTime(old))return false;
    if(tsunamiTombstone(ledger,next.id)){mergeTsunamiArea(ledger,next);return false;}
    if(tsunamiTime(next)==tsunamiTime(old)){
      if(old.conflict||old.cancel||!next.active)return false;
      if(next.active!=old.active||next.cancel!=old.cancel||strcmp(next.kindCode,old.kindCode)||strcmp(next.name,old.name)||strcmp(next.kind,old.kind)||strcmp(next.arrival,old.arrival)||strcmp(next.wave,old.wave)){
        old.conflict=true;++ledger.conflicts;ledger.coveragePartial=true;return false;
      }
      if(!old.liveReceived&&old.active){old.liveReceived=true;return true;}
      return false;
    }
    if(!mergeTsunamiArea(ledger,next))return false;
    for(size_t i=0;i<ledger.areaCount;++i)if(!strcmp(ledger.areas[i].code,next.code)&&!strcmp(ledger.areas[i].id,next.id)){ledger.areas[i].liveReceived=true;break;}
    return true;
  }
  if(tsunamiTombstone(ledger,next.id)){mergeTsunamiArea(ledger,next);return false;}
  if(!mergeTsunamiArea(ledger,next))return false;
  for(size_t i=0;i<ledger.areaCount;++i)if(!strcmp(ledger.areas[i].code,next.code)&&!strcmp(ledger.areas[i].id,next.id)){ledger.areas[i].liveReceived=true;break;}
  return true;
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
inline void compactTsunamiLedger(LiveSeismic& ledger,int64_t now){
  if(now<=7*86400)return;
  const int64_t cutoff=now-7*86400;
  size_t keep=0;
  for(size_t i=0;i<ledger.areaCount;++i){
    const auto& area=ledger.areas[i];const int64_t at=tsunamiTime(area);
    if(!area.active&&at>0&&at<cutoff){ledger.recoveryWatermark=std::max(ledger.recoveryWatermark,at);continue;}
    ledger.areas[keep++]=area;
  }
  ledger.areaCount=keep;keep=0;
  for(size_t i=0;i<ledger.tombstoneCount;++i){
    const auto& tomb=ledger.tombstones[i];const int64_t at=tsunamiTime(tomb.reportedAt);
    const bool active=std::any_of(ledger.areas.begin(),ledger.areas.begin()+ledger.areaCount,[&](const auto& area){return area.active&&!strcmp(area.id,tomb.id);});
    if(!active&&at>0&&at<cutoff){ledger.recoveryWatermark=std::max(ledger.recoveryWatermark,at);continue;}
    ledger.tombstones[keep++]=tomb;
  }
  ledger.tombstoneCount=keep;
}
inline void normalizeTsunamiLedger(LiveSeismic& ledger,const Region& region,int64_t now){
  int64_t until=0;const bool valid=region.meta.available&&isoEpoch(region.validUntil,until)&&now<until;
  ledger.major=false;ledger.tsunami=true;ledger.valid=true;ledger.canceled=false;
  for(size_t i=0;i<ledger.areaCount;++i){auto& area=ledger.areas[i];area.local=valid&&knownTsunamiAreaCode(area.code)&&matchesRegion(area.code,region.tsunamiCode,region.tsunamiCount);ledger.major|=tsunamiSeverity(area)>0;}
  std::sort(ledger.areas.begin(),ledger.areas.begin()+ledger.areaCount,[](const Tsunami& a,const Tsunami& b){
    const int left=tsunamiSeverity(a),right=tsunamiSeverity(b);
    if(left!=right)return left>right;
    const int area=strcmp(a.code,b.code);
    return area?area<0:strcmp(a.id,b.id)<0;
  });
}
}
