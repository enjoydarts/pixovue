#pragma once
#include <memory>
#include "DisasterSnapshot.hpp"

namespace pixovue::history {
struct Entry {
  char id[41]{},hypocenter[97]{},occurred[25]{},reported[25]{},intensity[16]{},local[97]{},localIntensity[16]{};
  float magnitude=-1,depth=-1;
  double latitude=0,longitude=0;
  bool coordinates=false,canceled=false;
};
struct Observation {char code[16]{},name[97]{},intensity[16]{},unit[16]{};};
struct Page {
  ambient::Meta meta{};
  char coverage[12]{},coveredFrom[25]{},asOf[25]{},nextCursor[513]{};
  Entry entries[20]{};size_t count=0;
};
struct Detail {
  ambient::Meta meta{};Entry event{};Observation observations[800]{};size_t count=0;char nextCursor[513]{},coverage[12]{};
};
inline bool text(JsonVariantConst value,char* dst,size_t size){return ambient::copyText(value,dst,size,false);}
inline bool entry(JsonVariantConst v,Entry& e){
  if(!ambient::object(v)||!ambient::copyText(v["id"],e.id,sizeof(e.id)))return false;
  text(v["hypocenter"],e.hypocenter,sizeof(e.hypocenter));text(v["occurredAt"],e.occurred,sizeof(e.occurred));text(v["reportedAt"],e.reported,sizeof(e.reported));text(v["maxIntensity"],e.intensity,sizeof(e.intensity));
  double n=0;if(ambient::finiteNumber(v["magnitude"],0,10,n))e.magnitude=n;if(ambient::finiteNumber(v["depthKm"],0,1000,n))e.depth=n;
  e.coordinates=ambient::finiteNumber(v["latitude"],-90,90,e.latitude)&&ambient::finiteNumber(v["longitude"],-180,180,e.longitude);
  e.canceled=v["cancel"]|false;return true;
}
inline void local(JsonVariantConst v,Entry& e){text(v["name"],e.local,sizeof(e.local));text(v["intensity"],e.localIntensity,sizeof(e.localIntensity));}
inline bool decodePage(const uint8_t* bytes,size_t len,int64_t now,Page& page){
  JsonDocument d;if(!bytes||len>32768||deserializeJson(d,bytes,len))return false;
  page.~Page();new(&page)Page{};
  if(!ambient::parseMeta(d.as<JsonObjectConst>(),now,page.meta,"dmdata"))return false;
  if(!page.meta.available)return true;
  auto p=d["payload"].as<JsonObjectConst>();if(p["version"]!=1||strcmp(p["kind"]|"","earthquake"))return false;
  const char* coverage=p["coverage"]|"";if(strcmp(coverage,"complete")&&strcmp(coverage,"partial")&&strcmp(coverage,"unknown"))return false;
  if(!text(p["coverage"],page.coverage,sizeof(page.coverage))||!text(p["coveredFrom"],page.coveredFrom,sizeof(page.coveredFrom))||!text(p["asOf"],page.asOf,sizeof(page.asOf))||!text(p["nextCursor"],page.nextCursor,sizeof(page.nextCursor)))return false;
  JsonArrayConst items=p["items"].as<JsonArrayConst>();if(items.isNull()||items.size()>20)return false;
  for(auto v:items){auto& e=page.entries[page.count++];if(!entry(v,e))return false;local(v["localObservation"],e);}
  return true;
}
struct TsunamiEntry {char id[41]{},reported[25]{},type[12]{},area[96]{},kind[64]{},wave[64]{};unsigned areas=0;bool canceled=false;};
struct TsunamiPage {ambient::Meta meta{};char coverage[12]{},coveredFrom[25]{},nextCursor[513]{};TsunamiEntry entries[10]{};size_t count=0;};
inline bool decodeTsunamiPage(const uint8_t* bytes,size_t len,int64_t now,TsunamiPage& page){
  JsonDocument d;if(!bytes||len>32768||deserializeJson(d,bytes,len))return false;
  page.~TsunamiPage();new(&page)TsunamiPage{};
  if(!ambient::parseMeta(d.as<JsonObjectConst>(),now,page.meta,"dmdata"))return false;
  if(!page.meta.available)return true;
  auto p=d["payload"].as<JsonObjectConst>();if(p["version"]!=1||strcmp(p["kind"]|"","tsunami"))return false;
  text(p["coverage"],page.coverage,sizeof(page.coverage));text(p["coveredFrom"],page.coveredFrom,sizeof(page.coveredFrom));text(p["nextCursor"],page.nextCursor,sizeof(page.nextCursor));
  auto items=p["items"].as<JsonArrayConst>();if(items.isNull()||items.size()>10)return false;
  for(auto v:items){auto& e=page.entries[page.count++];if(!ambient::copyText(v["id"],e.id,sizeof(e.id)))return false;
    text(v["reportedAt"],e.reported,sizeof(e.reported));text(v["type"],e.type,sizeof(e.type));e.canceled=v["cancel"]|false;e.areas=v["areaCount"]|0;
    auto a=v["areas"][0];text(a["name"],e.area,sizeof(e.area));text(a["kind"],e.kind,sizeof(e.kind));text(a["wave"],e.wave,sizeof(e.wave));
  }
  return true;
}
inline bool decodeDetail(const uint8_t* bytes,size_t len,int64_t now,Detail& detail){
  JsonDocument d;if(!bytes||len>32768||deserializeJson(d,bytes,len))return false;
  detail.~Detail();new(&detail)Detail{};
  if(!ambient::parseMeta(d.as<JsonObjectConst>(),now,detail.meta,"dmdata"))return false;
  if(!detail.meta.available)return true;
  auto p=d["payload"].as<JsonObjectConst>();if(p["version"]!=1||!entry(p["event"],detail.event))return false;
  local(p["localObservation"],detail.event);text(p["coverage"],detail.coverage,sizeof(detail.coverage));text(p["nextCursor"],detail.nextCursor,sizeof(detail.nextCursor));
  auto obs=p["observations"].as<JsonArrayConst>();if(obs.isNull()||obs.size()>100)return false;
  for(auto v:obs){auto& o=detail.observations[detail.count++];if(!ambient::copyText(v["code"],o.code,sizeof(o.code))||!ambient::copyText(v["name"],o.name,sizeof(o.name))||!ambient::copyText(v["value"],o.intensity,sizeof(o.intensity))||!text(v["unit"],o.unit,sizeof(o.unit)))return false;}
  return true;
}
}
