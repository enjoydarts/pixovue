#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

#include <ArduinoJson.h>

#include "AmbientData.hpp"

// Fixed-capacity firmware DTOs matching server/src/providers/daily-life-contract.ts.
// Parsing, app integration and scene settings are deliberately left to the next phase.
namespace pixovue::dailydata {

inline constexpr size_t kRailNationalEvents = 8, kRailRegionRoutes = 10, kRailFavoriteEvents = 8;
inline constexpr size_t kPrefectureCoverage = 47, kFuelHistory = 52, kCostCards = 6, kCostHistory = 24;
inline constexpr size_t kCpiSeries = 6, kSelectedCostHistory = 52, kOutdoorHours = 24, kOutdoorWbgtForecast = 24;

enum class Status : uint8_t {
  Unknown, Fresh, Stale, Unavailable, Disabled, OutOfCoverage, OutOfSeason,
  NormalReported, DisruptionReported, NoReport
};
enum class Kind : uint8_t { Unknown, Observation, Estimate, Forecast, Schedule, OfficialStatistic, OperatorStatus };
enum class RailKind : uint8_t { Delay, Suspended, Cancelled, PartialService, Resumed, Other };
enum class FuelKind : uint8_t { Regular, Premium, Diesel, Kerosene };
enum class Frequency : uint8_t { Daily, Weekly, Monthly };

struct SourceMeta {
  char sourceId[65]{}, attribution[161]{}, revision[97]{}, reasonCode[49]{};
  Status status = Status::Unknown;
  Kind kind = Kind::Unknown;
  int64_t fetchedAt = 0, observedAt = 0, issuedAt = 0, validAt = 0;
  int64_t periodStart = 0, periodEnd = 0, expiresAt = 0;
  bool observedAtValid = false, issuedAtValid = false, validAtValid = false;
  bool periodStartValid = false, periodEndValid = false, expiresAtValid = false;
};
struct PayloadMeta {
  uint8_t version = 0;
  Status status = Status::Unknown;
  char attribution[161]{}, revision[97]{}, envelopeStatus[12]{};
  char envelopeSource[65]{};
  int64_t fetchedAt = 0, expiresAt = 0, observedAt = 0;
  bool observedAtValid = false;
  SourceMeta source{};
};

struct RailEvent {
  char canonicalRouteId[65]{}, routeName[97]{}, operatorName[97]{}, sourceId[65]{}, sourceEventId[65]{};
  char summary[161]{}, providerState[65]{}, section[97]{}, direction[65]{}, attribution[129]{};
  char revision[65]{}, originalSourceUrl[193]{};
  RailKind kind = RailKind::Other;
  Status status = Status::Unknown;
  int64_t issuedAt = 0, updatedAt = 0, validUntil = 0, lastFetchedAt = 0;
  bool issuedAtValid = false, updatedAtValid = false, validUntilValid = false;
};
struct RailCoverage {
  char prefectureCode[17]{}, prefectureLabel[65]{}, sourceId[65]{}, revision[65]{};
  uint32_t routeCount = 0, liveSupported = 0, liveFresh = 0;
  Status status = Status::Unknown;
  bool routeCountValid = false, liveSupportedValid = false, liveFreshValid = false;
};
struct RailRoute {
  char canonicalRouteId[65]{}, routeName[97]{}, operatorName[65]{}, categoryCode[33]{};
  Status status = Status::Unknown;
  int64_t lastFetchedAt = 0;
  RailEvent event{};
  bool eventValid = false;
  SourceMeta meta{};
};
struct RailRegion {
  char code[17]{}, label[65]{};
  RailRoute routes[kRailRegionRoutes]{};
  uint8_t routeCount = 0;
  uint32_t totalRoutes = 0, page = 0, pageCount = 0;
  bool totalRoutesValid = false;
  SourceMeta meta{};
};
struct StaticRailRegistry {
  char registryId[65]{}, baseDate[11]{}, boundaryBaseDate[11]{}, crs[49]{}, license[33]{};
  char attribution[161]{}, sourceUrls[8][193]{};
  int64_t generatedAt = 0;
  uint32_t version = 0, routeCount = 0, crossPrefectureRouteCount = 0;
  uint8_t sourceUrlCount = 0;
  bool available = false;
};
struct Railway {
  PayloadMeta meta{};
  RailEvent nationwide[kRailNationalEvents]{};
  uint8_t nationwideCount = 0;
  RailCoverage coverage[kPrefectureCoverage]{};
  uint8_t coverageCount = 0;
  SourceMeta nationwideMeta{};
  RailRegion region{};
  RailEvent favorites[kRailFavoriteEvents]{};
  uint8_t favoriteCount = 0;
  RailRoute favoriteRoutes[kRailFavoriteEvents]{};
  uint8_t favoriteRouteCount = 0;
  SourceMeta favoritesMeta{};
  StaticRailRegistry staticRegistry{};
};

struct FuelProduct {
  FuelKind product = FuelKind::Regular;
  char label[65]{}, unit[33]{};
  double value = 0;
  bool valueValid = false;
};
struct FuelHistoryPoint { int64_t periodEnd = 0; double value = 0; bool valueValid = false; };
struct FuelPrices {
  PayloadMeta meta{};
  char prefectureCode[17]{}, prefectureLabel[65]{};
  SourceMeta prefectureMeta{}, nationalMeta{};
  FuelProduct prefecture[4]{}, national[4]{}, products[4]{};
  uint8_t prefectureCount = 0, nationalCount = 0, productCount = 0;
  struct Comparison { char code[17]{}, label[65]{}; double value = 0; bool valueValid = false; };
  Comparison prefectureComparison[kPrefectureCoverage]{};
  uint8_t comparisonCount = 0;
  FuelKind comparisonProduct = FuelKind::Regular;
  FuelHistoryPoint history[kFuelHistory]{};
  uint8_t historyCount = 0;
};

struct CostPoint {
  int64_t periodStart = 0, periodEnd = 0;
  double value = 0, yearOverYearPct = 0;
  bool valueValid = false, yearOverYearValid = false;
};
struct PricePoint {
  char seriesId[65]{}, itemLabel[97]{}, geographyId[33]{}, geographyLabel[97]{}, unit[33]{}, surveyMethod[97]{};
  double value = 0, yearOverYearPct = 0;
  bool valueValid = false, yearOverYearValid = false, baseYearValid = false;
  Frequency frequency = Frequency::Weekly;
  uint16_t baseYear = 0;
  int64_t periodStart = 0, periodEnd = 0;
  SourceMeta meta{};
};
struct CostHistory { PricePoint definition{}; bool definitionValid = false; CostPoint points[kSelectedCostHistory]{}; uint8_t count = 0; };
struct CostOfLiving {
  PayloadMeta meta{};
  PricePoint cards[kCostCards]{};
  uint8_t cardCount = 0;
  CostHistory selectedSeries{};
  PricePoint cpiSeries[kCpiSeries]{};
  uint8_t cpiSeriesCount = 0;
  char cpiSelectedSeriesId[97]{};
  bool cpiSelectedSeriesValid = false;
  CostPoint cpiHistory[kCostHistory]{};
  uint8_t cpiHistoryCount = 0;
};

struct OutdoorPoint {
  int64_t time = 0;
  double temperatureC = 0, apparentTemperatureC = 0, humidityPct = 0;
  double windKmh = 0, windGustKmh = 0, precipitationPct = 0, uvIndex = 0;
  bool temperatureValid = false, apparentTemperatureValid = false, humidityValid = false;
  bool windValid = false, windGustValid = false, precipitationValid = false, uvIndexValid = false;
};
struct OutdoorWeather {
  Status status = Status::Unknown;
  OutdoorPoint current{};
  bool currentValid = false;
  OutdoorPoint hourly[kOutdoorHours]{};
  uint8_t hourCount = 0;
  struct DailyUv { char date[11]{}; double uvIndexMax=0; bool uvIndexMaxValid=false; } dailyUvMax[5]{};
  uint8_t dailyUvMaxCount = 0;
  SourceMeta meta{};
};
struct WbgtValue {
  double value = 0, distanceKm = 0;
  bool valueValid = false, distanceValid = false;
  char location[97]{};
  SourceMeta meta{};
};
struct WbgtForecast { int64_t time = 0; double value = 0; bool valueValid = false; SourceMeta meta{}; };
struct OutdoorAlert {
  Status status = Status::Unknown;
  char level[65]{}, area[97]{}, sourceUrl[193]{};
  int64_t issuedAt = 0, validUntil = 0;
  bool issuedAtValid = false, validUntilValid = false;
  SourceMeta meta{};
};
struct OutdoorConditions {
  PayloadMeta meta{};
  char location[97]{};
  int64_t locationAt = 0;
  OutdoorWeather weather{};
  WbgtValue wbgtObserved{};
  WbgtForecast wbgtForecast[kOutdoorWbgtForecast]{};
  uint8_t wbgtForecastCount = 0;
  SourceMeta wbgtMeta{};
  OutdoorAlert alert{};
};

inline bool usable(const SourceMeta& meta, int64_t now) {
  return meta.status == Status::Fresh && meta.fetchedAt > 0 && meta.fetchedAt <= now &&
         (!meta.expiresAtValid || meta.expiresAt >= now);
}
inline bool eventCanPrioritize(const RailEvent& event, int64_t now) {
  return event.kind != RailKind::Resumed && event.status == Status::Fresh && event.issuedAtValid &&
         event.issuedAt <= now && (!event.validUntilValid || event.validUntil >= now);
}

namespace detail {
inline bool copy(JsonVariantConst value, char* output, size_t capacity, size_t maxBytes, bool required = true) {
  if (value.isNull()) { if (capacity) output[0] = '\0'; return !required; }
  if (!value.is<const char*>() || !capacity) return false;
  const char* raw = value.as<const char*>();
  const size_t length = std::strlen(raw);
  if (length > maxBytes || length >= capacity || (required && !length) || !ambient::utf8(raw, length)) return false;
  return ambient::copyText(value, output, capacity, required);
}
inline bool enumStatus(const char* value, Status& output) {
  static constexpr const char* values[] = {"unknown", "fresh", "stale", "unavailable", "disabled", "out_of_coverage",
      "out_of_season", "normal_reported", "disruption_reported", "no_report"};
  for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
    if (!std::strcmp(value, values[i])) { output = static_cast<Status>(i); return true; }
  return false;
}
inline bool enumKind(const char* value, Kind& output) {
  static constexpr const char* values[] = {"unknown", "observation", "estimate", "forecast", "schedule", "official_statistic", "operator_status"};
  for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
    if (!std::strcmp(value, values[i])) { output = static_cast<Kind>(i); return true; }
  return false;
}
inline bool dailyStatus(JsonVariantConst value, Status& output) {
  if (!value.is<const char*>()) return false;
  return enumStatus(value.as<const char*>(), output);
}
inline bool isoDateText(const char* raw,int64_t& output);
inline bool isoDate(JsonVariantConst value, int64_t& output, bool required = true);
inline bool utc(JsonVariantConst value, int64_t now, int64_t& output, bool required = false, int64_t futureSec = 0) {
  if (value.isNull()) { output = 0; return !required; }
  if (!value.is<const char*>()) return false;
  const char* raw = value.as<const char*>();
  if (std::strlen(raw) != 20 || raw[19] != 'Z' || !ambient::isoEpoch(raw, output)) return false;
  char date[11]{};std::memcpy(date,raw,10);int64_t day=0;if(!isoDateText(date,day))return false;
  return output <= now + futureSec;
}
inline bool isoDate(JsonVariantConst value, int64_t& output, bool required) {
  if (value.isNull()) { output = 0; return !required; }
  if (!value.is<const char*>()) return false;
  return isoDateText(value.as<const char*>(),output);
}
inline bool isoDateText(const char* raw,int64_t& output){
  if (std::strlen(raw) != 10 || raw[4] != '-' || raw[7] != '-') return false;
  int year = 0, month = 0, day = 0;
  if (std::sscanf(raw, "%4d-%2d-%2d", &year, &month, &day) != 3 || year < 1900 || year > 2200 || month < 1 || month > 12) return false;
  const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  static constexpr int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  const int maxDay = days[month - 1] + (month == 2 && leap ? 1 : 0);
  if (day < 1 || day > maxDay) return false;
  char instant[21]{};
  std::memcpy(instant, raw, 10);
  std::memcpy(instant + 10, "T00:00:00Z", 10);
  return ambient::isoEpoch(instant, output);
}
inline bool nullableNumber(JsonVariantConst value, double minimum, double maximum, double& output, bool& valid) {
  if (value.isNull()) { output = 0; valid = false; return true; }
  valid = ambient::finiteNumber(value, minimum, maximum, output);
  return valid;
}
inline bool sourceMeta(JsonVariantConst value, int64_t now, SourceMeta& out) {
  if (!value.is<JsonObjectConst>()) return false;
  auto row = value.as<JsonObjectConst>();
  SourceMeta parsed{};
  const char* status = row["status"] | static_cast<const char*>(nullptr);
  const char* kind = row["kind"] | static_cast<const char*>(nullptr);
  if (!status || !kind || !enumStatus(status, parsed.status) || !enumKind(kind, parsed.kind) ||
      !copy(row["sourceId"], parsed.sourceId, sizeof(parsed.sourceId), 64) ||
      !copy(row["attribution"], parsed.attribution, sizeof(parsed.attribution), 160) ||
      !copy(row["revision"], parsed.revision, sizeof(parsed.revision), 96) ||
      !utc(row["fetchedAt"], now, parsed.fetchedAt, true, 0) ||
      !utc(row["observedAt"], now, parsed.observedAt) || !utc(row["issuedAt"], now, parsed.issuedAt) ||
      !utc(row["validAt"], now, parsed.validAt, false, 96 * 3600) ||
      !utc(row["expiresAt"], now, parsed.expiresAt, false, 96 * 3600) ||
      !isoDate(row["periodStart"], parsed.periodStart, false) || !isoDate(row["periodEnd"], parsed.periodEnd, false) ||
      !copy(row["reasonCode"], parsed.reasonCode, sizeof(parsed.reasonCode), 48, false)) return false;
  parsed.observedAtValid = !row["observedAt"].isNull();
  parsed.issuedAtValid = !row["issuedAt"].isNull();
  parsed.validAtValid = !row["validAt"].isNull();
  parsed.periodStartValid = !row["periodStart"].isNull();
  parsed.periodEndValid = !row["periodEnd"].isNull();
  parsed.expiresAtValid = !row["expiresAt"].isNull();
  if (parsed.expiresAtValid && parsed.expiresAt < parsed.fetchedAt) return false;
  if(parsed.status==Status::Fresh&&parsed.expiresAtValid&&parsed.expiresAt<now)return false;
  out = parsed;
  return true;
}
inline bool envelope(JsonObjectConst root, int64_t now, PayloadMeta& out, JsonObjectConst& payload, uint8_t maxVersion) {
  PayloadMeta parsed{};
  const char* availability = root["status"] | static_cast<const char*>(nullptr);
  if (!availability || (std::strcmp(availability,"ok") && std::strcmp(availability,"partial") &&
      std::strcmp(availability,"stale") && std::strcmp(availability,"unavailable")) ||
      !copy(root["source"], parsed.envelopeSource, sizeof(parsed.envelopeSource), 64) ||
      !utc(root["fetchedAt"], now, parsed.fetchedAt, true, 0) ||
      !utc(root["expiresAt"], now, parsed.expiresAt, true, 96 * 3600) ||
      !utc(root["observedAt"], now, parsed.observedAt, false) || parsed.expiresAt < parsed.fetchedAt) return false;
  if(!copy(root["status"],parsed.envelopeStatus,sizeof(parsed.envelopeStatus),11))return false;
  parsed.observedAtValid = !root["observedAt"].isNull();
  if (!std::strcmp(availability, "unavailable")) {
    if (!root["payload"].isNull()) return false;
    parsed.status = Status::Unavailable;
    out = parsed;
    payload = JsonObjectConst{};
    return true;
  }
  payload = root["payload"].as<JsonObjectConst>();
  const auto version = payload["version"] | uint8_t(0);
  if (payload.isNull() || !payload["version"].is<uint8_t>() || version < 1 || version > maxVersion ||
      !dailyStatus(payload["status"], parsed.status) ||
      !copy(payload["attribution"], parsed.attribution, sizeof(parsed.attribution), 160) ||
      !copy(payload["revision"], parsed.revision, sizeof(parsed.revision), 96) ||
      !sourceMeta(payload["meta"], now, parsed.source)) return false;
  parsed.version = version;
  out = parsed;
  return true;
}
inline bool sourceUrl(JsonVariantConst value, char* output, size_t capacity) {
  if (value.isNull()) { output[0] = '\0'; return true; }
  if (!copy(value, output, capacity, 192)) return false;
  return !std::strncmp(output, "https://", 8) && !std::strchr(output, '@');
}
inline bool railKind(JsonVariantConst value, RailKind& output) {
  if (!value.is<const char*>()) return false;
  static constexpr const char* names[] = {"delay","suspended","cancelled","partial_service","resumed","other"};
  for (unsigned i=0;i<6;++i) if (!std::strcmp(value.as<const char*>(), names[i])) { output=static_cast<RailKind>(i); return true; }
  return false;
}
inline bool fuelKind(JsonVariantConst value, FuelKind& output) {
  if (!value.is<const char*>()) return false;
  static constexpr const char* names[] = {"regular","premium","diesel","kerosene"};
  for (unsigned i=0;i<4;++i) if (!std::strcmp(value.as<const char*>(), names[i])) { output=static_cast<FuelKind>(i); return true; }
  return false;
}
inline bool pricePoint(JsonVariantConst value, int64_t now, PricePoint& output) {
  if (!value.is<JsonObjectConst>()) return false;
  auto row=value.as<JsonObjectConst>(); PricePoint p{};
  const char* frequency=row["frequency"] | static_cast<const char*>(nullptr);
  if (!frequency || (std::strcmp(frequency,"daily") && std::strcmp(frequency,"weekly") && std::strcmp(frequency,"monthly")) ||
      !copy(row["seriesId"],p.seriesId,sizeof(p.seriesId),96) || !copy(row["itemLabel"],p.itemLabel,sizeof(p.itemLabel),64) ||
      !copy(row["geographyId"],p.geographyId,sizeof(p.geographyId),48) || !copy(row["geographyLabel"],p.geographyLabel,sizeof(p.geographyLabel),64) ||
      !copy(row["unit"],p.unit,sizeof(p.unit),24) || !copy(row["surveyMethod"],p.surveyMethod,sizeof(p.surveyMethod),64) ||
      !isoDate(row["periodStart"],p.periodStart) || !isoDate(row["periodEnd"],p.periodEnd) || p.periodEnd < p.periodStart ||
      !sourceMeta(row["meta"],now,p.meta)) return false;
  p.frequency=!std::strcmp(frequency,"daily")?Frequency::Daily:!std::strcmp(frequency,"weekly")?Frequency::Weekly:Frequency::Monthly;
  if(!row["baseYear"].isNull()) {if(!row["baseYear"].is<uint16_t>()||row["baseYear"].as<uint16_t>()<1900||row["baseYear"].as<uint16_t>()>2200)return false;p.baseYear=row["baseYear"].as<uint16_t>();p.baseYearValid=true;}
  if(!nullableNumber(row["value"],0,1e9,p.value,p.valueValid))return false;
  if(!row["yearOverYearPct"].isNull()&&!nullableNumber(row["yearOverYearPct"],-1000,1000,p.yearOverYearPct,p.yearOverYearValid))return false;
  output=p; return true;
}
inline bool event(JsonVariantConst value, int64_t now, RailEvent& output) {
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();RailEvent p{};
  if(!copy(row["canonicalRouteId"],p.canonicalRouteId,sizeof(p.canonicalRouteId),64)||
     !copy(row["routeName"],p.routeName,sizeof(p.routeName),96)||!copy(row["operatorName"],p.operatorName,sizeof(p.operatorName),64)||
     !copy(row["sourceId"],p.sourceId,sizeof(p.sourceId),64)||!copy(row["sourceEventId"],p.sourceEventId,sizeof(p.sourceEventId),64)||
     !copy(row["summary"],p.summary,sizeof(p.summary),160)||!copy(row["providerState"],p.providerState,sizeof(p.providerState),48)||
     !copy(row["section"],p.section,sizeof(p.section),96,false)||!copy(row["direction"],p.direction,sizeof(p.direction),48,false)||
     !railKind(row["kind"],p.kind)||!utc(row["issuedAt"],now,p.issuedAt,false)||!utc(row["updatedAt"],now,p.updatedAt,false)||
     !utc(row["validUntil"],now,p.validUntil,false,96*3600)||!utc(row["lastFetchedAt"],now,p.lastFetchedAt,true,0)||
     !copy(row["revision"],p.revision,sizeof(p.revision),96)||!dailyStatus(row["status"],p.status)||
     !copy(row["attribution"],p.attribution,sizeof(p.attribution),160)||!sourceUrl(row["originalSourceUrl"],p.originalSourceUrl,sizeof(p.originalSourceUrl)))return false;
  p.issuedAtValid=!row["issuedAt"].isNull();p.updatedAtValid=!row["updatedAt"].isNull();p.validUntilValid=!row["validUntil"].isNull();
  output=p;return true;
}
inline bool railCoverage(JsonVariantConst value, RailCoverage& output) {
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();RailCoverage p{};
  if(!copy(row["prefectureCode"],p.prefectureCode,sizeof(p.prefectureCode),16)||!copy(row["prefectureLabel"],p.prefectureLabel,sizeof(p.prefectureLabel),32)||
     !copy(row["sourceId"],p.sourceId,sizeof(p.sourceId),64)||!copy(row["revision"],p.revision,sizeof(p.revision),96)||!dailyStatus(row["status"],p.status))return false;
  auto count=[&](const char* key,uint32_t& out,bool& valid){auto v=row[key];if(v.isNull()){valid=false;return true;}if(!v.is<uint32_t>()||v.as<uint32_t>()>100000)return false;out=v.as<uint32_t>();valid=true;return true;};
  if(!count("routeCount",p.routeCount,p.routeCountValid)||!count("liveSupported",p.liveSupported,p.liveSupportedValid)||!count("liveFresh",p.liveFresh,p.liveFreshValid)||
     (p.routeCountValid&&p.liveSupportedValid&&p.liveSupported>p.routeCount)||(p.liveSupportedValid&&p.liveFreshValid&&p.liveFresh>p.liveSupported))return false;
  output=p;return true;
}
inline bool railRoute(JsonVariantConst value,int64_t now,RailRoute& output){
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();RailRoute p{};
  if(!copy(row["canonicalRouteId"],p.canonicalRouteId,sizeof(p.canonicalRouteId),64)||!copy(row["routeName"],p.routeName,sizeof(p.routeName),96)||
     !copy(row["operatorName"],p.operatorName,sizeof(p.operatorName),64)||!copy(row["categoryCode"],p.categoryCode,sizeof(p.categoryCode),16)||
     !dailyStatus(row["status"],p.status)||!sourceMeta(row["meta"],now,p.meta))return false;
  if(!row["event"].isNull()){if(!event(row["event"],now,p.event))return false;p.eventValid=true;}
  p.lastFetchedAt=p.meta.fetchedAt;output=p;return true;
}
inline bool fuelProduct(JsonVariantConst value,FuelProduct& output){
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();FuelProduct p{};
  if(!fuelKind(row["product"],p.product)||!copy(row["label"],p.label,sizeof(p.label),32)||!copy(row["unit"],p.unit,sizeof(p.unit),16))return false;
  const double lo=!std::strcmp(p.unit,"円/18L")?300:20,hi=!std::strcmp(p.unit,"円/18L")?10000:500;
  if(std::strcmp(p.unit,"円/L")&&std::strcmp(p.unit,"円/18L"))return false;
  if(!nullableNumber(row["value"],lo,hi,p.value,p.valueValid))return false;
  output=p;return true;
}
inline bool outdoorPoint(JsonVariantConst value,int64_t now,OutdoorPoint& output){
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();OutdoorPoint p{};
  if(!utc(row["time"],now,p.time,true,96*3600)||!nullableNumber(row["temperatureC"],-100,70,p.temperatureC,p.temperatureValid)||
     !nullableNumber(row["apparentTemperatureC"],-120,80,p.apparentTemperatureC,p.apparentTemperatureValid)||!nullableNumber(row["humidityPct"],0,100,p.humidityPct,p.humidityValid)||
     !nullableNumber(row["windKmh"],0,500,p.windKmh,p.windValid)||!nullableNumber(row["windGustKmh"],0,600,p.windGustKmh,p.windGustValid)||
     !nullableNumber(row["precipitationPct"],0,100,p.precipitationPct,p.precipitationValid)||!nullableNumber(row["uvIndex"],0,50,p.uvIndex,p.uvIndexValid))return false;
  output=p;return true;
}
inline bool dailyStatusOnly(const char* status){return status&&(!std::strcmp(status,"fresh")||!std::strcmp(status,"stale")||!std::strcmp(status,"unavailable")||!std::strcmp(status,"disabled")||!std::strcmp(status,"out_of_coverage")||!std::strcmp(status,"out_of_season")||!std::strcmp(status,"unknown"));}
} // namespace detail

namespace detail {
template <typename Output, typename ReadPayload>
inline bool decodeEnvelope(const uint8_t* bytes,size_t length,int64_t now,Output& output,ReadPayload readPayload,uint8_t maxVersion=1){
  // Output is supplied by its owner (firmware integration will allocate it in PSRAM).
  // Zero in place to avoid a 10–52 KB temporary or copy on the task stack.
  output.~Output();
  ::new (static_cast<void*>(&output)) Output{};
  if(!bytes||!length||length>30000||now<=0)return false;
  JsonDocument document;
  if(deserializeJson(document,bytes,length,DeserializationOption::NestingLimit(12)))return false;
  if(!document.is<JsonObjectConst>())return false;
  PayloadMeta meta{};JsonObjectConst payload{};
  if(!envelope(document.as<JsonObjectConst>(),now,meta,payload,maxVersion))return false;
  output.meta=meta;
  if(meta.status==Status::Unavailable)return true;
  if(!readPayload(payload,output,now)){
    output.~Output();
    ::new (static_cast<void*>(&output)) Output{};
    return false;
  }
  return true;
}
inline bool payloadHeader(JsonObjectConst payload,const PayloadMeta& meta){
  return payload["version"].is<uint8_t>()&&payload["version"].as<uint8_t>()==1&&meta.version==1;
}
inline bool readArrayCount(JsonVariantConst value,size_t maximum,size_t& count){
  if(!value.is<JsonArrayConst>())return false;
  auto array=value.as<JsonArrayConst>();if(array.size()>maximum)return false;count=array.size();return true;
}
inline bool prefectureCode(const char* code){if(!code||std::strlen(code)!=2||code[0]<'0'||code[0]>'4'||code[1]<'0'||code[1]>'9')return false;const int value=(code[0]-'0')*10+code[1]-'0';return value>=1&&value<=47;}
inline bool railEvent(JsonVariantConst value,int64_t now,RailEvent& output){return event(value,now,output);}
inline bool railCoverageRow(JsonVariantConst value,RailCoverage& output){return railCoverage(value,output);}
inline bool railRouteRow(JsonVariantConst value,int64_t now,RailRoute& output){return railRoute(value,now,output);}
inline bool fuelPoint(JsonVariantConst value,FuelHistoryPoint& output){
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();FuelHistoryPoint p{};
  if(!isoDate(row["periodEnd"],p.periodEnd)||!nullableNumber(row["value"],20,10000,p.value,p.valueValid))return false;
  output=p;return true;
}
inline bool timedWbgt(JsonVariantConst value,int64_t now,WbgtForecast& output){
  if(!value.is<JsonObjectConst>())return false;
  auto row=value.as<JsonObjectConst>();WbgtForecast p{};
  if(!utc(row["time"],now,p.time,true,96*3600)||!nullableNumber(row["value"],0,50,p.value,p.valueValid)||!sourceMeta(row["meta"],now,p.meta))return false;
  output=p;return true;
}
inline bool priceArray(JsonVariantConst value,size_t max,int64_t now,PricePoint* output,uint8_t& count){
  size_t n=0;if(!readArrayCount(value,max,n))return false;
  int64_t previous=0;for(size_t i=0;i<n;++i){if(!pricePoint(value[i],now,output[i]))return false;
    if(previous&&output[i].periodEnd<previous)return false;
    previous=output[i].periodEnd;}
  count=static_cast<uint8_t>(n);return true;
}
inline bool compactHistory(JsonVariantConst value,size_t max,CostPoint* output,uint8_t& count){
  size_t n=0;if(!readArrayCount(value,max,n))return false;int64_t previous=0;
  for(size_t i=0;i<n;++i){auto row=value[i];CostPoint point{};
    if(!row.is<JsonObjectConst>()||!isoDate(row["periodEnd"],point.periodEnd)||!nullableNumber(row["value"],0,1e9,point.value,point.valueValid)||
       (!row["yearOverYearPct"].isNull()&&!nullableNumber(row["yearOverYearPct"],-1000,1000,point.yearOverYearPct,point.yearOverYearValid))||
       (previous&&point.periodEnd<=previous))return false;
    previous=point.periodEnd;output[i]=point;
  }
  count=static_cast<uint8_t>(n);return true;
}
} // namespace detail

inline bool decode(const uint8_t* bytes,size_t length,int64_t now,Railway& output){
  return detail::decodeEnvelope(bytes,length,now,output,[](JsonObjectConst payload,Railway& out,int64_t time){
    if(!detail::payloadHeader(payload,out.meta)||!detail::dailyStatus(payload["status"],out.meta.status)||
       !detail::copy(payload["attribution"],out.meta.attribution,sizeof(out.meta.attribution),160)||
       !detail::copy(payload["revision"],out.meta.revision,sizeof(out.meta.revision),96)||
       !detail::sourceMeta(payload["meta"],time,out.meta.source))return false;
    auto nationwide=payload["nationwide"].as<JsonObjectConst>(),region=payload["region"].as<JsonObjectConst>();
    if(nationwide.isNull()||region.isNull()||!detail::sourceMeta(nationwide["meta"],time,out.nationwideMeta)||
       !detail::sourceMeta(region["meta"],time,out.region.meta)||!detail::sourceMeta(payload["favoritesMeta"],time,out.favoritesMeta))return false;
    size_t n=0;if(!detail::readArrayCount(nationwide["events"],kRailNationalEvents,n))return false;
    out.nationwideCount=static_cast<uint8_t>(n);for(size_t i=0;i<n;++i)if(!detail::railEvent(nationwide["events"][i],time,out.nationwide[i]))return false;
    if(!detail::readArrayCount(nationwide["coverage"],kPrefectureCoverage,n)||n!=kPrefectureCoverage)return false;
    out.coverageCount=static_cast<uint8_t>(n);bool seen[47]{};
    for(size_t i=0;i<n;++i){auto item=nationwide["coverage"][i];if(!detail::railCoverageRow(item,out.coverage[i]))return false;
      const char* code=out.coverage[i].prefectureCode;if(!detail::prefectureCode(code))return false;const int index=(code[0]-'0')*10+(code[1]-'0');if(seen[index-1])return false;seen[index-1]=true;}
    if(!detail::copy(region["code"],out.region.code,sizeof(out.region.code),16,false)||!detail::copy(region["label"],out.region.label,sizeof(out.region.label),32,false))return false;
    if(!region["page"].is<uint32_t>()||region["page"].as<uint32_t>()>100000||!region["pageCount"].is<uint32_t>()||region["pageCount"].as<uint32_t>()>10000)return false;
    out.region.page=region["page"].as<uint32_t>();out.region.pageCount=region["pageCount"].as<uint32_t>();
    if(!region["totalRoutes"].isNull()){if(!region["totalRoutes"].is<uint32_t>()||region["totalRoutes"].as<uint32_t>()>100000)return false;out.region.totalRoutes=region["totalRoutes"].as<uint32_t>();out.region.totalRoutesValid=true;}
    if(!detail::readArrayCount(region["routes"],kRailRegionRoutes,n))return false;
    out.region.routeCount=static_cast<uint8_t>(n);
    for(size_t i=0;i<n;++i)if(!detail::railRouteRow(region["routes"][i],time,out.region.routes[i]))return false;
    if(!detail::readArrayCount(payload["favoriteRoutes"],kRailFavoriteEvents,n))return false;
    out.favoriteRouteCount=static_cast<uint8_t>(n);
    for(size_t i=0;i<n;++i)if(!detail::railRouteRow(payload["favoriteRoutes"][i],time,out.favoriteRoutes[i]))return false;
    if(!detail::readArrayCount(payload["favoriteEvents"],kRailFavoriteEvents,n))return false;
    out.favoriteCount=static_cast<uint8_t>(n);
    for(size_t i=0;i<n;++i)if(!detail::railEvent(payload["favoriteEvents"][i],time,out.favorites[i]))return false;
    auto registry=payload["staticRegistry"];
    if(!registry.is<JsonObjectConst>())return false;
    {
      auto row=registry.as<JsonObjectConst>();auto& r=out.staticRegistry;
      if(!detail::copy(row["registryId"],r.registryId,sizeof(r.registryId),64)||!row["version"].is<uint32_t>()||row["version"].as<uint32_t>()<1||
         !detail::copy(row["baseDate"],r.baseDate,sizeof(r.baseDate),10)||!detail::copy(row["boundaryBaseDate"],r.boundaryBaseDate,sizeof(r.boundaryBaseDate),10)||
         !detail::copy(row["crs"],r.crs,sizeof(r.crs),48)||!detail::copy(row["license"],r.license,sizeof(r.license),32)||
         !detail::copy(row["attribution"],r.attribution,sizeof(r.attribution),160)||!detail::utc(row["generatedAt"],time,r.generatedAt,true,0)||
         !row["routeCount"].is<uint32_t>()||row["routeCount"].as<uint32_t>()>100000||
         !row["crossPrefectureRouteCount"].is<uint32_t>()||row["crossPrefectureRouteCount"].as<uint32_t>()>row["routeCount"].as<uint32_t>())return false;
      int64_t baseEpoch=0,boundaryEpoch=0;if(!detail::isoDate(row["baseDate"],baseEpoch)||!detail::isoDate(row["boundaryBaseDate"],boundaryEpoch))return false;
      r.version=row["version"].as<uint32_t>();r.routeCount=row["routeCount"].as<uint32_t>();r.crossPrefectureRouteCount=row["crossPrefectureRouteCount"].as<uint32_t>();
      size_t urls=0;if(!detail::readArrayCount(row["sourceUrls"],8,urls)||urls==0)return false;r.sourceUrlCount=static_cast<uint8_t>(urls);
      for(size_t i=0;i<urls;++i)if(!detail::sourceUrl(row["sourceUrls"][i],r.sourceUrls[i],sizeof(r.sourceUrls[i])))return false;
      r.available=true;
    }
    return true;
  });
}

inline bool decode(const uint8_t* bytes,size_t length,int64_t now,FuelPrices& output){
  return detail::decodeEnvelope(bytes,length,now,output,[](JsonObjectConst payload,FuelPrices& out,int64_t time){
    if(!detail::payloadHeader(payload,out.meta)||!detail::dailyStatus(payload["status"],out.meta.status)||
       !detail::copy(payload["attribution"],out.meta.attribution,sizeof(out.meta.attribution),160)||!detail::copy(payload["revision"],out.meta.revision,sizeof(out.meta.revision),96)||
       !detail::sourceMeta(payload["meta"],time,out.meta.source))return false;
    auto prefecture=payload["prefecture"].as<JsonObjectConst>(),national=payload["national"].as<JsonObjectConst>();
    if(prefecture.isNull()||national.isNull()||!detail::copy(prefecture["code"],out.prefectureCode,sizeof(out.prefectureCode),16,false)||
       !detail::copy(prefecture["label"],out.prefectureLabel,sizeof(out.prefectureLabel),32,false)||
       !detail::sourceMeta(prefecture["meta"],time,out.prefectureMeta)||!detail::sourceMeta(national["meta"],time,out.nationalMeta))return false;
    auto readProducts=[&](JsonVariantConst array,FuelProduct* dest,uint8_t& count){size_t n=0;if(!detail::readArrayCount(array,4,n))return false;bool seen[4]{};
      for(size_t i=0;i<n;++i){if(!detail::fuelProduct(array[i],dest[i]))return false;auto id=static_cast<unsigned>(dest[i].product);if(id>=4||seen[id])return false;seen[id]=true;}count=static_cast<uint8_t>(n);return true;};
    if(!readProducts(national["products"],out.national,out.nationalCount)||!readProducts(payload["products"],out.products,out.productCount))return false;
    auto rawProduct=payload["comparisonProduct"]|static_cast<const char*>(nullptr);
    if(!rawProduct)return false;
    JsonVariantConst productVariant=payload["comparisonProduct"];
    if(!detail::fuelKind(productVariant,out.comparisonProduct))return false;
    size_t n=0;if(!detail::readArrayCount(payload["prefectureComparison"],kPrefectureCoverage,n))return false;out.comparisonCount=static_cast<uint8_t>(n);
    bool seen[48]{};for(size_t i=0;i<n;++i){auto row=payload["prefectureComparison"][i];auto& p=out.prefectureComparison[i];
      if(!row.is<JsonObjectConst>()||!detail::copy(row["code"],p.code,sizeof(p.code),2)||!detail::prefectureCode(p.code)||
         !detail::copy(row["label"],p.label,sizeof(p.label),32)||!detail::nullableNumber(row["value"],20,10000,p.value,p.valueValid))return false;
      int index=(p.code[0]-'0')*10+(p.code[1]-'0');if(index<1||index>47||seen[index])return false;seen[index]=true;}
    if(!detail::readArrayCount(payload["history"],kFuelHistory,n))return false;
    out.historyCount=static_cast<uint8_t>(n);
    int64_t previous=0;for(size_t i=0;i<n;++i){if(!detail::fuelPoint(payload["history"][i],out.history[i])||out.history[i].periodEnd<=previous)return false;previous=out.history[i].periodEnd;}
    return true;
  });
}

inline bool decode(const uint8_t* bytes,size_t length,int64_t now,CostOfLiving& output){
  return detail::decodeEnvelope(bytes,length,now,output,[](JsonObjectConst payload,CostOfLiving& out,int64_t time){
    if(!detail::payloadHeader(payload,out.meta)||!detail::dailyStatus(payload["status"],out.meta.status)||
       !detail::copy(payload["attribution"],out.meta.attribution,sizeof(out.meta.attribution),160)||!detail::copy(payload["revision"],out.meta.revision,sizeof(out.meta.revision),96)||
       !detail::sourceMeta(payload["meta"],time,out.meta.source))return false;
    if(!detail::priceArray(payload["cards"],kCostCards,time,out.cards,out.cardCount))return false;
    auto selected=payload["selectedSeries"];
    if(!selected.isNull()){
      if(!selected.is<JsonObjectConst>()||!detail::pricePoint(selected["definition"],time,out.selectedSeries.definition)||
         !detail::compactHistory(selected["history"],kSelectedCostHistory,out.selectedSeries.points,out.selectedSeries.count))return false;
      out.selectedSeries.definitionValid=true;
    }
    auto cpi=payload["cpi"].as<JsonObjectConst>();if(cpi.isNull()||!detail::priceArray(cpi["series"],kCpiSeries,time,out.cpiSeries,out.cpiSeriesCount)||
       !detail::compactHistory(cpi["history"],kCostHistory,out.cpiHistory,out.cpiHistoryCount))return false;
    if(!detail::copy(cpi["selectedSeriesId"],out.cpiSelectedSeriesId,sizeof(out.cpiSelectedSeriesId),96,false))return false;
    if(out.cpiSelectedSeriesId[0]){bool found=false;for(size_t i=0;i<out.cpiSeriesCount;++i)found|=!std::strcmp(out.cpiSeries[i].seriesId,out.cpiSelectedSeriesId);if(!found)return false;out.cpiSelectedSeriesValid=true;}
    return true;
  });
}

inline bool decode(const uint8_t* bytes,size_t length,int64_t now,OutdoorConditions& output){
  return detail::decodeEnvelope(bytes,length,now,output,[](JsonObjectConst payload,OutdoorConditions& out,int64_t time){
    if(!detail::dailyStatus(payload["status"],out.meta.status)||
       !detail::copy(payload["attribution"],out.meta.attribution,sizeof(out.meta.attribution),160)||!detail::copy(payload["revision"],out.meta.revision,sizeof(out.meta.revision),96)||
       !detail::sourceMeta(payload["meta"],time,out.meta.source))return false;
    if(out.meta.version==2){
      auto location=payload["location"].as<JsonObjectConst>();
      if(location.isNull()||location["observed_at"].isUnbound()||
         location["label"].isUnbound()||
         !detail::copy(location["label"],out.location,sizeof(out.location),96,false))return false;
      int64_t locationAt=0;
      if(detail::utc(location["observed_at"],time,locationAt,true)&&locationAt>0)out.locationAt=locationAt;
    }
    auto weather=payload["weather"].as<JsonObjectConst>(),wbgt=payload["wbgt"].as<JsonObjectConst>(),alert=payload["alert"].as<JsonObjectConst>();
    if(weather.isNull()||wbgt.isNull()||alert.isNull()||!detail::dailyStatus(weather["status"],out.weather.status)||!detail::sourceMeta(weather["meta"],time,out.weather.meta))return false;
    if(weather["current"].isNull())out.weather.currentValid=false;else{if(!detail::outdoorPoint(weather["current"],time,out.weather.current))return false;out.weather.currentValid=true;}
    size_t n=0;if(!detail::readArrayCount(weather["hourly"],kOutdoorHours,n))return false;out.weather.hourCount=static_cast<uint8_t>(n);
    for(size_t i=0;i<n;++i){if(!detail::outdoorPoint(weather["hourly"][i],time,out.weather.hourly[i])||(i&&out.weather.hourly[i].time<=out.weather.hourly[i-1].time))return false;}
    if(!weather["dailyUvMax"].isNull()){
      if(!detail::readArrayCount(weather["dailyUvMax"],5,n))return false;
      out.weather.dailyUvMaxCount=static_cast<uint8_t>(n);
      for(size_t i=0;i<n;++i){auto row=weather["dailyUvMax"][i];auto& uv=out.weather.dailyUvMax[i];int64_t dateEpoch=0;if(!row.is<JsonObjectConst>()||!detail::isoDate(row["date"],dateEpoch,true)||!detail::copy(row["date"],uv.date,sizeof(uv.date),10)||
          !detail::nullableNumber(row["uvIndexMax"],0,50,uv.uvIndexMax,uv.uvIndexMaxValid)||(i&&std::strcmp(out.weather.dailyUvMax[i-1].date,uv.date)>=0))return false;}
    }
    auto observed=wbgt["observed"].as<JsonObjectConst>();if(observed.isNull()||!detail::sourceMeta(wbgt["meta"],time,out.wbgtMeta)||!detail::sourceMeta(observed["meta"],time,out.wbgtObserved.meta)||
       !detail::copy(observed["location"],out.wbgtObserved.location,sizeof(out.wbgtObserved.location),64,false)||!detail::nullableNumber(observed["value"],0,50,out.wbgtObserved.value,out.wbgtObserved.valueValid)||
       !detail::nullableNumber(observed["distanceKm"],0,100,out.wbgtObserved.distanceKm,out.wbgtObserved.distanceValid))return false;
    if(!detail::readArrayCount(wbgt["forecast"],kOutdoorWbgtForecast,n))return false;
    out.wbgtForecastCount=static_cast<uint8_t>(n);
    for(size_t i=0;i<n;++i)if(!detail::timedWbgt(wbgt["forecast"][i],time,out.wbgtForecast[i])||(i&&out.wbgtForecast[i].time<=out.wbgtForecast[i-1].time))return false;
    if(!detail::dailyStatus(alert["status"],out.alert.status)||!detail::sourceMeta(alert["meta"],time,out.alert.meta)||
       !detail::copy(alert["level"],out.alert.level,sizeof(out.alert.level),32,false)||!detail::copy(alert["area"],out.alert.area,sizeof(out.alert.area),64,false)||
       !detail::utc(alert["issuedAt"],time,out.alert.issuedAt,false)||!detail::utc(alert["validUntil"],time,out.alert.validUntil,false,96*3600)||
       !detail::sourceUrl(alert["sourceUrl"],out.alert.sourceUrl,sizeof(out.alert.sourceUrl)))return false;
    out.alert.issuedAtValid=!alert["issuedAt"].isNull();out.alert.validUntilValid=!alert["validUntil"].isNull();
    if(out.alert.status!=Status::Fresh&&out.alert.level[0])return false;
    return true;
  },2);
}

static_assert(kRailNationalEvents == 8 && kRailRegionRoutes == 10 && kRailFavoriteEvents == 8);
static_assert(kPrefectureCoverage == 47 && kFuelHistory == 52 && kCostHistory == 24 && kOutdoorHours == 24);

}  // namespace pixovue::dailydata
