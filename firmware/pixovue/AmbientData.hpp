#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <vector>

#include "Weather.hpp"

namespace pixovue::ambient {

enum class Scene { Indoor, News, Journey, Astronomy, Cost };
struct Meta {
  char source[24]{};
  int64_t observedAt = 0;
  int64_t fetchedAt = 0;
  int64_t expiresAt = 0;
  bool partial = false;
  bool available = true;
  bool stale = false;
};
struct Indoor {
  Meta meta{};
  float temperatureC = 0, humidityPct = 0;
  bool temperatureValid = false, humidityValid = false;
  struct Sample { int64_t at = 0; float temperatureC = 0; bool temperatureValid = false; } history[24]{};
  size_t historyCount = 0;
};
struct News {
  Meta meta{};
  struct Item {
    char id[96]{}, publisher[97]{};
    std::string title, summary;
    int64_t publishedAt = 0, ingestedAt = 0;
    bool excerpt = false;
    uint32_t part = 0, parts = 1;
    char revision[65]{};
  };
  Item items[10]{};
  size_t itemCount = 0;
};
struct Journey {
  Meta meta{};
  char date[11]{}, locality[97]{}, mapId[37]{}, routeStatus[16]{};
  float distanceKm = 0;
  struct Point { uint16_t x = 0, y = 0; bool separator = false; } points[128]{};
  size_t pointCount = 0;
};
struct Astronomy {
  Meta meta{};
  char date[11]{}, sunrise[21]{}, sunset[21]{};
  float moonAge = 0;
  bool sunriseValid = false, sunsetValid = false, moonAgeValid = false;
  std::optional<int64_t> moonriseAt, moonsetAt;
};
struct Cost {
  Meta meta{};
  char date[11]{}, month[8]{};
  double todayUsd = 0, monthUsd = 0;
  uint32_t todayCalls = 0, monthCalls = 0;
};
struct Weather {
  Meta meta{};
  miruba::WeatherData data{};
};

inline bool object(JsonVariantConst value) { return value.is<JsonObjectConst>(); }
inline bool finiteNumber(JsonVariantConst v, double lo, double hi, double& out) {
  if (!v.is<double>() && !v.is<int>() && !v.is<long>() && !v.is<unsigned long>()) return false;
  out = v.as<double>();
  return std::isfinite(out) && out >= lo && out <= hi;
}

inline bool utf8(const char* s, size_t n) {
  size_t i = 0;
  while (i < n) {
    const uint8_t c = static_cast<uint8_t>(s[i]);
    if ((c < 0x20 && c != '\n' && c != '\r' && c != '\t') || c == 0x7f) return false;
    if (c < 0x80) { ++i; continue; }
    size_t count; uint32_t cp;
    if (c >= 0xc2 && c <= 0xdf) { count = 2; cp = c & 0x1f; }
    else if (c >= 0xe0 && c <= 0xef) { count = 3; cp = c & 0x0f; }
    else if (c >= 0xf0 && c <= 0xf4) { count = 4; cp = c & 0x07; }
    else return false;
    if (i + count > n) return false;
    for (size_t j = 1; j < count; ++j) {
      const uint8_t tail = static_cast<uint8_t>(s[i + j]);
      if ((tail & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (tail & 0x3f);
    }
    if ((count == 3 && cp < 0x800) || (count == 4 && cp < 0x10000) || cp > 0x10ffff ||
        (cp >= 0xd800 && cp <= 0xdfff)) return false;
    i += count;
  }
  return true;
}

inline bool copyText(JsonVariantConst v, char* out, size_t cap, bool required = true) {
  if (!v.is<const char*>()) return !required && v.isNull();
  const char* s = v.as<const char*>();
  if (!s) return !required;
  const size_t n = std::strlen(s);
  if ((required && n == 0) || !utf8(s, n)) return false;
  size_t take = std::min(n, cap - 1);
  while (take && (static_cast<uint8_t>(s[take]) & 0xc0) == 0x80) --take;
  if (take < n && take && static_cast<uint8_t>(s[take]) >= 0xc0) {
    const uint8_t lead = static_cast<uint8_t>(s[take]);
    const size_t expected = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
    if (take + expected > std::min(n, cap - 1)) --take;
  }
  for (size_t i = 0; i < take; ++i) out[i] = (s[i] == '\n' || s[i] == '\r' || s[i] == '\t') ? ' ' : s[i];
  out[take] = '\0';
  if (required && take == 0) return false;
  return true;
}

inline bool isoEpoch(const char* s, int64_t& out) {
  if (!s || std::strlen(s) < 20 || std::strlen(s) > 24 || s[4] != '-' || s[7] != '-' || s[10] != 'T' ||
      s[13] != ':' || s[16] != ':') return false;
  for (size_t i : {0U, 1U, 2U, 3U, 5U, 6U, 8U, 9U, 11U, 12U, 14U, 15U, 17U, 18U})
    if (s[i] < '0' || s[i] > '9') return false;
  int y, m, d, hh, mm, ss;
  if (std::sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &m, &d, &hh, &mm, &ss) != 6 ||
      y < 1 || m < 1 || m > 12 || d < 1 || d > 31 || hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) return false;
  if (s[19] == '.') {
    if (std::strlen(s) != 24 || s[23] != 'Z' || s[20] < '0' || s[20] > '9' || s[21] < '0' || s[21] > '9' ||
        s[22] < '0' || s[22] > '9') return false;
  } else if (s[19] != 'Z' || std::strlen(s) != 20) return false;
  // Gregorian civil date to Unix day count, independent of local timezone.
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = int64_t(era) * 146097 + doe - 719468;
  out = days * 86400 + hh * 3600 + mm * 60 + ss;
  // Validate that the civil day was real (rejects e.g. February 31).
  // Recover original year because y was shifted for the epoch conversion.
  const int originalYear = y + (m <= 2);
  const unsigned feb = (originalYear % 4 == 0 && (originalYear % 100 != 0 || originalYear % 400 == 0)) ? 29 : 28;
  const unsigned monthMax = m == 2 ? feb : (m == 4 || m == 6 || m == 9 || m == 11 ? 30U : 31U);
  if (static_cast<unsigned>(d) > monthMax) return false;
  return true;
}

inline bool jstToday(int64_t now, char* out, size_t cap) {
  const time_t local = static_cast<time_t>(now + 9 * 3600);
  struct tm t{};
  if (!gmtime_r(&local, &t)) return false;
  return std::strftime(out, cap, "%Y-%m-%d", &t) == 10;
}

inline bool parseMeta(JsonObjectConst root, int64_t now, Meta& meta, const char* expectedSource) {
  const char* source = root["source"] | static_cast<const char*>(nullptr);
  const char* status = root["status"] | static_cast<const char*>(nullptr);
  const char* observed = root["observedAt"] | static_cast<const char*>(nullptr);
  const char* fetched = root["fetchedAt"] | static_cast<const char*>(nullptr);
  const char* expires = root["expiresAt"] | static_cast<const char*>(nullptr);
  if (!source || std::strcmp(source, expectedSource) || !status ||
      (std::strcmp(status, "ok") && std::strcmp(status, "partial") && std::strcmp(status, "stale") &&
       std::strcmp(status, "unavailable")) ||
      !copyText(root["source"], meta.source, sizeof(meta.source))) return false;
  if (!std::strcmp(status, "unavailable")) {
    meta.available = false;
    return root["payload"].isNull();
  }
  if (!observed || !fetched || !expires ||
      !isoEpoch(observed, meta.observedAt) || !isoEpoch(fetched, meta.fetchedAt) || !isoEpoch(expires, meta.expiresAt) ||
      meta.observedAt > now || meta.fetchedAt > now || meta.expiresAt < meta.fetchedAt ||
      meta.expiresAt - meta.fetchedAt > 86400) return false;
  meta.stale = !std::strcmp(status, "stale");
  if ((!meta.stale && meta.expiresAt < now) || (meta.stale && now - meta.fetchedAt > 86400)) return false;
  if (meta.observedAt > meta.fetchedAt) return false;
  meta.partial = std::strcmp(status, "partial") == 0;
  return true;
}

inline bool decodeIndoor(JsonObjectConst root, int64_t now, Indoor& out) {
  Indoor candidate{};
  if (!parseMeta(root, now, candidate.meta, "vistink")) return false;
  if (!candidate.meta.available) { out = candidate; return true; }
  if (!object(root["payload"])) return false;
  const JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  double value;
  if (!p["temperatureC"].isNull()) {
    if (!finiteNumber(p["temperatureC"], -50, 80, value)) return false;
    candidate.temperatureC = static_cast<float>(value); candidate.temperatureValid = true;
  }
  if (!p["humidityPct"].isNull()) {
    if (!finiteNumber(p["humidityPct"], 0, 100, value)) return false;
    candidate.humidityPct = static_cast<float>(value); candidate.humidityValid = true;
  }
  JsonArrayConst history = p["history"].as<JsonArrayConst>();
  if (!p["history"].isUnbound() && !history.isNull()) {
    if (history.size() > 24) return false;
    int64_t previous = 0;
    for (JsonVariantConst item : history) {
      if (!object(item)) return false;
      const char* at = item["at"] | static_cast<const char*>(nullptr);
      int64_t timestamp = 0;
      if (!at || !isoEpoch(at, timestamp) || timestamp > now || timestamp < previous) return false;
      bool tempValid = !item["temperatureC"].isNull();
      if (tempValid && !finiteNumber(item["temperatureC"], -50, 80, value)) return false;
      candidate.history[candidate.historyCount++] = {timestamp, tempValid ? static_cast<float>(value) : 0, tempValid};
      previous = timestamp;
    }
  }
  if (!candidate.temperatureValid && !candidate.humidityValid) return false;
  out = candidate; return true;
}

// Preserve complete UTF-8 text, rejecting values outside the wire contract.
inline bool newsText(JsonVariantConst v, std::string& out, size_t maxScalars) {
  if (!v.is<const char*>()) return false;
  const JsonString value = v.as<JsonString>();
  const char* text = value.c_str();
  const size_t bytes = value.size();
  if (!text || !bytes || bytes > maxScalars*4 || !utf8(text, bytes)) return false;
  size_t scalars = 0;
  for (size_t i = 0; i < bytes; ++i)
    if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) ++scalars;
  if (scalars > maxScalars) return false;
  out.assign(text, bytes);
  return true;
}

inline bool newsUuid(const char* id) {
  if (std::strlen(id) != 36) return false;
  for (size_t i=0; i<36; ++i) {
    const char c=id[i];
    if (i==8 || i==13 || i==18 || i==23) { if (c!='-') return false; }
    else if (!((c>='0' && c<='9') || (c>='a' && c<='f'))) return false;
  }
  return true;
}
inline bool newsRevision(const char* revision) {
  if (!revision || std::strlen(revision)!=64) return false;
  for (size_t i=0; i<64; ++i)
    if (!((revision[i]>='0' && revision[i]<='9') || (revision[i]>='a' && revision[i]<='f'))) return false;
  return true;
}

inline bool decodeNews(JsonObjectConst root, int64_t now, News& out) {
  std::unique_ptr<News> candidate(new (std::nothrow) News{});
  if (!candidate) return false;
  if (!parseMeta(root, now, candidate->meta, "sifto")) return false;
  if (!candidate->meta.available) { out = *candidate; return true; }
  if (!object(root["payload"])) return false;
  JsonArrayConst items = root["payload"]["items"].as<JsonArrayConst>();
  if (items.isNull() || items.size() > 10) return false;
  for (JsonVariantConst item : items) {
    if (!object(item)) continue;
    const JsonObjectConst itemObject = item.as<JsonObjectConst>();
    News::Item selected{};
    const JsonVariantConst publishedValue = itemObject["publishedAt"];
    const bool publishedPresent = !publishedValue.isUnbound() && !publishedValue.isNull();
    const char* published = item["publishedAt"] | static_cast<const char*>(nullptr);
    const JsonVariantConst ingestedValue = itemObject["ingestedAt"];
    if (!copyText(item["id"], selected.id, sizeof(selected.id)) ||
        !newsText(item["title"], selected.title, 192) ||
        !newsText(item["summary"], selected.summary, 2048) ||
        !copyText(item["publisher"], selected.publisher, sizeof(selected.publisher))) continue;
    const auto excerpt = itemObject["excerpt"];
    if (!excerpt.isUnbound() && !excerpt.is<bool>()) continue;
    selected.excerpt = excerpt | false;
    const auto part=itemObject["part"], parts=itemObject["parts"], revision=itemObject["revision"];
    const bool hasPart=!part.isUnbound(), hasParts=!parts.isUnbound(), hasRevision=!revision.isUnbound();
    if (hasPart || hasParts || hasRevision) {
      if (!hasPart || !hasParts || !hasRevision || !part.is<uint32_t>() || !parts.is<uint32_t>() ||
          !revision.is<const char*>() || selected.excerpt || !newsUuid(selected.id) ||
          item["id"].as<JsonString>().size()!=36 || revision.as<JsonString>().size()!=64) continue;
      selected.part=part.as<uint32_t>();
      selected.parts=parts.as<uint32_t>();
      const char* rev=revision.as<const char*>();
      if (!selected.parts || selected.part>=selected.parts || !newsRevision(rev)) continue;
      std::memcpy(selected.revision,rev,65);
      if (selected.part+1<selected.parts) {
        size_t scalars=0;
        for (unsigned char c : selected.summary) if ((c & 0xc0)!=0x80) ++scalars;
        if (scalars!=2048) continue;
      }
    }
    if (publishedPresent && (!published || !isoEpoch(published, selected.publishedAt))) continue;
    if (!ingestedValue.isUnbound()) {
      const char* ingested = item["ingestedAt"] | static_cast<const char*>(nullptr);
      if (!ingested || !isoEpoch(ingested, selected.ingestedAt)) continue;
    } else {
      if (!publishedPresent) continue;
      selected.ingestedAt = selected.publishedAt;
    }
    if (selected.ingestedAt > now || now - selected.ingestedAt > 86400) continue;
    bool duplicate = false;
    for (size_t i = 0; i < candidate->itemCount; ++i) if (!std::strcmp(candidate->items[i].id, selected.id)) duplicate = true;
    if (!duplicate) candidate->items[candidate->itemCount++] = std::move(selected);
  }
  if (!candidate->itemCount) return false;
  out = std::move(*candidate); return true;
}

inline bool decodeJourney(JsonObjectConst root, int64_t now, Journey& out) {
  Journey candidate{};
  if (!parseMeta(root, now, candidate.meta, "geologkit")) return false;
  if (!candidate.meta.available) { out = candidate; return true; }
  if (!object(root["payload"])) return false;
  JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  const char* date = p["date"] | static_cast<const char*>(nullptr);
  char today[11]{}; double distance;
  if (!date || std::strlen(date) != 10 || !jstToday(now, today, sizeof(today)) || std::strcmp(date, today) ||
      !copyText(p["date"], candidate.date, sizeof(candidate.date)) ||
      !finiteNumber(p["distanceKm"], 0, 1000, distance)) return false;
  candidate.distanceKm = static_cast<float>(distance);
  if (!p["locality"].isNull() && !copyText(p["locality"], candidate.locality, sizeof(candidate.locality), false)) return false;
  if (!p["routeStatus"].isNull()) {
    const char* routeStatus = p["routeStatus"] | static_cast<const char*>(nullptr);
    if (!routeStatus || (std::strcmp(routeStatus, "available") && std::strcmp(routeStatus, "insufficient") &&
                         std::strcmp(routeStatus, "unavailable")) ||
        !copyText(p["routeStatus"], candidate.routeStatus, sizeof(candidate.routeStatus))) return false;
  }
  if (!p["map"].isNull()) {
    if (!object(p["map"])) return false;
    const JsonObjectConst map = p["map"].as<JsonObjectConst>();
    const char* id = map["id"] | static_cast<const char*>(nullptr);
    if (!id || std::strlen(id) != 36) return false;
    for (size_t i = 0; i < 36; ++i) {
      if (i == 8 || i == 13 || i == 18 || i == 23) {
        if (id[i] != '-') return false;
      } else if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f') ||
                   (id[i] >= 'A' && id[i] <= 'F'))) return false;
    }
    // Width and height are deliberately fixed to the only raster format supported by the renderer.
    if (!map["width"].is<int>() || !map["height"].is<int>() || map["width"].as<int>() != 512 ||
        map["height"].as<int>() != 512 || !copyText(map["id"], candidate.mapId, sizeof(candidate.mapId))) return false;
  }
  JsonArrayConst points = p["points"].as<JsonArrayConst>();
  if (!p["points"].isUnbound() && !points.isNull()) {
    if (points.size() > 128) return false;
    bool priorSeparator = true;
    for (JsonVariantConst point : points) {
      if (point.isNull()) {
        if (priorSeparator || candidate.pointCount == 0) return false;
        candidate.points[candidate.pointCount++] = {0, 0, true}; priorSeparator = true; continue;
      }
      if (!object(point)) return false;
      double x, y;
      if (!finiteNumber(point["x"], 0, 1000, x) || !finiteNumber(point["y"], 0, 1000, y)) return false;
      candidate.points[candidate.pointCount++] = {static_cast<uint16_t>(std::lround(x)), static_cast<uint16_t>(std::lround(y)), false};
      priorSeparator = false;
    }
    if (priorSeparator && candidate.pointCount) return false;
  }
  out = candidate; return true;
}

inline bool decodeAstronomy(JsonObjectConst root, int64_t now, Astronomy& out) {
  Astronomy candidate{};
  const char* source = root["source"] | static_cast<const char*>(nullptr);
  if ((!source || (std::strcmp(source, "astronomy") && std::strcmp(source, "open-meteo"))) ||
      !parseMeta(root, now, candidate.meta, source)) return false;
  if (!candidate.meta.available) { out = candidate; return true; }
  if (!object(root["payload"])) return false;
  JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  const char* date = p["date"] | static_cast<const char*>(nullptr);
  char today[11]{};
  if (!date || std::strlen(date) != 10 || !jstToday(now, today, sizeof(today)) || std::strcmp(date, today) ||
      !copyText(p["date"], candidate.date, sizeof(candidate.date))) return false;
  for (const char* key : {"sunrise", "sunset"}) {
    JsonVariantConst v = p[key];
    if (v.isNull()) continue;
    int64_t epoch; const char* text = v.as<const char*>();
    char* target = std::strcmp(key, "sunrise") == 0 ? candidate.sunrise : candidate.sunset;
    if (!text || !isoEpoch(text, epoch) || !copyText(v, target, 21) || std::strcmp(text, "") == 0) return false;
    if (std::strcmp(key, "sunrise") == 0) candidate.sunriseValid = true; else candidate.sunsetValid = true;
  }
  // Moon events are optional. A bad event must not invalidate the other fields.
  const auto moonEvent = [&](const char* key) -> std::optional<int64_t> {
    const auto value = p[key].as<JsonString>();
    const char* text = value.c_str();
    int64_t epoch = 0;
    char eventDate[11]{};
    if (!text || value.size() != std::strlen(text) || !isoEpoch(text, epoch) ||
        !jstToday(epoch, eventDate, sizeof(eventDate)) || std::strcmp(today, eventDate)) return std::nullopt;
    return epoch;
  };
  candidate.moonriseAt = moonEvent("moonrise");
  candidate.moonsetAt = moonEvent("moonset");
  double age;
  if (!p["moonAge"].isNull()) {
    if (!finiteNumber(p["moonAge"], 0, 29.6, age)) return false;
    candidate.moonAge = static_cast<float>(age); candidate.moonAgeValid = true;
  }
  out = candidate; return true;
}

inline bool decodeCost(JsonObjectConst root, int64_t now, Cost& out) {
  Cost candidate{};
  if (!parseMeta(root, now, candidate.meta, "sifto")) return false;
  if (!candidate.meta.available) { out = candidate; return true; }
  if (!object(root["payload"])) return false;
  const JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  const char* date = p["date"] | static_cast<const char*>(nullptr);
  const char* month = p["month"] | static_cast<const char*>(nullptr);
  char today[11]{};
  if (!date || std::strlen(date) != 10 || !jstToday(now, today, sizeof(today)) || std::strcmp(date, today) ||
      !month || std::strlen(month) != 7 || std::strncmp(date, month, 7) || date[4] != '-' || date[7] != '-' || month[4] != '-' ||
      !copyText(p["date"], candidate.date, sizeof(candidate.date)) ||
      !copyText(p["month"], candidate.month, sizeof(candidate.month))) return false;
  double amount;
  if (!finiteNumber(p["todayUsd"], 0, 1000000, amount)) return false;
  candidate.todayUsd = amount;
  if (!finiteNumber(p["monthUsd"], 0, 1000000, amount)) return false;
  candidate.monthUsd = amount;
  if (!p["todayCalls"].is<uint32_t>() || !p["monthCalls"].is<uint32_t>() ||
      p["todayCalls"].as<uint64_t>() > 1000000000ULL || p["monthCalls"].as<uint64_t>() > 1000000000ULL) return false;
  candidate.todayCalls = p["todayCalls"].as<uint32_t>();
  candidate.monthCalls = p["monthCalls"].as<uint32_t>();
  out = candidate; return true;
}

inline bool validInput(const uint8_t* bytes, size_t length) { return bytes && length > 0 && length <= 32768; }
inline bool decode(const uint8_t* bytes, size_t length, int64_t now, Indoor& value) {
  if (!validInput(bytes, length)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(6))) return false;
  return decodeIndoor(doc.as<JsonObjectConst>(), now, value);
}
inline bool decode(const uint8_t* bytes, size_t length, int64_t now, News& value) {
  if (!validInput(bytes, length)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(6))) return false;
  return decodeNews(doc.as<JsonObjectConst>(), now, value);
}
inline bool decode(const uint8_t* bytes, size_t length, int64_t now, Journey& value) {
  if (!validInput(bytes, length)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(6))) return false;
  return decodeJourney(doc.as<JsonObjectConst>(), now, value);
}
inline bool decode(const uint8_t* bytes, size_t length, int64_t now, Astronomy& value) {
  if (!validInput(bytes, length)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(6))) return false;
  return decodeAstronomy(doc.as<JsonObjectConst>(), now, value);
}
inline bool decode(const uint8_t* bytes, size_t length, int64_t now, Cost& value) {
  if (!validInput(bytes, length)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(6))) return false;
  return decodeCost(doc.as<JsonObjectConst>(), now, value);
}

inline bool decodeWeather(const uint8_t* bytes, size_t length, int64_t now, Weather& value, unsigned version) {
  if (!validInput(bytes, length)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(8))) return false;
  const auto root = doc.as<JsonObjectConst>();
  Weather candidate{};
  if (!parseMeta(root, now, candidate.meta, "open-meteo")) return false;
  if (candidate.meta.available) {
    if (!object(root["payload"]) || now - candidate.meta.fetchedAt > 10800) return false;
    std::string payload;
    serializeJson(root["payload"], payload);
    if (!miruba::parseWeather(payload.data(), payload.size(), candidate.data, version) ||
        (version==1 && candidate.data.observedAtEpoch > candidate.meta.fetchedAt) ||
        (!candidate.data.current.valid && !candidate.data.current.hasHumidity && !candidate.data.current.hasCode &&
         !candidate.data.dailyCount && !candidate.data.hourlyCount)) return false;
    if (candidate.data.observedAtEpoch > candidate.meta.fetchedAt) {
      candidate.data.observedAtEpoch = 0;
      candidate.data.observedAt[0] = 0;
    }
  }
  value = candidate;
  return true;
}

inline bool decode(const uint8_t* bytes, size_t length, int64_t now, Weather& value) {
  return decodeWeather(bytes, length, now, value, 1);
}

inline bool validAt(const Meta& meta, int64_t now) {
  return meta.available && meta.fetchedAt <= now && (meta.expiresAt >= now || (meta.stale && now - meta.fetchedAt <= 86400));
}

} // namespace pixovue::ambient
