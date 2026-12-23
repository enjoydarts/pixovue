#pragma once

#include "SceneData.hpp"
#include "InfraWorldData.hpp"
#include "DisasterMap.hpp"
#include "SolarTerminator.hpp"
#include "EqualEarthProjection.hpp"
#include "SmoothFont.hpp"
#include "render.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace pixovue::scenerender {
struct EarthUi { int view = 0, category = 0, selected = -1, page = 0; };
struct AirUi { int metric = 0; };
struct SpaceUi { int view = 0; };

struct Palette {
  Color background, panel, ink, muted, accent, grid, sea, land;
};
inline Palette palette(bool dark) {
  // The established Ambient/Indoor/Infrastructure scenes retain a subdued
  // navy surface during daytime, including the automatic/light theme.
  if (dark) return {rgb(0x101923), rgb(0x182835), rgb(0xeaf5fe), rgb(0xb1c3d2),
                    rgb(0x73e2bf), rgb(0x354959), rgb(0x132a3d), rgb(0x345265)};
  return {rgb(0x152a39), rgb(0x203949), rgb(0xe4edf5), rgb(0xb1c3d2),
          rgb(0x73e2bf), rgb(0x344b5c), rgb(0x142d3e), rgb(0x3b5b6a)};
}
struct Rect {
  int x, y, w, h;
  bool contains(int px, int py) const { return px >= x && px < x+w && py >= y && py < y+h; }
};
inline constexpr Rect earthMap{32, 142, 824, 412};
inline constexpr Rect solarMap{32, 135, 1000, 500};
inline constexpr Rect tabs{32, 704, 1216, 44};

inline Rect rowButton(Rect row,int index,int count,int gap=6) {
  if(count<=0||index<0||index>=count)return {row.x,row.y,0,row.h};
  gap=std::max(0,gap);
  const int buttonSpace=std::max(0,row.w-gap*(count-1));
  const int base=buttonSpace/count,remainder=buttonSpace%count;
  const int x=row.x+index*(base+gap)+std::min(index,remainder);
  return {x,row.y,base+(index<remainder?1:0),row.h};
}
inline int rowButtonAt(Rect row,int x,int y,int count,int gap=6) {
  for(int index=0;index<count;++index)if(rowButton(row,index,count,gap).contains(x,y))return index;
  return -1;
}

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
inline void heading(Canvas& c, const Palette& p, const char* title, const char* subtitle) {
  c.fill(p.background);
  c.text(32, 51, 36, title, p.ink);
  c.text(32, 86, 20, subtitle, p.muted);
}
struct FittedText {std::string value;int size=22;};
inline size_t utf8ScalarLength(unsigned char lead){return lead<0x80?1:lead<0xe0?2:lead<0xf0?3:4;}
inline int conservativeTextAdvance(std::string_view value,int size){
  int advance=0;
  for(size_t at=0;at<value.size();){const auto lead=static_cast<unsigned char>(value[at]);const size_t bytes=std::min(utf8ScalarLength(lead),value.size()-at);
    advance+=bytes==1?size:bytes==4?size*2:size;at+=bytes;}
  return advance;
}
inline FittedText fitText(std::string_view label,int width,int preferred=22,int minimum=16,int horizontalPadding=20) {
  const int available=std::max(0,width-horizontalPadding);
  for(int size=preferred;size>=minimum;--size){
    const auto metrics=aa::SmoothFont::measureScaled(label,size,aa::SmoothFont::kUiSize);
    if(metrics.complete&&metrics.advance<=available)return {std::string(label),size};
    if(!metrics.complete&&conservativeTextAdvance(label,size)<=available)return {std::string(label),size};
  }
  constexpr std::string_view ellipsis="…";
  std::string fitted;int used=0;const int ellipsisWidth=aa::SmoothFont::measureScaled(ellipsis,minimum,aa::SmoothFont::kUiSize).advance;
  for(size_t at=0;at<label.size();){const auto lead=static_cast<unsigned char>(label[at]);const size_t bytes=std::min(utf8ScalarLength(lead),label.size()-at);
    const auto next=label.substr(at,bytes);const auto nextMetrics=aa::SmoothFont::measureScaled(next,minimum,aa::SmoothFont::kUiSize);
    const int width=nextMetrics.complete?nextMetrics.advance:conservativeTextAdvance(next,minimum);
    if(used+width+ellipsisWidth>available)break;
    fitted.append(next);used+=width;at+=bytes;
  }
  if(!label.empty()&&fitted.size()<label.size()&&ellipsisWidth<=available)fitted+=ellipsis;
  return {std::move(fitted),minimum};
}
inline void button(Canvas& c, const Palette& p, Rect b, const char* label, bool selected) {
  c.rect(b.x, b.y, b.w, b.h, selected ? p.accent : p.grid);
  const auto fitted=fitText(label,b.w);
  c.text(b.x+b.w/2, b.y+b.h/2+fitted.size/3, fitted.size, fitted.value, selected ? rgb(0x10252b) : p.ink, false, true);
}
template <size_t N>
inline void tabBar(Canvas& c, const Palette& p, const char* const (&labels)[N], int selected) {
  for (size_t i = 0; i < N; ++i)
    button(c,p,rowButton(tabs,int(i),int(N)), labels[i], int(i)==selected);
}
inline int tabAt(int x,int y,int count) {
  return rowButtonAt(tabs,x,y,count);
}
inline Point project(Rect map, double latitude, double longitude) {
  const equalearth::Viewport view(map.w,map.h);
  const auto row=equalearth::atLatitude(latitude);
  return {map.x+int(std::lround(view.x(row,longitude))),map.y+int(std::lround(view.y(row)))};
}
inline void world(Canvas& c, const Palette& p, Rect map, bool dark) {
  const uint64_t key = 0x4551454152544800ULL ^ uint64_t(dark);
  if (c.restoreCachedRegion(key,map.x,map.y,map.w,map.h)) return;
  c.rect(map.x,map.y,map.w,map.h,p.background);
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
  c.rect(1052,135,196,500,p.panel);
  c.text(1070,178,25,"太陽直下点",p.ink);
  c.text(1070,221,23,number(sun.latitude,1)+"° 緯度",p.ink);
  c.text(1070,257,23,number(sun.longitude,1)+"° 経度",p.ink);
  c.text(1070,321,20,"明部 昼",p.muted);
  c.text(1070,355,20,"暗部 夜",p.muted);
  c.text(1070,555,17,"計算時刻",p.muted);
  c.text(1070,583,17,timeText(now,true),p.ink);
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
inline void earthEvents(Canvas& c,const Palette& p,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark) {
  world(c,p,earthMap,dark);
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
  c.rect(880,142,368,412,p.panel);
  c.text(900,176,26,"最新の自然現象",p.ink);
  const int first=std::min(std::max(0,ui.page)*4,std::max(0,(matches-1)/4*4));
  for(int row=0;row<4&&first+row<matches;++row) {
    const int y=211+row*65,index=matching[first+row];
    const auto& item=s.events[index];
    if(index==ui.selected) c.rect(890,y-24,348,60,p.grid);
    c.rect(900,y-19,5,49,eventColor(eventCategory(item.category)));
    c.text(915,y,19,earthCategories[eventCategory(item.category)],p.muted);
    paragraph(c,915,y+22,19,315,1,item.title,p.ink);
  }
  if(matches==0) c.text(900,231,22,available?"該当イベントなし":"データなし",p.muted);
  c.text(900,510,18,std::to_string(matches?first+1:0)+"-"+std::to_string(std::min(first+4,matches))+" / "+std::to_string(matches),p.muted);
  if(matches>4) button(c,p,{1100,478,130,58},"次へ",false);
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
  if(available&&ui.selected>=0&&ui.selected<s.count) {
    const auto& item=s.events[ui.selected];
    c.rect(880,567,368,100,p.panel);
    paragraph(c,895,594,20,340,1,item.title,p.ink);
    c.text(895,624,17,"事象観測 "+timeText(item.observedAt),p.muted);
    if(item.latitudeValid&&item.longitudeValid) c.text(895,653,16,number(item.latitude,1)+"°, "+number(item.longitude,1)+"° / 代表地点",p.muted);
  }
  const std::string freshness=available?(now-s.meta.fetchedAt>7200||s.meta.stale?"過去の取得":"取得済"):"未取得";
  c.text(32,685,18,"NASA EONET / "+freshness+" "+timeText(s.meta.fetchedAt)+(s.truncated?" / 部分データ":""),p.accent);
}
inline void satellite(Canvas& c,const Palette& p,const scenedata::Satellite& sat,int64_t now,const uint8_t* image,size_t bytes) {
  c.rect(32,128,620,565,p.panel);
  const bool valid=sat.available&&sat.observedAt>0&&sat.observedAt<=now&&now-sat.observedAt<=43200&&(!sat.expiresAt||now<=sat.expiresAt);
  if(!valid||!image||!bytes||!c.mapPng(86,146,512,512,image,bytes)) {
    c.rect(86,146,512,512,p.sea);
    c.text(342,390,30,valid?"画像を取得中":"衛星画像未取得",p.ink,false,true);
    c.text(342,432,19,"自然現象・昼夜境界は表示できます",p.muted,false,true);
  }
  c.rect(680,128,568,565,p.panel);
  c.text(710,176,29,"静止気象衛星",p.ink);
  c.text(710,222,38,"ひまわり / 赤外",p.ink);
  c.text(710,265,22,"アジア・西太平洋  /  部分域",p.muted);
  c.text(710,322,21,"観測時刻",p.muted);
  c.text(710,356,28,timeText(sat.observedAt),p.ink);
  c.text(710,410,22,valid?(now-sat.observedAt>5400?"過去の画像":"画像取得済"):"利用不能",p.accent);
  c.text(710,455,20,"赤外輝度画像 / 可視カラーではありません",p.muted);
  paragraph(c,710,520,19,500,3,sat.attribution[0]?sat.attribution:"NASA GIBS / NASA MSFC SPoRT",p.muted);
}
inline void earth(Canvas& c,const scenedata::Earth& s,const EarthUi& ui,int64_t now,bool dark,const uint8_t* image=nullptr,size_t bytes=0) {
  const auto p=palette(dark);
  heading(c,p,"地球観測 / EARTH MONITOR","自然現象・静止衛星・太陽による昼夜境界");
  if(ui.view==1) satellite(c,p,s.satellite,now,image,bytes);
  else if(ui.view==2) dayNight(c,p,now,dark);
  else earthEvents(c,p,s,ui,now,dark);
  constexpr const char* labels[]={"自然現象","衛星画像","昼夜境界"};
  tabBar(c,p,labels,ui.view);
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
  if(Rect{1100,478,130,58}.contains(x,y)&&count>4) {ui.page=(ui.page+1)%((count+3)/4);return true;}
  if(Rect{880,187,368,260}.contains(x,y)) {
    const int index=ui.page*4+(y-187)/65;
    if(index<count){ui.selected=matches[index];return true;}
  }
  if(earthMap.contains(x,y)) {
    int nearest=-1,distance=18*18;
    for(int i=0;i<count;++i) {
      const auto& item=s.events[matches[i]];
      if(!item.latitudeValid||!item.longitudeValid) continue;
      const auto at=project(earthMap,item.latitude,item.longitude);
      const int d=(x-at.x)*(x-at.x)+(y-at.y)*(y-at.y);
      if(d<distance){distance=d;nearest=matches[i];}
    }
    if(nearest>=0){ui.selected=nearest;return true;}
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
  c.rect(area.x,area.y,area.w,area.h,p.panel);
  if(maximum<=minimum) maximum=minimum+1;
  int64_t start=0,end=0;
  for(size_t i=0;i<count;++i) if(values[i].time>0) {if(!start||values[i].time<start)start=values[i].time;end=std::max(end,values[i].time);}
  const int x0=area.x+70,x1=area.x+area.w-22,y0=area.y+18,y1=area.y+area.h-44;
  const int ticks=!logarithmic&&minimum==0&&maximum==9?3:4;
  for(int i=0;i<=ticks;++i) {
    const float value=minimum+(maximum-minimum)*i/float(ticks);
    const int y=y1-(y1-y0)*i/ticks;
    c.line({x0,y},{x1,y},p.grid,1);
    c.text(x0-9,y+5,15,logarithmic?"10^"+number(value,1):number(value),p.muted,true);
  }
  if(!start||end<=start) {c.text(area.x+area.w/2,area.y+area.h/2,22,"系列データなし",p.muted,false,true);return;}
  auto xAt=[&](int64_t time){return x0+int(double(time-start)*(x1-x0)/(end-start));};
  if(now>=start&&now<=end) {
    const int x=xAt(now);
    c.line({x,y0},{x,y1},p.muted,2);
    c.text(std::clamp(x,x0+26,x1-26),y0+17,15,"現在",p.muted,false,true);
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
      } else c.line(previous,pt,color,3);
    }
    c.circle(pt,3,color);previous=pt;prior=true;
  }
  c.text(x0,y1+28,15,timeText(start),p.muted);
  c.text(x1,y1+28,15,timeText(end),p.muted,true);
}
inline void air(Canvas& c,const scenedata::AirQuality& s,const AirUi& ui,int64_t now,bool dark) {
  const auto p=palette(dark);
  heading(c,p,"屋外大気質 / AIR QUALITY","Open-Meteo / CAMS global / モデル予報グリッド（約45 km）");
  const bool available=s.meta.available&&s.meta.fetchedAt>0&&now>=s.meta.fetchedAt&&now-s.meta.fetchedAt<=86400;
  const bool current=available&&s.validAt>0&&now>=s.validAt&&now-s.validAt<3600;
  c.rect(32,118,360,542,p.panel);
  paragraph(c,54,157,26,320,1,s.location[0]?s.location:"地域未確認",p.ink);
  c.text(54,198,21,"米国 AQI / US AQI",p.muted);
  c.text(54,302,100,current&&s.aqiValid?number(s.aqiUs):"--",current&&s.aqiValid?aqiColor(s.aqiUs):p.muted);
  c.text(54,340,24,current&&s.aqiValid?aqiLabel(s.aqiUs):"現在値未取得",p.ink);
  if(current&&s.aqiValid) c.rect(54,355,318,5,aqiColor(s.aqiUs));
  struct Pollutant {const char* label;float value;bool valid;};
  const Pollutant entries[]={{"PM2.5",s.pm25,s.pm25Valid},{"PM10",s.pm10,s.pm10Valid},{"O3",s.ozone,s.ozoneValid},
                             {"NO2",s.nitrogenDioxide,s.nitrogenDioxideValid},{"SO2",s.sulphurDioxide,s.sulphurDioxideValid},{"CO",s.carbonMonoxide,s.carbonMonoxideValid}};
  for(size_t i=0;i<std::size(entries);++i) {
    const int y=392+int(i)*40;
    c.text(54,y,22,entries[i].label,p.muted);
    c.text(365,y,22,current&&entries[i].valid?number(entries[i].value,1)+" ug/m3":"--",p.ink,true);
  }
  const char* units=ui.metric==0?"US AQI":"ug/m3";
  const char* label=ui.metric==0?"US AQI":ui.metric==1?"PM2.5":"PM10";
  c.text(420,155,29,std::string(label)+" / モデル系列",p.ink);
  c.text(420,190,20,std::string("単位 ")+units+"　実線: 過去のモデル値 / 点線: 予報",p.muted);
  std::array<ChartPoint,scenedata::kAirHours> series{};
  float max=ui.metric==0?100:20;
  if(available) for(size_t i=0;i<s.count;++i) {
    const auto& hour=s.hourly[i];
    series[i]={hour.time,ui.metric==0?hour.aqiUs:ui.metric==1?hour.pm25:hour.pm10,
               ui.metric==0?hour.aqiValid:ui.metric==1?hour.pm25Valid:hour.pm10Valid,hour.time>now};
    if(series[i].valid) max=std::max(max,series[i].value);
  }
  chart(c,p,{420,210,828,380},series.data(),available?s.count:0,now,0,std::ceil(max/20)*20,p.accent);
  c.text(420,621,20,"予報対象 "+timeText(s.validAt)+" / 取得 "+timeText(s.meta.fetchedAt),p.muted);
  c.text(420,651,18,available?(s.meta.stale||now-s.meta.fetchedAt>10800?"過去の取得値":"発表時刻 "+timeText(s.issuedAt)):"大気質データ未取得",p.accent);
  c.text(32,688,18,"屋外モデル値 / 日本の注意喚起基準とは別のUS AQI区分です。",p.muted);
  constexpr const char* labels[]={"US AQI","PM2.5","PM10"};
  tabBar(c,p,labels,ui.metric);
}
inline bool touchAir(AirUi& ui,int x,int y) {const int tab=tabAt(x,y,3);if(tab<0)return false;ui.metric=tab;return true;}

inline const char* kpKind(scenedata::KpKind kind) {
  switch(kind){case scenedata::KpKind::Observed:return "観測";case scenedata::KpKind::Estimated:return "推定";
    case scenedata::KpKind::Forecast:return "予報";default:return "種別未確認";}
}
inline bool within(int64_t now,int64_t at,int64_t seconds) {return at>0&&now>=at&&now-at<=seconds;}
inline std::string observedText(int64_t now,int64_t at,int64_t stale) {
  return timeText(at)+(within(now,at,stale)?"":" / 古い / 未確認");
}
inline void spaceOverview(Canvas& c,const Palette& p,const scenedata::SpaceWeather& s,int64_t now) {
  c.rect(32,120,320,208,p.panel);
  c.text(53,154,23,"Planetary Kp",p.muted);
  const bool kp=s.kp.valid&&within(now,s.kp.time,43200);
  c.text(53,245,82,kp?number(s.kp.value,1):"--",kp&&s.kp.value>=5?rgb(0xe7a45d):p.ink);
  c.text(53,285,20,kp?kpKind(s.kp.kind):"未取得",p.muted);
  paragraph(c,53,311,15,278,1,observedText(now,s.kp.time,s.kp.kind==scenedata::KpKind::Observed?14400:5400),p.muted);
  c.text(32,365,26,"Kp 過去48時間・予報",p.ink);
  std::array<ChartPoint,2*scenedata::kSpaceSeries> kpSeries{};
  size_t count=0;
  for(size_t i=0;i<s.historyCount;++i) if(s.history[i].time>=now-172800&&s.history[i].time<=now)
    kpSeries[count++]={s.history[i].time,s.history[i].value,s.history[i].valid,false};
  for(size_t i=0;i<s.forecastCount;++i) if(s.forecast[i].time>now)
    kpSeries[count++]={s.forecast[i].time,s.forecast[i].value,s.forecast[i].valid,true};
  chart(c,p,{32,382,628,270},kpSeries.data(),count,now,0,9,p.accent);
  c.rect(372,120,288,208,p.panel);
  c.text(392,155,23,"太陽風速度",p.muted);
  c.text(392,214,44,s.solarWindValid&&within(now,s.solarWindAt,43200)?number(s.solarWindSpeed):"--",p.ink);
  c.text(392,248,20,"km/s",p.muted);
  c.text(392,282,18,observedText(now,s.solarWindAt,3600),p.muted);
  c.rect(680,120,568,208,p.panel);
  c.text(700,155,23,"磁場 / Bt / Bz",p.muted);
  c.text(700,220,42,s.magneticBtValid&&within(now,s.magneticAt,43200)?number(s.magneticBt,1)+" nT":"--",p.ink);
  c.text(980,220,32,s.magneticBzValid&&within(now,s.magneticAt,43200)?number(s.magneticBz,1)+" nT":"Bz --",p.ink);
  c.text(700,282,18,observedText(now,s.magneticAt,3600),p.muted);
  const bool xray=s.xrayValid&&within(now,s.xrayAt,43200);
  c.text(680,365,25,"GOES X線 / 0.1-0.8 nm",p.ink);
  c.text(1248,365,23,xray?std::string("相当クラス ")+s.xrayClass:"未取得",p.accent,true);
  std::array<ChartPoint,24> xrays{};
  size_t xcount=0;
  for(size_t i=0;i<s.xrayHistoryCount;++i) if(within(now,s.xrayHistory[i].time,43200))
    xrays[xcount++]={s.xrayHistory[i].time,s.xrayHistory[i].flux,s.xrayHistory[i].valid,false};
  chart(c,p,{680,382,568,270},xrays.data(),xcount,now,-9,-3,rgb(0xd38e57),true);
  c.text(680,680,17,"W/m2 / "+observedText(now,s.xrayAt,3600)+" / 発表フレアとは区別",p.muted);
  c.text(32,680,18,"実線 観測・推定 / 点線 予報 / NOAA SWPC",p.muted);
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
  heading(c,p,"宇宙天気 / SPACE WEATHER","NOAA SWPC / 地磁気・太陽風・X線・オーロラモデル");
  if(ui.view==1) aurora(c,p,s,now);else spaceOverview(c,p,s,now);
  constexpr const char* labels[]={"Overview","Aurora"};
  tabBar(c,p,labels,ui.view);
}
inline bool touchSpace(SpaceUi& ui,int x,int y){const int tab=tabAt(x,y,2);if(tab<0)return false;ui.view=tab;return true;}

} // namespace pixovue::scenerender
