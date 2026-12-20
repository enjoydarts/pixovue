#pragma once
#include <stdint.h>
#include "Selection.hpp"
namespace tab5 {
struct Rect {
  int16_t x,y,w,h;
  constexpr bool has(int px,int py) const {
    return x<=px && px<x+w && y<=py && py<y+h;
  }
};
constexpr Rect fx{888,0,368,80}, pin{540,108,172,64}, automatic{24,640,144,64},
               period5{176,640,104,64},period20{288,640,104,64},period60{400,640,104,64},
               refresh{512,640,144,64}, pages{664,640,176,64}, favorites{848,640,176,64},
               diagnostic{1032,640,224,64};
// Layout values are expressed in the board's logical landscape coordinates.
// Tab5 remains the default profile for callers that use the legacy constants.
struct ScreenLayout {
  int16_t width;
  int16_t height;
  constexpr Rect footer(Rect tab5Rect) const {
    return {tab5Rect.x, static_cast<int16_t>(height - 16 - tab5Rect.h), tab5Rect.w, tab5Rect.h};
  }
  constexpr Rect bottomAligned(Rect base) const {
    return {base.x, static_cast<int16_t>(base.y + height - 720), base.w, base.h};
  }
  constexpr int favoriteRows(bool results) const {
    return (384 + height - 720) / (results ? 48 : 64);
  }
  constexpr Rect favoriteRow(int index, bool results) const {
    const int pitch = results ? 48 : 64;
    return {40, static_cast<int16_t>(150 + index * pitch), 1186, static_cast<int16_t>(pitch - 4)};
  }
  constexpr Rect weatherOverviewCard(bool upcoming) const {
    return {static_cast<int16_t>(upcoming ? 626 : 40), 108,
            static_cast<int16_t>(upcoming ? 612 : 568), static_cast<int16_t>(height - 244)};
  }
  constexpr int trafficRoadRows() const { return (height - 144 - 188 + 10) / 94; }
  constexpr int trafficIncidentRows() const { return (348 + height - 720) / 116; }
  constexpr Rect marketButton(int index) const {
    const Rect base[] = {automatic, period5, period20, period60, refresh, pages, favorites, diagnostic};
    if (index < 0 || index >= 8) return {0, 0, 0, 0};
    return footer(base[index]);
  }
};
struct TouchPoint { int x, y; };
constexpr TouchPoint landscapeFromPortrait(int x, int y, int portraitWidth, int portraitHeight) {
  if (x < 0 || x >= portraitWidth || y < 0 || y >= portraitHeight) return {-1, -1};
  return {portraitHeight - 1 - y, x};
}
constexpr ScreenLayout tab5Screen{1280, 720};
constexpr ScreenLayout d1001Screen{1280, 800};
constexpr Rect row(int index){return {752,static_cast<int16_t>(96+104*index),504,96};}
constexpr Rect row(int index, ScreenLayout screen) {
  const int pitch = 104 + (screen.height - 720) / 5;
  return {752, static_cast<int16_t>(96 + pitch * index), 504, static_cast<int16_t>(pitch - 8)};
}
enum class Hit : uint8_t {None,FX,Pin,Auto,D5,D20,D60,Refresh,Page,Favorites,Diagnostic,Row};
struct Target { Hit hit; int index=-1; };
constexpr Target hit(int x,int y, ScreenLayout screen) {
  if (x < 0 || y < 0 || x >= screen.width || y >= screen.height) return {Hit::None};
  if(fx.has(x,y))return {Hit::FX};
  if(pin.has(x,y))return {Hit::Pin};
  constexpr Hit targets[] = {Hit::Auto, Hit::D5, Hit::D20, Hit::D60,
                            Hit::Refresh, Hit::Page, Hit::Favorites, Hit::Diagnostic};
  for (int i = 0; i < 8; ++i)
    if (screen.marketButton(i).has(x,y)) return {targets[i]};
  for(int k=0;k<5;++k)if(row(k, screen).has(x,y))return {Hit::Row,k};
  return {Hit::None};
}
constexpr Target hit(int x,int y) { return hit(x,y,tab5Screen); }
struct Rows {
  Symbol values[9]{};
  uint8_t count=0;
  int pageCount()const{return (count+4)/5;}
  bool at(int page,int line,Symbol& out) const {
    if(page<0 || page>=pageCount() || line<0 || line>=5 || page*5+line>=count)return false;
    out=values[page*5+line];return true;
  }
};
inline Rows visibleRows(Symbol main,bool extra){
  Rows result;
  // FX always has its own header. Quote IDs follow config/symbols.json.
  for(int i=0;i<(extra?10:7);++i){
    Symbol sym=static_cast<Symbol>(i);
    if(sym!=Symbol::USDJPY && sym!=main)result.values[result.count++]=sym;
  }
  return result;
}
}
