#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

#include "HomeServices.hpp"
#include "HomeServicesData.hpp"
#include "NewsRender.hpp"
#include "NewsReader.hpp"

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
  const auto feed=items[5].as<JsonArrayConst>();
  assert(feed.size()==3);
  auto part=[&](size_t index){
    const auto bytes=json(feed[index]);
    pixovue::ambient::News parsed{};
    assert(bytes.size()<=30000&&pixovue::ambient::decode(
        reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),now,parsed));
    assert(parsed.itemCount==1&&!parsed.items[0].excerpt);
    return std::move(parsed.items[0]);
  };
  std::string original;
  for(int i=0;i<510;++i)original+="駅前の案内板を更新。";
  original+="試験は来月も続く。";
  for(bool portrait:{true,false}){
    std::string displayed;
    size_t offset=0;
    pixovue::news_reader::Reader reader;
    pixovue::news_reader::Request request;
    reader.open(part(0));
    for(;;){
      const auto& story=reader.current();
      const auto page=pixovue::news_layout::paginate(story.title,story.summary,offset,portrait);
      assert(!page.body.empty());
      for(const auto& line:page.body)displayed+=line;
      if(pixovue::news_layout::advance(page,offset))continue;
      const auto next=story.part+1;
      if(next==story.parts){
        assert(!reader.seek(true,true,offset)&&!reader.request(request));
        break;
      }
      assert(reader.request(request));
      assert(std::string(request.path).find("&part="+std::to_string(next)+"&revision=")!=std::string::npos);
      auto response=part(next);
      if(portrait){
        assert(!reader.receive(request,&response,false)); // prefetched
        assert(reader.seek(true,true,offset));
      }else{
        assert(reader.seek(true,true,offset)&&reader.waiting());
        assert(reader.receive(request,&response,false)&&reader.resume(offset));
      }
      assert(offset==0&&!reader.waiting());
    }
    assert(displayed==original);
    assert(reader.seek(false,false,offset)&&!reader.waiting());
    assert(reader.current().part==1&&offset==reader.current().summary.size()-1);
    assert(reader.seek(false,false,offset)&&reader.waiting()&&reader.request(request));
    auto old=part(0);
    old.revision[0]='b';
    assert(reader.receive(request,&old,false)&&!reader.resume(offset)&&reader.current().part==1);
    assert(reader.seek(false,false,offset)&&reader.request(request));
    auto first=part(0);
    assert(reader.receive(request,&first,false)&&reader.resume(offset)&&reader.current().part==0);
    reader.open(part(0));
    assert(reader.request(request));
    reader.clear();
    auto late=part(1);
    assert(!reader.receive(request,&late,false)&&!reader.resume(offset));
    reader.open(part(0));
    assert(reader.seek(true,true,offset)&&reader.request(request));
    reader.timeout();
    assert(!reader.waiting()&&!reader.seek(true,true,offset));
    assert(reader.seek(true,false,offset)&&reader.request(request));
    assert(reader.receive(request,nullptr,true)&&!reader.waiting()&&!reader.seek(true,false,offset));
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
