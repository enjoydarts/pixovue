#pragma once

#include "AmbientData.hpp"

namespace pixovue::ambient {

enum class AlertKind : uint8_t { Other=0, Advisory=1, Warning=2, DangerWarning=3, EmergencyWarning=4 };
struct WeatherAlert { char key[64]{}, name[97]{}, target[97]{}; int severity=0, level=0; int64_t issuedAt=0; };
struct WeatherAlerts { Meta meta{}; char revision[160]{}, areaName[97]{}, issuer[97]{}, reason[64]{}; bool fixed=false, lastKnown=false, truncated=false; WeatherAlert alerts[32]{}; size_t count=0, total=0; };
struct Region { Meta meta{}; char revision[160]{}, validUntil[25]{}, weatherCode[8]{}, areaName[97]{}, eew[16]{}, observed[16]{}, tsunami[16]{}; char eewCode[8][8]{}, observedCode[8][8]{}, tsunamiCode[8][8]{}; size_t eewCount=0, observedCount=0, tsunamiCount=0; bool fixed=false, lastKnown=false; };
struct DisasterState { WeatherAlerts alerts{}; Region region{}; bool hasAlerts=false, hasRegion=false, interruptPending=false; };

inline bool decodeRegion(const uint8_t* bytes,size_t length,int64_t now,Region& out) {
  JsonDocument doc; if(deserializeJson(doc,bytes,length)) return false;
  JsonObjectConst r=doc.as<JsonObjectConst>(); Region c{};
  if(!parseMeta(r,now,c.meta,"jma")) return false;
  if(!c.meta.available) { out=c; return true; }
  JsonObjectConst p=r["payload"].as<JsonObjectConst>(); int64_t until=0;
  if(p.isNull()||p["version"]!=1||!copyText(p["areaRevision"],c.revision,sizeof(c.revision))||
     !copyText(p["validUntil"],c.validUntil,sizeof(c.validUntil))||!isoEpoch(c.validUntil,until) ) return false;
  const auto area=p["area"].as<JsonObjectConst>();
  if(!area.isNull()){
    if(!copyText(area["code"],c.weatherCode,sizeof(c.weatherCode))||!copyText(area["name"],c.areaName,sizeof(c.areaName)))return false;
    const char* mode=area["mode"]|"";if(strcmp(mode,"fixed")&&strcmp(mode,"current"))return false;c.fixed=!strcmp(mode,"fixed");
    c.lastKnown=!strcmp(area["locationBasis"]|"","last_known");
  }
  auto read=[&](const char* name,char* state,char codes[][8],size_t& count)->bool {
    JsonObjectConst x=p[name].as<JsonObjectConst>(); const char* s=x["state"]|"";
    if(strcmp(s,"resolved")&&strcmp(s,"ambiguous")&&strcmp(s,"unavailable")&&strcmp(s,"not_applicable"))return false;
    if(!copyText(x["state"],state,16))return false;
    JsonArrayConst a=x["codes"].as<JsonArrayConst>(); if(a.isNull()||a.size()>8)return false;
    for(JsonVariantConst v:a){ if(!copyText(v,codes[count],8)||strlen(codes[count])>7)return false; ++count; } return true;
  };
  if(!read("eew",c.eew,c.eewCode,c.eewCount)||!read("observed",c.observed,c.observedCode,c.observedCount)||!read("tsunami",c.tsunami,c.tsunamiCode,c.tsunamiCount))return false;
  out=c; return true;
}

// Partial or stale feeds can add evidence but never clear an active warning.
inline bool reduceAlerts(DisasterState& state,const WeatherAlerts& next) {
  if(!next.meta.available) { state.alerts.meta.stale=true; state.interruptPending=false; return true; }
  if(state.hasAlerts&&strcmp(state.alerts.revision,next.revision)==0&&next.meta.observedAt<state.alerts.meta.observedAt)return false;
  WeatherAlerts merged=next;
  const bool same=state.hasAlerts&&!strcmp(state.alerts.revision,next.revision);
  if(same&&(next.meta.partial||next.meta.stale||next.truncated)) {
    for(size_t i=0;i<state.alerts.count;i++) { bool found=false; for(size_t j=0;j<merged.count;j++)if(!strcmp(state.alerts.alerts[j].key,merged.alerts[j].key)){found=true;break;}
      if(!found&&merged.count<32)merged.alerts[merged.count++]=state.alerts.alerts[i]; }
    merged.meta.partial=true;
  }
  bool newMajor=false;
  if(!next.meta.stale){
    for(size_t i=0;i<next.count;++i){
      const auto& item=next.alerts[i];
      if(item.severity<2)continue;
      const WeatherAlert* prior=nullptr;
      if(same)for(size_t j=0;j<state.alerts.count;++j)if(!strcmp(item.key,state.alerts.alerts[j].key)){prior=&state.alerts.alerts[j];break;}
      if(!prior||item.severity>prior->severity||item.level>prior->level)newMajor=true;
    }
  }
  std::sort(merged.alerts,merged.alerts+merged.count,[](const WeatherAlert& a,const WeatherAlert& b){return a.severity!=b.severity?a.severity>b.severity:a.level>b.level;});
  merged.total=std::max(merged.total,merged.count);
  state.alerts=merged;state.hasAlerts=true;
  if(newMajor)state.interruptPending=true;
  return true;
}
inline void reduceRegion(DisasterState& state,const Region& next) {
  state.region=next; state.hasRegion=true;
  if(state.hasAlerts&&(!next.meta.available||strcmp(state.alerts.revision,next.revision))) {
    state.alerts.count=0;state.alerts.total=0;state.alerts.meta.available=false;state.alerts.meta.partial=true;
    state.hasAlerts=false;state.interruptPending=false;
  }
}

inline bool decodeWeatherAlerts(const uint8_t* bytes,size_t length,int64_t now,WeatherAlerts& out) {
  JsonDocument doc; if(deserializeJson(doc,bytes,length)) return false;
  JsonObjectConst root=doc.as<JsonObjectConst>(); WeatherAlerts c{};
  if(!parseMeta(root,now,c.meta,"jma")) return false;
  if(!c.meta.available) { copyText(root["reason"],c.reason,sizeof(c.reason),false); out=c; return true; }
  JsonObjectConst p=root["payload"].as<JsonObjectConst>();
  if(p.isNull()||p["version"]!=1||!copyText(p["areaRevision"],c.revision,sizeof(c.revision))||!copyText(p["issuer"],c.issuer,sizeof(c.issuer))) return false;
  // Contract fields are intentionally bounded for fixed-memory firmware.
  const char* coverage=p["coverage"]|""; if(strcmp(coverage,"complete")&&strcmp(coverage,"partial"))return false; c.meta.partial=c.meta.partial||strcmp(coverage,"complete")!=0;
  if(!p["truncated"].is<bool>()||!p["totalActive"].is<unsigned>())return false;
  c.truncated=p["truncated"].as<bool>(); c.total=p["totalActive"].as<unsigned>();
  JsonObjectConst area=p["area"].as<JsonObjectConst>(); if(!copyText(area["name"],c.areaName,sizeof(c.areaName))) return false;
  const char* mode=area["mode"]|""; if(strcmp(mode,"fixed")&&strcmp(mode,"current"))return false; c.fixed=!strcmp(mode,"fixed");
  c.lastKnown=!strcmp(area["locationBasis"]|"","last_known");
  JsonArrayConst a=p["alerts"].as<JsonArrayConst>(); if(a.isNull()||a.size()>32||c.total<a.size()) return false;
  for(JsonVariantConst v:a){ if(!object(v))return false; auto& x=c.alerts[c.count++];
    if(!copyText(v["key"],x.key,sizeof(x.key))||!copyText(v["name"],x.name,sizeof(x.name))||!copyText(v["targetName"],x.target,sizeof(x.target)))return false;
    x.level=v["level"]|0; if(x.level && (x.level<2||x.level>5))return false; const char* k=v["kind"]|""; if(strcmp(k,"other")&&strcmp(k,"advisory")&&strcmp(k,"warning")&&strcmp(k,"danger_warning")&&strcmp(k,"emergency_warning"))return false; x.severity=!strcmp(k,"emergency_warning")?4:!strcmp(k,"danger_warning")?3:!strcmp(k,"warning")?2:!strcmp(k,"advisory")?1:0;
    const char* at=v["issuedAt"]|static_cast<const char*>(nullptr); if(at&&!isoEpoch(at,x.issuedAt))return false;
  }
  out=c; return true;
}

} // namespace pixovue::ambient
