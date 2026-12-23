#pragma once

#include "SceneData.hpp"
#include "InfraWorldData.hpp"
#include "DisasterMap.hpp"
#include "SolarTerminator.hpp"
#include "EqualEarthProjection.hpp"
#include "SmoothFont.hpp"
#include "UiControls.hpp"
#include "HomeRender.hpp"
#include "render.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace pixovue::scenerender {
struct EarthUi { int view = 0, category = 0, selected = -1, page = 0; };
struct AirUi { int metric = 0; };
struct SpaceUi { int view = 0; };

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
inline constexpr Rect earthMap{32, 142, 824, 412};
inline constexpr Rect solarMap{32, 135, 1000, 500};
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
inline void dayNight(Canvas& c,const Palette& p,int64_t now,bool dark) {
  world(c,p,solarMap,dark);
  const auto sun=solar::subsolar(now);
  if (!sun.valid) {
    c.text(532,380,35,"時刻を確認できません",p.ink,false,true);
    return;
  }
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
  }
  const Point at=project(solarMap,sun.latitude,sun.longitude);
  c.circle(at,11,rgb(0xffe7a0));
  c.circle(at,5,rgb(0xef9648));
  c.rect(1050,142,2,484,p.grid);
  c.text(1070,175,28,"太陽直下点",p.ink);
  c.text(1070,236,22,"緯度",p.muted);
  c.text(1070,284,38,number(sun.latitude,1)+"°",p.ink);
  c.text(1070,340,22,"経度",p.muted);
  c.text(1070,388,38,number(sun.longitude,1)+"°",p.ink);
  c.circle({1080,444},8,rgb(0xffe7a0));
  c.circle({1080,482},8,p.land);
  c.text(1104,452,23,"明部 昼",p.muted);
  c.text(1104,490,23,"暗部 夜",p.muted);
  c.text(1070,555,21,"計算時刻",p.muted);
  home::label(c,1070,590,185,timeText(now,true),21,p.ink);
  c.text(32,670,20,"Natural Earth / Equal Earth / 太陽中心による昼夜境界の概算",p.muted);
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
inline constexpr Rect eventList{880,196,368,240},nextEvents{1090,128,158,56};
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
  if(!available) c.text(444,360,32,"自然現象データ未取得",p.ink,false,true);
  const int first=firstEvent(ui.page,matches);
  int selected=matches?matching[first]:-1;
  for(int i=first;i<std::min(first+eventRows,matches);++i)
    if(matching[i]==ui.selected)selected=ui.selected;
  c.rect(866,128,2,548,p.grid);
  c.text(890,166,25,std::to_string(matches?first+1:0)+"-"+std::to_string(std::min(first+eventRows,matches))+" / "+std::to_string(matches),p.muted);
  if(matches>eventRows)button(c,p,nextEvents,"次へ",false);
  for(int row=0;row<eventRows&&first+row<matches;++row){
    const int y=eventList.y+row*eventList.h/eventRows,index=matching[first+row];
    const auto& item=s.events[index];
    const bool active=index==selected;
    if(active)c.alphaRect(eventList.x,y,eventList.w,76,p.accent,32);
    eventMarker(c,{905,y+37},eventCategory(item.category),active,p);
    home::label(c,932,y+32,304,earthCategories[eventCategory(item.category)],25,active?p.accent:p.ink);
    home::label(c,932,y+62,304,timeText(item.observedAt),21,active?p.ink:p.muted);
  }
  if(matches==0)c.text(890,240,25,available?"該当イベントなし":"データなし",p.muted);
  if(selected>=0){
    const auto& item=s.events[selected];
    c.rect(890,455,350,2,p.grid);
    paragraph(c,890,503,29,350,3,item.title,p.ink);
    if(item.latitudeValid&&item.longitudeValid){
      eventMarker(c,project(earthMap,item.latitude,item.longitude),eventCategory(item.category),true,p);
      c.text(890,636,21,"代表地点",p.muted);
      c.text(890,674,28,number(item.latitude,2)+"°, "+number(item.longitude,2)+"°",p.ink);
    }
  }
  std::array<unsigned,6> counts{};
  if(available) {
    if(s.categoryCount) for(size_t i=0;i<s.categoryCount;++i) counts[eventCategory(s.categories[i].category)]+=s.categories[i].count;
    else for(size_t i=0;i<s.count;++i) ++counts[eventCategory(s.events[i].category)];
    counts[0]=s.total;
  }
  for(int i=0;i<6;++i) {
    const Rect b=rowButton({32,567,816,48},i,6);
    const std::string label=std::string(earthCategories[i])+" "+std::to_string(counts[i]);
    button(c,p,b,label.c_str(),i==ui.category);
  }
  c.text(32,648,18,"EONET上の公開事象 / 全世界の災害を網羅するものではありません",p.muted);
  const std::string freshness=available?(now-s.meta.fetchedAt>7200||s.meta.stale?"過去の取得":"取得済"):"未取得";
  c.text(32,685,18,"NASA EONET / "+freshness+" "+timeText(s.meta.fetchedAt)+(s.truncated?" / 部分データ":""),p.accent);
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
inline void satellite(Canvas& c,const Palette& p,const scenedata::Satellite& sat,int64_t now,const uint8_t* image,size_t bytes) {
  c.rect(656,148,2,510,p.grid);
  const bool imageAvailable=image&&bytes;
  const bool imageDisplayed=satelliteMetadataValid(sat,now)&&imageAvailable&&c.mapPng(86,146,512,512,image,bytes);
  const auto state=satelliteImageState(sat,now,imageAvailable,imageDisplayed);
  if(state!=SatelliteImageState::Current&&state!=SatelliteImageState::Past) {
    c.rect(86,146,512,512,p.sea);
    c.text(342,390,30,satelliteImageLabel(state),p.ink,false,true);
    c.text(342,432,19,"自然現象・昼夜境界は表示できます",p.muted,false,true);
  }

  c.text(710,176,24,"静止気象衛星",p.ink);
  c.text(710,240,48,"ひまわり / 赤外",p.ink);
  c.text(710,289,25,"アジア・西太平洋  /  部分域",p.muted);
  c.text(710,369,23,"観測時刻",p.muted);
  c.text(710,429,48,timeText(sat.observedAt),p.ink);
  c.text(710,476,28,satelliteImageLabel(state),state==SatelliteImageState::Current?p.accent:p.muted);
  c.text(710,540,23,"赤外輝度画像 / 可視カラーではありません",p.muted);
  paragraph(c,710,592,22,500,3,sat.attribution[0]?sat.attribution:"NASA GIBS / NASA MSFC SPoRT",p.muted);
}
inline void earth(Canvas& c,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark,const uint8_t* image=nullptr,size_t bytes=0) {
  const auto p=palette(dark);
  heading(c,p,"地球観測 / EARTH MONITOR","自然現象・静止衛星・太陽による昼夜境界",home::Tone::Green);
  if(ui.view==1) satellite(c,p,s.satellite,now,image,bytes);
  else if(ui.view==2) dayNight(c,p,now,dark);
  else earthEvents(c,p,s,ui,now,dark);
  constexpr const char* labels[]={"自然現象","衛星画像","昼夜境界"};
  tabBar(c,p,labels,ui.view);
}
inline int earthHomeCategoryAt(const scenedata::Earth& data,int column){
  if(column<0||column>=3||!data.meta.available)return -1;
  std::array<int,6> counts{};
  if(data.categoryCount)for(size_t i=0;i<data.categoryCount;++i)counts[eventCategory(data.categories[i].category)]+=data.categories[i].count;
  else for(size_t i=0;i<data.count;++i)++counts[eventCategory(data.events[i].category)];
  counts[0]=data.total;int n=0;for(int category=0;category<6;++category)if(counts[category]){if(n++==column)return category;}
  return -1;
}
inline constexpr Rect earthHomeMap{480,110,736,368};
inline void earthHome(Canvas& c,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark,const uint8_t* image=nullptr,size_t bytes=0,bool notificationVisible=false){
  home::background(c,home::Tone::Green,dark);const bool available=earthDataVisible(s,now);
  home::header(c,"地球観測","自然現象・衛星画像・昼夜境界");
  const auto area=ui.view==1?Rect{798,108,376,376}:earthHomeMap;
  auto colors=palette(dark);
  colors.sea=rgb(dark?0x10262f:0x15323c);
  colors.land=rgb(dark?0x436761:0x59857d);
  colors.grid=rgb(dark?0x253e44:0x2c4b52);
  if(ui.view!=1)world(c,colors,area,dark,true);
  if(ui.view==1){const bool ok=image&&bytes&&satelliteMetadataValid(s.satellite,now)&&c.mapPng(area.x,area.y,area.w,area.h,image,bytes);
    home::label(c,64,280,620,"衛星画像",64,home::ink);
    if(ok)home::label(c,64,366,620,timeText(s.satellite.observedAt),32);
    home::label(c,64,434,620,std::string("衛星画像 / ")+satelliteImageLabel(satelliteImageState(s.satellite,now,image&&bytes,ok)),23,ok?home::normal:home::muted);
  }else if(ui.view==2){
    home::label(c,64,280,384,"昼夜境界",64,home::ink);
    home::label(c,64,366,384,timeText(now),32);
    home::label(c,64,434,384,"昼夜境界 / 太陽位置から計算",24,home::muted);
    const auto sun=solar::subsolar(now);
    if(sun.valid){const equalearth::Viewport view(area.w,area.h);const double declination=sun.latitude*solar::radians;
      for(int sign:{-1,1}){Point previous{};bool prior=false;for(int lat=-88;lat<=88;lat+=2){const double latitude=lat*solar::radians,den=std::cos(latitude)*std::cos(declination);if(std::abs(den)<1e-6){prior=false;continue;}const double q=-std::sin(latitude)*std::sin(declination)/den;if(std::abs(q)>1){prior=false;continue;}const double hour=std::acos(std::clamp(q,-1.0,1.0))/solar::radians;const double longitude=std::clamp(sun.longitude+sign*hour,-180.0,180.0);const auto row=equalearth::atLatitude(lat);Point at{area.x+int(std::lround(view.x(row,longitude))),area.y+int(std::lround(view.y(row)))};if(prior)c.line(previous,at,home::caution,2);previous=at;prior=true;}}
      c.circle(project(area,sun.latitude,sun.longitude),6,rgb(0xffe7a0));
    }
  }
  else{
    int index=ui.selected;
    if(index<0 || index>=s.count || !earthMatch(s.events[index],ui.category)) {
      index=-1;
      for(int i=0;i<s.count;++i)if(earthMatch(s.events[i],ui.category)){index=i;break;}
    }
    if(available && index>=0) {
      // Paint the selected marker last so nearby incidents cannot hide it.
      for(int pass=0;pass<2;++pass)for(int i=0;i<s.count;++i){
        const auto& e=s.events[i];
        if((i==index)!=(pass==1)||!earthMatch(e,ui.category)||!e.latitudeValid||!e.longitudeValid)continue;
        const auto at=project(area,e.latitude,e.longitude);
        c.circle(at,i==index?16:11,colors.sea);
        eventMarker(c,at,eventCategory(e.category),i==index,colors);
      }
      const auto& event=s.events[index];
      paragraph(c,64,218,38,384,3,event.title,home::ink);
      home::label(c,64,390,384,earthCategories[eventCategory(event.category)],36,home::caution);
      home::label(c,64,446,384,timeText(event.observedAt),25);
    } else home::label(c,64,320,384,available?"該当する事象なし":"自然現象データ未取得",40);
  }
  home::divider(c);for(int col=0;col<3;++col){const int category=available?earthHomeCategoryAt(s,col):-1;if(category<0)continue;unsigned count=category==0?s.total:0;
    if(category&&s.categoryCount){for(size_t i=0;i<s.categoryCount;++i)if(eventCategory(s.categories[i].category)==category)count+=s.categories[i].count;}
    else if(category){for(size_t i=0;i<s.count;++i)if(eventCategory(s.events[i].category)==category)++count;}
    home::column(c,col,3,earthCategories[category],std::to_string(count),"公開事象",home::ink);
  }
  if(ui.view==1 && s.satellite.attribution[0])home::footer(c,s.satellite.attribution,notificationVisible);
  else home::footer(c,std::string("NASA EONET / ")+(available?"取得 "+timeText(s.meta.fetchedAt):"自然現象データ未取得"),notificationVisible);
}
inline bool touchEarth(const scenedata::Earth& s,EarthUi& ui,int x,int y) {
  if(const int tab=tabAt(x,y,3);tab>=0) {ui.view=tab;return true;}
  if(ui.view!=0) return false;
  if(const int category=rowButtonAt({32,567,816,48},x,y,6);category>=0) {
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
                  float minimum,float maximum,Color color,bool logarithmic=false) {
  if(maximum<=minimum) maximum=minimum+1;
  int64_t start=0,end=0;
  for(size_t i=0;i<count;++i) if(values[i].time>0) {if(!start||values[i].time<start)start=values[i].time;end=std::max(end,values[i].time);}
  const int x0=area.x+(logarithmic?100:70),x1=area.x+area.w-22,y0=area.y+18,y1=area.y+area.h-44;
  const int ticks=!logarithmic&&minimum==0&&maximum==9?3:4;
  for(int i=0;i<=ticks;++i) {
    const float value=minimum+(maximum-minimum)*i/float(ticks);
    const int y=y1-(y1-y0)*i/ticks;
    c.line({x0,y},{x1,y},p.grid,1);
    c.text(x0-9,y+7,20,logarithmic?"10^"+number(value,1):number(value),p.muted,true);
  }
  if(!start||end<=start) {c.text(area.x+area.w/2,area.y+area.h/2,22,"系列データなし",p.muted,false,true);return;}
  auto xAt=[&](int64_t time){return x0+int(double(time-start)*(x1-x0)/(end-start));};
  if(now>=start&&now<=end) {
    const int x=xAt(now);
    c.line({x,y0+24},{x,y1},p.muted,2);
    c.text(std::clamp(x,x0+26,x1-26),y0+19,20,"現在",p.ink,false,true);
  }
  Point previous{};bool prior=false;
  for(size_t i=0;i<count;++i) {
    const auto& row=values[i];
    if(!row.valid||!std::isfinite(row.value)||(logarithmic&&row.value<=0)) {prior=false;continue;}
    const float value=logarithmic?std::log10(row.value):row.value;
    const Point pt{xAt(row.time),y1-int((y1-y0)*std::clamp((value-minimum)/(maximum-minimum),0.0f,1.0f))};
    if(prior) {
      if(row.forecast) {
        const float length=std::hypot(float(pt.x-previous.x),float(pt.y-previous.y));
        const auto at=[&](float t){return Point{previous.x+int((pt.x-previous.x)*t),previous.y+int((pt.y-previous.y)*t)};};
        for(float d=0;d<length;d+=12) c.line(at(d/length),at(std::min(1.0f,(d+7)/length)),color,2);
      } else c.line(previous,pt,color,4);
    }
    c.circle(pt,4,color);previous=pt;prior=true;
  }
  c.text(x0,y1+30,20,timeText(start),p.muted);
  c.text(x1,y1+30,20,timeText(end),p.muted,true);
}
inline void air(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,bool dark) {
  const auto p=palette(dark);
  heading(c,p,"屋外大気質 / AIR QUALITY","Open-Meteo / CAMS global / モデル予報グリッド（約45 km）");
  const bool available=s.meta.available&&s.meta.fetchedAt>0&&now>=s.meta.fetchedAt&&now-s.meta.fetchedAt<=86400;
  const bool current=available&&s.validAt>0&&now>=s.validAt&&now-s.validAt<3600;
  home::label(c,48,160,346,s.location[0]?s.location:"地域未確認",29,p.ink);
  c.text(48,213,24,"現在のUS AQI",p.muted);
  c.text(48,326,100,current&&s.aqiValid?number(s.aqiUs):"--",p.ink);
  home::label(c,48,379,346,current&&s.aqiValid?aqiLabel(s.aqiUs):"現在値未取得",32,
              current&&s.aqiValid?mix(aqiColor(s.aqiUs),p.ink,.5f):p.muted);
  c.text(48,445,22,"予報対象 "+timeText(s.validAt),p.muted);
  c.rect(410,130,2,330,p.grid);
  struct Pollutant {const char* label;float value;bool valid;};
  const Pollutant entries[]={{"PM2.5",s.pm25,s.pm25Valid},{"PM10",s.pm10,s.pm10Valid},{"O3",s.ozone,s.ozoneValid},
                             {"NO2",s.nitrogenDioxide,s.nitrogenDioxideValid},{"SO2",s.sulphurDioxide,s.sulphurDioxideValid},{"CO",s.carbonMonoxide,s.carbonMonoxideValid}};
  for(size_t i=0;i<std::size(entries);++i) {
    const int x=48+int(i)*200;
    if(i)c.rect(x-16,518,2,84,p.grid);
    c.text(x,542,24,entries[i].label,p.muted);
    home::label(c,x,595,176,current&&entries[i].valid?number(entries[i].value,1):"--",39,
                ui.metric==int(i)+1?p.accent:p.ink);
  }
  const char* units=ui.metric==0?"US AQI":"ug/m3";
  const char* label=ui.metric==0?"US AQI":ui.metric==1?"PM2.5":"PM10";
  c.text(450,158,32,std::string(label)+(ui.metric?" / "+std::string(units):""),p.ink);
  c.text(1220,158,22,"実線 過去のモデル値 / 点線 予報",p.muted,true);
  std::array<ChartPoint,scenedata::kAirHours> series{};
  float max=ui.metric==0?100:20;
  if(available) for(size_t i=0;i<s.count;++i) {
    const auto& hour=s.hourly[i];
    series[i]={hour.time,ui.metric==0?hour.aqiUs:ui.metric==1?hour.pm25:hour.pm10,
               ui.metric==0?hour.aqiValid:ui.metric==1?hour.pm25Valid:hour.pm10Valid,hour.time>now};
    if(series[i].valid) max=std::max(max,series[i].value);
  }
  chart(c,p,{430,180,812,291},series.data(),available?s.count:0,now,0,std::ceil(max/20)*20,p.accent);
  c.rect(48,494,1176,2,p.grid);
  c.text(48,641,22,"屋外モデル値 / ug/m3　日本の注意喚起基準とは別のUS AQI区分です。",p.muted);
  c.text(48,678,21,available?(s.meta.stale||now-s.meta.fetchedAt>10800?"過去の取得値":"発表時刻 "+timeText(s.issuedAt)):"大気質データ未取得",p.accent);
  c.text(1220,678,21,"取得 "+timeText(s.meta.fetchedAt),p.muted,true);
  constexpr const char* labels[]={"US AQI","PM2.5","PM10"};
  tabBar(c,p,labels,ui.metric);
}
inline bool touchAir(AirUi& ui,int x,int y) {const int tab=tabAt(x,y,3);if(tab<0)return false;ui.metric=tab;return true;}
inline void airHome(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Blue,dark);const bool available=s.meta.available&&s.meta.fetchedAt>0&&now>=s.meta.fetchedAt&&now-s.meta.fetchedAt<=86400;
  const bool current=available&&s.validAt>0&&now>=s.validAt&&now-s.validAt<3600;
  (void)ui;
  home::header(c,s.location[0]?s.location:"地域未確認","屋外大気質　米国 AQI");
  const bool valid=current&&s.aqiValid;
  home::metric(c,valid?number(s.aqiUs,0):"--","",64,370,570,218);
  home::label(c,64,460,580,valid?aqiLabel(s.aqiUs):"現在値未取得",46,
              valid?mix(aqiColor(s.aqiUs),home::ink,.5f):home::muted);
  if(!available||s.count<2)home::label(c,64,504,550,"予報データ未取得",21);
  // Decorative airflow ribbon. No time axis, sample points or forecast values.
  for(int i=0;i<=24;++i) {
    const float t=i/24.f;
    const Color color=mix(home::info,home::normal,t);
    Point last{};
    for(int j=0;j<=72;++j) {
      const float u=j/72.f;
      const float curve=(1-u)*(1-u)*(1-u)*(260+136*t)+3*u*(1-u)*(1-u)*(472+90*t)
          +3*u*u*(1-u)*(76+44*t)+u*u*u*(260+132*t);
      const Point pt{587+j*8,int(curve+62*std::sin(u*6.283185f)*t)};
      if(j)c.line(last,pt,mix(rgb(0x1f3853),color,.57f+.4f*std::sin(u*3.14159f)),1);
      last=pt;
    }
  }
  home::divider(c);const char* labels[]={"PM2.5","PM10","O3"};const float values[]={s.pm25,s.pm10,s.ozone};const bool validity[]={s.pm25Valid,s.pm10Valid,s.ozoneValid};
  for(int i=0;i<3;++i)home::column(c,i,3,labels[i],current&&validity[i]?number(values[i],1)+" ug/m3":"未確認");
  home::footer(c,std::string(s.model[0]?s.model:"CAMS global")+" / "+(available?"取得 "+timeText(s.meta.fetchedAt):"データ未取得"),notificationVisible);
}

inline const char* kpKind(scenedata::KpKind kind) {
  switch(kind){case scenedata::KpKind::Observed:return "観測";case scenedata::KpKind::Estimated:return "推定";
    case scenedata::KpKind::Forecast:return "予報";default:return "種別未確認";}
}
inline bool within(int64_t now,int64_t at,int64_t seconds) {return at>0&&now>=at&&now-at<=seconds;}
inline std::string observedText(int64_t now,int64_t at,int64_t stale) {
  return timeText(at)+(within(now,at,stale)?"":" / 古い / 未確認");
}
inline void spaceOverview(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  const bool kp=s.kp.valid&&within(now,s.kp.time,43200);
  const bool xray=s.xrayValid&&within(now,s.xrayAt,43200);
  c.rect(640,132,2,523,p.grid);
  c.text(48,168,32,"Kp 過去48時間・予報",p.ink);
  c.text(48,250,64,kp?number(s.kp.value,1):"--",kp&&s.kp.value>=5?home::caution:p.accent);
  c.text(608,213,25,kp?kpKind(s.kp.kind):"未取得",p.ink,true);
  c.text(608,250,22,observedText(now,s.kp.time,s.kp.kind==scenedata::KpKind::Observed?14400:5400),p.muted,true);
  std::array<ChartPoint,2*scenedata::kSpaceSeries> kpSeries{};
  size_t count=0;
  for(size_t i=0;i<s.historyCount;++i) if(s.history[i].time>=now-172800&&s.history[i].time<=now)
    kpSeries[count++]={s.history[i].time,s.history[i].value,s.history[i].valid,false};
  for(size_t i=0;i<s.forecastCount;++i) if(s.forecast[i].time>now)
    kpSeries[count++]={s.forecast[i].time,s.forecast[i].value,s.forecast[i].valid,true};
  chart(c,p,{32,280,598,318},kpSeries.data(),count,now,0,9,p.accent);
  c.text(674,168,32,"GOES X線 / 0.1-0.8 nm",p.ink);
  home::label(c,674,250,275,xray?s.xrayClass:"--",60,home::caution);
  c.text(1226,213,25,xray?"相当クラス":"未取得",p.ink,true);
  c.text(1226,250,22,observedText(now,s.xrayAt,3600),p.muted,true);
  std::array<ChartPoint,24> xrays{};
  size_t xcount=0;
  for(size_t i=0;i<s.xrayHistoryCount;++i) if(within(now,s.xrayHistory[i].time,43200))
    xrays[xcount++]={s.xrayHistory[i].time,s.xrayHistory[i].flux,s.xrayHistory[i].valid,false};
  chart(c,p,{654,280,594,318},xrays.data(),xcount,now,-9,-3,home::caution,true);
  c.text(674,642,23,"W/m2 / 発表フレアとは区別",p.muted);
  c.text(48,642,23,"実線 観測・推定 / 点線 予報",p.muted);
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
  c.text(340,126,25,"北極",p.ink,false,true);
  c.text(940,126,25,"南極",p.ink,false,true);
  polar(c,p,s,{340,374},226,true,now);
  polar(c,p,s,{940,374},226,false,now);
  if(!s.auroraValid||!within(now,s.auroraAt,43200)) c.text(640,374,27,"予測データなし",p.ink,false,true);
  for(int i=0;i<4;++i) {const int x=400+i*125;c.rect(x,625,32,18,auroraColor(i==0?1:i*25));c.text(x+40,642,18,i==0?"1-24":i==1?"25-49":i==2?"50-74":"75-100",p.muted);}
  c.text(32,680,18,"OVATION オーロラ予測 / % / モデル時刻 "+observedText(now,s.auroraAt,5400),p.muted);
  c.text(1248,680,18,"地上での可視性を保証しません",p.muted,true);
}
inline void space(Canvas& c,const scenedata::SpaceWeather& s,const SpaceUi& ui,int64_t now,bool dark) {
  const auto p=palette(dark);
  heading(c,p,"宇宙天気 / SPACE WEATHER","NOAA SWPC / 地磁気とX線の推移・オーロラモデル");
  if(ui.view==1) aurora(c,p,s,now);else spaceOverview(c,p,s,now);
  constexpr const char* labels[]={"Kp・X線の推移","オーロラ"};
  tabBar(c,p,labels,ui.view);
}
inline void spaceHome(Canvas& c,const scenedata::SpaceWeather& s,const SpaceUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Blue,dark);
  const bool kp=s.kp.valid&&within(now,s.kp.time,43200);home::header(c,"宇宙天気",ui.view==1?"オーロラ予測 / NOAA SWPC":"地磁気・太陽風・X線 / NOAA SWPC");
  home::metric(c,kp?number(s.kp.value,1):"--","Kp",64,370,560,200,kp&&s.kp.value>=5?home::caution:home::ink);
  home::label(c,64,434,560,kp?kpKind(s.kp.kind)+std::string(" / ")+timeText(s.kp.time):"Kp 指数未取得",25,home::muted);
  c.text(744,179,24,"Kp　過去48時間",home::ink);
  // Future estimates have a separate dashed series in the detail chart.
  constexpr int left=744,right=1208,top=210,bottom=408;
  Point previous{};
  int64_t previousAt=0;
  bool plotted=false;
  for(size_t i=0;i<s.historyCount;++i) {
    const auto& item=s.history[i];
    if(!item.valid || !within(now,item.time,172800)) {
      previousAt=0;
      continue;
    }
    const Point at{left+int((item.time-(now-172800))*(right-left)/172800),
                   bottom-int(std::clamp(item.value,0.0f,9.0f)*(bottom-top)/9)};
    if(previousAt && item.time>previousAt && item.time-previousAt<=21600)
      c.line(previous,at,home::info,3);
    c.circle(at,3,home::info);
    previous=at;
    previousAt=item.time;
    plotted=true;
  }
  if(!plotted)home::label(c,left,312,right-left,"Kp 推移データ未取得",26);
  home::divider(c);home::column(c,0,3,"太陽風",s.solarWindValid&&within(now,s.solarWindAt,43200)?number(s.solarWindSpeed,0)+" km/s":"未確認",observedText(now,s.solarWindAt,3600),home::info);
  home::column(c,1,3,"磁場 Bt / Bz",s.magneticBtValid&&within(now,s.magneticAt,43200)?number(s.magneticBt,1)+" nT":"未確認",s.magneticBzValid?"Bz "+number(s.magneticBz,1)+" nT":"Bz 未確認",home::normal);
  home::column(c,2,3,"GOES X線",s.xrayValid&&within(now,s.xrayAt,43200)?s.xrayClass:"未確認",s.xrayValid?"0.1-0.8 nm":"観測未取得",home::caution);
  home::footer(c,"NOAA SWPC / "+observedText(now,s.kp.time,43200),notificationVisible);
}
inline bool touchSpace(SpaceUi& ui,int x,int y){const int tab=tabAt(x,y,2);if(tab<0)return false;ui.view=tab;return true;}

} // namespace pixovue::scenerender
