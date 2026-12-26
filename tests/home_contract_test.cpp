#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "AmbientData.hpp"
#include "DailyData.hpp"
#include "SceneData.hpp"
#include "generated/Traffic.hpp"

namespace {

// Synthetic Worker responses captured at 2026-12-20T04:41:00Z (13:41 JST).
constexpr int64_t kNow = 1797741660;
constexpr int64_t kLocationAt = kNow - 45 * 60;
constexpr int64_t kCurrentHour = kNow - 41 * 60;

std::string fixture(const char* filename) {
  std::ifstream file(std::string("tests/fixtures/home-contract/") + filename, std::ios::binary);
  assert(file.is_open());
  std::string body(std::istreambuf_iterator<char>(file), {});
  assert(!body.empty() && body.size() <= 32768);
  return body;
}

const uint8_t* bytes(const std::string& body) {
  return reinterpret_cast<const uint8_t*>(body.data());
}

void checkWeather() {
  using namespace pixovue::ambient;
  const std::string oldBody = fixture("weather-v1.json");
  const std::string newBody = fixture("weather-v2.json");
  Weather weather;

  assert(decode(bytes(oldBody), oldBody.size(), kNow, weather));
  assert(weather.meta.available && weather.meta.observedAt == kNow - 11 * 60);
  assert(weather.data.observedAtEpoch == kLocationAt && weather.data.version == 1);
  assert(weather.data.hourlyCount == 8 && weather.data.dailyCount == 5);
  assert(weather.data.hourly[0].at == kCurrentHour && !weather.data.hourly[0].daylightKnown);
  assert(!decodeWeather(bytes(oldBody), oldBody.size(), kNow, weather, 2));
  assert(!decode(bytes(newBody), newBody.size(), kNow, weather));

  assert(decodeWeather(bytes(newBody), newBody.size(), kNow, weather, 2));
  assert(weather.meta.available && weather.meta.observedAt == kNow - 11 * 60);
  assert(weather.data.current.valid && weather.data.current.temperatureC == 14);
  assert(weather.data.current.hasWind && weather.data.current.windMpsX10 == 24);
  assert(weather.data.version == 2 && weather.data.hourlyCount == 12 && weather.data.dailyCount == 7);
  assert(weather.data.hourly[0].at == kCurrentHour + 3600);
  assert(weather.data.hourly[0].daylightKnown && weather.data.hourly[0].daylight);
  assert(weather.data.hourly[6].daylightKnown && !weather.data.hourly[6].daylight);
  assert(weather.data.hourly[6].hasPrecipitation && weather.data.hourly[6].precipitationPct == 80);
  assert(std::strcmp(weather.data.hourly[6].time, "2026-12-20T20:00") == 0);
  assert(weather.data.daily[0].hasPrecipitation && weather.data.daily[0].precipitationPct == 15);

  const std::string unavailable = R"({"source":"open-meteo","observedAt":null,"fetchedAt":"2026-12-20T04:41:00Z","expiresAt":"2026-12-20T04:42:00Z","status":"unavailable","payload":null})";
  assert(decodeWeather(bytes(unavailable), unavailable.size(), kNow, weather, 2));
  assert(!weather.meta.available && !weather.data.current.valid);
  assert(weather.data.hourlyCount == 0 && weather.data.dailyCount == 0);
  assert(!weather.data.location[0] && weather.data.observedAtEpoch == 0);
}

void checkOutdoor() {
  using namespace pixovue::dailydata;
  const std::string body = fixture("outdoor-v2.json");
  OutdoorConditions outdoor;
  assert(decode(bytes(body), body.size(), kNow, outdoor));
  assert(outdoor.meta.version == 2 && outdoor.meta.observedAt == kNow - 11 * 60);
  assert(outdoor.locationAt == kLocationAt && outdoor.location[0]);
  assert(outdoor.weather.currentValid && outdoor.weather.current.apparentTemperatureValid);
  assert(outdoor.weather.current.apparentTemperatureC == 11);
  assert(outdoor.weather.hourCount == 24 && outdoor.weather.hourly[0].time == kCurrentHour);
  assert(outdoor.weather.hourly[0].windValid && std::abs(outdoor.weather.hourly[0].windKmh / 3.6 - 2.3) < 0.0001);
  assert(outdoor.weather.dailyUvMaxCount == 5 && outdoor.weather.dailyUvMax[0].uvIndexMaxValid);
  assert(outdoor.wbgtMeta.status == Status::OutOfSeason && !outdoor.wbgtObserved.valueValid);
  assert(outdoor.wbgtMeta.periodStartValid && outdoor.wbgtMeta.periodEndValid);

  const std::string unavailable = R"({"source":"open-meteo-outdoor","observedAt":null,"fetchedAt":"2026-12-20T04:41:00Z","expiresAt":"2026-12-20T04:42:00Z","status":"unavailable","payload":null})";
  assert(decode(bytes(unavailable), unavailable.size(), kNow, outdoor));
  assert(!std::strcmp(outdoor.meta.envelopeStatus, "unavailable"));
  assert(!outdoor.weather.currentValid && outdoor.weather.hourCount == 0);
  assert(!outdoor.location[0] && outdoor.locationAt == 0);
}

void checkTraffic() {
  const std::string body = fixture("traffic-v2.json");
  tab5::TrafficIncidentSnapshot traffic;
  assert(!tab5::decodeNearbyTraffic(body.data(), body.size(), traffic));
  assert(tab5::decodeTrafficIncidents(body.data(), body.size(), traffic, true, 2));
  assert(traffic.common.valid && traffic.locationAt == kLocationAt);
  assert(std::strcmp(traffic.common.fetchedAt, "2026-12-20T04:41:00Z") == 0);
  assert(traffic.hasCounts && traffic.count == 1 && traffic.roadCount == 1);
  assert(traffic.items[0].category == tab5::TrafficIncidentCategory::Congestion);
}

void checkAirQuality() {
  const std::string body = fixture("air-v1.json");
  pixovue::scenedata::AirQuality air;
  assert(pixovue::scenedata::decode(bytes(body), body.size(), kNow, air));
  assert(air.meta.available && air.meta.fetchedAt == kNow && air.locationAt == kLocationAt);
  assert(air.validAt == kCurrentHour && air.aqiValid && air.aqiUs == 126);
  assert(air.pm25Valid && !air.pm10Valid && air.ozoneValid);
  assert(air.count == 72 && air.hourly[0].time == kCurrentHour);
  assert(!air.hourly[9].aqiValid && !air.hourly[10].aqiValid && air.hourly[11].aqiValid);
}

} // namespace

int main() {
  checkWeather();
  checkOutdoor();
  checkTraffic();
  checkAirQuality();
}
