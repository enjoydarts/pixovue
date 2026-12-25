#pragma once
#include <ArduinoJson.h>
#include <cstdint>
#include <cstring>
namespace pixovue::spacealert {
inline constexpr size_t kMaxResponseBytes = 12 * 1024, kMaxActiveEvents = 16, kMaxRecentEvents = 8,
                        kMaxSources = 8;
enum class Coverage : uint8_t { Fresh, Partial, Unknown, Disabled };
enum class Origin : uint8_t { Official, Derived };
enum class Kind : uint8_t { Observed, Estimated, Forecast, Published };
enum class Lifecycle : uint8_t {
  Alert,
  Watch,
  Warning,
  Observed,
  Ended,
  Canceled,
  Expired,
  Downgraded,
  Conflict
};
struct Event {
  char id[65]{}, family[16]{};
  Origin origin = Origin::Official;
  Kind kind = Kind::Published;
  Lifecycle lifecycle = Lifecycle::Observed;
  uint8_t level = 0;
  int64_t eventAt = 0, issuedAt = 0, evidenceAt = 0, notificationEligibleUntil = 0;
  uint32_t revision = 0;
  char summaryJa[193]{}, sourceRef[97]{}, correlationId[65]{};
};
struct SourceHealth {
  char source[33]{}, state[25]{}, reason[97]{};
  int64_t lastSuccessAt = 0, observedAt = 0, issueAt = 0;
};
struct Snapshot {
  uint32_t revision = 0;
  int64_t snapshotAt = 0;
  Coverage coverage = Coverage::Unknown;
  bool synthetic = false, truncated = false, valid = false;
  SourceHealth sources[kMaxSources]{};
  uint8_t sourceCount = 0;
  Event active[kMaxActiveEvents]{}, recent[kMaxRecentEvents]{};
  uint8_t activeCount = 0, recentCount = 0;
};
inline bool validUtf8(const char* s, size_t n) {
  size_t i = 0;
  while (i < n) {
    const uint8_t c = static_cast<uint8_t>(s[i]);
    if (c < 0x20 || c == 0x7f) return false;
    if (c < 0x80) {
      ++i;
      continue;
    }
    size_t count = 0;
    uint32_t cp = 0;
    if (c >= 0xc2 && c <= 0xdf) {
      count = 2;
      cp = c & 31;
    } else if (c >= 0xe0 && c <= 0xef) {
      count = 3;
      cp = c & 15;
    } else if (c >= 0xf0 && c <= 0xf4) {
      count = 4;
      cp = c & 7;
    } else
      return false;
    if (i + count > n) return false;
    for (size_t j = 1; j < count; ++j) {
      const uint8_t tail = static_cast<uint8_t>(s[i + j]);
      if ((tail & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (tail & 63);
    }
    if ((count == 3 && cp < 0x800) || (count == 4 && cp < 0x10000) || cp > 0x10ffff ||
        (cp >= 0xd800 && cp <= 0xdfff))
      return false;
    i += count;
  }
  return true;
}
inline bool copyText(JsonVariantConst value, char* out, size_t cap, bool required) {
  if (!cap) return false;
  if (value.isNull()) return !required;
  if (!value.is<const char*>()) return false;
  const char* s = value.as<const char*>();
  const size_t n = value.as<JsonString>().size();
  if ((required && !n) || n >= cap || strlen(s) != n || !validUtf8(s, n)) return false;
  memcpy(out, s, n);
  out[n] = '\0';
  return true;
}
inline bool optionalEpoch(JsonObjectConst obj, const char* key, int64_t& out, int64_t now) {
  JsonVariantConst v = obj[key];
  if (v.isNull()) {
    out = 0;
    return true;
  }
  if (!(v.is<uint32_t>() || v.is<uint64_t>())) return false;
  uint64_t n = v.as<uint64_t>();
  if (!n || n > static_cast<uint64_t>(now + 86400)) return false;
  out = static_cast<int64_t>(n);
  return true;
}
inline bool enumText(JsonVariantConst value, const char* const* options, size_t count, uint8_t& out) {
  if (!value.is<const char*>()) return false;
  const char* s = value.as<const char*>();
  for (size_t i = 0; i < count; ++i)
    if (!strcmp(s, options[i])) {
      out = static_cast<uint8_t>(i);
      return true;
    }
  return false;
}
inline bool decodeEvent(JsonObjectConst obj, int64_t now, Event& out) {
  static constexpr const char* families[] = {"flare", "radio", "geomagnetic", "radiation", "ionosphere"};
  static constexpr const char* origins[] = {"official", "derived"};
  static constexpr const char* kinds[] = {"observed", "estimated", "forecast", "published"};
  static constexpr const char* life[] = {"alert",    "watch",   "warning",    "observed", "ended",
                                         "canceled", "expired", "downgraded", "conflict"};
  uint8_t i = 0;
  if (obj.isNull() || !copyText(obj["id"], out.id, sizeof(out.id), true) || !obj["revision"].is<uint32_t>() ||
      !obj["level"].is<uint8_t>() || obj["level"].as<uint8_t>() > 5 ||
      !enumText(obj["family"], families, 5, i))
    return false;
  strncpy(out.family, families[i], sizeof(out.family) - 1);
  if (!enumText(obj["origin"], origins, 2, i)) return false;
  out.origin = static_cast<Origin>(i);
  if (!enumText(obj["kind"], kinds, 4, i)) return false;
  out.kind = static_cast<Kind>(i);
  if (!enumText(obj["lifecycle"], life, 9, i)) return false;
  out.lifecycle = static_cast<Lifecycle>(i);
  out.revision = obj["revision"].as<uint32_t>();
  out.level = obj["level"].as<uint8_t>();
  return optionalEpoch(obj, "eventAt", out.eventAt, now) && out.eventAt &&
         optionalEpoch(obj, "issuedAt", out.issuedAt, now) &&
         optionalEpoch(obj, "evidenceAt", out.evidenceAt, now) &&
         optionalEpoch(obj, "notificationEligibleUntil", out.notificationEligibleUntil, now) &&
         copyText(obj["summaryJa"], out.summaryJa, sizeof(out.summaryJa), true) &&
         copyText(obj["sourceRef"], out.sourceRef, sizeof(out.sourceRef), false) &&
         copyText(obj["correlationId"], out.correlationId, sizeof(out.correlationId), false);
}
inline bool sourceStateValid(const char* state) {
  return !std::strcmp(state, "fresh") || !std::strcmp(state, "partial") || !std::strcmp(state, "stale") ||
         !std::strcmp(state, "unavailable") || !std::strcmp(state, "disabled");
}
inline bool decodeSpaceAlerts(const uint8_t* bytes, size_t length, int64_t now, Snapshot& out) {
  out = Snapshot{};
  if (!bytes || !length || length > kMaxResponseBytes || now <= 0) return false;
  JsonDocument d;
  if (deserializeJson(d, bytes, length, DeserializationOption::NestingLimit(5))) return false;
  JsonObjectConst root = d.as<JsonObjectConst>();
  if (root.isNull() || !root["schemaVersion"].is<uint8_t>() || root["schemaVersion"].as<uint8_t>() != 1 ||
      !root["revision"].is<uint32_t>() || !root["synthetic"].is<bool>() || !root["truncated"].is<bool>())
    return false;
  static constexpr const char* coverage[] = {"fresh", "partial", "unknown", "disabled"};
  uint8_t ci = 0;
  if (!enumText(root["coverage"], coverage, 4, ci)) return false;
  Snapshot& c = out;
  c.revision = root["revision"].as<uint32_t>();
  c.coverage = static_cast<Coverage>(ci);
  c.synthetic = root["synthetic"].as<bool>();
  c.truncated = root["truncated"].as<bool>();
  if (!optionalEpoch(root, "snapshotAt", c.snapshotAt, now) || !c.snapshotAt) return false;
  JsonArrayConst sources = root["sourceHealth"].as<JsonArrayConst>(),
                 active = root["active"].as<JsonArrayConst>(), recent = root["recent"].as<JsonArrayConst>();
  if (sources.isNull() || sources.size() > kMaxSources || active.isNull() ||
      active.size() > kMaxActiveEvents || recent.isNull() || recent.size() > kMaxRecentEvents)
    return false;
  for (JsonVariantConst item : sources) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& s = c.sources[c.sourceCount];
    JsonObjectConst o = item.as<JsonObjectConst>();
    if (!copyText(o["source"], s.source, sizeof(s.source), true) ||
        !copyText(o["state"], s.state, sizeof(s.state), true) || !sourceStateValid(s.state) ||
        !copyText(o["reason"], s.reason, sizeof(s.reason), false) ||
        !optionalEpoch(o, "lastSuccessAt", s.lastSuccessAt, now) ||
        !optionalEpoch(o, "observedAt", s.observedAt, now) || !optionalEpoch(o, "issueAt", s.issueAt, now))
      return false;
    for (size_t j = 0; j < c.sourceCount; ++j)
      if (!std::strcmp(c.sources[j].source, s.source)) return false;
    ++c.sourceCount;
  }
  for (JsonVariantConst item : active) {
    if (!decodeEvent(item.as<JsonObjectConst>(), now, c.active[c.activeCount])) return false;
    for (size_t j = 0; j < c.activeCount; ++j)
      if (!std::strcmp(c.active[j].id, c.active[c.activeCount].id)) return false;
    if (c.active[c.activeCount].revision > c.revision) return false;
    ++c.activeCount;
  }
  for (JsonVariantConst item : recent) {
    if (!decodeEvent(item.as<JsonObjectConst>(), now, c.recent[c.recentCount])) return false;
    for (size_t j = 0; j < c.recentCount; ++j)
      if (!std::strcmp(c.recent[j].id, c.recent[c.recentCount].id)) return false;
    if (c.recent[c.recentCount].revision > c.revision) return false;
    ++c.recentCount;
  }
  c.valid = true;
  return true;
}
inline bool notificationEligible(const Snapshot& s, const Event& e, int64_t now) {
  if (!s.valid || (s.coverage != Coverage::Fresh && s.coverage != Coverage::Partial) || s.synthetic ||
      s.truncated || e.notificationEligibleUntil <= now || !e.level)
    return false;
  if (!((e.origin == Origin::Official && e.kind == Kind::Published && e.lifecycle == Lifecycle::Alert) ||
        (e.origin == Origin::Derived && e.kind == Kind::Observed && e.lifecycle == Lifecycle::Observed)))
    return false;
  const int64_t evidence = e.origin == Origin::Official ? e.issuedAt : e.evidenceAt;
  if (evidence <= 0 || evidence > now || now - evidence > 120) return false;
  if (!std::strcmp(e.family, "ionosphere")) return false;
  const char* source = e.origin == Origin::Official            ? "noaa-alerts"
                       : !std::strcmp(e.family, "flare")       ? "noaa-xray"
                       : !std::strcmp(e.family, "radiation")   ? "noaa-protons"
                       : !std::strcmp(e.family, "geomagnetic") ? "noaa-kp"
                                                               : "noaa-scales";
  const int64_t maxAge = !std::strcmp(source, "noaa-alerts")    ? 180
                         : !std::strcmp(source, "noaa-xray")    ? 300
                         : !std::strcmp(source, "noaa-protons") ? 1200
                         : !std::strcmp(source, "noaa-kp")      ? 14400
                                                                : 900;
  for (size_t i = 0; i < s.sourceCount; ++i) {
    const auto& feed = s.sources[i];
    if (std::strcmp(feed.source, source) || std::strcmp(feed.state, "fresh")) continue;
    const int64_t at = !std::strcmp(source, "noaa-alerts") ? feed.lastSuccessAt : feed.observedAt;
    if (at > 0 && at <= now && now - at <= maxAge) return true;
  }
  return false;
}
}  // namespace pixovue::spacealert
