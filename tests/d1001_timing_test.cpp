#include "D1001Timing.hpp"
#include <cassert>
using namespace pixovue::wdt;
int main() {
  Samples ring{};
  assert(!ring.read().p99 && !ring.read().count);
  for (unsigned i=1; i<=100; ++i) ring.push(i, 95);
  auto r=ring.read();
  assert(r.p50==50 && r.p95==95 && r.p99==99 && r.max==100 && r.slow==6);
  for (unsigned i=0; i<Samples::capacity; ++i) ring.push(5, 20);
  r=ring.read();
  assert(r.p50==5 && r.p99==5 && r.count==228 && r.max==100);
  assert(slowLimit(UiHold)==5000 && slowLimit(Http)==5000000);
}
