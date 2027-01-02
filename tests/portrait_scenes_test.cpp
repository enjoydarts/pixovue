#include "PortraitScenes.hpp"
#include "StatusOverlay.hpp"
#include "PortraitDisaster.hpp"
#include <cassert>

using namespace pixovue;

namespace {
struct BoundsCanvas final : Canvas, aa::PixelWriter {
  struct TextCall { int x,y,px; std::string value; };
  std::vector<std::string> textRuns;
  std::vector<TextCall> textCalls;
  bool clockCaptured=false,clockOnly=false;
  bool mapReady=false;
  int imageSide=0;
  bool mapPng(int x,int y,int w,int h,const uint8_t*,size_t)override{
    assert(mapViewportFits(width(),height(),x,y,w,h));
    imageSide=w;
    return mapReady;
  }
  int latestBaseline=0;
  unsigned circles=0,indoorDashes=0,indoorSolid=0,clockHands=0,costBars=0,costBarOutlines=0;
  std::vector<int> timePoints;
  std::vector<Point> selectionMarks;
  int width()const override{return 800;}
  int height()const override{return 1280;}
  void fill(Color)override{}
  void rect(int x,int y,int w,int h,Color)override{
    if(w==40&&h==4)selectionMarks.push_back({x+w/2,y});
    if(w>=20&&w<=48&&h>=20&&y>=690&&y+h==993)++costBars;
    if(w==2&&h>=20&&y>=690&&y+h==991)++costBarOutlines;
    assert(x>=0&&y>=0&&w>=0&&h>=0&&x+w<=width()&&y+h<=height());
  }
  void line(Point a,Point b,Color,int thickness)override{
    if(a.x==400&&a.y==670)++clockHands;
    if(a.y>=733&&a.y<=1054&&a.x>=96&&b.y>=733&&b.y<=1054&&b.x>a.x){
      if(thickness==2)++indoorDashes;
      if(thickness==3)++indoorSolid;
    }
    assert(inBounds(a)&&inBounds(b));
  }
  void circle(Point p,int r,Color)override{
    if(p.y>=733&&p.y<=1054&&p.x>=96&&r==4)timePoints.push_back(p.x);
    assert(inBounds({p.x-r,p.y-r})&&inBounds({p.x+r,p.y+r}));++circles;
  }
  void text(int x,int y,int px,std::string_view value,Color,bool right=false,bool center=false)override{
    assert(inBounds({x,y}));
    latestBaseline=std::max(latestBaseline,y);
    const auto font=px>=100?aa::SmoothFont::kClockSize:aa::SmoothFont::kUiSize;
    auto metric=aa::SmoothFont::measureScaled(value,px,font);
    if(!metric.complete&&font==aa::SmoothFont::kClockSize)
      metric=aa::SmoothFont::measureScaled(value,px,aa::SmoothFont::kUiSize);
    if(!metric.complete)return;
    const int left=right?x-metric.advance:center?x-metric.advance/2:x;
    assert(left>=0&&left+metric.advance<=width());
    textRuns.emplace_back(value);
    textCalls.push_back({left,y,px,std::string(value)});
    if(clockOnly) {
      assert(clockCaptured);
      aa::SmoothFont::drawScaled(*this,left,px>=100?y:y-std::max(2,px/9),value,px,font,{255,255,255});
    }
  }
  aa::Rgb read(int,int)const override{return {};}
  bool nightClock=false;
  void write(int x,int y,aa::Rgb)override{
    assert((nightClock?home::portraitNightTimeRect:home::portraitClockTimeRect).contains(x,y));
  }
  void clockBackdrop()override{clockCaptured=true;}
  bool contains(std::string_view text)const{
    return std::any_of(textRuns.begin(),textRuns.end(),[&](const auto& row){return row.find(text)!=std::string::npos;});
  }
  bool inBounds(Point p)const{return p.x>=0&&p.x<width()&&p.y>=0&&p.y<height();}
};
Point middle(controls::Rect r){return {r.x+r.w/2,r.y+r.h/2};}
}

int main() {
  {
    Data night{};
    night.time="23:41";night.date="1月1日";night.trusted=true;
    night.weatherValid=true;
    night.temperature=8;
    night.weatherCode=3;
    night.condition="くもり";
    night.weatherStale=true;
    night.nowEpoch=1798371600;
    night.hours[0]={ "0時",7.f,20.f,true,3,classic::nextHour(night.nowEpoch),true,false };
    BoundsCanvas shown;
    portrait::classic(shown,SceneId::Night,night);
    assert(shown.textRuns.size()==2&&shown.contains("23:41")&&shown.contains("1月1日"));
    night.weatherLocation.expired=true;
    BoundsCanvas expired;
    portrait::classic(expired,SceneId::Night,night);
    assert(shown.textRuns==expired.textRuns);
    assert(!expired.contains("くもり")&&!expired.contains("20%"));
  }
  {
    constexpr int64_t now=1798005600;
    scenedata::Earth scene{};
    auto& sat=scene.satellite;
    sat.available=true;
    sat.observedAt=now-1800;
    sat.fetchedAt=now;
    sat.expiresAt=now+3600;
    std::strcpy(sat.assetId,"synthetic-image");
    const uint8_t image[]={0x89,0x50,0x4e,0x47};
    BoundsCanvas shown;
    shown.mapReady=true;
    portrait::earth(shown,scene,{1},now,false,false,image,sizeof image);
    static_assert(mapViewportFits(800,1280,48,410,704,380));
    static_assert(mapViewportFits(800,1280,48,191,704,640));
    static_assert(!mapViewportFits(800,1280,48,191,780,488));
    static_assert(!mapViewportFits(1280,800,48,799,512,512));
    static_assert(!mapViewportFits(1280,800,-1,0,512,512));
    assert(shown.imageSide==704&&shown.contains("観測時刻")&&!shown.contains("画像表示中"));
    BoundsCanvas expired;
    expired.mapReady=true;
    portrait::earth(expired,scene,{1},now+3601,false,false,image,sizeof image);
    assert(expired.imageSide==0&&expired.contains("有効期限切れ"));
    const auto astro=fixtureData();
    BoundsCanvas solar;
    portrait::earth(solar,scene,{2},now,false,false,nullptr,0,false,&astro);
    assert(solar.contains(astro.sunrise)&&solar.contains(astro.sunset)&&solar.contains("JST"));
    BoundsCanvas waiting;
    portrait::earth(waiting,scene,{1},now,false,false);
    assert(waiting.contains("画像を取得中"));
  }
  for(int selected=0;selected<4;++selected){
    BoundsCanvas c;
    portrait::tabs(c,controls::palette(false),portrait::detailsTabs,
                   {"全国","滞在地域","お気に入り","取得範囲"},selected);
    assert(c.selectionMarks.size()==1);
    const auto mark=c.selectionMarks.front();
    assert(controls::rowButtonAt(portrait::detailsTabs,mark.x,mark.y,4,10)==selected);
  }
  auto data=fixtureData();
  data.weatherForecastDays=7;
  for(const auto scene:{SceneId::Clock,SceneId::Night,SceneId::Weather,SceneId::Forecast,SceneId::Markets,
      SceneId::Indoor,SceneId::News,SceneId::Traffic,SceneId::Astronomy}){
    BoundsCanvas c;
    assert(portrait::classic(c,scene,data));
    assert(!c.textRuns.empty());
    if(scene==SceneId::Clock||scene==SceneId::Night)assert(c.clockCaptured);
  }
  for(const bool night:{false,true}){
    BoundsCanvas c;
    c.clockOnly=true;c.clockCaptured=true;c.nightClock=night;
    for(const auto* time:{"00:00","23:59","12:34:56","--:--"}){
      data.time=time;
      portrait::drawClockTime(c,data,night);
      assert(c.contains(time));
    }
  }
  {
    auto unsynced=fixtureData();unsynced.time="12:35";unsynced.minuteOfDay=12*60+35;unsynced.trusted=false;
    BoundsCanvas clock;
    assert(portrait::classic(clock,SceneId::Clock,unsynced));
    assert(clock.contains("--:--")&&clock.contains("時計未同期")&&clock.clockHands==0);
  }
  {
    auto valid=fixtureData();
    valid.marketName="USD / JPY";
    valid.marketValue=123456789.12;
    BoundsCanvas c;
    portrait::classic(c,SceneId::Markets,valid);
    assert(c.contains("123,456,789.12")&&c.contains("JPY"));
  }
  {
    auto roadData=fixtureData();
    roadData.trafficOverviewValid=true;
    roadData.trafficArea="東京都周辺";
    roadData.trafficObserved="12:34 更新";
    roadData.traffic="通行止め　E1 下り　東京インターチェンジから神奈川インターチェンジまで\n遅延 123分　影響区間 45.6 km\n12/28 12:34 確認";
    TrafficRoadView road;
    road.name="E1 東名高速道路 東京インターチェンジから神奈川インターチェンジまでの長い区間";
    road.delayValid=true;
    road.delayMinutes=123;
    roadData.trafficRoads.push_back(road);
    BoundsCanvas home;
    portrait::classic(home,SceneId::Traffic,roadData);
    assert(home.textCalls.front().x==48);
    assert(std::any_of(home.textCalls.begin(),home.textCalls.end(),[](const auto& call){
      return call.value.find("E1 東名高速道路")!=std::string::npos&&call.x==48&&call.px==32;
    }));
    const auto firstIncident=std::find_if(home.textCalls.begin(),home.textCalls.end(),[](const auto& call){
      return call.value.find("E1 下り")!=std::string::npos;
    });
    assert(firstIncident!=home.textCalls.end()&&firstIncident->y>400&&firstIncident->px>=21);
    assert(std::any_of(home.textCalls.begin(),home.textCalls.end(),[](const auto& call){
      return call.value.find("12:34 確認")!=std::string::npos&&call.y<home::trafficAction(true).y;
    }));
    BoundsCanvas detail;
    portrait::classic(detail,SceneId::Traffic,roadData,true);
    assert(std::any_of(detail.textCalls.begin(),detail.textCalls.end(),[](const auto& call){
      return call.value.find("E1 東名高速道路")!=std::string::npos&&call.x==48&&call.px==23;
    }));
  }
  {
    auto room=fixtureData();
    room.indoorSeries.fill(NAN);
    room.indoorSeriesCount=24;
    for(int i=3;i<24;i+=4)room.indoorSeries[i]=20.f+i*.1f;
    BoundsCanvas hourly;
    assert(portrait::classic(hourly,SceneId::Indoor,room)&&hourly.indoorDashes>0&&hourly.indoorSolid==0);
    assert(hourly.contains("破線は未観測区間"));
    room.indoorSeries.fill(NAN);
    for(int i=0;i<4;++i)room.indoorSeries[i]=18.f+i;
    room.indoorTimes[0]=room.nowEpoch-6*3600;
    room.indoorTimes[1]=room.nowEpoch-6*3600+900;
    room.indoorTimes[2]=room.nowEpoch-6*3600+4500;
    room.indoorTimes[3]=room.nowEpoch;
    BoundsCanvas gaps;
    assert(portrait::classic(gaps,SceneId::Indoor,room));
    assert(gaps.indoorSolid==1&&gaps.indoorDashes>0&&gaps.contains("欠測あり"));
    assert((gaps.timePoints==std::vector<int>{106,132,238,740}));
    room.indoorSeries.fill(NAN);
    room.indoorTimes[0]=room.nowEpoch-6*3600;
    room.indoorTimes[12]=room.nowEpoch-3*3600;
    room.indoorSeries[0]=18.f;
    room.indoorSeries[12]=20.f;
    BoundsCanvas sparse;
    assert(portrait::classic(sparse,SceneId::Indoor,room));
    assert(sparse.indoorDashes==0&&sparse.indoorSolid==0&&sparse.contains("欠測あり"));
    room.indoorSeries.fill(NAN);
    room.indoorSeries[23]=22.4f;
    BoundsCanvas collecting;
    assert(portrait::classic(collecting,SceneId::Indoor,room));
    assert(collecting.contains("履歴を蓄積中")&&!collecting.indoorDashes);
    room.indoorSeries.fill(NAN);room.indoorTimes.fill(0);
    room.indoorSeries[0]=18.f;room.indoorTimes[0]=room.nowEpoch-7*3600;
    room.indoorSeries[1]=std::numeric_limits<float>::infinity();room.indoorTimes[1]=room.nowEpoch-900;
    room.indoorSeries[2]=20.f;room.indoorTimes[2]=0;
    room.indoorSeries[23]=22.4f;room.indoorTimes[23]=room.nowEpoch;
    BoundsCanvas invalid;
    assert(portrait::classic(invalid,SceneId::Indoor,room));
    assert(invalid.timePoints==std::vector<int>{740});
    assert(invalid.contains("履歴を蓄積中")&&!invalid.indoorDashes&&!invalid.indoorSolid);
  }
  for(const auto stage:{portrait::Startup::Initial,portrait::Startup::Connecting,portrait::Startup::WaitingForTime,portrait::Startup::Offline}){
    BoundsCanvas c;portrait::startup(c,stage);
    if(stage==portrait::Startup::Initial)assert(c.contains("初期設定")&&c.contains("Wi-Fi 設定を開きます"));
    else if(stage==portrait::Startup::Offline)assert(c.contains("オフライン")&&c.contains("Wi-Fi"));
    else assert(c.contains("Pixovue"));
    assert(c.latestBaseline<1260);
  }
  assert(portrait::homeRegionAt(SceneId::Earth,400,970)==0);
  assert(portrait::homeRegionAt(SceneId::Earth,400,1070)==-1);
  assert(portrait::homeRegionAt(SceneId::AirQuality,400,1148)==-1);
  const auto field=middle(portrait::primaryTap);
  assert(portrait::homeRegionAt(SceneId::Earth,field.x,field.y)==0);
  assert(portrait::homeRegionAt(SceneId::Clock,field.x,field.y)==-1);
  for(const auto scene:{SceneId::OutdoorConditions,SceneId::Earth,SceneId::CostOfLiving,
      SceneId::AirQuality,SceneId::FuelPrices,SceneId::InternetHealth}){
    const int n=home::detailColumns(scene);
    for(int i=0;i<n;++i){
      const auto r=portrait::detailTile(scene,i,n);
      const auto tap=middle(r);
      assert(r.w>=56&&r.h>=56);
      assert(portrait::homeRegionAt(scene,tap.x,tap.y)==(scene==SceneId::AirQuality&&i==2?-1:i+1));
      assert(portrait::homeRegionAt(scene,tap.x,r.y+r.h)==-1);
    }
  }
  {
    scenedata::Earth earth{};
    earth.count=5;
    for(int i=0;i<earth.count;++i){
      auto& item=earth.events[i];
      item.latitudeValid=item.longitudeValid=true;
      item.longitude=-60+40*i;
    }
    scenerender::EarthUi ui;
    const auto marker=scenerender::project(portrait::earthMap,earth.events[4].latitude,earth.events[4].longitude);
    assert(portrait::touchEarth(earth,ui,marker.x,marker.y));
    assert(ui.selected==4&&ui.page==1);
    const auto back=middle(portrait::earthBack);
    assert(portrait::earthRow(2).y+portrait::earthRow(2).h+12<=portrait::earthBack.y);
    assert(portrait::touchEarth(earth,ui,back.x,back.y)&&ui.page==0&&ui.selected==-1);
    const auto second=portrait::earthRow(1);
    assert(!portrait::touchEarth(earth,ui,second.x,second.y+second.h));
    assert(portrait::touchEarth(earth,ui,second.x,second.y)&&ui.selected==1);
  }
  {
    dailydata::Railway lines{};
    lines.nationwideCount=2;
    std::string full;
    for(int i=0;i<32;++i)full+="線";
    for(int i=0;i<2;++i){
      auto& item=lines.nationwide[i];
      std::strcpy(item.routeName,full.c_str());
      item.kind=dailydata::RailKind::Suspended;
    }
    BoundsCanvas c;
    portrait::railway(c,lines,{},data.nowEpoch,true,false);
    std::string drawn;
    for(const auto& run:c.textRuns)if(run.find("線")==0)drawn+=run;
    assert(drawn==full+full&&c.contains("運転見合わせ"));
  }
  {
    dailydata::Railway rail;
    rail.region.pageCount=5;
    rail.region.routeCount=3;
    rail.region.page=3;
    daily_render::RailUi ui{1,3};
    const auto row=middle(portrait::railRow(2));
    assert(portrait::touchRailway(rail,ui,row.x,row.y)&&ui.selected==2&&ui.page==3);
    const auto star=middle(portrait::railFavorite);
    assert(portrait::touchRailway(rail,ui,star.x,star.y)&&ui.favoriteToggle);
    const auto next=middle(daily_render::railPage(true,true));
    assert(portrait::touchRailway(rail,ui,next.x,next.y)&&ui.page==4&&ui.selected==-1);
    assert(!portrait::touchRailway(rail,ui,row.x,row.y));
  }
  {
    daily_render::FuelUi ui;
    const auto product=middle(controls::rowButton(portrait::fuelProducts,3,4,10));
    const auto period=middle(controls::rowButton(portrait::fuelPeriods,0,3,10));
    assert(portrait::touchFuel(ui,product.x,product.y)&&ui.product==3);
    assert(portrait::touchFuel(ui,period.x,period.y)&&ui.period==0);
    assert(portrait::touchFuel(ui,product.x,observatory::detailAction(true,2).y+1)&&ui.view==1);
  }
  {
    dailydata::CostOfLiving living{};
    living.cpiSeriesCount=dailydata::kCpiSeries;
    daily_render::CostUi ui;
    const auto cell=middle(portrait::livingSeriesCard(5,living.cpiSeriesCount));
    assert(portrait::touchCost(living,ui,cell.x,cell.y)&&ui.selected==5&&ui.view==2);
  }
  {
    BoundsCanvas c;
    portrait::footer(c,"Open-Meteo / CAMS global\n屋外モデル値");
    assert(c.latestBaseline==portrait::footerFirst+portrait::footerLeading);
    assert(c.latestBaseline+8<=disaster_render::bannerTop(true));
  }
  {
    home_services::MyInfraV2 services;
    services.meta.available=true;services.meta.observedAt=10;services.meta.expiresAt=120;
    services.serviceCount=32;
    for(auto& item:services.services){
      item.state=home_services::MyInfraState::Outage;
      item.expiresAtValid=true;std::strcpy(item.expiresAt,"2026-12-20T06:56:00Z");
    }
    const auto next=middle(portrait::pageNext);
    using namespace v2;
    const auto more=portrait::serviceTap(SceneId::MyInfra,{},next.x,next.y,&services,80);
    assert(more.action==TapAction::PageForward&&more.index==home::serviceLayout::homeRows);
    const auto location=middle(portrait::personalRow(2,true));
    const auto item=portrait::serviceTap(SceneId::MyInfra,{Page::Home,more.index},location.x,location.y,&services,80);
    assert(item.action==TapAction::Open&&item.page==Page::MyInfraService&&item.index==7);
  }
  for(int i=0;i<portrait::infraServiceRows;++i){
    const auto tap=middle(portrait::infraServiceCard(i));
    assert(portrait::infraServiceCardAt(tap.x,tap.y)==i);
  }
  for(int i=0;i<portrait::infraWorldRows;++i){
    const auto tap=middle(portrait::infraWorldCard(i));
    assert(portrait::infraWorldCardAt(tap.x,tap.y)==i);
    assert(!portrait::infraWorldMap.contains(tap.x,tap.y));
  }
  for(int i=0;i<portrait::infraAwsRows;++i){
    const auto tap=middle(portrait::infraAwsCard(i));
    assert(portrait::infraAwsCardAt(tap.x,tap.y)==i);
  }
  assert(portrait::internetMap.y+portrait::internetMap.h<=portrait::internetTabs.y);
  const auto af=middle(controls::rowButton(portrait::internetTabs,0,4,10));
  assert(portrait::internetMapControlAt(af.x,af.y).family);
  const auto r=middle(controls::rowButton(portrait::internetTabs,3,4,10));
  assert(portrait::internetMapControlAt(r.x,r.y).root==2);
  const auto status=statusOverlayRect(800,1280);
  for(const auto r:{portrait::infraAwsLink,portrait::infraReturnLink}){
    assert(r.y>status.y+status.h);
    assert(r.y>123&&r.y+r.h<portrait::infraServiceCard(0).y);
    assert(r.h>=44&&r.x+r.w<=752);
    const auto back=disaster_render::portrait::detailBack;
    assert(r.x>=back.x+back.w+12);
  }
  for(int n:{2,3,4}){
    auto first=portrait::tile(0,n);
    assert(first.x==portrait::edge);
    for(int i=1;i<n;++i){
      const auto left=portrait::tile(i-1,n),right=portrait::tile(i,n);
      assert(right.x-left.x-left.w>=12);
      assert(std::abs(right.w-first.w)<=1);
      if(i==n-1)assert(right.x+right.w==portrait::right);
    }
  }
  assert(portrait::spacePrimary.y+portrait::spacePrimary.h<=portrait::spaceMetrics[0].y);
  assert(portrait::spaceMetrics[3].y+portrait::spaceMetrics[3].h<=portrait::spaceChart.y);
  assert(portrait::spaceChart.y+portrait::spaceChart.h<=portrait::spaceFamilies[0].y);
  assert(portrait::spaceFamilies[2].y+portrait::spaceFamilies[2].h<=portrait::spaceNavigation[0].y);
  assert(portrait::detailsTabs.y+portrait::detailsTabs.h+14<=portrait::footerRule);
  assert(portrait::pageBack.y+portrait::pageBack.h+14<=portrait::detailsTabs.y);
  assert(portrait::railRow(4).y+portrait::railRow(4).h+12<=portrait::pageBack.y);
  const auto serviceLast=portrait::infraServiceCard(portrait::infraServiceRows-1);
  assert(serviceLast.y+serviceLast.h+12<=portrait::pageNext.y);
  assert(portrait::infraListStep(0,11,4,true)==4);
  assert(portrait::infraListStep(4,11,4,true)==8);
  assert(portrait::infraListStep(8,11,4,true)==8);
  assert(portrait::infraListStep(8,11,4,false)==4);
  assert(portrait::infraListOffset(12,7,4)==4);
  assert(portrait::homeRegionAt(SceneId::Transit,100,300)==0);
  assert(portrait::homeRegionAt(SceneId::Transit,100,670)==-1);
  using Target=spacehome::DetailTarget;
  const Target aux[]={Target::Wind,Target::Magnetic,Target::Radiation};
  for(int i=0;i<3;++i){
    const auto pt=middle(portrait::spaceMetrics[i+1]);
    assert(portrait::spaceDetailAt(spacehome::Family::Flare,true,true,pt.x,pt.y)==aux[i]);
    const auto rail=portrait::railNext(i);
    assert(portrait::homeRegionAt(SceneId::Transit,rail.x,rail.y)==i+1);
    assert(portrait::homeRegionAt(SceneId::Transit,rail.x+rail.w,rail.y)==-1);
    const auto cost=middle(portrait::costMetric(i));
    const auto target=portrait::serviceTap(SceneId::Cost,{},cost.x,cost.y,nullptr,0);
    assert(target.page==(i?v2::Page::CostEvaluation:v2::Page::CostProviders));
  }
  for(int selected=0;selected<5;++selected){
    const auto family=static_cast<spacehome::Family>(selected);
    for(auto box:{portrait::spacePrimary,portrait::spaceChart,portrait::spaceNavigation[0]}){
      const auto pt=middle(box);
      assert(portrait::spaceDetailAt(family,true,true,pt.x,pt.y)==spacehome::detailTarget(family));
    }
  }
  const Target indicators[]={Target::Radio,Target::Geomagnetic,Target::Ionosphere};
  for(int i=0;i<3;++i){
    const auto b=portrait::spaceFamilies[i];
    assert(portrait::spaceDetailAt(spacehome::Family::Flare,true,true,b.x,b.y)==indicators[i]);
    assert(portrait::spaceDetailAt(spacehome::Family::Flare,true,true,b.x+b.w-1,b.y+b.h-1)==indicators[i]);
  }
  const auto history=middle(portrait::spaceNavigation[2]);
  assert(portrait::spaceDetailAt(spacehome::Family::Radio,true,true,history.x,history.y)==Target::AlertsHistory);
  assert(portrait::spaceDetailAt(spacehome::Family::Radio,true,true,20,history.y)==Target::None);
  assert(portrait::spaceDetailAt(spacehome::Family::Radio,true,true,752,history.y)==Target::None);

  BoundsCanvas c;
  const auto now=data.nowEpoch;
  const scenedata::Earth emptyEarth{};
  const scenerender::EarthUi emptyEarthUi{};
  const scenedata::AirQuality emptyAir{};
  const scenerender::AirUi emptyAirUi{};
  const scenedata::SpaceWeather emptySpaceWeather{};
  const scenerender::SpaceUi emptySpaceUi{};
  const spacehome::Model emptySpaceHome{};
  const dailydata::Railway emptyRailway{};
  const daily_render::RailUi emptyRailUi{};
  const dailydata::FuelPrices emptyFuelPrices{};
  const daily_render::FuelUi emptyFuelUi{};
  const dailydata::CostOfLiving emptyCostOfLiving{};
  const daily_render::CostUi emptyCostUi{};
  const dailydata::OutdoorConditions emptyOutdoor{};
  const daily_render::OutdoorUi emptyOutdoorUi{};
  const internet_health::WorldSnapshot emptyInternetWorld{};
  portrait::earth(c,emptyEarth,emptyEarthUi,now,true,true);
  portrait::earth(c,emptyEarth,scenerender::EarthUi{2},now,true,false);
  portrait::air(c,emptyAir,emptyAirUi,now,true,true);
  portrait::space(c,emptySpaceWeather,emptySpaceUi,emptySpaceHome,now,true,false,nullptr,spacealert::Coverage::Disabled);
  portrait::space(c,emptySpaceWeather,scenerender::SpaceUi{1},emptySpaceHome,now,true,true,nullptr,spacealert::Coverage::Disabled);
  portrait::railway(c,emptyRailway,emptyRailUi,now,true,true);
  portrait::fuelPrices(c,emptyFuelPrices,emptyFuelUi,now,true,true);
  portrait::costOfLiving(c,emptyCostOfLiving,emptyCostUi,now,true,true);
  portrait::outdoor(c,emptyOutdoor,emptyOutdoorUi,now,true,true);
  portrait::journey(c,data,nullptr);
  portrait::journeyAltitude(c,nullptr);
  portrait::cost(c,data,nullptr);
  v2::CostV2 observedCost{};
  observedCost.base.meta.available=true;
  strlcpy(observedCost.base.date,"2026-12-20",sizeof(observedCost.base.date));
  observedCost.base.meta.observedAt=data.nowEpoch-1;
  observedCost.base.meta.fetchedAt=data.nowEpoch-1;
  observedCost.base.meta.expiresAt=data.nowEpoch+300;
  observedCost.articles.todaySummarized={310,true};
  observedCost.evaluation.today={3,true};
  observedCost.evaluation.acceptedToday={2,true};
  observedCost.evaluationDetail.accepted={1,true}; // Incomplete extension must not be mixed with legacy counts.
  auto serviceData=data;
  serviceData.nowEpoch=0;
  v2::JourneyV2 journey{};
  journey.base.meta=observedCost.base.meta;
  journey.locationConsent=home_services::Consent::Granted;
  journey.extrasValid=true;
  journey.extras.movingSeconds={3660,true};
  BoundsCanvas journeyCanvas;
  portrait::journey(journeyCanvas,serviceData,&journey,{v2::Page::Home,0,0,0,false,data.nowEpoch});
  assert(journeyCanvas.contains("1時間1分"));
  const v2::Ui costUi{v2::Page::CostEvaluation,0,0,0,false,data.nowEpoch};
  BoundsCanvas observedCostCanvas;
  portrait::cost(observedCostCanvas,serviceData,&observedCost,costUi);
  assert(observedCostCanvas.contains("310 件"));
  assert(observedCostCanvas.contains("観測内通過率"));
  assert(observedCostCanvas.contains("66.7")&&observedCostCanvas.contains("%"));
  assert(observedCostCanvas.contains("2 / 3 件"));
  assert(observedCostCanvas.contains("母集団の完全性は未提供"));
  auto partialCost=observedCost;
  partialCost.evaluationDetail.accepted={1,true};
  partialCost.evaluationDetail.evaluated={3,true};
  partialCost.evaluationDetail.acceptedPct={99.,true};
  std::strcpy(partialCost.evaluationDetail.coverage,"partial");
  partialCost.evaluationDetail.coverageValid=true;
  BoundsCanvas partialCostCanvas;
  portrait::cost(partialCostCanvas,serviceData,&partialCost,costUi);
  assert(partialCostCanvas.contains("観測内通過率")&&partialCostCanvas.contains("33.3")&&partialCostCanvas.contains("%"));
  assert(!partialCostCanvas.contains("99.0")&&!partialCostCanvas.contains("完全な評価期間"));

  serviceData.costValid=true;
  serviceData.todayUsd=3.82;
  serviceData.todayCalls=81;
  observedCost.dayCount=2;
  std::strcpy(observedCost.days[0].date,"2026-12-18");
  observedCost.days[0].usd={1.54,true};
  observedCost.days[0].complete=true;
  std::strcpy(observedCost.days[1].date,"2026-12-19");
  observedCost.days[1].usd={1.93,true};
  observedCost.days[1].observed=true;
  BoundsCanvas observedHome;
  portrait::cost(observedHome,serviceData,&observedCost,{v2::Page::Home,0,0,0,false,data.nowEpoch});
  assert(observedHome.contains("API呼出")&&observedHome.contains("81 回"));
  assert(observedHome.contains("最終観測額を含む（未確定）"));
  assert(observedHome.costBars==1&&observedHome.costBarOutlines==2);
  assert(observedHome.contains("12/6")&&observedHome.contains("12/19"));
  observedCost.base.meta.expiresAt=data.nowEpoch-1;
  observedCost.base.meta.fetchedAt=data.nowEpoch-301;
  observedCost.base.meta.observedAt=data.nowEpoch-302;
  BoundsCanvas staleCostCanvas;
  portrait::cost(staleCostCanvas,serviceData,&observedCost,costUi);
  assert(staleCostCanvas.contains("310 件"));
  assert(staleCostCanvas.contains("前回集計（更新待ち）"));
  observedCost.base.meta.fetchedAt=data.nowEpoch-3601;
  observedCost.base.meta.observedAt=data.nowEpoch-3602;
  BoundsCanvas expiredCostCanvas;
  portrait::cost(expiredCostCanvas,serviceData,&observedCost,costUi);
  assert(!expiredCostCanvas.contains("310 件"));
  portrait::myInfra(c,nullptr,now);
  portrait::renderInfraWorld(c,{});
  portrait::internetHealth(c,emptyInternetWorld,nullptr,"JP",false,0,true,now,true);
}
