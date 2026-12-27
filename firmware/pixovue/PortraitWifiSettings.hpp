#pragma once

#include <algorithm>
#include <string>

#include "SettingsStyle.hpp"

namespace miruba {
struct WifiAccessPoint {
  char ssid[33]{};
  int16_t rssi = 0;
  bool supported = false;
  bool saved = false;
};

namespace portrait_wifi {
using pixovue::Canvas;
using pixovue::home::Rect;
namespace style = pixovue::settings_style;

inline constexpr Rect kPasswordField{48,245,704,76};
inline constexpr Rect kScan{48,1070,158,68}, kPrevious{218,1070,108,68}, kNext{338,1070,108,68};
inline constexpr Rect kBack{572,1070,180,68}, kSaved{272,1070,288,68};
inline constexpr unsigned kVisibleNetworks=10;
inline constexpr char kAlphaTop[]="qwertyuiop", kAlphaHome[]="asdfghjkl", kAlphaBottom[]="zxcvbnm";
inline constexpr char kSymbols[][11]={"!@#$%^&*()", "-_=+[]{};:", "'\",.<>/?\\|"};

constexpr Rect listRow(unsigned row) { return {48,218+int(row)*79,704,72}; }

constexpr Rect key(unsigned row,unsigned column,unsigned columns=10,unsigned span=1) {
  constexpr int width=66, gap=7;
  const int left=(800-(int(columns)*width+int(columns-1)*gap))/2;
  return {left+int(column)*(width+gap),391+int(row)*105,int(span)*width+int(span-1)*gap,70};
}

inline void button(Canvas& c,Rect r,std::string_view label,bool enabled=true) {
  const auto fitted=pixovue::uitext::fitText(label,r.w-12,24,16,0);
  style::panel(c,r.x,r.y,r.w,r.h,enabled?style::surface:pixovue::rgb(0x203044));
  c.text(r.x+r.w/2,r.y+r.h/2+9,fitted.size,fitted.value,
         enabled?pixovue::home::ink:pixovue::home::muted,false,true);
}

inline void header(Canvas& c,std::string_view title) {
  c.fill(pixovue::rgb(0x172b40));
  pixovue::home::label(c,48,85,704,title,39,pixovue::home::ink);
  c.rect(48,122,704,2,pixovue::rgb(0x34495b));
}

inline void list(Canvas& c,const WifiAccessPoint* networks,unsigned count,unsigned first,
                 unsigned highlighted,bool scanning,const char* notice,bool keyboardReady=false) {
  header(c,"Wi-Fi 設定");
  pixovue::home::label(c,48,184,704,scanning?"近くのネットワークを検索中":notice?notice:
      !count?"見つかったネットワークはありません":keyboardReady?"↑↓ 選択・Enter 決定・R 再検索・Esc 戻る":"利用可能なネットワーク",27);
  for(unsigned i=0;i<kVisibleNetworks&&first+i<count;++i) {
    const auto& network=networks[first+i];
    const auto r=listRow(i);
    const bool chosen=network.supported&&highlighted==first+i;
    if(chosen)style::panel(c,r.x,r.y,r.w,r.h,style::selected);
    c.rect(r.x,r.y+r.h-1,r.w,1,pixovue::rgb(0x34495b));
    if(chosen)c.rect(r.x+7,r.y+10,4,r.h-20,style::accent);
    pixovue::home::label(c,r.x+22,r.y+32,548,network.ssid,26,network.supported?pixovue::home::ink:pixovue::home::muted);
    c.text(r.x+22,r.y+58,20,std::to_string(network.rssi)+" dBm",pixovue::home::muted);
    if (!network.supported || network.saved)
      c.text(r.x+r.w-20,r.y+46,22,network.supported?"保存済み":"非対応",
             network.supported?style::accent:pixovue::home::muted,true);
    else {
      const int x=r.x+r.w-26, y=r.y+r.h/2;
      c.line({x-6,y-8},{x+2,y},style::accent,2);
      c.line({x+2,y},{x-6,y+8},style::accent,2);
    }
  }
  if(count)c.text(752,1029,23,std::to_string(first+1)+" - "+std::to_string(std::min(first+kVisibleNetworks,count))+" / "+std::to_string(count),pixovue::home::muted,true);
  button(c,kScan,scanning?"検索中":"再検索",!scanning);
  if(first)button(c,kPrevious,"前へ");
  if(first+kVisibleNetworks<count)button(c,kNext,"次へ");
  button(c,kBack,"戻る");
}

inline void password(Canvas& c,const WifiAccessPoint& network,size_t length,bool symbols,bool shifted,
                     const char* notice,bool keyboardReady=false) {
  header(c,"Wi-Fi パスワード");
  c.text(48,184,25,"ネットワーク",pixovue::home::muted);
  pixovue::home::label(c,48,224,704,network.ssid,32,pixovue::home::ink);
  const auto box=kPasswordField;
  style::panel(c,box.x,box.y,box.w,box.h,style::surface);
  const auto masked=(length>36?std::string("…"):std::string())+std::string(std::min<size_t>(length,36),'*');
  pixovue::home::label(c,box.x+20,box.y+47,box.w-159,length?masked:"パスワード",28,length?pixovue::home::ink:pixovue::home::muted);
  c.text(box.x+box.w-20,box.y+47,21,std::to_string(length)+" 文字",style::accent,true);
  pixovue::home::label(c,48,361,704,notice?notice:keyboardReady?
      "ASCII 文字を入力・Enter で接続・Esc で戻る":"ASCII 文字を8文字以上入力してください",23);
  const auto character=[&](Rect r,char value){char label[]{value,0};button(c,r,label);};
  if (symbols) {
    for(unsigned row=0;row<3;++row)for(unsigned col=0;col<10;++col)
      character(key(row,col),kSymbols[row][col]);
    character(key(3,0),'`');character(key(3,1),'~');
    button(c,key(3,2,10,6),"Space");
  } else {
    const auto withShift=[&](char value){return shifted?char(value-'a'+'A'):value;};
    for(unsigned col=0;col<10;++col) {
      character(key(0,col),"1234567890"[col]);
      character(key(1,col),withShift(kAlphaTop[col]));
    }
    for(unsigned col=0;col<9;++col)character(key(2,col,9),withShift(kAlphaHome[col]));
    button(c,key(3,0),shifted?"大文字":"Shift");
    for(unsigned col=0;col<7;++col)character(key(3,col+1),withShift(kAlphaBottom[col]));
    button(c,key(4,2,10,6),"Space");
  }
  button(c,key(3,8,10,2),"削除");
  button(c,key(4,0,10,2),symbols?"英字":"記号");
  button(c,key(4,8,10,2),"接続",length>=8);
  if(network.saved)button(c,kSaved,"保存済みで接続");
  button(c,kBack,"戻る");
}

inline void connecting(Canvas& c,const WifiAccessPoint& network,const char* notice) {
  header(c,"Wi-Fi 接続中");
  c.text(48,198,26,"接続先",pixovue::home::muted);
  pixovue::home::label(c,48,250,704,network.ssid,38,pixovue::home::ink);
  c.rect(48,316,704,2,pixovue::rgb(0x34495b));
  pixovue::home::label(c,48,398,704,notice&&*notice?notice:"ネットワークへの接続を確認しています",
                       28,pixovue::home::muted);
}
}  // namespace portrait_wifi
}  // namespace miruba
