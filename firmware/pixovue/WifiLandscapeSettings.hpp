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
inline constexpr Rect kPrevious{216,720,104,64},kNext{328,720,104,64},kSaved{752,720,232,64};
inline constexpr Rect kPassword{32,132,1216,68};
inline constexpr unsigned kVisibleNetworks=7;
constexpr Rect listRow(unsigned row){return {32,154+int(row)*76,1216,68};}
constexpr Rect key(unsigned row,unsigned column,unsigned columns=10,unsigned span=1) {
  constexpr int width=114,gap=8;
  const int left=(1280-(int(columns)*width+int(columns-1)*gap))/2;
  return {left+int(column)*(width+gap),246+int(row)*82,int(span)*width+int(span-1)*gap,58};
}
inline void button(Canvas& c,Rect box,std::string_view label,bool enabled=true) {
  c.rect(box.x,box.y,box.w,box.h,enabled?surface:rgb(0x111a1a));
  c.rect(box.x,box.y+box.h-1,box.w,1,rule);
  const auto fit=fitText(label,box.w-16,21,15,0);
  c.text(box.x+box.w/2,box.y+box.h/2+7,fit.size,fit.value,enabled?ink:faint,false,true);
}
inline void header(Canvas& c,std::string_view title,std::string_view subtitle={}) {
  pixovue::settings_style::sectionHeader(c,title,subtitle);
}
inline void list(Canvas& c,const WifiAccessPoint* networks,unsigned count,unsigned first,
                 unsigned highlighted,bool scanning,const char* notice,bool keyboardReady=false) {
  portrait_wifi::listContent(c,networks,count,first,highlighted,scanning,notice,keyboardReady,kVisibleNetworks,listRow,
                             kRescan,kPrevious,kNext,kBack);
}
inline void password(Canvas& c,const WifiAccessPoint& ap,size_t length,bool symbols,bool shifted,
                     const char* notice,bool saved,bool keyboardReady=false) {
  header(c,"通信","Wi-Fi ・ 接続設定");
  c.rect(kPassword.x,kPassword.y,kPassword.w,kPassword.h,surface);
  c.rect(kPassword.x,kPassword.y+kPassword.h-1,kPassword.w,1,rule);
  pixovue::home::label(c,48,163,470,ap.ssid,32,ink);
  c.text(48,194,21,"パスワード",muted);
  portrait_wifi::maskedPassword(c,320,198,length);
  c.text(kPassword.x+kPassword.w-20,kPassword.y+45,18,std::to_string(length)+" 文字",accent,true);
  c.text(32,226,19,notice?notice:keyboardReady?"Enter 接続　・　Esc 戻る":"ASCII 文字を8文字以上入力してください",muted);
  const auto drawKey=[&](Rect r,std::string_view label,bool enabled=true) {
    c.rect(r.x,r.y,r.w,r.h,enabled?selected:rgb(0x111a1a));c.rect(r.x,r.y+r.h-1,r.w,1,rule);
    const auto fitted=fitText(label,r.w-12,22,16,0);
    c.text(r.x+r.w/2,r.y+r.h/2+7,fitted.size,fitted.value,enabled?ink:faint,false,true);
  };
  constexpr char top[]="qwertyuiop",home[]="asdfghjkl",bottom[]="zxcvbnm";
  constexpr char symbolsMap[3][10]={{'!','@','#','$','%','^','&','*','(',')'},
      {'-','_','=','+','[',']','{','}',';',':'},{'\'','"',',','.','<','>','/','?','\\','|'}};
  if(symbols) {
    for(unsigned row=0;row<3;++row)for(unsigned col=0;col<10;++col)
      drawKey(key(row,col),std::string(1,symbolsMap[row][col]));
    drawKey(key(3,0),std::string(1,char(96)));drawKey(key(3,1),"~");drawKey(key(3,2,10,6),"空白");
  } else {
    for(unsigned col=0;col<10;++col) {
      drawKey(key(0,col),std::string(1,"1234567890"[col]));
      const char value=shifted?char(top[col]-'a'+'A'):top[col];drawKey(key(1,col),std::string(1,value));
    }
    for(unsigned col=0;col<9;++col) {
      const char value=shifted?char(home[col]-'a'+'A'):home[col];drawKey(key(2,col,9),std::string(1,value));
    }
    drawKey(key(3,0),shifted?"大文字":"Shift");
    for(unsigned col=0;col<7;++col) {
      const char value=shifted?char(bottom[col]-'a'+'A'):bottom[col];drawKey(key(3,col+1),std::string(1,value));
    }
  }
    drawKey(key(3,8,10,2),"削除");
  if(symbols) {
    drawKey(key(4,0,10,2),"英字");
    drawKey(key(4,8,10,2),"接続",length>=8);
  } else {
    drawKey(key(4,0,10,2),"記号");
    drawKey(key(4,2,10,6),"空白");
    drawKey(key(4,8,10,2),"接続",length>=8);
  }
  if(saved)button(c,kSaved,"保存済みで接続");
  button(c,kBack,"戻る");
}
inline void connecting(Canvas& c,const WifiAccessPoint& ap,const char* notice) {
  portrait_wifi::connecting(c,ap,notice);
}
} // namespace miruba::landscape_wifi
