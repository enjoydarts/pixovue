#pragma once
#include "DisasterData.hpp"

namespace pixovue::ambient {
struct TyphoonPoint { char at[25]{},label[32]{},center[96]{},direction[32]{}; double latitude=0,longitude=0;bool coordinates=false;int pressure=-1,wind=-1,gust=-1,speed=-1,radius=-1,stormRadius=-1,warningRadius=-1; };
struct TyphoonStorm { char id[16]{},number[16]{},name[48]{},classification[48]{},strength[48]{},size[48]{},reportedAt[32]{}; TyphoonPoint points[8]{}; size_t count=0; };
struct TyphoonSnapshot { Meta meta{}; TyphoonStorm storms[4]{}; size_t count=0,activeCount=0; bool complete=false; };
struct Quake { char id[32]{},reportedAt[32]{},occurredAt[32]{},hypocenter[96]{},maxIntensity[12]{},localName[96]{},localIntensity[12]{}; float magnitude=-1,depth=-1; bool localObserved=false; };
struct Tsunami { char id[32]{},reportedAt[32]{},code[8]{},kindCode[8]{},name[96]{},kind[96]{},arrival[64]{},wave[64]{},station[96]{},stationWave[64]{},stationTime[32]{}; bool cancel=false, active=false, local=false; };
inline constexpr size_t kTsunamiRegions=80;
struct SeismicSnapshot { Meta meta{}; Quake quakes[10]{}; size_t quakeCount=0; Tsunami tsunami[8]{},current[kTsunamiRegions]{}; size_t tsunamiCount=0,currentCount=0; bool earthquakeComplete=false,tsunamiRegionResolved=false,tsunamiNotApplicable=false; };
inline int optionalNumber(JsonVariantConst value,int limit){double v=0;return finiteNumber(value,0,limit,v)?static_cast<int>(std::lround(v)):-1;}
inline bool decodeTyphoons(const uint8_t* b,size_t n,int64_t now,TyphoonSnapshot& out){
  JsonDocument d;if(n>32768||deserializeJson(d,b,n))return false;
  auto r=d.as<JsonObjectConst>();out=TyphoonSnapshot{};
  if(!parseMeta(r,now,out.meta,"jma"))return false;
  if(!out.meta.available)return true;
  auto p=r["payload"].as<JsonObjectConst>();const char* cov=p["coverage"]|"";
  if(p["version"]!=1||(strcmp(cov,"complete")&&strcmp(cov,"partial"))||!p["activeCount"].is<unsigned>())return false;
  JsonArrayConst a=p["storms"].as<JsonArrayConst>();if(a.isNull()||a.size()>16)return false;
  out.activeCount=p["activeCount"].as<unsigned>();out.complete=!strcmp(cov,"complete")&&!out.meta.partial&&a.size()==out.activeCount;
  for(auto v:a){
    if(out.count==4){out.complete=false;break;}
    auto& s=out.storms[out.count++];if(!copyText(v["id"],s.id,sizeof(s.id))||!copyText(v["reportedAt"],s.reportedAt,sizeof(s.reportedAt)))return false;
    copyText(v["number"],s.number,sizeof(s.number),false);copyText(v["name"],s.name,sizeof(s.name),false);
    copyText(v["classification"],s.classification,sizeof(s.classification),false);copyText(v["strength"],s.strength,sizeof(s.strength),false);copyText(v["size"],s.size,sizeof(s.size),false);
    auto pts=v["points"].as<JsonArrayConst>();if(pts.isNull()||pts.size()>16)return false;
    for(auto q:pts){
      if(s.count==8){out.complete=false;break;}
      auto& z=s.points[s.count++];if(!copyText(q["at"],z.at,sizeof(z.at))||!copyText(q["label"],z.label,sizeof(z.label)))return false;
      copyText(q["center"],z.center,sizeof(z.center),false);copyText(q["direction"],z.direction,sizeof(z.direction),false);
      z.coordinates=finiteNumber(q["latitude"],-90,90,z.latitude)&&finiteNumber(q["longitude"],-180,180,z.longitude);
      z.pressure=optionalNumber(q["pressureHpa"],1200);z.wind=optionalNumber(q["windMps"],150);z.gust=optionalNumber(q["gustMps"],200);z.speed=optionalNumber(q["speedKmh"],300);
      z.radius=optionalNumber(q["radiusKm"],3000);z.stormRadius=optionalNumber(q["stormRadiusKm"],3000);z.warningRadius=optionalNumber(q["warningRadiusKm"],3000);
    }
  }
  return true;
}
inline bool matchesRegion(const char* code,const char codes[][8],size_t count){for(size_t i=0;i<count;++i)if(!strcmp(code,codes[i]))return true;return false;}
inline bool decodeSeismic(const uint8_t* b,size_t n,int64_t now,const Region& region,SeismicSnapshot& out){
  JsonDocument d;if(n>32768||deserializeJson(d,b,n))return false;
  auto r=d.as<JsonObjectConst>();out.~SeismicSnapshot();new(&out)SeismicSnapshot{};
  if(!parseMeta(r,now,out.meta,"dmdata"))return false;
  if(!out.meta.available)return true;
  auto p=r["payload"].as<JsonObjectConst>();if(p["version"]!=1)return false;
  const auto e=p["earthquakes"].as<JsonObjectConst>(), t=p["tsunami"].as<JsonObjectConst>();
  const char* ec=e["coverage"]|"",*tc=t["coverage"]|"";
  if((strcmp(ec,"complete")&&strcmp(ec,"partial")&&strcmp(ec,"unknown"))||(strcmp(tc,"partial")&&strcmp(tc,"unknown")))return false;
  out.earthquakeComplete=!strcmp(ec,"complete");int64_t validUntil=0;
  const bool validRegion=region.meta.available&&isoEpoch(region.validUntil,validUntil)&&now<=validUntil;
  const bool observed=validRegion&&!strcmp(region.observed,"resolved");
  out.tsunamiRegionResolved=validRegion&&!strcmp(region.tsunami,"resolved");out.tsunamiNotApplicable=validRegion&&!strcmp(region.tsunami,"not_applicable");
  auto es=e["events"].as<JsonArrayConst>(),ts=t["reports"].as<JsonArrayConst>();if(es.isNull()||ts.isNull()||es.size()>10||ts.size()>6)return false;
  for(auto v:es){
    auto& q=out.quakes[out.quakeCount++];
    if(!copyText(v["id"],q.id,sizeof(q.id))||!copyText(v["reportedAt"],q.reportedAt,sizeof(q.reportedAt)))return false;
    copyText(v["occurredAt"],q.occurredAt,sizeof(q.occurredAt),false);copyText(v["hypocenter"],q.hypocenter,sizeof(q.hypocenter),false);copyText(v["maxIntensity"],q.maxIntensity,sizeof(q.maxIntensity),false);
    double value=0;if(finiteNumber(v["magnitude"],0,10,value))q.magnitude=value;if(finiteNumber(v["depthKm"],0,1000,value))q.depth=value;
    auto obs=v["observations"].as<JsonArrayConst>();if(obs.isNull()||obs.size()>100)return false;
    if(observed)for(auto o:obs){const char* code=o["code"]|"";if(matchesRegion(code,region.observedCode,region.observedCount)){
      if(!copyText(o["name"],q.localName,sizeof(q.localName))||!copyText(o["value"],q.localIntensity,sizeof(q.localIntensity)))return false;
      q.localObserved=true;break;}}
  }
  auto current=t["current"].as<JsonArrayConst>();
  if(!current.isNull()){
    if(current.size()>kTsunamiRegions)return false;
    for(auto a:current){
      auto& z=out.current[out.currentCount++];
      if(!copyText(a["eventId"],z.id,sizeof(z.id))||!copyText(a["reportedAt"],z.reportedAt,sizeof(z.reportedAt))||!copyText(a["code"],z.code,sizeof(z.code))||!copyText(a["kindCode"],z.kindCode,sizeof(z.kindCode))||!copyText(a["name"],z.name,sizeof(z.name))||!copyText(a["kind"],z.kind,sizeof(z.kind))||!a["active"].is<bool>()||!a["canceled"].is<bool>())return false;
      z.active=a["active"].as<bool>();z.cancel=a["canceled"].as<bool>();
      z.local=validRegion&&matchesRegion(z.code,region.tsunamiCode,region.tsunamiCount);
      copyText(a["arrival"],z.arrival,sizeof(z.arrival),false);copyText(a["wave"],z.wave,sizeof(z.wave),false);
      auto stations=a["observations"].as<JsonArrayConst>();if(stations.size()){auto station=stations[0];copyText(station["name"],z.station,sizeof(z.station),false);copyText(station["wave"],z.stationWave,sizeof(z.stationWave),false);copyText(station["time"],z.stationTime,sizeof(z.stationTime),false);}
    }
  }
  if(!out.tsunamiRegionResolved)return true;
  for(auto v:ts){
    auto as=v["areas"].as<JsonArrayConst>();if(as.isNull()||as.size()>100)return false;
    for(auto a:as){
      if(!matchesRegion(a["code"]|"",region.tsunamiCode,region.tsunamiCount))continue;
      if(out.tsunamiCount==8)break;
      auto& z=out.tsunami[out.tsunamiCount++];z.cancel=v["cancel"]|false;
      if(!copyText(v["id"],z.id,sizeof(z.id))||!copyText(v["reportedAt"],z.reportedAt,sizeof(z.reportedAt))||!copyText(a["name"],z.name,sizeof(z.name))||!copyText(a["kind"],z.kind,sizeof(z.kind)))return false;
      copyText(a["arrival"],z.arrival,sizeof(z.arrival),false);copyText(a["wave"],z.wave,sizeof(z.wave),false);
      auto stations=a["observations"].as<JsonArrayConst>();if(stations.size()>4)return false;
      if(stations.size()){auto station=stations[0];copyText(station["name"],z.station,sizeof(z.station),false);copyText(station["wave"],z.stationWave,sizeof(z.stationWave),false);copyText(station["time"],z.stationTime,sizeof(z.stationTime),false);}
    }
  }
  return true;
}
}
