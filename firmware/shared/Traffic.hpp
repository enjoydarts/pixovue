#pragma once

#include "Board.hpp"
#include <memory>
#include <new>

namespace tab5 {
enum class TrafficStatus : uint8_t { Ok, Partial, Unavailable, Disabled };
enum class TrafficMode : uint8_t { Live, Replay };
enum class TrafficRouteStatus : uint8_t { Ok, Unavailable, RouteChanged, Quota, Disabled, Error };
enum class TrafficMatch : uint8_t { Matched, Changed, Unknown };
struct TrafficRoute {
  char id[33]{}, roadNumber[17]{}, name[97]{}, direction[33]{}, from[97]{}, to[97]{}, fetchedAt[21]{};
  TrafficRouteStatus status = TrafficRouteStatus::Unavailable;
  TrafficMatch match = TrafficMatch::Unknown;
  int32_t durationS = 0, delayS = 0, affectedM = 0, speedKmh = 0;
  bool hasDuration = false, hasDelay = false, hasAffected = false, hasSpeed = false;
};
struct TrafficSnapshot {
  bool valid = false;
  TrafficMode mode = TrafficMode::Replay;
  TrafficStatus status = TrafficStatus::Unavailable;
  char profileId[33]{}, fetchedAt[21]{}, displayUntil[21]{}, nextFetchAt[21]{}, attribution[257]{};
  TrafficRoute routes[6]{};
  uint8_t routeCount = 0;
};
struct TrafficProfile { char id[33]{}, name[97]{}; };
struct TrafficProfiles {
  bool valid = false;
  TrafficMode mode = TrafficMode::Replay;
  char defaultId[33]{};
  TrafficProfile items[8]{};
  uint8_t count = 0;
};
enum class TrafficIncidentCategory : uint8_t { Accident, Congestion, Roadworks, LaneClosed, RoadClosed, Other, Unknown };
struct TrafficIncident {
  char id[129]{}, roadNumber[17]{}, from[97]{}, to[97]{}, direction[33]{}, lastReportAt[21]{};
  TrafficIncidentCategory category = TrafficIncidentCategory::Unknown;
  int32_t lengthM = 0, delayS = 0;
  bool hasLength = false, hasDelay = false;
};
struct TrafficRoadSummary {
  char roadNumber[17]{}, name[97]{};
  uint32_t total = 0, congestion = 0, accident = 0, restrictions = 0, roadClosed = 0;
  uint32_t itemMask = 0;
  int32_t maxDelayS = 0, maxAffectedM = 0;
  bool hasMaxDelay = false, hasMaxAffected = false;
};
struct TrafficIncidentSnapshot {
  int64_t locationAt = 0;
  TrafficSnapshot common{};
  char areaId[33]{}, areaName[97]{};
  bool hasCounts = false, truncated = false;
  uint32_t all = 0, matched = 0, congestion = 0, accident = 0, roadClosed = 0;
  TrafficIncident items[20]{};
  uint8_t count = 0;
  TrafficRoadSummary roads[20]{};
  uint8_t roadCount = 0;
  bool roadsTruncated = false, hasRestrictionCount = false;
  uint32_t restrictionCount = 0;
};
struct TrafficFullIncident : TrafficIncident {
  uint32_t roadMask[4]{};
  bool includesRoad(uint16_t index) const {
    return index < 128 && (roadMask[index / 32] & (uint32_t{1} << (index % 32))) != 0;
  }
};
struct TrafficFullRoadSummary {
  char roadNumber[17]{}, name[97]{};
  uint32_t total = 0, congestion = 0, accident = 0, restrictions = 0, roadClosed = 0;
  int32_t maxDelayS = 0, maxAffectedM = 0;
  bool hasMaxDelay = false, hasMaxAffected = false;
};
struct TrafficFullSnapshot {
  TrafficSnapshot common{};
  char areaId[33]{}, areaName[97]{};
  bool hasCounts = false, truncated = false, roadsTruncated = false, hasRestrictionCount = false;
  uint32_t all = 0, matched = 0, congestion = 0, accident = 0, roadClosed = 0, restrictionCount = 0;
  detail::JsonVector<TrafficFullIncident> items;
  detail::JsonVector<TrafficFullRoadSummary> roads;
  uint16_t count = 0, roadCount = 0;
};
namespace traffic_detail {
inline bool copyText(const detail::Json* value, char* output, size_t size, bool nullable = false) {
  if (!value) return false;
  if (value->type == detail::Json::Null) { if (nullable) output[0] = 0; return nullable; }
  const char* text = nullptr;
  if (!detail::text(value, text) || std::strlen(text) >= size) return false;
  std::strcpy(output, text);
  return true;
}
inline bool optionalInt(const detail::Json* value, int32_t& out, bool& present) {
  if (!value) return false;
  if (value->type == detail::Json::Null) { out = 0; present = false; return true; }
  if (value->type != detail::Json::Number || value->number < 0 || value->number > INT32_MAX) return false;
  out = static_cast<int32_t>(value->number); present = true; return true;
}
inline bool unsignedCount(const detail::Json* value, uint32_t& out) {
  int32_t number = 0; bool present = false;
  if (!optionalInt(value, number, present) || !present) return false;
  out = static_cast<uint32_t>(number);
  return true;
}
inline bool mode(const detail::Json& root, TrafficMode& out) {
  const char* value = nullptr;
  if (!detail::text(root.get("mode"), value)) return false;
  if (!std::strcmp(value, "live")) out = TrafficMode::Live;
  else if (!std::strcmp(value, "replay")) out = TrafficMode::Replay;
  else return false;
  return true;
}
inline bool common(const detail::Json& root, TrafficSnapshot& out, unsigned expectedVersion = 1) {
  const char* value = nullptr;
  if (!detail::text(root.get("version"), value)) {
    const auto* version = root.get("version");
    if (!version || version->type != detail::Json::Number || version->number != expectedVersion) return false;
  } else if (expectedVersion != 1 || std::strcmp(value, "1")) return false;
  if (!detail::text(root.get("source"), value) || std::strcmp(value, "tomtom") || !mode(root, out.mode) ||
      !copyText(root.get("profile_id"), out.profileId, sizeof(out.profileId)) ||
      !copyText(root.get("fetched_at"), out.fetchedAt, sizeof(out.fetchedAt), true) ||
      !copyText(root.get("display_until"), out.displayUntil, sizeof(out.displayUntil), true) ||
      !copyText(root.get("next_fetch_at"), out.nextFetchAt, sizeof(out.nextFetchAt), true) ||
      !copyText(root.get("attribution"), out.attribution, sizeof(out.attribution), true)) return false;
  if (!detail::text(root.get("status"), value)) return false;
  if (!std::strcmp(value, "ok")) out.status = TrafficStatus::Ok;
  else if (!std::strcmp(value, "partial")) out.status = TrafficStatus::Partial;
  else if (!std::strcmp(value, "unavailable")) out.status = TrafficStatus::Unavailable;
  else if (!std::strcmp(value, "disabled")) out.status = TrafficStatus::Disabled;
  else return false;
  int64_t fetched = 0, display = 0, next = 0;
  if ((out.fetchedAt[0] && !detail::timestamp(out.fetchedAt, fetched)) ||
      (out.displayUntil[0] && !detail::timestamp(out.displayUntil, display)) ||
      (out.nextFetchAt[0] && !detail::timestamp(out.nextFetchAt, next)) ||
      (fetched && display && display < fetched)) return false;
  if (out.status == TrafficStatus::Disabled &&
      (out.fetchedAt[0] || out.displayUntil[0] || out.nextFetchAt[0])) return false;
  return true;
}
inline bool routeStatus(const char* value, TrafficRouteStatus& out) {
  if (!std::strcmp(value, "ok")) out = TrafficRouteStatus::Ok;
  else if (!std::strcmp(value, "unavailable")) out = TrafficRouteStatus::Unavailable;
  else if (!std::strcmp(value, "route_changed")) out = TrafficRouteStatus::RouteChanged;
  else if (!std::strcmp(value, "quota")) out = TrafficRouteStatus::Quota;
  else if (!std::strcmp(value, "disabled")) out = TrafficRouteStatus::Disabled;
  else if (!std::strcmp(value, "error")) out = TrafficRouteStatus::Error;
  else return false;
  return true;
}
}
inline bool decodeTraffic(const char* data, size_t size, TrafficSnapshot& result) {
  detail::Json root; detail::Parser parser(data, size);
  if (!parser.parse(root) || root.type != detail::Json::Object) return false;
  TrafficSnapshot parsed; const auto* routes = root.get("routes");
  if (!detail::exactKeys(root, {"version","source","mode","profile_id","status","fetched_at","display_until","next_fetch_at","attribution","routes"})) return false;
  if (!traffic_detail::common(root, parsed) || !routes || routes->type != detail::Json::Array || routes->array.size() > 6) return false;
  for (const auto& item : routes->array) {
    using detail::exactKeys;
    if (!exactKeys(item, {"id","road_number","name","direction","from","to","status","route_match","duration_s","delay_s","affected_length_m","incident_speed_kmh","fetched_at"})) return false;
    TrafficRoute row; const char* value = nullptr;
    if (!traffic_detail::copyText(item.get("id"),row.id,sizeof(row.id)) ||
        !traffic_detail::copyText(item.get("road_number"),row.roadNumber,sizeof(row.roadNumber)) ||
        !traffic_detail::copyText(item.get("name"),row.name,sizeof(row.name)) ||
        !traffic_detail::copyText(item.get("direction"),row.direction,sizeof(row.direction)) ||
        !traffic_detail::copyText(item.get("from"),row.from,sizeof(row.from)) ||
        !traffic_detail::copyText(item.get("to"),row.to,sizeof(row.to)) ||
        !detail::text(item.get("status"),value) || !traffic_detail::routeStatus(value,row.status) ||
        !detail::text(item.get("route_match"),value)) return false;
    if (!std::strcmp(value,"matched")) row.match=TrafficMatch::Matched;
    else if (!std::strcmp(value,"changed")) row.match=TrafficMatch::Changed;
    else if (!std::strcmp(value,"unknown")) row.match=TrafficMatch::Unknown;
    else return false;
    if (!traffic_detail::optionalInt(item.get("duration_s"),row.durationS,row.hasDuration) ||
        !traffic_detail::optionalInt(item.get("delay_s"),row.delayS,row.hasDelay) ||
        !traffic_detail::optionalInt(item.get("affected_length_m"),row.affectedM,row.hasAffected) ||
        !traffic_detail::optionalInt(item.get("incident_speed_kmh"),row.speedKmh,row.hasSpeed) ||
        !traffic_detail::copyText(item.get("fetched_at"),row.fetchedAt,sizeof(row.fetchedAt),true)) return false;
    int64_t routeFetched = 0;
    if (row.fetchedAt[0] && !detail::timestamp(row.fetchedAt, routeFetched)) return false;
    for (uint8_t i = 0; i < parsed.routeCount; ++i)
      if (!std::strcmp(parsed.routes[i].id, row.id)) return false;
    if (row.status != TrafficRouteStatus::Ok || row.match != TrafficMatch::Matched)
      row.hasDuration = row.hasDelay = row.hasAffected = row.hasSpeed = false;
    parsed.routes[parsed.routeCount++] = row;
  }
  parsed.valid = true; result = parsed; return true;
}
inline bool decodeTrafficProfiles(const char* data,size_t size,TrafficProfiles& result) {
  detail::Json root; detail::Parser parser(data,size);
  if (!parser.parse(root) || root.type != detail::Json::Object) return false;
  TrafficProfiles parsed;
  if (!detail::exactKeys(root,{"version","mode","default_profile_id","profiles"})) return false;
  const auto* version = root.get("version");
  if (!version || version->type != detail::Json::Number || version->number != 1) return false;
  if (!traffic_detail::mode(root,parsed.mode) || !traffic_detail::copyText(root.get("default_profile_id"),parsed.defaultId,sizeof(parsed.defaultId))) return false;
  const auto* profiles=root.get("profiles");
  if (!profiles || profiles->type!=detail::Json::Array || profiles->array.empty() || profiles->array.size()>8) return false;
  bool found=false;
  for(const auto& item:profiles->array) {
    if(!detail::exactKeys(item,{"id","name"})) return false;
    auto& profile=parsed.items[parsed.count++];
    if(!traffic_detail::copyText(item.get("id"),profile.id,sizeof(profile.id)) || !traffic_detail::copyText(item.get("name"),profile.name,sizeof(profile.name))) return false;
    for (uint8_t i = 0; i + 1 < parsed.count; ++i)
      if (!std::strcmp(parsed.items[i].id, profile.id)) return false;
    found |= std::strcmp(profile.id,parsed.defaultId)==0;
  }
  if(!found) return false;
  parsed.valid=true; result=parsed; return true;
}
inline bool decodeTrafficIncidents(const char* data,size_t size,TrafficIncidentSnapshot& result,
                                   bool nearby = false, unsigned version = 1) {
  if (version != 1 && (version != 2 || !nearby)) return false;
  detail::Json root; detail::Parser parser(data,size);
  if(!parser.parse(root)||root.type!=detail::Json::Object) return false;
  int64_t locationAt = 0;
  if (version == 2) {
    if (!detail::exactKeys(root,{"version","source","mode","profile_id","status","fetched_at","display_until","next_fetch_at","attribution","area_id","area_name","counts","items","truncated","roads","roads_truncated","restriction_count","location"})) return false;
    const auto* location = root.get("location");
    if (!location || !detail::exactKeys(*location, {"observed_at"})) return false;
    const auto* stamp = location->get("observed_at");
    const char* observed = nullptr;
    if (!stamp) return false;
    if (!detail::text(stamp, observed) || !detail::timestamp(observed, locationAt)) locationAt=0;
  } else if (nearby) {
    if (!detail::exactKeys(root,{"version","source","mode","profile_id","status","fetched_at","display_until","next_fetch_at","attribution","area_id","area_name","counts","items","truncated","roads","roads_truncated","restriction_count"})) return false;
  } else if(!detail::exactKeys(root,{"version","source","mode","profile_id","status","fetched_at","display_until","next_fetch_at","attribution","area_id","area_name","counts","items","truncated"})) return false;
  // A complete snapshot can exceed the local task's stack budget. Keep the
  // temporary off the stack and only publish it after the whole reply validates.
  std::unique_ptr<TrafficIncidentSnapshot> storage(new (std::nothrow) TrafficIncidentSnapshot{});
  if (!storage) return false;
  auto& parsed = *storage;
  if(!traffic_detail::common(root,parsed.common,version) ||
     !traffic_detail::copyText(root.get("area_id"),parsed.areaId,sizeof(parsed.areaId),true) ||
     !traffic_detail::copyText(root.get("area_name"),parsed.areaName,sizeof(parsed.areaName),true)) return false;
  int64_t fetchedAt=0;
  if (locationAt>0 && detail::timestamp(parsed.common.fetchedAt,fetchedAt) && locationAt<=fetchedAt)
    parsed.locationAt=locationAt;
  const auto* counts=root.get("counts");
  if(!counts) return false;
  if(counts->type==detail::Json::Object) {
    auto readCount=[&](const char* key,uint32_t& out) { return traffic_detail::unsignedCount(counts->get(key),out); };
    if(!readCount("all",parsed.all)||!readCount("matched",parsed.matched)||
       !readCount("congestion",parsed.congestion)||!readCount("accident",parsed.accident)||
       !readCount("road_closed",parsed.roadClosed)) return false;
    parsed.hasCounts=true;
  } else if(counts->type!=detail::Json::Null) return false;
  const auto* items=root.get("items"); const auto* truncated=root.get("truncated");
  if(!items||items->type!=detail::Json::Array||items->array.size()>20||!truncated||truncated->type!=detail::Json::Bool) return false;
  parsed.truncated=truncated->boolean;
  for(const auto& item:items->array) {
    if(!detail::exactKeys(item,{"id","category","road_number","from","to","direction","length_m","delay_s","last_report_at"})) return false;
    auto& row=parsed.items[parsed.count++]; const char* category=nullptr;
    if(!traffic_detail::copyText(item.get("id"),row.id,sizeof(row.id))||
       !detail::text(item.get("category"),category)||
       !traffic_detail::copyText(item.get("road_number"),row.roadNumber,sizeof(row.roadNumber),true)||
       !traffic_detail::copyText(item.get("from"),row.from,sizeof(row.from),true)||
       !traffic_detail::copyText(item.get("to"),row.to,sizeof(row.to),true)||
       !traffic_detail::copyText(item.get("direction"),row.direction,sizeof(row.direction),true)||
       !traffic_detail::optionalInt(item.get("length_m"),row.lengthM,row.hasLength)||
       !traffic_detail::optionalInt(item.get("delay_s"),row.delayS,row.hasDelay)||
       !traffic_detail::copyText(item.get("last_report_at"),row.lastReportAt,sizeof(row.lastReportAt),true)) return false;
    int64_t reportAt = 0;
    if (row.lastReportAt[0] && !detail::timestamp(row.lastReportAt, reportAt)) return false;
    for (uint8_t i = 0; i + 1 < parsed.count; ++i)
      if (!std::strcmp(parsed.items[i].id, row.id)) return false;
    if(!std::strcmp(category,"accident")) row.category=TrafficIncidentCategory::Accident;
    else if(!std::strcmp(category,"congestion")) row.category=TrafficIncidentCategory::Congestion;
    else if(!std::strcmp(category,"roadworks")) row.category=TrafficIncidentCategory::Roadworks;
    else if(!std::strcmp(category,"lane_closed")) row.category=TrafficIncidentCategory::LaneClosed;
    else if(!std::strcmp(category,"road_closed")) row.category=TrafficIncidentCategory::RoadClosed;
    else if(!std::strcmp(category,"other")) row.category=TrafficIncidentCategory::Other;
    else if(!std::strcmp(category,"unknown")) row.category=TrafficIncidentCategory::Unknown;
    else return false;
  }
  if (nearby) {
    const auto* roads = root.get("roads");
    const auto* roadsTruncated = root.get("roads_truncated");
    int32_t restrictions = 0;
    if (!roads || roads->type != detail::Json::Array || roads->array.size() > 20 ||
        !roadsTruncated || roadsTruncated->type != detail::Json::Bool ||
        !traffic_detail::optionalInt(root.get("restriction_count"), restrictions, parsed.hasRestrictionCount)) return false;
    parsed.restrictionCount = static_cast<uint32_t>(restrictions);
    parsed.roadsTruncated = roadsTruncated->boolean;
    for (const auto& item : roads->array) {
      if (!detail::exactKeys(item,{"road_number","name","total","congestion","accident","restrictions","road_closed","max_delay_s","max_affected_m","item_mask"})) return false;
      auto& row = parsed.roads[parsed.roadCount];
      if (!traffic_detail::copyText(item.get("road_number"),row.roadNumber,sizeof(row.roadNumber)) || !row.roadNumber[0] ||
          !traffic_detail::copyText(item.get("name"),row.name,sizeof(row.name),true) ||
          !traffic_detail::unsignedCount(item.get("total"),row.total) || !row.total ||
          !traffic_detail::unsignedCount(item.get("congestion"),row.congestion) ||
          !traffic_detail::unsignedCount(item.get("accident"),row.accident) ||
          !traffic_detail::unsignedCount(item.get("restrictions"),row.restrictions) ||
          !traffic_detail::unsignedCount(item.get("road_closed"),row.roadClosed) ||
          !traffic_detail::unsignedCount(item.get("item_mask"),row.itemMask) || !row.itemMask ||
          (row.itemMask & ~((uint32_t{1} << parsed.count) - 1u)) != 0 ||
          !traffic_detail::optionalInt(item.get("max_delay_s"),row.maxDelayS,row.hasMaxDelay) ||
          !traffic_detail::optionalInt(item.get("max_affected_m"),row.maxAffectedM,row.hasMaxAffected) ||
          row.congestion > row.total || row.accident > row.total || row.restrictions > row.total || row.roadClosed > row.restrictions) return false;
      for (uint8_t i = 0; i < parsed.roadCount; ++i)
        if (!std::strcmp(parsed.roads[i].roadNumber,row.roadNumber)) return false;
      ++parsed.roadCount;
    }
    const bool success = parsed.common.status == TrafficStatus::Ok || parsed.common.status == TrafficStatus::Partial;
    if (success) {
      if (!parsed.hasCounts || !parsed.hasRestrictionCount || !parsed.common.fetchedAt[0] ||
          !parsed.common.nextFetchAt[0] || parsed.matched > parsed.all || parsed.restrictionCount > parsed.matched ||
          parsed.roadClosed > parsed.restrictionCount || parsed.count > parsed.matched ||
          (parsed.common.mode == TrafficMode::Replay && !parsed.common.displayUntil[0])) return false;
    } else if (parsed.hasCounts || parsed.hasRestrictionCount || parsed.count || parsed.roadCount || parsed.roadsTruncated) return false;
  }
  parsed.common.valid=true; result=parsed; return true;
}
inline bool decodeNearbyTraffic(const char* data,size_t size,TrafficIncidentSnapshot& result) {
  return decodeTrafficIncidents(data,size,result,true);
}
inline bool decodeTrafficFull(const char* data, size_t size, TrafficFullSnapshot& result) {
  if (!data || !size || size > 4u * 1024u * 1024u) return false;
  std::unique_ptr<TrafficFullSnapshot> storage(new (std::nothrow) TrafficFullSnapshot{});
  if (!storage) return false;
  auto& parsed = *storage;
  detail::Json root;
  detail::Parser parser(data, size);
  auto rowCallback = [&](const char* key, const detail::Json& item) {
    if (!std::strcmp(key, "roads")) {
      if (parsed.roadCount >= 128 || !detail::exactKeys(item,{"road_number","name","total","congestion","accident","restrictions","road_closed","max_delay_s","max_affected_m"})) return false;
      TrafficFullRoadSummary row;
      if (!traffic_detail::copyText(item.get("road_number"),row.roadNumber,sizeof(row.roadNumber)) || !row.roadNumber[0] ||
          !traffic_detail::copyText(item.get("name"),row.name,sizeof(row.name),true) ||
          !traffic_detail::unsignedCount(item.get("total"),row.total) || !row.total ||
          !traffic_detail::unsignedCount(item.get("congestion"),row.congestion) ||
          !traffic_detail::unsignedCount(item.get("accident"),row.accident) ||
          !traffic_detail::unsignedCount(item.get("restrictions"),row.restrictions) ||
          !traffic_detail::unsignedCount(item.get("road_closed"),row.roadClosed) ||
          !traffic_detail::optionalInt(item.get("max_delay_s"),row.maxDelayS,row.hasMaxDelay) ||
          !traffic_detail::optionalInt(item.get("max_affected_m"),row.maxAffectedM,row.hasMaxAffected) ||
          row.congestion > row.total || row.accident > row.total || row.restrictions > row.total || row.roadClosed > row.restrictions) return false;
      for (const auto& old : parsed.roads) if (!std::strcmp(old.roadNumber,row.roadNumber)) return false;
      parsed.roads.push_back(row); ++parsed.roadCount; return true;
    }
    if (parsed.count >= 4096 || !detail::exactKeys(item,{"id","category","road_number","from","to","direction","length_m","delay_s","last_report_at","road_indices"})) return false;
    TrafficFullIncident row; const char* category = nullptr;
    if (!traffic_detail::copyText(item.get("id"),row.id,sizeof(row.id)) || !detail::text(item.get("category"),category) ||
        !traffic_detail::copyText(item.get("road_number"),row.roadNumber,sizeof(row.roadNumber),true) ||
        !traffic_detail::copyText(item.get("from"),row.from,sizeof(row.from),true) ||
        !traffic_detail::copyText(item.get("to"),row.to,sizeof(row.to),true) ||
        !traffic_detail::copyText(item.get("direction"),row.direction,sizeof(row.direction),true) ||
        !traffic_detail::optionalInt(item.get("length_m"),row.lengthM,row.hasLength) ||
        !traffic_detail::optionalInt(item.get("delay_s"),row.delayS,row.hasDelay) ||
        !traffic_detail::copyText(item.get("last_report_at"),row.lastReportAt,sizeof(row.lastReportAt),true)) return false;
    int64_t reportAt = 0;
    if (row.lastReportAt[0] && !detail::timestamp(row.lastReportAt,reportAt)) return false;
    if (!std::strcmp(category,"accident")) row.category=TrafficIncidentCategory::Accident;
    else if (!std::strcmp(category,"congestion")) row.category=TrafficIncidentCategory::Congestion;
    else if (!std::strcmp(category,"roadworks")) row.category=TrafficIncidentCategory::Roadworks;
    else if (!std::strcmp(category,"lane_closed")) row.category=TrafficIncidentCategory::LaneClosed;
    else if (!std::strcmp(category,"road_closed")) row.category=TrafficIncidentCategory::RoadClosed;
    else if (!std::strcmp(category,"other")) row.category=TrafficIncidentCategory::Other;
    else if (!std::strcmp(category,"unknown")) row.category=TrafficIncidentCategory::Unknown;
    else return false;
    const auto* indices = item.get("road_indices");
    if (!indices || indices->type != detail::Json::Array || indices->array.empty() || indices->array.size() > 128) return false;
    for (const auto& index : indices->array) {
      if (index.type != detail::Json::Number || index.number < 0 || index.number >= 128) return false;
      const auto i = static_cast<uint16_t>(index.number);
      const uint32_t bit = uint32_t{1} << (i % 32);
      if (row.roadMask[i / 32] & bit) return false;
      row.roadMask[i / 32] |= bit;
    }
    for (const auto& old : parsed.items) if (!std::strcmp(old.id,row.id)) return false;
    parsed.items.push_back(row); ++parsed.count; return true;
  };
  if (!parser.parseStreamingArrays(root,"roads","items",rowCallback) || root.type != detail::Json::Object ||
      !detail::exactKeys(root,{"version","source","mode","profile_id","status","fetched_at","display_until","next_fetch_at","attribution","area_id","area_name","counts","items","truncated","roads","roads_truncated","restriction_count"})) return false;
  if (!traffic_detail::common(root,parsed.common) ||
      !traffic_detail::copyText(root.get("area_id"),parsed.areaId,sizeof(parsed.areaId),true) ||
      !traffic_detail::copyText(root.get("area_name"),parsed.areaName,sizeof(parsed.areaName),true)) return false;
  const auto* counts = root.get("counts"); const auto* truncated = root.get("truncated");
  const auto* roadsTruncated = root.get("roads_truncated"); int32_t restrictions = 0;
  if (!counts || !truncated || truncated->type != detail::Json::Bool || truncated->boolean ||
      !roadsTruncated || roadsTruncated->type != detail::Json::Bool || roadsTruncated->boolean ||
      !traffic_detail::optionalInt(root.get("restriction_count"),restrictions,parsed.hasRestrictionCount)) return false;
  parsed.truncated = false; parsed.roadsTruncated = false;
  const bool success = parsed.common.status == TrafficStatus::Ok || parsed.common.status == TrafficStatus::Partial;
  if (!success) {
    if ((parsed.common.status != TrafficStatus::Unavailable && parsed.common.status != TrafficStatus::Disabled) ||
        counts->type != detail::Json::Null || parsed.hasRestrictionCount || parsed.count || parsed.roadCount ||
        parsed.common.fetchedAt[0] || parsed.common.displayUntil[0]) return false;
  } else {
    parsed.hasCounts = true;
    parsed.restrictionCount = static_cast<uint32_t>(restrictions);
    if (counts->type != detail::Json::Object ||
        !traffic_detail::unsignedCount(counts->get("all"),parsed.all) || !traffic_detail::unsignedCount(counts->get("matched"),parsed.matched) ||
        !traffic_detail::unsignedCount(counts->get("congestion"),parsed.congestion) || !traffic_detail::unsignedCount(counts->get("accident"),parsed.accident) ||
        !traffic_detail::unsignedCount(counts->get("road_closed"),parsed.roadClosed) || counts->object.size() != 5 ||
        !parsed.hasRestrictionCount || !parsed.common.fetchedAt[0] || !parsed.common.nextFetchAt[0] || parsed.matched > parsed.all ||
      parsed.restrictionCount > parsed.matched || parsed.roadClosed > parsed.restrictionCount || parsed.count != parsed.matched ||
        (parsed.common.mode == TrafficMode::Replay && !parsed.common.displayUntil[0])) return false;
  }
  for (const auto& item : parsed.items)
    for (uint16_t i = parsed.roadCount; i < 128; ++i)
      if (item.includesRoad(i)) return false;
  parsed.common.valid = true;
  result = std::move(parsed);
  return true;
}
}
