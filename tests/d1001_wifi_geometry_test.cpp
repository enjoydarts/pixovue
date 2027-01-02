#include "WifiSettings.hpp"
#include <cassert>
#include <cstring>

int main(){
  namespace h=miruba::landscape_wifi;
  namespace v=miruba::portrait_wifi;
  using Wifi=miruba::WifiSettings;
  for(const bool vertical:{false,true}){
    Wifi ui;
    ui.setScreen(vertical?tab5::ScreenLayout{800,1280}:tab5::d1001Screen,false);
    ui.count=12;
    for(unsigned i=0;i<ui.count;++i)ui.networks[i]={"合成ネットワーク",-42,true,true};
    ui.showList();
    const auto tap=[&](pixovue::home::Rect b){
      assert(b.w>=44&&b.h>=44&&b.x>=0&&b.y>=0);
      assert(b.x+b.w<=(vertical?800:1280)&&b.y+b.h<=(vertical?1280:800));
      return ui.tap(b.x+b.w/2,b.y+b.h/2);
    };
    const auto key=[&](unsigned row,unsigned col,unsigned columns=10){
      return vertical?v::key(row,col,columns):h::key(row,col,columns);
    };
    const auto back=vertical?v::kBack:h::kBack;
    const auto visible=vertical?v::kVisibleNetworks:h::kVisibleNetworks;
    for(unsigned i=0;i<visible;++i){
      const auto row=vertical?v::listRow(i):h::listRow(i);
      assert(row.y+row.h<=back.y);
      const auto action=tap(row);
      assert(action.action==Wifi::Action::Select&&action.index==i);
    }
    assert(tap(back).action==Wifi::Action::Back);
    assert(tap(vertical?v::kScan:h::kRescan).action==Wifi::Action::Scan);
    ui.choose(0);
    assert(tap(vertical?v::kSaved:h::kSaved).action==Wifi::Action::UseSaved);
    tap(key(1,0));
    tap(key(2,8,9));
    tap(key(3,0));
    tap(key(3,7));
    assert(!std::strcmp(ui.password,"qlM"));
    tap(key(3,9));
    tap(key(4,0));
    for(unsigned r=0;r<3;++r)for(unsigned i=0;i<10;++i)tap(key(r,i));
    assert(!std::strcmp(ui.password+2,"!@#$%^&*()-_=+[]{};:'\",.<>/?\\|"));
    tap(key(3,0));tap(key(3,1));tap(key(3,4));
    assert(!std::strcmp(ui.password+32,"`~ "));
    assert(tap(key(4,9)).action==Wifi::Action::Submit);
    assert(tap(back).action==Wifi::Action::Back);
    assert(ui.password[0]==0);
  }
}
