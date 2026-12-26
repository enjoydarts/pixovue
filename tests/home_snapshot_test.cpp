#include "HomeSnapshot.hpp"
#include <cassert>
using namespace pixovue;
int main() {
  // Synthetic 23:59 JST, crossing a year boundary.
  int64_t now=0;
  assert(ambient::isoEpoch("2026-12-31T14:59:00Z", now));
  ambient::Weather w{};
  w.meta.fetchedAt=now-180;w.meta.observedAt=now-540;w.meta.expiresAt=now+1500;
  w.data.observedAtEpoch=now-480;w.data.hasLocation=true;w.data.version=2;
  w.data.current.valid=true;w.data.current.temperatureC=14;
  w.data.current.hasWind=true;w.data.current.windMpsX10=32;
  w.data.hourlyCount=1;w.data.hourly[0].at=now+3660;
  w.data.hourly[0].hasTemperature=true;w.data.hourly[0].temperatureC=0;
  w.data.dailyCount=1;std::strcpy(w.data.daily[0].date,"2027-01-01");
  w.data.daily[0].hasMax=true;w.data.daily[0].maxC=15;
  w.data.daily[0].hasPrecipitation=true;w.data.daily[0].precipitationPct=0;
  ambient::Indoor room{};
  room.meta.observedAt=now-60;room.meta.fetchedAt=now-5;room.meta.expiresAt=now+300;
  room.temperatureValid=true;room.temperatureC=22.4f;
  const auto read=[&](int64_t at,bool allowed=true,bool sameSite=true){
    Data d;
    home::populateWeather(d,w.data,w.meta,at,allowed);
    home::populateIndoor(d,room,at,w.data.observedAtEpoch,sameSite,allowed);
    return d;
  };
  static_assert((home::weatherMask & (1u<<static_cast<unsigned>(SceneId::Forecast)))!=0);
  static_assert(!(home::weatherMask & ((1u<<static_cast<unsigned>(SceneId::Indoor)) |
                                     (1u<<static_cast<unsigned>(SceneId::Clock)) |
                                     (1u<<static_cast<unsigned>(SceneId::OutdoorConditions)))));
  DailyMonitorSettings site{};
  site.indoorWeatherSameSite=true;
  std::strcpy(w.data.siteId,"0123456789abcdef");
  assert(home::confirmedSite(site,w.data));
  std::strcpy(site.indoorSiteId,w.data.siteId);
  assert(home::confirmedSite(site,w.data));
  w.data.siteId[0]='f';
  assert(!home::confirmedSite(site,w.data));
  w.data.siteId[0]=0;
  assert(!home::confirmedSite(site,w.data));
  std::strcpy(w.data.siteId,site.indoorSiteId);
  site.indoorWeatherSameSite=false;
  assert(!home::confirmedSite(site,w.data));
  const auto d=read(now);
  assert(d.weatherValid && d.weatherForecastDays==7 && d.weatherWindDirection==-1 && d.weatherWindSpeed==3.2f);
  assert(d.weatherModelAt==now-540 && d.weatherFetchedAt==now-180);
  assert(!d.forecast[0].valid && d.forecast[1].valid && d.forecast[1].precipitationPct==0);
  assert(!d.hours[0].valid && d.hours[1].valid && d.hours[1].temp==0 && std::isnan(d.hours[1].rainPct));
  assert(read(now+60).forecast[0].high==15 && read(now+60).hours[0].valid);
  assert(std::abs(d.indoorOutdoorDelta-8.4f)<.001);
  room.temperatureC=12;assert(read(now).indoorOutdoorDelta==-2);
  room.temperatureC=14;assert(read(now).indoorOutdoorDelta==0);
  assert(std::isnan(read(now,false).indoorOutdoorDelta)&&read(now,false).indoorValid);
  assert(std::isnan(read(now,true,false).indoorOutdoorDelta));
  using Compare=home::ComparisonStatus;
  assert(d.indoorComparison==Compare::Ready);
  assert(read(now,true,false).indoorComparison==Compare::ChangedSite);
  assert(read(now,false).indoorComparison==Compare::MissingWeather);
  assert(read(now+840).indoorComparison==Compare::IndoorOld);
  w.meta.observedAt=now-2000;
  assert(read(now).indoorComparison==Compare::TimeGap);
  w.meta.observedAt=now-540;
  w.data.observedAtEpoch=now-1801;
  assert(read(now).indoorComparison==Compare::MissingLocation);
  assert(!read(0).weatherValid && !read(now,false).weatherValid);
  assert(read(now+840).indoorStale && std::isnan(read(now+840).indoorOutdoorDelta));
  w.data.observedAtEpoch=now-7201;
  assert(read(now).weatherLocation.lastKnown && !read(now).weatherStale);
  w.data.observedAtEpoch=now-86400;
  assert(!read(now).weatherValid && !read(now).forecast[1].valid);
  w.data.observedAtEpoch=now-60;w.meta.stale=true;
  assert(read(now).weatherStale && std::isnan(read(now).indoorOutdoorDelta));
  w.meta.stale=false;w.meta.expiresAt=now-1;
  assert(read(now).weatherStale && !read(now).forecast[1].valid);
  w.data.version=1;w.meta.expiresAt=now+60;
  assert(read(now).weatherForecastDays==5);
  site.indoorWeatherSameSite=true;
  site.indoorSiteId[0]=w.data.siteId[0]=0;
  std::strcpy(w.data.location,"合成市");
  assert(home::confirmedSite(site,w.data,"合成市"));
  assert(!home::confirmedSite(site,w.data,"合成北市"));
}
