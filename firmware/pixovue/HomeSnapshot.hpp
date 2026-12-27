#pragma once
#include "AmbientData.hpp"
#include "ClassicHomeModel.hpp"

namespace pixovue::home {
// Displaying a Clock or Indoor card alone is not permission to start using location.
inline constexpr uint32_t weatherMask = (1u << static_cast<unsigned>(SceneId::Weather)) |
                                        (1u << static_cast<unsigned>(SceneId::Forecast));
inline constexpr bool usesWeatherData(SceneId scene) {
  return scene==SceneId::Weather||scene==SceneId::Forecast||scene==SceneId::Clock||
         scene==SceneId::Night||scene==SceneId::Indoor;
}
inline bool confirmedSite(const DailyMonitorSettings& settings, const miruba::WeatherData& weather,
                          std::string_view legacyLocality={}) {
  if (!settings.indoorWeatherSameSite) return false;
  // An explicit confirmation binds once. A missing ID must not bypass a
  // previous binding during a firmware/Worker rollback.
  if (settings.indoorSiteId[0]) return std::strcmp(settings.indoorSiteId, weather.siteId)==0;
  if (!legacyLocality.empty() && legacyLocality!=weather.location) return false;
  return weather.siteId[0] || (weather.version==1 && weather.location[0]);
}

inline bool usableWeather(const miruba::WeatherData& weather, const ambient::Meta& meta, int64_t now) {
  return meta.available && meta.fetchedAt > 0 && now >= meta.fetchedAt &&
      now-meta.fetchedAt <= 10800 && !locationExpired(now, weather.observedAtEpoch);
}

inline void populateWeather(Data& d, const miruba::WeatherData& weather, const ambient::Meta& meta,
                            int64_t now, bool authorized) {
  d.nowEpoch = now;
  if (!authorized) return;
  d.weatherLocation = locationFreshness(now, weather.observedAtEpoch);
  d.weatherForecastDays = weather.version == 2 ? 7 : 5;
  if (!usableWeather(weather, meta, now)) return;
  d.location = weather.location;
  d.weatherModelAt = meta.observedAt;
  d.weatherFetchedAt = meta.fetchedAt;
  d.weatherStale = meta.stale || meta.expiresAt < now || meta.observedAt <= 0 ||
                   now < meta.observedAt || now - meta.observedAt > 3600;
  const auto& c = weather.current;
  d.weatherValid = c.valid;
  d.temperature = c.temperatureC;
  d.weatherCode = c.hasCode ? c.weatherCode : -1;
  d.condition = weatherLabel(d.weatherCode);
  d.weatherHumidityValid = c.hasHumidity;
  if (c.hasHumidity) d.weatherHumidity = c.humidityPct;
  if (c.hasFeelsLike) d.weatherFeelsLike = c.feelsLikeC;
  if (c.hasWind) d.weatherWindSpeed = c.windMpsX10 / 10.f;
  if (c.hasWindDirection) d.weatherWindDirection = c.windDirectionDeg;
  if (c.hasPressure) d.weatherPressure = c.pressureHpa;
  // The model value can be labelled as old. Do not promote expired forecasts.
  if (now > meta.expiresAt || meta.stale) return;
  const int64_t start = classic::nextHour(now);
  for (unsigned i = 0; i < weather.hourlyCount; ++i) {
    const auto& h = weather.hourly[i];
    if (h.at < start || (h.at-start)%3600 != 0) continue;
    const auto slot = static_cast<size_t>((h.at-start)/3600);
    if (slot >= d.weatherHours.size()) continue;
    auto& view = d.weatherHours[slot];
    view.validAt = h.at;
    view.valid = h.hasTemperature || h.hasPrecipitation || h.hasCode;
    view.temp = h.hasTemperature ? float(h.temperatureC) : NAN;
    view.rainPct = h.hasPrecipitation ? float(h.precipitationPct) : NAN;
    view.weatherCode = h.hasCode ? h.weatherCode : -1;
    view.daylightKnown = h.daylightKnown;
    view.daylight = h.daylight;
    if (slot < d.hours.size()) d.hours[slot] = view;
  }
  for (unsigned i = 0; i < weather.dailyCount; ++i) {
    const auto& day = weather.daily[i];
    char midnight[21]{};
    std::snprintf(midnight,sizeof midnight,"%.10sT00:00:00Z",day.date);
    int64_t epoch = 0;
    if (!ambient::isoEpoch(midnight,epoch)) continue;
    const int64_t slot = epoch / 86400 - classic::localDay(now);
    if (slot < 0 || slot >= d.weatherForecastDays) continue;
    auto& view = d.forecast[slot];
    view.date = day.date;
    view.day = classic::forecastDate(now,slot);
    view.valid = day.hasMax || day.hasMin || day.hasCode || day.hasPrecipitation || day.hasMaxWind;
    view.high = day.hasMax ? float(day.maxC) : NAN;
    view.low = day.hasMin ? float(day.minC) : NAN;
    view.weatherCode = day.hasCode ? day.weatherCode : -1;
    if (day.hasCode) view.condition = weatherLabel(day.weatherCode);
    if (day.hasPrecipitation) view.precipitationPct = day.precipitationPct;
    if (day.hasMaxWind) view.windSpeed = day.maxWindMpsX10 / 10.f;
  }
}

// Merge received observations into a rolling six-hour, 15-minute history.
// The caller owns the cache and must clear it when the observation source changes.
inline void mergeIndoorHistory(ambient::Indoor& cache, const ambient::Indoor& incoming, int64_t now) {
  ambient::Indoor merged = incoming;
  merged.historyCount = 0;
  const auto add = [&](const ambient::Indoor::Sample& point) {
    if (!point.temperatureValid || point.at <= 0 || point.at > now || now-point.at > 6*3600) return;
    size_t i = 0;
    const int64_t bucket = point.at / 900;
    while (i < merged.historyCount && merged.history[i].at / 900 < bucket) ++i;
    if (i < merged.historyCount && merged.history[i].at / 900 == bucket) {
      if (point.at >= merged.history[i].at) merged.history[i] = point;
      return;
    }
    if (merged.historyCount == 24) {
      if (i == 0) return;
      for (size_t j = 1; j < merged.historyCount; ++j) merged.history[j-1] = merged.history[j];
      --merged.historyCount;
      --i;
    }
    for (size_t j = merged.historyCount; j > i; --j) merged.history[j] = merged.history[j-1];
    merged.history[i] = point;
    ++merged.historyCount;
  };
  for (size_t i = 0; i < cache.historyCount; ++i) add(cache.history[i]);
  for (size_t i = 0; i < incoming.historyCount; ++i) add(incoming.history[i]);
  if (incoming.meta.available && incoming.temperatureValid)
    add({incoming.meta.observedAt, incoming.temperatureC, true});
  cache = merged;
}

inline void populateIndoor(Data& d, const ambient::Indoor& indoor, int64_t now,
                           int64_t locationAt, bool sameSite, bool authorized, bool requested=true) {
  d.nowEpoch = now;
  const auto& m = indoor.meta;
  if (!m.available || m.observedAt <= 0 || now < m.observedAt || now-m.observedAt > 3600) return;
  d.indoorStale = m.stale || now > m.expiresAt || now-m.observedAt >= 900;
  d.indoorValid = indoor.temperatureValid;
  d.humidityValid = indoor.humidityValid;
  d.indoorTemperature = indoor.temperatureC;
  d.humidity = indoor.humidityPct;
  d.indoorObserved = classic::timeLabel(m.observedAt) + (d.indoorStale ? " 旧データ" : " 観測");
  if (d.indoorValid && requested) {
    d.indoorComparison = comparisonStatus(now,{authorized && d.weatherValid,sameSite,false,
        d.indoorStale,d.weatherStale,m.observedAt,d.weatherModelAt,locationAt});
    if (d.indoorComparison==ComparisonStatus::Ready)
      d.indoorOutdoorDelta = d.indoorTemperature - d.temperature;
  }
  d.indoorSeries.fill(NAN);
  d.indoorTimes.fill(0);
  d.indoorSeriesCount = 0;
  // Match the UTC quarter-hours used by the provider and mergeIndoorHistory.
  // A rolling boundary could collapse two adjacent samples into a single dot.
  const int64_t start = (now/900-int64_t(d.indoorSeries.size())+1)*900;
  std::array<int64_t, 24> latest{};
  for (size_t i = 0; i < indoor.historyCount; ++i) {
    const auto& point = indoor.history[i];
    if (!point.temperatureValid || point.at < start || point.at > now) continue;
    const auto bucket = std::min(d.indoorSeries.size()-1,static_cast<size_t>((point.at-start)/900));
    if (point.at < latest[bucket]) continue;
    latest[bucket] = point.at;
    d.indoorSeries[bucket] = point.temperatureC;
    d.indoorTimes[bucket] = point.at;
    d.indoorSeriesCount = d.indoorSeries.size();
  }
  // The current reading is an observation even when the provider has no history.
  if (indoor.temperatureValid && m.observedAt >= start && m.observedAt <= now) {
    const auto bucket = std::min(d.indoorSeries.size()-1,static_cast<size_t>((m.observedAt-start)/900));
    if (m.observedAt >= latest[bucket]) { d.indoorSeries[bucket] = indoor.temperatureC; d.indoorTimes[bucket] = m.observedAt; }
    d.indoorSeriesCount = d.indoorSeries.size();
  }
}
} // namespace pixovue::home
