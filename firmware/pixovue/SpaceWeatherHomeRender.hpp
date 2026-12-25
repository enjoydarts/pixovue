#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <string>
#include <string_view>

#include "HomeRender.hpp"
#include "SpaceWeatherHomeModel.hpp"

namespace pixovue::spacehome {

inline constexpr home::Rect bodyRegion{0,145,1280,655};
inline constexpr home::Rect primaryTap{64,145,656,350};
inline constexpr std::array<home::Rect,5> rowRects{{
  {735,145,481,70},{735,215,481,70},{735,285,481,70},{735,355,481,70},{735,425,481,70},
}};
inline constexpr std::array<home::Rect,3> auxiliaryRects{{
  {64,525,384,178},{448,525,384,178},{832,525,384,178},
}};
inline constexpr home::Rect alertsHistoryTap{800,711,416,66};

enum class DetailTarget : uint8_t {
  None, Flare, Radio, Geomagnetic, Radiation, Ionosphere, Wind, Magnetic, AlertsHistory,
};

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
  if(primaryTap.contains(x,y)) return detailTarget(primaryFamily);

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
  if(primaryTap.contains(x,y)&&!hasPrimary) return DetailTarget::None;
  return detailAt(primaryFamily,x,y);
}

inline DetailTarget detailAt(const Model& model,int x,int y) {
  const bool hasPrimary=model.primary.state!=ValueState::Unknown||model.primary.eventKey[0]!='\0';
  if(auxiliaryRects[2].contains(x,y))
    return model.auxiliary[2].state==ValueState::Unknown?DetailTarget::None:DetailTarget::Radiation;
  return detailAt(model.primary.family,hasPrimary,x,y);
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

inline void trend(Canvas& canvas,const Model& model) {
  constexpr int left=64,right=680,top=440,bottom=484;
  const bool flare=model.primary.family==Family::Flare||model.primary.family==Family::Radio;
  const bool proton=model.primary.family==Family::Radiation;
  if(!flare&&!proton&&model.primary.family!=Family::Geomagnetic) {
    home::label(canvas,left,466,right-left,"履歴未取得",17,home::muted);
    return;
  }
  const int64_t window=(flare||proton)?24*3600:48*3600;
  home::label(canvas,left,432,450,flare?"X線 過去24時間":proton?"陽子フラックス 過去24時間":"Kp 過去48時間",18,home::muted);

  int64_t latest=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i)
    if(model.trend[i].valid&&!model.trend[i].forecast) latest=std::max(latest,model.trend[i].at);
  if(latest<=0) {
    home::label(canvas,500,466,180,"履歴未取得",17,home::muted);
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
    const Color color=stateColor(model.primary.state,model.primary.level);
    const int64_t maximumGap=(flare||proton)?90*60:3*3600+10*60;
    if(previousAt>0&&item.at>previousAt&&item.at-previousAt<=maximumGap) canvas.line(previous,points[i],color,2);
    canvas.circle(points[i],2,color);
    previous=points[i];previousAt=item.at;plotted=true;
  }
  if(!plotted) home::label(canvas,500,466,180,"履歴未取得",17,home::muted);
}

inline void drawPrimary(Canvas& canvas,const Model& model) {
  const auto& primary=model.primary;
  const Color color=stateColor(primary.state,primary.level);
  home::label(canvas,64,178,624,primary.summary,24,color);
  const bool unit=primary.unit[0]!='\0';
  home::metric(canvas,primary.value,unit?primary.unit:"",64,338,624,190,color);
  home::label(canvas,64,378,624,primary.source,20,home::muted);
  const auto at=localTime(primary.observedAt);
  if(!at.empty()) {
    const char* timeKind=primary.origin==Origin::Official||primary.origin==Origin::Published?"発表 ":
                         primary.origin==Origin::Estimated?"推定 ":"観測 ";
    canvas.text(64,410,18,std::string(timeKind)+at+" JST",home::muted);
  }
  trend(canvas,model);
}

inline void drawRows(Canvas& canvas,const Model& model) {
  constexpr int left=735,top=145;
  canvas.alphaRect(left,top,2,350,home::muted,75);
  for(size_t i=0;i<std::size(model.rows);++i) {
    const auto& row=model.rows[i];
    const int y=rowRects[i].y;
    const Color color=stateColor(row.state,row.level);
    if(row.selected) canvas.rect(left+18,y+24,5,22,color);
    home::label(canvas,left+30,y+35,160,row.label,21,row.selected?color:home::ink);
    home::label(canvas,left+195,y+36,145,row.value,33,color);
    const std::string_view context=row.status[0]?std::string_view(row.status):std::string_view(row.source);
    home::label(canvas,left+355,y+34,126,context,16,home::muted);
    std::string sourceTime(row.source);
    const auto at=localTime(row.observedAt);
    if(!at.empty()) sourceTime+=(sourceTime.empty()?"":" / ")+at;
    home::label(canvas,left+355,y+57,126,sourceTime,15,home::muted);
    if(i+1<std::size(model.rows)) canvas.alphaRect(left+27,y+69,454,1,home::muted,50);
  }
}

inline void drawAuxiliary(Canvas& canvas,const Model& model) {
  home::divider(canvas);
  constexpr int columnWidth=384;
  for(size_t i=0;i<std::size(model.auxiliary);++i) {
    const auto& item=model.auxiliary[i];
    const int x=64+int(i)*columnWidth;
    if(i) canvas.alphaRect(x-16,554,2,116,home::muted,45);
    home::label(canvas,x,557,columnWidth-32,item.label,23,home::muted);
    home::metric(canvas,item.value,item.unit,x,622,columnWidth-32,61,stateColor(item.state,0));
    if(item.secondary[0]) home::label(canvas,x,665,columnWidth-32,item.secondary,19,home::muted);
    const auto primaryAt=localTime(item.observedAt);
    const auto secondaryAt=localTime(item.secondaryAt);
    std::string time;
    if(!primaryAt.empty())time=std::string(item.state==ValueState::Stale?"前回観測 ":"観測 ")+primaryAt;
    if(!secondaryAt.empty()&&secondaryAt!=primaryAt) time+=(time.empty()?"":" / ")+std::string("Bt ")+secondaryAt;
    if(!time.empty()) home::label(canvas,x,690,columnWidth-32,time,15,home::muted);
  }
}

inline void renderContent(Canvas& canvas,const Model& model,bool,bool notificationVisible) {
  drawPrimary(canvas,model);
  drawRows(canvas,model);
  drawAuxiliary(canvas,model);
  home::divider(canvas,711);
  if(model.footerRight[0]) {
    const Color color=model.synthetic?home::muted:
      model.primary.state==ValueState::Current?tierColor(model.primary.level):home::muted;
    const auto fitted=uitext::fitText(model.footerRight,380,20,16,0);
    canvas.text(1216,notificationVisible?739:757,fitted.size,fitted.value,color,true);
  }
  const std::string footerLeft=model.synthetic?std::string("合成データ / ")+model.footerLeft:model.footerLeft;
  home::label(canvas,home::edge,notificationVisible?739:757,730,footerLeft,20,home::muted);
}

inline void render(Canvas& canvas,const Model& model,bool dark,bool notificationVisible=false) {
  home::background(canvas,home::Tone::Blue,dark);
  home::header(canvas,"宇宙天気","太陽活動・地磁気・電波環境");
  renderContent(canvas,model,dark,notificationVisible);
}

} // namespace pixovue::spacehome
