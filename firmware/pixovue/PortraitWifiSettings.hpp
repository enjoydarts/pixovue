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

inline constexpr Rect kPasswordField{48,246,704,76};
inline constexpr Rect kScan{48,1070,158,68}, kPrevious{218,1070,108,68}, kNext{338,1070,108,68};
inline constexpr Rect kBack{572,1070,180,68}, kSaved{272,1070,288,68};
inline constexpr unsigned kVisibleNetworks=10;
inline constexpr char kAlphaTop[]="qwertyuiop",kAlphaHome[]="asdfghjkl",kAlphaBottom[]="zxcvbnm";
inline constexpr std::string_view kDigits="1234567890";
inline constexpr std::string_view kSymbolRows[]={"!@#$%^&*()","-_=+[]{}?/",".,:;<>~|"};
inline constexpr std::string_view kExtraSymbols="\\\'\"\x60";
enum class KeyAction { Character, Shift, Layer, Space, Erase };
struct Key {
  Rect box;
  KeyAction action;
  char character=0;
};

constexpr Rect listRow(unsigned row) { return {48,218+int(row)*79,704,72}; }

constexpr Rect keyRect(bool portrait,unsigned row,unsigned column,unsigned columns=10) {
  const int width=portrait?64:111,gap=8,count=portrait?800:1280;
  const int left=(count-(int(columns)*width+int(columns-1)*gap))/2;
  return {left+int(column)*(width+gap),(portrait?380:363)+int(row)*(portrait?104:53),
          width,portrait?96:47};
}

constexpr Rect key(bool portrait,unsigned row,unsigned column,unsigned columns=10) {
  return keyRect(portrait,row,column,columns);
}
constexpr Rect key(unsigned row,unsigned column,unsigned columns=10) {
  return keyRect(true,row,column,columns);
}

constexpr Rect optionRect(bool portrait,unsigned column,unsigned count) {
  const int span=portrait?704:1184;
  return {48+int(column)*span/int(count),portrait?805:577,span/int(count),portrait?59:57};
}

constexpr Rect passwordFooter(bool portrait,unsigned position) {
  const int span=portrait?704:1184;
  return {48+int(position)*span/3,portrait?1115:698,span/3,66};
}

template<typename Callback>
inline void eachKey(bool portrait,bool symbols,Callback visit) {
  const auto row=[&](unsigned index,std::string_view values) {
    for(unsigned i=0;i<values.size();++i)visit(Key{keyRect(portrait,index,i,values.size()),KeyAction::Character,values[i]});
  };
  row(0,kDigits);
  if(symbols)for(unsigned i=0;i<std::size(kSymbolRows);++i)row(i+1,kSymbolRows[i]);
  else {row(1,kAlphaTop);row(2,kAlphaHome);row(3,kAlphaBottom);}
  constexpr KeyAction actions[]={KeyAction::Layer,KeyAction::Shift,KeyAction::Space,KeyAction::Erase};
  const unsigned count=symbols?8:4;
  for(unsigned i=0;i<std::size(actions);++i)visit(Key{optionRect(portrait,i,count),actions[i]});
  if(symbols)for(unsigned i=0;i<kExtraSymbols.size();++i)
    visit(Key{optionRect(portrait,i+4,count),KeyAction::Character,kExtraSymbols[i]});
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

inline void passwordContent(Canvas& c,const WifiAccessPoint& network,size_t length,bool symbols,bool shifted,
                            const char* notice,bool keyboardReady,bool portrait) {
  header(c,"Wi-Fi ・ 接続設定");
  const int width=c.width()-96,y=portrait?288:267;
  pixovue::home::label(c,48,185,width,network.ssid,37,style::ink);
  c.text(48,229,23,"パスワード",style::muted);
  maskedPassword(c,48,y,length);
  c.text(c.width()-48,y,20,std::to_string(length)+" 文字",style::faint,true);
  pixovue::home::label(c,48,portrait?326:310,width,notice&&*notice?notice:keyboardReady?
      "ASCII文字で入力 ・ USBキーボード接続中":"ASCII文字を8文字以上入力してください",20,style::muted);
  c.rect(48,337,width,1,style::rule);
  const auto firstOption=optionRect(portrait,0,symbols?8:4);
  c.rect(48,firstOption.y-4,width,1,style::rule);
  eachKey(portrait,symbols,[&](Key button){
    const auto box=button.box;
    if(button.action==KeyAction::Character){
      const bool face=box.y<firstOption.y;
      if(face)c.rect(box.x,box.y,box.w,box.h,style::selected);
      char ch=button.character;
      if(shifted&&ch>='a'&&ch<='z')ch=char(ch-'a'+'A');
      const char caption[]={ch,0};
      style::control(c,box,caption,face?style::ink:style::accent,!face);
      return;
    }
    const char* label=button.action==KeyAction::Shift?"Shift":button.action==KeyAction::Layer?
        (symbols?"英字":"記号"):button.action==KeyAction::Space?"空白":"削除";
    style::control(c,box,label,style::accent,box.x!=48);
    if(button.action==KeyAction::Shift&&shifted)c.rect(box.x+box.w/2-24,box.y+box.h-9,48,2,style::accent);
  });
  const auto footer=passwordFooter(portrait,0);
  c.rect(48,footer.y-5,width,1,style::rule);
  style::control(c,footer,"保存済みで接続",network.saved?style::accent:style::faint);
  style::control(c,passwordFooter(portrait,1),"接続",length>=8?style::accent:style::faint,true);
  style::control(c,passwordFooter(portrait,2),"戻る",style::accent,true);
  pixovue::home::label(c,48,portrait?1232:783,width,"Wi-Fi ・ パスワードは非表示",18,style::faint);
}

inline void password(Canvas& c,const WifiAccessPoint& network,size_t length,bool symbols,bool shifted,
                     const char* notice,bool keyboardReady=false) {
  passwordContent(c,network,length,symbols,shifted,notice,keyboardReady,true);
}

inline void connecting(Canvas& c,const WifiAccessPoint& network,const char* notice) {
  const auto message=notice&&*notice?std::string(notice):
      std::string(network.ssid)+" に接続しています。結果を確認するまで待機してください。";
  style::emptyState(c,"通信","Wi-Fi ・ 接続設定","接続中",message);
  const bool portrait=c.height()>c.width();
  const int width=c.width()-96,y=portrait?1120:698;
  c.rect(48,y-5,width,1,style::rule);
  style::control(c,Rect{48,y,width,66},"戻る",style::faint);
  pixovue::home::label(c,48,portrait?1232:783,width,"接続処理中は操作できません",18,style::faint);
}
}  // namespace portrait_wifi
}  // namespace miruba
