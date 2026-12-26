#include <cassert>
#include <cstring>
#include <string>

#include "SceneData.hpp"

using namespace pixovue;
int main() {
  constexpr int64_t now = 1798005600;
  const std::string earthJson = R"({
    "source":"nasa-eonet","status":"partial","observedAt":"2026-12-23T05:00:00Z",
    "fetchedAt":"2026-12-23T05:30:00Z","expiresAt":"2026-12-23T06:00:00Z",
    "payload":{"version":1,"status":"partial","total":600,"truncated":true,
      "category_counts":[{"category":"wildfires","count":580}],
      "events":[{"id":"eonet-1","title":"Training event","category":"wildfires",
        "observed_at":"2026-12-23T04:00:00Z","url":"https://eonet.gsfc.nasa.gov/eonet/events/1",
        "latitude":35.5,"longitude":139.6}],
      "satellite":{"status":"fresh","observed_at":"2026-12-23T05:20:00Z",
        "fetched_at":"2026-12-23T05:25:00Z","expires_at":"2026-12-23T06:00:00Z",
        "asset_id":"asset-1","layer_id":"layer-1","attribution":"NASA GIBS"}}})";
  JsonDocument earthDoc;
  assert(!deserializeJson(earthDoc, earthJson));
  scenedata::Earth earth;
  assert(scenedata::decodeEarth(earthDoc.as<JsonObjectConst>(), now, earth));
  assert(earth.meta.available && earth.meta.partial && earth.count == 1 && earth.total == 600 && earth.truncated);
  assert(earth.events[0].latitudeValid && earth.events[0].latitude > 35 && earth.categoryCount == 1);
  assert(earth.satellite.available && earth.satellite.layerId[0] && earth.satellite.observedAt < earth.satellite.fetchedAt);
  assert(!earth.satellite.japanRegion);

  auto japanRegion = earthDoc;
  japanRegion["payload"]["satellite"]["region_id"] = "japan";
  scenedata::Earth japanEarth;
  assert(scenedata::decodeEarth(japanRegion.as<JsonObjectConst>(), now, japanEarth));
  assert(japanEarth.satellite.japanRegion);

  auto unknownRegion = earthDoc;
  unknownRegion["payload"]["satellite"]["region_id"] = "region-with-an-unsupported-name";
  assert(scenedata::decodeEarth(unknownRegion.as<JsonObjectConst>(), now, japanEarth));
  assert(!japanEarth.satellite.japanRegion);

  const std::string airJson = R"({
    "source":"open-meteo-air-quality","status":"ok","observedAt":null,
    "fetchedAt":"2026-12-23T05:20:00Z","expiresAt":"2026-12-23T06:00:00Z",
    "payload":{"version":1,"status":"partial","location":{"label":"Tokyo"},"model":"cams_global",
      "aqi_us":null,"aqi_category":null,"issued_at":null,"valid_at":"2026-12-23T07:00:00Z",
      "pollutants":{"pm2_5":null,"pm10":null,"ozone":null,"nitrogen_dioxide":null,"sulphur_dioxide":null,"carbon_monoxide":null},
      "hourly":[{"time":"2026-12-23T07:00:00Z","aqi_us":91,"pm2_5":24.2,"pm10":null}]}})";
  JsonDocument airDoc;
  assert(!deserializeJson(airDoc, airJson));
  scenedata::AirQuality air;
  assert(scenedata::decodeAirQuality(airDoc.as<JsonObjectConst>(), now, air));
  assert(!air.aqiValid && air.count == 1 && air.hourly[0].aqiValid && air.hourly[0].pm25Valid);
  assert(air.model[0] && air.location[0] && air.validAt > now);

  assert(air.locationAt==0);
  airDoc["payload"]["location"]["observed_at"]="2026-12-23T05:10:00Z";
  airDoc["payload"]["hourly"][0]["ozone"]=0;
  airDoc["payload"]["hourly"][0]["carbon_monoxide"]=37.5;
  assert(scenedata::decodeAirQuality(airDoc.as<JsonObjectConst>(),now,air));
  assert(air.locationAt>0&&air.locationAt<now);
  assert(air.hourly[0].ozoneValid&&air.hourly[0].ozone==0&&air.hourly[0].carbonMonoxide==37.5f);
  airDoc["payload"]["location"]["observed_at"]="2026-12-23T07:00:00Z";
  assert(scenedata::decodeAirQuality(airDoc.as<JsonObjectConst>(),now,air)&&air.locationAt==0);
  airDoc["payload"]["hourly"].as<JsonArray>().add<JsonObject>()["time"]="2026-12-23T07:00:00Z";
  assert(!scenedata::decodeAirQuality(airDoc.as<JsonObjectConst>(),now,air));
  airDoc["payload"]["hourly"][1]["time"]="2026-12-23T07:30:00Z";
  assert(!scenedata::decodeAirQuality(airDoc.as<JsonObjectConst>(),now,air));

  const std::string spaceJson = R"({
    "source":"noaa-swpc","status":"ok","observedAt":"2026-12-23T05:00:00Z",
    "fetchedAt":"2026-12-23T05:20:00Z","expiresAt":"2026-12-23T06:00:00Z",
    "payload":{"version":1,"status":"partial",
      "kp":{"status":"fresh","observed_at":"2026-12-23T05:00:00Z","value":5,"kind":"estimated",
        "history":[{"time":"2026-12-23T04:00:00Z","value":4,"kind":"observed"}],
        "forecast":[{"time":"2026-12-23T08:00:00Z","value":6,"kind":"forecast"}]},
      "xray":{"flux_w_m2":0.00002,"class":"M2","observed_at":"2026-12-23T05:00:00Z","history":[]},
      "solar_wind":{"speed_km_s":500,"observed_at":"2026-12-23T05:00:00Z"},
      "magnetic_field":{"bt_nt":8,"bz_nt":-4,"observed_at":"2026-12-23T05:00:00Z"},
      "proton":{"observedAt":1798005600,"pfu":0,"history":[{"at":1797919200,"pfu":0},{"at":1798005600,"pfu":2.5}]},
      "aurora":{"status":"fresh","model_at":"2026-12-23T05:00:00Z","grid":{"rows":2,"columns":2,
        "south":50,"north":90,"west":-180,"east":180,"row_order":"north_to_south","values":[0,10,70,100]}}}})";
  JsonDocument spaceDoc;
  assert(!deserializeJson(spaceDoc, spaceJson));
  auto nict=spaceDoc["payload"]["nict"].to<JsonObject>();
  nict["schemaVersion"]=1;nict["synthetic"]=false;
  auto nictSources=nict["sources"].to<JsonArray>();auto wdc=nictSources.add<JsonObject>();
  wdc["id"]="nict_wdc_archive";wdc["state"]="imported";
  auto stations=nict["stations"].to<JsonArray>();
  const char* stationIds[]={"WK546","TO536","YG431","OK426"};
  for(const char* stationId:stationIds){
    auto station=stations.add<JsonObject>();station["station"]=stationId;station["quality"]="missing";
    station["observedAt"]=now-12*3600;station["foF2MHz"]=nullptr;
    auto points=station["points"].to<JsonArray>();
    for(int i=0;i<12;++i){points.add(i==0?now-8*86400:now-32*3600+i*2*3600);
      if(i==4||i==11)points.add(nullptr);else points.add(2.4+i*.01);}
  }
  nict["radiation"].to<JsonArray>();nict["reports"].to<JsonArray>();
  scenedata::SpaceWeather space;
  assert(scenedata::decodeSpaceWeather(spaceDoc.as<JsonObjectConst>(), now, space));
  assert(space.kp.valid && space.kp.kind == scenedata::KpKind::Estimated && space.forecastCount == 1);
  assert(space.solarWindValid && space.magneticBzValid && space.auroraValid && space.aurora[0] == 0 && space.aurora[3] == 100);
  assert(space.protonValid&&space.protonPfu==0&&space.protonHistoryCount==2&&space.protonHistory[0].valid);
  assert(space.nict.valid&&!space.nict.synthetic&&space.nict.stationCount==4);
  assert(!space.nict.stations[1].hasFoF2&&space.nict.stations[1].observedAt==now-12*3600&&
         space.nict.stations[1].pointCount==12&&!space.nict.stations[1].points[4].hasValue&&
         space.nict.stations[1].points[10].hasValue&&!space.nict.stations[1].points[11].hasValue);
  auto withDailyReport=spaceDoc;
  auto dailyReport=withDailyReport["nictReport"].to<JsonObject>();
  dailyReport["label"]="宇宙天気情報";dailyReport["category"]="daily";
  dailyReport["issuedAt"]=now-3600;dailyReport["receivedAt"]=now-1800;
  assert(scenedata::decodeSpaceWeather(withDailyReport.as<JsonObjectConst>(),now,space));
  assert(space.nict.valid&&space.nict.reportCount==1&&
         !std::strcmp(space.nict.reports[0].label,"宇宙天気情報")&&
         space.nict.reports[0].issuedAt==now-3600&&space.nict.reports[0].receivedAt==now-1800&&
         space.nict.stationCount==4&&space.kp.valid);
  auto malformedDailyReport=withDailyReport;
  malformedDailyReport["nictReport"]["receivedAt"]=now-7200;
  assert(scenedata::decodeSpaceWeather(malformedDailyReport.as<JsonObjectConst>(),now,space));
  assert(space.kp.valid&&space.nict.stationCount==4&&space.nict.reportCount==0);
  JsonDocument unavailableSpace;
  unavailableSpace["source"]="noaa-swpc";unavailableSpace["status"]="unavailable";
  auto unavailableReport=unavailableSpace["nictReport"].to<JsonObject>();
  unavailableReport["label"]="宇宙天気情報";unavailableReport["category"]="daily";
  unavailableReport["issuedAt"]=now-3600;unavailableReport["receivedAt"]=now-1800;
  assert(scenedata::decodeSpaceWeather(unavailableSpace.as<JsonObjectConst>(),now,space));
  assert(!space.meta.available&&space.nict.valid&&space.nict.reportCount==1&&
         space.nict.reports[0].receivedAt==now-1800);
  space.nict.synthetic=true;space.nict.reportCount=1;
  std::strcpy(space.nict.reports[0].label,"合成レポート");
  spacealert::applyNictDailyReport(withDailyReport["nictReport"],now,space.nict);
  assert(space.nict.valid&&space.nict.synthetic&&space.nict.reportCount==1&&
         !std::strcmp(space.nict.reports[0].label,"合成レポート"));
  auto oldProton=spaceDoc;
  oldProton["payload"]["proton"]["history"][0]["at"]=1797912000;
  assert(scenedata::decodeSpaceWeather(oldProton.as<JsonObjectConst>(),now,space));
  assert(space.protonValid&&space.protonHistoryCount==1&&space.protonHistory[0].at==now);
  auto invalidProton=spaceDoc;
  invalidProton["payload"]["proton"]["pfu"]=-1;
  assert(scenedata::decodeSpaceWeather(invalidProton.as<JsonObjectConst>(),now,space));
  assert(space.kp.valid&&space.xrayValid&&!space.protonValid);
  auto unverifiedNict=spaceDoc;
  auto liveRadiation=unverifiedNict["payload"]["nict"]["radiation"].add<JsonObject>();
  liveRadiation["particle"]="proton";liveRadiation["observedAt"]=now;liveRadiation["value"]=1;
  liveRadiation["channel"]="unverified";liveRadiation["unit"]="fixture";liveRadiation["quality"]="valid";
  assert(scenedata::decodeSpaceWeather(unverifiedNict.as<JsonObjectConst>(),now,space));
  assert(space.kp.valid&&!space.nict.valid);
  auto oversizedProton=spaceDoc;
  oversizedProton["payload"]["proton"]["history"].add(JsonObject());
  for(unsigned i=2;i<49;++i){auto point=oversizedProton["payload"]["proton"]["history"].add<JsonObject>();point["at"]=1798005600+i;point["pfu"]=1;}
  assert(scenedata::decodeSpaceWeather(oversizedProton.as<JsonObjectConst>(),now,space));
  assert(space.kp.valid&&!space.protonValid);

  auto invalid = earthDoc;
  invalid["payload"]["events"][0]["latitude"] = 91;
  assert(!scenedata::decodeEarth(invalid.as<JsonObjectConst>(), now, earth));
  return 0;
}
