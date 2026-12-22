#include "InternetHealthData.hpp"
#include "InternetHealthRender.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
using namespace pixovue::internet_health;
int main(){
  std::ifstream input("tests/fixtures/internet-health/synthetic.json");const std::string json((std::istreambuf_iterator<char>(input)),{});assert(!json.empty());
  Snapshot s;assert(decode(reinterpret_cast<const uint8_t*>(json.data()),json.size(),1797919800,s));assert(s.count==5&&s.synthetic&&s.partial);assert(!strcmp(s.countries[0].code,"JP"));assert(s.countries[0].v4.roots[0].hasP50&&s.countries[0].v4.roots[0].p50==22);assert(s.countries[0].v6.quality==Quality::Partial);assert(find(s,"BR")&&find(s,"BR")->v4.quality==Quality::Unknown);
  Snapshot stale;assert(decode(reinterpret_cast<const uint8_t*>(json.data()),json.size(),1797921001,stale)&&stale.stale);
  auto makePartial=[&](const std::string& roots,bool fresh=false){std::string value=json;const auto family=value.find("\"v4\":{");assert(family!=std::string::npos);const auto quality=value.find("\"q\":1",family);assert(quality!=std::string::npos);if(!fresh)value.replace(quality,5,"\"q\":2");const auto rootKey=value.find("\"roots\":",family);assert(rootKey!=std::string::npos);const auto start=value.find('[',rootKey);const auto end=value.find("],\"lastKnownState\"",start);assert(start!=std::string::npos&&end!=std::string::npos);value.replace(start,end-start+1,roots);return value;};
  auto partialEmpty=makePartial("[]");Snapshot emptyRoots;assert(decode(reinterpret_cast<const uint8_t*>(partialEmpty.data()),partialEmpty.size(),1797919800,emptyRoots));assert(emptyRoots.countries[0].v4.quality==Quality::Partial&&emptyRoots.countries[0].v4.roots[0].measurement==0&&emptyRoots.countries[0].v4.roots[1].measurement==0&&emptyRoots.countries[0].v4.roots[2].measurement==0);
  auto partialFamily=makePartial("[[1004,20,15,4,45,45,17,null,1,0]]");Snapshot oneRoot;assert(decode(reinterpret_cast<const uint8_t*>(partialFamily.data()),partialFamily.size(),1797919800,oneRoot));assert(oneRoot.countries[0].v4.roots[0].measurement==0&&oneRoot.countries[0].v4.roots[1].measurement==1004&&oneRoot.countries[0].v4.roots[2].measurement==0);
  auto incompleteFresh=makePartial("[[1009,20,15,4,45,44,22,null,1,0],[1004,20,15,4,45,45,17,null,1,0]]",true);Snapshot rejectFresh;assert(!decode(reinterpret_cast<const uint8_t*>(incompleteFresh.data()),incompleteFresh.size(),1797919800,rejectFresh));
  auto invalidFreshRoot=makePartial("[[1009,20,5,2,15,15,22,null,1,0]]");Snapshot rejectRoot;assert(!decode(reinterpret_cast<const uint8_t*>(invalidFreshRoot.data()),invalidFreshRoot.size(),1797919800,rejectRoot));
  std::string bad=json;const auto at=bad.find("[1009,20");assert(at!=std::string::npos);bad.replace(at,8,"[1009,1");Snapshot invalid;assert(!decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid));
  bad=json;const auto extra=bad.find("\"status\":\"partial\"");bad.insert(extra,"\"unexpected\":1,");assert(!decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid));
  const std::string unavailable="{\"source\":\"ripe-atlas\",\"observedAt\":null,\"fetchedAt\":\"2026-12-22T06:10:00Z\",\"expiresAt\":\"2026-12-22T06:11:00Z\",\"status\":\"unavailable\",\"payload\":null}";Snapshot empty;assert(decode(reinterpret_cast<const uint8_t*>(unavailable.data()),unavailable.size(),1797919800,empty)&&empty.unavailable);
  assert(!strcmp(kTargetCountries[0],"JP")&&targetCountry("KR")&&targetCountry("TW")&&targetCountry("SG")&&targetCountry("AU")&&targetCountry("US"));assert(!targetCountry("DE")&&!targetCountry("GB")&&!targetCountry("BR"));
  assert(mapControlAt(892,56).family&&mapControlAt(1007,95).family);assert(mapControlAt(1016,56).root==0&&mapControlAt(1088,56).root==1&&mapControlAt(1160,56).root==2);assert(mapControlAt(1008,56).root==-1&&!mapControlAt(891,56).family);assert(kMapRect.x==32&&kMapRect.y==104&&kMapRect.w==824&&kMapRect.h==516);
  assert(mapMarker(empty,"JP",false,false)==MapMarker::Unobserved);assert(mapMarker(s,"JP",true,false)==MapMarker::Partial);assert(mapMarker(s,"JP",false,false)==MapMarker::BaselineWarming);assert(mapMarker(stale,"JP",false,true)==MapMarker::Stale);
  assert(!strcmp(markerCountryAt(empty,32+856*824/1000,104+178*476/600,false,32,104,824,476),"KR"));assert(!strcmp(markerCountryAt(empty,32+836*824/1000,104+221*476/600,true,32,104,824,476),"TW"));assert(!strcmp(markerCountryAt(empty,32+788*824/1000,104+296*476/600,false,32,104,824,476),"SG"));assert(!markerCountryAt(empty,10,10,false,32,104,824,476));
  bad=json;const auto asof=bad.find("\"asOf\":\"2026-12-22T05:59:00Z\"");const auto asofEnd=bad.find(',',asof);bad.replace(asof,asofEnd-asof,"\"asOf\":null");assert(decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid)&&!invalid.hasAsOf);
  std::string oversized(32769,' ');assert(!decode(reinterpret_cast<const uint8_t*>(oversized.data()),oversized.size(),1797919800,invalid));
  std::cout<<"internet health: ok\n";
}
