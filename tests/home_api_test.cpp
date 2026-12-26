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
}
