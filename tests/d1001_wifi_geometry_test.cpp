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
    const auto footer=[&](unsigned index){return v::passwordFooter(vertical,index);};
    assert(tap(footer(0)).action==Wifi::Action::UseSaved);
    assert(tap(footer(1)).action==Wifi::Action::None);
    const auto press=[&](bool symbols,v::KeyAction action,char character=0){
      bool found=false;
      v::eachKey(vertical,symbols,[&](const v::Key& key){
        if(key.action==action&&key.character==character){tap(key.box);found=true;}
      });
      assert(found);
    };
    using A=v::KeyAction;
    press(false,A::Character,'1');
    press(false,A::Character,'q');
    press(false,A::Character,'l');
    press(false,A::Shift);
    press(false,A::Character,'m');
    assert(!std::strcmp(ui.password,"1qlM"));
    press(false,A::Erase);
    press(false,A::Layer);
    for(const auto row:v::kSymbolRows)for(char ch:row)press(true,A::Character,ch);
    for(char ch:v::kExtraSymbols)press(true,A::Character,ch);
    press(true,A::Space);
    assert(!std::strcmp(ui.password,"1ql!@#$%^&*()-_=+[]{}?/.,:;<>~|\\'\"\x60 "));
    assert(tap(footer(1)).action==Wifi::Action::Submit);
    assert(tap(footer(2)).action==Wifi::Action::Back);
    assert(ui.password[0]==0);
  }
}
