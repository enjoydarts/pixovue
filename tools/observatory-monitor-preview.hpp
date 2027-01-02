#pragma once

#include "portrait-scenes-preview.hpp"

// Included by observatory-preview.cpp after infra-preview.cpp has supplied Preview,
// fixture helpers, and the shared synthetic data used by the rotation preview.

template<class Save>
void observatoryMonitorPreviews(Save save) {
  using namespace pixovue;
  using namespace portrait_preview;
  constexpr int64_t now=1798005600,healthNow=1797919800,alertsNow=1798200000;
  const std::string root="build/ui-audit/fixtures/";
  auto earth=std::make_unique<scenedata::Earth>();
  auto air=std::make_unique<scenedata::AirQuality>();
  auto space=std::make_unique<scenedata::SpaceWeather>();
  readJson(root+"new-scene-fixtures/earth.json",*earth,scenedata::decodeEarth,now);
  readJson(root+"new-scene-fixtures/air_quality.json",*air,scenedata::decodeAirQuality,now);
  readJson(root+"new-scene-fixtures/space_weather.json",*space,scenedata::decodeSpaceWeather,now);
  const auto image=syntheticSatellitePng();
  auto& satellite=earth->satellite;
  satellite.available=true;satellite.observedAt=now-1800;satellite.fetchedAt=now;
  satellite.expiresAt=now+3600;satellite.japanRegion=true;
  std::strcpy(satellite.assetId,"synthetic-image");
  std::strcpy(satellite.attribution,"開発用合成画像 / TEST PATTERN");
  save("earth",[&](Canvas& c){scenerender::earthHome(c,*earth,{},now,true);});
  save("earth-detail",[&](Canvas& c){scenerender::earth(c,*earth,{},now,true);});
  auto staleEarth=*earth;staleEarth.meta.stale=true;staleEarth.meta.fetchedAt=now-8*3600;
  save("earth-stale",[&](Canvas& c){scenerender::earthHome(c,staleEarth,{},now,true);});
  save("satellite",[&](Canvas& c){scenerender::earthHome(c,*earth,{1},now,true,image.data(),image.size());});
  save("satellite-awaiting",[&](Canvas& c){scenerender::earthHome(c,*earth,{1},now,true);});
  save("satellite-expired",[&](Canvas& c){scenerender::earthHome(c,*earth,{1},now+3601,true,image.data(),image.size());});
  save("day-night",[&](Canvas& c){const auto astro=classicData();scenerender::earthHome(c,*earth,{2},now,true,nullptr,0,false,&astro);});

  save("air-quality",[&](Canvas& c){scenerender::airHome(c,*air,{},now,true);});
  for(int i=0;i<3;++i)save("air-quality-detail-"+std::to_string(i+1),[&](Canvas& c){
    scenerender::air(c,*air,{i},now,true);
  });
  auto unavailableAir=scenedata::AirQuality{};
  save("air-quality-unavailable",[&](Canvas& c){scenerender::airHome(c,unavailableAir,{},now,true);});
  auto staleAir=*air;staleAir.meta.stale=true;staleAir.meta.fetchedAt=now-8*3600;
  save("air-quality-stale",[&](Canvas& c){scenerender::airHome(c,staleAir,{},now,true);});

  auto alerts=std::make_unique<spacealert::Snapshot>();
  load("tests/fixtures/space-weather/alerts.json",*alerts,[&](auto b,auto n,auto& d){
    return spacealert::decodeSpaceAlerts(b,n,alertsNow,d);
  });
  spacehome::Focus focus{};
  const auto model=spacehome::select(*space,alerts.get(),alerts->coverage,now,0,focus,alerts->synthetic);
  save("space-weather",[&](Canvas& c){spacehome::render(c,model,true);});
  save("space-weather-detail",[&](Canvas& c){scenerender::space(c,*space,{},now,true,alerts.get(),alerts->coverage);});
  constexpr const char* observationIds[]={"space-detail-observation-1","space-detail-observation-2","space-detail-observation-3"};
  constexpr scenerender::SpaceObservation observations[]={scenerender::SpaceObservation::Solar,
    scenerender::SpaceObservation::Geomagnetic,scenerender::SpaceObservation::Radiation};
  for(size_t i=0;i<std::size(observations);++i)save(observationIds[i],[&](Canvas& c){
    scenerender::space(c,*space,{0,observations[i]},now,true,alerts.get(),alerts->coverage);
  });
  constexpr const char* viewIds[]={"", "space-weather-aurora-detail", "space-weather-alert-detail",
    "space-weather-history-detail", "space-weather-nict-detail"};
  for(int i=1;i<=4;++i)save(viewIds[i],[&](Canvas& c){
    scenerender::space(c,*space,{i},now,true,alerts.get(),alerts->coverage);
  });

  auto infrastructure=std::make_unique<infra::Snapshot>();
  auto incident=std::make_unique<infra::Detail>();
  load(root+"readme-fixture/summary.json",*infrastructure,infra::decodeSummary);
  load(root+"readme-fixture/regions.json",*infrastructure,infra::decodeRegions);
  load(root+"readme-fixture/world.json",*infrastructure,infra::decodeWorld);
  load(root+"readme-fixture/detail.json",*incident,infra::decodeDetail);
  save("infra",[&](Canvas& c){infra::renderHome(c,*infrastructure,infra::View::Services);});
  save("infra-incident",[&](Canvas& c){infra::renderHome(c,*infrastructure,infra::View::Services,false,1);});
  save("infra-world",[&](Canvas& c){infra::renderHome(c,*infrastructure,infra::View::World);});
  save("infra-aws",[&](Canvas& c){infra::renderHome(c,*infrastructure,infra::View::Aws);});
  save("infra-services-detail",[&](Canvas& c){infra::renderServices(c,*infrastructure,1280,800);});
#ifdef PIXOVUE_OBSERVATORY_AFTER
  constexpr auto pageOffset=infra::kServicesPerPage;
#else
  constexpr auto pageOffset=12;
#endif
  save("infra-services-detail-page2",[&](Canvas& c){infra::renderServices(c,*infrastructure,1280,800,pageOffset);});
  save("infra-world-detail",[&](Canvas& c){infra::renderWorld(c,*infrastructure,1280,800);});
  save("infra-aws-detail",[&](Canvas& c){infra::renderAws(c,*infrastructure,1280,800);});
  auto extendedRegions=*infrastructure;
  constexpr const char* regionIds[]={"ap-southeast-2","sa-east-1","ca-central-1"};
  constexpr const char* regionNames[]={"シドニー","サンパウロ","カナダ中部"};
  const size_t nextRegion=std::max<size_t>(extendedRegions.regionCount,8);
  for(size_t i=0;i<std::size(regionIds)&&nextRegion+i<std::size(extendedRegions.regions);++i){
    auto& region=extendedRegions.regions[nextRegion+i];
    std::strcpy(region.id,regionIds[i]);std::strcpy(region.name,regionNames[i]);
    std::strcpy(region.quality,i==2?"partial":"fresh");
    std::strcpy(region.severity,i==2?"unknown":"operational");
    std::strcpy(region.lastSuccess,extendedRegions.lastSuccess);
    region.covered=i==2?0:5;
    extendedRegions.regionCount=nextRegion+i+1;
  }
  save("infra-aws-detail-page2",[&](Canvas& c){infra::renderAws(c,extendedRegions,1280,800,false,nextRegion);});
  save("infra-event-detail",[&](Canvas& c){infra::renderDetail(c,*incident,1280,800);});
  auto pagedIncident=*incident;pagedIncident.count=2;pagedIncident.nextCursor[0]='\0';
  std::strcpy(pagedIncident.updates[0].at,"2026-12-20T01:41:00Z");
  std::strcpy(pagedIncident.updates[0].text,"開発用の合成記録。最初の報告を受信しました。");
  std::strcpy(pagedIncident.updates[1].at,"2026-12-20T01:36:00Z");
  std::strcpy(pagedIncident.updates[1].text,"開発用の合成記録。提供元から追加情報を受信しました。");
  save("infra-event-detail-page2",[&](Canvas& c){infra::renderDetail(c,pagedIncident,1280,800);});
  save("infra-loading-detail",[&](Canvas& c){infra::renderDetailPending(c,1280,800);});
  save("infra-failure-detail",[&](Canvas& c){infra::renderDetailPending(c,1280,800,true);});
  auto staleInfra=*infrastructure;
  for(size_t i=0;i<staleInfra.serviceCount;++i)std::strcpy(staleInfra.services[i].quality,"stale");
  save("infra-stale",[&](Canvas& c){infra::renderHome(c,staleInfra,infra::View::Services,false,0,true);});
  auto unknownInfra=*infrastructure;unknownInfra.available=false;
  save("infra-unavailable",[&](Canvas& c){infra::renderHome(c,unknownInfra,infra::View::Services);});

  auto health=std::make_unique<internet_health::WorldSnapshot>();
  auto healthDetail=std::make_unique<internet_health::WorldDetail>();
  load("tests/fixtures/internet-health/world-synthetic.json",*health,internet_health::decodeWorldSummary);
  load("tests/fixtures/internet-health/world-detail-synthetic.json",*healthDetail,[&](auto b,auto n,auto& d){
    return internet_health::decodeWorldDetail(b,n,healthNow,d);
  });
  save("internet-health",[&](Canvas& c){internet_health::renderHome(c,*health,healthDetail.get(),"JP",false,0,true,
    healthNow,true);});
  save("internet-health-ipv4",[&](Canvas& c){internet_health::renderHome(c,*health,healthDetail.get(),"JP",false,0,true,
    healthNow,true);});
  save("internet-health-ipv6",[&](Canvas& c){internet_health::renderHome(c,*health,healthDetail.get(),"JP",true,2,true,
    healthNow,true);});
  save("internet-health-detail",[&](Canvas& c){internet_health::renderWorld(c,*health,healthDetail.get(),"JP",false,0,true,
    healthNow);});
  save("internet-health-detail-ipv4",[&](Canvas& c){internet_health::renderWorld(c,*health,healthDetail.get(),"JP",false,0,true,
    healthNow);});
  save("internet-health-ipv6-detail",[&](Canvas& c){internet_health::renderWorld(c,*health,healthDetail.get(),"JP",true,2,true,
    healthNow);});
  auto unavailableHealth=*health;unavailableHealth.unavailable=true;
  save("internet-health-ipv4-unavailable",[&](Canvas& c){internet_health::renderHome(c,unavailableHealth,nullptr,"JP",false,0,true,
    healthNow,true);});
}

template<class Save>
void observatoryExtraMonitorPortrait(Save save) {
  using namespace pixovue;
  using namespace portrait_preview;
  constexpr int64_t now=1797919800;
  auto health=std::make_unique<internet_health::WorldSnapshot>();
  auto detail=std::make_unique<internet_health::WorldDetail>();
  load("tests/fixtures/internet-health/world-synthetic.json",*health,internet_health::decodeWorldSummary);
  load("tests/fixtures/internet-health/world-detail-synthetic.json",*detail,[&](auto b,auto n,auto& d){
    return internet_health::decodeWorldDetail(b,n,now,d);
  });
  save("internet-health-ipv6",[&](Canvas& c){
    portrait::internetHealth(c,*health,detail.get(),"JP",true,2,true,now,false);
  });
}
