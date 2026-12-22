#pragma once

#include <ArduinoJson.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

namespace pixovue::internet_health {
inline constexpr size_t kMaxCountries=40, kRoots=3;
inline constexpr size_t kWorldMaxCountries=250;
inline constexpr size_t kWorldProductionCountries=249;
#if defined(ESP_PLATFORM)
class WorldJsonAllocator final:public ArduinoJson::Allocator {
 public:void* allocate(size_t size)override{return heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}void deallocate(void* ptr)override{heap_caps_free(ptr);}void* reallocate(void* ptr,size_t size)override{return heap_caps_realloc(ptr,size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
};
inline WorldJsonAllocator worldJsonAllocator;
#endif
enum class Quality:uint8_t{Unknown=0,Fresh=1,Partial=2,Stale=3};
enum class Reason:uint8_t{None=0,LowCoverage=1,TooFewAsns=2,NoSamples=3,FetchFailed=4,SchemaInvalid=5,BaselineWarming=6,MetadataStale=7,CohortChanged=8,Unsupported=9,Budget=10,Stale=11,DuplicateConflict=12,TargetChanged=13};
enum class State:uint8_t{Unknown=0,WithinBaseline=1,Watch=2,SuspectedDegradation=3};
struct Root {uint16_t measurement=0,expected=0,reporting=0,asns=0,sent=0,received=0;float p50=0,p95=0;Quality quality=Quality::Unknown;Reason reason=Reason::None;bool hasP50=false,hasP95=false;};
struct Family {Quality quality=Quality::Unknown;State state=State::Unknown;Reason reason=Reason::None;bool baselineReady=false;Root roots[kRoots]{};State lastKnownState=State::Unknown;int64_t lastKnownAt=0;bool hasLastKnown=false;};
struct Country {char code[3]{};Family v4{},v6{};bool v4Supported=false,v6Supported=false;};
struct Snapshot {uint8_t count=0;Country countries[kMaxCountries]{};char revision[65]{},cohortVersion[65]{},sourceLabel[81]{};int64_t windowStart=0,windowEnd=0,asOf=0,fetchedAt=0,expiresAt=0;bool synthetic=false,hasAsOf=false,partial=false,stale=false,unavailable=true;};
struct WorldSummaryFamily {Quality quality=Quality::Unknown;State state=State::Unknown;Reason reason=Reason::None;bool baselineReady=false,supported=false;int64_t windowEnd=0;uint16_t reporting=0;};
struct WorldCountry {char code[3]{};WorldSummaryFamily v4{},v6{};};
struct WorldSnapshot {uint16_t count=0;WorldCountry countries[kWorldMaxCountries]{};char sourceLabel[81]{};int64_t fetchedAt=0;bool synthetic=false,unavailable=true;};
struct WorldDetailFamily {Family region{};int64_t windowEnd=0,fetchedAt=0,asOf=0;bool supported=false,hasAsOf=false;};
struct WorldDetail {char code[3]{};WorldDetailFamily v4{},v6{};int64_t fetchedAt=0;bool synthetic=false,unavailable=true;};
inline bool text(const JsonVariantConst& v,char* out,size_t cap){if(!v.is<const char*>())return false;const char* s=v.as<const char*>();const size_t n=strlen(s);if(!n||n>=cap)return false;memcpy(out,s,n+1);return true;}
inline bool exactKeys(const JsonObjectConst& o,const char* const* keys,size_t count){if(o.size()!=count)return false;size_t found=0;for(JsonPairConst pair:o){bool match=false;for(size_t i=0;i<count;++i)if(pair.key()==keys[i]){match=true;break;}if(!match)return false;++found;}return found==count;}
inline bool version(const char* s){if(!s||!*s||strlen(s)>64)return false;for(;*s;++s)if(!((*s>='A'&&*s<='Z')||(*s>='a'&&*s<='z')||(*s>='0'&&*s<='9')||*s=='.'||*s=='_'||*s==':'||*s=='-'))return false;return true;}
inline bool timestamp(const JsonVariantConst& v,int64_t& out){
  if(!v.is<const char*>())return false;
  const char* s=v.as<const char*>();
  if(strlen(s)!=20||s[4]!='-'||s[7]!='-'||s[10]!='T'||s[13]!=':'||s[16]!=':'||s[19]!='Z')return false;
  int y=0,mo=0,d=0,h=0,mi=0,se=0;if(sscanf(s,"%4d-%2d-%2dT%2d:%2d:%2dZ",&y,&mo,&d,&h,&mi,&se)!=6||y<2020||mo<1||mo>12||d<1||d>31||h>23||mi>59||se>59)return false;
  const bool leap=(y%4==0&&(y%100!=0||y%400==0));const int monthDays[]={31,leap?29:28,31,30,31,30,31,31,30,31,30,31};if(d>monthDays[mo-1])return false;
  y-=mo<=2;const int era=(y>=0?y:y-399)/400;const unsigned yoe=static_cast<unsigned>(y-era*400);const unsigned doy=(153*(mo+(mo>2?-3:9))+2)/5+d-1;const unsigned doe=yoe*365+yoe/4-yoe/100+doy;const int64_t days=int64_t(era)*146097+doe-719468;out=days*86400+h*3600+mi*60+se;return true;
}
inline bool epochSeconds(const JsonVariantConst& v,int64_t& out){if(!v.is<uint32_t>())return false;out=v.as<uint32_t>();return true;}
inline bool numberOrNull(const JsonVariantConst& v,float& out,bool& present){present=false;if(v.isNull())return true;if(!v.is<float>()&&!v.is<double>()&&!v.is<int>()&&!v.is<unsigned>())return false;const double n=v.as<double>();if(!std::isfinite(n)||n<0||n>1000000)return false;out=static_cast<float>(n);present=true;return true;}
inline bool decodeFamily(const JsonVariantConst& value,Family& out,uint8_t af,int64_t windowEnd){
  if(!value.is<JsonObjectConst>())return false;
  auto o=value.as<JsonObjectConst>();
  constexpr const char* keys[]={"q","s","r","b","roots","lastKnownState","lastKnownAt"};if(!exactKeys(o,keys,7))return false;
  if(!o["q"].is<uint8_t>()||o["q"].as<uint8_t>()>3||!o["s"].is<uint8_t>()||o["s"].as<uint8_t>()>3||!o["r"].is<uint8_t>()||o["r"].as<uint8_t>()>13||!o["b"].is<bool>()||!o["roots"].is<JsonArrayConst>())return false;
  auto roots=o["roots"].as<JsonArrayConst>();if(roots.size()>kRoots)return false;
  out.quality=static_cast<Quality>(o["q"].as<uint8_t>());out.state=static_cast<State>(o["s"].as<uint8_t>());out.reason=static_cast<Reason>(o["r"].as<uint8_t>());out.baselineReady=o["b"].as<bool>();
  for(auto& root:out.roots)root=Root{};
  int previous=-1;for(auto row:roots){if(!row.is<JsonArrayConst>())return false;auto t=row.as<JsonArrayConst>();if(t.size()!=10)return false;
    Root r;if(!t[0].is<uint16_t>()||!t[1].is<uint16_t>()||!t[2].is<uint16_t>()||!t[3].is<uint16_t>()||!t[4].is<uint16_t>()||!t[5].is<uint16_t>()||!t[8].is<uint8_t>()||t[8].as<uint8_t>()>3||!t[9].is<uint8_t>()||t[9].as<uint8_t>()>13)return false;
    r.measurement=t[0].as<uint16_t>();r.expected=t[1].as<uint16_t>();r.reporting=t[2].as<uint16_t>();r.asns=t[3].as<uint16_t>();r.sent=t[4].as<uint16_t>();r.received=t[5].as<uint16_t>();
    r.quality=static_cast<Quality>(t[8].as<uint8_t>());r.reason=static_cast<Reason>(t[9].as<uint8_t>());
    constexpr uint16_t v4Ids[]={1009,1004,1001},v6Ids[]={2009,2004,2001};const uint16_t* ids=af==4?v4Ids:v6Ids;int order=-1;for(int j=0;j<3;++j)if(r.measurement==ids[j])order=j;
    if(order<=previous||r.expected>20||r.reporting>r.expected||r.asns>r.reporting||r.received>r.sent||r.sent<r.reporting||r.sent>uint32_t(r.reporting)*100u||!numberOrNull(t[6],r.p50,r.hasP50)||!numberOrNull(t[7],r.p95,r.hasP95)||(r.hasP50&&r.p50<=0)||(r.hasP95&&r.p95<=0)||(r.hasP50&&r.p50>60000)||(r.hasP95&&r.p95>60000)||(r.received==0)!=(!r.hasP50)||(r.hasP95&&(r.reporting<20||!r.hasP50||r.p95<r.p50))||(r.quality==Quality::Fresh&&(r.expected<10||r.reporting<10||r.asns<3||double(r.reporting)/r.expected<.7)))return false;
    previous=order;
    out.roots[order]=r;
  }
  if(o["lastKnownState"].isNull()){if(!o["lastKnownAt"].isNull())return false;}
  else {if(!o["lastKnownState"].is<uint8_t>()||o["lastKnownState"].as<uint8_t>()<1||o["lastKnownState"].as<uint8_t>()>3||!timestamp(o["lastKnownAt"],out.lastKnownAt)||out.lastKnownAt>windowEnd)return false;out.lastKnownState=static_cast<State>(o["lastKnownState"].as<uint8_t>());out.hasLastKnown=true;}
  if((!out.baselineReady&&out.state!=State::Unknown)||(out.state!=State::Unknown&&out.quality!=Quality::Fresh)||(out.quality==Quality::Fresh&&roots.size()!=kRoots))return false;
  if(out.quality==Quality::Fresh)for(const auto& root:out.roots)if(root.quality!=Quality::Fresh)return false;
  return true;
}
inline bool decode(const uint8_t* bytes,size_t length,int64_t now,Snapshot& output){
  if(!bytes||!length||length>32768)return false;
  JsonDocument doc;
  if(deserializeJson(doc,bytes,length,DeserializationOption::NestingLimit(8)))return false;
  auto env=doc.as<JsonObjectConst>();constexpr const char* envelopeKeys[]={"source","observedAt","fetchedAt","expiresAt","status","payload"};if(!exactKeys(env,envelopeKeys,6)||!env["source"].is<const char*>()||strcmp(env["source"],"ripe-atlas")||!timestamp(env["fetchedAt"],output.fetchedAt)||!timestamp(env["expiresAt"],output.expiresAt)||output.fetchedAt>now)return false;
  const char* status=env["status"]|"";output.partial=!strcmp(status,"partial");output.stale=!strcmp(status,"stale");output.unavailable=!strcmp(status,"unavailable");if(strcmp(status,"ok")&&strcmp(status,"partial")&&strcmp(status,"stale")&&strcmp(status,"unavailable"))return false;
  if(env["payload"].isNull()){if(!output.unavailable||!env["observedAt"].isNull())return false;output.stale=now>output.expiresAt;return true;}
  if(output.unavailable)return false;
  if(!timestamp(env["observedAt"],output.windowEnd))return false;
  auto p=env["payload"].as<JsonObjectConst>();constexpr const char* payloadKeys[]={"schemaVersion","revision","synthetic","cohortVersion","sourceLabel","sourceUrl","windowStart","windowEnd","asOf","countries"};if(!exactKeys(p,payloadKeys,10)||!p["schemaVersion"].is<uint8_t>()||p["schemaVersion"].as<uint8_t>()!=1||!p["synthetic"].is<bool>()||!p["countries"].is<JsonArrayConst>()||!text(p["revision"],output.revision,sizeof(output.revision))||!version(output.revision)||!text(p["cohortVersion"],output.cohortVersion,sizeof(output.cohortVersion))||!version(output.cohortVersion)||!text(p["sourceLabel"],output.sourceLabel,sizeof(output.sourceLabel))||strcmp(p["sourceUrl"]|"","https://atlas.ripe.net/"))return false;
  output.synthetic=p["synthetic"].as<bool>();if(strcmp(output.sourceLabel,output.synthetic?"RIPE Atlas (RIPE NCC) — SYNTHETIC":"RIPE Atlas (RIPE NCC)"))return false;auto countries=p["countries"].as<JsonArrayConst>();if(countries.size()>kMaxCountries)return false;
  int64_t payloadEnd=0;if(!timestamp(p["windowStart"],output.windowStart)||!timestamp(p["windowEnd"],payloadEnd)||output.windowStart>payloadEnd||payloadEnd-output.windowStart!=900||payloadEnd%900!=0||output.windowEnd!=payloadEnd)return false;
  if(p["asOf"].isNull()){output.hasAsOf=false;output.asOf=0;}else{int64_t asOf;if(!timestamp(p["asOf"],asOf)||asOf<output.windowStart||asOf>=payloadEnd)return false;output.asOf=asOf;output.hasAsOf=true;}
  // Distinct ordered country rows keep hit testing deterministic and cap memory.
  for(auto row:countries){if(!row.is<JsonObjectConst>()||output.count>=kMaxCountries)return false;auto c=row.as<JsonObjectConst>();constexpr const char* countryKeys[]={"cc","v4","v6"};if(!exactKeys(c,countryKeys,3))return false;auto& dst=output.countries[output.count];if(!text(c["cc"],dst.code,sizeof(dst.code))||strlen(dst.code)!=2||dst.code[0]<'A'||dst.code[0]>'Z'||dst.code[1]<'A'||dst.code[1]>'Z')return false;for(size_t j=0;j<output.count;++j)if(!strcmp(output.countries[j].code,dst.code))return false;
    if(c["v4"].isNull())dst.v4=Family{};else{dst.v4Supported=true;if(!decodeFamily(c["v4"],dst.v4,4,output.windowEnd))return false;}if(c["v6"].isNull())dst.v6=Family{};else{dst.v6Supported=true;if(!decodeFamily(c["v6"],dst.v6,6,output.windowEnd))return false;}++output.count;}
  if(output.expiresAt!=output.windowEnd+1800||output.fetchedAt<output.windowEnd)return false;
  output.stale|=now>output.expiresAt;output.unavailable=false;return true;
}
inline const Country* find(const Snapshot& s,const char* cc){for(size_t i=0;cc&&i<s.count;++i)if(!strcmp(s.countries[i].code,cc))return &s.countries[i];return nullptr;}
inline bool decodeWorldSummary(const uint8_t* bytes,size_t length,WorldSnapshot& output){
  output.count=0;output.fetchedAt=0;output.synthetic=false;output.unavailable=true;output.sourceLabel[0]=0;
  if(!bytes||!length||length>32768)return false;
#if defined(ESP_PLATFORM)
  JsonDocument doc(&worldJsonAllocator);
#else
  JsonDocument doc;
#endif
  if(deserializeJson(doc,bytes,length,DeserializationOption::NestingLimit(8)))return false;
  auto p=doc.as<JsonObjectConst>();constexpr const char* keys[]={"schemaVersion","synthetic","sourceLabel","sourceUrl","fetchedAt","countries"};if(!exactKeys(p,keys,6)||!p["schemaVersion"].is<uint8_t>()||p["schemaVersion"].as<uint8_t>()!=2||!p["synthetic"].is<bool>()||!p["countries"].is<JsonArrayConst>()||strcmp(p["sourceUrl"]|"","https://atlas.ripe.net/")||!text(p["sourceLabel"],output.sourceLabel,sizeof(output.sourceLabel))||!epochSeconds(p["fetchedAt"],output.fetchedAt))return false;
  output.synthetic=p["synthetic"].as<bool>();if(!output.fetchedAt||strcmp(output.sourceLabel,output.synthetic?"RIPE Atlas (RIPE NCC) — SYNTHETIC":"RIPE Atlas (RIPE NCC)"))return false;auto rows=p["countries"].as<JsonArrayConst>();if(rows.size()>kWorldMaxCountries)return false;
  for(auto row:rows){if(!row.is<JsonArrayConst>()||row.size()!=3)return false;auto tuple=row.as<JsonArrayConst>();auto& country=output.countries[output.count];if(!text(tuple[0],country.code,sizeof(country.code))||strlen(country.code)!=2||country.code[0]<'A'||country.code[0]>'Z'||country.code[1]<'A'||country.code[1]>'Z')return false;for(size_t i=0;i<output.count;++i)if(!strcmp(output.countries[i].code,country.code))return false;
    const auto family=[&](const JsonVariantConst& value,WorldSummaryFamily& out){if(value.isNull())return true;if(!value.is<JsonArrayConst>())return false;auto f=value.as<JsonArrayConst>();if(f.size()!=6||!f[0].is<uint8_t>()||f[0].as<uint8_t>()>3||!f[1].is<uint8_t>()||f[1].as<uint8_t>()>3||!f[2].is<uint8_t>()||f[2].as<uint8_t>()>13||!f[3].is<bool>()||!epochSeconds(f[4],out.windowEnd)||!f[5].is<uint16_t>())return false;out.quality=static_cast<Quality>(f[0].as<uint8_t>());out.state=static_cast<State>(f[1].as<uint8_t>());out.reason=static_cast<Reason>(f[2].as<uint8_t>());out.baselineReady=f[3].as<bool>();out.reporting=f[5].as<uint16_t>();out.supported=true;if(out.reporting>60||(out.windowEnd==0&&(out.quality!=Quality::Unknown||out.state!=State::Unknown||out.reporting!=0))||(out.windowEnd&&(out.windowEnd%900||out.windowEnd>output.fetchedAt))||(out.state!=State::Unknown&&(out.quality!=Quality::Fresh||!out.baselineReady)))return false;return true;};
    if(!family(tuple[1],country.v4)||!family(tuple[2],country.v6))return false;
    ++output.count;
  }
  if(!output.synthetic&&output.count!=kWorldProductionCountries)return false;
  output.unavailable=false;
  return true;
}
inline const WorldCountry* find(const WorldSnapshot& s,const char* cc){for(size_t i=0;cc&&i<s.count;++i)if(!strcmp(s.countries[i].code,cc))return &s.countries[i];return nullptr;}
inline bool decodeWorldDetail(const uint8_t* bytes,size_t length,int64_t now,WorldDetail& output){
  output.code[0]=0;output.fetchedAt=0;output.synthetic=false;output.unavailable=true;output.v4=WorldDetailFamily{};output.v6=WorldDetailFamily{};
  if(!bytes||!length||length>32768)return false;
#if defined(ESP_PLATFORM)
  JsonDocument doc(&worldJsonAllocator);
#else
  JsonDocument doc;
#endif
  if(deserializeJson(doc,bytes,length,DeserializationOption::NestingLimit(8)))return false;
  auto p=doc.as<JsonObjectConst>();constexpr const char* keys[]={"schemaVersion","synthetic","sourceLabel","sourceUrl","cc","v4","v6"};if(!exactKeys(p,keys,7)||!p["schemaVersion"].is<uint8_t>()||p["schemaVersion"].as<uint8_t>()!=2||!p["synthetic"].is<bool>()||strcmp(p["sourceUrl"]|"","https://atlas.ripe.net/")||!text(p["cc"],output.code,sizeof(output.code))||strlen(output.code)!=2)return false;
  char label[81]{};if(!text(p["sourceLabel"],label,sizeof(label)))return false;output.synthetic=p["synthetic"].as<bool>();if(strcmp(label,output.synthetic?"RIPE Atlas (RIPE NCC) — SYNTHETIC":"RIPE Atlas (RIPE NCC)"))return false;
  const auto family=[&](const JsonVariantConst& value,WorldDetailFamily& out,uint8_t af){if(value.isNull())return true;if(!value.is<JsonObjectConst>())return false;auto f=value.as<JsonObjectConst>();constexpr const char* fk[]={"windowEnd","fetchedAt","asOf","region"};if(!exactKeys(f,fk,4)||!epochSeconds(f["windowEnd"],out.windowEnd)||!epochSeconds(f["fetchedAt"],out.fetchedAt)||out.fetchedAt>now||out.windowEnd>out.fetchedAt||(out.windowEnd&&out.windowEnd%900))return false;if(f["asOf"].isNull())out.hasAsOf=false;else if(!out.windowEnd||!epochSeconds(f["asOf"],out.asOf)||out.asOf>=out.windowEnd||out.asOf<out.windowEnd-900)return false;else out.hasAsOf=true;if(!decodeFamily(f["region"],out.region,af,out.windowEnd)||(out.windowEnd==0&&(out.region.quality!=Quality::Unknown||out.region.state!=State::Unknown)))return false;out.supported=true;return true;};
  if(!family(p["v4"],output.v4,4)||!family(p["v6"],output.v6,6))return false;
  output.fetchedAt=output.v4.supported?output.v4.fetchedAt:output.v6.fetchedAt;
  output.unavailable=false;
  return true;
}
}
