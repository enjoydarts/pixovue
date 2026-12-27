#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

#include "HomeServices.hpp"
#include "HomeServicesData.hpp"
#include "NewsRender.hpp"

using namespace pixovue::home_services;

static std::string json(JsonVariantConst value) {
  std::string result;
  serializeJson(value, result);
  return result;
}

int main() {
  constexpr int64_t now = 1797768000; // 2026-12-20T12:00:00Z
  std::string fixtureInput((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
  JsonDocument fixtures;
  assert(!deserializeJson(fixtures, fixtureInput));
  const JsonArrayConst items = fixtures.as<JsonArrayConst>();
  assert(items.size() == 6);
  const auto feed = json(items[5]);
  pixovue::ambient::News news{};
  assert(pixovue::ambient::decode(reinterpret_cast<const uint8_t*>(feed.data()), feed.size(), now, news));
  assert(news.itemCount == 1 && !news.items[0].excerpt);
  std::string original;
  for (int i = 0; i < 100; ++i) original += "駅前の案内板を更新。";
  original += "試験は来月も続く。";
  for (bool portrait : {true, false}) {
    std::string displayed;
    size_t offset = 0;
    for (;;) {
      const auto& story = news.items[0];
      const auto page = pixovue::news_layout::paginate(story.title, story.summary, offset, portrait);
      assert(offset == displayed.size() && !page.body.empty());
      for (const auto& line : page.body) displayed += line;
      if (!pixovue::news_layout::advance(page, offset)) break;
    }
    assert(displayed == original);
  }

  std::string journey = json(items[0]), cost = json(items[1]), infra = json(items[2]), elevation = json(items[3]), unavailable = json(items[4]);

  JourneyV2 journeyOut{};
  assert(decodeJourneyV2(reinterpret_cast<const uint8_t*>(journey.data()), journey.size(), now, journeyOut));
  assert(journeyOut.version == 2 && journeyOut.base.distanceKm > 12.39f && journeyOut.extrasValid);
  assert(journeyOut.extras.days[0].distanceKm.valid && journeyOut.extras.days[0].distanceKm.value > 38.19 && journeyOut.extras.days[0].distanceKm.value < 38.21);
  assert(journeyOut.extras.stoppedSeconds.nullValue && journeyOut.extras.loggerValid && journeyOut.extras.logger.batteryPct.value == 76);
  std::string bad = journey; bad.replace(bad.find("\"locationConsent\":\"granted\"") + 19, 7, "invalid");
  assert(!decodeJourneyV2(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), now, journeyOut));
  bad = journey; bad.replace(bad.find("\"validPoints\":42"), 16, "\"validPoints\":42.5");
  assert(!decodeJourneyV2(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), now, journeyOut));
  assert(decodeJourneyV2(reinterpret_cast<const uint8_t*>(unavailable.data()), unavailable.size(), now, journeyOut));
  assert(!journeyOut.base.meta.available && !journeyOut.extrasValid && journeyOut.base.pointCount == 0);

  CostV2 costOut{};
  assert(decodeCostV2(reinterpret_cast<const uint8_t*>(cost.data()), cost.size(), now, costOut));
  assert(costOut.base.todayUsd > 0 && costOut.dayCount == 14 && costOut.providerCount == 3);
  assert(costOut.sameCutoffYesterday.complete && costOut.monthProjection.usd.valid && costOut.comparison.yesterdayPct.valid);
  JsonDocument observedDoc; assert(!deserializeJson(observedDoc, cost));
  auto observedDay = observedDoc["payload"]["days"][0];
  observedDay["complete"] = false; observedDay["source"] = "observation";
  std::string observedCost = json(observedDoc.as<JsonVariantConst>());
  assert(decodeCostV2(reinterpret_cast<const uint8_t*>(observedCost.data()), observedCost.size(), now, costOut));
  assert(costOut.days[0].observed && !costOut.days[0].complete && costOut.days[0].usd.valid);
  observedDay["complete"] = true; observedCost = json(observedDoc.as<JsonVariantConst>());
  assert(!decodeCostV2(reinterpret_cast<const uint8_t*>(observedCost.data()), observedCost.size(), now, costOut));
  bad = cost; bad.replace(bad.find("\"coverage\":\"complete\""), 23, "\"coverage\":\"mystery\"");
  assert(!decodeCostV2(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), now, costOut));

  MyInfraV2 infraOut{};
  assert(decodeMyInfraV2(reinterpret_cast<const uint8_t*>(infra.data()), infra.size(), now, infraOut));
  assert(infraOut.serviceCount == 5 && infraOut.total == 5 && infraOut.attention == 1 && infraOut.unknown == 1);
  assert(infraOut.services[0].lagSeconds.valid && infraOut.services[0].lagSeconds.value == 1080);
  bad = infra; bad.replace(bad.find("\"total\":5"), 9, "\"total\":5.5");
  assert(!decodeMyInfraV2(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), now, infraOut));

  ElevationProfile elevationOut{};
  assert(decodeElevationV2(reinterpret_cast<const uint8_t*>(elevation.data()), elevation.size(), now, elevationOut));
  assert(elevationOut.count == 12 && elevationOut.highestOrthometricM.valid && elevationOut.samples[0].atValid);
  assert(elevationOut.samples[6].atValid && !elevationOut.samples[6].valid && elevationOut.samples[6].breakBefore);
  bad = elevation; bad.replace(bad.find("\"altitudeReference\":\"orthometric\""), 36, "\"altitudeReference\":\"made_up\"");
  assert(!decodeElevationV2(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), now, elevationOut));
  return 0;
}
