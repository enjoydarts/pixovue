#pragma once

// Synthetic horizontal canvases for the D1001 Observatory services. The
// caller owns status overlays and the common close affordance.
template<class Save>
void observatoryServicePreviews(Save save) {
  using namespace pixovue;
  constexpr int64_t now=1798005600; // 2026-12-23 06:00 UTC
  const auto meta=[&](){
    ambient::Meta value{};value.available=true;value.observedAt=now-60;
    value.fetchedAt=now-20;value.expiresAt=now+600;return value;
  };

  Data home{};home.nowEpoch=now;home.time="15:00";home.date="2026-12-23";
  home.journey="合成市";home.journeyObserved="13:40 JST";home.journeyDistanceValid=true;
  home.journeyDistanceKm=32.8;home.journeyRouteStatus="available";
  home.journeyPath={{120,820},{210,760},{250,630},{380,680},{465,580},{470,390},
                    {-1,-1},{540,330},{645,290},{700,310},{865,190}};
#if defined(PIXOVUE_OBSERVATORY_AFTER)
  const auto mapBytes=journeyPreviewMap();
#else
  const auto mapBytes=std::make_shared<const std::vector<uint8_t>>(syntheticSatellitePng());
#endif
  if(!mapBytes->empty()){
    home.journeyMap=std::shared_ptr<const uint8_t>(mapBytes,mapBytes->data());
    home.journeyMapSize=mapBytes->size();
  }

  v2::JourneyV2 journey{};journey.base.meta=meta();journey.extrasValid=true;
  journey.locationConsent=home_services::Consent::Granted;
  journey.extras.movingSeconds={5040,true};journey.extras.stoppedSeconds={1850,true};
  journey.extras.averageSpeedMps={6.4,true};journey.extras.maxSpeedMps={11.3,true};
  journey.extras.validPoints={86,true};journey.extras.acceptedSegments={83,true};
  journey.extras.distanceStatusValid=true;std::strcpy(journey.extras.distanceStatus,"valid");
  journey.extras.loggerValid=true;journey.extras.logger.batteryPct={81,true};
  journey.extras.logger.accuracyM={8.2,true};journey.extras.logger.rsrpDbm={-88,true};
  journey.extras.logger.rsrqDb={-9,true};journey.extras.logger.snrDb={15,true};
  journey.extras.logger.chargingStateValid=true;std::strcpy(journey.extras.logger.chargingState,"charging");
  journey.extras.logger.locationSourceValid=true;std::strcpy(journey.extras.logger.locationSource,"gnss");
  std::strcpy(journey.extras.logger.lastLocationAt,"2026-12-23T05:58:00Z");
  journey.extras.logger.lastLocationValid=true;
  journey.extras.dayCount=7;
  for(int i=0;i<7;++i){
    auto& day=journey.extras.days[i];
    std::snprintf(day.date,sizeof(day.date),"2026-12-%02d",17+i);
    day.distanceKm={i==6?32.8:17.3+i*1.7,true};
    day.status=i==6?home_services::Freshness::Partial:home_services::Freshness::Fresh;
  }
  v2::ElevationProfile altitude{};altitude.meta=meta();altitude.status=home_services::Freshness::Fresh;
  altitude.consent=home_services::Consent::Granted;std::strcpy(altitude.date,"2026-12-23");
  altitude.ascentM={214,true};altitude.descentM={203,true};altitude.count=8;
  for(int i=0;i<8;++i){auto& sample=altitude.samples[i];sample.at=now-7*3600+i*3600;
    sample.atValid=true;sample.valid=true;sample.altitudeM=142+i*22;sample.terrainValid=true;
    sample.terrainElevationM=sample.altitudeM-14;sample.altitudeReference=home_services::AltitudeReference::Orthometric;}

  v2::Ui journeyUi;
#if defined(PIXOVUE_OBSERVATORY_AFTER)
  journeyUi.syntheticJourneyMap=true;
#endif
  save("journey",[&](Canvas& c){v2::journey(c,home,&journey,journeyUi);});
  save("journey-map-detail",[&](Canvas& c){auto ui=journeyUi;ui.page=v2::Page::JourneyMap;v2::journey(c,home,&journey,ui);});
  save("journey-history-detail",[&](Canvas& c){auto ui=journeyUi;ui.page=v2::Page::JourneyHistory;v2::journey(c,home,&journey,ui);});
  save("journey-logger-detail",[&](Canvas& c){auto ui=journeyUi;ui.page=v2::Page::JourneyLogger;v2::journey(c,home,&journey,ui);});
  auto elevationUi=v2::Ui{};elevationUi.page=v2::Page::JourneyAltitude;elevationUi.nowEpoch=now;
  elevationUi.elevationEnabled=true;
  save("journey-altitude-detail",[&](Canvas& c){v2::journeyAltitude(c,&altitude,elevationUi);});
  auto noMap=home;noMap.journeyMap.reset();noMap.journeyMapSize=0;noMap.journeyRouteStatus="insufficient";
  save("journey-missing-map",[&](Canvas& c){v2::journey(c,noMap,&journey);});

  home.costValid=true;home.todayUsd=3.82;home.monthUsd=104.27;home.todayCalls=81;
  home.monthCalls=2443;home.costObserved="13:40 JST";home.costDate="2026-12-23";
  v2::CostV2 cost{};cost.base.meta=meta();cost.base.meta.available=true;
  cost.base.meta.observedAt=now-60;cost.base.meta.fetchedAt=now-20;cost.base.meta.expiresAt=now+600;
  cost.executionScopeValid=true;std::strcpy(cost.executionScope,"Pixovue API");
  cost.asOfValid=true;std::strcpy(cost.asOf,"2026-12-23T05:59:00Z");
  cost.coverage=v2::CostV2::Coverage::Complete;
  cost.articles.todaySummarized={47,true};cost.articles.monthSummarized={638,true};
  cost.articleCost.usdPerArticle={0.081,true};cost.comparison.yesterdayPct={1.87,true};
  cost.sameCutoffYesterday.usd={3.75,true};cost.sameCutoffYesterday.complete=true;
  cost.sameCutoff7d.usd={3.62,true};cost.sameCutoff7d.complete=true;cost.comparison.sevenDayMeanPct={5.5,true};
  cost.evaluationDetail.evaluated={540,true};cost.evaluationDetail.accepted={460,true};
  cost.evaluationDetail.acceptedPct={85.2,true};std::strcpy(cost.evaluationDetail.coverage,"complete");
  cost.evaluationDetail.coverageValid=true;
  std::strcpy(cost.evaluationDetail.judgeVersion,"judge-v2");
  std::strcpy(cost.evaluationDetail.from,"2026-12-01T00:00:00Z");
  std::strcpy(cost.evaluationDetail.to,"2026-12-23T05:40:00Z");
  cost.evaluationDetail.factsTokensPerArticle={1650,true};cost.operations.backlog={12,true};
  cost.operations.lastSuccessAt[0]=0;
  cost.providerCount=2;std::strcpy(cost.providers[0].provider,"Provider A");
  cost.providers[0].usd={2.54,true};cost.providers[0].calls={52,true};cost.providers[0].articles={31,true};
  std::strcpy(cost.providers[1].provider,"Provider B");cost.providers[1].usd={1.28,true};
  cost.providers[1].calls={29,true};cost.providers[1].articles={16,true};
  cost.dayCount=14;
  for(int i=0;i<14;++i){auto& day=cost.days[i];std::snprintf(day.date,sizeof(day.date),"2026-12-%02d",i+9);
    day.usd={2.1+(i%5)*.37,true};day.complete=i!=3;day.observed=i==3;}
  std::strcpy(cost.base.date,home.costDate.c_str());
  auto costData=home;costData.nowEpoch=0;
  auto costUi=v2::Ui{};costUi.nowEpoch=now;costUi.costBudgetUsd=200;
  save("cost",[&](Canvas& c){v2::cost(c,costData,&cost,costUi);});
  costUi.page=v2::Page::CostHistory;save("cost-history-detail",[&](Canvas& c){v2::cost(c,costData,&cost,costUi);});
  costUi.page=v2::Page::CostProviders;save("cost-providers-detail",[&](Canvas& c){v2::cost(c,costData,&cost,costUi);});
  costUi.page=v2::Page::CostEvaluation;save("cost-evaluation-detail",[&](Canvas& c){v2::cost(c,costData,&cost,costUi);});
  auto collecting=cost;collecting.dayCount=0;
  costUi.page=v2::Page::Home;save("cost-collecting",[&](Canvas& c){v2::cost(c,costData,&collecting,costUi);});
  auto observed=cost;for(size_t i=0;i<observed.dayCount;++i){observed.days[i].complete=false;observed.days[i].observed=true;}
  save("cost-observed",[&](Canvas& c){v2::cost(c,costData,&observed,costUi);});
  // The unextended summary supplies article and evaluation counts even without provider data.
  auto basic=v2::CostV2{};basic.base=cost.base;
  basic.asOfValid=cost.asOfValid;std::strcpy(basic.asOf,cost.asOf);
  basic.articles=cost.articles;
  basic.evaluation.today={61,true};basic.evaluation.acceptedToday={32,true};
  save("cost-summary-only",[&](Canvas& c){v2::cost(c,costData,&basic,costUi);});
  basic.base.meta.expiresAt=now-1;
  save("cost-update-wait",[&](Canvas& c){v2::cost(c,costData,&basic,costUi);});

  v2::MyInfraV2 infra{};infra.meta=meta();infra.checkedAt=now-60;infra.serviceCount=8;infra.total=8;
  const char* serviceNames[]={"Sifto","Linkrovia","GeoLogKit","Trendivis","Pixovue","Search API","Worker","Gallery"};
  for(unsigned i=0;i<infra.serviceCount;++i){auto& row=infra.services[i];
    std::strcpy(row.name,serviceNames[i]);std::strcpy(row.checkedAt,"2026-12-23T05:59:00Z");
    std::strcpy(row.expiresAt,"2026-12-23T06:04:00Z");row.checkedAtValid=row.expiresAtValid=true;
    row.state=v2::MyInfraState::Ok;}
  infra.services[1].state=v2::MyInfraState::Unknown;
  auto& delayed=infra.services[3];delayed.state=v2::MyInfraState::Degraded;
  std::strcpy(delayed.reasonCode,"processing_delayed");delayed.reasonCodeValid=true;delayed.lagSeconds={1080,true};
  auto& outage=infra.services[5];outage.state=v2::MyInfraState::Outage;
  std::strcpy(outage.reasonCode,"upstream_outage");outage.reasonCodeValid=true;
  auto infraUi=v2::Ui{};
  save("my-infra",[&](Canvas& c){v2::myInfra(c,&infra,now,infraUi);});
  infraUi.page=v2::Page::MyInfraAttention;save("my-infra-list-detail",[&](Canvas& c){v2::myInfra(c,&infra,now,infraUi);});
  infraUi.page=v2::Page::MyInfraService;infraUi.selected=3;
  save("my-infra-service-detail",[&](Canvas& c){v2::myInfra(c,&infra,now,infraUi);});

  const auto fixture=[&](const char* file,auto& target){
    const auto bytes=readFile(std::string("build/ui-audit/fixtures/daily-life-fixtures/")+file+".json");
    if(bytes.empty()||!dailydata::decode(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),now,target))
      throw std::runtime_error(std::string("Cannot decode D1001 daily preview fixture: ")+file);
  };
  dailydata::Railway rail{};fixture("transit",rail);daily_render::RailUi railUi{};
  save("transit",[&](Canvas& c){daily_render::railwayHome(c,rail,railUi,now,true);});
  for(int view=0;view<4;++view){railUi.view=view;railUi.page=0;railUi.selected=view==1||view==2?0:-1;
    save(std::string("transit-detail-")+std::to_string(view+1),[&](Canvas& c){daily_render::railway(c,rail,railUi,now,true);});}

  dailydata::FuelPrices fuel{};fixture("fuel_prices",fuel);daily_render::FuelUi fuelUi{};
  save("fuel-prices",[&](Canvas& c){daily_render::fuelHome(c,fuel,fuelUi,now,true);});
  fuelUi.view=0;save("fuel-prices-detail-1",[&](Canvas& c){daily_render::fuelPrices(c,fuel,fuelUi,now,true);});
  fuelUi.view=1;save("fuel-prices-detail-2",[&](Canvas& c){daily_render::fuelPrices(c,fuel,fuelUi,now,true);});

  dailydata::CostOfLiving living{};fixture("cost_of_living",living);daily_render::CostUi livingUi{};
  save("cost-of-living",[&](Canvas& c){daily_render::costHome(c,living,livingUi,now,true);});
  for(int view=0;view<3;++view){livingUi.view=view;livingUi.selected=0;livingUi.period=2;
    save(std::string("cost-of-living-detail-")+std::to_string(view+1),[&](Canvas& c){daily_render::cost(c,living,livingUi,now,true);});}

  dailydata::OutdoorConditions outdoor{};fixture("outdoor_conditions",outdoor);daily_render::OutdoorUi outdoorUi{};
  save("outdoor-conditions",[&](Canvas& c){daily_render::outdoorHome(c,outdoor,outdoorUi,now,true);});
  for(int metric=0;metric<4;++metric){outdoorUi.metric=metric;
    save(std::string("outdoor-conditions-detail-")+std::to_string(metric+1),[&](Canvas& c){daily_render::outdoor(c,outdoor,outdoorUi,now,true);});}
}
