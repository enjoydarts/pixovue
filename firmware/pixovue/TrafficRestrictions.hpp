#pragma once

#if __has_include("generated/Traffic.hpp")
#include "generated/Traffic.hpp"
#else
#include "../shared/Traffic.hpp"
#endif

#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

namespace pixovue::traffic {

enum class RestrictionKind : uint8_t { RoadClosed, LaneClosed, Roadworks };

struct RestrictionNotice {
  RestrictionKind kind = RestrictionKind::Roadworks;
  std::string roadNumber;
  std::string direction;
  std::string from;
  std::string to;
  std::string text;
};

inline bool displayable(const tab5::TrafficSnapshot& snapshot, int64_t nowUtcSeconds) {
  if (!snapshot.valid || snapshot.mode != tab5::TrafficMode::Live ||
      (snapshot.status != tab5::TrafficStatus::Ok && snapshot.status != tab5::TrafficStatus::Partial))
    return false;
  int64_t fetched = 0;
  if (!tab5::detail::timestamp(snapshot.fetchedAt, fetched) || fetched > nowUtcSeconds) return false;
  int64_t expiry = 0;
  // A null deadline can mean that Miruba keeps the last view until replaced.
  // It does not prove that a restriction is still current, so never advertise it.
  return snapshot.displayUntil[0] && tab5::detail::timestamp(snapshot.displayUntil, expiry) &&
         expiry > nowUtcSeconds;
}

inline bool displayableNearby(const tab5::TrafficIncidentSnapshot& snapshot, int64_t nowUtcSeconds) {
  const auto& common = snapshot.common;
  if (std::strcmp(common.profileId, "nearby") || !snapshot.hasCounts || !common.valid ||
      common.mode != tab5::TrafficMode::Live ||
      (common.status != tab5::TrafficStatus::Ok && common.status != tab5::TrafficStatus::Partial)) return false;
  int64_t fetched = 0;
  if (!tab5::detail::timestamp(common.fetchedAt, fetched) || fetched > nowUtcSeconds ||
      nowUtcSeconds - fetched >= 1800) return false;
  // The nearby endpoint can omit expiry when its retention setting is enabled.
  return !common.displayUntil[0] || displayable(common, nowUtcSeconds);
}

inline int rank(RestrictionKind kind) {
  switch (kind) {
    case RestrictionKind::RoadClosed: return 3;
    case RestrictionKind::LaneClosed: return 2;
    case RestrictionKind::Roadworks: return 1;
  }
  return 0;
}

inline std::optional<RestrictionKind> restrictionKind(tab5::TrafficIncidentCategory category) {
  switch (category) {
    case tab5::TrafficIncidentCategory::RoadClosed: return RestrictionKind::RoadClosed;
    case tab5::TrafficIncidentCategory::LaneClosed: return RestrictionKind::LaneClosed;
    case tab5::TrafficIncidentCategory::Roadworks: return RestrictionKind::Roadworks;
    default: return std::nullopt;
  }
}

inline bool sameText(const char* left, const char* right) {
  return left && right && left[0] && right[0] && std::strcmp(left, right) == 0;
}

inline std::string label(RestrictionKind kind) {
  switch (kind) {
    case RestrictionKind::RoadClosed: return "通行止";
    case RestrictionKind::LaneClosed: return "車線規制";
    case RestrictionKind::Roadworks: return "工事規制";
  }
  return {};
}

inline std::optional<RestrictionNotice> findRestriction(
    const tab5::TrafficIncidentSnapshot& incidents, const tab5::TrafficSnapshot& monitored,
    int64_t nowUtcSeconds) {
  if (!displayable(incidents.common, nowUtcSeconds) || !displayable(monitored, nowUtcSeconds) ||
      std::strcmp(incidents.common.profileId, monitored.profileId) != 0)
    return std::nullopt;

  const tab5::TrafficRoute* selectedRoute = nullptr;
  const tab5::TrafficIncident* selectedIncident = nullptr;
  RestrictionKind selectedKind = RestrictionKind::Roadworks;
  int selectedRank = 0;
  for (uint8_t i = 0; i < incidents.count; ++i) {
    const auto& incident = incidents.items[i];
    const auto kind = restrictionKind(incident.category);
    if (!kind) continue;
    for (uint8_t j = 0; j < monitored.routeCount; ++j) {
      const auto& route = monitored.routes[j];
      if (route.status != tab5::TrafficRouteStatus::Ok || route.match != tab5::TrafficMatch::Matched ||
          !sameText(route.roadNumber, incident.roadNumber) ||
          !sameText(route.direction, incident.direction) ||
          !sameText(route.from, incident.from) || !sameText(route.to, incident.to))
        continue;
      const int candidateRank = rank(*kind);
      if (candidateRank > selectedRank) {
        selectedRank = candidateRank;
        selectedKind = *kind;
        selectedRoute = &route;
        selectedIncident = &incident;
      }
    }
  }
  if (!selectedRoute || !selectedIncident) return std::nullopt;

  RestrictionNotice notice;
  notice.kind = selectedKind;
  notice.roadNumber = selectedRoute->roadNumber;
  notice.direction = selectedRoute->direction;
  notice.from = selectedRoute->from;
  notice.to = selectedRoute->to;
  notice.text = label(selectedKind) + "　" + notice.roadNumber + " " + notice.direction + "\n" +
                notice.from + " → " + notice.to;
  return notice;
}

}  // namespace pixovue::traffic
