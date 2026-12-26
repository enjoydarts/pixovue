#include "HomeFreshness.hpp"
#include "HomePrimary.hpp"
#include <cassert>
using namespace pixovue::home;
int main() {
  constexpr int64_t now = 1800000000;
  for (auto seconds : {0, 1799, 1800}) {
    const auto fresh = locationFreshness(now, now-seconds);
    assert(!fresh.warning && !fresh.expired && !fresh.lastKnown && fresh.known);
  }
  for (auto seconds : {1801,7199,7200}) {
    const auto delayed = locationFreshness(now, now-seconds);
    assert(delayed.warning && !delayed.lastKnown && !delayed.expired && delayed.known);
  }
  for (auto seconds : {7201,86399}) {
    const auto old = locationFreshness(now, now-seconds);
    assert(old.warning && old.lastKnown && !old.expired);
    assert(locationTitle("合成",old)=="最終確認地点 合成");
  }
  for (auto seconds : {86400,86401}) {
    const auto expired = locationFreshness(now, now-seconds);
    assert(expired.expired && locationTitle("合成",expired).find("合成")==std::string::npos);
  }
  for (const auto& unknown : {locationFreshness(0,999),locationFreshness(now,now+1),locationFreshness(now,0)})
    assert(!unknown.known && unknown.warning && unknown.status=="位置時刻未確認");
  assert(locationFreshness(now,0,true).status=="固定地点");
  ComparisonEvidence e{true,true,false,false,false,now-899,now-1800,now-1800};
  assert(canCompare(now,e));
  e.indoorAt=now-900;assert(!canCompare(now,e));
  e.indoorAt=now;e.modelAt=now-1801;assert(!canCompare(now,e));
  e.modelAt=now;e.locationAt=now-1801;assert(!canCompare(now,e));
  e.fixed=true;assert(canCompare(now,e));
  e.sameSite=false;assert(!canCompare(now,e));
  e.sameSite=true;e.consent=false;assert(!canCompare(now,e));
  e.consent=true;e.indoorStale=true;assert(!canCompare(now,e));
  e.indoorStale=false;e.weatherStale=true;assert(!canCompare(now,e));
  const auto layout=primaryLayout("-10.5","°C",216,680);
  assert(layout.rightX>=680 && layout.valueEnd<layout.rightX);
  assert(primaryLayout("13:41","",232,850).valueEnd<850);
}
