// Host-only Observatory review. Use the same data when compiling both revisions.
#define main pixovue_preview_original_main
#include <infra-preview.cpp>
#undef main
#include <chrono>
#include <filesystem>

namespace {
struct ReviewCase {
  const char* id;
  SceneId scene;
};

constexpr ReviewCase cases[]={
  {"clock",SceneId::Clock},{"clock-dark",SceneId::Clock},{"clock-banner",SceneId::Clock},
  {"clock-unsynced",SceneId::Clock},{"clock-midnight",SceneId::Clock},
  {"weather",SceneId::Weather},{"weather-dark",SceneId::Weather},{"weather-banner-long",SceneId::Weather},
  {"weather-expired",SceneId::Weather},{"weather-freezing",SceneId::Weather},{"weather-stale",SceneId::Weather},{"weather-stale-empty",SceneId::Weather},
  {"indoor",SceneId::Indoor},{"indoor-dark",SceneId::Indoor},{"indoor-collecting",SceneId::Indoor},
  {"indoor-hourly",SceneId::Indoor},{"indoor-partial",SceneId::Indoor}
};

Data reviewData(std::string_view id) {
  auto d=portrait_preview::classicData();
  d.theme=Theme::Dark;
  d.indoorComparison=home::ComparisonStatus::Ready;
  if(id=="clock-midnight") {
    d.nowEpoch=classic::nextHour(d.nowEpoch)+10*classic::hourSeconds;
    d.time="00:00";d.date="12月21日　月曜日";d.minuteOfDay=0;
    d.weatherModelAt=d.nowEpoch-60;
    d.weatherFetchedAt=d.nowEpoch;
    for(auto& h:d.weatherHours)h.validAt+=11*classic::hourSeconds;
    for(auto& h:d.weatherHours){h.daylight=false;h.daylightKnown=true;}
    for(size_t i=0;i<d.hours.size();++i)d.hours[i]=d.weatherHours[i];
  }else if(id=="clock-unsynced"||id=="weather-expired"){
    d=Data{};
    if(id=="weather-expired"){
      d.weatherLocation=home::locationFreshness(1797741660,1797741660-86400);
      d.trusted=true;d.time="13:41";d.nowEpoch=1797741660;d.minuteOfDay=821;
    }
    d.theme=Theme::Dark;
  }else if(id=="weather-freezing"){
    d.temperature=-19.8f;d.weatherFeelsLike=-24;d.weatherHumidity=100;
    d.weatherCode=71;d.condition=weatherLabel(d.weatherCode);
    d.forecast.front().high=-13;d.forecast.front().low=-23;
    for(auto& h:d.weatherHours){h.temp-=33;h.weatherCode=71;}
    d.weatherHours[0].rainPct=100;
    d.weatherHours[5]={};
  }else if(id=="weather-stale"){
    d.weatherStale=true;
    d.weatherModelAt=d.nowEpoch-7200;d.weatherFetchedAt=d.nowEpoch-7000;
    d.weatherLocation=home::locationFreshness(d.nowEpoch,d.nowEpoch-4*3600);
    // An older fetch can still contain valid future hourly slots.
    // Keep a second case with no slots for the unavailability path.
  }else if(id=="weather-stale-empty"){
    d.weatherStale=true;
    d.weatherModelAt=d.nowEpoch-7200;d.weatherFetchedAt=d.nowEpoch-7000;
    d.weatherLocation=home::locationFreshness(d.nowEpoch,d.nowEpoch-4*3600);
    d.forecast={};d.weatherHours={};d.hours={};
  }else if(id=="indoor-collecting"||id=="indoor-hourly"){
    for(size_t i=0;i+1<d.indoorSeries.size();++i)
      if(id=="indoor-collecting"||i%4!=3)d.indoorSeries[i]=NAN;
  }else if(id=="indoor-partial"){
    d.humidityValid=false;d.humidity=NAN;
    d.indoorComparison=home::ComparisonStatus::ChangedSite;d.indoorOutdoorDelta=NAN;
    for(int i=7;i<=12;++i)d.indoorSeries[i]=NAN;
  }
  return d;
}

void draw(Preview& c,const ReviewCase& sample,const Data& d,bool portrait) {
  const std::string_view id=sample.id;
  const bool banner=id=="clock-banner"||id=="weather-banner-long";
  if(portrait)portrait::classic(c,sample.scene,d,false,banner);
  else renderHome(c,sample.scene,d,banner);
  StatusOverlayState status;
  status.home=true;status.wifiConnected=true;status.wifiBars=3;status.batteryPercent=86;
  status.time=d.time;status.showTime=sample.scene!=SceneId::Clock;
  drawStatusOverlay(c,status,c.width(),c.height());
  if(banner)disaster_render::drawBanner(c,rgb(0xb64c40),
    id=="clock-banner"?"訓練　大雨警報　合成市":"訓練　大雨警報　土砂災害・浸水害　合成市沿岸部・山間部・川沿いの地域　ほか3件",
    disaster_render::Reception::Receiving);
}
} // namespace

#ifndef PIXOVUE_ALL_SCREENS
int main(int argc,char** argv) {
  if(argc!=2)return 2;
  const std::filesystem::path root=argv[1];
  std::filesystem::create_directories(root);
  std::ofstream stats(root/"timings.csv");
  stats<<"screen,layout,depth,median_us\n";
  for(const bool portrait:{false,true})for(const bool low:{false,true}){
    const auto layout=portrait?"portrait":"landscape",depth=low?"rgb565":"rgb888";
    const auto folder=root/depth/layout;
    std::filesystem::create_directories(folder);
    for(const auto& sample:cases){
      const auto d=reviewData(sample.id);
      Preview canvas(low,portrait);
      if(std::string_view(sample.id).find('-')==std::string_view::npos){
        canvas.tracing=false;
        std::array<int64_t,7> timings{};
        draw(canvas,sample,d,portrait);
        for(auto& t:timings){
          const auto start=std::chrono::steady_clock::now();
          draw(canvas,sample,d,portrait);
          t=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        }
        std::sort(timings.begin(),timings.end());
        stats<<sample.id<<','<<layout<<','<<depth<<','<<timings[timings.size()/2]<<'\n';
      }
      canvas.tracing=true;
      draw(canvas,sample,d,portrait);
      if(!canvas.save((folder/(std::string(sample.id)+".png")).string()))return 1;
    }
  }
  return stats?0:1;
}

#endif
