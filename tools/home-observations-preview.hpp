// Included by infra-preview.cpp after Preview is defined.
#pragma once

#include <chrono>
#include <filesystem>

#if __has_include("HomePrimary.hpp")
#define PIXOVUE_OBSERVATIONS_CURRENT 1
#else
#define PIXOVUE_OBSERVATIONS_CURRENT 0
#endif

namespace observations_preview {
inline constexpr int64_t winterNow=1798260060,summerNow=1784695260;
inline constexpr int64_t hour=3600;

inline Data classicSample() {
  Data d=fixtureData();
  d.time="13:41";
  d.date="12月26日　土曜日";
  d.minuteOfDay=13*60+41;
  d.location="合成市";
  d.observedAt="13:30 モデル値　13:35 取得";
  d.indoorObserved="13:40 観測";
  constexpr int temps[]={14,15,14,13,12,11,10,9,9,8,8,7};
  constexpr int rain[]={10,10,20,30,50,65,80,55,30,20,10,10};
  constexpr int codes[]={2,2,3,3,61,61,63,61,61,3,2,0};
  const int64_t next=winterNow+19*60;
  for(size_t i=0;i<std::size(temps);++i) {
    const auto h=(14+int(i))%24;
    HourPoint point{(h<14?"翌":"")+std::to_string(h)+"時",float(temps[i]),float(rain[i]),true,codes[i]};
#if PIXOVUE_OBSERVATIONS_CURRENT
    point.validAt=next+i*hour;
    point.daylightKnown=true;
    point.daylight=h<17&&h>=7;
    d.weatherHours[i]=point;
#endif
    if(i<d.hours.size())d.hours[i]=point;
  }
  constexpr int low[]={5,4,6,2,-2,0,3},high[]={16,14,12,11,9,10,13},pop[]={80,20,70,30,10,10,40};
  constexpr const char* weekdays[]={"土","日","月","火","水","木","金"};
  for(size_t i=0;i<std::size(low);++i) {
    ForecastPoint point{weekdays[i],i==0?"晴れのち雨":"曇り",float(high[i]),float(low[i]),true,i==0?61:3};
#if PIXOVUE_OBSERVATIONS_CURRENT
    point.date=i<6?"2026-12-"+std::to_string(26+i):"2027-01-01";
    point.precipitationPct=pop[i];
    point.windSpeed=6;
#else
    (void)pop;
#endif
    if(i<d.forecast.size())d.forecast[i]=point;
  }
  d.indoorSeries={20,19.9f,19.8f,19.9f,20.2f,20.2f,20.5f,20.6f,20.7f,20.6f,20.8f,20.9f,
    21.0f,21.2f,21.2f,21.5f,21.5f,21.6f,21.8f,22.0f,22.2f,22.1f,22.3f,22.4f};
  d.indoorSeriesCount=d.indoorSeries.size();
#if PIXOVUE_OBSERVATIONS_CURRENT
  d.nowEpoch=winterNow;
  d.weatherModelAt=winterNow-11*60;
  d.weatherFetchedAt=winterNow-6*60;
  d.weatherLocation=home::locationFreshness(winterNow,winterNow-8*60);
  d.weatherFeelsLike=11;
  d.weatherHumidityValid=true;
  d.weatherHumidity=58;
  d.weatherWindSpeed=3.2f;
  d.weatherWindDirection=0;
  d.weatherPressure=1018;
  d.weatherForecastDays=7;
  // The series in fixtureData belongs to a different calendar day.
  for(size_t i=0;i<d.indoorTimes.size();++i)
    d.indoorTimes[i]=winterNow-60-int64_t(d.indoorTimes.size()-1-i)*900;
  d.indoorComparison=home::ComparisonStatus::Ready;
  d.indoorOutdoorDelta=8.4f;
#else
  (void)next;
#endif
  return d;
}

inline dailydata::OutdoorConditions outdoorSample(int64_t now,bool warm) {
  dailydata::OutdoorConditions data;
  const auto fetched=now-6*60;
  const auto model=now-11*60;
  const auto first=now-now%hour;
  auto& weather=data.weather;
  auto& current=weather.current;
  data.meta.status=weather.status=weather.meta.status=dailydata::Status::Fresh;
  data.meta.fetchedAt=weather.meta.fetchedAt=fetched;
  data.meta.expiresAt=weather.meta.expiresAt=now+hour;
  weather.meta.expiresAtValid=true;
  std::strcpy(weather.meta.attribution,"Open-Meteo");
  current.time=model;
  current.temperatureC=warm?32:14;
  current.apparentTemperatureC=warm?36:11;
  current.humidityPct=warm?68:58;
  current.windKmh=warm?8.64:11.52;
  current.windGustKmh=warm?18:24.48;
  current.precipitationPct=warm?30:10;
  current.uvIndex=warm?8.2:2.1;
  weather.currentValid=current.temperatureValid=current.apparentTemperatureValid=current.humidityValid=
    current.windValid=current.windGustValid=current.precipitationValid=current.uvIndexValid=true;
  weather.hourCount=dailydata::kOutdoorHours;
  constexpr int winter[]={11,11,12,11,10,8,7,7,6,5,4,4,3,3,2,1,0,-1,0,2,4,6,8,9};
  constexpr int summer[]={36,37,38,38,37,36,34,33,32,31,31,30,30,29,28,28,27,28,29,30,32,34,35,36};
  for(size_t i=0;i<weather.hourCount;++i) {
    auto& point=weather.hourly[i];
    point=current;
    point.time=first+i*hour;
    point.apparentTemperatureC=warm?summer[i]:winter[i];
    point.temperatureC=point.apparentTemperatureC+(warm?-5:4);
  }
  weather.dailyUvMaxCount=1;
  auto& uv=weather.dailyUvMax[0];
  std::strcpy(uv.date,warm?"2026-07-22":"2026-12-26");
  uv.uvIndexMax=warm?9:3;
  uv.uvIndexMaxValid=true;
#if PIXOVUE_OBSERVATIONS_CURRENT
  std::strcpy(data.location,"合成市");
  data.locationAt=now-8*60;
#endif
  data.wbgtMeta.status=warm?dailydata::Status::Unavailable:dailydata::Status::OutOfSeason;
  std::strcpy(data.wbgtMeta.reasonCode,warm?"provider_not_configured":"season_closed");
  return data;
}

inline scenedata::AirQuality airSample(float aqi,bool partial) {
  scenedata::AirQuality air;
  air.meta.available=true;
  air.meta.partial=partial;
  air.meta.fetchedAt=winterNow-6*60;
  air.meta.expiresAt=winterNow+hour;
  air.validAt=air.meta.observedAt=winterNow-winterNow%hour;
  std::strcpy(air.location,"合成市");
  std::strcpy(air.model,"CAMS");
  air.aqiUs=aqi;
  air.pm25=partial?46.3f:7.1f;
  air.pm10=11.4f;
  air.ozone=partial?59.1f:48.0f;
  air.aqiValid=air.pm25Valid=air.ozoneValid=true;
  air.pm10Valid=!partial;
#if PIXOVUE_OBSERVATIONS_CURRENT
  air.locationAt=winterNow-8*60;
#endif
  constexpr int forecast[]={42,40,39,37,38,40,46,51,56,61,68,71,74,66,60,53,49,45,42,39,37,35,33,31};
  air.count=std::size(forecast);
  for(size_t i=0;i<air.count;++i) {
    auto& point=air.hourly[i];
    point.time=air.validAt+i*hour;
    point.aqiUs=float(partial?126-int(i)*3+(i>10?5:0):std::clamp(int(aqi)+forecast[i]-42,0,500));
    point.aqiValid=!partial||i<5||i>9;
    point.pm25=air.pm25;
    point.pm10=air.pm10;
#if PIXOVUE_OBSERVATIONS_CURRENT
    point.ozone=air.ozone;
    point.ozoneValid=true;
#endif
    point.pm25Valid=true;
    point.pm10Valid=air.pm10Valid;
  }
  return air;
}

struct Case {
  const char* name;
  SceneId scene;
  const char* input;
};

#if PIXOVUE_OBSERVATIONS_CURRENT
template<class MetricAt>
inline void homeActions(Preview& preview,SceneId scene,MetricAt metricAt) {
#if __has_include("ObservatoryStyle.hpp")
  if(metricAt(0)>=0){
    preview.action({48,150,1184,288},"detail");
    preview.action(scene==SceneId::AirQuality?home::Rect{635,440,597,170}:home::Rect{635,438,597,192},"chart");
  }
  for(int i=0;i<3;++i)if(metricAt(i+1)>=0)
    preview.action(scene==SceneId::AirQuality?home::airTile(false,i):home::metricTile(false,i),"detail-"+std::to_string(i+1));
#else
  (void)scene;
  if(metricAt(0)>=0)preview.action(home::primaryRegion,"detail");
  for(int i=0;i<3;++i) {
    if(metricAt(i+1)<0)continue;
    auto rect=home::columnRect(i,3);
    rect.w-=8;
    preview.action(rect,"detail-"+std::to_string(i+1));
  }
#endif
}
#endif

inline bool capture(const std::string& output) {
  constexpr Case cases[]={
    {"Clock",SceneId::Clock,"13:41"},{"Weather",SceneId::Weather,"14"},
    {"Forecast",SceneId::Forecast,"16"},{"OutdoorConditions",SceneId::OutdoorConditions,"11"},
    {"AirQuality",SceneId::AirQuality,"42"},{"Indoor",SceneId::Indoor,"22.4"},
    {"OutdoorSummer",SceneId::OutdoorConditions,"36"},{"Weather-Stale",SceneId::Weather,"-12"},
    {"AirQuality-Partial",SceneId::AirQuality,"126"},{"Indoor-Partial",SceneId::Indoor,"22.4"},
    {"Clock-Midnight",SceneId::Clock,"00:00"},{"Clock-DayEnd",SceneId::Clock,"23:59"},
    {"Weather-Zero",SceneId::Weather,"0"},{"Weather-Hot",SceneId::Weather,"40"},
    {"Indoor-Negative",SceneId::Indoor,"-10.5"},{"AirQuality-Zero",SceneId::AirQuality,"0"},
    {"AirQuality-100",SceneId::AirQuality,"100"},{"AirQuality-500",SceneId::AirQuality,"500"},
    {"OutdoorConditions-Control",SceneId::OutdoorConditions,"11"},
    {"OutdoorSummer-Control",SceneId::OutdoorConditions,"36"}
  };
  std::ofstream stats(output+"/render.csv");
  if(!stats)return false;
  stats<<"file,requested_primary,baseline_primary,host_render_us,png_bytes,render_data_bytes\n";
  for(const auto& test:cases)for(bool low:{false,true})for(bool dark:{false,true})for(bool notice:{false,true}) {
    Preview preview(low);
    auto data=classicSample();
    data.theme=dark?Theme::Dark:Theme::Light;
    const std::string name=test.name;
    const bool summer=name=="OutdoorSummer"||name=="OutdoorSummer-Control";
    const auto now=summer?summerNow:winterNow;
    const auto numeric=std::atof(test.input);
    auto baselinePrimary=std::string(test.input);
    auto renderDataBytes=sizeof(Data);
    auto started=std::chrono::steady_clock::now();
    if(test.scene==SceneId::AirQuality) {
      const auto air=airSample(float(numeric),name=="AirQuality-Partial");
#if PIXOVUE_OBSERVATIONS_CURRENT
      homeActions(preview,test.scene,[&](int region){return scenerender::airHomeMetric(air,now,region);});
#else
      preview.homeActions(test.scene);
#endif
      renderDataBytes=sizeof air;
      started=std::chrono::steady_clock::now();
      scenerender::airHome(preview,air,{},now,dark,notice);
    } else if(test.scene==SceneId::OutdoorConditions) {
      auto outdoor=outdoorSample(now,summer);
      const bool control=name.find("-Control")!=std::string::npos;
      baselinePrimary=control?test.input:summer?"32.0":"14.0";
#if PIXOVUE_OBSERVATIONS_CURRENT
      homeActions(preview,test.scene,[&](int region){return daily_render::outdoorHomeMetric(outdoor,now,region,true);});
#else
      if(!control)preview.homeActions(test.scene);
#endif
      renderDataBytes=sizeof outdoor;
      started=std::chrono::steady_clock::now();
#if !PIXOVUE_OBSERVATIONS_CURRENT
      // The old renderer prints the actual temperature with a fixed decimal.
      // Measure the old width and font separately with the same integer input.
      if(control) {
        home::background(preview,home::Tone::Sky,dark);
        home::metric(preview,test.input,"°C",64,365,570,208);
      } else
#endif
      daily_render::outdoorHome(preview,outdoor,{},now,dark,notice);
    } else {
      if(test.scene==SceneId::Clock) {
        data.time=test.input;
        if(name=="Clock-Midnight")data.minuteOfDay=0;
        if(name=="Clock-DayEnd")data.minuteOfDay=1439;
#if PIXOVUE_OBSERVATIONS_CURRENT
        if(name=="Clock-Midnight")data.nowEpoch-=13*hour+41*60;
        if(name=="Clock-DayEnd")data.nowEpoch+=10*hour+18*60;
#endif
      }
      if(test.scene==SceneId::Weather)data.temperature=float(numeric);
      if(name=="Weather-Stale") {
        data.location="合成北市";
#if PIXOVUE_OBSERVATIONS_CURRENT
        data.weatherLocation=home::locationFreshness(now,now-4*hour);
        data.weatherFeelsLike=-18;
        data.weatherHumidity=74;
        data.weatherWindSpeed=4.6f;
        data.weatherWindDirection=315;
        for(auto& point:data.weatherHours)point.temp-=26;
#endif
        for(auto& point:data.hours)point.temp-=26;
      }
      if(test.scene==SceneId::Indoor)data.indoorTemperature=float(numeric);
      if(name=="Indoor-Partial") {
#if PIXOVUE_OBSERVATIONS_CURRENT
        data.indoorOutdoorDelta=NAN;
        data.indoorComparison=home::ComparisonStatus::MissingWeather;
        data.weatherValid=false;
#endif
        for(size_t i=7;i<=12;++i)data.indoorSeries[i]=NAN;
      }
      if(name=="Indoor-Negative") {
#if PIXOVUE_OBSERVATIONS_CURRENT
        data.indoorComparison=home::ComparisonStatus::NotConfirmed;
        data.indoorOutdoorDelta=NAN;
#endif
      }
      preview.homeActions(test.scene);
      started=std::chrono::steady_clock::now();
      if(!renderHome(preview,test.scene,data,notice))return false;
    }
    const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now()-started).count();
    StatusOverlayState status;
    status.home=true;
    status.showTime=test.scene!=SceneId::Clock;
    status.time=data.time;
    status.batteryPercent=86;
    status.wifiConnected=true;
    status.wifiBars=4;
    drawStatusOverlay(preview,status,preview.width(),preview.height());
    if(notice) {
#if PIXOVUE_PREVIEW_SHARED_BANNER
      disaster_render::drawBanner(preview, rgb(0xb4a25b), "訓練　気象情報", disaster_render::Reception::Receiving);
#else
      // Keep historical comparisons buildable against the older renderer.
      preview.rect(0,755,preview.width(),45,rgb(0x101a26));
      preview.rect(0,755,6,45,rgb(0xb4a25b));
      preview.text(24,787,25,"訓練　気象情報",rgb(0xe6edf4));
      preview.text(1260,786,22,"速報 受信中",home::muted,true);
#endif
    }
    // Leave the day-end forecast slots and the alert strip clear.
    const int watermarkRight=notice&&test.scene==SceneId::Clock?1260:1216;
    preview.text(watermarkRight,notice?739:757,20,"合成データ",home::caution,true);
    const auto filename=name+(dark?"-dark":"-light")+(low?"-rgb565":"-rgb888")+(notice?"-notice":"")+".png";
    const auto path=output+"/"+filename;
    if(!preview.save(path))return false;
    stats<<filename<<','<<test.input<<','<<baselinePrimary<<','<<elapsed<<','<<std::filesystem::file_size(path)<<','<<renderDataBytes<<'\n';
  }
  return bool(stats);
}
} // namespace observations_preview
