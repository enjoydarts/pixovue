#include <cassert>
#include "ClassicHome.hpp"
#include "SettingsStyle.hpp"
#include "HomeGlobe.hpp"
#include "StatusOverlay.hpp"

using namespace pixovue;
using namespace pixovue::home;
struct Sample : Canvas {
  int separators=0;
  std::vector<int> baselines;
  void alphaRect(int x,int y,int w,int h,Color,uint8_t alpha) override {
    if(y==554&&w==2&&h==116&&alpha>0) {
      assert(x>edge&&x<home::right);
      ++separators;
    }
  }
  int lastEnd = 0, markers = 0, captures = 0;
  std::vector<std::string> textRuns;
  void clockBackdrop() override { ++captures; }
  void fill(Color) override {}
  void rect(int,int,int,int,Color) override {}
  int dashed=0,solid=0,indoorPoints=0,clockHands=0;
  void line(Point a,Point b,Color,int w) override {
    if(a.x==286&&a.y==346)++clockHands;
    if(a.x>=740&&a.x<=1210&&b.x>=740&&b.x<=1210&&a.y>=220&&a.y<=590&&b.y>=220&&b.y<=590) {
      if(w==2)++dashed;
      if(w==3)++solid;
    }
  }
  void circle(Point p,int r,Color) override {
    if(r==7)++markers;
    if(r==4&&p.x>=740&&p.x<=1210&&p.y>=220&&p.y<=590)++indoorPoints;
  }
  bool mapPng(int,int,int,int,const uint8_t* data,size_t size) override { return data&&size; }
  void text(int x,int y,int size,std::string_view value,Color,bool,bool) override {
    baselines.push_back(y);
    textRuns.emplace_back(value);
    lastEnd = x + advance(value,size);
  }
};
int main() {
  {
    Data night{};
    night.time="23:41";night.date="1月1日";night.trusted=true;
    night.weatherValid=true;
    night.temperature=8;
    night.weatherCode=3;
    night.condition="くもり";
    Sample fresh;
    render(fresh,SceneId::Night,night);
    assert(fresh.captures==1);
    assert((fresh.textRuns==std::vector<std::string>{"23:41","1月1日"}));
    night.weatherLocation.expired=true;
    Sample expired;
    render(expired,SceneId::Night,night);
    assert(expired.textRuns==fresh.textRuns);
  }
  constexpr std::array<int,4> before{{0,-1,1,3}}, after{{0,-1,1,0}};
  const auto outdoor = SceneId::OutdoorConditions;
  assert(tapMetric(outdoor,outdoor,3,before,before)==3);
  assert(tapMetric(outdoor,outdoor,3,before,after)==-1);
  assert(tapMetric(outdoor,outdoor,1,before,before)==-1);
  assert(tapMetric(outdoor,outdoor,2,before,after)==1);
  assert(tapMetric(outdoor,SceneId::AirQuality,2,before,after)==-1);
  for(int region : {-1,4}) assert(tapMetric(outdoor,outdoor,region,before,before)==-1);
  for(auto scene:{SceneId::Weather,SceneId::Forecast,SceneId::Markets,SceneId::Indoor,SceneId::News}){
    DetailState detail;
    assert(!detail.enter(scene) && !detail.active);
    assert(detailRegionAt(scene,640,300)==-1 && detailRegionAt(scene,100,600)==-1);
  }
  for(bool banner:{false,true}){
    Sample source;
    footer(source,"出典 A\n出典 B",banner);
    const int last=banner?739:757;
    assert((source.baselines==std::vector<int>{last-26,last}));
    assert(source.textRuns.back()=="出典 B");
  }
  for(int n=2;n<=4;++n) {
    Sample sample;
    for(int i=0;i<n;++i)column(sample,i,n,"label","value");
    assert(sample.separators==n-1);
  }
  for(const auto& button:settings_style::adjustments){
    assert(button.contains(button.x,button.y));
    assert(!button.contains(button.x+button.w,button.y));
    assert(!button.contains(button.x,button.y+button.h));
    for(const auto& other:settings_style::adjustments){
      if(&button==&other)continue;
      assert(!other.contains(button.x,button.y));
    }
  }
  for(int i=0;i<12;++i)
    assert(settings_style::pageNumber(settings_navigation::menuPageAt(i))==i+1);
  assert(settings_style::pageNumber(settings_navigation::kMenuPage)==0);
  for (size_t i=0;i<kSceneCount;++i) {
    const auto scene = SceneId(i);
    DetailState state;
    assert(!state.activeFor(scene));
    assert(state.enter(scene)==hasDetail(scene));
    assert(state.activeFor(scene)==hasDetail(scene));
    const bool infra=scene==SceneId::Infra||scene==SceneId::InfraWorld;
    if(metricGrid(scene)) {
      for(int i=0;i<detailColumns(scene);++i){
        auto box=metricTile(false,i);
        for(int y:{box.y,box.y+box.h/2,box.y+box.h-1}){
          assert(detailRegionAt(scene,box.x,y)==i+1);
          assert(detailRegionAt(scene,box.x+box.w-1,y)==i+1);
          assert(detailRegionAt(scene,box.x+box.w,y)==-1);
        }
        assert(detailRegionAt(scene,box.x,box.y+box.h)==-1);
      }
      assert(detailRegionAt(scene,600,315)==0&&detailRegionAt(scene,943,502)==0);
    } else if(scene==SceneId::AirQuality) {
      for(int i=0;i<2;++i) {
        const auto area=airTile(false,i);
        for(int x:{area.x,area.x+area.w/2,area.x+area.w-1})
          for(int y:{area.y,area.y+area.h/2,area.y+area.h-1})assert(detailRegionAt(scene,x,y)==i+1);
        assert(detailRegionAt(scene,area.x+area.w,area.y)==-1);
        assert(detailRegionAt(scene,area.x,area.y+area.h)==-1);
      }
      assert(detailRegionAt(scene,84,300)==0&&detailRegionAt(scene,970,560)==0);
      assert(detailRegionAt(scene,84,590)==-1);
    } else for(int x:{47,48,63,64,640,1215,1216,1231,1232}) for(int y:{144,145,300,484,485}) {
      const bool hit = infra ? x>=48&&x<1232&&y>=145 : x>=64&&x<1216&&y>=145&&y<485;
      assert(detailRegionAt(scene,x,y)==(hit && hasDetail(scene) && scene!=SceneId::SpaceWeather &&
        !usesServiceLayout(scene)?0:-1));
    }
    const int n=detailColumns(scene);
    if(!n)assert(detailRegionAt(scene,64,600)==(infra?0:-1));
    if(infra){
      assert(detailRegionAt(scene,640,693)==0);
      assert(detailRegionAt(scene,1231,709)==0);
      assert(detailRegionAt(scene,640,710)==-1);
    }
    if(!metricGrid(scene)&&scene!=SceneId::AirQuality)for(int j=0;j<n;++j){
      auto box=columnRect(j,n);
      for(int y:{525,600,702}){
        const bool supported=!(scene==SceneId::AirQuality&&j==2);
        for(int x:{box.x,box.x+box.w/2,box.x+box.w-9})assert(detailRegionAt(scene,x,y)==(supported?j+1:-1));
        assert(detailRegionAt(scene,box.x+box.w-8,y)==-1);
        assert(detailRegionAt(scene,box.x+box.w-1,y)==-1);
      }
      for(int y:{524,703})assert(detailRegionAt(scene,box.x,y)==-1);
    }
    state.sceneChanged(SceneId((i+1)%kSceneCount));
    assert(!state.active);
    state.enter(scene);
    state.close();
    assert(!state.active);
  }
  assert(closeRegion.contains(closeRegion.x,closeRegion.y));
  assert(!closeRegion.contains(closeRegion.x+closeRegion.w,closeRegion.y));
  for(const auto box:{update::check,update::install,update::rollback,update::stop,update::confirm,update::cancel}) {
    assert(box.contains(box.x,box.y));
    assert(box.contains(box.x+box.w-1,box.y+box.h-1));
    assert(!box.contains(box.x+box.w,box.y));
    assert(!box.contains(box.x-1,box.y));
    assert(!box.contains(box.x,box.y+box.h));
  }
  assert(!update::confirm.contains(395,395));
  assert(!update::confirm.contains(639,450));
  assert(!update::confirm.contains(540,730));
  assert(!update::install.contains(401,380));
  assert(!update::rollback.contains(819,380));
  Sample c;
  for(auto value:{"-99999.9","+0.1","0","--","123,456.7"}){
    int end=metric(c,value,"円/18L");
    assert(end<=edge+590 && c.lastEnd==end);
  }
  assert(closeRegion.x==32&&closeRegion.y>=12&&closeRegion.h>=64);
  assert(!closeRegion.contains(930,30));
  auto data=fixtureData();
  auto emptyJourney=data;
  auto journeyPng=std::make_shared<std::array<uint8_t,8>>();
  emptyJourney.journeyMap=std::shared_ptr<const uint8_t>(journeyPng,journeyPng->data());
  emptyJourney.journeyMapSize=journeyPng->size();
  emptyJourney.journeyRouteStatus="insufficient";
  Sample journey;
  assert(renderHome(journey,SceneId::Journey,emptyJourney));
  assert(std::find(journey.textRuns.begin(),journey.textRuns.end(),"表示できる移動区間なし")!=journey.textRuns.end());
  assert(std::none_of(journey.textRuns.begin(),journey.textRuns.end(),[](const std::string& value){
    return value.find("プライバシー保護")!=std::string::npos;
  }));
  Sample traffic;
  auto incident=data;
  incident.trafficRoads.push_back({"合成道路A",0,0,0,0,true,false,8,0});
  incident.traffic="通行止め 上り\n柏インターチェンジ → 三郷ジャンクション\n事故により合流地点付近で車線規制中です。\n渋滞 2.4 km　遅延 8分";
  assert(renderHome(traffic,SceneId::Traffic,incident));
  assert(std::find(traffic.textRuns.begin(),traffic.textRuns.end(),"渋滞 2.4 km　遅延 8分")!=traffic.textRuns.end());
  const auto history=[&](std::initializer_list<std::pair<int64_t,float>> rows){
    auto sample=fixtureData();sample.indoorSeries.fill(NAN);sample.indoorTimes.fill(0);
    sample.indoorSeriesCount=sample.indoorSeries.size();
    size_t i=0;for(const auto& row:rows){sample.indoorTimes[i]=sample.nowEpoch-row.first;sample.indoorSeries[i]=row.second;++i;}
    return sample;
  };
  auto recent=history({{900,20.f},{0,21.f}});
  Sample indoor;
  assert(renderHome(indoor,SceneId::Indoor,recent));
  assert(indoor.solid==1&&indoor.dashed==0&&indoor.indoorPoints==2);
  auto hourly=history({{3600,20.f},{0,21.f}});
  Sample dashed;
  assert(renderHome(dashed,SceneId::Indoor,hourly));
  assert(dashed.dashed>0&&dashed.solid==0&&dashed.indoorPoints==2);
  assert(std::find(dashed.textRuns.begin(),dashed.textRuns.end(),"破線は未観測区間")!=dashed.textRuns.end());
  auto missingHistory=history({{3601,20.f},{0,21.f}});
  Sample missing;
  assert(renderHome(missing,SceneId::Indoor,missingHistory));
  assert(missing.dashed==0&&missing.solid==0&&missing.indoorPoints==2);
  assert(std::find(missing.textRuns.begin(),missing.textRuns.end(),"欠測あり")!=missing.textRuns.end());
  auto collectingHistory=history({{0,22.4f}});
  Sample collecting;
  assert(renderHome(collecting,SceneId::Indoor,collectingHistory));
  assert(collecting.indoorPoints==1&&collecting.dashed==0&&collecting.solid==0);
  assert(std::find(collecting.textRuns.begin(),collecting.textRuns.end(),"履歴を蓄積中")!=collecting.textRuns.end());
  auto invalidHistory=history({{7*3600,18.f},{900,22.4f},{0,20.f},{0,22.4f}});
  invalidHistory.indoorSeries[0]=NAN;
  invalidHistory.indoorSeries[1]=std::numeric_limits<float>::infinity();
  invalidHistory.indoorSeries[2]=20.f;invalidHistory.indoorTimes[2]=0;
  Sample invalid;
  assert(renderHome(invalid,SceneId::Indoor,invalidHistory));
  assert(invalid.indoorPoints==1&&invalid.dashed==0&&invalid.solid==0);
  assert(renderHome(c,SceneId::Clock,data));
  assert(c.captures==1);
  c.textRuns.clear();
  data.time="23:59";data.date="2026年12月31日";data.minuteOfDay=23*60+59;
  drawHomeTime(c,data);
  assert(c.captures==1&&std::find(c.textRuns.begin(),c.textRuns.end(),data.time)!=c.textRuns.end());
  assert(std::find(c.textRuns.begin(),c.textRuns.end(),data.date)!=c.textRuns.end());
  assert(landscapeClockTimeRect.contains(landscapeClockDigits.x,landscapeClockDigits.y));
  assert(landscapeClockTimeRect.contains(landscapeClockDigits.x+landscapeClockDigits.w-1,
                                        landscapeClockDigits.y+landscapeClockDigits.h-1));
  auto unsynced=data;unsynced.time="12:35";unsynced.trusted=false;unsynced.minuteOfDay=12*60+35;
  Sample noClock;
  assert(renderHome(noClock,SceneId::Clock,unsynced));
  assert(noClock.clockHands==0);
  assert(std::find(noClock.textRuns.begin(),noClock.textRuns.end(),"--:--")!=noClock.textRuns.end());
  assert(std::find(noClock.textRuns.begin(),noClock.textRuns.end(),"時計未同期")!=noClock.textRuns.end());
  for(int i=0;i<=int(SceneId::Night);++i)assert(renderHome(c,SceneId(i),data));
  assert(!renderHome(c,SceneId::Earth,data));
  c.markers=0;
  globe(c,"XX");
  assert(c.markers==0);
  globe(c,"JP");
  assert(c.markers==1);
  const std::string longText="日本語 ABCDEFGHIJKLMNOPQRSTUVWXYZ 晴れ";
  std::string reassembled;
  for(const auto& line:uitext::wrapPixels(longText,170,38,30)) {
    assert(home::advance(line,38)<=170);
    reassembled+=line;
  }
  assert(reassembled==longText);
  const auto rare=uitext::wrapPixels("速報𠮷野",50,26,8);
  reassembled.clear();
  for(const auto& line:rare)reassembled+=line;
  assert(reassembled=="速報𠮷野");
  StatusOverlayState a,b;
  b.home=true;
  assert(a!=b);
  b.home=false;
  b.detail=true;
  assert(a!=b);
  auto box=statusOverlayRect(1280,800,true);
  assert(box.x>=980 && box.x+box.w<=1280 && box.y>=0 && box.y+box.h<=40);
  assert(box.y+box.h<primaryRegion.y);
}
