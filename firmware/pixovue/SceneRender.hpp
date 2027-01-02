#pragma once

#include "SceneData.hpp"
#include "SpaceAlertData.hpp"
#include "SpaceAlertRender.hpp"
#include "SpaceWeatherHomeRender.hpp"
#include "InfraWorldData.hpp"
#include "DisasterMap.hpp"
#include "SolarTerminator.hpp"
#include "EqualEarthProjection.hpp"
#include "SmoothFont.hpp"
#include "UiControls.hpp"
#include "HomeRender.hpp"
#include "HomePrimary.hpp"
#include "HomeFreshness.hpp"
#include "HomeSeries.hpp"
#include "render.hpp"
#include "ObservatoryStyle.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <optional>

namespace pixovue::scenerender {
struct EarthUi { int view = 0, category = 0, selected = -1, page = 0; bool fullSatellite=false; };
inline constexpr controls::Rect satelliteFrame(bool portrait,bool full) {
  if(portrait)return full?controls::Rect{48,157,704,704}:controls::Rect{48,157,704,840};
  return full?controls::Rect{380,157,520,520}:controls::Rect{48,157,1184,520};
}
struct AirUi { int metric = 0; };
enum class SpaceObservation { Overview, Solar, Geomagnetic, Radiation };
struct SpaceUi { int view = 0; SpaceObservation observation = SpaceObservation::Overview; };

using controls::Palette;
using controls::palette;
using controls::Rect;
using controls::tabs;
using controls::rowButton;
using controls::rowButtonAt;
using controls::heading;
using controls::FittedText;
using controls::utf8ScalarLength;
using controls::conservativeTextAdvance;
using controls::fitText;
using controls::button;
using controls::tabAt;
inline constexpr Rect earthMap{48, 152, 760, 380};
inline std::string timeText(int64_t epoch, bool utc = false) {
  if (epoch <= 0) return "未確認";
  const time_t at = static_cast<time_t>(epoch + (utc ? 0 : 9*3600));
  struct tm tm{};
  if (!gmtime_r(&at, &tm)) return "未確認";
  char value[32]{};
  strftime(value, sizeof value, "%m/%d %H:%M", &tm);
  return std::string(value) + (utc ? " UTC" : " JST");
}
inline std::string number(double value, int decimals = 0) {
  if (!std::isfinite(value)) return "--";
  char result[32]{};
  snprintf(result, sizeof result, "%.*f", decimals, value);
  return result;
}
inline Point project(Rect map, double latitude, double longitude) {
  const equalearth::Viewport view(map.w,map.h);
  const auto row=equalearth::atLatitude(latitude);
  return {map.x+int(std::lround(view.x(row,longitude))),map.y+int(std::lround(view.y(row)))};
}
inline void world(Canvas& c, const Palette& p, Rect map, bool dark, bool ambient=false) {
  const uint64_t key = 0x4551454152544800ULL ^ uint64_t(dark) ^ (uint64_t(ambient)<<1)
    ^ (uint64_t(p.land.r)<<8) ^ (uint64_t(p.sea.b)<<16);
  if (c.restoreCachedRegion(key,map.x,map.y,map.w,map.h)) return;
  if(!ambient)c.rect(map.x,map.y,map.w,map.h,p.background);
  const disaster_map::Rect clip{map.x,map.y,map.w,map.h};
  const equalearth::Viewport view(map.w,map.h);
  std::vector<disaster_map::ScreenPoint> points;
  // The input vertices are quantized geographic coordinates, so all vertices
  // on the same latitude row can reuse the projection's northing and x scale.
  struct LandRow {float north,longitudeScale;};
  static const auto rows=[] {
    std::array<LandRow,601> values{};
    for(size_t i=0;i<values.size();++i){const auto row=equalearth::atLatitude(90.0-double(i)*0.3);values[i]={float(row.north),float(row.longitudeScale)};}
    return values;
  }();
  for(int lat=-90;lat<=90;lat+=5){const auto row=equalearth::atLatitude(lat);points.push_back({view.x(row,-180),view.y(row)});}
  for(int lat=90;lat>=-90;lat-=5){const auto row=equalearth::atLatitude(lat);points.push_back({view.x(row,180),view.y(row)});}
  points.push_back(points.front());
  disaster_map::fillPolygon(c,clip,points,p.sea);
  for(int pass=0;pass<2;++pass) for(const auto& path:infra_world::paths) {
    c.renderCheckpoint();
    if(int(path.hole)!=pass) continue;
    points.clear();
    points.reserve(path.count);
    for(size_t i=0;i<path.count;++i) {
      const auto v=infra_world::vertices[path.offset+i];
      const auto& landRow=rows[std::clamp<int>(v.y,0,600)];
      const equalearth::Row row{0,landRow.north,landRow.longitudeScale};
      points.push_back({view.x(row,double(v.x)*0.36-180),view.y(row)});
    }
    disaster_map::fillPolygon(c,clip,points,path.hole?p.sea:p.land);
  }
  for(int lon=-120;lon<=120;lon+=60) {
    Point previous=project(map,-90,lon);
    for(int lat=-85;lat<=90;lat+=5){const Point at=project(map,lat,lon);c.line(previous,at,p.grid,1);previous=at;}
  }
  for(int lat=-60;lat<=60;lat+=30) {
    c.line(project(map,lat,-180),project(map,lat,180),p.grid,1);
  }
  c.captureCachedRegion(key,map.x,map.y,map.w,map.h);
}
inline void solarOverlay(Canvas& c,Rect solarMap,int64_t now) {
  const auto sun=solar::subsolar(now);
  if(!sun.valid)return;
  // Invert each projected screen row, then compute the longitude interval
  // where the solar centre is above the geometric horizon.
  const equalearth::Viewport view(solarMap.w,solarMap.h);
  const double declination=sun.latitude*solar::radians;
  for(int y=0;y<solarMap.h;++y){
    if(y%8==0)c.renderCheckpoint();
    equalearth::Row row;
    if(!view.rowAt(y,row))continue;
    const double latitude=row.latitude*solar::radians;
    const double offset=std::sin(latitude)*std::sin(declination);
    const double amplitude=std::cos(latitude)*std::cos(declination);
    const auto shade=[&](double west,double east){
      if(east<=west)return;
      const int left=std::max(0,int(std::ceil(view.x(row,west))));
      const int right=std::min(solarMap.w-1,int(std::floor(view.x(row,east))));
      if(right>=left)c.alphaRect(solarMap.x+left,solarMap.y+y,right-left+1,1,rgb(0x071221),150);
    };
    if(offset-amplitude>=0)continue;
    if(offset+amplitude<=0){shade(-180,180);continue;}
    const double daylight=std::acos(std::clamp(-offset/amplitude,-1.0,1.0))/solar::radians;
    double west=-180;
    for(int wrap=-1;wrap<=1;++wrap){
      const double start=std::max(-180.0,sun.longitude-daylight+360*wrap);
      const double end=std::min(180.0,sun.longitude+daylight+360*wrap);
      if(end<=start)continue;
      shade(west,start);west=std::max(west,end);
    }
    shade(west,180);
    for(int sign:{-1,1}){
      const double lon=std::remainder(sun.longitude+sign*daylight,360.0);
      const int x=std::clamp(int(std::lround(view.x(row,lon))),0,solarMap.w-2);
      c.rect(solarMap.x+x,solarMap.y+y,2,1,home::caution);
    }
  }
  const Point at=project(solarMap,sun.latitude,sun.longitude);
  c.circle(at,11,rgb(0xffe7a0));
  c.circle(at,5,rgb(0xef9648));
}

inline constexpr const char* earthCategories[]={"全件","山火事","暴風雨","火山","洪水","その他"};
inline int eventCategory(std::string_view category) {
  if(category=="wildfires") return 1;
  if(category=="severeStorms") return 2;
  if(category=="volcanoes") return 3;
  if(category=="floods") return 4;
  return 5;
}
inline Color eventColor(int category) {
  constexpr uint32_t colors[]={0x7c9ba6,0xe38a4e,0x568fc8,0xd5a3dc,0x51b5bb,0xb5b66e};
  return rgb(colors[std::clamp(category,0,5)]);
}
inline void eventMarker(Canvas& c,Point at,int category,bool selected,const Palette& p) {
  const auto color=eventColor(category);
  if(selected) c.circle(at,13,p.ink);
  switch(category) {
    case 1: c.circle(at,8,color); break;
    case 2: c.rect(at.x-7,at.y-7,14,14,color); break;
    case 3: c.line({at.x-8,at.y+6},{at.x,at.y-8},color,4);
            c.line({at.x,at.y-8},{at.x+8,at.y+6},color,4);
            c.line({at.x-8,at.y+6},{at.x+8,at.y+6},color,4); break;
    case 4: c.line({at.x-8,at.y},{at.x+8,at.y},color,4);
            c.line({at.x,at.y-8},{at.x,at.y+8},color,4); break;
    default: c.circle(at,8,color); c.circle(at,4,p.sea); break;
  }
}
inline bool earthMatch(const scenedata::EarthEvent& event,int category) {
  return category==0 || eventCategory(event.category)==category;
}
inline bool earthDataVisible(const scenedata::Earth& s,int64_t now) {
  return s.meta.available && s.meta.fetchedAt>0 && now>=s.meta.fetchedAt && now-s.meta.fetchedAt<=86400;
}
inline constexpr int eventRows=3;
inline constexpr Rect categoryRow{48,558,760,54};
inline constexpr Rect eventList{840,398,392,237};
inline constexpr auto previousEvents=observatory::detailAction(false,0),nextEvents=observatory::detailAction(false,2);
inline std::string coordinate(float value,bool latitude){
  return number(std::abs(value),1)+(latitude?(value<0?"°S":"°N"):(value<0?"°W":"°E"));
}
inline std::string locationText(const scenedata::EarthEvent& item) {
  return item.latitudeValid&&item.longitudeValid?
    coordinate(item.latitude,true)+" / "+coordinate(item.longitude,false):"位置未取得";
}
inline void eventSummary(Canvas& c,const observatory::Palette& p,const scenedata::EarthEvent& item,bool portrait) {
  const int x=portrait?48:840,y=portrait?588:166,w=portrait?704:392;
  const auto category=earthCategories[eventCategory(item.category)];
  c.rect(x,y,w,1,p.rule);
  observatory::label(c,x,y+34,w-119,item.title,26,p.ink);
  observatory::label(c,x+w-115,y+34,115,category,24,p.ink,false,true);
  observatory::label(c,x,y+63,w,"観測 "+timeText(item.observedAt),19,p.muted);
  c.rect(x,y+79,w,1,p.rule);
  observatory::label(c,x,y+111,80,"位置",22,p.muted);
  observatory::label(c,x+82,y+111,w-82,locationText(item),23,item.latitudeValid&&item.longitudeValid?p.ink:p.warn,false,true);
  c.rect(x,y+129,w,1,p.rule);
  observatory::label(c,x,y+160,112,"情報提供",22,p.muted);
  observatory::label(c,x+115,y+160,w-115,"NASA EONET",21,p.ink,false,true);
}
inline int firstEvent(int page,int count){
  return std::clamp(page,0,std::max(0,count-1)/eventRows)*eventRows;
}
inline void earthEvents(Canvas& c,const Palette& p,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark) {
  world(c,p,earthMap,dark,true);
  const bool available=earthDataVisible(s,now);
  std::array<int,scenedata::kEarthEvents> matching{};
  int matches=0;
  if(available) for(size_t i=0;i<s.count;++i) {
    const auto& e=s.events[i];
    if(!earthMatch(e,ui.category)) continue;
    matching[matches++]=int(i);
    if(!e.latitudeValid||!e.longitudeValid) continue;
    const Point at=project(earthMap,e.latitude,e.longitude);
    bool duplicate=false;
    for(int j=0;j<matches-1;++j) {
      const auto& prior=s.events[matching[j]];
      if(!prior.latitudeValid||!prior.longitudeValid) continue;
      const auto other=project(earthMap,prior.latitude,prior.longitude);
      if(std::abs(other.x-at.x)<9&&std::abs(other.y-at.y)<9&&eventCategory(prior.category)==eventCategory(e.category)) duplicate=true;
    }
    if(!duplicate || ui.selected==int(i)) eventMarker(c,at,eventCategory(e.category),ui.selected==int(i),p);
  }
  if(!available) c.text(428,360,32,"自然現象データ未取得",p.ink,false,true);
  const int first=firstEvent(ui.page,matches);
  int selected=matches?matching[first]:-1;
  for(int i=first;i<std::min(first+eventRows,matches);++i)
    if(matching[i]==ui.selected)selected=ui.selected;
  const auto style=observatory::palette(dark);
  observatory::label(c,840,381,392,"事象一覧　"+std::to_string(matches?first+1:0)+"-"+
    std::to_string(std::min(first+eventRows,matches))+" / "+std::to_string(matches),19,p.muted);
  observatory::detailActions(c,style,false,matches>eventRows);
  for(int row=0;row<eventRows&&first+row<matches;++row) {
    const int y=eventList.y+row*eventList.h/eventRows,index=matching[first+row];
    const auto& item=s.events[index];
    const bool active=index==selected;
    c.rect(eventList.x,y,eventList.w,active?3:1,active?p.accent:p.grid);
    eventMarker(c,{eventList.x+14,y+36},eventCategory(item.category),active,p);
    observatory::label(c,875,y+34,357,item.title,24,active?p.accent:p.ink);
    observatory::label(c,875,y+65,357,std::string(earthCategories[eventCategory(item.category)])+"　"+timeText(item.observedAt),19,p.muted);
  }
  if(matches==0)c.text(839,248,22,available?"該当イベントなし":"データなし",p.muted);
  if(selected>=0){
    const auto& item=s.events[selected];
    eventSummary(c,style,item,false);
    if(item.latitudeValid&&item.longitudeValid)
      eventMarker(c,project(earthMap,item.latitude,item.longitude),eventCategory(item.category),true,p);
  }
  std::array<unsigned,6> counts{};
  if(available) {
    if(s.categoryCount) for(size_t i=0;i<s.categoryCount;++i) counts[eventCategory(s.categories[i].category)]+=s.categories[i].count;
    else for(size_t i=0;i<s.count;++i) ++counts[eventCategory(s.events[i].category)];
    counts[0]=s.total;
  }
  for(int i=0;i<6;++i) {
    const Rect b=rowButton(categoryRow,i,6);
    const std::string label=std::string(earthCategories[i])+" "+std::to_string(counts[i]);
    observatory::action(c,style,b.x,b.y,b.w,b.h,label,i==ui.category);
  }
  const std::string freshness=available?(now-s.meta.fetchedAt>7200||s.meta.stale?"過去の取得":"取得済"):"未取得";
  observatory::footer(c,style,false,false,"NASA EONET / "+freshness+" "+timeText(s.meta.fetchedAt)+
    (s.truncated?" / 部分データ":"")+"　・　公開事象のみ。全世界の災害を網羅するものではありません");
}
enum class SatelliteImageState {Unavailable,Loading,DisplayFailed,Current,Past};
inline bool satelliteMetadataValid(const scenedata::Satellite& sat,int64_t now){
  return sat.available&&sat.observedAt>0&&sat.observedAt<=now&&now-sat.observedAt<=43200&&(!sat.expiresAt||now<=sat.expiresAt);
}
inline SatelliteImageState satelliteImageState(const scenedata::Satellite& sat,int64_t now,bool imageAvailable,bool imageDisplayed){
  if(!satelliteMetadataValid(sat,now))return SatelliteImageState::Unavailable;
  if(!imageAvailable)return SatelliteImageState::Loading;
  if(!imageDisplayed)return SatelliteImageState::DisplayFailed;
  return sat.stale||now-sat.observedAt>5400?SatelliteImageState::Past:SatelliteImageState::Current;
}
inline const char* satelliteImageLabel(SatelliteImageState state){
  switch(state){
    case SatelliteImageState::Loading:return "画像を取得中";
    case SatelliteImageState::DisplayFailed:return "画像を表示できません";
    case SatelliteImageState::Current:return "画像表示中";
    case SatelliteImageState::Past:return "過去の画像";
    default:return "衛星画像未取得";
  }
}
inline void earth(Canvas& c,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark,const uint8_t* image=nullptr,size_t bytes=0) {
  auto p=palette(dark);
  p.sea=rgb(dark?0x0f1b1c:0x15323c);p.land=rgb(dark?0x263b37:0x59857d);
  p.grid=rgb(dark?0x324440:0x2c4b52);
  (void)image;(void)bytes;
  observatory::header(c,observatory::palette(dark),false,"地球観測","自然現象　・　NASA EONET",false,true);
  earthEvents(c,p,s,ui,now,dark);
}
inline int earthHomeCategoryAt(const scenedata::Earth& data,int column){
  if(column<0||column>=3||!data.meta.available)return -1;
  std::array<int,6> counts{};
  if(data.categoryCount)for(size_t i=0;i<data.categoryCount;++i)counts[eventCategory(data.categories[i].category)]+=data.categories[i].count;
  else for(size_t i=0;i<data.count;++i)++counts[eventCategory(data.events[i].category)];
  counts[0]=data.total;int n=0;for(int category=0;category<6;++category)if(counts[category]){if(n++==column)return category;}
  return -1;
}
inline void satelliteView(Canvas& c,const scenedata::Satellite& sat,int64_t now,bool dark,
                          bool portrait,bool banner,const uint8_t* image,size_t bytes,bool full=false) {
  const auto p=observatory::palette(dark);
  const bool valid=satelliteMetadataValid(sat,now);
  const bool expired=sat.available&&sat.observedAt>0&&
    ((sat.expiresAt&&now>sat.expiresAt)||now-sat.observedAt>43200);
  const auto region=sat.japanRegion?"日本周辺":"アジア・西太平洋";
  observatory::header(c,p,portrait,"衛星画像",std::string("ひまわり　・　赤外輝度画像　・　")+region);
  const auto frame=satelliteFrame(portrait,full);
  const bool drawn=valid&&image&&bytes&&c.satellitePng(frame.x,frame.y,frame.w,frame.h,image,bytes);
  const auto state=satelliteImageState(sat,now,image&&bytes,drawn);
  if(!drawn) {
    const bool failed=state==SatelliteImageState::DisplayFailed;
    if(failed)c.rect(frame.x,frame.y,frame.w,frame.h,p.bg); // discard any rows left behind by a failed PNG decode
    observatory::label(c,48,portrait?980:634,portrait?704:1184,
      "観測時刻　"+(valid?timeText(sat.observedAt):std::string("未確認")),21,p.muted,true);
    observatory::emptyState(c,p,portrait,expired?"衛星画像の有効期限切れ":
      state==SatelliteImageState::Loading?"衛星画像を取得中":failed?"画像を表示できません":"衛星画像未取得",
      expired?"取得済みの古い画像を現在の観測として表示しません。":
      state==SatelliteImageState::Loading?"画像取得が完了すると表示します。":
      failed?"次の画像の取得を待っています。":"新しい観測データを待っています。");
  } else {
    // The full feed is always available in one tap. This caption must remain
    // visible while zoomed so a crop cannot be confused with full coverage.
    const auto caption=full?"全域　・　タップで拡大":"中央を拡大　・　タップで全域";
    c.alphaRect(frame.x,frame.y,312,43,rgb(0x0b1112),220);
    observatory::label(c,frame.x+12,frame.y+29,288,caption,20,rgb(0xf1f0e9));
    const int y=portrait?1059:713;
    const bool past=state==SatelliteImageState::Past;
    observatory::label(c,48,y,portrait?330:492,"観測時刻　"+timeText(sat.observedAt),26,p.ink);
    observatory::label(c,portrait?400:540,y,portrait?352:412,
      "取得時刻　"+(sat.fetchedAt?timeText(sat.fetchedAt):std::string("未確認")),26,p.muted);
    const auto expiry=sat.expiresAt?timeText(sat.expiresAt):std::string("未確認");
    observatory::label(c,portrait?48:952,portrait?1124:y,portrait?704:280,
      (past?"過去の画像　":"")+std::string("期限　")+expiry,20,past?p.warn:p.faint);
  }
  observatory::footer(c,p,portrait,banner,sat.attribution[0]?sat.attribution:"NASA GIBS / NASA MSFC SPoRT");
}

inline void solarReading(Canvas& c,bool portrait,bool dark,bool banner,int64_t now,const Data* d) {
  const auto p=observatory::palette(dark);
  const auto sun=solar::subsolar(now);
  const int x=portrait?48:856,w=portrait?704:376;
  const auto time=now>0?timeText(now).substr(6,5):"--:--";
  if(portrait) {
    observatory::hero(c,p,x,754,w,time,"",118);
    observatory::label(c,x,818,w,"JST　・　昼夜境界の概略",24,p.muted);
  }else{
    observatory::label(c,x,243,w,"JST",22,p.muted);
    observatory::hero(c,p,x,322,w,time,"",68);
  }
  const auto rise=d&&d->astroValid&&!d->sunrise.empty()?d->sunrise:"--";
  const auto set=d&&d->astroValid&&!d->sunset.empty()?d->sunset:"--";
  observatory::metric(c,p,x,portrait?911:396,340,"日の出",rise,p.ink);
  observatory::metric(c,p,portrait?400:x,portrait?911:503,340,"日の入り",set,p.ink);
  const auto point=sun.valid?number(sun.latitude,1)+"°, "+number(sun.longitude,1)+"°":"未取得";
  observatory::label(c,x,portrait?1060:609,w,"太陽直下点　"+point,21,p.muted);
  observatory::label(c,x,portrait?1104:645,w,timeText(now,true),20,p.faint);
  observatory::footer(c,p,portrait,banner,"Natural Earth / Equal Earth　・　太陽中心による昼夜境界の概算");
}

inline constexpr Rect earthHomeMap{48,165,760,470};
inline int earthHomeActionAt(int x,int y){
  for(int i=0;i<3;++i)if(observatory::detailAction(false,i).contains(x,y))return i+1;
  return Rect{48,165,1184,470}.contains(x,y)?0:-1;
}
inline void earthHome(Canvas& c,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark,const uint8_t* image=nullptr,size_t bytes=0,bool notificationVisible=false,const Data* astro=nullptr){
  const auto p=observatory::palette(dark);
  const bool available=earthDataVisible(s,now);
  const auto area=earthHomeMap;
  auto colors=palette(dark);
  colors.sea=rgb(dark?0x10262f:0x15323c);
  colors.land=rgb(dark?0x436761:0x59857d);
  colors.grid=rgb(dark?0x253e44:0x2c4b52);
  if(ui.view==2)observatory::header(c,p,false,"昼夜境界","太陽位置から算出　・　Natural Earth / Equal Earth");
  else if(ui.view!=1)observatory::header(c,p,false,"地球観測",available?"世界の掲載観測　・　NASA EONET　・　取得 "+timeText(s.meta.fetchedAt):"NASA EONET　・　自然現象データ未取得",!available);
  if(ui.view==1)return satelliteView(c,s.satellite,now,dark,false,notificationVisible,image,bytes,ui.fullSatellite);
  if(ui.view==0&&dark){colors.sea=rgb(0x0f1b1c);colors.land=rgb(0x263b37);colors.grid=rgb(0x324440);}
  world(c,colors,area,dark,ui.view==0);
  if(ui.view==2){
    solarOverlay(c,area,now);
    return solarReading(c,false,dark,notificationVisible,now,astro);
  }
  int shown=0;
  for(int i=0;available&&i<s.count&&shown<4;++i){
    const auto& e=s.events[i];
    if(!earthMatch(e,ui.category))continue;
    if(e.latitudeValid&&e.longitudeValid){const auto at=project(area,e.latitude,e.longitude);c.circle(at,8,p.accent);}
    const int y=165+shown*101;
    c.rect(840,y,392,1,p.rule);
    observatory::label(c,840,y+34,259,e.title,25,p.ink);
    const bool located=e.latitudeValid&&e.longitudeValid;
    observatory::label(c,1104,y+34,128,located?coordinate(e.latitude,true):"位置未取得",25,located?p.ink:p.warn,false,true);
    observatory::label(c,840,y+65,392,"観測 "+timeText(e.observedAt)+"　"+earthCategories[eventCategory(e.category)],19,p.muted);
    ++shown;
  }
  if(!available||!shown)observatory::label(c,840,252,392,available?"掲載事象なし":"自然現象データ未取得",22,p.warn);
  c.line({48,649},{1232,649},p.rule,1);
  for(int i=0;i<3;++i){
    const auto b=observatory::detailAction(false,i);
    const int category=earthHomeCategoryAt(s,i);
    if(available&&category>=0)observatory::label(c,b.x,687,b.w-8,category?earthCategories[category]:"事象一覧",23,p.accent,true);
  }
  observatory::footer(c,p,false,notificationVisible,"Natural Earth　・　公開事象を掲載。世界の災害全体を網羅する情報ではありません。");
}
inline bool touchEarth(const scenedata::Earth& s,EarthUi& ui,int x,int y) {
  if(ui.view!=0) return false;
  if(const int category=rowButtonAt(categoryRow,x,y,6);category>=0) {
    ui.category=category;ui.page=0;ui.selected=-1;return true;
  }
  std::array<int,scenedata::kEarthEvents> matches{};
  int count=0;
  for(size_t i=0;i<s.count;++i) if(earthMatch(s.events[i],ui.category)) matches[count++]=int(i);
  const int first=firstEvent(ui.page,count);
  if(previousEvents.contains(x,y)&&count>eventRows){
    ui.page=first>0?first/eventRows-1:(count-1)/eventRows;
    ui.selected=-1;return true;
  }
  if(nextEvents.contains(x,y)&&count>eventRows){
    ui.page=first+eventRows<count?first/eventRows+1:0;
    ui.selected=-1;return true;
  }
  if(eventList.contains(x,y)){
    const int index=first+(y-eventList.y)*eventRows/eventList.h;
    if(index<count){ui.page=first/eventRows;ui.selected=matches[index];return true;}
  }
  if(earthMap.contains(x,y)) {
    int nearest=-1,distance=18*18;
    for(int i=0;i<count;++i) {
      const auto& item=s.events[matches[i]];
      if(!item.latitudeValid||!item.longitudeValid) continue;
      const auto at=project(earthMap,item.latitude,item.longitude);
      const int d=(x-at.x)*(x-at.x)+(y-at.y)*(y-at.y);
      if(d<distance){distance=d;nearest=i;}
    }
    if(nearest>=0){ui.page=nearest/eventRows;ui.selected=matches[nearest];return true;}
  }
  return false;
}

inline const char* aqiLabel(float value) {
  if(value<=50) return "良好";
  if(value<=100) return "中程度";
  if(value<=150) return "敏感な人には注意";
  if(value<=200) return "不健康";
  if(value<=300) return "非常に不健康";
  return "危険";
}
inline Color aqiColor(float value) {
  return rgb(value<=50?0x479d72:value<=100?0xd2af45:value<=150?0xeb9949:value<=200?0xe25f55:value<=300?0xb47ab6:0x9b5368);
}
struct ChartPoint { int64_t time=0; float value=0; bool valid=false; bool forecast=false; };
inline void chart(Canvas& c,const Palette& p,Rect area,const ChartPoint* values,size_t count,int64_t now,
                  float minimum,float maximum,Color color,bool logarithmic=false,int64_t maxGap=0,bool allowSingle=false) {
  if(maximum<=minimum) maximum=minimum+1;
  int64_t start=0,end=0;
  for(size_t i=0;i<count;++i) if(values[i].time>0) {if(!start||values[i].time<start)start=values[i].time;end=std::max(end,values[i].time);}
  const int x0=area.x+(logarithmic?100:70),x1=area.x+area.w-22,y0=area.y+18,y1=area.y+area.h-44;
  if(!start||(!allowSingle&&end<=start)) {c.text(area.x+area.w/2,area.y+area.h/2,22,"系列データなし",p.ink,false,true);return;}
  if(end==start)end+=3600;
  const int ticks=!logarithmic&&minimum==0&&maximum==9?3:4;
  for(int i=0;i<=ticks;++i) {
    const float value=minimum+(maximum-minimum)*i/float(ticks);
    const int y=y1-(y1-y0)*i/ticks;
    c.line({x0,y},{x1,y},p.grid,1);
    c.text(x0-9,y+7,20,logarithmic?"10^"+number(value,1):number(value),p.muted,true);
  }
  auto xAt=[&](int64_t time){return x0+int(double(time-start)*(x1-x0)/(end-start));};
  if(now>=start&&now<=end) {
    const int x=xAt(now);
    c.line({x,y0+24},{x,y1},p.muted,2);
    c.text(std::clamp(x,x0+26,x1-26),y0+19,20,"現在",p.ink,false,true);
  }
  Point previous{};bool prior=false;int64_t previousTime=0;
  for(size_t i=0;i<count;++i) {
    const auto& row=values[i];
    if(!row.valid||!std::isfinite(row.value)||(logarithmic&&row.value<=0)) {prior=false;continue;}
    const float value=logarithmic?std::log10(row.value):row.value;
    const Point pt{xAt(row.time),y1-int((y1-y0)*std::clamp((value-minimum)/(maximum-minimum),0.0f,1.0f))};
    if(prior&&row.time>previousTime&&(!maxGap||row.time-previousTime<=maxGap)) {
      if(row.forecast) {
        const float length=std::hypot(float(pt.x-previous.x),float(pt.y-previous.y));
        const auto at=[&](float t){return Point{previous.x+int((pt.x-previous.x)*t),previous.y+int((pt.y-previous.y)*t)};};
        for(float d=0;d<length;d+=12) c.line(at(d/length),at(std::min(1.0f,(d+7)/length)),color,2);
      } else c.line(previous,pt,color,4);
    }
    c.circle(pt,4,color);previous=pt;previousTime=row.time;prior=true;
  }
  c.text(x0,y1+30,20,timeText(start),p.muted);
  c.text(x1,y1+30,20,timeText(end),p.muted,true);
}
inline bool airDataFresh(const scenedata::AirQuality& data,int64_t now) {
  const auto& meta=data.meta;
  return meta.available&&!meta.stale&&now>0&&meta.fetchedAt>0&&meta.fetchedAt<=now&&
    now-meta.fetchedAt<=86400&&meta.expiresAt>0&&now<=meta.expiresAt;
}
inline scenedata::AirHour airCurrent(const scenedata::AirQuality& data,int64_t now) {
  if (!airDataFresh(data,now)||home::locationExpired(now,data.locationAt))return {};
  const int64_t hour=home::hourStart(now);
  for(size_t i=0;i<data.count;++i)if(data.hourly[i].time==hour)return data.hourly[i];
  if(data.validAt!=hour)return {};
  return {data.validAt,data.aqiUs,data.pm25,data.pm10,data.aqiValid,data.pm25Valid,data.pm10Valid,
          data.ozone,data.nitrogenDioxide,data.sulphurDioxide,data.carbonMonoxide,
          data.ozoneValid,data.nitrogenDioxideValid,data.sulphurDioxideValid,data.carbonMonoxideValid};
}
inline float airMetric(const scenedata::AirHour& hour,int metric) {
  return metric==1?hour.pm25:metric==2?hour.pm10:hour.aqiUs;
}
inline bool airMetricValid(const scenedata::AirHour& hour,int metric) {
  return metric==1?hour.pm25Valid:metric==2?hour.pm10Valid:hour.aqiValid;
}
inline int airHomeMetric(const scenedata::AirQuality& data,int64_t now,int region) {
  if(region<0||region>2||!airDataFresh(data,now)||home::locationExpired(now,data.locationAt))return -1;
  if(airMetricValid(airCurrent(data,now),region))return region;
  const auto start=home::hourStart(now);
  for(size_t i=0;i<data.count;++i) {
    const auto& hour=data.hourly[i];
    if(hour.time>=start&&hour.time<start+home::daySeconds&&airMetricValid(hour,region))return region;
  }
  return -1;
}
inline uint64_t airRenderState(const scenedata::AirQuality& data,int64_t now) {
  const auto place=home::locationFreshness(now,data.locationAt);
  const uint64_t time=now>0?uint64_t(now/60):0;
  const unsigned location=(place.expired?3:place.lastKnown?2:place.warning?1:0);
  return (time<<3)|(location<<1)|unsigned(airDataFresh(data,now));
}
inline Color airHomeColor(float value) {
  return rgb(value<=50?0xa8e2c4:value<=100?0xffe08b:value<=150?0xffd49e:
             value<=200?0xffb8a9:value<=300?0xecc1ee:0xf9b7cc);
}
inline const char* airMissingReason(const scenedata::AirQuality& data,int64_t now,bool locationExpired) {
  if(locationExpired)return "地点を再取得待ち";
  if(now<=0)return "モデル時刻未確認";
  if(data.meta.available&&!airDataFresh(data,now))return "大気質データが古いため未表示";
  return "現在値未取得";
}
inline void airPanel(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,
                     bool dark,bool portrait,bool detail,bool notification) {
  const auto p=observatory::palette(dark);
  const auto place=home::locationFreshness(now,s.locationAt);
  const bool available=airDataFresh(s,now)&&!place.expired;
  const auto v=airCurrent(s,now);
  const int metric=detail?std::clamp(ui.metric,0,2):0;
  const char* names[]={"米国 AQI","PM2.5","PM10","オゾン","NO2","SO2","CO"};
  const float values[]={v.aqiUs,v.pm25,v.pm10,v.ozone,v.nitrogenDioxide,v.sulphurDioxide,v.carbonMonoxide};
  const bool valid[]={v.aqiValid,v.pm25Valid,v.pm10Valid,v.ozoneValid,v.nitrogenDioxideValid,v.sulphurDioxideValid,v.carbonMonoxideValid};
  const auto value=[&](int index){return valid[index]?number(values[index],index?1:0):std::string("--");};
  auto subtitle=home::locationTitle(s.location[0]?s.location:"地点未確認",place);
  if(v.time)subtitle+="　・　モデル値 "+timeText(v.time);
  if(!place.status.empty())subtitle+="　・　"+place.status;
  observatory::header(c,p,portrait,"大気質",subtitle,place.warning,detail);
  const auto reason=airMissingReason(s,now,place.expired);
  const auto start=home::hourStart(now);
  std::array<ChartPoint,scenedata::kAirHours> series{};
  float maximum=metric?20.f:50.f;
  size_t count=0,samples=0;
  if(available)for(size_t i=0;i<s.count&&count<series.size();++i) {
    const auto& h=s.hourly[i];
    if(!detail&&(h.time<start||h.time>=start+home::daySeconds))continue;
    const bool good=airMetricValid(h,metric);
    const float reading=airMetric(h,metric);
    series[count++]={h.time,reading,good,h.time>now};
    if(good){++samples;maximum=std::max(maximum,reading);}
  }
  const int width=portrait?704:1184;
  if(!available||(!samples&&!v.aqiValid&&!v.pm25Valid&&!v.pm10Valid)) {
    observatory::emptyState(c,p,portrait,"大気質データ未取得",reason);
  }else{
    const int w=portrait?704:550;
    observatory::label(c,48,193,w,metric?names[metric]:"現在の米国 AQI",29,p.muted);
    observatory::hero(c,p,48,portrait?346:349,w,value(metric),metric?"ug/m3":"",portrait?172:139);
    const auto status=v.aqiValid?aqiLabel(std::round(v.aqiUs)):reason;
    observatory::label(c,48,400,w,valid[metric]?status:reason,25,
      !valid[metric]?p.warn:v.aqiValid&&dark?airHomeColor(std::round(v.aqiUs)):p.secondary);
    const int cols=detail?3:2;
    for(int i=0;i<(detail?6:4);++i){
      const int index=i+1==metric?0:i+1;
      const int x=48+i%cols*(w/cols);
      const int y=470+i/cols*100;
      observatory::metric(c,p,x,y,w/cols-12,index?names[index]:"現在の米国 AQI",value(index),p.ink);
      if(!detail&&i<2)c.rect(x,y+72,w/cols-18,1,p.rule);
    }
    if(metric&&!valid[metric]&&v.aqiValid)
      observatory::label(c,48,663,w,status,20,p.muted);
    const Rect plot=portrait?Rect{48,715,704,325}:Rect{635,205,597,354};
    observatory::label(c,plot.x,plot.y-17,plot.w,std::string(names[metric])+(detail?" の推移":" の予報　24時間")+
      (samples<(detail?count:24)?"　欠測あり":""),23,p.muted);
    if(samples) {
      auto colors=palette(dark);
      const int top=metric?int(std::ceil(maximum/20))*20:maximum>300?500:maximum>200?300:maximum>150?200:maximum>100?150:maximum>50?100:50;
      chart(c,colors,plot,series.data(),count,now,0,std::max(float(top),maximum),p.secondary,false,home::hourSeconds,true);
    }else observatory::label(c,plot.x,plot.y+150,plot.w,"予報データ未取得",26,p.faint,true);
    observatory::label(c,plot.x,plot.y+plot.h+21,plot.w,"実線 モデル値　・　点線 予報　・　濃度 ug/m3",19,p.muted);
  }
  const std::string source="Open-Meteo / CAMS Global　"+(s.meta.fetchedAt?"取得 "+timeText(s.meta.fetchedAt):"未取得");
  observatory::label(c,48,portrait?1185:detail?684:notification?739:748,width,
    source+"　・　米国 AQI は日本の注意喚起基準とは異なります",18,p.faint);
  if(detail) {
    const Rect bar=portrait?Rect{36,1076,728,62}:tabs;
    for(int i=0;i<3;++i){
      const auto box=rowButton(bar,i,3,portrait?10:6);
      observatory::action(c,p,box.x,box.y,box.w,box.h,names[i],i==metric);
    }
  }
}
inline void air(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,bool dark) {
  airPanel(c,s,ui,now,dark,false,true,false);
}
inline bool touchAir(AirUi& ui,int x,int y) {const int tab=tabAt(x,y,3);if(tab<0)return false;ui.metric=tab;return true;}
inline void airHome(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  airPanel(c,s,ui,now,dark,false,false,notificationVisible);
}

inline const char* kpKind(scenedata::KpKind kind) {
  switch(kind){case scenedata::KpKind::Observed:return "観測";case scenedata::KpKind::Estimated:return "推定";
    case scenedata::KpKind::Forecast:return "予報";default:return "種別未確認";}
}
inline bool within(int64_t now,int64_t at,int64_t seconds) {return at>0&&now>=at&&now-at<=seconds;}
inline std::string observedText(int64_t now,int64_t at,int64_t stale) {
  return timeText(at)+(within(now,at,stale)?"":" / 古い / 未確認");
}
inline void spaceKpChart(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,Rect area,int64_t now) {
  std::array<ChartPoint,2*scenedata::kSpaceSeries> series{};
  size_t count=0;
  for(size_t i=0;i<s.historyCount;++i) {
    const auto& point=s.history[i];
    if(within(now,point.time,172800)&&
       (point.kind==scenedata::KpKind::Observed||point.kind==scenedata::KpKind::Estimated))
      series[count++]={point.time,point.value,point.valid,false};
  }
  for(size_t i=0;i<s.forecastCount;++i) {
    const auto& point=s.forecast[i];
    if(point.time>now&&point.kind==scenedata::KpKind::Forecast)
      series[count++]={point.time,point.value,point.valid,true};
  }
  chart(c,p,area,series.data(),count,now,0,9,p.accent,false,3*3600+60);
}
inline void spaceXrayChart(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,Rect area,int64_t now) {
  std::array<ChartPoint,24> series{};
  size_t count=0;
  for(size_t i=0;i<s.xrayHistoryCount;++i) {
    const auto& point=s.xrayHistory[i];
    if(within(now,point.time,86400))series[count++]={point.time,point.flux,point.valid,false};
  }
  chart(c,p,area,series.data(),count,now,-9,-3,home::caution,true,90*60);
}
inline void spaceOverview(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  const bool kp=s.kp.valid&&within(now,s.kp.time,43200);
  const bool xray=s.xrayValid&&within(now,s.xrayAt,43200);
  c.rect(629,160,1,488,p.grid);
  c.text(48,186,28,"地磁気 Kp",p.ink);
  home::metric(c,kp?number(s.kp.value,1):"--","Kp",48,285,525,107,kp&&s.kp.value>=5?home::caution:p.ink);
  c.text(48,327,20,std::string(kp?kpKind(s.kp.kind):"未取得")+"　・　"+
    observedText(now,s.kp.time,s.kp.kind==scenedata::KpKind::Observed?14400:5400),p.muted);
  spaceKpChart(c,p,s,{48,354,550,241},now);
  c.text(667,186,28,"GOES X線 / 0.1-0.8 nm",p.ink);
  home::metric(c,xray?s.xrayClass:"--",{},667,285,565,97,xray?home::caution:p.muted);
  c.text(667,327,20,std::string(xray?"相当クラス":"未取得")+"　・　"+observedText(now,s.xrayAt,3600),p.muted);
  spaceXrayChart(c,p,s,{667,354,565,241},now);
  c.text(48,665,19,"Kp 実線 観測・推定 / 点線 予報　　X線 W/m2 / 発表フレアとは区別",p.muted);
}
inline void spaceCompanions(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,
                            int64_t now,int top,int width) {
  const bool xray=s.xrayValid&&within(now,s.xrayAt,300);
  const bool wind=s.solarWindValid&&within(now,s.solarWindAt,3600);
  const bool magnetic=s.magneticBzValid&&within(now,s.magneticAt,3600);
  const bool proton=s.meta.available&&!s.meta.stale&&s.protonValid&&within(now,s.protonObservedAt,1200);
  const std::array<std::pair<std::string_view,std::string>,4> readings{{
    {"GOES X線",xray?std::string(s.xrayClass):"未取得"},
    {"太陽風速度",wind?number(s.solarWindSpeed)+" km/s":"未取得"},
    {"磁場 Bz",magnetic?number(s.magneticBz,1)+" nT":"未取得"},
    {"GOES 陽子束",proton?number(s.protonPfu,1)+" PFU":"未取得"}
  }};
  for(size_t i=0;i<readings.size();++i){
    const int x=48+int(i%2)*width/2,y=top+int(i/2)*88;
    observatory::label(c,x,y,width/2-12,readings[i].first,22,p.muted);
    observatory::label(c,x,y+39,width/2-12,readings[i].second,35,p.ink);
  }
}
inline void spaceReadingRow(Canvas& c,const Palette& p,Rect row,std::string_view name,
                             std::string_view reading,std::string_view note={}) {
  c.rect(row.x,row.y,row.w,1,p.grid);
  observatory::label(c,row.x,row.y+33,row.w*3/5,name,23,p.ink);
  observatory::label(c,row.x+row.w*3/5,row.y+33,row.w*2/5,reading,24,p.accent,false,true);
  if(!note.empty())observatory::label(c,row.x,row.y+62,row.w,note,18,p.muted);
}
inline void spaceSolarDetail(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  const bool xray=s.xrayValid&&within(now,s.xrayAt,300);
  const bool wind=s.solarWindValid&&within(now,s.solarWindAt,3600);
  c.text(48,186,27,"GOES X線 / 太陽活動",p.ink);
  home::label(c,48,313,535,xray?s.xrayClass:"--",147,xray?home::caution:p.muted);
  c.text(48,371,21,xray?"X線フラックス・対数軸":"観測現況未確認",p.muted);
  c.text(48,405,19,observedText(now,s.xrayAt,300),p.muted);
  spaceCompanions(c,p,s,now,470,535);
  c.text(635,181,26,"GOES X線 / 過去24時間",p.ink);
  spaceXrayChart(c,p,s,{635,205,597,265},now);
  spaceReadingRow(c,p,{635,491,597,72},"電波環境","公式発表は速報・履歴");
  spaceReadingRow(c,p,{635,572,597,72},"太陽風速度",wind?number(s.solarWindSpeed)+" km/s":"未取得",
    observedText(now,s.solarWindAt,3600));
}
inline void spaceGeomagneticDetail(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  const bool observed=s.kp.kind==scenedata::KpKind::Observed;
  const int64_t kpAge=observed?14400:5400;
  const bool kp=s.kp.valid&&(observed||s.kp.kind==scenedata::KpKind::Estimated)&&within(now,s.kp.time,kpAge);
  const bool magneticFresh=within(now,s.magneticAt,3600);
  c.text(48,186,27,"地磁気活動 Kp",p.ink);
  home::metric(c,kp?number(s.kp.value,1):"--","Kp",48,313,535,147,kp?p.ink:p.muted);
  c.text(48,370,21,kp?kpKind(s.kp.kind):"観測現況未確認",p.muted);
  c.text(48,405,19,observedText(now,s.kp.time,kpAge),p.muted);
  spaceCompanions(c,p,s,now,470,535);
  c.text(635,181,26,"Kp / 過去48時間・予報",p.ink);
  spaceKpChart(c,p,s,{635,205,597,265},now);
  spaceReadingRow(c,p,{635,491,597,72},"惑星間磁場 Bz",
    magneticFresh&&s.magneticBzValid?number(s.magneticBz,1)+" nT":"未取得");
  spaceReadingRow(c,p,{635,572,597,72},"惑星間磁場 Bt",
    magneticFresh&&s.magneticBtValid?number(s.magneticBt,1)+" nT":"未取得","実線 観測・推定 / 点線 予報");
}
inline void spaceRadiationDetail(Canvas& c,const Palette& p,const scenedata::SpaceWeather& space,
                                 const spacealert::Snapshot& snapshot,
                                 spacealert::Coverage coverage,int64_t now) {
  const bool known=space.protonValid&&space.protonObservedAt>0&&space.protonObservedAt<=now;
  const bool current=known&&space.meta.available&&!space.meta.stale&&now-space.protonObservedAt<=1200;
  c.text(48,185,28,"陽子フラックス",p.ink);
  home::metric(c,known?number(space.protonPfu,1):"--","PFU",48,315,535,137,current?p.ink:p.muted);
  c.text(48,369,22,current?">=10 MeV / NOAA 観測":">=10 MeV / 現況未確認",p.muted);
  c.text(48,405,19,known?observedText(now,space.protonObservedAt,1200):"観測時刻未取得",p.muted);
  std::array<ChartPoint,scenedata::kProtonSeries> points{};
  size_t pointsCount=0;
  for(size_t i=0;i<space.protonHistoryCount&&i<std::size(space.protonHistory);++i){
    const auto& point=space.protonHistory[i];
    if(within(now,point.at,86400))points[pointsCount++]={point.at,point.pfu,point.valid,false};
  }
  spaceCompanions(c,p,space,now,470,535);
  c.text(635,181,26,"陽子フラックス / 過去24時間",p.ink);
  const bool plotted=std::any_of(points.begin(),points.begin()+pointsCount,[](const auto& point){
    return point.valid&&point.value>0&&std::isfinite(point.value);
  });
  if(plotted)chart(c,p,{635,205,597,248},points.data(),pointsCount,now,-2,5,p.accent,true,3600,true);
  else observatory::label(c,635,349,597,"観測履歴未取得",26,p.muted,true);
  spaceReadingRow(c,p,{635,469,597,70},"測定エネルギー",">=10 MeV","PFU 対数軸　・　ひまわりSEDAは国内電離圏");
  const auto context=coverage!=spacealert::Coverage::Disabled&&!within(now,snapshot.snapshotAt,180)
      ?spacealert::Coverage::Unknown:coverage;
  c.text(635,559,22,"放射線嵐 / 速報・履歴",p.ink);
  c.text(1232,559,17,spacealert::render::coverageLabel(context),p.muted,true);
  const spacealert::Event* event=nullptr;
  if(snapshot.valid&&context!=spacealert::Coverage::Disabled){
    if(context==spacealert::Coverage::Fresh||context==spacealert::Coverage::Partial)
      for(size_t i=0;i<snapshot.activeCount&&!event;++i)
        if(!std::strcmp(snapshot.active[i].family,"radiation"))event=&snapshot.active[i];
    for(size_t i=snapshot.recentCount;i>0&&!event;--i)
      if(!std::strcmp(snapshot.recent[i-1].family,"radiation"))event=&snapshot.recent[i-1];
  }
  if(event)spacealert::render::eventCard(c,p,*event,635,573,597);
  else c.text(635,613,21,"表示できる記録がありません",p.muted);
  if(snapshot.revision)c.text(48,664,17,"速報最終取得 "+observedText(now,snapshot.snapshotAt,180),p.muted);
}
inline Point polarPoint(Point centre,int radius,bool north,double lat,double lon) {
  const double fraction=std::clamp((90-(north?lat:-lat))/45.0,0.0,1.0);
  const double angle=lon*solar::radians;
  return {centre.x+int(std::lround(radius*fraction*std::sin(angle))),
          centre.y+(north?1:-1)*int(std::lround(radius*fraction*std::cos(angle)))};
}
inline Color auroraColor(int value) {
  if(value>=75) return rgb(0xe9db73);
  if(value>=50) return rgb(0x9fdc80);
  if(value>=25) return rgb(0x48c3ae);
  return rgb(0x378c9c);
}
inline void polar(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,Point center,int radius,bool north,int64_t now) {
  c.circle(center,radius,p.sea);
  for(int ring=1;ring<=4;++ring)for(int angle=0;angle<360;angle+=6)
    c.line(observatory::polar(center,radius*ring/4,angle),
           observatory::polar(center,radius*ring/4,angle+6),p.grid,1);
  for(int angle=0;angle<360;angle+=30)
    c.line(center,observatory::polar(center,radius,angle),p.grid,1);
  for(const auto& path:infra_world::paths) {
    c.renderCheckpoint();
    if(path.hole)continue;
    for(size_t i=1;i<path.count;++i) {
      const auto a=infra_world::vertices[path.offset+i-1],b=infra_world::vertices[path.offset+i];
      const double latA=90-a.y*.3,latB=90-b.y*.3;
      if(north?(latA<45||latB<45):(latA>-45||latB>-45))continue;
      const double lonA=a.x*.36-180,lonB=b.x*.36-180;
      const Point pa=polarPoint(center,radius,north,latA,lonA),pb=polarPoint(center,radius,north,latB,lonB);
      if(std::hypot(float(pb.x-pa.x),float(pb.y-pa.y))<radius/2) c.line(pa,pb,p.land,1);
    }
  }
  if(!s.auroraValid||!within(now,s.auroraAt,43200)||!s.auroraRows||!s.auroraColumns)return;
  for(int row=0;row<s.auroraRows;++row) {
    const double lat=s.auroraNorth-(row+.5)*(s.auroraNorth-s.auroraSouth)/s.auroraRows;
    if(north?lat<45:lat>-45)continue;
    for(int col=0;col<s.auroraColumns;++col) {
      const double lon=s.auroraWest+(col+.5)*(s.auroraEast-s.auroraWest)/s.auroraColumns;
      const int value=s.aurora[row*s.auroraColumns+col];
      if(value<=0||value>100)continue;
      c.circle(polarPoint(center,radius,north,lat,lon),std::clamp(radius/24,4,12),auroraColor(value));
    }
  }
}
inline void aurora(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  int maximum=-1;
  if(s.auroraValid&&within(now,s.auroraAt,43200)){
    for(size_t i=0;i<size_t(s.auroraRows)*s.auroraColumns;++i){
      const int value=s.aurora[i];
      if(value<=100)maximum=std::max(maximum,value); // 255 denotes a missing cell.
    }
  }
  polar(c,p,s,{371,399},227,true,now);
  c.rect(317,367,108,54,rgb(0x101819));
  c.text(371,404,25,"北極",rgb(0xf3f3e7),false,true);
  c.text(692,193,27,"OVATION 予測確率",p.ink);
  home::metric(c,maximum>=0?std::to_string(maximum):"--","%",692,310,538,98,maximum>=50?home::normal:p.accent);
  c.text(692,351,22,maximum>=0?"モデル格子の最大値":"予測データなし",p.muted);
  c.text(692,389,19,"モデル時刻 "+observedText(now,s.auroraAt,5400),p.muted);
  polar(c,p,s,{1058,530},108,false,now);
  c.rect(1011,502,94,47,rgb(0x101819));
  c.text(1058,534,21,"南極",rgb(0xf3f3e7),false,true);
  for(int i=0;i<4;++i){
    const int x=692+(i%2)*108,y=453+(i/2)*37;
    c.rect(x,y,20,14,auroraColor(i==0?1:i*25));
    c.text(x+26,y+14,16,i==0?"1-24":i==1?"25-49":i==2?"50-74":"75-100",p.muted);
  }
  c.text(692,587,18,"地上での可視性を保証しません",p.muted);
}
inline void space(Canvas& c,const scenedata::SpaceWeather& s,const SpaceUi& ui,int64_t now,bool dark,
                  const spacealert::Snapshot* alerts=nullptr,std::optional<spacealert::Coverage> coverage=std::nullopt) {
  const auto p=palette(dark);
  const char* title="宇宙天気";
  const char* subtitle="NOAA SWPC / 観測・公式速報・オーロラ予測";
  if(ui.view==4){title="国内電離圏";subtitle="NICT WDC / foF2 観測値・公式I-scaleとは別の情報";}
  if(ui.view==0) {
    if(ui.observation==SpaceObservation::Solar)title="太陽活動・電波環境";
    if(ui.observation==SpaceObservation::Geomagnetic)title="地磁気・磁気嵐";
    if(ui.observation==SpaceObservation::Radiation)title="放射線嵐";
  }
  heading(c,p,title,subtitle);
  static const spacealert::Snapshot empty{};
  const auto& snapshot=alerts?*alerts:empty;
  const auto currentCoverage=coverage.value_or(snapshot.coverage);
  if(ui.view==1)aurora(c,p,s,now);
  else if(ui.view==4)spacealert::render::domestic(c,p,s.nict.valid?&s.nict:nullptr,now);
  else if(ui.view>=2)spacealert::render::page(c,snapshot,dark,ui.view,currentCoverage);
  else if(ui.observation==SpaceObservation::Solar)spaceSolarDetail(c,p,s,now);
  else if(ui.observation==SpaceObservation::Geomagnetic)spaceGeomagneticDetail(c,p,s,now);
  else if(ui.observation==SpaceObservation::Radiation)spaceRadiationDetail(c,p,s,snapshot,currentCoverage,now);
  else spaceOverview(c,p,s,now);
  constexpr const char* labels[]={"Kp・X線","オーロラ","速報","履歴","国内電離圏"};
  const auto style=observatory::palette(dark);
  for(int i=0;i<5;++i){
    const auto b=rowButton(tabs,i,5);
    observatory::action(c,style,b.x,b.y,b.w,b.h,labels[i],i==ui.view);
  }
}
inline void spaceHome(Canvas& c,const scenedata::SpaceWeather& s,const SpaceUi&,int64_t now,bool dark,
                      bool notificationVisible=false,const spacealert::Snapshot* alerts=nullptr,
                      std::optional<spacealert::Coverage> coverage=std::nullopt){
  spacehome::Focus focus{};
  spacehome::render(c,spacehome::select(s,alerts,
      coverage.value_or(alerts?alerts->coverage:spacealert::Coverage::Unknown),now,0,focus,
      alerts&&alerts->synthetic),dark,notificationVisible);
}
inline bool setSpaceDetail(SpaceUi& ui,spacehome::DetailTarget target) {
  using Target=spacehome::DetailTarget;
  switch(target) {
    case Target::Flare:case Target::Radio:case Target::Wind:
      ui={0,SpaceObservation::Solar};return true;
    case Target::Geomagnetic:case Target::Magnetic:
      ui={0,SpaceObservation::Geomagnetic};return true;
    case Target::Radiation:ui={0,SpaceObservation::Radiation};return true;
    case Target::Ionosphere:ui={4,SpaceObservation::Overview};return true;
    case Target::Aurora:ui={1,SpaceObservation::Overview};return true;
    case Target::AlertsHistory:ui={3,SpaceObservation::Overview};return true;
    case Target::None:return false;
  }
  return false;
}
inline bool touchSpace(SpaceUi& ui,int x,int y) {
  const int tab=tabAt(x,y,5);
  if(tab<0)return false;
  ui={tab,SpaceObservation::Overview};
  return true;
}

} // namespace pixovue::scenerender
