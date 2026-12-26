#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <type_traits>

#include "AmbientData.hpp"
#include "SpaceAlertData.hpp"

namespace pixovue::scenedata {
inline constexpr size_t kEarthEvents = 24;
inline constexpr size_t kAirHours = 72;
inline constexpr size_t kSpaceSeries = 48;
inline constexpr size_t kAuroraCells = 648;
inline constexpr size_t kProtonSeries = 48;

struct Meta {
  char source[32]{};
  int64_t observedAt = 0, fetchedAt = 0, expiresAt = 0;
  bool available = false, partial = false, stale = false;
};
struct EarthEvent {
  char id[65]{}, title[97]{}, category[25]{}, url[193]{};
  float latitude = 0, longitude = 0;
  bool latitudeValid = false, longitudeValid = false;
  int64_t observedAt = 0;
};
struct Satellite {
  char assetId[65]{}, layerId[49]{}, attribution[193]{};
  int64_t observedAt = 0, fetchedAt = 0, expiresAt = 0;
  bool available = false, stale = false, japanRegion = false;
};
struct Earth {
  Meta meta{};
  EarthEvent events[kEarthEvents]{};
  uint8_t count = 0;
  uint16_t total = 0;
  struct CategoryCount { char category[25]{}; uint16_t count = 0; } categories[16]{};
  uint8_t categoryCount = 0;
  bool truncated = false;
  Satellite satellite{};
};
struct AirHour {
  int64_t time = 0;
  float aqiUs = 0, pm25 = 0, pm10 = 0;
  bool aqiValid = false, pm25Valid = false, pm10Valid = false;
  float ozone = 0, nitrogenDioxide = 0, sulphurDioxide = 0, carbonMonoxide = 0;
  bool ozoneValid = false, nitrogenDioxideValid = false, sulphurDioxideValid = false, carbonMonoxideValid = false;
};
struct AirQuality {
  Meta meta{};
  char location[97]{}, model[25]{}, category[33]{};
  int64_t validAt = 0, issuedAt = 0, modelUpdatedAt = 0, locationAt = 0;
  uint16_t resolutionKm = 0;
  float aqiUs = 0, pm25 = 0, pm10 = 0, ozone = 0, nitrogenDioxide = 0, sulphurDioxide = 0, carbonMonoxide = 0;
  bool aqiValid = false, pm25Valid = false, pm10Valid = false, ozoneValid = false;
  bool nitrogenDioxideValid = false, sulphurDioxideValid = false, carbonMonoxideValid = false;
  AirHour hourly[kAirHours]{};
  uint8_t count = 0;
};
enum class KpKind : uint8_t { Unknown, Observed, Estimated, Forecast };
struct KpPoint { int64_t time = 0; float value = 0; KpKind kind = KpKind::Unknown; bool valid = false; };
struct ProtonPoint { int64_t at = 0; float pfu = 0; bool valid = false; };
struct SpaceWeather {
  Meta meta{};
  KpPoint kp{};
  KpPoint history[kSpaceSeries]{}, forecast[kSpaceSeries]{};
  uint8_t historyCount = 0, forecastCount = 0;
  struct XrayPoint { int64_t time = 0; float flux = 0; char classification[9]{}; bool valid = false; } xrayHistory[24]{};
  uint8_t xrayHistoryCount = 0;
  ProtonPoint protonHistory[kProtonSeries]{};
  uint8_t protonHistoryCount = 0;
  float xrayFlux = 0, solarWindSpeed = 0, magneticBt = 0, magneticBz = 0;
  float protonPfu = 0;
  int64_t xrayAt = 0, solarWindAt = 0, magneticAt = 0;
  int64_t protonObservedAt = 0;
  char xrayClass[9]{};
  bool xrayValid = false, solarWindValid = false, magneticBtValid = false, magneticBzValid = false, protonValid = false;
  float auroraSouth = 0, auroraNorth = 0, auroraWest = 0, auroraEast = 0;
  int64_t auroraAt = 0;
  uint8_t auroraRows = 0, auroraColumns = 0;
  uint8_t aurora[kAuroraCells]{};
  bool auroraValid = false;
  spacealert::NictPublicSnapshot nict{};
};

inline bool text(JsonVariantConst value, char* output, size_t capacity, bool required = false);
inline bool timestamp(JsonVariantConst value, int64_t now, int64_t& output, bool required = false);
inline bool decodeMeta(JsonObjectConst root, int64_t now, Meta& output, const char* source) {
  Meta candidate{};
  const char* actualSource = root["source"] | static_cast<const char*>(nullptr);
  const char* status = root["status"] | static_cast<const char*>(nullptr);
  if (!actualSource || std::strcmp(actualSource, source) || !status ||
      (std::strcmp(status, "ok") && std::strcmp(status, "partial") && std::strcmp(status, "stale") &&
       std::strcmp(status, "unavailable")) || !text(root["source"], candidate.source, sizeof(candidate.source), true)) return false;
  if (!std::strcmp(status, "unavailable")) {
    candidate.available = false;
    if (!root["payload"].isNull()) return false;
    output = candidate;
    return true;
  }
  if (!timestamp(root["observedAt"], now, candidate.observedAt) ||
      !timestamp(root["fetchedAt"], now, candidate.fetchedAt, true) ||
      !timestamp(root["expiresAt"], now + 86400, candidate.expiresAt, true) ||
      candidate.expiresAt < candidate.fetchedAt || candidate.expiresAt - candidate.fetchedAt > 86400 ||
      (candidate.observedAt && candidate.observedAt > candidate.fetchedAt)) return false;
  candidate.stale = !std::strcmp(status, "stale");
  candidate.partial = !std::strcmp(status, "partial");
  candidate.available = true;
  if ((!candidate.stale && candidate.expiresAt < now) || (candidate.stale && now - candidate.fetchedAt > 86400)) return false;
  output = candidate;
  return true;
}
inline bool text(JsonVariantConst value, char* output, size_t capacity, bool required) {
  if (value.isNull()) return !required;
  if (!value.is<const char*>()) return false;
  return ambient::copyText(value, output, capacity, required);
}
inline bool timestamp(JsonVariantConst value, int64_t now, int64_t& output, bool required) {
  if (value.isNull()) return !required;
  if (!value.is<const char*>()) return false;
  const char* raw = value.as<const char*>();
  return ambient::isoEpoch(raw, output) && output <= now + 86400;
}
inline bool number(JsonVariantConst value, double minimum, double maximum, float& output, bool& valid) {
  if (value.isNull()) { valid = false; output = 0; return true; }
  double parsed = 0;
  if (!ambient::finiteNumber(value, minimum, maximum, parsed)) return false;
  valid = true;
  output = static_cast<float>(parsed);
  return true;
}
inline bool epochSeconds(JsonVariantConst value, int64_t now, int64_t& output) {
  if (!value.is<uint32_t>() && !value.is<uint64_t>()) return false;
  const uint64_t parsed=value.as<uint64_t>();
  if(!parsed||parsed>static_cast<uint64_t>(now+60))return false;
  output=static_cast<int64_t>(parsed);
  return true;
}
inline bool status(JsonObjectConst payload) {
  const char* value = payload["status"] | static_cast<const char*>(nullptr);
  return value && (!std::strcmp(value, "ok") || !std::strcmp(value, "partial"));
}

inline bool decodeEarth(JsonObjectConst root, int64_t now, Earth& output) {
  Earth candidate{};
  if (!decodeMeta(root, now, candidate.meta, "nasa-eonet")) return false;
  if (!candidate.meta.available) { output = candidate; return true; }
  JsonObjectConst payload = root["payload"].as<JsonObjectConst>();
  if (payload.isNull() || !status(payload)) return false;
  JsonArrayConst events = payload["events"].as<JsonArrayConst>();
  if (events.isNull() || events.size() > kEarthEvents || !payload["total"].is<uint16_t>() ||
      !payload["truncated"].is<bool>()) return false;
  const unsigned total = payload["total"].as<unsigned>();
  if (total < events.size()) return false;
  candidate.count = static_cast<uint8_t>(events.size());
  if (total > 10000) return false;
  candidate.total = static_cast<uint16_t>(total);
  candidate.truncated = payload["truncated"].as<bool>();
  size_t eventIndex = 0;
  for (JsonVariantConst item : events) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& event = candidate.events[eventIndex++];
    if (!text(item["id"], event.id, sizeof(event.id), true) ||
        !text(item["title"], event.title, sizeof(event.title), true) ||
        !text(item["category"], event.category, sizeof(event.category), true) ||
        !text(item["url"], event.url, sizeof(event.url)) ||
        !timestamp(item["observed_at"], now, event.observedAt)) return false;
    if (!item["latitude"].isNull() && !number(item["latitude"], -90, 90, event.latitude, event.latitudeValid)) return false;
    if (!item["longitude"].isNull() && !number(item["longitude"], -180, 180, event.longitude, event.longitudeValid)) return false;
    if (event.latitudeValid != event.longitudeValid) return false;
  }
  JsonArrayConst categories = payload["category_counts"].as<JsonArrayConst>();
  if (!categories.isNull()) {
    if (categories.size() > 16) return false;
    uint8_t index = 0;
    for (JsonVariantConst item : categories) {
      if (!item.is<JsonObjectConst>() || !text(item["category"], candidate.categories[index].category,
              sizeof(candidate.categories[index].category), true) || !item["count"].is<uint16_t>() ||
          item["count"].as<unsigned>() > 10000) return false;
      candidate.categories[index].count = item["count"].as<uint16_t>();
      ++index;
    }
    candidate.categoryCount = index;
  }
  JsonObjectConst satellite = payload["satellite"].as<JsonObjectConst>();
  if (!satellite.isNull()) {
    const char* satelliteStatus = satellite["status"] | static_cast<const char*>(nullptr);
    if (!satelliteStatus || (std::strcmp(satelliteStatus, "fresh") && std::strcmp(satelliteStatus, "ok") &&
        std::strcmp(satelliteStatus, "partial") && std::strcmp(satelliteStatus, "disabled") &&
        std::strcmp(satelliteStatus, "stale") && std::strcmp(satelliteStatus, "unavailable"))) return false;
    candidate.satellite.stale = !std::strcmp(satelliteStatus, "stale");
    candidate.satellite.available = std::strcmp(satelliteStatus, "unavailable") && std::strcmp(satelliteStatus, "disabled");
    if (candidate.satellite.available) {
      if (!timestamp(satellite["observed_at"], now, candidate.satellite.observedAt) ||
          !timestamp(satellite["fetched_at"], now, candidate.satellite.fetchedAt, true) ||
          !timestamp(satellite["expires_at"], now + 86400, candidate.satellite.expiresAt, true) ||
          candidate.satellite.expiresAt < candidate.satellite.fetchedAt ||
          !text(satellite["asset_id"], candidate.satellite.assetId, sizeof(candidate.satellite.assetId), true) ||
          !text(satellite["layer_id"], candidate.satellite.layerId, sizeof(candidate.satellite.layerId), true) ||
          !text(satellite["attribution"], candidate.satellite.attribution, sizeof(candidate.satellite.attribution), true)) return false;
      candidate.satellite.japanRegion = satellite["region_id"] == "japan";
    }
  }
  output = candidate;
  return true;
}

inline bool decodeAirQuality(JsonObjectConst root, int64_t now, AirQuality& output) {
  AirQuality candidate{};
  if (!decodeMeta(root, now, candidate.meta, "open-meteo-air-quality")) return false;
  if (!candidate.meta.available) { output = candidate; return true; }
  JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  if (p.isNull() || !status(p) || !text(p["location"]["label"], candidate.location, sizeof(candidate.location)) ||
      !text(p["model"], candidate.model, sizeof(candidate.model), true) ||
      !text(p["aqi_category"], candidate.category, sizeof(candidate.category)) ||
      !timestamp(p["valid_at"], now + 72 * 3600, candidate.validAt) || !timestamp(p["issued_at"], now, candidate.issuedAt) ||
      !timestamp(p["model_updated_at"], now, candidate.modelUpdatedAt) ||
      (!p["resolution_km"].isNull() && (!p["resolution_km"].is<uint16_t>() || p["resolution_km"].as<uint16_t>() > 500))) return false;
  if (const char* at = p["location"]["observed_at"] | static_cast<const char*>(nullptr)) {
    int64_t locationAt = 0;
    if (ambient::isoEpoch(at, locationAt) && locationAt > 0 && locationAt <= now) candidate.locationAt = locationAt;
  }
  candidate.resolutionKm = p["resolution_km"] | uint16_t(0);
  const JsonVariantConst pollutants = p["pollutants"];
  if (!pollutants.is<JsonObjectConst>()) return false;
  if (!number(p["aqi_us"], 0, 500, candidate.aqiUs, candidate.aqiValid) ||
      !number(pollutants["pm2_5"], 0, 10000, candidate.pm25, candidate.pm25Valid) ||
      !number(pollutants["pm10"], 0, 10000, candidate.pm10, candidate.pm10Valid) ||
      !number(pollutants["ozone"], 0, 10000, candidate.ozone, candidate.ozoneValid) ||
      !number(pollutants["nitrogen_dioxide"], 0, 10000, candidate.nitrogenDioxide, candidate.nitrogenDioxideValid) ||
      !number(pollutants["sulphur_dioxide"], 0, 10000, candidate.sulphurDioxide, candidate.sulphurDioxideValid) ||
      !number(pollutants["carbon_monoxide"], 0, 100000, candidate.carbonMonoxide, candidate.carbonMonoxideValid)) return false;
  JsonArrayConst hourly = p["hourly"].as<JsonArrayConst>();
  if (hourly.isNull() || hourly.size() > kAirHours) return false;
  int64_t previous = 0;
  for (JsonVariantConst item : hourly) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& hour = candidate.hourly[candidate.count];
    if (!timestamp(item["time"], now + 72 * 3600, hour.time, true) ||
        hour.time <= previous || hour.time % 3600 != 0 ||
        !number(item["aqi_us"], 0, 500, hour.aqiUs, hour.aqiValid) ||
        !number(item["pm2_5"], 0, 10000, hour.pm25, hour.pm25Valid) ||
        !number(item["pm10"], 0, 10000, hour.pm10, hour.pm10Valid) ||
        !number(item["ozone"], 0, 10000, hour.ozone, hour.ozoneValid) ||
        !number(item["nitrogen_dioxide"], 0, 10000, hour.nitrogenDioxide, hour.nitrogenDioxideValid) ||
        !number(item["sulphur_dioxide"], 0, 10000, hour.sulphurDioxide, hour.sulphurDioxideValid) ||
        !number(item["carbon_monoxide"], 0, 100000, hour.carbonMonoxide, hour.carbonMonoxideValid)) return false;
    previous = hour.time;
    ++candidate.count;
  }
  bool validForecast = false;
  for (size_t i = 0; i < candidate.count; ++i) {
    const auto& hour=candidate.hourly[i];
    validForecast |= hour.aqiValid || hour.pm25Valid || hour.pm10Valid || hour.ozoneValid ||
      hour.nitrogenDioxideValid || hour.sulphurDioxideValid || hour.carbonMonoxideValid;
  }
  if (!candidate.aqiValid && !candidate.pm25Valid && !candidate.pm10Valid && !candidate.ozoneValid &&
      !candidate.nitrogenDioxideValid && !candidate.sulphurDioxideValid && !candidate.carbonMonoxideValid && !validForecast) return false;
  output = candidate;
  return true;
}

inline KpKind parseKind(JsonVariantConst value) {
  const char* kind = value | static_cast<const char*>(nullptr);
  if (!kind) return KpKind::Unknown;
  if (!std::strcmp(kind, "observed")) return KpKind::Observed;
  if (!std::strcmp(kind, "estimated")) return KpKind::Estimated;
  if (!std::strcmp(kind, "forecast")) return KpKind::Forecast;
  return KpKind::Unknown;
}
inline bool parseKpPoint(JsonObjectConst item, int64_t now, KpPoint& point) {
  JsonVariantConst time = item["time"].isNull() ? item["observed_at"] : item["time"];
  if (!timestamp(time, now + 72 * 3600, point.time)) return false;
  point.kind = parseKind(item["kind"]);
  if (!number(item["value"], 0, 9, point.value, point.valid)) return false;
  return !point.valid || point.kind != KpKind::Unknown;
}
inline bool parseSeries(JsonVariantConst value, int64_t now, KpPoint* output, uint8_t& count) {
  JsonArrayConst points = value.as<JsonArrayConst>();
  if (points.isNull() || points.size() > kSpaceSeries) return false;
  for (JsonVariantConst item : points) {
    if (!item.is<JsonObjectConst>() || !parseKpPoint(item.as<JsonObjectConst>(), now, output[count])) return false;
    ++count;
  }
  return true;
}
inline bool decodeSpaceWeather(JsonObjectConst root, int64_t now, SpaceWeather& output) {
  // decodeScene gives each request a private PSRAM-backed output object. Decode in
  // place so the large aurora and NICT arrays never consume the network task stack.
  static_assert(std::is_trivially_destructible_v<SpaceWeather>);
  new (&output) SpaceWeather{};
  SpaceWeather& candidate=output;
  if (!decodeMeta(root, now, candidate.meta, "noaa-swpc")) return false;
  if (!candidate.meta.available) {
    spacealert::applyNictDailyReport(root["nictReport"],now,candidate.nict);
    return true;
  }
  JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  if (p.isNull() || !status(p)) return false;
  JsonObjectConst kp = p["kp"].as<JsonObjectConst>();
  if (kp.isNull() || !parseKpPoint(kp, now, candidate.kp) ||
      !parseSeries(kp["history"], now, candidate.history, candidate.historyCount) ||
      !parseSeries(kp["forecast"], now, candidate.forecast, candidate.forecastCount)) return false;
  JsonObjectConst xray = p["xray"].as<JsonObjectConst>();
  JsonObjectConst wind = p["solar_wind"].as<JsonObjectConst>();
  JsonObjectConst magnetic = p["magnetic_field"].as<JsonObjectConst>();
  JsonObjectConst aurora = p["aurora"].as<JsonObjectConst>();
  if (!text(xray["class"], candidate.xrayClass, sizeof(candidate.xrayClass)) ||
      !timestamp(xray["observed_at"], now, candidate.xrayAt) ||
      !number(xray["flux_w_m2"], 0, 1, candidate.xrayFlux, candidate.xrayValid) ||
      !timestamp(wind["observed_at"], now, candidate.solarWindAt) ||
      !number(wind["speed_km_s"], 0, 5000, candidate.solarWindSpeed, candidate.solarWindValid) ||
      !timestamp(magnetic["observed_at"], now, candidate.magneticAt) ||
      !number(magnetic["bt_nt"], 0, 2000, candidate.magneticBt, candidate.magneticBtValid) ||
      !number(magnetic["bz_nt"], -2000, 2000, candidate.magneticBz, candidate.magneticBzValid)) return false;
  JsonObjectConst proton=p["proton"].as<JsonObjectConst>();
  if(!proton.isNull()) {
    const bool validProton=[&](){
      int64_t observedAt=0;float pfu=0;bool valueValid=false;
      if(!epochSeconds(proton["observedAt"],now,observedAt)||
         !number(proton["pfu"],0,1.0e9,pfu,valueValid)||!valueValid)return false;
      JsonArrayConst history=proton["history"].as<JsonArrayConst>();
      if(history.isNull()||history.size()>kProtonSeries)return false;
      ProtonPoint parsed[kProtonSeries]{};uint8_t count=0;int64_t previous=0;
      for(JsonVariantConst item:history){
        if(!item.is<JsonObjectConst>())return false;
        ProtonPoint point{};bool valid=false;
        if(!epochSeconds(item["at"],now,point.at)||(previous&&point.at<=previous)||point.at>observedAt||
           !number(item["pfu"],0,1.0e9,point.pfu,valid)||!valid)return false;
        previous=point.at;
        if(point.at<now-24*3600)continue;
        point.valid=true;parsed[count++]=point;
      }
      candidate.protonObservedAt=observedAt;candidate.protonPfu=pfu;candidate.protonValid=true;
      candidate.protonHistoryCount=count;
      for(size_t i=0;i<count;++i)candidate.protonHistory[i]=parsed[i];
      return true;
    }();
    (void)validProton;  // The NOAA proton feed is optional; a bad/stale block does not poison other observations.
  }
  if(!p["nict"].isNull())spacealert::decodeNictPublicData(p["nict"],now,false,candidate.nict);
  spacealert::applyNictDailyReport(root["nictReport"],now,candidate.nict);
  JsonArrayConst xrayHistory = xray["history"].as<JsonArrayConst>();
  if (!xrayHistory.isNull()) {
    if (xrayHistory.size() > 24) return false;
    for (JsonVariantConst item : xrayHistory) {
      if (!item.is<JsonObjectConst>()) return false;
      auto& point = candidate.xrayHistory[candidate.xrayHistoryCount];
      if (!timestamp(item["time"], now + 72 * 3600, point.time, true) ||
          !number(item["flux_w_m2"], 0, 1, point.flux, point.valid) ||
          !text(item["class"], point.classification, sizeof(point.classification))) return false;
      ++candidate.xrayHistoryCount;
    }
  }
  if (!aurora.isNull() && std::strcmp(aurora["status"] | "unavailable", "unavailable")) {
    JsonObjectConst grid = aurora["grid"].as<JsonObjectConst>();
    if (grid.isNull()) return true;
    JsonArrayConst values = grid["values"].as<JsonArrayConst>();
    const unsigned rows = grid["rows"] | 0;
    const unsigned columns = grid["columns"] | 0;
    double edge = 0;
    if (rows < 1 || rows > 18 || columns < 1 || columns > 36 || rows * columns != values.size() ||
        values.size() > kAuroraCells || !ambient::finiteNumber(grid["south"], -90, 90, edge)) return false;
    candidate.auroraSouth = static_cast<float>(edge);
    if (!ambient::finiteNumber(grid["north"], -90, 90, edge)) return false;
    candidate.auroraNorth = static_cast<float>(edge);
    if (!ambient::finiteNumber(grid["west"], -180, 180, edge)) return false;
    candidate.auroraWest = static_cast<float>(edge);
    if (!ambient::finiteNumber(grid["east"], -180, 180, edge) ||
        !timestamp(aurora["model_at"], now, candidate.auroraAt)) return false;
    candidate.auroraEast = static_cast<float>(edge);
    candidate.auroraRows = static_cast<uint8_t>(rows);
    candidate.auroraColumns = static_cast<uint8_t>(columns);
    const char* rowOrder = grid["row_order"] | "";
    if (std::strcmp(rowOrder, "south_to_north") && std::strcmp(rowOrder, "north_to_south")) return false;
    size_t sourceIndex = 0;
    for (JsonVariantConst value : values) {
      float parsed = 0; bool isValid = false;
      if (!number(value, 0, 100, parsed, isValid)) return false;
      const size_t sourceRow = sourceIndex / columns;
      const size_t column = sourceIndex % columns;
      const size_t targetRow = !std::strcmp(rowOrder, "south_to_north") ? rows - 1 - sourceRow : sourceRow;
      candidate.aurora[targetRow * columns + column] = isValid ? static_cast<uint8_t>(std::lround(parsed)) : 255;
      ++sourceIndex;
    }
    candidate.auroraValid = true;
  }
  return true;
}

template <typename T>
bool decode(const uint8_t* bytes, size_t length, int64_t now, T& output) {
  if (!bytes || !length || length > 32768) return false;
  JsonDocument document;
  if (deserializeJson(document, bytes, length, DeserializationOption::NestingLimit(8))) return false;
  const JsonObjectConst root = document.as<JsonObjectConst>();
  if (root.isNull()) return false;
  if constexpr (std::is_same_v<T, Earth>) return decodeEarth(root, now, output);
  if constexpr (std::is_same_v<T, AirQuality>) return decodeAirQuality(root, now, output);
  if constexpr (std::is_same_v<T, SpaceWeather>) return decodeSpaceWeather(root, now, output);
  return false;
}
}  // namespace pixovue::scenedata
