#pragma once

#include <cmath>
#include <cstdint>
#include <ctime>

namespace pixovue::solar {
inline constexpr double radians = 3.14159265358979323846 / 180.0;

struct Position {
  double latitude = 0;
  double longitude = 0;
  bool valid = false;
};

// Geometric daylight (solar centre at the horizon). Fractional-year
// approximation from NOAA's General Solar Position Calculations, using UTC.
inline Position subsolar(int64_t epoch) {
  if (epoch <= 0) return {};
  const time_t utc = static_cast<time_t>(epoch);
  struct tm date{};
  if (!gmtime_r(&utc, &date)) return {};
  const int year = date.tm_year + 1900;
  const int days = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0) ? 366 : 365;
  const double minutes = date.tm_hour * 60.0 + date.tm_min + date.tm_sec / 60.0;
  const double angle = 2 * 3.14159265358979323846 / days * (date.tm_yday + (minutes - 720) / 1440);
  const double eq = 229.18 * (0.000075 + 0.001868 * std::cos(angle) - 0.032077 * std::sin(angle)
                             - 0.014615 * std::cos(2 * angle) - 0.040849 * std::sin(2 * angle));
  const double declination = 0.006918 - 0.399912 * std::cos(angle) + 0.070257 * std::sin(angle)
                           - 0.006758 * std::cos(2 * angle) + 0.000907 * std::sin(2 * angle)
                           - 0.002697 * std::cos(3 * angle) + 0.00148 * std::sin(3 * angle);
  const double longitude = std::remainder((720 - minutes - eq) / 4.0, 360.0);
  return {declination / radians, longitude, true};
}

inline double incidence(const Position& sun, double latitude, double longitude) {
  if (!sun.valid) return 0;
  const double lat = latitude * radians;
  const double dec = sun.latitude * radians;
  return std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec)
       * std::cos((longitude - sun.longitude) * radians);
}
}  // namespace pixovue::solar
