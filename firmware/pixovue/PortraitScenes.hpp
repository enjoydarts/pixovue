#pragma once

#include "ClassicHome.hpp"
#include "DailyRender.hpp"
#include "HomeServicesRender.hpp"
#include "InfraRender.hpp"
#include "InternetHealthRender.hpp"

namespace pixovue::portrait {
using controls::Palette;
using controls::Rect;
using home::caution;
using home::info;
using home::ink;
using home::muted;
using home::normal;
using home::Tone;

inline constexpr int edge=36, right=764, width=right-edge;
// Leave the attribution strip clear. The metric band and its hit boxes move together.
inline constexpr Rect primaryTap{edge,165,width,662};
inline constexpr Rect homeTiles{edge,877,width,238};
inline constexpr int pairedMetricsTop=839;
// Leave room for two lines of attribution above the single-line alert strip.
inline constexpr int footerRule=1156, footerFirst=1184, footerLeading=26;
inline constexpr Rect detailsTabs{edge,1076,width,62};
inline constexpr Rect pageBack{edge,994,168,60}, pageNext{right-168,994,168,60};
inline constexpr Rect railPrimary{48,150,704,500};
inline constexpr Rect railNext(int i){return {48,677+160*i,704,160};}
inline constexpr Rect costPrimary{48,150,704,810};
inline constexpr Rect costMetric(int i){return {48+240*i,995,224,165};}
inline constexpr Rect spacePrimary{48,150,704,286};
inline constexpr Rect spaceChart{48,680,704,368};
inline constexpr std::array<Rect,4> spaceMetrics{{{48,448,352,96},{400,448,352,96},{48,560,352,96},{400,560,352,96}}};
inline constexpr std::array<Rect,3> spaceFamilies{{{48,1048,238,46},{286,1048,238,46},{524,1048,228,46}}};
inline constexpr std::array<Rect,3> spaceNavigation{{{48,1096,235,56},{283,1096,235,56},{518,1096,234,56}}};

inline void label(Canvas& c,int x,int baseline,int w,std::string_view value,
                  int preferred=28,Color color=muted,bool alignRight=false) {
  const auto fitted=uitext::fitText(value,w,preferred,std::min(preferred,std::max(18,preferred-6)),0);
  c.text(x,baseline,fitted.size,fitted.value,color,alignRight);
}
inline void centered(Canvas& c,int baseline,std::string_view text,int size=28,Color color=muted) {
  const auto fit=uitext::fitText(text,width,size,std::min(size,22),0);
  c.text(edge+width/2,baseline,fit.size,fit.value,color,false,true);
}
inline void line(Canvas& c,int baseline) {
  c.rect(48,baseline,704,1,home::darkTheme.rule);
}
inline void panel(Canvas& c,Rect r,Color color=home::darkTheme.soft) {
  home::surface(c,r.x,r.y,r.w,r.h,color,12);
}
inline int measure(std::string_view value,int size);
inline void title(Canvas& c,std::string_view name,std::string_view context={},bool detail=false,
                  Color contextColor=muted) {
  const int left=detail?188:48;
  observatory::label(c,left,context.empty()?85:70,752-left,name,33,ink);
  if(!context.empty())observatory::label(c,48,110,704,context,22,contextColor);
  line(c,123);
}
inline void footer(Canvas& c,std::string_view source) {
  if(source.empty())return;
  line(c,footerRule);
  const auto lines=uitext::wrapPixels(source,width,20,2);
  for(size_t i=0;i<lines.size();++i)c.text(edge,footerFirst+int(i)*footerLeading,20,lines[i],muted);
}
inline int measure(std::string_view value,int size) {
  const int source=size>=100?aa::SmoothFont::kClockSize:aa::SmoothFont::kUiSize;
  auto metric=aa::SmoothFont::measureScaled(value,size,source);
  if(!metric.complete&&source!=aa::SmoothFont::kUiSize)
    metric=aa::SmoothFont::measureScaled(value,size,aa::SmoothFont::kUiSize);
  return metric.complete?metric.advance:uitext::conservativeTextAdvance(value,size);
}
// The six feature homes share the same reading width, regardless of the
// presence of the alert strip. The device status overlay ends at y=44.
inline constexpr int featureLeft=48,featureWidth=704,featureRight=752;
inline void featureHeader(Canvas& c,std::string_view name,std::string_view context={}) {
  title(c,name,context);
}
inline void featureFooter(Canvas& c,std::string_view source) {
  if(source.empty())return;
  const bool single=measure(source,20)<=featureWidth;
  c.alphaRect(featureLeft,single?1174:1169,featureWidth,2,muted,56);
  if(single){
    c.text(featureLeft,1208,20,source,muted);
    return;
  }
  int px=20;
  while(px>16&&measure(source,px)>2*featureWidth-px)--px;
  const auto text=uitext::wrapPixels(source,featureWidth,px,2);
  for(size_t i=0;i<text.size();++i)c.text(featureLeft,1190+int(i)*23,px,text[i],muted);
}

// Measure the number and unit independently. Leave the unit at its natural
// baseline, including when the digits use the larger clock typeface.
inline void featureValue(Canvas& c,int x,int y,int w,std::string_view text,std::string_view unit,
                         int px,int unitPx,Color tone,Color unitTone,bool centered=false) {
  if(text=="--"||text.empty())unit={};
  const int suffix=unit.empty()?0:16+measure(unit,unitPx);
  while(px>24&&measure(text,px)+suffix>w)--px;
  const int digits=measure(text,px);
  const int left=centered?x+(w-digits-suffix)/2:x;
  c.text(left,y,px,text,tone);
  if(!unit.empty())c.text(left+digits+16,y+unitPx/9,unitPx,unit,unitTone);
}
inline void value(Canvas& c,int x,int baseline,int w,std::string_view amount,std::string_view unit={},
                  int preferred=118,Color color=ink,bool center=false) {
  if(amount.empty())amount="--";
  if(amount=="--")unit={};
  const int unitSize=preferred>=96?34:26;
  const int suffix=unit.empty()?0:14+measure(unit,unitSize);
  int size=preferred;
  while(size>20&&measure(amount,size)+suffix>w)--size;
  const int advance=measure(amount,size);
  // A full-width reading includes the unit in its optical group.
  const int left=(center||(x==edge&&w==width))?x+(w-advance-suffix)/2:x;
  label(c,left,baseline,w-suffix,amount,size,color);
  if(!unit.empty())label(c,left+advance+14,baseline+unitSize/9,suffix-14,unit,unitSize,muted);
}
// The same label, value and qualifier hierarchy as home::column. No
// background fill is needed between the reading and its qualifier.
inline void column(Canvas& c,Rect area,std::string_view title,std::string_view amount,
                   std::string_view context={},Color color=ink) {
  const bool tight=area.h<140;
  const int mid=area.x+area.w/2;
  const int w=area.w-4;
  if(area.x==featureLeft)c.alphaRect(featureLeft,area.y-5,featureWidth,2,muted,48);
  else if(area.x==edge)c.alphaRect(edge,area.y-5,width,2,muted,48);
  else c.alphaRect(area.x-7,area.y+18,2,area.h-31,muted,42);
  const auto draw=[&](int y,std::string_view text,int preferred,int minimum,Color tone){
    const auto fit=uitext::fitText(text,w,preferred,minimum,0);
    c.text(mid,area.y+y,fit.size,fit.value,tone,false,true);
  };
  const bool note=!context.empty();
  const bool roomy=area.h>=220;
  // Content is centred within its column even when one column has no note.
  draw(tight?32:area.h*(note?23:30)/100+5,title,tight?22:roomy?29:27,18,muted);
  draw(area.h*(note?58:73)/100,amount,tight?32:note?(roomy?44:39):(roomy?52:46),tight?19:22,color);
  if(note)draw(area.h-(tight?12:roomy?25:18),context,tight?19:roomy?23:22,17,muted);
}
inline Rect tile(int index,int columns,int y=homeTiles.y,int height=120) {
  constexpr int gap=14;
  const int start=index*(width+gap)/columns;
  const int end=(index+1)*(width+gap)/columns-gap;
  return {edge+start,y,end-start,height};
}
inline Rect detailTile(int index,int count) {
  if(count<=3)return tile(index,count,homeTiles.y,homeTiles.h);
  return tile(index%2,2,pairedMetricsTop+index/2*150,137);
}
inline constexpr bool hasCompactMetrics(SceneId scene){
  return scene==SceneId::AirQuality||scene==SceneId::Earth||
         scene==SceneId::OutdoorConditions||scene==SceneId::CostOfLiving;
}
inline Rect detailTile(SceneId scene,int index,int count) {
  if(scene==SceneId::Earth){
    const auto action=observatory::detailAction(true,index);
    return {action.x,action.y,action.w,action.h};
  }
  if(home::metricGrid(scene)){
    const auto r=home::metricTile(true,index);
    return {r.x,r.y,r.w,r.h};
  }
  if(scene==SceneId::AirQuality){
    const auto cell=home::airTile(true,index%2);
    return {cell.x,cell.y+index/2*100,cell.w,cell.h};
  }
  return hasCompactMetrics(scene)
      ?tile(index,count,988,160):detailTile(index,count);
}
inline Rect homePrimary(SceneId scene){
  if(scene==SceneId::Earth)return {48,165,704,890};
  if(home::metricGrid(scene)||scene==SceneId::AirQuality)return {48,150,704,288};
  return hasCompactMetrics(scene)
      ?Rect{edge,165,width,804}:primaryTap;
}
inline int homeRegionAt(SceneId scene,int x,int y) {
  if(!home::hasDetail(scene)||scene==SceneId::SpaceWeather||home::usesServiceLayout(scene))return -1;
  if(home::metricGrid(scene))return home::metricAt(scene,true,x,y);
  if(scene==SceneId::Transit){
    if(railPrimary.contains(x,y))return 0;
    for(int i=0;i<3;++i)if(railNext(i).contains(x,y))return i+1;
    return -1;
  }
  if(scene==SceneId::Traffic&&home::trafficAction(true).contains(x,y))return 0;
  if(scene==SceneId::AirQuality){
    for(int i=0;i<2;++i)if(detailTile(scene,i,3).contains(x,y))return i+1;
    return Rect{48,150,704,288}.contains(x,y)||Rect{48,670,704,395}.contains(x,y)?0:-1;
  }
  if(homePrimary(scene).contains(x,y))return 0;
  const auto count=home::detailColumns(scene);
  for(int i=0;i<count;++i){
    if(scene==SceneId::AirQuality&&i==2)continue;
    if(detailTile(scene,i,count).contains(x,y))return i+1;
  }
  return -1;
}
inline void tabButton(Canvas& c,const Palette& p,Rect box,const char* label,bool active) {
  controls::button(c,p,box,label,active);
  if(active)home::portraitSelection(c,box,rgb(0x10252b));
}
template<size_t N>
inline void tabs(Canvas& c,const Palette& p,Rect row,const char* const (&labels)[N],int active) {
  for(size_t i=0;i<N;++i)
    tabButton(c,p,controls::rowButton(row,int(i),int(N),10),labels[i],int(i)==active);
}
inline void paging(Canvas& c,const Palette& p,int current,int count,Rect back=pageBack,Rect next=pageNext) {
  if(count<=1)return;
  controls::button(c,p,back,"前へ",false);
  controls::button(c,p,next,"次へ",false);
  c.text(400,back.y+40,24,std::to_string(current+1)+" / "+std::to_string(count),muted,false,true);
}
inline bool pageTouch(int& page,int x,int y,int count,Rect back=pageBack,Rect next=pageNext) {
  if(count<=1)return false;
  if(back.contains(x,y))page=(page+count-1)%count;
  else if(next.contains(x,y))page=(page+1)%count;
  else return false;
  return true;
}
inline std::string locationContext(std::string_view name,const home::LocationFreshness& location) {
  auto text=home::locationTitle(name,location);
  if(!location.status.empty()){
    if(!text.empty())text+="　・　";
    text+=location.status;
  }
  return text;
}
inline bool nightSky(const Data& d) {
  return d.daylightKnown?!d.daylight:d.minuteOfDay<360||d.minuteOfDay>=1200;
}
inline void drawClockTime(Canvas& c,const Data& d,bool night=false) {
  if(!night){observatory::clockTime(c,d,true);return;}
  drawNightTime(c,d,true);
}
inline void weather(Canvas& c,const Data& d,bool banner=false) {
  observatory::weather(c,d,true,banner);
}
enum class Startup { Initial, Connecting, WaitingForTime, Offline };
inline void startup(Canvas& c,Startup stage,bool portrait=true){
  const auto p=observatory::palette(true);
  const bool initial=stage==Startup::Initial,offline=stage==Startup::Offline;
  observatory::header(c,p,portrait,initial?"初期設定":offline?"起動":"Pixovue",
      initial?"Wi-Fi 未設定":offline?"オフライン":"起動中");
  observatory::emptyState(c,p,portrait,stage==Startup::Initial?"初期設定":stage==Startup::Connecting?
      "接続しています":stage==Startup::Offline?"オフライン":"時刻同期中",
      stage==Startup::Initial?"Wi-Fi に接続して開始します。":
      stage==Startup::Connecting?"保存済みのネットワークへ接続中。":
      stage==Startup::Offline?"接続を確認してください。取得済みデータがある場合だけ鮮度とともに表示します。":
      "時刻の同期を待っています。");
  // This frame is shown before input is initialized. First boot opens the
  // Wi-Fi picker automatically, while an offline boot keeps the saved network.
  if(initial||offline) {
    const int w=portrait?704:1184,y=portrait?1129:649;
    c.rect(48,y,w,1,p.rule);
    observatory::label(c,48,y+40,w,initial?"Wi-Fi 設定を開きます":"画面を長押しして設定から Wi-Fi を確認",23,p.accent,true);
  }
}
inline bool classic(Canvas& c,SceneId scene,const Data& d,bool detail=false,bool notification=false) {
  return observatory::classicScene(c,scene,d,true,notification,detail);
}

} // namespace pixovue::portrait

#include "PortraitObservations.hpp"
#include "PortraitDaily.hpp"
#include "PortraitServices.hpp"
#include "PortraitInfra.hpp"
