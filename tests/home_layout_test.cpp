#include <cassert>
#include "ClassicHome.hpp"
#include "SettingsStyle.hpp"
#include "HomeGlobe.hpp"
#include "StatusOverlay.hpp"

using namespace pixovue;
using namespace pixovue::home;
struct Sample : Canvas {
  int separators=0;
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
  void line(Point,Point,Color,int) override {}
  void circle(Point,int r,Color) override { if(r==7)++markers; }
  void text(int x,int,int size,std::string_view value,Color,bool,bool) override {
    textRuns.emplace_back(value);
    lastEnd = x + advance(value,size);
  }
};
int main() {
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
      assert(detailRegionAt(scene,x,y)==(hit && hasDetail(scene)?0:-1));
    }
    const int n=detailColumns(scene);
    if(!n) assert(detailRegionAt(scene,64,600)==-1);
    for(int j=0;j<n;++j){
      auto box=columnRect(j,n);
      for(int y:{525,600,702}){
        for(int x:{box.x,box.x+box.w/2,box.x+box.w-9})assert(detailRegionAt(scene,x,y)==j+1);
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
  auto data=fixtureData();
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
  assert(box.x+box.w==1216 && box.y+box.h<primaryRegion.y);
}
