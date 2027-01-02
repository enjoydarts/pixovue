#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <string>
#include <string_view>

#include "HomeRender.hpp"
#include "SpaceWeatherHomeModel.hpp"
#include "ObservatoryStyle.hpp"

namespace pixovue::spacehome {

inline constexpr home::Rect bodyRegion{0,145,1280,655};
inline constexpr home::Rect primaryTap{48,145,600,300};
inline constexpr home::Rect legacyPrimaryTap{64,145,656,350};
inline constexpr std::array<home::Rect,5> rowRects{{
  {735,145,481,70},{735,215,481,70},{735,285,481,70},{735,355,481,70},{735,425,481,70},
}};
inline constexpr std::array<home::Rect,3> auxiliaryRects{{
  {64,525,384,178},{448,525,384,178},{832,525,384,178},
}};
inline constexpr home::Rect alertsHistoryTap{800,711,416,66};

enum class DetailTarget : uint8_t {
  None, Flare, Radio, Geomagnetic, Radiation, Ionosphere, Wind, Magnetic, Aurora, AlertsHistory,
};

inline constexpr std::array<home::Rect,4> observatoryMetrics{{
  {48,448,268,115},{334,448,268,115},{48,573,268,71},{334,573,268,71},
}};
inline constexpr std::array<home::Rect,3> observatoryOtherRows{{
  {686,602,174,28},{860,602,174,28},{1034,602,176,28},
}};
inline constexpr std::array<home::Rect,3> observatoryNav{{
  {48,649,395,62},{443,649,395,62},{838,649,394,62},
}};

inline DetailTarget detailTarget(Family family) {
  switch(family) {
    case Family::Flare: return DetailTarget::Flare;
    case Family::Geomagnetic: return DetailTarget::Geomagnetic;
    case Family::Radio: return DetailTarget::Radio;
    case Family::Radiation: return DetailTarget::Radiation;
    case Family::Ionosphere: return DetailTarget::Ionosphere;
  }
  return DetailTarget::None;
}

inline DetailTarget detailAt(Family primaryFamily,int x,int y) {
  if(legacyPrimaryTap.contains(x,y)) return detailTarget(primaryFamily);

  constexpr std::array<Family,5> rowFamilies{
    Family::Flare,Family::Geomagnetic,Family::Radio,Family::Radiation,Family::Ionosphere,
  };
  for(size_t row=0;row<rowRects.size();++row) {
    if(rowRects[row].contains(x,y)) return detailTarget(rowFamilies[row]);
  }
  if(auxiliaryRects[0].contains(x,y)) return DetailTarget::Wind;
  if(auxiliaryRects[1].contains(x,y)) return DetailTarget::Magnetic;
  if(alertsHistoryTap.contains(x,y)) return DetailTarget::AlertsHistory;
  return DetailTarget::None;
}

inline DetailTarget detailAt(Family primaryFamily,bool hasPrimary,int x,int y) {
  if(legacyPrimaryTap.contains(x,y)&&!hasPrimary) return DetailTarget::None;
  return detailAt(primaryFamily,x,y);
}

inline DetailTarget detailAt(const Model& model,int x,int y) {
  const bool hasPrimary=model.primary.state!=ValueState::Unknown||model.primary.eventKey[0]!='\0';
  if(primaryTap.contains(x,y))return hasPrimary?detailTarget(model.primary.family):DetailTarget::None;
  for(size_t i=0;i<observatoryMetrics.size();++i)if(observatoryMetrics[i].contains(x,y)){
    if(i==0){for(const auto& row:model.rows)if(row.family==Family::Flare)return row.state==ValueState::Unknown?DetailTarget::None:DetailTarget::Flare;return DetailTarget::None;}
    if(i==1)return model.auxiliary[0].state==ValueState::Unknown?DetailTarget::None:DetailTarget::Wind;
    if(i==2)return model.auxiliary[1].state==ValueState::Unknown?DetailTarget::None:DetailTarget::Magnetic;
    return model.auxiliary[2].state==ValueState::Unknown?DetailTarget::None:DetailTarget::Radiation;
  }
  constexpr std::array<Family,3> otherFamilies{Family::Radio,Family::Geomagnetic,Family::Ionosphere};
  for(size_t i=0;i<observatoryOtherRows.size();++i)if(observatoryOtherRows[i].contains(x,y)){
    for(const auto& row:model.rows)if(row.family==otherFamilies[i])return row.state==ValueState::Unknown?DetailTarget::None:detailTarget(row.family);
  }
  if(observatoryNav[0].contains(x,y))return hasPrimary?detailTarget(model.primary.family):DetailTarget::None;
  if(observatoryNav[1].contains(x,y))return DetailTarget::Aurora;
  if(observatoryNav[2].contains(x,y))return DetailTarget::AlertsHistory;
  return DetailTarget::None;
}

inline DetailTarget detailAt(Family primaryFamily,bool hasPrimary,bool protonAvailable,int x,int y) {
  if(auxiliaryRects[2].contains(x,y))return protonAvailable?DetailTarget::Radiation:DetailTarget::None;
  return detailAt(primaryFamily,hasPrimary,x,y);
}

inline Color tierColor(uint8_t tier) {
  if(tier==0) return home::normal;
  if(tier==1) return rgb(0xe9db73);
  if(tier==2) return rgb(0xffc67e);
  if(tier==3) return rgb(0xffae83);
  if(tier==4) return rgb(0xffa7a0);
  return rgb(0xf4b4e7);
}

inline Color stateColor(ValueState state,uint8_t tier) {
  switch(state) {
    case ValueState::Current: return tierColor(tier);
    case ValueState::Below: return home::normal;
    case ValueState::Stale: case ValueState::Unknown: return home::muted;
  }
  return home::muted;
}

inline std::string localTime(int64_t epoch) {
  if(epoch<=0) return {};
  const time_t value=static_cast<time_t>(epoch+9*3600);
  struct tm converted{};
  if(!gmtime_r(&value,&converted)) return {};
  char text[8]{};
  strftime(text,sizeof(text),"%H:%M",&converted);
  return text;
}

inline void trend(Canvas& canvas,const Model& model,const observatory::Palette& p) {
  constexpr int left=64,right=680,top=440,bottom=484;
  const bool flare=model.primary.family==Family::Flare||model.primary.family==Family::Radio;
  const bool proton=model.primary.family==Family::Radiation;
  if(!flare&&!proton&&model.primary.family!=Family::Geomagnetic) {
    observatory::label(canvas,left,466,right-left,"履歴未取得",16,p.muted);
    return;
  }
  const int64_t window=(flare||proton)?24*3600:48*3600;
  observatory::label(canvas,left,432,450,flare?"X線　過去24時間":proton?"陽子フラックス　過去24時間":"Kp　過去48時間",16,p.muted);

  int64_t latest=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i)
    if(model.trend[i].valid&&!model.trend[i].forecast) latest=std::max(latest,model.trend[i].at);
  if(latest<=0) {
    observatory::label(canvas,500,466,180,"履歴未取得",16,p.muted);
    return;
  }

  const float minimum=flare?-8.f:proton?-2.f:0.f,maximum=flare?-3.f:proton?5.f:9.f;
  std::array<Point,48> points{};
  std::array<bool,48> valid{};
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i) {
    const auto& item=model.trend[i];
    if(!item.valid||item.forecast||item.at<latest-window||item.at>latest||!std::isfinite(item.value)) continue;
    float value=item.value;
    if(flare) {
      if(value<=0) continue;
      value=std::log10(value);
    } else if(proton) {
      if(value<=0)continue;
      value=std::log10(value);
    }
    valid[i]=true;
    points[i]={left+int(std::clamp<double>(double(item.at-(latest-window))/double(window),0,1)*(right-left)),
      bottom-int(std::clamp((value-minimum)/(maximum-minimum),0.f,1.f)*(bottom-top))};
  }

  bool plotted=false;
  Point previous{};
  int64_t previousAt=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i) {
    const auto& item=model.trend[i];
    if(!valid[i]) {previousAt=0;continue;}
    const Color color=model.primary.state==ValueState::Current?tierColor(model.primary.level):p.muted;
    const int64_t maximumGap=(flare||proton)?90*60:3*3600+10*60;
    if(previousAt>0&&item.at>previousAt&&item.at-previousAt<=maximumGap) canvas.line(previous,points[i],color,2);
    canvas.circle(points[i],3,color);
    previous=points[i];previousAt=item.at;plotted=true;
  }
  for(int i=0;i<3;++i){const int x=left+i*(right-left)/2;canvas.line({x,top},{x,bottom},p.rule,1);}
  canvas.line({left,bottom},{right,bottom},p.rule,1);
  if(!plotted) observatory::label(canvas,500,466,180,"履歴未取得",16,p.muted);
}

inline void drawPrimary(Canvas& canvas,const Model& model,const observatory::Palette& p) {
  const auto& primary=model.primary;
  const Color color=primary.state==ValueState::Current?p.ink:p.muted;
  observatory::label(canvas,48,192,560,primary.summary,24,p.muted);
  const int unitWidth=primary.unit[0]?observatory::measure(primary.unit,26):0;
  const int valueWidth=420-unitWidth;
  observatory::label(canvas,48,348,valueWidth,primary.value[0]?primary.value:"--",128,color);
  if(primary.unit[0]&&primary.family!=Family::Geomagnetic)
    observatory::label(canvas,48+valueWidth,348,unitWidth+18,primary.unit,26,p.muted);
  observatory::label(canvas,48,394,560,primary.source,18,p.muted);
  const auto at=localTime(primary.observedAt);
  if(!at.empty()) {
    const char* timeKind=primary.origin==Origin::Official||primary.origin==Origin::Published?"発表 ":
                         primary.origin==Origin::Estimated?"推定 ":"観測 ";
    observatory::label(canvas,48,424,560,std::string(timeKind)+at+" JST",17,p.faint);
  }
}

inline int64_t trendStart(const Model& model,int64_t now,int64_t window,bool logarithmic) {
  int64_t start=now;
  for(size_t i=0;i<std::min<size_t>(model.trendCount,std::size(model.trend));++i){
    const auto& point=model.trend[i];
    if(point.valid&&!point.forecast&&std::isfinite(point.value)&&(!logarithmic||point.value>0)&&
       point.at>0&&point.at>=now-window&&point.at<start)start=point.at;
  }
  if(start==now)return now-window;
  return start;
}
inline void spaceWeatherChart(Canvas& c,const Model& model,const observatory::Palette& p) {
  const auto& primary=model.primary;
  const bool flare=primary.family==Family::Flare||primary.family==Family::Radio;
  const bool proton=primary.family==Family::Radiation;
  const bool kp=primary.family==Family::Geomagnetic;
  const bool logarithmic=flare||proton;
  int64_t now=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i)
    if(model.trend[i].valid&&!model.trend[i].forecast)now=std::max(now,model.trend[i].at);
  if(!now)now=primary.observedAt;
  const int64_t window=(flare||proton)?24*3600:48*3600;
  int64_t end=now;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i)
    if(model.trend[i].valid&&model.trend[i].forecast&&model.trend[i].at>now&&model.trend[i].at<=now+72*3600)
      end=std::max(end,model.trend[i].at);
  const int64_t start=trendStart(model,now,window,logarithmic);
  const float minAxis=flare?-8.f:proton?-2.f:0.f;
  const float maxAxis=flare?-3.f:proton?5.f:kp?std::min(9.f,std::max(4.f,2.f*std::ceil(primary.level/2.f))):9.f;
  const int left=704,right=1232,top=218,bottom=587;
  observatory::label(c,left,192,right-left,primary.family==Family::Flare?"X線の推移 / 24時間":
    primary.family==Family::Radiation?"陽子フラックスの推移 / 24時間":
    primary.family==Family::Geomagnetic?"地磁気活動の推移 / Kp":"観測推移",23,p.muted);
  observatory::label(c,right-190,192,190,end>now?"実測 / 予報":"観測履歴",15,p.faint,false,true);
  const auto yAt=[&](float raw){
    float value=raw;
    if(logarithmic){if(raw<=0)return bottom;value=std::log10(raw);}
    return bottom-int(std::clamp((value-minAxis)/(maxAxis-minAxis),0.f,1.f)*(bottom-top));
  };
  for(int i=0;i<=2;++i){
    const int y=top+i*(bottom-top)/2;
    c.line({left,y},{right,y},p.rule,1);
    const float value=maxAxis-i*(maxAxis-minAxis)/2;
    const auto tick=logarithmic?"1e"+number(value,value==std::floor(value)?0:1):number(value,value==std::floor(value)?0:1);
    observatory::label(c,left-60,y+6,52,tick,15,p.faint,false,true);
  }
  const auto xAt=[&](int64_t at){return left+int(std::clamp<double>(double(at-start)/double(std::max<int64_t>(1,end-start)),0,1)*(right-left));};
  Point previous{};int64_t previousAt=0;bool previousForecast=false;int observed=0,forecast=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i){
    const auto& item=model.trend[i];
    if(!item.valid||!std::isfinite(item.value)||item.at<start||item.at>end||(logarithmic&&item.value<=0)){
      previousAt=0;continue;
    }
    const Point point{xAt(item.at),yAt(item.value)};
    if(previousAt>0&&item.at>previousAt&&item.forecast==previousForecast){
      if(item.forecast)observatory::dashed(c,previous,point,p.accent,2);
      else c.line(previous,point,p.secondary,3);
    }else if(previousAt>0&&item.at>previousAt&&item.forecast){
      const int split=xAt(now);const int span=std::max(1,point.x-previous.x);
      if(split>previous.x&&split<point.x){const float f=float(split-previous.x)/span;const Point join{split,previous.y+int(std::lround((point.y-previous.y)*f))};
        c.line(previous,join,p.secondary,3);observatory::dashed(c,join,point,p.accent,2);}
      else observatory::dashed(c,previous,point,p.accent,2);
    }
    c.circle(point,3,item.forecast?p.accent:p.secondary);
    if(item.forecast)++forecast;else ++observed;
    previous=point;previousAt=item.at;previousForecast=item.forecast;
  }
  if(!observed&&!forecast)observatory::label(c,left,402,right-left,"履歴未取得",20,p.muted,true);
  c.line({xAt(now),top},{xAt(now),bottom},p.faint,1);
  const std::array<int64_t,3> ticks{start,now,end};

  const std::array<std::string,3> tickLabels{{localTime(start),"現在 "+localTime(now),"＋"+number(float(end-now)/3600,(end-now)%3600?1:0)+"h"}};
  for(size_t i=0;i<ticks.size();++i){
    if(i==2&&end==now)continue;
    const int x=xAt(ticks[i]);c.line({x,bottom},{x,bottom+5},p.rule,1);
    const int labelX=i==0?left:i==1?x-168:right-96;
    observatory::label(c,labelX,604,i==1?160:96,tickLabels[i],15,p.faint,false,i!=0);}
  c.line({left,bottom},{right,bottom},p.rule,1);
  (void)forecast;
}

inline void trend(Canvas& c,const Model& model) {
  spaceWeatherChart(c,model,observatory::palette(true));
}

inline const Row* flareRow(const Model& model) {
  for(const auto& row:model.rows)if(row.family==Family::Flare)return &row;
  return nullptr;
}
inline const Row* rowForFamily(const Model& model,Family family) {
  for(const auto& row:model.rows)if(row.family==family)return &row;
  return nullptr;
}
inline void drawAuxiliary(Canvas& canvas,const Model& model,const observatory::Palette& p) {
  const auto* flare=flareRow(model);
  struct Item {std::string_view label,value,unit;ValueState state;};
  const std::array<Item,4> items{{
    {flare?std::string_view(flare->label):std::string_view("GOES X線"),flare?std::string_view(flare->value):std::string_view("--"),{},flare?flare->state:ValueState::Unknown},
    {model.auxiliary[0].label,model.auxiliary[0].value,model.auxiliary[0].unit,model.auxiliary[0].state},
    {model.auxiliary[1].label,model.auxiliary[1].value,model.auxiliary[1].unit,model.auxiliary[1].state},
    {model.auxiliary[2].label,model.auxiliary[2].value,model.auxiliary[2].unit,model.auxiliary[2].state},
  }};
  constexpr int xs[]={48,334,48,334},ys[]={455,455,543,543};
  for(size_t i=0;i<items.size();++i){
    const auto& item=items[i];const Color valueColor=item.state==ValueState::Current?p.ink:p.muted;
    observatory::label(canvas,xs[i],ys[i],264,item.label,18,p.muted);
    const std::string value=std::string(item.value)+(item.unit.empty()?"":" "+std::string(item.unit));
    observatory::label(canvas,xs[i],ys[i]+48,264,value,31,valueColor);
  }
  for(int i=0;i<2;++i)canvas.line({48,521+i*88},{598,521+i*88},p.rule,1);
  canvas.line({316,441},{316,609},p.rule,1);
}

inline void drawRows(Canvas& canvas,const Model& model,const observatory::Palette& p) {
  drawAuxiliary(canvas,model,p);
  constexpr std::array<Family,3> families{Family::Radio,Family::Geomagnetic,Family::Ionosphere};
  for(size_t i=0;i<families.size();++i) {
    const auto* row=rowForFamily(model,families[i]);
    if(!row)continue;
    const auto r=observatoryOtherRows[i];
    const std::string compact=std::string(row->label)+"　"+(row->value[0]?row->value:"--");
    observatory::label(canvas,r.x,r.y+r.h-4,r.w,compact,13,row->state==ValueState::Current?p.muted:p.faint);
  }
}

inline void renderContent(Canvas& canvas,const Model& model,bool dark,bool notificationVisible) {
  const auto p=observatory::palette(dark);
  drawPrimary(canvas,model,p);
  spaceWeatherChart(canvas,model,p);
  drawRows(canvas,model,p);
  canvas.line({48,649},{1232,649},p.rule,1);
  constexpr const char* entries[]={"観測","オーロラ","速報"};
  for(int i=0;i<3;++i){const int x=48+i*395;
    if(i)canvas.line({x,663},{x,708},p.rule,1);
    observatory::label(canvas,x,694,395,entries[i],19,p.accent,true);
  }
  canvas.line({48,711},{1232,711},p.rule,1);
  const std::string source=model.synthetic?std::string("合成データ　・　")+model.footerLeft:model.footerLeft;
  observatory::label(canvas,48,notificationVisible?739:757,760,source,16,p.muted);
  observatory::label(canvas,850,notificationVisible?739:757,366,model.footerRight,15,
    model.primary.state==ValueState::Current?tierColor(model.primary.level):p.muted,false,true);
}

inline void render(Canvas& canvas,const Model& model,bool dark,bool notificationVisible=false) {
  const auto p=observatory::palette(dark);
  observatory::header(canvas,p,false,"宇宙天気","太陽活動　・　地磁気　・　電波環境");
  renderContent(canvas,model,dark,notificationVisible);
}

} // namespace pixovue::spacehome
