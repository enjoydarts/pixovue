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
};

struct WeatherHour {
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
  char observedAt[21]{};
  int64_t observedAtEpoch = 0;
  WeatherCurrent current{};
  WeatherHour hourly[8]{};
  WeatherDay daily[5]{};
  bool hasDetailedMetrics = false;
  WeatherJma jma{};
  uint8_t hourlyCount = 0;
  uint8_t dailyCount = 0;
  bool hasLocation = false;
};

inline bool parseWeather(const char* json, size_t size, WeatherData& result) {
  using namespace tab5::detail;
  Json root;
  Parser parser(json, size);
  if (!parser.parse(root) ||
      !(exactKeys(root, {"version", "status", "location", "current", "hourly", "daily", "jma"}) ||
        exactKeys(root, {"version", "status", "location", "current", "hourly", "daily", "jma", "metrics"})))
    return false;

  int64_t numberValue = 0;
  if (!number(root.get("version"), numberValue) || numberValue != 1) return false;
  static const char* const statuses[] = {"ok", "partial", "unavailable"};
  WeatherData parsed;
  if (!parseEnum(root.get("status"), statuses, parsed.status)) return false;

  const Json* location = root.get("location");
  if (!location) return false;
  if (location->type == Json::Object) {
    const char* observed;
    int64_t epoch;
    if (!exactKeys(*location, {"label", "observed_at"}) ||
        !text(location->get("observed_at"), observed) || std::strlen(observed) >= sizeof(parsed.observedAt) ||
        !timestamp(observed, epoch)) return false;
    const Json* label = location->get("label");
    if (label && label->type == Json::String)
      copyUtf8(parsed.location, sizeof(parsed.location), label->string.c_str());
    else if (!label || label->type != Json::Null) return false;
    std::strncpy(parsed.observedAt, observed, sizeof(parsed.observedAt) - 1);
    parsed.observedAtEpoch = epoch;
    parsed.hasLocation = true;
  } else if (location->type != Json::Null) return false;

  const Json* current = root.get("current");
  if (!current) return false;
  if (current->type == Json::Object) {
    int64_t temp, code, humidity;
    if (!exactKeys(*current, {"temperature_c", "weather_code", "humidity_pct"}) ||
        !number(current->get("temperature_c"), temp) || temp < -100 || temp > 100 ||
        !number(current->get("weather_code"), code) || code < 0 || code > 99 ||
        !number(current->get("humidity_pct"), humidity) || humidity < 0 || humidity > 100)
      return false;
    parsed.current = {static_cast<int16_t>(temp), static_cast<int16_t>(code),
                      static_cast<uint8_t>(humidity), true};
  } else if (current->type != Json::Null) return false;

  const Json* hourly = root.get("hourly");
  if (!hourly || hourly->type != Json::Array || hourly->array.size() > 8) return false;
  for (const Json& item : hourly->array) {
    const char* time;
    int64_t temp, precipitation, code;
    if (!exactKeys(item, {"time", "temperature_c", "precipitation_pct", "weather_code"}) ||
        !text(item.get("time"), time) || std::strlen(time) != 16 || time[4] != '-' || time[7] != '-' ||
        time[10] != 'T' || time[13] != ':' ||
        !number(item.get("temperature_c"), temp) || temp < -100 || temp > 100 ||
        !number(item.get("precipitation_pct"), precipitation) || precipitation < 0 || precipitation > 100 ||
        !number(item.get("weather_code"), code) || code < 0 || code > 99) return false;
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
    if (hour > 23 || minute > 59) return false;
    auto& output = parsed.hourly[parsed.hourlyCount++];
    std::strncpy(output.time, time, sizeof(output.time) - 1);
    output.temperatureC = static_cast<int16_t>(temp);
    output.precipitationPct = static_cast<uint8_t>(precipitation);
    output.weatherCode = static_cast<int16_t>(code);
  }

  const Json* daily = root.get("daily");
  if (!daily || daily->type != Json::Array || daily->array.size() > 5) return false;
  for (const Json& item : daily->array) {
    const char* dateText;
    int32_t dateValue;
    int64_t min, max, code, precipitation;
    if (!exactKeys(item, {"date", "min_c", "max_c", "weather_code", "precipitation_pct"}) ||
        !text(item.get("date"), dateText) || !date(dateText, dateValue) ||
        !number(item.get("min_c"), min) || min < -100 || min > 100 ||
        !number(item.get("max_c"), max) || max < -100 || max > 100 || min > max ||
        !number(item.get("weather_code"), code) || code < 0 || code > 99 ||
        !number(item.get("precipitation_pct"), precipitation) || precipitation < 0 || precipitation > 100)
      return false;
    auto& output = parsed.daily[parsed.dailyCount++];
    std::strncpy(output.date, dateText, sizeof(output.date) - 1);
    output.minC = static_cast<int16_t>(min);
    output.maxC = static_cast<int16_t>(max);
    output.weatherCode = static_cast<int16_t>(code);
    output.precipitationPct = static_cast<uint8_t>(precipitation);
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
      (!parsed.hasLocation || !parsed.current.valid || !parsed.dailyCount)) return false;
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
    if (!metricHourly || metricHourly->type != Json::Array || metricHourly->array.size() > 8 ||
        !metricDaily || metricDaily->type != Json::Array || metricDaily->array.size() > 5) return false;
    for (const Json& item : metricHourly->array) {
      const char* timeText;
      int64_t humidity = 0, wind = 0;
      if (!exactKeys(item, {"time", "humidity_pct", "wind_mps_x10"}) ||
          !text(item.get("time"), timeText) || std::strlen(timeText) != 16) return false;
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
          hour.hasMetrics = matched = hour.hasHumidity || hour.hasWind;
          break;
        }
      }
      if (!matched) return false;
    }
    for (const Json& item : metricDaily->array) {
      const char* dateText;
      int64_t wind = 0;
      if (!exactKeys(item, {"date", "max_wind_mps_x10"}) ||
          !text(item.get("date"), dateText) || std::strlen(dateText) != 10) return false;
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
