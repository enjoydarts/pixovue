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
  int dashed=0,solid=0;
  void line(Point a,Point b,Color,int w) override {
    if(a.x>=378 && a.y>=547 && b.y>=547 && a.x<b.x) {
      dashed+=w==2 && b.x-a.x<16;
      solid+=w==4;
    }
  }
  void circle(Point,int r,Color) override { if(r==7)++markers; }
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
    night.time="23:41";
    night.weatherValid=true;
    night.temperature=8;
    night.weatherCode=3;
    night.condition="くもり";
    Sample fresh;
    render(fresh,SceneId::Night,night);
    assert(fresh.captures==1);
    assert(std::find(fresh.textRuns.begin(),fresh.textRuns.end(),"くもり　8 °C")!=fresh.textRuns.end());
    night.weatherLocation.expired=true;
    Sample expired;
    render(expired,SceneId::Night,night);
    assert(std::find(expired.textRuns.begin(),expired.textRuns.end(),"地点の再取得待ち")!=expired.textRuns.end());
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
    for(int x:{63,64,640,1215,1216}) for(int y:{144,145,300,484,485}) {
      const bool hit = x>=64 && x<1216 && y>=145 && y<485;
      assert(detailRegionAt(scene,x,y)==(hit && hasDetail(scene) && scene!=SceneId::SpaceWeather &&
        !usesServiceLayout(scene)?0:-1));
    }
    const int n=detailColumns(scene);
    if(!n) assert(detailRegionAt(scene,64,600)==-1);
    for(int j=0;j<n;++j){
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
  Sample indoor;
  data.indoorSeries.fill(NAN);
  data.indoorSeriesCount=24;
  for(int i=3;i<24;i+=4)data.indoorSeries[i]=20.f+i*.1f;
  assert(renderHome(indoor,SceneId::Indoor,data));
  assert(indoor.dashed==40 && indoor.solid==0);
  assert(std::find(indoor.textRuns.begin(),indoor.textRuns.end(),"破線は未観測区間")!=indoor.textRuns.end());
  auto gap=data;
  gap.indoorSeries[7]=NAN;
  Sample missing;
  assert(renderHome(missing,SceneId::Indoor,gap)&&missing.dashed==40&&missing.solid==0);
  assert(std::find(missing.textRuns.begin(),missing.textRuns.end(),"破線は未観測区間")!=missing.textRuns.end());
  data.indoorSeries[5]=20.6f;
  indoor.dashed=0;
  assert(renderHome(indoor,SceneId::Indoor,data)&&indoor.dashed==40&&indoor.solid==0);
  data.indoorSeries[5]=NAN;
  data.indoorSeries[4]=20.5f;
  assert(renderHome(indoor,SceneId::Indoor,data)&&indoor.solid==1);
  assert(renderHome(c,SceneId::Clock,data));
  assert(c.captures==1);
  c.textRuns.clear();
  data.time="23:59";
  drawHomeTime(c,data);
  assert(c.captures==1 && c.textRuns.size()==1 && c.textRuns.front()==data.time);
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
