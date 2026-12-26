#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>

#include "DailyData.hpp"

using namespace pixovue::dailydata;
namespace {
constexpr int64_t kNow = 1798027200;  // 2026-12-23T12:00:00Z
constexpr const char* kAt = "2026-12-23T12:00:00Z";
constexpr const char* kExpiry = "2026-12-23T13:00:00Z";

void fillMeta(JsonObject m, const char* kind, const char* status) {
  m["sourceId"] = "synthetic-public-fixture";
  m["attribution"] = "合成データ";
  m["status"] = status;
  m["kind"] = kind;
  m["fetchedAt"] = kAt;
  m["expiresAt"] = kExpiry;
  m["revision"] = "fixture-r1";
}
JsonObject addMeta(JsonObject owner, const char* kind = "official_statistic", const char* status = "fresh") {
  JsonObject m = owner["meta"].to<JsonObject>();
  fillMeta(m,kind,status);return m;
}
JsonObject begin(const char* source, const char* status, JsonDocument& doc) {
  JsonObject root = doc.to<JsonObject>();
  root["source"] = source;
  root["observedAt"] = nullptr;
  root["fetchedAt"] = kAt;
  root["expiresAt"] = kExpiry;
  root["status"] = status;
  JsonObject payload = root["payload"].to<JsonObject>();
  payload["version"] = 1;
  payload["status"] = "fresh";
  payload["attribution"] = "合成データ";
  payload["revision"] = "fixture-r1";
  addMeta(payload);
  return payload;
}
std::string json(JsonDocument& doc) {
  std::string bytes;
  serializeJson(doc, bytes);
  return bytes;
}
JsonDocument transitFixture() {
  JsonDocument doc;
  JsonObject p = begin("daily-transit-fixture", "ok", doc);
  JsonObject nationwide = p["nationwide"].to<JsonObject>();
  addMeta(nationwide, "operator_status");
  nationwide["events"].to<JsonArray>();
  JsonArray coverage = nationwide["coverage"].to<JsonArray>();
  for (int i = 1; i <= 47; ++i) {
    char code[3]{};
    std::snprintf(code, sizeof(code), "%02d", i);
    JsonObject row = coverage.add<JsonObject>();
    row["prefectureCode"] = code;
    row["prefectureLabel"] = "都道府県";
    row["routeCount"] = 2;
    row["liveSupported"] = 1;
    row["liveFresh"] = 1;
    row["status"] = "fresh";
    row["sourceId"] = "synthetic-rail";
    row["revision"] = "r1";
  }
  JsonObject region = p["region"].to<JsonObject>();
  region["code"] = "13";
  region["label"] = "東京都";
  region["totalRoutes"]=1;region["page"]=0;region["pageCount"]=1;
  addMeta(region, "operator_status");
  JsonObject route = region["routes"].to<JsonArray>().add<JsonObject>();
  route["canonicalRouteId"] = "route-test";
  route["routeName"] = "合成線";
  route["operatorName"] = "合成鉄道";
  route["categoryCode"] = "railway";
  route["status"] = "normal_reported";
  route["event"] = nullptr;
  addMeta(route, "operator_status");
  p["favoriteRoutes"].to<JsonArray>();
  p["favoriteEvents"].to<JsonArray>();
  fillMeta(p["favoritesMeta"].to<JsonObject>(), "operator_status", "fresh");
  JsonObject registry=p["staticRegistry"].to<JsonObject>();registry["registryId"]="n02-test";registry["version"]=1;
  registry["generatedAt"]=kAt;registry["baseDate"]="2025-12-31";registry["boundaryBaseDate"]="2025-01-01";
  registry["crs"]="EPSG:6668";registry["routeCount"]=607;registry["crossPrefectureRouteCount"]=146;
  registry["license"]="CC BY 4.0";registry["attribution"]="合成データ";registry["sourceUrls"].to<JsonArray>().add("https://example.org/rail");
  return doc;
}
JsonDocument fuelFixture() {
  JsonDocument doc;
  JsonObject p = begin("daily-fuel-fixture", "ok", doc);
  JsonObject prefecture = p["prefecture"].to<JsonObject>();
  prefecture["code"] = "13"; prefecture["label"] = "東京都"; addMeta(prefecture);
  JsonObject national = p["national"].to<JsonObject>(); addMeta(national);
  JsonObject row = p["products"].to<JsonArray>().add<JsonObject>();
  row["product"] = "regular"; row["label"] = "レギュラー"; row["value"] = 180.5; row["unit"] = "円/L";
  JsonObject nationalRow = national["products"].to<JsonArray>().add<JsonObject>();
  nationalRow["product"] = "regular"; nationalRow["label"] = "レギュラー"; nationalRow["value"] = 175.0; nationalRow["unit"] = "円/L";
  JsonArray compare = p["prefectureComparison"].to<JsonArray>();
  for (int i = 1; i <= 47; ++i) {
    char code[3]{}; std::snprintf(code, sizeof(code), "%02d", i);
    JsonObject item = compare.add<JsonObject>(); item["code"] = code; item["label"] = "地域"; item["value"] = 170 + i / 10.0;
  }
  p["comparisonProduct"] = "regular";
  JsonObject history = p["history"].to<JsonArray>().add<JsonObject>();
  history["periodEnd"] = "2026-12-16"; history["value"] = 179.0;
  return doc;
}
JsonDocument costFixture() {
  JsonDocument doc;
  JsonObject p = begin("daily-cost-fixture", "ok", doc);
  JsonObject card = p["cards"].to<JsonArray>().add<JsonObject>();
  card["seriesId"] = "rice-test"; card["itemLabel"] = "米"; card["geographyId"] = "JP";
  card["geographyLabel"] = "全国"; card["value"] = 2200; card["unit"] = "円/5kg";
  card["frequency"] = "weekly"; card["periodStart"] = "2026-12-14"; card["periodEnd"] = "2026-12-20";
  card["surveyMethod"] = "合成調査"; addMeta(card);
  JsonObject selected = p["selectedSeries"].to<JsonObject>();
  JsonObject definition = selected["definition"].to<JsonObject>();
  definition["seriesId"]="rice-test";definition["itemLabel"]="米";definition["geographyId"]="JP";definition["geographyLabel"]="全国";
  definition["value"]=2200;definition["unit"]="円/5kg";definition["frequency"]="weekly";definition["periodStart"]="2026-12-14";
  definition["periodEnd"]="2026-12-20";definition["surveyMethod"]="合成調査";addMeta(definition);
  JsonObject history=selected["history"].to<JsonArray>().add<JsonObject>();history["periodEnd"]="2026-12-20";history["value"]=2200;
  JsonObject cpi = p["cpi"].to<JsonObject>();
  JsonObject cpiPoint=cpi["series"].to<JsonArray>().add<JsonObject>();
  cpiPoint["seriesId"]="estat:monthly:all";cpiPoint["itemLabel"]="総合";cpiPoint["geographyId"]="JP";cpiPoint["geographyLabel"]="全国";
  cpiPoint["value"]=111.2;cpiPoint["yearOverYearPct"]=2.8;cpiPoint["unit"]="2025年=100";cpiPoint["frequency"]="monthly";
  cpiPoint["periodStart"]="2026-11-01";cpiPoint["periodEnd"]="2026-11-30";cpiPoint["baseYear"]=2025;cpiPoint["surveyMethod"]="消費者物価指数";addMeta(cpiPoint);
  cpi["selectedSeriesId"]="estat:monthly:all";
  JsonObject cpiHistory=cpi["history"].to<JsonArray>().add<JsonObject>();cpiHistory["periodEnd"]="2026-11-30";cpiHistory["value"]=111.2;cpiHistory["yearOverYearPct"]=2.8;
  return doc;
}
JsonDocument outdoorFixture() {
  JsonDocument doc;
  JsonObject p = begin("daily-outdoor-fixture", "ok", doc);
  JsonObject weather = p["weather"].to<JsonObject>(); weather["status"] = "fresh"; addMeta(weather, "forecast");
  JsonObject current = weather["current"].to<JsonObject>();
  current["time"] = kAt; current["temperatureC"] = 12.0; current["apparentTemperatureC"] = nullptr;
  current["humidityPct"] = 55; current["windKmh"] = 4; current["windGustKmh"] = nullptr;
  current["precipitationPct"] = 10; current["uvIndex"] = nullptr;
  weather["hourly"].to<JsonArray>();JsonObject uv=weather["dailyUvMax"].to<JsonArray>().add<JsonObject>();uv["date"]="2026-12-24";uv["uvIndexMax"]=4.8;
  JsonObject wbgt = p["wbgt"].to<JsonObject>(); addMeta(wbgt, "observation");
  JsonObject observed = wbgt["observed"].to<JsonObject>(); observed["value"] = nullptr; observed["location"] = nullptr;
  observed["distanceKm"] = nullptr; addMeta(observed, "observation", "out_of_season");
  wbgt["forecast"].to<JsonArray>();
  JsonObject alert = p["alert"].to<JsonObject>(); alert["status"] = "unavailable"; alert["level"] = nullptr;
  alert["area"] = nullptr; alert["issuedAt"] = nullptr; alert["validUntil"] = nullptr; alert["sourceUrl"] = nullptr;
  addMeta(alert, "operator_status", "unavailable");
  return doc;
}
}

int main() {
  static_assert(sizeof(Railway) < 80 * 1024);
  static_assert(sizeof(FuelPrices) < 16 * 1024);
  static_assert(sizeof(CostOfLiving) < 64 * 1024);
  static_assert(sizeof(OutdoorConditions) < 64 * 1024);
  int64_t parsedNow = 0;
  assert(pixovue::ambient::isoEpoch(kAt, parsedNow) && parsedNow == kNow);

  auto transitDoc = transitFixture(); auto transitJson = json(transitDoc); Railway rail{};
  assert(decode(reinterpret_cast<const uint8_t*>(transitJson.data()), transitJson.size(), kNow, rail));
  assert(rail.coverageCount == 47 && rail.region.routeCount == 1 && rail.region.routes[0].status == Status::NormalReported);
  assert(rail.staticRegistry.available&&rail.staticRegistry.routeCount==607&&rail.region.pageCount==1);
  auto fuelDoc = fuelFixture(); auto fuelJson = json(fuelDoc); FuelPrices fuel{};
  assert(decode(reinterpret_cast<const uint8_t*>(fuelJson.data()), fuelJson.size(), kNow, fuel));
  assert(fuel.productCount == 1 && fuel.products[0].valueValid && fuel.products[0].value == 180.5 && fuel.comparisonCount == 47);
  auto costDoc = costFixture(); auto costJson = json(costDoc); CostOfLiving cost{};
  assert(decode(reinterpret_cast<const uint8_t*>(costJson.data()), costJson.size(), kNow, cost));
  assert(cost.cardCount == 1 && cost.cards[0].frequency == Frequency::Weekly && cost.cards[0].valueValid);
  assert(cost.selectedSeries.definitionValid&&cost.selectedSeries.count==1);
  assert(cost.cpiSeriesCount==1&&cost.cpiSeries[0].baseYear==2025&&cost.cpiSeries[0].yearOverYearValid&&std::abs(cost.cpiSeries[0].yearOverYearPct-2.8)<0.001);
  assert(cost.cpiHistoryCount==1&&cost.cpiHistory[0].yearOverYearValid&&std::abs(cost.cpiHistory[0].yearOverYearPct-2.8)<0.001);
  auto priorCpiDoc=costFixture();priorCpiDoc["payload"]["cpi"]["series"][0].remove("yearOverYearPct");priorCpiDoc["payload"]["cpi"]["history"][0].remove("yearOverYearPct");
  auto priorCpiJson=json(priorCpiDoc);assert(decode(reinterpret_cast<const uint8_t*>(priorCpiJson.data()),priorCpiJson.size(),kNow,cost));
  assert(cost.cpiSeries[0].valueValid&&!cost.cpiSeries[0].yearOverYearValid&&!cost.cpiHistory[0].yearOverYearValid);
  auto invalidCpiDoc=costFixture();invalidCpiDoc["payload"]["cpi"]["series"][0]["yearOverYearPct"]=1000.1;
  auto invalidCpiJson=json(invalidCpiDoc);assert(!decode(reinterpret_cast<const uint8_t*>(invalidCpiJson.data()),invalidCpiJson.size(),kNow,cost));
  auto dailyDoc=costFixture();dailyDoc["payload"]["cards"][0]["frequency"]="daily";auto dailyJson=json(dailyDoc);
  assert(decode(reinterpret_cast<const uint8_t*>(dailyJson.data()),dailyJson.size(),kNow,cost));assert(cost.cards[0].frequency==Frequency::Daily);
  auto outsideDoc = outdoorFixture(); auto outsideJson = json(outsideDoc); OutdoorConditions outside{};
  JsonDocument debugDoc;assert(!deserializeJson(debugDoc,outsideJson));auto debug=debugDoc["payload"].as<JsonObjectConst>();
  SourceMeta testMeta{};OutdoorPoint testPoint{};WbgtValue testWbgt{};OutdoorAlert testAlert{};
  assert(pixovue::dailydata::detail::sourceMeta(debug["weather"]["meta"],kNow,testMeta));
  assert(pixovue::dailydata::detail::outdoorPoint(debug["weather"]["current"],kNow,testPoint));
  assert(pixovue::dailydata::detail::sourceMeta(debug["wbgt"]["meta"],kNow,testMeta));
  assert(pixovue::dailydata::detail::sourceMeta(debug["wbgt"]["observed"]["meta"],kNow,testWbgt.meta));
  assert(pixovue::dailydata::detail::sourceMeta(debug["alert"]["meta"],kNow,testAlert.meta));
  assert(decode(reinterpret_cast<const uint8_t*>(outsideJson.data()), outsideJson.size(), kNow, outside));
  assert(outside.weather.currentValid && outside.weather.current.temperatureValid && !outside.wbgtObserved.valueValid);
  assert(outside.weather.dailyUvMaxCount==1&&outside.weather.dailyUvMax[0].uvIndexMaxValid);

  assert(outside.meta.version==1&&outside.locationAt==0&&!outside.location[0]);
  outsideDoc["payload"]["version"]=2;
  outsideDoc["payload"]["location"]["label"]="Synthetic locality";
  outsideDoc["payload"]["location"]["observed_at"]=kAt;
  outsideJson=json(outsideDoc);
  assert(decode(reinterpret_cast<const uint8_t*>(outsideJson.data()),outsideJson.size(),kNow,outside));
  assert(outside.meta.version==2&&outside.locationAt==kNow&&!std::strcmp(outside.location,"Synthetic locality"));
  outsideDoc["payload"]["location"]["observed_at"]="2026-02-31T00:00:00Z";
  outsideJson=json(outsideDoc);
  assert(decode(reinterpret_cast<const uint8_t*>(outsideJson.data()),outsideJson.size(),kNow,outside)&&outside.locationAt==0);
  outsideDoc["payload"]["location"].as<JsonObject>().remove("label");
  outsideJson=json(outsideDoc);
  assert(!decode(reinterpret_cast<const uint8_t*>(outsideJson.data()),outsideJson.size(),kNow,outside));
  fuelDoc["payload"]["version"]=2;
  fuelJson=json(fuelDoc);
  assert(!decode(reinterpret_cast<const uint8_t*>(fuelJson.data()),fuelJson.size(),kNow,fuel));

  // Reject malformed schema, non-null invalid values, oversized UTF-8 and impossible dates.
  auto badDoc = costFixture(); badDoc["payload"]["cards"][0]["frequency"] = "annual"; auto badJson = json(badDoc);
  assert(!decode(reinterpret_cast<const uint8_t*>(badJson.data()), badJson.size(), kNow, cost));
  badDoc = fuelFixture(); badDoc["payload"]["products"][0]["value"] = "missing"; badJson = json(badDoc);
  assert(!decode(reinterpret_cast<const uint8_t*>(badJson.data()), badJson.size(), kNow, fuel));
  badDoc = costFixture(); badDoc["payload"]["cards"][0]["periodEnd"] = "2026-02-31"; badJson = json(badDoc);
  assert(!decode(reinterpret_cast<const uint8_t*>(badJson.data()), badJson.size(), kNow, cost));
  std::string tooLongRoute;for(int i=0;i<33;++i)tooLongRoute+="路";
  badDoc = transitFixture(); badDoc["payload"]["region"]["routes"][0]["routeName"] = tooLongRoute; badJson = json(badDoc);
  assert(!decode(reinterpret_cast<const uint8_t*>(badJson.data()), badJson.size(), kNow, rail));

  JsonDocument unavailableDoc;
  auto unavailable = unavailableDoc.to<JsonObject>(); unavailable["source"] = "daily-outdoor-fixture";
  unavailable["observedAt"] = nullptr; unavailable["fetchedAt"] = kAt; unavailable["expiresAt"] = kExpiry;
  unavailable["status"] = "unavailable"; unavailable["payload"] = nullptr;
  auto unavailableJson = json(unavailableDoc);
  assert(decode(reinterpret_cast<const uint8_t*>(unavailableJson.data()), unavailableJson.size(), kNow, outside));
  assert(outside.meta.status == Status::Unavailable && outside.weather.hourCount == 0);
  std::cout << "daily scene decode: ok\n";
}
