#pragma once

#include "PortraitWifiSettings.hpp"
#include "SettingsStyle.hpp"

namespace miruba::landscape_wifi {
using pixovue::Canvas;
using pixovue::rgb;
using pixovue::settings_style::accent;
using pixovue::settings_style::faint;
using pixovue::settings_style::ink;
using pixovue::settings_style::muted;
using pixovue::settings_style::rule;
using pixovue::settings_style::surface;
using pixovue::settings_style::selected;
using pixovue::uitext::fitText;
using Rect=pixovue::home::Rect;

inline constexpr Rect kBack{1000,720,248,64},kRescan{32,720,168,64};
inline constexpr Rect kPrevious{216,720,104,64},kNext{328,720,104,64};
inline constexpr unsigned kVisibleNetworks=7;
constexpr Rect listRow(unsigned row){return {32,154+int(row)*76,1216,68};}
constexpr Rect key(unsigned row,unsigned column,unsigned columns=10) {
  return portrait_wifi::key(false,row,column,columns);
}
inline void list(Canvas& c,const WifiAccessPoint* networks,unsigned count,unsigned first,
                 unsigned highlighted,bool scanning,const char* notice,bool keyboardReady=false) {
  portrait_wifi::listContent(c,networks,count,first,highlighted,scanning,notice,keyboardReady,kVisibleNetworks,listRow,
                             kRescan,kPrevious,kNext,kBack);
}
inline void password(Canvas& c,const WifiAccessPoint& ap,size_t length,bool symbols,bool shifted,
                     const char* notice,bool saved,bool keyboardReady=false) {
  auto network=ap;
  network.saved=saved;
  portrait_wifi::passwordContent(c,network,length,symbols,shifted,notice,keyboardReady,false);
}
inline void connecting(Canvas& c,const WifiAccessPoint& ap,const char* notice) {
  portrait_wifi::connecting(c,ap,notice);
}
} // namespace miruba::landscape_wifi
