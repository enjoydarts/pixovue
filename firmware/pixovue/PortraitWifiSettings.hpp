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
  bool openNetwork = false;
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
  style::panel(c,r.x,r.y,r.w,r.h,enabled?style::surface:pixovue::rgb(0x111a1a));
  c.text(r.x+r.w/2,r.y+r.h/2+9,fitted.size,fitted.value,
         enabled?style::ink:style::faint,false,true);
}

inline void header(Canvas& c,std::string_view title) {
  style::sectionHeader(c,"通信",title);
}

inline std::string protectionText(const WifiAccessPoint& network) {
  std::string state=network.openNetwork?"オープン":"保護あり";
  if(network.saved)state+=" ・ 保存済み";
  if(!network.supported)state+=" ・ 非対応";
  return state;
}

inline void listContent(Canvas& c,const WifiAccessPoint* networks,unsigned count,unsigned first,
        unsigned highlighted,bool scanning,const char* notice,bool keyboardReady,
        unsigned visible,Rect (*row)(unsigned),Rect scan,Rect previous,Rect next,Rect back) {
  const bool empty=!count&&!scanning;
  if(empty)style::emptyState(c,"通信","Wi-Fi ・ 接続設定","ネットワークが見つかりません",
                            notice&&*notice?notice:"再検索するか、アクセスポイントを確認してください。");
  else header(c,"Wi-Fi ・ 接続設定");
  const int width=c.width()-96;
  if(!empty){
    pixovue::home::label(c,48,c.height()>c.width()?163:143,width,
          scanning?"近くのネットワークを検索中":notice&&*notice?notice:
          keyboardReady?"USB キーボード接続中":"利用可能なネットワーク",20,style::muted);
  }
  for(unsigned i=0;i<visible&&first+i<count;++i) {
    const auto& network=networks[first+i];
    const auto box=row(i);
    const bool chosen=network.supported&&highlighted==first+i;
    const int inset=c.height()>c.width()?0:16;
    c.rect(box.x+inset,box.y+2,box.w-inset*2,1,style::rule);
    if(chosen)c.circle({box.x+inset+6,box.y+24},5,style::accent);
    pixovue::home::label(c,box.x+inset+22,box.y+32,box.w-inset*2-176,network.ssid,26,network.supported?style::ink:style::faint);
    pixovue::home::label(c,box.x+inset+22,box.y+56,box.w-inset*2-176,protectionText(network),20,style::muted);
    c.text(box.x+box.w-inset-10,box.y+35,25,std::to_string(network.rssi)+" dBm",style::ink,true);
  }
  if(count)c.text(c.width()-48,scan.y-10,19,std::to_string(first+1)+"−"+std::to_string(std::min(first+visible,count))+
                  " / "+std::to_string(count),style::faint,true);
  c.rect(48,scan.y-5,width,1,style::rule);
  style::control(c,scan,scanning?"検索中":"再検索",scanning?style::faint:style::accent);
  style::control(c,previous,"前へ",first?style::accent:style::faint,true);
  style::control(c,next,"次へ",first+visible<count?style::accent:style::faint,true);
  style::control(c,back,"戻る",style::accent,true);
}

inline void list(Canvas& c,const WifiAccessPoint* networks,unsigned count,unsigned first,
                 unsigned highlighted,bool scanning,const char* notice,bool keyboardReady=false) {
  listContent(c,networks,count,first,highlighted,scanning,notice,keyboardReady,kVisibleNetworks,listRow,
              kScan,kPrevious,kNext,kBack);
}

inline void maskedPassword(Canvas& c,int x,int baseline,size_t length) {
  if(!length){c.text(x,baseline,26,"--",style::faint);return;}
  const int count=static_cast<int>(std::min<size_t>(length,36));
  for(int i=0;i<count;++i)c.circle({x+7+i*14,baseline-9},5,style::ink);
}

inline void password(Canvas& c,const WifiAccessPoint& network,size_t length,bool symbols,bool shifted,
                     const char* notice,bool keyboardReady=false) {
  header(c,"Wi-Fi ・ 接続設定");
  pixovue::home::label(c,48,177,704,network.ssid,35,style::ink);
  c.text(48,228,23,"パスワード",style::muted);
  const auto box=kPasswordField;
  style::panel(c,box.x,box.y,box.w,box.h,style::surface);
  maskedPassword(c,box.x+20,box.y+47,length);
  c.text(box.x+box.w-20,box.y+47,21,std::to_string(length)+" 文字",style::accent,true);
  pixovue::home::label(c,48,361,704,notice?notice:keyboardReady?
      "ASCII 文字を入力・Enter で接続・Esc で戻る":"ASCII 文字を8文字以上入力してください",23,style::muted);
  const auto character=[&](Rect r,char value){
    const char label[]{value,0};
    c.rect(r.x,r.y,r.w,r.h,style::selected);
    style::control(c,r,label,style::ink);
  };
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
  const auto message=notice&&*notice?std::string(notice):
      std::string(network.ssid)+" に接続しています。結果を確認するまで待機してください。";
  style::emptyState(c,"通信","Wi-Fi ・ 接続設定","接続中",message);
}
}  // namespace portrait_wifi
}  // namespace miruba
