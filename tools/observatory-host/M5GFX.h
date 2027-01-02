#pragma once
// Host-only adapter for the pre-Observatory M5GFX Wi-Fi renderer. Use the
// same logical coordinates, with the preview font and square corner fills.
#include "render.hpp"

namespace fonts {
inline constexpr int lgfxJapanGothic_16=16,lgfxJapanGothic_20=20,lgfxJapanGothic_24=24,lgfxJapanGothic_32=32;
}
namespace lgfx {
enum class textdatum_t {top_left,top_right,middle_center};
struct LGFXBase {
  pixovue::Canvas& c;
  int size=20;
  textdatum_t datum=textdatum_t::top_left;
  pixovue::Color ink{};
  static pixovue::Color color(uint16_t v){
    return {uint8_t((v>>11)*255/31),uint8_t((v>>5&63)*255/63),uint8_t((v&31)*255/31)};
  }
  void setTextDatum(textdatum_t d){datum=d;}
  void setTextColor(uint16_t fg,uint16_t=0){ink=color(fg);}
  void setFont(const int* s){size=*s;}
  void drawString(const char* text,int x,int y){
    const bool center=datum==textdatum_t::middle_center;
    c.text(x,y+(center?size/3:size),size,text,ink,datum==textdatum_t::top_right,center);
  }
  void drawLine(int x,int y,int a,int b,uint16_t v){c.line({x,y},{a,b},color(v),1);}
  void drawFastHLine(int x,int y,int w,uint16_t v){c.rect(x,y,w,1,color(v));}
  void drawRect(int x,int y,int w,int h,uint16_t v){
    drawLine(x,y,x+w,y,v);drawLine(x,y+h,x+w,y+h,v);
    drawLine(x,y,x,y+h,v);drawLine(x+w,y,x+w,y+h,v);
  }
  void drawCircle(int x,int y,int r,uint16_t v){c.circle({x,y},r,color(v));}
  void fillCircle(int x,int y,int r,uint16_t v){drawCircle(x,y,r,v);}
  void fillRect(int x,int y,int w,int h,uint16_t v){c.rect(x,y,w,h,color(v));}
  void fillRoundRect(int x,int y,int w,int h,int,uint16_t v){fillRect(x,y,w,h,v);}
};
} // namespace lgfx
