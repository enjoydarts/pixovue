#pragma once

#include "PortraitScenes.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace portrait_preview {
using namespace pixovue;
inline std::string read(const std::string& path) {
  std::ifstream file(path,std::ios::binary);
  if(!file)throw std::runtime_error("Cannot open portrait fixture "+path);
  return std::string(std::istreambuf_iterator<char>(file),{});
}
inline void check(bool ok,const std::string& path) {
  if(!ok)throw std::runtime_error("Invalid portrait fixture "+path);
}
template<class Value,class Decode>
void load(const std::string& path,Value& value,Decode decode) {
  const auto bytes=read(path);
  check(decode(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),value),path);
}
template<class Value,class Decode>
void readJson(const std::string& path,Value& value,Decode decode,int64_t now) {
  JsonDocument document;
  check(!deserializeJson(document,read(path)),path);
  check(decode(document.as<JsonObjectConst>(),now,value),path);
}
inline Data classicData() {
  auto d=fixtureData();
  d.location="合成市";
  d.weatherForecastDays=7;
  d.forecast[5]={"金","晴れ",12,2,true,1,"2026-12-25",0};
  d.forecast[6]={"土","雨",11,6,true,61,"2026-12-26",70};
  for(size_t i=0;i<d.weatherHours.size();++i){
    const int temp[]={14,15,14,13,12,11,10,9,9,8,8,7};
    const int rain[]={10,10,20,30,50,65,80,55,30,20,10,10};
    d.weatherHours[i]={std::to_string(i),float(temp[i]),float(rain[i]),true,i<4?2:63,
      pixovue::classic::nextHour(d.nowEpoch)+int64_t(i)*3600,true,i<4};
  }
  d.indoorComparison=home::ComparisonStatus::Ready;
  d.indoorOutdoorDelta=8.4;
  d.journeyDistanceValid=true;
  d.journeyDistanceKm=32.8;
  d.journey="合成市";
  d.journeyObserved="13:40 取得";
  d.journeyRouteStatus="available";
  d.costValid=true;
  d.todayUsd=3.82;
  d.monthUsd=104.27;
  d.todayCalls=81;
  d.monthCalls=2443;
  d.costObserved="13:40 取得";
  d.costDate="2026-12-20";
  d.costMonth="2026-12";
  d.traffic="合成自動車道 上り　合成ICから合成JCTにかけて、事故による車線規制。";
  d.relatedQuotes[0]={"日経平均","合成終値",38925.03,1.23,true};
  d.relatedQuotes[1]={"S&P 500","合成終値",6021.41,-.42,true};
  d.trafficOverviewValid=true;
  d.trafficRestrictionCountValid=true;
  d.trafficCongestion=3;
  d.trafficAccident=1;
  d.trafficRestrictions=2;
  d.trafficRoads={{"合成自動車道 上り",2,1,1,0,true,true,8,2.4},
    {"合成環状道路 外回り",1,0,1,0,true,true,5,1.2}};
  d.trafficArea=d.location;
  d.trafficLocation=d.weatherLocation;
  d.trafficObserved="13:41 取得";
  d.trafficAttribution="試験用の合成交通情報";
  return d;
}
} // namespace portrait_preview

// A Natural Earth preview around southwestern Japan. The route above it is synthetic.
inline std::shared_ptr<const std::vector<uint8_t>> journeyPreviewMap() {
  static const auto png=[]{
    constexpr int side=512;
    constexpr pixovue::disaster_map::Rect area{0,0,side,side};
    const auto sea=pixovue::rgb(0x111d20),land=pixovue::rgb(0x29413f),edge=pixovue::rgb(0x4a6360);
    Preview map(false);
    map.rect(0,0,side,side,sea);
    for(int i=1;i<4;++i){
      map.line({i*side/4,0},{i*side/4,side-1},pixovue::rgb(0x243634),1);
      map.line({0,i*side/4},{side-1,i*side/4},pixovue::rgb(0x243634),1);
    }
    std::vector<pixovue::disaster_map::ScreenPoint> points;
    for(const auto& path:pixovue::infra_world::paths){
      if(std::strcmp(path.country,"JP")&&std::strcmp(path.country,"KR"))continue;
      points.clear();
      for(size_t i=0;i<path.count;++i){
        const auto vertex=pixovue::infra_world::vertices[path.offset+i];
        points.push_back({(vertex.x-855)*side/17.0,(vertex.y-187)*side/17.0});
      }
      pixovue::disaster_map::fillPolygon(map,area,points,path.hole?sea:land);
      for(size_t i=1;i<points.size();++i)
        pixovue::disaster_map::clippedLine(map,area,points[i-1],points[i],edge,1);
    }
    std::vector<pixovue::aa::Rgb> pixels;
    pixels.reserve(side*side);
    for(int y=0;y<side;++y)for(int x=0;x<side;++x)pixels.push_back(map.read(x,y));
    png_image image{};image.version=PNG_IMAGE_VERSION;image.width=side;image.height=side;image.format=PNG_FORMAT_RGB;
    png_alloc_size_t length=0;
    if(!png_image_write_to_memory(&image,nullptr,&length,0,pixels.data(),0,nullptr))return std::vector<uint8_t>{};
    std::vector<uint8_t> bytes(length);
    if(!png_image_write_to_memory(&image,bytes.data(),&length,0,pixels.data(),0,nullptr))return std::vector<uint8_t>{};
    bytes.resize(length);
    return bytes;
  }();
  static const auto result=std::make_shared<const std::vector<uint8_t>>(png);
  return result;
}
// Included by infra-preview.cpp after syntheticSatellitePng is defined.
template<class Save,class Landscape>
void portraitScenePreviews(Save save,Landscape landscape) {
  using namespace pixovue;
  using namespace portrait_preview;
  constexpr int64_t now=1798005600,healthNow=1797919800,alertsNow=1798200000;
  const std::string root="build/ui-audit/fixtures/";
  auto classic=classicData();
  constexpr std::pair<SceneId,const char*> classicScenes[]={{SceneId::Clock,"clock"},{SceneId::Night,"night"},
    {SceneId::Weather,"weather"},{SceneId::Forecast,"forecast"},{SceneId::Markets,"markets"},
    {SceneId::Indoor,"indoor"},{SceneId::News,"news"},{SceneId::Traffic,"traffic"},{SceneId::Astronomy,"astronomy"}};
  for(const auto& scene:classicScenes)save(scene.second,[&](Canvas& c){portrait::classic(c,scene.first,classic);});
  auto trafficLong=classic;
  trafficLong.trafficArea="合成県北部・青葉市と川霧町周辺";
  trafficLong.traffic="合成県北部広域環状自動車道の青葉市北端から川霧町中央部にかけて、事故処理のため左側車線を規制しています。";
  trafficLong.trafficRoads={{"合成県北部広域環状自動車道 北行き（青葉市北端〜川霧町中央部）",2,1,1,0,true,true,12,5.8},
    {"合成県東西連絡自動車道 西行き（川霧町〜水鏡市境）",1,0,1,0,true,true,7,3.1}};
  save("traffic-long-name",[&](Canvas& c){portrait::classic(c,SceneId::Traffic,trafficLong);});
  landscape("lte-carrier-long-home",[&](Canvas& c){renderHome(c,SceneId::Weather,classic);});
  for(const auto& scene:classicScenes){
    if(scene.first==SceneId::Night)continue;
    auto dark=classic;
    dark.theme=Theme::Dark;
    save(std::string(scene.second)+"-dark",[&](Canvas& c){portrait::classic(c,scene.first,dark);});
  }
  auto extreme=classic;
  extreme.temperature=-19.8;
  extreme.weatherHumidity=100;extreme.weatherHumidityValid=true;
  save("weather-freezing",[&](Canvas& c){portrait::classic(c,SceneId::Weather,extreme);});
  extreme.marketName="合成市場　長い銘柄名と為替レート / JPY";
  extreme.marketValid=true;extreme.marketValue=123456789.12;
  save("market-large",[&](Canvas& c){portrait::classic(c,SceneId::Markets,extreme);});
  auto expired=classic;
  expired.weatherLocation.expired=expired.weatherLocation.warning=true;
  expired.weatherLocation.status="位置情報の有効期限切れ";
  expired.weatherValid=false;
  save("weather-expired",[&](Canvas& c){portrait::classic(c,SceneId::Weather,expired);});
  expired.nowEpoch=0;
  save("clock-unsynced",[&](Canvas& c){expired.time="--:--";expired.date="時刻未同期";portrait::classic(c,SceneId::Clock,expired);});
  expired.marketValid=expired.marketChangeValid=false;
  expired.marketStatus="未取得";expired.marketObserved="";expired.seriesCount=0;
  save("markets-unavailable",[&](Canvas& c){portrait::classic(c,SceneId::Markets,expired);});
  expired.summary.clear();
  save("news-empty",[&](Canvas& c){portrait::classic(c,SceneId::News,expired);});
  expired.headline.clear();expired.publisher.clear();
  save("news-unavailable",[&](Canvas& c){portrait::classic(c,SceneId::News,expired);});
  auto article=classic;
  article.headline="小さな駅にも運行案内を　電子ペーパーの案内板を試験設置";
  article.publisher="サンプル通信　取込 13:40";
  article.summary="合成市の鉄道会社は、駅員が常駐していない三つの駅で、電子ペーパーを使った案内板の試験を始めた。"
    "改札口とホームのそれぞれに設置し、次の列車が到着する時刻や行き先、遅れの情報を表示する。"
    "これまで、列車が遅れたときは駅の放送や携帯電話で状況を確かめる必要があった。"
    "新しい案内板は、運行に変更があると時刻表の表示を切り替え、振り替え輸送の区間や近くのバス停までの道順も知らせる。"
    "日差しの強いホームでも文字を読み取れるように、紙のように周囲の光を反射する仕組みを採用した。"
    "夜間は周囲の明るさに合わせて照明の強さが変わる。停電した場合に備えて、最後に受け取った情報と更新時刻を残す機能も加えた。"
    "試験期間中は、通勤時間帯の混雑や天候による見え方の違いを記録する。"
    "利用者からは、車いすに座ったままでも案内が読めるように、設置位置を低くしてほしいとの声が寄せられた。"
    "担当者は利用者の意見をもとに、文字の大きさや案内板の高さを調整する。試験は来月も続く。"
    "市では、案内板の使い方を紹介するため、駅で短い説明会を開く予定だ。改札からホームまでの案内がつながっているかを確認し、案内が見えにくい場所があれば表示を追加する。"
    "試験の結果と利用者から寄せられた意見は、来月の説明会で報告する。";
  save("news-long",[&](Canvas& c){portrait::classic(c,SceneId::News,article);});
  landscape("news-long",[&](Canvas& c){renderHome(c,SceneId::News,article);});
  article.newsOffset=article.summary.size()-1;
  save("news-long-last",[&](Canvas& c){portrait::classic(c,SceneId::News,article);});
  landscape("news-long-last",[&](Canvas& c){renderHome(c,SceneId::News,article);});
  article.newsPart=1;article.newsParts=3;article.newsOffset=0;
  article.summary="分割配信された記事の続きです。前の部分とつながる要約を表示しています。";
  article.newsNotice="次の部分を取得中・現在のページを保持";
  save("news-multipart",[&](Canvas& c){portrait::classic(c,SceneId::News,article);});
  auto room=classic;
  room.indoorSeries.fill(NAN);room.indoorSeries.back()=room.indoorTemperature;
  room.indoorSeriesCount=room.indoorSeries.size();
  save("indoor-collecting",[&](Canvas& c){portrait::classic(c,SceneId::Indoor,room);});
  landscape("indoor-collecting",[&](Canvas& c){renderHome(c,SceneId::Indoor,room);});
  for(size_t i=3;i<room.indoorSeries.size();i+=4)room.indoorSeries[i]=classic.indoorSeries[i];
  save("indoor-hourly",[&](Canvas& c){portrait::classic(c,SceneId::Indoor,room);});
  landscape("indoor-hourly",[&](Canvas& c){renderHome(c,SceneId::Indoor,room);});
  auto trafficDetail=classic;
  trafficDetail.trafficRoads.push_back({"合成自動車道 下り",1,0,0,0,true,false,7,0});
  trafficDetail.trafficRoads.push_back({"合成道 南行き",1,0,0,0,false,true,0,3.5});
  trafficDetail.trafficRoadTotal=4;
  save("traffic-detail",[&](Canvas& c){portrait::classic(c,SceneId::Traffic,trafficDetail,true);});
  auto earth=std::make_unique<scenedata::Earth>();
  auto air=std::make_unique<scenedata::AirQuality>();
  auto space=std::make_unique<scenedata::SpaceWeather>();
  readJson(root+"new-scene-fixtures/earth.json",*earth,scenedata::decodeEarth,now);
  readJson(root+"new-scene-fixtures/air_quality.json",*air,scenedata::decodeAirQuality,now);
  readJson(root+"new-scene-fixtures/space_weather.json",*space,scenedata::decodeSpaceWeather,now);
  const auto image=syntheticSatellitePng();
  save("earth",[&](Canvas& c){portrait::earth(c,*earth,{},now,true,false);});
  save("earth-detail",[&](Canvas& c){portrait::earth(c,*earth,{},now,true,true);});
  auto& satellite=earth->satellite;
  satellite.available=true;
  satellite.observedAt=now-1800;
  satellite.fetchedAt=now;
  satellite.expiresAt=now+3600;
  satellite.japanRegion=true;
  std::strcpy(satellite.assetId,"synthetic-image");
  std::strcpy(satellite.attribution,"開発用合成画像 / TEST PATTERN");
  save("satellite",[&](Canvas& c){portrait::earth(c,*earth,{1},now,true,false,image.data(),image.size());});
  save("satellite-awaiting",[&](Canvas& c){portrait::earth(c,*earth,{1},now,true,false);});
  save("satellite-expired",[&](Canvas& c){portrait::earth(c,*earth,{1},now+3601,true,false,image.data(),image.size());});
  save("day-night",[&](Canvas& c){portrait::earth(c,*earth,{2},now,true,false,nullptr,0,false,&classic);});
  save("air-quality",[&](Canvas& c){portrait::air(c,*air,{},now,true,false);});
  for(int i=0;i<3;++i)
    save("air-quality-detail-"+std::to_string(i+1),[&](Canvas& c){portrait::air(c,*air,{i},now,true,true);});
  save("air-quality-unavailable",[&](Canvas& c){portrait::air(c,{}, {},now,true,false);});
  auto alerts=std::make_unique<spacealert::Snapshot>();
  load("tests/fixtures/space-weather/alerts.json",*alerts,[&](auto b,auto n,auto& d){
    return spacealert::decodeSpaceAlerts(b,n,alertsNow,d);});
  spacehome::Focus focus{};
  const auto model=spacehome::select(*space,nullptr,spacealert::Coverage::Unknown,now,0,focus);
  save("space-weather",[&](Canvas& c){portrait::space(c,*space,{},model,now,true,false,nullptr,spacealert::Coverage::Unknown);});
  constexpr const char* tabs[]={"space-weather-detail","space-weather-aurora-detail","space-weather-alert-detail",
    "space-weather-history-detail","space-weather-nict-detail"};
  auto combined=std::make_unique<scenedata::SpaceWeather>(*space);
  combined->nict=alerts->nict;
  for(int i=0;i<5;++i)
    save(tabs[i],[&](Canvas& c){portrait::space(c,*combined,{i},model,i>=2?alertsNow:now,true,true,alerts.get(),alerts->coverage);});
  for(int i=1;i<=3;++i)
    save("space-detail-observation-"+std::to_string(i),[&](Canvas& c){portrait::space(c,*space,
      {0,scenerender::SpaceObservation(i)},model,now,true,true,alerts.get(),alerts->coverage);});

  auto rail=std::make_unique<dailydata::Railway>();
  auto fuel=std::make_unique<dailydata::FuelPrices>();
  auto living=std::make_unique<dailydata::CostOfLiving>();
  auto outdoor=std::make_unique<dailydata::OutdoorConditions>();
  auto daily=[&](const std::string& file,auto& data){
    load(root+"daily-life-fixtures/"+file+".json",data,[&](auto b,auto n,auto& d){return dailydata::decode(b,n,now,d);});
  };
  daily("transit",*rail);daily("fuel_prices",*fuel);daily("cost_of_living",*living);daily("outdoor_conditions",*outdoor);
  save("transit",[&](Canvas& c){portrait::railway(c,*rail,{},now,true,false);});
  for(int i=0;i<4;++i)
    save("transit-detail-"+std::to_string(i+1),[&](Canvas& c){portrait::railway(c,*rail,{i},now,true,true);});
  save("fuel-prices",[&](Canvas& c){portrait::fuelPrices(c,*fuel,{},now,true,false);});
  for(int i=0;i<2;++i)
    save("fuel-prices-detail-"+std::to_string(i+1),[&](Canvas& c){portrait::fuelPrices(c,*fuel,{i},now,true,true);});
  save("cost-of-living",[&](Canvas& c){portrait::costOfLiving(c,*living,{},now,true,false);});
  for(int i=0;i<3;++i)
    save("cost-of-living-detail-"+std::to_string(i+1),[&](Canvas& c){portrait::costOfLiving(c,*living,{i},now,true,true);});
  save("outdoor-conditions",[&](Canvas& c){portrait::outdoor(c,*outdoor,{},now,true,false);});
  for(int i=0;i<4;++i)
    save("outdoor-conditions-detail-"+std::to_string(i+1),[&](Canvas& c){portrait::outdoor(c,*outdoor,{i},now,true,true);});

  auto infrastructure=std::make_unique<infra::Snapshot>();
  auto incident=std::make_unique<infra::Detail>();
  load(root+"readme-fixture/summary.json",*infrastructure,infra::decodeSummary);
  load(root+"readme-fixture/regions.json",*infrastructure,infra::decodeRegions);
  load(root+"readme-fixture/world.json",*infrastructure,infra::decodeWorld);
  load(root+"readme-fixture/detail.json",*incident,infra::decodeDetail);
  save("infra",[&](Canvas& c){portrait::renderInfraHome(c,*infrastructure,infra::View::Services);});
  save("infra-incident",[&](Canvas& c){portrait::renderInfraHome(c,*infrastructure,infra::View::Services,false,1);});
  save("infra-world",[&](Canvas& c){portrait::renderInfraHome(c,*infrastructure,infra::View::World);});
  save("infra-services-detail",[&](Canvas& c){portrait::renderInfraServices(c,*infrastructure);});
  save("infra-services-detail-page2",[&](Canvas& c){
    portrait::renderInfraServices(c,*infrastructure,portrait::infraServiceRows);
  });
  save("infra-world-detail",[&](Canvas& c){portrait::renderInfraWorld(c,*infrastructure);});
  save("infra-aws-detail",[&](Canvas& c){portrait::renderInfraAws(c,*infrastructure);});
  save("infra-aws-detail-page2",[&](Canvas& c){
    portrait::renderInfraAws(c,*infrastructure,false,portrait::infraAwsRows);
  });
  int64_t asOf=0;
  if(!ambient::isoEpoch(incident->event.updatedAt,asOf))
    throw std::runtime_error("Missing event fixture timestamp");
  auto pagedIncident=*incident;
  pagedIncident.count=infra::kUpdates;
  std::strcpy(pagedIncident.updates[2].at,"2026-12-20T01:41:00Z");
  std::strcpy(pagedIncident.updates[2].text,"開発用の合成記録。最初の報告を受信しました。");
  save("infra-event-detail",[&](Canvas& c){portrait::renderInfraDetail(c,pagedIncident,asOf);});
  save("infra-event-detail-page2",[&](Canvas& c){
    portrait::renderInfraDetail(c,pagedIncident,asOf,portrait::infraUpdateRows);
  });
  save("infra-loading-detail",[&](Canvas& c){portrait::renderInfraDetailPending(c);});

  save("infra-failure-detail",[&](Canvas& c){portrait::renderInfraDetailPending(c,true);});
  save("infra-stale",[&](Canvas& c){portrait::renderInfraHome(c,*infrastructure,infra::View::Services,false,0,true);});
  auto health=std::make_unique<internet_health::WorldSnapshot>();
  auto healthDetail=std::make_unique<internet_health::WorldDetail>();
  load("tests/fixtures/internet-health/world-synthetic.json",*health,internet_health::decodeWorldSummary);
  load("tests/fixtures/internet-health/world-detail-synthetic.json",*healthDetail,[&](auto b,auto n,auto& d){
    return internet_health::decodeWorldDetail(b,n,healthNow,d);});
  save("internet-health",[&](Canvas& c){portrait::internetHealth(c,*health,healthDetail.get(),"JP",false,0,true,healthNow,false);});
  save("internet-health-detail",[&](Canvas& c){portrait::internetHealth(c,*health,healthDetail.get(),"JP",true,2,true,healthNow,true);});

  ambient::Meta meta;
  meta.observedAt=classic.nowEpoch-60;meta.fetchedAt=classic.nowEpoch-12;meta.expiresAt=classic.nowEpoch+300;
  auto journey=std::make_unique<home_services::JourneyV2>();
  journey->base.meta=meta;journey->extrasValid=true;journey->locationConsent=home_services::Consent::Granted;
  auto& extra=journey->extras;
  extra.movingSeconds={5070,true};extra.stoppedSeconds={1850,true};
  extra.averageSpeedMps={6.4,true};extra.maxSpeedMps={11.3,true};
  extra.validPoints={86,true};extra.acceptedSegments={83,true};extra.loggerValid=true;
  extra.logger.batteryPct={81.2,true};extra.logger.accuracyM={8,true};extra.logger.rsrpDbm={-88,true};
  extra.logger.rsrqDb={-9,true};extra.logger.snrDb={15,true};
  extra.logger.locationSourceValid=true;std::strcpy(extra.logger.locationSource,"gnss");
  for(int i=0;i<7;++i){
    auto& entry=extra.days[i];const auto date=std::string("2026-12-")+std::to_string(14+i);
    std::strcpy(entry.date,date.c_str());
    entry.distanceKm={i==6?32.8:17.0+i*6,true};
    entry.status=i==6?home_services::Freshness::Partial:home_services::Freshness::Fresh;
  }
  extra.dayCount=7;
  auto journeyData=classic;
#if defined(PIXOVUE_OBSERVATORY_AFTER)
  const auto journeyMap=journeyPreviewMap();
  if(!journeyMap->empty()){
    journeyData.journeyMap=std::shared_ptr<const uint8_t>(journeyMap,journeyMap->data());
    journeyData.journeyMapSize=journeyMap->size();
  }
#endif
  for(const auto& page:std::array<std::pair<v2::Page,const char*>,4>{{
      {v2::Page::Home,"journey"},{v2::Page::JourneyMap,"journey-map-detail"},
      {v2::Page::JourneyHistory,"journey-history-detail"},{v2::Page::JourneyLogger,"journey-logger-detail"}}})
    save(page.second,[&](Canvas& c){v2::Ui ui;ui.page=page.first;
#if defined(PIXOVUE_OBSERVATORY_AFTER)
      ui.syntheticJourneyMap=true;
#endif
      portrait::journey(c,journeyData,journey.get(),ui);});
  auto altitude=std::make_unique<home_services::ElevationProfile>();
  altitude->meta=meta;altitude->consent=home_services::Consent::Granted;altitude->status=home_services::Freshness::Fresh;
  altitude->count=48;
  altitude->ascentM={280,true};altitude->descentM={173,true};
  for(size_t i=0;i<altitude->count;++i)
    altitude->samples[i]={classic.nowEpoch-3600+int64_t(i)*75,float(110+3*i+36*std::sin(i*.18)),0,
      true,i!=17,false,false,home_services::AltitudeReference::Ellipsoid};
  save("journey-altitude-detail",[&](Canvas& c){v2::Ui ui;ui.nowEpoch=classic.nowEpoch;ui.elevationEnabled=true;
    portrait::journeyAltitude(c,altitude.get(),ui);});
  auto cost=std::make_unique<home_services::CostV2>();
  cost->base.meta=meta;std::strcpy(cost->base.date,classic.costDate.c_str());
  cost->articles.todaySummarized={47,true};cost->articles.monthSummarized={1290,true};
  auto costData=classic;costData.nowEpoch=0;
  v2::Ui costUi;costUi.costBudgetUsd=200;costUi.nowEpoch=classic.nowEpoch;
  cost->coverage=home_services::CostV2::Coverage::Complete;
  cost->sameCutoffYesterday.complete=true;cost->sameCutoffYesterday.usd={3.75,true};
  cost->comparison.yesterdayPct={1.87,true};cost->providerCount=2;
  auto& evaluate=cost->evaluationDetail;evaluate.accepted={40,true};evaluate.evaluated={47,true};
  evaluate.acceptedPct={85.1,true};evaluate.factsTokensPerArticle={412,true};
  std::strcpy(evaluate.coverage,"complete");evaluate.coverageValid=true;
  for(int i=0;i<2;++i){
    auto& item=cost->providers[i];std::strcpy(item.provider,i?"API B":"API A");
    item.usd={i?1.28:2.54,true};
    item.calls={unsigned(i?29:52),true};
  }
  cost->dayCount=14;
  for(int i=0;i<14;++i){
    auto& item=cost->days[i];std::strcpy(item.date,(std::string("2026-12-")+(i<4?"0":"")+std::to_string(6+i)).c_str());
    item.usd={2.1+.12*i+.6*std::sin(i*1.2),true};item.complete=true;
  }
  for(const auto& page:std::array<std::pair<v2::Page,const char*>,4>{{
      {v2::Page::Home,"cost"},{v2::Page::CostHistory,"cost-history-detail"},
      {v2::Page::CostProviders,"cost-providers-detail"},{v2::Page::CostEvaluation,"cost-evaluation-detail"}}})
    save(page.second,[&](Canvas& c){auto ui=costUi;ui.page=page.first;portrait::cost(c,costData,cost.get(),ui);});
  const auto landscapeCost=[&](Canvas& c){
    home::background(c,home::Tone::Blue,true);
    v2::cost(c,costData,cost.get(),costUi);
  };
  landscape("cost",landscapeCost);
  for(auto& row:cost->days){row.complete=false;row.observed=true;}
  save("cost-observed",[&](Canvas& c){portrait::cost(c,costData,cost.get(),costUi);});
  landscape("cost-observed",landscapeCost);
  cost->dayCount=0;
  save("cost-collecting",[&](Canvas& c){portrait::cost(c,costData,cost.get(),costUi);});
  landscape("cost-collecting",landscapeCost);
  auto basic=std::make_unique<home_services::CostV2>();
  basic->base=cost->base;basic->articles=cost->articles;
  basic->evaluation.today={61,true};basic->evaluation.acceptedToday={32,true};
#if defined(PIXOVUE_ALL_SCREENS)
  save("cost-summary-only",[&](Canvas& c){portrait::cost(c,costData,basic.get(),costUi);});
#endif
  basic->base.meta.expiresAt=classic.nowEpoch-5;
  save("cost-update-wait",[&](Canvas& c){portrait::cost(c,costData,basic.get(),costUi);});
  auto own=std::make_unique<home_services::MyInfraV2>();
  own->meta=meta;own->checkedAt=classic.nowEpoch-84;
  own->serviceCount=3;
  constexpr const char* names[]={"合成ニュース配信","合成サイト","合成位置ログ"};
  for(int i=0;i<3;++i){
    auto& item=own->services[i];std::strcpy(item.name,names[i]);
    item.state=i==0?home_services::MyInfraState::Degraded:i==1?home_services::MyInfraState::Ok:home_services::MyInfraState::Unknown;
    item.checkedAtValid=true;std::strcpy(item.checkedAt,"2026-12-20T04:39:00Z");
    item.expiresAtValid=true;std::strcpy(item.expiresAt,"2026-12-20T04:56:00Z");
    if(i==0){std::strcpy(item.reasonCode,"processing_delayed");item.reasonCodeValid=true;item.lagSeconds={540,true};}
  }
  landscape("my-infra",[&](Canvas& c){home::background(c,home::Tone::Blue,true);
      v2::myInfra(c,own.get(),classic.nowEpoch);});
  save("my-infra",[&](Canvas& c){portrait::myInfra(c,own.get(),classic.nowEpoch);});
  save("my-infra-list-detail",[&](Canvas& c){portrait::myInfra(c,own.get(),classic.nowEpoch,{v2::Page::MyInfraAttention});});
  save("my-infra-service-detail",[&](Canvas& c){portrait::myInfra(c,own.get(),classic.nowEpoch,{v2::Page::MyInfraService});});
}
