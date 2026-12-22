#include "InternetHealthData.hpp"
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
  std::string bad=json;const auto at=bad.find("[1009,20");assert(at!=std::string::npos);bad.replace(at,8,"[1009,1");Snapshot invalid;assert(!decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid));
  bad=json;const auto extra=bad.find("\"status\":\"partial\"");bad.insert(extra,"\"unexpected\":1,");assert(!decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid));
  const std::string unavailable="{\"source\":\"ripe-atlas\",\"observedAt\":null,\"fetchedAt\":\"2026-12-22T06:10:00Z\",\"expiresAt\":\"2026-12-22T06:11:00Z\",\"status\":\"unavailable\",\"payload\":null}";Snapshot empty;assert(decode(reinterpret_cast<const uint8_t*>(unavailable.data()),unavailable.size(),1797919800,empty)&&empty.unavailable);
  bad=json;const auto asof=bad.find("\"asOf\":\"2026-12-22T05:59:00Z\"");const auto asofEnd=bad.find(',',asof);bad.replace(asof,asofEnd-asof,"\"asOf\":null");assert(decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid)&&!invalid.hasAsOf);
  std::string oversized(32769,' ');assert(!decode(reinterpret_cast<const uint8_t*>(oversized.data()),oversized.size(),1797919800,invalid));
  std::cout<<"internet health: ok\n";
}
