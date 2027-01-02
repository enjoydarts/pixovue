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
struct EarthUi { int view = 0, category = 0, selected = -1, page = 0; };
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
using controls::tabBar;
using controls::tabAt;
inline constexpr Rect earthMap{416, 138, 832, 416};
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
  const uint64_t key = 0x4551454152544800ULL ^ uint64_t(dark) ^ (uint64_t(ambient)<<1);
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
inline constexpr Rect categoryRow{416,570,832,48};
inline constexpr Rect eventList{48,202,326,210},nextEvents{48,148,158,44};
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
  if(!available) c.text(832,360,32,"自然現象データ未取得",p.ink,false,true);
  const int first=firstEvent(ui.page,matches);
  int selected=matches?matching[first]:-1;
  for(int i=first;i<std::min(first+eventRows,matches);++i)
    if(matching[i]==ui.selected)selected=ui.selected;
  c.rect(394,130,2,548,p.grid);
  c.text(224,181,18,std::to_string(matches?first+1:0)+"-"+std::to_string(std::min(first+eventRows,matches))+" / "+std::to_string(matches),p.muted);
  if(matches>eventRows)button(c,p,nextEvents,"次へ",false);
  for(int row=0;row<eventRows&&first+row<matches;++row){
    const int y=eventList.y+row*eventList.h/eventRows,index=matching[first+row];
    const auto& item=s.events[index];
    const bool active=index==selected;
    if(active)c.alphaRect(eventList.x,y,eventList.w,70,p.accent,32);
    eventMarker(c,{64,y+34},eventCategory(item.category),active,p);
    home::label(c,90,y+29,270,earthCategories[eventCategory(item.category)],21,active?p.accent:p.ink);
    home::label(c,90,y+56,270,timeText(item.observedAt),18,active?p.ink:p.muted);
  }
  if(matches==0)c.text(48,248,22,available?"該当イベントなし":"データなし",p.muted);
  if(selected>=0){
    const auto& item=s.events[selected];
    c.rect(48,444,326,2,p.grid);
    c.text(48,478,19,"選択中の事象",p.accent);
    paragraph(c,48,524,25,326,3,item.title,p.ink);
    if(item.latitudeValid&&item.longitudeValid){
      eventMarker(c,project(earthMap,item.latitude,item.longitude),eventCategory(item.category),true,p);
      c.text(48,634,19,"代表地点",p.muted);
      c.text(48,662,23,number(item.latitude,2)+"°, "+number(item.longitude,2)+"°",p.ink);
    }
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
    button(c,p,b,label.c_str(),i==ui.category);
  }
  c.text(416,642,18,"EONET上の公開事象 / 全世界の災害を網羅するものではありません",p.muted);
  const std::string freshness=available?(now-s.meta.fetchedAt>7200||s.meta.stale?"過去の取得":"取得済"):"未取得";
  c.text(416,678,18,"NASA EONET / "+freshness+" "+timeText(s.meta.fetchedAt)+(s.truncated?" / 部分データ":""),p.accent);
}
enum class SatelliteImageState {Unavailable,Loading,DisplayFailed,Current,Past};
inline bool satelliteMetadataValid(const scenedata::Satellite& sat,int64_t now){
  return sat.available&&sat.observedAt>0&&sat.observedAt<=now&&now-sat.observedAt<=43200&&(!sat.expiresAt||now<=sat.expiresAt);
}
inline SatelliteImageState satelliteImageState(const scenedata::Satellite& sat,int64_t now,bool imageAvailable,bool imageDisplayed){
  if(!satelliteMetadataValid(sat,now))return SatelliteImageState::Unavailable;
  if(!imageAvailable)return SatelliteImageState::Loading;
  if(!imageDisplayed)return SatelliteImageState::DisplayFailed;
  return now-sat.observedAt>5400?SatelliteImageState::Past:SatelliteImageState::Current;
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
  const auto p=palette(dark);
  (void)image;(void)bytes;
  heading(c,p,"地球観測 / EARTH MONITOR","自然現象・NASA EONET",home::Tone::Green);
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
inline constexpr Rect earthHomeMap{48,165,760,470};
inline void earthHome(Canvas& c,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark,const uint8_t* image=nullptr,size_t bytes=0,bool notificationVisible=false){
  const auto p=observatory::palette(dark);
  const bool available=earthDataVisible(s,now);
  const auto area=earthHomeMap;
  auto colors=palette(dark);
  colors.sea=rgb(dark?0x10262f:0x15323c);
  colors.land=rgb(dark?0x436761:0x59857d);
  colors.grid=rgb(dark?0x253e44:0x2c4b52);
  if(ui.view==2)observatory::header(c,p,false,"昼夜境界","太陽位置から算出　・　Natural Earth / Equal Earth");
  else if(ui.view!=1)observatory::header(c,p,false,"地球観測",available?"世界の掲載観測　・　NASA EONET　・　取得 "+timeText(s.meta.fetchedAt):"NASA EONET　・　自然現象データ未取得",!available);
  if(ui.view==1){
    observatory::header(c,p,false,"衛星画像","ひまわり　・　赤外輝度画像");
    const auto& sat=s.satellite;
    const bool ok=image&&bytes&&satelliteMetadataValid(sat,now)&&c.mapPng(area.x,area.y,area.w,area.h,image,bytes);
    const auto state=satelliteImageState(sat,now,image&&bytes,ok);
    if(!ok){
      c.rect(area.x,area.y,area.w,area.h,p.soft);
      observatory::label(c,area.x,415,area.w,state==SatelliteImageState::Loading?"画像を取得しています":
        state==SatelliteImageState::Past?"過去の画像":"画像未取得",32,p.muted,true);
    }
    observatory::label(c,840,200,392,"ひまわり",27,p.ink);
    observatory::label(c,840,246,392,sat.japanRegion?"日本周辺":"アジア・西太平洋",21,p.muted);
    observatory::label(c,840,304,392,"観測時刻",18,p.muted);
    observatory::label(c,840,343,392,ok?timeText(sat.observedAt):"未確認",32,ok?p.ink:p.warn);
    observatory::label(c,840,398,392,"取得時刻",18,p.muted);
    observatory::label(c,840,437,392,sat.fetchedAt?timeText(sat.fetchedAt):"未確認",26,p.ink);
    observatory::label(c,840,510,392,"画像状態",18,p.muted);
    if(state!=SatelliteImageState::Current)observatory::label(c,840,552,392,satelliteImageLabel(state),22,p.warn);
    observatory::footer(c,p,false,notificationVisible,sat.attribution[0]?sat.attribution:"NASA GIBS / NASA MSFC SPoRT");
    return;
  }
  world(c,colors,area,dark);
  if(ui.view==2){
    solarOverlay(c,area,now);
    const auto sun=solar::subsolar(now);
    observatory::label(c,840,212,392,"JST",18,p.muted);
    observatory::label(c,840,274,392,timeText(now),54,p.ink);
    observatory::label(c,840,348,392,"太陽直下点",18,p.muted);
    observatory::label(c,840,394,392,sun.valid?number(sun.latitude,1)+"°":"未取得",32,p.ink);
    observatory::label(c,840,438,392,sun.valid?number(sun.longitude,1)+"°":"未取得",32,p.ink);
    c.line({840,476},{1232,476},p.rule,1);
    observatory::label(c,840,516,392,"計算時刻",18,p.muted);
    observatory::label(c,840,554,392,timeText(now,true)+" UTC",24,p.ink);
    observatory::label(c,840,606,392,"太陽中心による境界の概算",17,p.faint);
    observatory::footer(c,p,false,notificationVisible,"Natural Earth　・　Equal Earth　・　太陽中心による昼夜境界の概算");
    return;
  }
  int shown=0;
  for(int i=0;i<s.count&&shown<4;++i){
    const auto& e=s.events[i];
    if(!earthMatch(e,ui.category))continue;
    if(e.latitudeValid&&e.longitudeValid){const auto at=project(area,e.latitude,e.longitude);c.circle(at,8,p.accent);}
    const int y=181+shown*112;
    c.line({840,y-18},{1232,y-18},p.rule,1);
    observatory::label(c,840,y+8,392,e.title,21,p.ink);
    const std::string place=e.latitudeValid&&e.longitudeValid?number(e.latitude,1)+"°　"+number(e.longitude,1)+"°":"位置未取得";
    observatory::label(c,840,y+37,240,place,15,e.latitudeValid&&e.longitudeValid?p.muted:p.warn);
    observatory::label(c,1088,y+37,144,timeText(e.observedAt),15,p.faint,false,true);
    observatory::label(c,840,y+64,392,earthCategories[eventCategory(e.category)],15,p.accent);
    ++shown;
  }
  if(!available||!shown)observatory::label(c,840,252,392,available?"掲載事象なし":"自然現象データ未取得",22,p.warn);
  c.line({48,649},{1232,649},p.rule,1);
  for(int i=0;i<3;++i){
    const auto b=home::columnRect(i,3);
    const int category=earthHomeCategoryAt(s,i);
    if(available&&category>=0)observatory::label(c,b.x,691,b.w-8,earthCategories[category],21,p.accent,true);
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
inline void air(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,bool dark) {
  const auto p=palette(dark);
  heading(c,p,"屋外大気質 / AIR QUALITY","Open-Meteo / CAMS global / モデル予報グリッド（約45 km）");
  const auto place=home::locationFreshness(now,s.locationAt);
  const bool available=airDataFresh(s,now)&&!place.expired;
  const auto current=airCurrent(s,now);
  home::label(c,48,160,350,home::locationTitle(s.location[0]?s.location:"地点未確認",place),29,p.ink);
  c.text(48,213,24,"現在の米国 AQI",p.muted);
  c.text(48,326,100,current.aqiValid?number(current.aqiUs):"--",p.ink);
  home::label(c,48,379,346,current.aqiValid?aqiLabel(std::round(current.aqiUs)):airMissingReason(s,now,place.expired),32,
              current.aqiValid?airHomeColor(std::round(current.aqiUs)):p.muted);
  c.text(48,445,22,current.time?"モデル値 "+timeText(current.time):"モデル時刻未確認",p.muted);
  c.rect(410,130,2,330,p.grid);
  struct Pollutant {const char* label;float value;bool valid;};
  const Pollutant entries[]={{"PM2.5",current.pm25,current.pm25Valid},{"PM10",current.pm10,current.pm10Valid},
    {"オゾン",current.ozone,current.ozoneValid},{"NO2",current.nitrogenDioxide,current.nitrogenDioxideValid},
    {"SO2",current.sulphurDioxide,current.sulphurDioxideValid},{"CO",current.carbonMonoxide,current.carbonMonoxideValid}};
  for(size_t i=0;i<std::size(entries);++i) {
    const int x=48+int(i)*200;
    if(i)c.rect(x-16,518,2,84,p.grid);
    c.text(x,542,24,entries[i].label,p.muted);
    home::label(c,x,595,176,entries[i].valid?number(entries[i].value,1):"--",39,ui.metric==int(i)+1?p.accent:p.ink);
  }
  const char* label=ui.metric==0?"米国 AQI":ui.metric==1?"PM2.5 / ug/m3":"PM10 / ug/m3";
  c.text(450,158,32,label,p.ink);
  c.text(1220,158,22,"実線 過去のモデル値 / 点線 予報",p.muted,true);
  std::array<ChartPoint,scenedata::kAirHours> series{};
  float max=ui.metric==0?50:20;
  if(available) for(size_t i=0;i<s.count;++i) {
    const auto& hour=s.hourly[i];
    series[i]={hour.time,airMetric(hour,ui.metric),airMetricValid(hour,ui.metric),hour.time>now};
    if(series[i].valid)max=std::max(max,series[i].value);
  }
  chart(c,p,{430,180,812,291},series.data(),available?s.count:0,now,0,std::ceil(max/20)*20,p.accent,false,home::hourSeconds,true);
  c.rect(48,494,1176,2,p.grid);
  c.text(48,641,22,"屋外モデル値 / ug/m3　日本の注意喚起基準とは別の米国AQI区分です。",p.muted);
  c.text(48,678,21,place.status,p.accent);
  c.text(1220,678,21,"取得 "+timeText(s.meta.fetchedAt),p.muted,true);
  constexpr const char* labels[]={"米国 AQI","PM2.5","PM10"};
  tabBar(c,p,labels,ui.metric);
}
inline bool touchAir(AirUi& ui,int x,int y) {const int tab=tabAt(x,y,3);if(tab<0)return false;ui.metric=tab;return true;}
inline void airHome(Canvas& c,const scenedata::AirQuality& s,const AirUi&,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Blue,dark);
  const auto place=home::locationFreshness(now,s.locationAt);
  const bool available=airDataFresh(s,now)&&!place.expired;
  const auto current=airCurrent(s,now);
  std::string subtitle="米国 AQI";
  if(current.time)subtitle+=" / モデル値 "+timeText(current.time);
  if(!place.status.empty())subtitle+=" / "+place.status;
  home::label(c,64,87,750,"大気質　"+home::locationTitle(s.location[0]?s.location:"地点未確認",place),36,home::ink);
  home::label(c,64,131,750,subtitle,24,place.warning?home::caution:home::muted);
  const float aqi=std::round(current.aqiUs);
  const Color color=current.aqiValid?airHomeColor(aqi):home::ink;
  const int chartLeft=home::primary(c,current.aqiValid?number(aqi):"--","",370,218,640,color);
  home::label(c,64,455,chartLeft-82,current.aqiValid?aqiLabel(aqi):airMissingReason(s,now,place.expired),38,
              current.aqiValid?color:home::muted);

  const auto start=home::hourStart(now);
  const auto end=start+23*home::hourSeconds;
  home::HourSeries series{};
  if(available)for(size_t i=0;i<s.count;++i) {
    const auto& hour=s.hourly[i];
    if(hour.time>=start&&hour.time<=end)series.add(hour.time,hour.aqiUs,hour.aqiValid);
  }
  if(chartLeft<=home::right-190) {
    const bool currentPoint=series.count>0&&series.points[0].time==start&&series.points[0].valid&&current.aqiValid;
    const bool missing=home::hasMissingHours(series,start,end);
    const char* title=!series.validCount?"AQIの予報":missing?"AQIの予報 / 欠測あり":"AQIの予報 / 24時間";
    home::label(c,chartLeft,178,home::right-chartLeft,title,24,home::ink);
    home::filledHourlyChart(c,chartLeft,series,start,end,home::aqiAxis(series),color,series.maximum,true,currentPoint);
    if(currentPoint)
      home::label(c,chartLeft+50,472,home::right-chartLeft-50,"先頭は現在のモデル値",19);
  }

  home::divider(c);
  const char* labels[]={"PM2.5","PM10","オゾン"};
  const float values[]={current.pm25,current.pm10,current.ozone};
  const bool validity[]={current.pm25Valid,current.pm10Valid,current.ozoneValid};
  for(int i=0;i<3;++i)home::column(c,i,3,labels[i],validity[i]?number(values[i],1):"--",
                                   validity[i]?"ug/m3":"未取得");
  home::footer(c,"Open-Meteo / CAMS Global / "+(s.meta.fetchedAt>0?"取得 "+timeText(s.meta.fetchedAt):"データ未取得"),
               notificationVisible);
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
  c.rect(390,132,2,523,p.grid);
  c.text(48,168,25,"Kp 過去48時間・予報",p.ink);
  c.text(48,258,64,kp?number(s.kp.value,1):"--",kp&&s.kp.value>=5?home::caution:p.accent);
  c.text(48,308,21,kp?kpKind(s.kp.kind):"未取得",p.ink);
  c.text(48,345,18,observedText(now,s.kp.time,s.kp.kind==scenedata::KpKind::Observed?14400:5400),p.muted);
  spaceKpChart(c,p,s,{414,148,824,224},now);
  c.text(48,438,25,"GOES X線 / 0.1-0.8 nm",p.ink);
  home::label(c,48,530,320,xray?s.xrayClass:"--",54,home::caution);
  c.text(48,570,xray?21:20,xray?"相当クラス":"未取得",p.ink);
  c.text(48,606,18,observedText(now,s.xrayAt,3600),p.muted);
  spaceXrayChart(c,p,s,{414,414,824,224},now);
  c.text(414,670,19,"Kp 実線 観測・推定 / 点線 予報　　X線 W/m2 / 発表フレアとは区別",p.muted);
}
inline void spaceSolarDetail(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  const bool xray=s.xrayValid&&within(now,s.xrayAt,300);
  const bool wind=s.solarWindValid&&within(now,s.solarWindAt,3600);
  c.rect(390,132,2,523,p.grid);
  c.text(48,172,25,"GOES X線 / 0.1-0.8 nm",p.ink);
  home::label(c,48,278,320,xray?s.xrayClass:"--",70,xray?home::caution:p.muted);
  c.text(48,324,20,xray?"長波長X線の相当クラス":"現況未確認",p.muted);
  c.text(48,361,19,observedText(now,s.xrayAt,300),p.muted);
  c.text(48,456,25,"太陽風速度",p.ink);
  home::metric(c,wind?number(s.solarWindSpeed):"--","km/s",48,535,314,52,wind?p.ink:p.muted);
  c.text(48,592,19,observedText(now,s.solarWindAt,3600),p.muted);
  c.text(414,174,25,"GOES X線 / 過去24時間",p.ink);
  spaceXrayChart(c,p,s,{414,190,824,380},now);
  c.text(414,615,19,"X線強度（W/m2・対数軸） / 観測のみ",p.muted);
  home::label(c,414,650,790,"電波障害の公式発表は「速報」「履歴」で確認できます",19,p.muted);
}
inline void spaceGeomagneticDetail(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  const bool observed=s.kp.kind==scenedata::KpKind::Observed;
  const int64_t kpAge=observed?14400:5400;
  const bool kp=s.kp.valid&&(observed||s.kp.kind==scenedata::KpKind::Estimated)&&within(now,s.kp.time,kpAge);
  const bool magneticFresh=within(now,s.magneticAt,3600);
  c.rect(390,132,2,523,p.grid);
  c.text(48,172,25,"地磁気活動",p.ink);
  home::metric(c,kp?number(s.kp.value,1):"--","Kp",48,278,318,70,kp?p.ink:p.muted);
  c.text(48,324,20,kp?kpKind(s.kp.kind):"現況未確認",p.muted);
  c.text(48,361,19,observedText(now,s.kp.time,kpAge),p.muted);
  c.text(48,456,25,"惑星間磁場",p.ink);
  c.text(48,510,24,std::string("Bz  ")+(magneticFresh&&s.magneticBzValid?number(s.magneticBz,1)+" nT":"未取得"),p.ink);
  c.text(48,548,24,std::string("Bt  ")+(magneticFresh&&s.magneticBtValid?number(s.magneticBt,1)+" nT":"未取得"),p.ink);
  c.text(48,592,19,observedText(now,s.magneticAt,3600),p.muted);
  c.text(414,174,25,"Kp / 過去48時間・予報",p.ink);
  spaceKpChart(c,p,s,{414,190,824,380},now);
  c.text(414,615,19,"実線 観測・推定 / 点線 予報",p.muted);
  home::label(c,414,650,790,"磁気嵐の公式発表は「速報」「履歴」で確認できます",19,p.muted);
}
inline void spaceRadiationDetail(Canvas& c,const Palette& p,const scenedata::SpaceWeather& space,
                                 const spacealert::Snapshot& snapshot,
                                 spacealert::Coverage coverage,int64_t now) {
  c.rect(390,132,2,523,p.grid);
  c.text(48,172,25,"陽子フラックス",p.ink);
  const bool protonCurrent=space.meta.available&&!space.meta.stale&&space.protonValid&&space.protonObservedAt>0&&
      space.protonObservedAt<=now&&now-space.protonObservedAt<=1200;
  const bool protonKnown=space.protonValid&&space.protonObservedAt>0&&space.protonObservedAt<=now;
  home::metric(c,protonKnown?number(space.protonPfu,1):"--","PFU",48,278,318,70,protonCurrent?p.ink:p.muted);
  c.text(48,324,20,protonCurrent?">=10 MeV / NOAA 観測":">=10 MeV / 現況未確認",p.muted);
  c.text(48,365,19,protonKnown?observedText(now,space.protonObservedAt,1200):"観測時刻未取得",p.muted);
  c.text(48,420,20,"過去24時間 / 対数表示",p.ink);
  constexpr int left=54,right=350,top=444,bottom=565;
  c.line({left,top},{right,top},p.grid,1);c.line({left,bottom},{right,bottom},p.grid,1);
  c.text(left,top-4,15,"100k",p.muted);c.text(left,bottom-4,15,"0.01",p.muted);
  bool plotted=false;Point previous{};int64_t previousAt=0;
  for(size_t i=0;i<space.protonHistoryCount&&i<scenedata::kProtonSeries;++i){
    const auto& point=space.protonHistory[i];
    if(!point.valid||point.pfu<=0||point.at<now-24*3600||point.at>now){previousAt=0;continue;}
    const double x=left+std::clamp(double(point.at-(now-24*3600))/86400.0,0.0,1.0)*(right-left);
    const double y=bottom-std::clamp((std::log10(double(point.pfu))+2.0)/7.0,0.0,1.0)*(bottom-top);
    const Point current{int(std::lround(x)),int(std::lround(y))};
    if(previousAt&&point.at>previousAt&&point.at-previousAt<=3600)c.line(previous,current,p.accent,2);
    c.circle(current,2,p.accent);previous=current;previousAt=point.at;plotted=true;
  }
  if(!plotted)c.text(100,510,18,"観測履歴未取得",p.muted);
  home::label(c,48,610,312,"ひまわりSEDAは「国内電離圏」",18,p.muted);
  c.text(414,169,25,"放射線嵐 / 速報・履歴",p.ink);
  const auto context=coverage!=spacealert::Coverage::Disabled&&!within(now,snapshot.snapshotAt,180)
      ?spacealert::Coverage::Unknown:coverage;
  c.text(414,202,19,spacealert::render::coverageLabel(context),p.muted);
  int count=0;
  const auto append=[&](const spacealert::Event& e){
    if(count>=3||std::strcmp(e.family,"radiation"))return;
    if(count==0)c.text(414,230,17,"最後に受信した発表・観測判定",p.muted);
    spacealert::render::eventCard(c,p,e,414,242+count*128,792);
    ++count;
  };
  if(snapshot.valid&&context!=spacealert::Coverage::Disabled){
    if(context==spacealert::Coverage::Fresh||context==spacealert::Coverage::Partial)
      for(size_t i=0;i<snapshot.activeCount;++i)append(snapshot.active[i]);
    for(size_t i=snapshot.recentCount;i>0;--i)append(snapshot.recent[i-1]);
  }
  if(!count)c.text(414,300,22,"表示できる記録がありません",p.muted);
  if(snapshot.revision)c.text(414,653,17,"速報最終取得 "+observedText(now,snapshot.snapshotAt,180),p.muted);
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
  c.rect(390,132,2,523,p.grid);
  c.text(48,168,27,"OVATION 予測確率",p.ink);
  c.text(48,270,66,maximum>=0?std::to_string(maximum)+"%":"--",maximum>=50?home::normal:p.accent);
  c.text(48,320,20,maximum>=0?"モデル格子の最大値":"予測データなし",p.ink);
  c.text(48,366,18,"モデル時刻",p.muted);
  c.text(48,400,19,observedText(now,s.auroraAt,5400),p.muted);
  c.text(48,468,18,"地上での可視性を保証しません",p.muted);
  c.text(620,166,25,"北極",p.ink,false,true);
  c.text(1050,166,25,"南極",p.ink,false,true);
  polar(c,p,s,{620,376},165,true,now);
  polar(c,p,s,{1050,376},165,false,now);
  for(int i=0;i<4;++i) {const int x=550+i*145;c.rect(x,585,32,18,auroraColor(i==0?1:i*25));c.text(x+40,602,18,i==0?"1-24":i==1?"25-49":i==2?"50-74":"75-100",p.muted);}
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
  tabBar(c,p,labels,ui.view);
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
