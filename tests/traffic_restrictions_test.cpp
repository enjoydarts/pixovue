#include "../firmware/pixovue/TrafficRestrictions.hpp"

#include <cassert>
#include <cstring>
#include <iostream>

using namespace pixovue::traffic;
namespace {
constexpr int64_t now = 1'797'768'900; // 2026-12-20T12:15:00Z
void common(tab5::TrafficSnapshot& snapshot, const char* expiry = "2026-12-20T12:30:00Z") {
  snapshot.valid = true;
  snapshot.mode = tab5::TrafficMode::Live;
  snapshot.status = tab5::TrafficStatus::Ok;
  std::strcpy(snapshot.profileId, "kanto");
  std::strcpy(snapshot.fetchedAt, "2026-12-20T12:00:00Z");
  if (expiry) std::strcpy(snapshot.displayUntil, expiry);
}
tab5::TrafficRoute route(const char* road = "E1", const char* direction = "下り",
                         const char* from = "東京IC", const char* to = "御殿場IC") {
  tab5::TrafficRoute value;
  std::strcpy(value.roadNumber, road);
  std::strcpy(value.direction, direction);
  std::strcpy(value.from, from);
  std::strcpy(value.to, to);
  value.status = tab5::TrafficRouteStatus::Ok;
  value.match = tab5::TrafficMatch::Matched;
  return value;
}
tab5::TrafficIncident incident(tab5::TrafficIncidentCategory category, const char* road = "E1",
                               const char* direction = "下り", const char* from = "東京IC",
                               const char* to = "御殿場IC") {
  tab5::TrafficIncident value;
  value.category = category;
  if (road) std::strcpy(value.roadNumber, road);
  if (direction) std::strcpy(value.direction, direction);
  if (from) std::strcpy(value.from, from);
  if (to) std::strcpy(value.to, to);
  return value;
}
tab5::TrafficIncidentSnapshot incidents() {
  tab5::TrafficIncidentSnapshot value;
  common(value.common);
  value.count = 1;
  value.items[0] = incident(tab5::TrafficIncidentCategory::RoadClosed);
  return value;
}
}

int main() {
  tab5::TrafficSnapshot monitored;
  common(monitored);
  monitored.routeCount = 1;
  monitored.routes[0] = route();
  auto snapshot = incidents();
  auto found = findRestriction(snapshot, monitored, now);
  assert(found && found->kind == RestrictionKind::RoadClosed);
  assert(found->roadNumber == "E1" && found->direction == "下り");
  assert(found->from == "東京IC" && found->to == "御殿場IC");
  assert(found->text == "通行止　E1 下り\n東京IC → 御殿場IC");

  snapshot.count = 3;
  snapshot.items[0] = incident(tab5::TrafficIncidentCategory::Roadworks);
  snapshot.items[1] = incident(tab5::TrafficIncidentCategory::LaneClosed);
  snapshot.items[2] = incident(tab5::TrafficIncidentCategory::RoadClosed);
  found = findRestriction(snapshot, monitored, now);
  assert(found && found->kind == RestrictionKind::RoadClosed && found->text.rfind("通行止", 0) == 0);
  snapshot.items[2].category = tab5::TrafficIncidentCategory::Accident;
  found = findRestriction(snapshot, monitored, now);
  assert(found && found->kind == RestrictionKind::LaneClosed && found->text.rfind("車線規制", 0) == 0);
  snapshot.items[1].category = tab5::TrafficIncidentCategory::Accident;
  found = findRestriction(snapshot, monitored, now);
  assert(found && found->kind == RestrictionKind::Roadworks && found->text.rfind("工事規制", 0) == 0);

  snapshot.count = 1;
  snapshot.items[0] = incident(tab5::TrafficIncidentCategory::RoadClosed, "E6");
  assert(!findRestriction(snapshot, monitored, now));
  snapshot.items[0] = incident(tab5::TrafficIncidentCategory::RoadClosed, "E1", "上り");
  assert(!findRestriction(snapshot, monitored, now));
  snapshot.items[0] = incident(tab5::TrafficIncidentCategory::RoadClosed, "E1", "下り", "東京IC", "海老名SA");
  assert(!findRestriction(snapshot, monitored, now));
  snapshot.items[0] = incident(tab5::TrafficIncidentCategory::RoadClosed, "E1", nullptr);
  assert(!findRestriction(snapshot, monitored, now)); // missing direction is not a safe match
  snapshot.items[0] = incident(tab5::TrafficIncidentCategory::Congestion);
  assert(!findRestriction(snapshot, monitored, now));

  snapshot = incidents();
  snapshot.common.displayUntil[0] = 0;
  assert(!findRestriction(snapshot, monitored, now)); // no expiry cannot prove current status
  common(snapshot.common, "2026-12-20T12:15:00Z");
  assert(!findRestriction(snapshot, monitored, now)); // expiry is exclusive
  common(snapshot.common, "2026-12-20T12:30:00Z");
  snapshot.common.mode = tab5::TrafficMode::Replay;
  assert(!findRestriction(snapshot, monitored, now));
  snapshot.common.mode = tab5::TrafficMode::Live;
  snapshot.common.fetchedAt[0] = 0;
  assert(!findRestriction(snapshot, monitored, now));
  common(snapshot.common);
  monitored.profileId[0] = 'u';
  assert(!findRestriction(snapshot, monitored, now));
  monitored.profileId[0] = 'k';
  monitored.routes[0].match = tab5::TrafficMatch::Changed;
  assert(!findRestriction(snapshot, monitored, now));

  auto nearby = incidents();
  std::strcpy(nearby.common.profileId, "nearby");
  nearby.hasCounts = true;
  nearby.common.displayUntil[0] = 0;
  assert(displayableNearby(nearby, now));
  assert(!displayableNearby(nearby, now + 900));
  nearby.hasCounts = false;
  assert(!displayableNearby(nearby, now));
  nearby.hasCounts = true;
  std::strcpy(nearby.common.displayUntil, "2026-12-20T12:15:00Z");
  assert(!displayableNearby(nearby, now));

  std::cout << "traffic restrictions: ok\n";
}
