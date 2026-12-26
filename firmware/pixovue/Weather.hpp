#pragma once

#include "Favorites.hpp"

namespace miruba {

struct WeatherCurrent {
  int16_t temperatureC = 0;
  int16_t weatherCode = 0;
  uint8_t humidityPct = 0;
  bool valid = false;
  int16_t windMpsX10 = 0;
  int16_t windDirectionDeg = 0;
  int16_t gustMpsX10 = 0;
  int16_t feelsLikeC = 0;
  int16_t pressureHpa = 0;
  int16_t precipitationMmX10 = 0;
  bool hasWind = false;
  bool hasWindDirection = false;
  bool hasGust = false;
  bool hasFeelsLike = false;
  bool hasPressure = false;
  bool hasPrecipitation = false;
  bool hasHumidity = false, hasCode = false;
};

struct WeatherHour {
  int64_t at = 0;
  bool hasTemperature = false, hasPrecipitation = false, hasCode = false;
  bool daylightKnown = false, daylight = false;
  char time[25]{};
  int16_t temperatureC = 0;
  uint8_t precipitationPct = 0;
  int16_t weatherCode = 0;
  uint8_t humidityPct = 0;
  int16_t windMpsX10 = 0;
  bool hasMetrics = false;
  bool hasHumidity = false;
  bool hasWind = false;
};

struct WeatherDay {
  char date[11]{};
  int16_t minC = 0;
  int16_t maxC = 0;
  int16_t weatherCode = 0;
  uint8_t precipitationPct = 0;
  int16_t maxWindMpsX10 = 0;
  bool hasMaxWind = false;
  bool hasMin = false, hasMax = false, hasPrecipitation = false, hasCode = false;
};

struct WeatherJma {
  char area[64]{};
  char issuedAt[21]{};
  int64_t issuedAtEpoch = 0;
  char forecast[160]{};
  bool valid = false;
};

struct WeatherData {
  enum class Status : uint8_t { Ok, Partial, Unavailable } status = Status::Unavailable;
  char location[64]{};
  char siteId[17]{};
  char observedAt[21]{};
  int64_t observedAtEpoch = 0;
  WeatherCurrent current{};
  WeatherHour hourly[12]{};
  WeatherDay daily[7]{};
  uint8_t version = 1;
  bool hasDetailedMetrics = false;
  WeatherJma jma{};
  uint8_t hourlyCount = 0;
  uint8_t dailyCount = 0;
  bool hasLocation = false;
};

inline bool parseWeather(const char* json, size_t size, WeatherData& result, unsigned expectedVersion = 1) {
  using namespace tab5::detail;
  Json root;
  Parser parser(json, size);
  if (!parser.parse(root) ||
      !(exactKeys(root, {"version", "status", "location", "current", "hourly", "daily", "jma"}) ||
        exactKeys(root, {"version", "status", "location", "current", "hourly", "daily", "jma", "metrics"})))
    return false;

  int64_t numberValue = 0;
  if (expectedVersion < 1 || expectedVersion > 2 ||
      !number(root.get("version"), numberValue) || numberValue != expectedVersion) return false;
  const bool extended = expectedVersion == 2;
  const size_t maxHours = extended ? 12 : 8, maxDays = extended ? 7 : 5;
  auto field = [extended](const Json* item, int lo, int hi, auto& output, bool& available) {
    if (!item) return false;
    if (extended && item->type == Json::Null) { available = false; return true; }
    int64_t v = 0;
    if (!number(item, v) || v < lo || v > hi) return false;
    output = v;
    available = true;
    return true;
  };
  static const char* const statuses[] = {"ok", "partial", "unavailable"};
  WeatherData parsed;
  parsed.version = expectedVersion;
  if (!parseEnum(root.get("status"), statuses, parsed.status)) return false;

  const Json* location = root.get("location");
  if (!location) return false;
  if (location->type == Json::Object) {
    const char* observed = nullptr;
    int64_t epoch = 0;
    if (!exactKeys(*location, {"label", "observed_at"}) &&
        !(extended && exactKeys(*location, {"label", "observed_at", "site_id"}))) return false;
    if (const auto* site = location->get("site_id")) {
      const char* id = nullptr;
      if (!text(site,id) || std::strlen(id)!=16 || std::strspn(id,"0123456789abcdef")!=16) return false;
      std::memcpy(parsed.siteId,id,17);
    }
    const bool timed = text(location->get("observed_at"), observed) &&
        std::strlen(observed)<sizeof(parsed.observedAt) && timestamp(observed,epoch);
    if (!extended && !timed) return false;
    const Json* label = location->get("label");
    if (label && label->type == Json::String)
      copyUtf8(parsed.location, sizeof(parsed.location), label->string.c_str());
    else if (!label || label->type != Json::Null) return false;
    if (timed) {
      std::strncpy(parsed.observedAt, observed, sizeof(parsed.observedAt) - 1);
      parsed.observedAtEpoch = epoch;
    }
    parsed.hasLocation = true;
  } else if (location->type != Json::Null) return false;

  const Json* current = root.get("current");
  if (!current) return false;
  if (current->type == Json::Object) {
    auto& c = parsed.current;
    if (!exactKeys(*current, {"temperature_c", "weather_code", "humidity_pct"}) ||
        !field(current->get("temperature_c"), -100, 100, c.temperatureC, c.valid) ||
        !field(current->get("weather_code"), 0, 99, c.weatherCode, c.hasCode) ||
        !field(current->get("humidity_pct"), 0, 100, c.humidityPct, c.hasHumidity)) return false;
  } else if (current->type != Json::Null) return false;

  const Json* hourly = root.get("hourly");
  if (!hourly || hourly->type != Json::Array || hourly->array.size() > maxHours) return false;
  for (const Json& item : hourly->array) {
    const char* time;
    const bool shape = extended
        ? exactKeys(item, {"time", "temperature_c", "precipitation_pct", "weather_code", "is_day"})
        : exactKeys(item, {"time", "temperature_c", "precipitation_pct", "weather_code"});
    auto& output = parsed.hourly[parsed.hourlyCount];
    if (!shape ||
        !text(item.get("time"), time) || std::strlen(time) != 16 || time[4] != '-' || time[7] != '-' ||
        time[10] != 'T' || time[13] != ':' ||
        !field(item.get("temperature_c"), -100, 100, output.temperatureC, output.hasTemperature) ||
        !field(item.get("precipitation_pct"), 0, 100, output.precipitationPct, output.hasPrecipitation) ||
        !field(item.get("weather_code"), 0, 99, output.weatherCode, output.hasCode)) return false;
    char localDateText[11];
    std::memcpy(localDateText, time, 10);
    localDateText[10] = 0;
    int32_t localDate;
    if (!date(localDateText, localDate)) return false;
    (void)localDate;
    for (int i : {11, 12, 14, 15})
      if (time[i] < '0' || time[i] > '9') return false;
    const int hour = (time[11] - '0') * 10 + time[12] - '0';
    const int minute = (time[14] - '0') * 10 + time[15] - '0';
    if (hour > 23 || minute > 59 || (extended && minute != 0)) return false;
    char local[21];
    std::memcpy(local, time, 16);
    std::memcpy(local+16, ":00Z", 5);
    if (!timestamp(local, output.at)) return false;
    output.at -= 9 * 3600;
    if (extended) {
      const Json* day = item.get("is_day");
      if (!day || (day->type != Json::Null && day->type != Json::Bool)) return false;
      output.daylightKnown = day->type == Json::Bool;
      output.daylight = day->boolean;
      if (parsed.hourlyCount && parsed.hourly[parsed.hourlyCount-1].at >= output.at) return false;
    }
    std::memcpy(output.time, time, 17);
    ++parsed.hourlyCount;
  }

  const Json* daily = root.get("daily");
  if (!daily || daily->type != Json::Array || daily->array.size() > maxDays) return false;
  for (const Json& item : daily->array) {
    const char* dateText;
    int32_t dateValue;
    auto& output = parsed.daily[parsed.dailyCount];
    if (!exactKeys(item, {"date", "min_c", "max_c", "weather_code", "precipitation_pct"}) ||
        !text(item.get("date"), dateText) || !date(dateText, dateValue) ||
        !field(item.get("min_c"), -100, 100, output.minC, output.hasMin) ||
        !field(item.get("max_c"), -100, 100, output.maxC, output.hasMax) ||
        (output.hasMin && output.hasMax && output.minC > output.maxC) ||
        !field(item.get("weather_code"), 0, 99, output.weatherCode, output.hasCode) ||
        !field(item.get("precipitation_pct"), 0, 100, output.precipitationPct, output.hasPrecipitation) ||
        (extended && parsed.dailyCount && std::strcmp(parsed.daily[parsed.dailyCount-1].date, dateText) >= 0))
      return false;
    std::memcpy(output.date, dateText, sizeof(output.date));
    ++parsed.dailyCount;
  }

  const Json* jma = root.get("jma");
  if (!jma) return false;
  if (jma->type == Json::Object) {
    const char *area, *issued, *forecast;
    int64_t epoch;
    if (!exactKeys(*jma, {"area", "issued_at", "forecast"}) ||
        !text(jma->get("area"), area) || !*area ||
        !text(jma->get("issued_at"), issued) || std::strlen(issued) != 20 ||
        !timestamp(issued, epoch) || !text(jma->get("forecast"), forecast) || !*forecast) return false;
    copyUtf8(parsed.jma.area, sizeof(parsed.jma.area), area);
    std::strncpy(parsed.jma.issuedAt, issued, sizeof(parsed.jma.issuedAt) - 1);
    parsed.jma.issuedAtEpoch = epoch;
    copyUtf8(parsed.jma.forecast, sizeof(parsed.jma.forecast), forecast);
    parsed.jma.valid = true;
  } else if (jma->type != Json::Null) return false;

  if (parsed.status == WeatherData::Status::Ok &&
      (!parsed.hasLocation || (!extended && !parsed.current.valid) || !parsed.dailyCount)) return false;
  if (parsed.status == WeatherData::Status::Unavailable &&
      (parsed.current.valid || parsed.hourlyCount || parsed.dailyCount)) return false;
  const Json* metrics = root.get("metrics");
  if (metrics) {
    if (!exactKeys(*metrics, {"current", "hourly", "daily"})) return false;
    const Json* metricCurrent = metrics->get("current");
    if (!metricCurrent) return false;
    if (metricCurrent->type == Json::Object) {
      if (!exactKeys(*metricCurrent, {"wind_mps_x10", "wind_direction_deg", "gust_mps_x10",
                                     "feels_like_c", "pressure_hpa", "precipitation_mm_x10"})) return false;
      const auto metricNumber = [](const Json* value, int64_t minimum, int64_t maximum,
                                   int16_t& output, bool& available) {
        if (!value) return false;
        if (value->type == Json::Null) { available = false; return true; }
        int64_t parsedValue = 0;
        if (!number(value, parsedValue) || parsedValue < minimum || parsedValue > maximum) return false;
        output = static_cast<int16_t>(parsedValue);
        available = true;
        return true;
      };
      if (!metricNumber(metricCurrent->get("wind_mps_x10"), 0, 2000, parsed.current.windMpsX10, parsed.current.hasWind) ||
          !metricNumber(metricCurrent->get("wind_direction_deg"), 0, 360, parsed.current.windDirectionDeg, parsed.current.hasWindDirection) ||
          !metricNumber(metricCurrent->get("gust_mps_x10"), 0, 3000, parsed.current.gustMpsX10, parsed.current.hasGust) ||
          !metricNumber(metricCurrent->get("feels_like_c"), -100, 100, parsed.current.feelsLikeC, parsed.current.hasFeelsLike) ||
          !metricNumber(metricCurrent->get("pressure_hpa"), 0, 2000, parsed.current.pressureHpa, parsed.current.hasPressure) ||
          !metricNumber(metricCurrent->get("precipitation_mm_x10"), 0, 10000, parsed.current.precipitationMmX10, parsed.current.hasPrecipitation)) return false;
    } else if (metricCurrent->type != Json::Null) return false;
    const Json* metricHourly = metrics->get("hourly");
    const Json* metricDaily = metrics->get("daily");
    if (!metricHourly || metricHourly->type != Json::Array || metricHourly->array.size() > maxHours ||
        !metricDaily || metricDaily->type != Json::Array || metricDaily->array.size() > maxDays) return false;
    const char* previous = nullptr;
    for (const Json& item : metricHourly->array) {
      const char* timeText;
      int64_t humidity = 0, wind = 0;
      if (!exactKeys(item, {"time", "humidity_pct", "wind_mps_x10"}) ||
          !text(item.get("time"), timeText) || std::strlen(timeText) != 16) return false;
      if (extended && previous && std::strcmp(previous,timeText) >= 0) return false;
      previous = timeText;
      const Json* humidityValue = item.get("humidity_pct");
      const Json* windValue = item.get("wind_mps_x10");
      if (!humidityValue || !windValue ||
          (humidityValue->type != Json::Null && (!number(humidityValue, humidity) || humidity < 0 || humidity > 100)) ||
          (windValue->type != Json::Null && (!number(windValue, wind) || wind < 0 || wind > 2000))) return false;
      bool matched = false;
      for (uint8_t i = 0; i < parsed.hourlyCount; ++i) {
        auto& hour = parsed.hourly[i];
        if (std::strcmp(hour.time, timeText) == 0) {
          hour.humidityPct = static_cast<uint8_t>(humidity);
          hour.windMpsX10 = static_cast<int16_t>(wind);
          hour.hasHumidity = humidityValue->type != Json::Null;
          hour.hasWind = windValue->type != Json::Null;
          hour.hasMetrics = hour.hasHumidity || hour.hasWind;
          matched = extended || hour.hasMetrics;
          break;
        }
      }
      if (!matched) return false;
    }
    previous = nullptr;
    for (const Json& item : metricDaily->array) {
      const char* dateText;
      int64_t wind = 0;
      if (!exactKeys(item, {"date", "max_wind_mps_x10"}) ||
          !text(item.get("date"), dateText) || std::strlen(dateText) != 10) return false;
      if (extended && previous && std::strcmp(previous,dateText) >= 0) return false;
      previous = dateText;
      const Json* windValue = item.get("max_wind_mps_x10");
      if (!windValue || (windValue->type != Json::Null &&
                         (!number(windValue, wind) || wind < 0 || wind > 2000))) return false;
      bool matched = false;
      for (uint8_t i = 0; i < parsed.dailyCount; ++i) {
        auto& day = parsed.daily[i];
        if (std::strcmp(day.date, dateText) == 0) {
          day.maxWindMpsX10 = static_cast<int16_t>(wind);
          day.hasMaxWind = windValue->type != Json::Null;
          matched = true;
          break;
        }
      }
      if (!matched) return false;
    }
    parsed.hasDetailedMetrics = true;
  }
  result = parsed;
  return true;
}

}  // namespace miruba
