#include <cassert>
#include <cstring>
#include <string>

#include "../firmware/shared/Traffic.hpp"

int main() {
  const char routes[] = R"({"version":1,"source":"tomtom","mode":"replay","profile_id":"kanto","status":"partial","fetched_at":"2026-12-18T06:30:00Z","display_until":"2026-12-18T06:45:00Z","next_fetch_at":"2026-12-18T06:45:00Z","attribution":"TomTom","routes":[{"id":"e1-down","road_number":"E1","name":"東名高速","direction":"下り","from":"東京IC","to":"御殿場IC","status":"ok","route_match":"matched","duration_s":5880,"delay_s":1440,"affected_length_m":12400,"incident_speed_kmh":null,"fetched_at":"2026-12-18T06:30:00Z"},{"id":"e6-up","road_number":"E6","name":"常磐道","direction":"上り","from":"流山IC","to":"三郷JCT","status":"route_changed","route_match":"changed","duration_s":null,"delay_s":null,"affected_length_m":null,"incident_speed_kmh":null,"fetched_at":null}]})";
  tab5::TrafficSnapshot snapshot;
  assert(tab5::decodeTraffic(routes, sizeof(routes) - 1, snapshot));
  assert(snapshot.valid && snapshot.routeCount == 2 && snapshot.status == tab5::TrafficStatus::Partial);
  assert(snapshot.routes[0].hasDelay && snapshot.routes[0].delayS == 1440);
  assert(snapshot.routes[1].match == tab5::TrafficMatch::Changed && !snapshot.routes[1].hasDuration);
  const char profiles[] = R"({"version":1,"mode":"replay","default_profile_id":"kanto","profiles":[{"id":"kanto","name":"関東"}]})";
  tab5::TrafficProfiles decodedProfiles;
  assert(tab5::decodeTrafficProfiles(profiles, sizeof(profiles) - 1, decodedProfiles));
  assert(decodedProfiles.valid && decodedProfiles.count == 1);
  const char incidents[] = R"({"version":1,"source":"tomtom","mode":"replay","profile_id":"kanto","status":"ok","fetched_at":"2026-12-18T06:30:00Z","display_until":"2026-12-18T07:00:00Z","next_fetch_at":"2026-12-18T07:00:00Z","attribution":null,"area_id":"tokyo","area_name":"東京都","counts":{"all":4,"matched":1,"congestion":1,"accident":0,"road_closed":0},"items":[{"id":"incident-1","category":"road_closed","road_number":"E1","from":"東京IC","to":null,"direction":null,"length_m":0,"delay_s":null,"last_report_at":null}],"truncated":false})";
  tab5::TrafficIncidentSnapshot decodedIncidents;
  assert(tab5::decodeTrafficIncidents(incidents, sizeof(incidents) - 1, decodedIncidents));
  assert(decodedIncidents.count == 1 && decodedIncidents.items[0].category == tab5::TrafficIncidentCategory::RoadClosed);
  assert(decodedIncidents.items[0].hasLength && decodedIncidents.items[0].lengthM == 0);
  assert(!decodedIncidents.items[0].hasDelay && decodedIncidents.hasCounts && decodedIncidents.all == 4);
  const char nearby[] = R"({"version":1,"source":"tomtom","mode":"live","profile_id":"nearby","status":"ok","fetched_at":"2026-12-18T06:30:00Z","display_until":null,"next_fetch_at":"2026-12-18T07:00:00Z","attribution":"TomTom","area_id":"nearby","area_name":"現在地周辺","counts":{"all":4,"matched":2,"congestion":1,"accident":0,"road_closed":1},"items":[{"id":"incident-1","category":"road_closed","road_number":"E1","from":"東京IC","to":null,"direction":null,"length_m":0,"delay_s":null,"last_report_at":null}],"truncated":true,"roads":[{"road_number":"E1","name":"東名高速","total":2,"congestion":1,"accident":0,"restrictions":1,"road_closed":1,"max_delay_s":120,"max_affected_m":500,"item_mask":1},{"road_number":"E6","name":null,"total":1,"congestion":0,"accident":0,"restrictions":1,"road_closed":1,"max_delay_s":null,"max_affected_m":0,"item_mask":1}],"roads_truncated":false,"restriction_count":1})";
  assert(tab5::decodeNearbyTraffic(nearby, sizeof(nearby) - 1, decodedIncidents));
  assert(decodedIncidents.common.valid && !decodedIncidents.common.displayUntil[0]);
  assert(decodedIncidents.roadCount == 2 && decodedIncidents.roads[0].maxDelayS == 120);
  assert(decodedIncidents.roads[1].itemMask == 1);
  assert(std::strcmp(decodedIncidents.roads[0].name, "東名高速") == 0 && !decodedIncidents.roads[1].hasMaxDelay);
  assert(decodedIncidents.hasRestrictionCount && decodedIncidents.restrictionCount == 1);
  std::string nearbyV2=nearby;
  nearbyV2.replace(nearbyV2.find("1,"),2,"2,\"location\":{\"observed_at\":\"2026-12-18T06:23:00Z\"},");
  assert(!tab5::decodeNearbyTraffic(nearbyV2.data(),nearbyV2.size(),decodedIncidents));
  assert(tab5::decodeTrafficIncidents(nearbyV2.data(),nearbyV2.size(),decodedIncidents,true,2));
  assert(decodedIncidents.locationAt>0);
  assert(!tab5::decodeTrafficIncidents(nearby,sizeof nearby-1,decodedIncidents,true,2));
  nearbyV2.replace(nearbyV2.find("06:23"),5,"99:25");
  assert(tab5::decodeTrafficIncidents(nearbyV2.data(),nearbyV2.size(),decodedIncidents,true,2));
  assert(decodedIncidents.locationAt==0);
  std::string full = R"({"version":1,"source":"tomtom","mode":"live","profile_id":"nearby","status":"ok","fetched_at":"2026-12-18T06:30:00Z","display_until":null,"next_fetch_at":"2026-12-18T07:00:00Z","attribution":"TomTom","area_id":"nearby","area_name":"現在地周辺","counts":{"all":21,"matched":21,"congestion":21,"accident":0,"road_closed":0},"items":[)";
  for (int i = 0; i < 21; ++i) {
    if (i) full += ',';
    full += "{\"id\":\"incident-" + std::to_string(i) + "\",\"category\":\"congestion\",\"road_number\":\"E1\",\"from\":null,\"to\":null,\"direction\":null,\"length_m\":null,\"delay_s\":5,\"last_report_at\":null,\"road_indices\":[0]}";
  }
  full += R"(],"truncated":false,"roads":[{"road_number":"E1","name":"東名高速","total":21,"congestion":21,"accident":0,"restrictions":0,"road_closed":0,"max_delay_s":5,"max_affected_m":null}],"roads_truncated":false,"restriction_count":0})";
  tab5::TrafficFullSnapshot fullSnapshot;
  assert(tab5::decodeTrafficFull(full.data(), full.size(), fullSnapshot));
  assert(fullSnapshot.count == 21 && fullSnapshot.roadCount == 1 && !fullSnapshot.common.displayUntil[0]);
  assert(fullSnapshot.items[20].includesRoad(0) && !fullSnapshot.items[20].includesRoad(1));
  auto badFull = full;
  const auto indexStart = badFull.find("\"road_indices\":[0]");
  assert(indexStart != std::string::npos);
  badFull.replace(indexStart, std::strlen("\"road_indices\":[0]"), "\"road_indices\":[0,0]");
  assert(!tab5::decodeTrafficFull(badFull.data(), badFull.size(), fullSnapshot));
  assert(fullSnapshot.count == 21);
  badFull = full;
  const auto validIndex = badFull.find("\"road_indices\":[0]");
  badFull.replace(validIndex, std::strlen("\"road_indices\":[0]"), "\"road_indices\":[128]");
  assert(!tab5::decodeTrafficFull(badFull.data(), badFull.size(), fullSnapshot));
  std::string oversized(4u * 1024u * 1024u + 1u, ' ');
  assert(!tab5::decodeTrafficFull(oversized.data(), oversized.size(), fullSnapshot));
  const char unavailableFull[] = R"({"version":1,"source":"tomtom","mode":"live","profile_id":"nearby","status":"unavailable","fetched_at":null,"display_until":null,"next_fetch_at":"2026-12-18T07:00:00Z","attribution":null,"area_id":"nearby","area_name":"現在地周辺","counts":null,"items":[],"truncated":false,"roads":[],"roads_truncated":false,"restriction_count":null})";
  assert(tab5::decodeTrafficFull(unavailableFull, sizeof(unavailableFull) - 1, fullSnapshot));
  assert(fullSnapshot.common.status == tab5::TrafficStatus::Unavailable && !fullSnapshot.hasCounts &&
      !fullSnapshot.hasRestrictionCount && fullSnapshot.common.nextFetchAt[0]);
  const char disabledFull[] = R"({"version":1,"source":"tomtom","mode":"live","profile_id":"nearby","status":"disabled","fetched_at":null,"display_until":null,"next_fetch_at":null,"attribution":null,"area_id":"nearby","area_name":"現在地周辺","counts":null,"items":[],"truncated":false,"roads":[],"roads_truncated":false,"restriction_count":null})";
  assert(tab5::decodeTrafficFull(disabledFull, sizeof(disabledFull) - 1, fullSnapshot));
  assert(fullSnapshot.common.status == tab5::TrafficStatus::Disabled && !fullSnapshot.common.nextFetchAt[0]);
  assert(!tab5::decodeTrafficIncidents(nearby, sizeof(nearby) - 1, decodedIncidents));
  assert(decodedIncidents.roadCount == 2);
  const char emptyNearby[] = R"({"version":1,"source":"tomtom","mode":"live","profile_id":"nearby","status":"ok","fetched_at":"2026-12-18T06:30:00Z","display_until":null,"next_fetch_at":"2026-12-18T07:00:00Z","attribution":"TomTom","area_id":"nearby","area_name":"現在地周辺","counts":{"all":4,"matched":0,"congestion":0,"accident":0,"road_closed":0},"items":[],"truncated":false,"roads":[],"roads_truncated":false,"restriction_count":0})";
  assert(tab5::decodeNearbyTraffic(emptyNearby, sizeof(emptyNearby) - 1, decodedIncidents));
  assert(decodedIncidents.common.valid && decodedIncidents.roadCount == 0 && decodedIncidents.hasRestrictionCount);
  auto invalid = snapshot;
  const char tooMany[] = R"({"version":1,"source":"tomtom","mode":"replay","profile_id":"x","status":"ok","fetched_at":null,"display_until":null,"next_fetch_at":null,"attribution":null,"routes":[{},{},{},{},{},{},{}]})";
  assert(!tab5::decodeTraffic(tooMany, sizeof(tooMany) - 1, invalid));
  assert(invalid.routeCount == 2);
  const char badDefault[] = R"({"version":1,"mode":"replay","default_profile_id":"missing","profiles":[{"id":"kanto","name":"関東"}]})";
  assert(!tab5::decodeTrafficProfiles(badDefault, sizeof(badDefault) - 1, decodedProfiles));
  const char expiredLike[] = R"({"version":1,"source":"tomtom","mode":"live","profile_id":"kanto","status":"disabled","fetched_at":null,"display_until":null,"next_fetch_at":null,"attribution":null,"routes":[]})";
  assert(tab5::decodeTraffic(expiredLike, sizeof(expiredLike) - 1, snapshot));
  assert(!snapshot.displayUntil[0] && snapshot.routeCount == 0);
  return 0;
}
