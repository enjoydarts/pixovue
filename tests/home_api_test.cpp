#include "HomeApi.hpp"
#include <cassert>
using namespace pixovue::home;
int main() {
  assert(locationUnavailable(503,R"({"error":"location_unavailable"})"));
  assert(!locationUnavailable(503,R"({"error":"traffic_unavailable"})"));
  assert(!locationUnavailable(429,R"({"error":"location_unavailable"})"));
  ApiRoute route;
  constexpr std::string_view unsupported=R"({"error":"not_found"})";
  assert(route.useV2(0));
  for(int code : {0,200,400,401,403,429,500})assert(!route.observe(code,true,unsupported,100));
  assert(!route.observe(404,false,unsupported,100));
  assert(!route.observe(404,true,"{}",100));
  assert(!route.observe(404,true,R"({"error":"profile_not_found"})",100));
  assert(route.useV2(100));
  assert(route.observe(404,true,unsupported,100));
  assert(!route.useV2(101));
  assert(!route.observe(404,true,unsupported,102));
  assert(route.useV2(100+ApiRoute::probeInterval));
  assert(route.observe(404,true,unsupported,UINT32_MAX-500));
  assert(!route.useV2(100));
  route={};
  assert(route.useV2(100));

  constexpr uint32_t normal = 1800000;
  UnavailableRetry weather, outdoor;
  assert(weather.interval(normal, 1, true) == 5000);
  assert(weather.interval(normal, 30, true) == 30000);
  assert(outdoor.interval(normal, 90, true) == 90000);
  assert(weather.interval(normal, 30, true) == normal);
  assert(weather.interval(normal, 60, true) == 60000);
  assert(outdoor.interval(normal, 0, true) == normal);
  assert(outdoor.interval(normal, 60, true) == 60000);

  // Fresh data, a legacy response, or a superseded request ignores the hint.
  assert(weather.interval(normal, 30, false) == normal);
  assert(weather.interval(normal, 30, true) == 30000);
  assert(weather.interval(normal, 1800, true) == normal);
  assert(weather.interval(normal, 2000, true) == 2000000);
  assert(weather.interval(normal, 86400, true) == 86400000);
  assert(weather.interval(normal, 86401, true) == normal);
  assert(weather.interval(normal, 30, true) == 30000);
  assert(weather.interval(normal, 30, true) == 30000);
  weather = {};
  assert(weather.interval(normal, 30, true) == 30000);
}
