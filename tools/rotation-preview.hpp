#pragma once

#include <filesystem>
#include "PortraitDisaster.hpp"
#include "PortraitScenes.hpp"
#include "portrait-settings-preview.hpp"
#include "portrait-scenes-preview.hpp"

template<class Save>
void portraitAlertPreviews(Save save) {
  namespace pd=disaster_render::portrait;
  auto stamp=[](const char* value){
    int64_t epoch=0;
    return ambient::isoEpoch(value,epoch)?fixtureTimestamp(epoch).substr(5):std::string("12/20 13:41");
  };
  save("clock-banner",[](Canvas& c){
    portrait::classic(c,SceneId::Clock,portrait_preview::classicData(),false,true);
    disaster_render::drawBanner(c,rgb(0xb64c40),"大雨警報　訓練用の監視地域",disaster_render::Reception::Receiving);
  });
  save("weather-banner-long",[](Canvas& c){
    portrait::classic(c,SceneId::Weather,portrait_preview::classicData(),false,true);
    disaster_render::drawBanner(c,rgb(0xb64c40),"大雨警報　土砂災害・浸水害　合成市沿岸部・山間部・川沿いの地域　ほか3件",disaster_render::Reception::Receiving);
  });
  save("forecast-banner-disconnected",[](Canvas& c){
    auto forecast=portrait_preview::classicData();
    forecast.theme=Theme::Dark;
    portrait::classic(c,SceneId::Forecast,forecast,false,true);
    disaster_render::drawBanner(c,rgb(0x657c8b),"気象警報　発表なし　合成市",disaster_render::Reception::Disconnected);
  });
  save("space-weather-interrupt",[](Canvas& c){
    home::background(c,home::Tone::Blue,true);
    spacealert::Event event{};
    event.lifecycle=spacealert::Lifecycle::Alert;event.level=2;
    event.issuedAt=1797741660;
    std::strcpy(event.family,"geomagnetic");
    std::strcpy(event.summaryJa,"磁気嵐の可能性（合成データ）");
    spacealert::render::interrupt(c,event);
  });
  ambient::WeatherAlerts alerts{};
  alerts.meta.available=true;alerts.meta.fetchedAt=1797741660;
  alerts.fixed=true;alerts.count=alerts.total=4;
  std::strcpy(alerts.areaName,"訓練用の監視地域");
  const char* names[]={"大雨警報","洪水警報","強風注意報","雷注意報"};
  for(size_t i=0;i<alerts.count;++i){
    auto& a=alerts.alerts[i];std::strcpy(a.name,names[i]);a.severity=i<2?2:1;a.issuedAt=alerts.meta.fetchedAt-600;
  }
  disaster_map::Viewport view;view.bounds={33,135,39,146};
  const disaster_map::GeoPoint local{35.7,139.7};
  save("weather-alert",[&](Canvas& c){pd::warnings(c,alerts,true,0,fixtureTimestamp);});
  save("weather-map",[&](Canvas& c){pd::weatherArea(c,alerts,true,alerts.areaName,view,&local,0,2);});
  disaster_render::EewNotice notice{};
  notice.target=eew::Target::In;notice.activeCount=2;
  std::strcpy(notice.hypocenter,"訓練用の震央（架空）");
  save("earthquake-warning",[&](Canvas& c){pd::eewDetail(c,notice,true,true,"12/20 13:41",false);});
  notice.canceled=true;
  save("earthquake-cancel",[&](Canvas& c){pd::eewDetail(c,notice,false,false,"12/20 13:45",true);});
  const auto data=std::make_unique<history::Detail>();
  auto& e=data->event;
  std::strcpy(e.hypocenter,"合成震央（訓練）");
  std::strcpy(e.occurred,"2026-12-20T04:38:00Z");
  std::strcpy(e.intensity,"4");std::strcpy(e.localIntensity,"3");
  e.latitude=35.7;e.longitude=141.4;e.coordinates=true;e.magnitude=5.2f;e.depth=40;
  const std::vector<disaster_map::MapPoint> points={{{35.6,140.5},4,1,disaster_map::intensityColor(4)},
    {{36.4,139.7},3,1,disaster_map::intensityColor(3)},{{35.2,139.2},2,1,disaster_map::intensityColor(2)}};
  data->count=3;
  for(int i=0;i<3;++i){
    std::strcpy(data->observations[i].name,i==0?"合成観測点A":i==1?"合成観測点B":"合成観測点C");
    std::strcpy(data->observations[i].intensity,i?"3":"4");
  }
  save("quake",[&](Canvas& c){pd::quake(c,e,data.get(),view,points,&local,0,false,true,false,true,stamp(e.occurred));});
  history::Page list{};list.meta.available=true;
  const char* reports[]={"2026-12-20T04:41:00Z","2026-12-20T00:03:00Z","2026-12-19T20:32:00Z",
                         "2026-12-19T08:12:00Z","2026-12-18T23:09:00Z","2026-12-18T14:21:00Z","2026-12-17T05:17:00Z"};
  list.count=std::size(reports);
  for(size_t i=0;i<list.count;++i){
    auto& entry=list.entries[i];
    entry=e;
    std::strcpy(entry.occurred,reports[i]);
    if(i)std::strcpy(entry.hypocenter,i%2?"合成震央B（訓練）":"合成震央C（訓練）");
    entry.magnitude-=float(i)*0.3f;
    if(i>1)std::strcpy(entry.intensity,"2");
    if(i>1)std::strcpy(entry.localIntensity,i==2?"":"1");
    entry.canceled=i==4;
  }
  save("quake-history",[&](Canvas& c){pd::historyList(c,&list,stamp,0,false,true,7,false,1,false,false);});
  ambient::Tsunami selected{};selected.active=true;
  std::strcpy(selected.kind,"津波警報");std::strcpy(selected.name,"訓練用の沿岸");
  std::strcpy(selected.arrival,"14:10（合成）");std::strcpy(selected.wave,"3 m（合成）");
  unsigned counts[4]={0,2,1,0};
  const std::vector<disaster_map::Coast> coasts={{210,2},{220,1},{250,1}};
  save("tsunami-warning",[&](Canvas& c){pd::tsunami(c,&selected,counts,coasts,view,&local,true,true,true,
    stamp,disaster_render::BulletinCoverage::Complete);});
  std::array<ambient::Tsunami,3> areas{selected,selected,selected};
  std::strcpy(areas[0].name,"合成予報区 A（訓練）");
  std::strcpy(areas[0].code,"210");std::strcpy(areas[0].kindCode,"51");
  for(size_t i=1;i<areas.size();++i) {
    std::strcpy(areas[i].name,i==1?"合成予報区 B（訓練）":"合成予報区 C（訓練）");
    std::strcpy(areas[i].code,i==1?"220":"250");
    std::strcpy(areas[i].kind,"津波注意報");std::strcpy(areas[i].kindCode,"62");
    std::strcpy(areas[i].wave,"1 m（合成）");
  }
  save("tsunami-areas",[&](Canvas& c){pd::tsunamiAreas(c,areas.data(),areas.size(),0,disaster_render::BulletinCoverage::Complete);});
  history::TsunamiPage history{};history.meta.available=true;history.count=6;
  for(size_t i=0;i<history.count;++i){
    auto& row=history.entries[i];std::strcpy(row.kind,"津波警報");std::strcpy(row.area,selected.name);
    std::strcpy(row.reported,reports[i]);
    std::strcpy(row.type,"VTSE41");std::strcpy(row.wave,selected.wave);row.areas=3;row.canceled=i==0;
  }
  save("tsunami-history",[&](Canvas& c){pd::tsunamiHistory(c,&history,stamp,0,false,false);});
  ambient::TyphoonStorm storm{};std::strcpy(storm.number,"訓練");std::strcpy(storm.name,"合成台風");storm.count=4;
  std::strcpy(storm.reportedAt,reports[0]);
  const char* times[]={"2026-12-20T03:00:00Z","2026-12-20T09:00:00Z","2026-12-20T15:00:00Z","2026-12-21T03:00:00Z"};
  for(size_t i=0;i<storm.count;++i){
    std::strcpy(storm.points[i].at,times[i]);
    auto& point=storm.points[i];point.coordinates=true;
    point.latitude=29.5+i*2.5;point.longitude=131+i*2.3;point.radius=i*110;
    point.stormRadius=i==0?90:-1;point.warningRadius=i==0?160:-1;
    std::strcpy(point.label,i?"予報":"実況");std::strcpy(point.center,"海上（合成）");
  }
  storm.points[0].pressure=980;
  storm.points[0].wind=30;
  save("typhoon-map",[&](Canvas& c){pd::typhoon(c,&storm,stamp,true);});
  save("typhoon",[&](Canvas& c){pd::typhoon(c,&storm,stamp,false);});
}

// Trace touch bounds from the same definitions used by the firmware.
// Only register controls present in these synthetic states.
inline void tracePortraitControls(Preview& c,const std::string& name) {
  namespace wifi=miruba::portrait_wifi;
  namespace pd=disaster_render::portrait;
  auto trace=[&](const auto& r,const char* id){c.action({r.x,r.y,r.w,r.h},id);};
  const std::pair<const char*,SceneId> linked[]={{"earth",SceneId::Earth},{"air-quality",SceneId::AirQuality},
    {"fuel-prices",SceneId::FuelPrices},{"cost-of-living",SceneId::CostOfLiving},
    {"outdoor-conditions",SceneId::OutdoorConditions},{"internet-health",SceneId::InternetHealth}};
  for(const auto& [fixture,scene]:linked)if(name==fixture){
    trace(portrait::homePrimary(scene),"primary");
#if !defined(PIXOVUE_ALL_SCREENS) || defined(PIXOVUE_OBSERVATORY_AFTER)
    if(home::metricGrid(scene))trace(home::Rect{48,680,704,420},"chart");
    if(scene==SceneId::AirQuality)trace(home::Rect{48,670,704,395},"chart");
#endif
    const int count=home::detailColumns(scene);
    for(int i=0;i<count;++i)
      if(scene!=SceneId::AirQuality||i!=2)trace(portrait::detailTile(scene,i,count),"indicator");
  }
  const bool network=name=="settings-"+std::to_string(settings_navigation::kCommunicationPage) ||
                     name=="settings-cellular-status" || name=="settings-cellular-locked";
  if(network){
    for(int i=0;i<6;++i)if(i!=3)trace(cellular::ui::control(i,true),"cellular");
    trace(cellular::ui::monthlyLimitStep(false),"limit-down");
    trace(cellular::ui::monthlyLimitStep(true),"limit-up");
  }
  if(name=="settings-16" || name=="settings-location-busy" || name=="settings-location-no-fix"){
    trace(settings_style::locationModeChoice(true),"location-mode");
    trace(settings_style::locationStopChoice(true),"location-stop");
  }
  if(name=="settings-wifi-keyboard" || name=="settings-wifi-symbols"){
    const bool symbols=name=="settings-wifi-symbols";
    wifi::eachKey(true,symbols,[&](const wifi::Key& key){
      using A=wifi::KeyAction;
      const char* label=key.action==A::Layer?"layer":key.action==A::Shift?"shift":
          key.action==A::Space?"space":key.action==A::Erase?"delete":"key";
      c.action(key.box,label);
    });
    c.action(wifi::passwordFooter(true,0),"saved");
    c.action(wifi::passwordFooter(true,1),"connect");
    c.action(wifi::passwordFooter(true,2),"back");
  }else if(name=="settings-wifi-list" || name=="settings-wifi-no-networks"){
    c.action(wifi::kScan,"scan");
    c.action(wifi::kBack,"back");
    if(name=="settings-wifi-list")
      for(unsigned i:{0u,1u,3u,4u})c.action(wifi::listRow(i),"network");
  }else if(name=="settings-ota-install")c.action(portrait_settings::kOtaStop,"cancel");
  else if(name=="settings-1")c.action(display_orientation_controls::entryRect(true),"orientation");
  else if(name=="space-weather-interrupt")c.action(spacealert::render::portraitClose,"close");
  else if(name=="transit"){
    trace(portrait::railPrimary,"selected-line");
    for(int i=0;i<3;++i)trace(portrait::railNext(i),"other-line");
  }else if(name=="cost"||name=="cost-collecting"||name=="cost-observed"){
    trace(portrait::costPrimary,"cost-history");
    for(int i=0;i<3;++i)trace(portrait::costMetric(i),i?"evaluation":"providers");
  }else if(name=="space-weather"){
    trace(portrait::spacePrimary,"primary");
#if defined(PIXOVUE_ALL_SCREENS) && !defined(PIXOVUE_OBSERVATORY_AFTER)
    const auto rows=portrait::spaceRows,aux=portrait::spaceAux;
    for(int i=0;i<4;++i)c.action({rows.x,rows.y+i*rows.h/4,rows.w,rows.h/4},"indicator");
    for(int i=0;i<3;++i)c.action({aux.x+i*aux.w/3,aux.y,aux.w/3,aux.h},"auxiliary");
    trace(portrait::spaceHistory,"bulletin-history");
#else
    trace(portrait::spaceChart,"trend");
    for(auto box:portrait::spaceMetrics)trace(box,"metric");
    for(auto box:portrait::spaceFamilies)trace(box,"indicator");
    for(auto box:portrait::spaceNavigation)trace(box,"navigation");
#endif
  }
  else if(name=="news-multipart"){
    trace(news_layout::pageButton(true,false),"previous-part");
    trace(news_layout::pageButton(true,true),"next");
  }
  else if(name=="news-long")trace(news_layout::pageButton(true,true),"next");
  else if(name=="news-long-last")trace(news_layout::pageButton(true,false),"previous");
  else if(name=="clock-banner"||name=="weather-banner-long"||name=="forecast-banner-disconnected")c.action({0,disaster_render::bannerTop(true),800,1280-disaster_render::bannerTop(true)},"alert");
  else if(name=="earthquake-warning" || name=="earthquake-cancel"){
    for(const auto& b:{pd::mute,pd::closeEew,pd::nextEew})trace(b.box,"eew");
  }else if(name=="quake" || name=="quake-history" || name.rfind("tsunami-",0)==0 ||
           name.rfind("typhoon",0)==0 || name=="weather-map" || name=="weather-alert"){
    for(int i=0;i<4;++i)trace(pd::nav(i).box,"tab");
    trace(pd::close.box,"close");
    if(name=="quake" || name=="tsunami-warning")trace(pd::seismic,"map");
    if(name=="quake"){
      for(int i=0;i<4;++i)trace(pd::quakeView(i).box,"view");
      trace(pd::observations.box,"observations");
    }else if(name=="tsunami-warning"){
      for(const auto& b:pd::tsunamiControls)trace(b.box,"tsunami");
    }else if(name=="tsunami-areas" || name=="tsunami-history"){
      trace(pd::backMap.box,"back");
      if(name=="tsunami-history")trace(pd::nextCoasts.box,"next");
      else trace(pd::coast(0).box,"coast");
    }else if(name=="quake-history"){
      for(int i=0;i<3;++i)trace(pd::period(i).box,"period");
      for(int i=0;i<5;++i)trace(pd::event(i).box,"event");
      for(const auto& b:{pd::latest,pd::newHistory,pd::localFilter,pd::intensityFilter,pd::more})
        trace(b.box,"history");
    }else trace(pd::toggle.box,"map-toggle");
  }
}

inline bool rotationPreviews(const std::string& output) {
  namespace rotate=display_orientation_controls;
  bool ok=true;
  for(bool low:{false,true}){
    const std::string dir=output+(low?"/rgb565":"/rgb888");
    std::filesystem::create_directories(dir);
    auto save=[&](const std::string& name,auto draw){
      Preview c(low,true);
      draw(c);
      if(name.rfind("diagnostic-",0)!=0 && name!="settings-ota-install" && name!="settings-ota-verify"){
        StatusOverlayState status;
        status.settingsHeader=name.rfind("settings-",0)==0;
        status.detail=name.find("-detail")!=std::string::npos;
        if(status.detail){
          disaster_render::portrait::drawBack(c);
          c.action(disaster_render::portrait::detailBack,"return");
        }
        status.home=!status.settingsHeader&&!status.detail;
        status.showTime=name.rfind("clock",0)!=0&&name!="night"&&name.rfind("startup-",0)!=0;
        status.dim=name=="night";status.time="13:41";status.wifiConnected=true;status.wifiBars=3;status.batteryPercent=86;
        if(name=="cellular-status-home"||name=="settings-cellular-status"){
          status.settingsHeader=name=="settings-cellular-status";
          status.home=!status.settingsHeader;
          status.lte=true;
          status.dataWarning=status.settingsHeader;
          status.cellularSignalVisible=true;
          status.cellularSignalBars=4;
          status.cellularCarrier="SoftBank";
        }
        if(name=="lte-carrier-long-home"){
          status.home=true;
          status.lte=true;
          status.dataWarning=true;
          status.cellularSignalVisible=true;
          status.cellularSignalBars=3;
          status.cellularCarrier="Long Carrier Network";
        }
        if(name=="status-charging"){status.batteryPercent=99;status.charging=true;}
        if(name=="status-capped"){status.wifiConnected=false;status.cappedOffline=true;status.batteryPercent=-1;}
        if(name.rfind("startup-",0)==0){status.wifiConnected=name=="startup-time";status.batteryPercent=-1;}
        drawStatusOverlay(c,status,c.width(),c.height());
      }
      if(name.rfind("settings-orientation-",0)==0){
        for(int i=0;i<5;++i)c.action(rotate::choiceRect(true,i),"choice"+std::to_string(i));
        constexpr const char* actions[]={"lock","automatic","save","revert","back"};
        for(unsigned i=0;i<std::size(actions);++i)
          if(i!=3||name=="settings-orientation-trial")c.action(rotate::footerRect(true,i),actions[i]);
      }
      tracePortraitControls(c,name);
      ok=c.save(dir+"/"+name+".png")&&ok;
    };
    // Exercise the same rendering paths used by the device, including the LTE variants.
    portraitSettingsPreviews([&](const std::string& name,auto draw){
      save(name,draw);
      if(name=="settings-"+std::to_string(settings_navigation::kCommunicationPage))
        save("settings-cellular-status",draw);
    },low);
    save("startup-initial",[](Canvas& c){portrait::startup(c,portrait::Startup::Initial);});
    save("startup-saved",[](Canvas& c){portrait::startup(c,portrait::Startup::Connecting);});
    save("startup-time",[](Canvas& c){portrait::startup(c,portrait::Startup::WaitingForTime);});
    for(const auto* variant:{"status-charging","status-capped"})
      save(variant,[](Canvas& c){portrait::classic(c,SceneId::Weather,portrait_preview::classicData());});
    portraitAlertPreviews(save);
    portraitScenePreviews([&](const std::string& name,auto draw){
      save(name,draw);
      if(name=="weather")save("cellular-status-home",draw);
      if(name=="weather")save("lte-carrier-long-home",draw);
    },[&](const std::string& name,auto draw){
      Preview c(low);draw(c);
      StatusOverlayState status;status.home=true;status.showTime=true;status.time="13:41";
      status.wifiConnected=true;status.wifiBars=3;status.batteryPercent=86;
      if(name=="lte-carrier-long-home"){
        status.lte=true;status.dataWarning=true;status.cellularSignalVisible=true;
        status.cellularSignalBars=3;status.cellularCarrier="Long Carrier Network";
      }
      drawStatusOverlay(c,status,c.width(),c.height());
      ok=c.save(output+"/landscape-"+name+(low?"-rgb565.png":"-rgb888.png"))&&ok;
    });
    for(int i=0;i<3;++i)save("diagnostic-"+std::to_string(i+1),[&](Canvas& c){
      DiagnosticInfo info;info.colorBits=low?16:24;info.framebufferBytes=800*1280*(low?2:3);
      renderDiagnostic(c,i,c.width(),c.height(),info);
    });
    ok=galleryScreenshots(dir,true,low)&&ok;
    Preview landscape(low);
    rotate::draw(landscape,false,DisplayOrientation::Auto,DisplayOrientation::Landscape0,true,{},0,"");
    ok=landscape.save(output+(low?"/landscape-orientation-rgb565.png":"/landscape-orientation-rgb888.png"))&&ok;
  }
  return ok;
}
