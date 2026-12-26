#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace pixovue::home {
// Input times are UTC seconds from the *same* scene snapshot. Zero means
// unavailable, including when the device has no trusted clock.
struct LocationFreshness {
  bool expired = false, warning = false, lastKnown = false, known = false;
  std::string status{};
};
inline bool locationExpired(int64_t now, int64_t observedAt) {
  return observedAt > 0 && now >= observedAt && now - observedAt >= 86400;
}
// Compact transition key for the render loop. Location ages change relative
// to the fix, which need not have occurred on a whole minute.
inline uint64_t locationKey(int64_t now,int64_t observedAt) {
  if (observedAt<=0 || now<observedAt) return 0;
  const auto age=now-observedAt;
  if (age>=86400) return 255;
  if (age>7200) return 254;
  return 1+age/60+(age>1800?1:0);
}
inline LocationFreshness locationFreshness(int64_t now, int64_t observedAt, bool fixed = false) {
  if (fixed) return {false, false, false, true, "固定地点"};
  if (observedAt <= 0 || now < observedAt) return {false, true, false, false, "位置時刻未確認"};
  const auto age = now - observedAt;
  if (age >= 86400) return {true, true, false, false, "位置の再取得待ち"};
  if (age > 7200) return {false, true, true, true, "現在地未確認"};
  return {false, age > 1800, false, true, "位置更新 " + std::to_string(age / 60) + "分前"};
}
inline std::string locationTitle(std::string_view name, const LocationFreshness& state) {
  if (state.expired) return "地点未確認";
  if (state.lastKnown) return name.empty() ? "最終確認地点" : "最終確認地点 " + std::string(name);
  return std::string(name);
}

enum class ComparisonStatus : uint8_t {
  NotConfirmed, MissingWeather, MissingLocation, ChangedSite, IndoorOld, WeatherOld, TimeGap, Ready
};

inline const char* comparisonMessage(ComparisonStatus state) {
  switch (state) {
    case ComparisonStatus::MissingWeather: return "外気温未取得";
    case ComparisonStatus::MissingLocation: return "位置の更新待ち";
    case ComparisonStatus::ChangedSite: return "天気の地点が変わりました";
    case ComparisonStatus::IndoorOld: return "室温の更新待ち";
    case ComparisonStatus::WeatherOld: return "外気温の更新待ち";
    case ComparisonStatus::TimeGap: return "観測時刻にずれがあります";
    default: return "屋外との比較は保留";
  }
}

struct ComparisonEvidence {
  bool consent, sameSite, fixed, indoorStale, weatherStale;
  int64_t indoorAt, modelAt, locationAt;
};
inline ComparisonStatus comparisonStatus(int64_t now, const ComparisonEvidence& e) {
  if (!e.consent) return ComparisonStatus::MissingWeather;
  if (!e.fixed && (e.locationAt<=0 || e.locationAt>now || now-e.locationAt>1800))
    return ComparisonStatus::MissingLocation;
  if (!e.sameSite) return ComparisonStatus::ChangedSite;
  if (e.indoorStale || e.indoorAt<=0 || now<e.indoorAt || now-e.indoorAt>=900)
    return ComparisonStatus::IndoorOld;
  if (e.weatherStale || e.modelAt<=0 || now<e.modelAt || now-e.modelAt>3600)
    return ComparisonStatus::WeatherOld;
  if (e.indoorAt-e.modelAt>1800 || e.modelAt-e.indoorAt>1800) return ComparisonStatus::TimeGap;
  return ComparisonStatus::Ready;
}
inline bool canCompare(int64_t now, const ComparisonEvidence& e) {
  return comparisonStatus(now,e)==ComparisonStatus::Ready;
}
} // namespace pixovue::home
