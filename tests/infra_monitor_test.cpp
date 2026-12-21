#include "InfraRender.hpp"
#include <cassert>
#include <cstring>
using namespace pixovue::infra;
int main(){
  const char summary[]="{\"payload\":{\"version\":1,\"revision\":42,\"asOf\":\"2026-12-21T00:00:00Z\",\"quality\":\"fresh\",\"services\":[{\"id\":\"aws\",\"name\":\"AWS\",\"severity\":\"major_outage\",\"quality\":\"fresh\",\"scope\":\"global\",\"lastSuccess\":\"2026-12-21T00:00:00Z\",\"eventId\":\"e1\",\"logoHash\":\"abc\"}],\"nextCursor\":\"\"}}";
  Snapshot s{};assert(decodeSummary(reinterpret_cast<const uint8_t*>(summary),strlen(summary),s));assert(s.available&&s.serviceCount==1&&!strcmp(s.revision,"42")&&!strcmp(s.services[0].name,"AWS"));
  const char world[]="{\"payload\":{\"revision\":43,\"quality\":\"partial\",\"lastSuccess\":\"2026-12-21T00:01:00Z\",\"events\":[{\"id\":\"e1\",\"title\":\"incident\",\"kind\":\"outage\",\"severity\":\"major_outage\",\"phase\":\"investigating\",\"countries\":[\"JP\"],\"asns\":[123],\"verification\":\"VERIFIED\",\"sourceUrl\":\"https://example.com\"}]}}";
  assert(!decodeWorld(reinterpret_cast<const uint8_t*>(world),strlen(world),s));
  Snapshot worldSnapshot{};assert(decodeWorld(reinterpret_cast<const uint8_t*>(world),strlen(world),worldSnapshot));assert(worldSnapshot.eventCount==1&&worldSnapshot.events[0].countryCount==1&&!strcmp(worldSnapshot.events[0].countries[0],"JP"));
  assert(!decodeSummary(reinterpret_cast<const uint8_t*>("{}"),2,s));
}
