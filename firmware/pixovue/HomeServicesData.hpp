#pragma once

#include <ArduinoJson.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>

#include "AmbientData.hpp"

namespace pixovue::home_services {

template <typename T> struct Optional { T value{}; bool valid = false; bool nullValue = false; };
template <typename T> inline void resetOutput(T& output) { new (&output) T{}; }
enum class Consent : uint8_t { Granted, NotGranted, Unavailable };
enum class Freshness : uint8_t { Fresh, Partial, Stale, Unavailable };
enum class MyInfraState : uint8_t { Ok, Degraded, Outage, Unknown, Excluded };

struct JourneyDay { char date[11]{}; Optional<double> distanceKm{}; Optional<uint32_t> validPoints{}; Freshness status = Freshness::Unavailable; };
struct JourneyLogger {
  Optional<double> batteryPct{}, accuracyM{}, rsrpDbm{}, rsrqDb{}, snrDb{}, freshnessSeconds{};
  char chargingState[24]{}, lastLocationAt[25]{}, locationSource[24]{};
  bool chargingStateValid = false, lastLocationValid = false, locationSourceValid = false;
};
struct JourneyExtras {
  Optional<double> movingSeconds{}, stoppedSeconds{}, averageSpeedMps{}, maxSpeedMps{}, accuracyFilterM{};
  Optional<uint32_t> validPoints{}, acceptedSegments{};
  char method[65]{}, distanceStatus[16]{}; bool methodValid = false, distanceStatusValid = false;
  JourneyDay days[7]{}; uint8_t dayCount = 0; JourneyLogger logger{}; bool loggerValid = false;
};
struct JourneyV2 { uint8_t version = 2; ambient::Journey base{}; Consent locationConsent = Consent::Unavailable; JourneyExtras extras{}; bool extrasValid = false; };
struct CostV2 {
  uint8_t version = 2; ambient::Cost base{}; char asOf[25]{}, executionScope[33]{}; bool asOfValid = false, executionScopeValid = false;
  enum class Coverage : uint8_t { Complete, Partial, Unknown } coverage = Coverage::Unknown;
  char pricingSource[24]{}; bool pricingSourceValid = false;
  struct Articles { Optional<uint32_t> todayCreated{}, todaySummarized{}, monthCreated{}, monthSummarized{}; } articles{};
  struct Evaluation { Optional<uint32_t> today{}, month{}, acceptedToday{}, acceptedMonth{}; } evaluation{};
  struct Day { char date[11]{}; Optional<double> usd{}; Optional<uint32_t> calls{}; bool complete = false, observed = false; } days[14]{}; uint8_t dayCount = 0;
  struct Cutoff { Optional<double> usd{}, calls{}; bool complete = false; } sameCutoffYesterday{}, sameCutoff7d{};
  struct Projection { Optional<double> usd{}; char basis[40]{}; bool basisValid = false, complete = false; } monthProjection{};
  struct Provider { char provider[33]{}; Optional<double> usd{}; Optional<uint32_t> calls{}, articles{}; } providers[8]{}; uint8_t providerCount = 0;
  enum class AlertState : uint8_t { Active, Resolved, Unknown };
  struct Alert { char id[65]{}, startedAt[25]{}, endedAt[25]{}, reason[129]{}; bool startedAtValid = false, endedAtValid = false, reasonValid = false; AlertState state = AlertState::Unknown; } criticalAlerts[16]{}; uint8_t alertCount = 0;
  struct Comparison { Optional<double> yesterdayPct{}, sevenDayMeanPct{}; } comparison{};
  struct ArticleCost { Optional<double> usd{}, usdPerArticle{}; Optional<uint32_t> articles{}; } articleCost{};
  struct EvaluationDetail {
    char judgeVersion[33]{}, from[25]{}, to[25]{}, coverage[16]{};
    bool judgeVersionValid = false, fromValid = false, toValid = false, coverageValid = false;
    Optional<uint32_t> accepted{}, evaluated{}; Optional<double> acceptedPct{}, factsTokensPerArticle{};
  } evaluationDetail{};
  struct Operations { Optional<uint32_t> backlog{}; char lastSuccessAt[25]{}; bool lastSuccessAtValid = false; } operations{};
};
struct MyInfraService { char id[65]{}, name[129]{}, checkedAt[25]{}, expiresAt[25]{}, reasonCode[65]{}; bool checkedAtValid = false, expiresAtValid = false, reasonCodeValid = false; Optional<double> lagSeconds{}; MyInfraState state = MyInfraState::Unknown; };
struct MyInfraV2 { uint8_t version = 2; ambient::Meta meta{}; int64_t checkedAt = 0; uint32_t total = 0, attention = 0, unknown = 0; bool complete = false; MyInfraService services[32]{}; uint8_t serviceCount = 0; };
enum class AltitudeReference : uint8_t { Ellipsoid, Orthometric, Unknown };
struct ElevationSample { int64_t at = 0; float altitudeM = 0, terrainElevationM = 0; bool atValid = false, valid = false, terrainValid = false, breakBefore = false; AltitudeReference altitudeReference = AltitudeReference::Unknown; };
struct ElevationProfile {
  uint8_t version = 2; ambient::Meta meta{}; char date[11]{}, terrainSource[65]{}; bool terrainSourceValid = false;
  Consent consent = Consent::Unavailable; Freshness status = Freshness::Unavailable;
  Optional<double> ascentM{}, descentM{};
  Optional<double> highestEllipsoidM{}, highestOrthometricM{}, highestTerrainM{};
  ElevationSample samples[96]{}; uint8_t count = 0;
};

inline bool text(JsonVariantConst v, char* out, size_t cap, bool required = true) {
  if (!v.is<const char*>()) return !required && v.isNull();
  const char* s = v.as<const char*>();
  if (!s || (required && !s[0]) || std::strlen(s) >= cap || !ambient::utf8(s, std::strlen(s))) return false;
  std::memcpy(out, s, std::strlen(s) + 1);
  return true;
}

template <typename T> inline bool number(JsonVariantConst v, T lo, T hi, Optional<T>& out) {
  if (v.isUnbound()) return false;
  if (v.isNull()) { out.nullValue = true; return true; }
  double n;
  if (!ambient::finiteNumber(v, static_cast<double>(lo), static_cast<double>(hi), n)) return false;
  if constexpr (std::is_integral<T>::value) if (std::floor(n) != n) return false;
  out.value = static_cast<T>(n); out.valid = true; return true;
}

inline bool freshness(JsonVariantConst v, Freshness& out) {
  const char* s = v | static_cast<const char*>(nullptr);
  if (!s) return false;
  if (!std::strcmp(s, "fresh")) out = Freshness::Fresh;
  else if (!std::strcmp(s, "partial")) out = Freshness::Partial;
  else if (!std::strcmp(s, "stale")) out = Freshness::Stale;
  else if (!std::strcmp(s, "unavailable")) out = Freshness::Unavailable;
  else return false;
  return true;
}

inline bool envelope(const uint8_t* bytes, size_t length, int64_t now, const char* source,
                     JsonDocument& doc, JsonObjectConst& root) {
  if (!ambient::validInput(bytes, length) || deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(10))) return false;
  root = doc.as<JsonObjectConst>();
  ambient::Meta meta{};
  if (!ambient::parseMeta(root, now, meta, source)) return false;
  if (!meta.available) return root["payload"].isNull();
  const JsonObjectConst payload = root["payload"].as<JsonObjectConst>();
  return !payload.isNull() && payload["version"].is<uint8_t>() && payload["version"].as<uint8_t>() == 2;
}

inline bool optionalString(JsonVariantConst value, char* out, size_t cap, bool& valid) {
  if (value.isNull()) return true;
  if (!text(value, out, cap)) return false;
  valid = true; return true;
}
inline bool dateOnly(const char* value) {
  if (!value || std::strlen(value) != 10) return false;
  char stamp[21]; std::memcpy(stamp, value, 10); std::memcpy(stamp + 10, "T00:00:00Z", 11);
  int64_t ignored; return ambient::isoEpoch(stamp, ignored);
}
inline bool dateEpoch(const char* value, int64_t& epoch) {
  if (!dateOnly(value)) return false;
  char stamp[21]; std::memcpy(stamp, value, 10); std::memcpy(stamp + 10, "T00:00:00Z", 11);
  return ambient::isoEpoch(stamp, epoch);
}

inline bool decodeJourneyV2(const uint8_t* bytes, size_t length, int64_t now, JourneyV2& out) {
  JsonDocument doc; JsonObjectConst root;
  if (!envelope(bytes, length, now, "geologkit", doc, root)) return false;
  JourneyV2& c = out; resetOutput(c);
  if (!ambient::decodeJourney(root, now, c.base)) return false;
  if (!c.base.meta.available) return true;
  const JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  const char* consent = p["locationConsent"] | static_cast<const char*>(nullptr);
  if (!consent) return false;
  if (!std::strcmp(consent, "granted")) c.locationConsent = Consent::Granted;
  else if (!std::strcmp(consent, "not_granted")) c.locationConsent = Consent::NotGranted;
  else if (!std::strcmp(consent, "unavailable")) c.locationConsent = Consent::Unavailable;
  else return false;
  const JsonVariantConst extrasValue = p["extras"];
  if (extrasValue.isUnbound()) return true;
  if (!extrasValue.is<JsonObjectConst>()) return false;
  c.extrasValid = true;
  const JsonObjectConst e = extrasValue.as<JsonObjectConst>();
  auto& x = c.extras;
  if (!optionalString(e["distanceStatus"], x.distanceStatus, sizeof(x.distanceStatus), x.distanceStatusValid)) return false;
  if (x.distanceStatusValid && std::strcmp(x.distanceStatus, "measured") && std::strcmp(x.distanceStatus, "no_fix") && std::strcmp(x.distanceStatus, "unknown")) return false;
  if (!number(e["movingSeconds"], 0., 1e9, x.movingSeconds) || !number(e["stoppedSeconds"], 0., 1e9, x.stoppedSeconds) ||
      !number(e["averageSpeedMps"], 0., 1000., x.averageSpeedMps) || !number(e["maxSpeedMps"], 0., 1000., x.maxSpeedMps) ||
      !number(e["validPoints"], uint32_t(0), uint32_t(100000000), x.validPoints) || !number(e["acceptedSegments"], uint32_t(0), uint32_t(1000000), x.acceptedSegments) ||
      !number(e["accuracyFilterM"], 0., 1e6, x.accuracyFilterM) || !optionalString(e["method"], x.method, sizeof(x.method), x.methodValid)) return false;
  const JsonVariantConst daysValue = e["days"];
  if (!daysValue.isUnbound()) {
    const JsonArrayConst days = daysValue.as<JsonArrayConst>();
    if (days.isNull() || days.size() > 7) return false;
    char today[11]{}; int64_t todayEpoch = 0;
    if (!ambient::jstToday(now, today, sizeof(today)) || !dateEpoch(today, todayEpoch)) return false;
    char previousDate[11]{};
    for (JsonVariantConst item : days) {
      if (!item.is<JsonObjectConst>()) return false;
      if (x.dayCount >= std::size(x.days)) return false;
      auto& d = x.days[x.dayCount];
      if (!text(item["date"], d.date, sizeof(d.date)) || !dateOnly(d.date) || (previousDate[0] && std::memcmp(previousDate, d.date, sizeof(previousDate)) >= 0) ||
          !number(item["distanceKm"], 0., 100000., d.distanceKm) ||
          !number(item["validPoints"], uint32_t(0), uint32_t(100000000), d.validPoints) || !freshness(item["status"], d.status)) return false;
      int64_t dayEpoch;
      if (!dateEpoch(d.date, dayEpoch) || dayEpoch > todayEpoch || todayEpoch - dayEpoch > 6 * 86400) return false;
      std::memcpy(previousDate, d.date, sizeof(previousDate));
      ++x.dayCount;
    }
  }
  const JsonVariantConst loggerValue = e["logger"];
  if (!loggerValue.isUnbound()) {
    if (!loggerValue.is<JsonObjectConst>()) return false;
    x.loggerValid = true; auto& l = x.logger; const JsonObjectConst logger = loggerValue.as<JsonObjectConst>();
    if (!number(logger["batteryPct"], 0., 100., l.batteryPct) || !number(logger["accuracyM"], 0., 1e6, l.accuracyM) ||
        !number(logger["rsrpDbm"], -200., 0., l.rsrpDbm) || !number(logger["rsrqDb"], -100., 0., l.rsrqDb) ||
        !number(logger["snrDb"], -100., 100., l.snrDb) || !number(logger["freshnessSeconds"], 0., 1e7, l.freshnessSeconds) ||
        !optionalString(logger["chargingState"], l.chargingState, sizeof(l.chargingState), l.chargingStateValid) ||
        !optionalString(logger["lastLocationAt"], l.lastLocationAt, sizeof(l.lastLocationAt), l.lastLocationValid) ||
        !optionalString(logger["locationSource"], l.locationSource, sizeof(l.locationSource), l.locationSourceValid)) return false;
    if (c.locationConsent != Consent::Granted && (l.lastLocationValid || l.locationSourceValid || l.accuracyM.valid)) return false;
    if (l.lastLocationValid) { int64_t at; if (!ambient::isoEpoch(l.lastLocationAt, at) || at > now) return false; }
  }
  return true;
}

inline bool decodeCostV2(const uint8_t* bytes, size_t length, int64_t now, CostV2& out) {
  JsonDocument doc; JsonObjectConst root;
  if (!envelope(bytes, length, now, "sifto", doc, root)) return false;
  CostV2& c = out; resetOutput(c);
  if (!ambient::decodeCost(root, now, c.base)) return false;
  if (!c.base.meta.available) return true;
  const JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  if (p["asOf"].isUnbound() || p["executionScope"].isUnbound()) return false;
  if (!p["asOf"].isNull()) {
    if (!text(p["asOf"], c.asOf, sizeof(c.asOf))) return false;
    int64_t at; if (!ambient::isoEpoch(c.asOf, at) || at > now) return false; c.asOfValid = true;
  }
  if (!p["executionScope"].isNull()) { if (!text(p["executionScope"], c.executionScope, sizeof(c.executionScope))) return false; c.executionScopeValid = true; }
  const char* coverage = p["coverage"] | static_cast<const char*>(nullptr);
  if (!coverage) return false;
  if (!std::strcmp(coverage, "complete")) c.coverage = CostV2::Coverage::Complete;
  else if (!std::strcmp(coverage, "partial")) c.coverage = CostV2::Coverage::Partial;
  else if (!std::strcmp(coverage, "unknown")) c.coverage = CostV2::Coverage::Unknown;
  else return false;
  if (!optionalString(p["pricingSource"], c.pricingSource, sizeof(c.pricingSource), c.pricingSourceValid) ||
      (c.pricingSourceValid && std::strcmp(c.pricingSource, "recorded_estimate"))) return false;
  const JsonObjectConst articles = p["articles"].as<JsonObjectConst>(), evaluation = p["evaluation"].as<JsonObjectConst>();
  if (articles.isNull() || evaluation.isNull() ||
      !number(articles["todayCreated"], uint32_t(0), UINT32_MAX, c.articles.todayCreated) ||
      !number(articles["todaySummarized"], uint32_t(0), UINT32_MAX, c.articles.todaySummarized) ||
      !number(articles["monthCreated"], uint32_t(0), UINT32_MAX, c.articles.monthCreated) ||
      !number(articles["monthSummarized"], uint32_t(0), UINT32_MAX, c.articles.monthSummarized) ||
      !number(evaluation["today"], uint32_t(0), UINT32_MAX, c.evaluation.today) ||
      !number(evaluation["month"], uint32_t(0), UINT32_MAX, c.evaluation.month) ||
      !number(evaluation["acceptedToday"], uint32_t(0), UINT32_MAX, c.evaluation.acceptedToday) ||
      !number(evaluation["acceptedMonth"], uint32_t(0), UINT32_MAX, c.evaluation.acceptedMonth)) return false;
  const JsonVariantConst daysValue = p["days"];
  if (!daysValue.is<JsonArrayConst>()) return false;
  const JsonArrayConst days = daysValue.as<JsonArrayConst>();
  if (days.size() > 14) return false;
  char today[11]{}; int64_t todayEpoch = 0;
  if (!ambient::jstToday(now, today, sizeof(today)) || !dateEpoch(today, todayEpoch)) return false;
  char previousDay[11]{};
  for (JsonVariantConst item : days) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& day = c.days[c.dayCount];
    if (!text(item["date"], day.date, sizeof(day.date)) || !dateOnly(day.date) || (previousDay[0] && std::strcmp(previousDay, day.date) >= 0) ||
        !number(item["usd"], 0., 1e12, day.usd) || !number(item["calls"], uint32_t(0), UINT32_MAX, day.calls) || !item["complete"].is<bool>()) return false;
    int64_t stamp;
    if (!dateEpoch(day.date, stamp) || stamp >= todayEpoch || todayEpoch - stamp > 14 * 86400) return false;
    std::memcpy(previousDay, day.date, sizeof(previousDay));
    day.complete = item["complete"].as<bool>();
    if (!item["source"].isUnbound()) {
      const char* source = item["source"] | static_cast<const char*>(nullptr);
      if (!source || std::strcmp(source, "observation") || day.complete || !day.usd.valid || !day.calls.valid) return false;
      day.observed = true;
    }
    ++c.dayCount;
  }
  auto parseCutoff = [&](JsonVariantConst value, CostV2::Cutoff& cutoff) {
    if (!value.is<JsonObjectConst>()) return false;
    const JsonObjectConst o = value.as<JsonObjectConst>();
    if (!number(o["usd"], 0., 1e12, cutoff.usd) || !number(o["calls"], 0., 1e12, cutoff.calls) || !o["complete"].is<bool>()) return false;
    cutoff.complete = o["complete"].as<bool>(); return true;
  };
  if (!parseCutoff(p["sameCutoffYesterday"], c.sameCutoffYesterday) || !parseCutoff(p["sameCutoff7d"], c.sameCutoff7d)) return false;
  const JsonObjectConst projection = p["monthProjection"].as<JsonObjectConst>();
  if (projection.isNull() || !number(projection["usd"], 0., 1e12, c.monthProjection.usd) || !projection["complete"].is<bool>() ||
      !optionalString(projection["basis"], c.monthProjection.basis, sizeof(c.monthProjection.basis), c.monthProjection.basisValid)) return false;
  c.monthProjection.complete = projection["complete"].as<bool>();
  if (c.monthProjection.basisValid && std::strcmp(c.monthProjection.basis, "confirmed_plus_7d_average") && std::strcmp(c.monthProjection.basis, "unavailable")) return false;
  const JsonVariantConst providersValue = p["providers"];
  if (!providersValue.is<JsonArrayConst>()) return false;
  const JsonArrayConst providers = providersValue.as<JsonArrayConst>();
  if (providers.size() > 8) return false;
  for (JsonVariantConst item : providers) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& provider = c.providers[c.providerCount];
    if (!text(item["provider"], provider.provider, sizeof(provider.provider)) || !number(item["usd"], 0., 1e12, provider.usd) ||
        !number(item["calls"], uint32_t(0), UINT32_MAX, provider.calls) || !number(item["articles"], uint32_t(0), UINT32_MAX, provider.articles)) return false;
    ++c.providerCount;
  }
  const JsonVariantConst alertsValue = p["criticalAlerts"];
  if (!alertsValue.is<JsonArrayConst>()) return false;
  const JsonArrayConst alerts = alertsValue.as<JsonArrayConst>();
  if (alerts.size() > 16) return false;
  for (JsonVariantConst item : alerts) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& alert = c.criticalAlerts[c.alertCount];
    if (!text(item["id"], alert.id, sizeof(alert.id))) return false;
    const char* state = item["state"] | static_cast<const char*>(nullptr);
    if (!state) return false;
    if (!std::strcmp(state, "active")) alert.state = CostV2::AlertState::Active;
    else if (!std::strcmp(state, "resolved")) alert.state = CostV2::AlertState::Resolved;
    else if (!std::strcmp(state, "unknown")) alert.state = CostV2::AlertState::Unknown;
    else return false;
    if (!optionalString(item["startedAt"], alert.startedAt, sizeof(alert.startedAt), alert.startedAtValid) ||
        !optionalString(item["endedAt"], alert.endedAt, sizeof(alert.endedAt), alert.endedAtValid) ||
        !optionalString(item["reason"], alert.reason, sizeof(alert.reason), alert.reasonValid)) return false;
    int64_t started = 0, ended = 0;
    if (alert.startedAtValid && (!ambient::isoEpoch(alert.startedAt, started) || started > now)) return false;
    if (alert.endedAtValid && (!ambient::isoEpoch(alert.endedAt, ended) || ended > now || (alert.startedAtValid && ended < started))) return false;
    ++c.alertCount;
  }
  if (!p["comparison"].isNull()) {
    const JsonObjectConst comparison = p["comparison"].as<JsonObjectConst>();
    if (comparison.isNull() || !number(comparison["yesterdayPct"], -100000., 100000., c.comparison.yesterdayPct) ||
        !number(comparison["sevenDayMeanPct"], -100000., 100000., c.comparison.sevenDayMeanPct)) return false;
  }
  if (!p["articleCost"].isNull()) {
    const JsonObjectConst articleCost = p["articleCost"].as<JsonObjectConst>();
    if (articleCost.isNull() || !number(articleCost["usd"], 0., 1e12, c.articleCost.usd) ||
        !number(articleCost["articles"], uint32_t(0), UINT32_MAX, c.articleCost.articles) ||
        !number(articleCost["usdPerArticle"], 0., 1e12, c.articleCost.usdPerArticle)) return false;
  }
  if (!p["evaluationDetail"].isNull()) {
    const JsonObjectConst detail = p["evaluationDetail"].as<JsonObjectConst>();
    if (detail.isNull() || !optionalString(detail["judgeVersion"], c.evaluationDetail.judgeVersion, sizeof(c.evaluationDetail.judgeVersion), c.evaluationDetail.judgeVersionValid) ||
        !number(detail["accepted"], uint32_t(0), UINT32_MAX, c.evaluationDetail.accepted) || !number(detail["evaluated"], uint32_t(0), UINT32_MAX, c.evaluationDetail.evaluated) ||
        !optionalString(detail["from"], c.evaluationDetail.from, sizeof(c.evaluationDetail.from), c.evaluationDetail.fromValid) ||
        !optionalString(detail["to"], c.evaluationDetail.to, sizeof(c.evaluationDetail.to), c.evaluationDetail.toValid) ||
        !number(detail["acceptedPct"], 0., 100., c.evaluationDetail.acceptedPct) ||
        !number(detail["factsTokensPerArticle"], 0., 1e9, c.evaluationDetail.factsTokensPerArticle) ||
        !optionalString(detail["coverage"], c.evaluationDetail.coverage, sizeof(c.evaluationDetail.coverage), c.evaluationDetail.coverageValid)) return false;
    if (c.evaluationDetail.coverageValid && std::strcmp(c.evaluationDetail.coverage, "complete") && std::strcmp(c.evaluationDetail.coverage, "partial")) return false;
    int64_t from = 0, to = 0;
    if (c.evaluationDetail.fromValid && (!ambient::isoEpoch(c.evaluationDetail.from, from) || from > now)) return false;
    if (c.evaluationDetail.toValid && (!ambient::isoEpoch(c.evaluationDetail.to, to) || to > now || (c.evaluationDetail.fromValid && to < from))) return false;
  }
  if (!p["operations"].isNull()) {
    const JsonObjectConst operations = p["operations"].as<JsonObjectConst>();
    if (operations.isNull() || !number(operations["backlog"], uint32_t(0), UINT32_MAX, c.operations.backlog) ||
        !optionalString(operations["lastSuccessAt"], c.operations.lastSuccessAt, sizeof(c.operations.lastSuccessAt), c.operations.lastSuccessAtValid)) return false;
    int64_t at; if (c.operations.lastSuccessAtValid && (!ambient::isoEpoch(c.operations.lastSuccessAt, at) || at > now)) return false;
  }
  return true;
}

inline bool decodeMyInfraV2(const uint8_t* bytes, size_t length, int64_t now, MyInfraV2& out) {
  JsonDocument doc; JsonObjectConst root;
  if (!envelope(bytes, length, now, "pixovue", doc, root)) return false;
  MyInfraV2& c = out; resetOutput(c);
  if (!ambient::parseMeta(root, now, c.meta, "pixovue")) return false;
  if (!c.meta.available) return true;
  const JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  const char* checked = p["checkedAt"] | static_cast<const char*>(nullptr);
  if (!checked || !ambient::isoEpoch(checked, c.checkedAt) || c.checkedAt > now || !p["complete"].is<bool>()) return false;
  Optional<uint32_t> total, attention, unknown;
  if (!number(p["total"], uint32_t(0), uint32_t(32), total) || !number(p["attention"], uint32_t(0), uint32_t(32), attention) ||
      !number(p["unknown"], uint32_t(0), uint32_t(32), unknown) || !total.valid || !attention.valid || !unknown.valid) return false;
  const JsonArrayConst services = p["services"].as<JsonArrayConst>();
  if (services.isNull() || services.size() > 32 || total.value > services.size()) return false;
  c.total = total.value; c.attention = attention.value; c.unknown = unknown.value; c.complete = p["complete"].as<bool>();
  for (JsonVariantConst item : services) {
    if (!item.is<JsonObjectConst>()) return false;
    auto& s = c.services[c.serviceCount];
    if (!text(item["id"], s.id, sizeof(s.id)) || !text(item["name"], s.name, sizeof(s.name))) return false;
    for (uint8_t i = 0; i < c.serviceCount; ++i) if (!std::strcmp(c.services[i].id, s.id)) return false;
    const char* state = item["state"] | static_cast<const char*>(nullptr);
    if (!state) return false;
    if (!std::strcmp(state, "ok")) s.state = MyInfraState::Ok;
    else if (!std::strcmp(state, "degraded")) s.state = MyInfraState::Degraded;
    else if (!std::strcmp(state, "outage")) s.state = MyInfraState::Outage;
    else if (!std::strcmp(state, "unknown")) s.state = MyInfraState::Unknown;
    else if (!std::strcmp(state, "excluded")) s.state = MyInfraState::Excluded;
    else return false;
    int64_t serviceAt = 0, expiry = 0;
    if (item["checkedAt"].isUnbound() || item["expiresAt"].isUnbound() || item["reasonCode"].isUnbound() || item["lagSeconds"].isUnbound()) return false;
    if (!item["checkedAt"].isNull()) {
      if (!text(item["checkedAt"], s.checkedAt, sizeof(s.checkedAt)) || !ambient::isoEpoch(s.checkedAt, serviceAt) || serviceAt > now) return false;
      s.checkedAtValid = true;
    }
    if (!item["expiresAt"].isNull()) {
      if (!s.checkedAtValid || !text(item["expiresAt"], s.expiresAt, sizeof(s.expiresAt)) || !ambient::isoEpoch(s.expiresAt, expiry) || expiry <= serviceAt || expiry <= now) return false;
      s.expiresAtValid = true;
    }
    if (!optionalString(item["reasonCode"], s.reasonCode, sizeof(s.reasonCode), s.reasonCodeValid)) return false;
    if (!number(item["lagSeconds"], 0., 1e9, s.lagSeconds)) return false;
    ++c.serviceCount;
  }
  uint32_t countedAttention = 0, countedUnknown = 0, excluded = 0;
  for (uint8_t i = 0; i < c.serviceCount; ++i) {
    countedAttention += c.services[i].state == MyInfraState::Degraded || c.services[i].state == MyInfraState::Outage;
    countedUnknown += c.services[i].state == MyInfraState::Unknown;
    excluded += c.services[i].state == MyInfraState::Excluded;
  }
  if (c.total + excluded != c.serviceCount || countedAttention != c.attention || countedUnknown != c.unknown) return false;
  return !c.complete || (c.total > 0 && c.unknown == 0);
}

inline bool decodeElevationV2(const uint8_t* bytes, size_t length, int64_t now, ElevationProfile& out) {
  JsonDocument doc; JsonObjectConst root;
  if (!envelope(bytes, length, now, "geologkit", doc, root)) return false;
  ElevationProfile& c = out; resetOutput(c);
  if (!ambient::parseMeta(root, now, c.meta, "geologkit")) return false;
  if (!c.meta.available) return true;
  const JsonObjectConst p = root["payload"].as<JsonObjectConst>();
  const char* consent = p["consent"] | static_cast<const char*>(nullptr);
  if (!consent) return false;
  if (!std::strcmp(consent, "granted")) c.consent = Consent::Granted;
  else if (!std::strcmp(consent, "not_granted")) c.consent = Consent::NotGranted;
  else if (!std::strcmp(consent, "unavailable")) c.consent = Consent::Unavailable;
  else return false;
  if (!text(p["date"], c.date, sizeof(c.date)) || !dateOnly(c.date)) return false;
  char today[11]{}; int64_t todayEpoch = 0, requestedEpoch = 0;
  if (!ambient::jstToday(now, today, sizeof(today)) || !dateEpoch(c.date, requestedEpoch) ||
      !dateEpoch(today, todayEpoch) || requestedEpoch > todayEpoch || todayEpoch - requestedEpoch > 6 * 86400) return false;
  if (!freshness(p["status"], c.status) || !number(p["ascentM"], 0., 100000., c.ascentM) || !number(p["descentM"], 0., 100000., c.descentM) ||
      !optionalString(p["terrainSource"], c.terrainSource, sizeof(c.terrainSource), c.terrainSourceValid)) return false;
  const JsonObjectConst highest = p["highestAltitudeM"].as<JsonObjectConst>();
  if (!highest.isNull()) {
    if (!number(highest["ellipsoid"], -10000., 100000., c.highestEllipsoidM) ||
        !number(highest["orthometric"], -10000., 100000., c.highestOrthometricM) ||
        !number(highest["terrain"], -10000., 100000., c.highestTerrainM)) return false;
  }
  const JsonVariantConst pointsValue = p["points"];
  if (!pointsValue.is<JsonArrayConst>()) return false;
  const JsonArrayConst points = pointsValue.as<JsonArrayConst>();
  if (points.size() > 96) return false;
  for (JsonVariantConst point : points) {
    if (!point.is<JsonObjectConst>()) return false;
    auto& sample = c.samples[c.count];
    const char* observed = point["observedAt"] | static_cast<const char*>(nullptr);
    if (point["observedAt"].isUnbound()) return false;
    if (observed) { if (!ambient::isoEpoch(observed, sample.at) || sample.at > now) return false; sample.atValid = true; }
    else if (!point["observedAt"].isNull()) return false;
    Optional<double> altitude;
    Optional<double> terrain;
    if (!number(point["altitudeM"], -10000., 100000., altitude) || !number(point["terrainElevationM"], -10000., 100000., terrain)) return false;
    if (altitude.valid) { sample.altitudeM = static_cast<float>(altitude.value); sample.valid = true; }
    if (terrain.valid) { sample.terrainElevationM = static_cast<float>(terrain.value); sample.terrainValid = true; }
    const char* reference = point["altitudeReference"] | static_cast<const char*>(nullptr);
    if (!reference) return false;
    if (!std::strcmp(reference, "ellipsoid")) sample.altitudeReference = AltitudeReference::Ellipsoid;
    else if (!std::strcmp(reference, "orthometric")) sample.altitudeReference = AltitudeReference::Orthometric;
    else if (!std::strcmp(reference, "unknown")) sample.altitudeReference = AltitudeReference::Unknown;
    else return false;
    if (!point["breakBefore"].isUnbound()) {
      if (!point["breakBefore"].is<bool>()) return false;
      sample.breakBefore = point["breakBefore"].as<bool>();
    }
    ++c.count;
  }
  return true;
}

} // namespace pixovue::home_services
