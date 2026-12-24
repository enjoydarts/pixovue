#pragma once
#include <ArduinoJson.h>
#include <algorithm>
#include <cstring>
#include "AmbientData.hpp"

namespace pixovue::infra {
constexpr size_t kServices=64,kRegions=24,kEvents=20,kUpdates=3,kNames=8;
struct Service {char id[32]{},name[48]{},severity[24]{},quality[16]{},scope[48]{},monitoring[16]{},lastSuccess[25]{},eventId[192]{},logoHash[65]{},observationKind[24]{},observationStatus[32]{},observationScope[96]{},observationAt[25]{},passiveStatus[32]{},passiveAt[25]{},passiveScope[96]{};};
struct Region {char id[24]{},name[40]{},severity[24]{},quality[16]{},lastSuccess[25]{},eventId[192]{};unsigned affected=0,covered=0;};
struct Event {char id[192]{},title[96]{},kind[24]{},severity[24]{},phase[24]{},startedAt[25]{},updatedAt[25]{},endedAt[25]{},verification[20]{},providerTimeLabel[72]{},publishedDate[16]{},observedAt[25]{},endedObservedAt[25]{},sourceUrl[160]{},regions[kNames][48]{},services[kNames][48]{};char countries[kNames][4]{};unsigned asns[8]{};bool relatedReport=false;size_t countryCount=0,asnCount=0,regionCount=0,serviceCount=0;};
struct Update {char at[25]{},text[200]{};};
struct Detail {Event event{};Update updates[kUpdates]{};size_t count=0;char nextCursor[128]{};};
struct Snapshot {char revision[64]{},quality[16]{},lastSuccess[25]{},worldQuality[16]{},worldLastSuccess[25]{},nextCursor[128]{};Service services[kServices]{};Region regions[kRegions]{};Event events[kEvents]{};size_t serviceCount=0,regionCount=0,eventCount=0;bool available=false,partial=false;};
inline bool validLogoHash(const char* hash) {
  return strlen(hash)==64 && std::strspn(hash,"0123456789abcdef")==64;
}
template<typename Eligible>
const char* nextLogoHash(const Snapshot& snapshot,size_t pageStart,Eligible eligible) {
  const size_t count=std::min(snapshot.serviceCount,kServices);
  pageStart=std::min(pageStart,count);
  const size_t pageEnd=std::min(pageStart+12,count);
  auto find=[&](size_t first,size_t last)->const char* {
    for(size_t i=first;i<last;++i){
      const char* hash=snapshot.services[i].logoHash;
      if(validLogoHash(hash)&&eligible(hash))return hash;
    }
    return nullptr;
  };
  if(const char* hash=find(pageStart,pageEnd))return hash;
  if(const char* hash=find(0,pageStart))return hash;
  return find(pageEnd,count);
}
template<typename Entry,size_t Count>
size_t logoCacheSlot(const Snapshot& snapshot,const Entry (&entries)[Count],const char* hash) {
  size_t empty=Count;
  for(size_t i=0;i<Count;++i){
    if(!strcmp(entries[i].hash,hash))return i;
    if(empty==Count&&!entries[i].hash[0])empty=i;
  }
  if(empty!=Count)return empty;
  const size_t services=std::min(snapshot.serviceCount,kServices);
  for(size_t i=0;i<Count;++i){
    bool referenced=false;
    for(size_t j=0;j<services;++j){
      if(!strcmp(entries[i].hash,snapshot.services[j].logoHash)){referenced=true;break;}
    }
    if(!referenced)return i;
  }
  return Count;
}
inline bool copy(JsonVariantConst v,char* out,size_t n,bool required=true){const char* s=v.is<const char*>()?v.as<const char*>():nullptr;if(!s){out[0]=0;return !required;}size_t z=strlen(s);if(z>=n)return false;memcpy(out,s,z+1);return true;}
inline bool copyDisplay(JsonVariantConst v,char* out,size_t n,bool required=true){const char* s=v.is<const char*>()?v.as<const char*>():nullptr;if(!s){out[0]=0;return !required;}size_t len=strlen(s),cap=n-1,pos=0;while(pos<len){const auto ch=static_cast<unsigned char>(s[pos]);const size_t seq=ch<0x80?1:ch<0xe0?2:ch<0xf0?3:4;if(pos+seq>len||pos+seq>cap)break;pos+=seq;}memcpy(out,s,pos);out[pos]=0;return true;}
inline bool revision(JsonVariantConst v,char* out,size_t n){if(v.is<const char*>())return copy(v,out,n);if(v.is<uint32_t>()){int z=snprintf(out,n,"%lu",static_cast<unsigned long>(v.as<uint32_t>()));return z>0&&static_cast<size_t>(z)<n;}out[0]=0;return false;}
inline bool sameRevision(JsonVariantConst v,char* out,size_t n){char next[64]{};if(!revision(v,next,sizeof(next)))return false;if(out[0])return !strcmp(out,next);if(strlen(next)>=n)return false;strcpy(out,next);return true;}
inline JsonObjectConst payload(JsonDocument& d,const uint8_t* b,size_t n){if(n>32768||deserializeJson(d,b,n))return {};auto r=d.as<JsonObjectConst>();auto p=r["payload"].as<JsonObjectConst>();return p;}
inline bool decodeSummary(const uint8_t* b,size_t n,Snapshot& out){JsonDocument d;auto p=payload(d,b,n);if(p.isNull())return false;if(!sameRevision(p["revision"],out.revision,sizeof(out.revision))||!copy(p["quality"],out.quality,sizeof(out.quality),false)||!copy(p["lastSuccess"],out.lastSuccess,sizeof(out.lastSuccess),false)||!copy(p["asOf"],out.lastSuccess,sizeof(out.lastSuccess),false)||!copy(p["nextCursor"],out.nextCursor,sizeof(out.nextCursor),false))return false;auto a=p["services"].as<JsonArrayConst>();if(a.isNull())return false;out.partial=out.partial||a.size()>kServices-out.serviceCount;for(auto v:a){if(out.serviceCount==kServices)break;auto& s=out.services[out.serviceCount++];if(!copy(v["id"],s.id,sizeof(s.id))||!copyDisplay(v["name"],s.name,sizeof(s.name))||!copy(v["severity"],s.severity,sizeof(s.severity))||!copy(v["quality"],s.quality,sizeof(s.quality),false)||!copyDisplay(v["scope"],s.scope,sizeof(s.scope),false)||!copy(v["monitoring"],s.monitoring,sizeof(s.monitoring),false)||!copy(v["lastSuccess"],s.lastSuccess,sizeof(s.lastSuccess),false)||!copy(v["eventId"],s.eventId,sizeof(s.eventId),false)||!copy(v["logoHash"],s.logoHash,sizeof(s.logoHash),false))return false;auto o=v["observation"].as<JsonObjectConst>();if(!o.isNull()){if(!copy(o["kind"],s.observationKind,sizeof(s.observationKind),false)||!copy(o["status"],s.observationStatus,sizeof(s.observationStatus),false)||!copyDisplay(o["scope"],s.observationScope,sizeof(s.observationScope),false)||!copy(o["observedAt"],s.observationAt,sizeof(s.observationAt),false))return false;}auto passive=v["passiveEvidence"].as<JsonArrayConst>();if(!passive.isNull())for(auto e:passive){const char* status=e["status"]|"";if(strcmp(status,"responding")&&strcmp(status,"self_observed_degraded"))continue;if(s.passiveStatus[0]&&strcmp(status,"self_observed_degraded"))continue;if(!copy(e["status"],s.passiveStatus,sizeof(s.passiveStatus),false)||!copy(e["windowEnd"],s.passiveAt,sizeof(s.passiveAt),false))return false;const char* producer=e["producer"]|"";const char* route=e["route"]|"";snprintf(s.passiveScope,sizeof(s.passiveScope),"%s / %s",producer,route);}}out.available=true;return true;}
inline bool decodeRegions(const uint8_t* b,size_t n,Snapshot& out){JsonDocument d;auto p=payload(d,b,n);if(p.isNull())return false;if(!sameRevision(p["revision"],out.revision,sizeof(out.revision)))return false;out.regionCount=0;auto a=p["regions"].as<JsonArrayConst>();if(a.isNull())return false;out.partial=out.partial||a.size()>kRegions;for(auto v:a){if(out.regionCount==kRegions)break;auto& r=out.regions[out.regionCount++];if(!copy(v["id"],r.id,sizeof(r.id))||!copyDisplay(v["name"],r.name,sizeof(r.name))||!copy(v["severity"],r.severity,sizeof(r.severity))||!copy(v["quality"],r.quality,sizeof(r.quality),false)||!copy(v["lastSuccess"],r.lastSuccess,sizeof(r.lastSuccess),false)||!copy(v["eventId"],r.eventId,sizeof(r.eventId),false))return false;r.affected=v["affectedCount"]|0;r.covered=v["coveredCount"]|0;}out.available=true;return true;}
inline bool readEvent(JsonObjectConst v,Event& e,bool world){if(!copy(v["id"],e.id,sizeof(e.id))||!copyDisplay(v["title"],e.title,sizeof(e.title))||!copy(v["kind"],e.kind,sizeof(e.kind),world)||!copy(v["severity"],e.severity,sizeof(e.severity))||!copy(v["phase"],e.phase,sizeof(e.phase))||!copy(v["startedAt"],e.startedAt,sizeof(e.startedAt),false)||!copy(v["updatedAt"],e.updatedAt,sizeof(e.updatedAt),false)||!copy(v["endedAt"],e.endedAt,sizeof(e.endedAt),false)||!copyDisplay(v["sourceUrl"],e.sourceUrl,sizeof(e.sourceUrl),false)||!copyDisplay(v["providerTimeLabel"],e.providerTimeLabel,sizeof(e.providerTimeLabel),false)||!copy(v["publishedDate"],e.publishedDate,sizeof(e.publishedDate),false)||!copy(v["observedAt"],e.observedAt,sizeof(e.observedAt),false)||!copy(v["endedObservedAt"],e.endedObservedAt,sizeof(e.endedObservedAt),false))return false;if(world){e.relatedReport=v["relatedReport"]|false;copy(v["verification"],e.verification,sizeof(e.verification),false);auto c=v["countries"].as<JsonArrayConst>();if(!c.isNull())for(auto item:c){if(e.countryCount==kNames)break;if(!copy(item,e.countries[e.countryCount],4))return false;++e.countryCount;}auto as=v["asns"].as<JsonArrayConst>();if(!as.isNull())for(auto item:as){if(e.asnCount==8)break;e.asns[e.asnCount++]=item|0;}}else{auto readNames=[&](const char* key,auto& rows,size_t& count){auto a=v[key].as<JsonArrayConst>();if(a.isNull())return false;for(auto item:a){if(count==kNames)break;if(!copyDisplay(item,rows[count],sizeof(rows[count])))return false;++count;}return true;};if(!readNames("regions",e.regions,e.regionCount)||!readNames("services",e.services,e.serviceCount))return false;}return true;}
inline bool decodeWorld(const uint8_t* b,size_t n,Snapshot& out){JsonDocument d;auto p=payload(d,b,n);if(p.isNull())return false;if(!sameRevision(p["revision"],out.revision,sizeof(out.revision))||!copy(p["quality"],out.worldQuality,sizeof(out.worldQuality),false)||!copy(p["lastSuccess"],out.worldLastSuccess,sizeof(out.worldLastSuccess),false))return false;auto a=p["events"].as<JsonArrayConst>();if(a.isNull())return false;out.eventCount=0;out.partial=out.partial||a.size()>kEvents;for(auto v:a){if(out.eventCount==kEvents)break;if(!readEvent(v.as<JsonObjectConst>(),out.events[out.eventCount++],true))return false;}out.available=true;return true;}
inline bool preserveWorldAfterFetchFailure(Snapshot& fresh,const Snapshot* previous){
  if(!previous||!previous->worldLastSuccess[0]){
    fresh.worldQuality[0]=0;
    fresh.worldLastSuccess[0]=0;
    fresh.eventCount=0;
    fresh.partial=true;
    return false;
  }
  std::strcpy(fresh.worldQuality,"stale");
  std::strcpy(fresh.worldLastSuccess,previous->worldLastSuccess);
  fresh.eventCount=previous->eventCount;
  std::copy_n(previous->events,previous->eventCount,fresh.events);
  fresh.partial=true;
  return true;
}
inline bool worldChanged(const Snapshot* previous,const Snapshot& fresh){
  if(!previous)return true;
  return strcmp(previous->worldQuality,fresh.worldQuality)||
    strcmp(previous->worldLastSuccess,fresh.worldLastSuccess)||
    previous->eventCount!=fresh.eventCount;
}
inline bool decodeDetail(const uint8_t* b,size_t n,Detail& out){JsonDocument d;auto p=payload(d,b,n);if(p.isNull()||!readEvent(p["event"].as<JsonObjectConst>(),out.event,false))return false;auto a=p["updates"].as<JsonArrayConst>();if(a.isNull())return false;Detail x{};if(!readEvent(p["event"].as<JsonObjectConst>(),x.event,false)||!copy(p["nextCursor"],x.nextCursor,sizeof(x.nextCursor),false))return false;for(auto v:a){if(x.count==kUpdates)break;auto& u=x.updates[x.count++];if(!copy(v["at"],u.at,sizeof(u.at))||!copyDisplay(v["text"],u.text,sizeof(u.text)))return false;}out=x;return true;}
}
