#pragma once

#include "ClassicHomeModel.hpp"
#include "HomeRender.hpp"

namespace pixovue::classic {
inline const Color chartBlue=rgb(0xa5ddff);
inline const Color chartCaption=rgb(0xcbd9e4);
inline const Color barBlue=rgb(0x528dbb);
inline const Color chartWarm=rgb(0xffcd85);

inline void gridLine(Canvas& c,int x,int y,int width) {
  c.alphaRect(x,y,width,1,home::muted,65);
}

inline void weatherChart(Canvas& c,const Data& data,const HourWindow& hours,int x) {
  using namespace home;
  if(x>right-320)return;
  Scale scale;
  int first=-1,last=-1;
  for(size_t i=0;i<hours.size();++i) {
    if(!hours[i]||(!std::isfinite(hours[i]->temp)&&!validRain(hours[i]->rainPct)))continue;
    if(first<0)first=static_cast<int>(i);
    last=static_cast<int>(i);
    scale.add(hours[i]->temp);
  }
  if(last<0) {
    label(c,x,191,right-x,"気温と降水確率",27,ink);
    label(c,x,319,right-x,data.nowEpoch?"時間別予報未取得":"時計未同期",31);
    return;
  }
  const auto start=nextHour(data.nowEpoch);
  const auto period=hourLabel(data.nowEpoch,start+first*hourSeconds)+
    (first==last?"":"〜"+hourLabel(data.nowEpoch,start+last*hourSeconds));
  label(c,x,183,right-x-115,(data.weatherStale?"旧予報 ":"")+std::string("気温と降水確率  ")+period,23,ink);
  c.text(right,183,19,"棒 0-100%",chartBlue,true);
  constexpr int top=225,bottom=410;
  const int graphLeft=x+57,graphWidth=right-14-graphLeft;
  const int slots=last+1;
  const int slotWidth=graphWidth/slots;
  scale.pad(4);
  if(scale.valid()) {
    const float range=scale.high-scale.low;
    const float step=std::max(1.f,std::ceil(range/3));
    scale.low=std::floor(scale.low/step)*step;
    scale.high=std::ceil(scale.high/step)*step;
    for(float value=scale.low;value<=scale.high;value+=step) {
      const int y=scale.project(value,bottom,top);
      gridLine(c,graphLeft,y,graphWidth);
      c.text(graphLeft-9,y+6,18,number(value)+"°",chartCaption,true);
    }
  } else gridLine(c,graphLeft,bottom,graphWidth);
  const auto center=[&](int i){return graphLeft+i*slotWidth+slotWidth/2;};
  const int barWidth=std::clamp(slotWidth*2/3,4,21);
  for(int i=0;i<slots;++i) {
    if(!hours[i]||!validRain(hours[i]->rainPct))continue;
    const int h=std::max(2,int(std::lround(hours[i]->rainPct*(bottom-top)/100)));
    c.rect(center(i)-barWidth/2,bottom-h,barWidth,h,barBlue);
  }
  bool previousValid=false;
  Point previous{};
  for(int i=0;i<slots;++i) {
    const auto epoch=start+i*hourSeconds;
    if(i==0||i==last||i%3==0) {
      if(last-i>=2||i==last||i==0)
        c.text(center(i),452,18,hourLabel(data.nowEpoch,epoch),chartCaption,false,true);
    }
    const bool valid=hours[i]&&std::isfinite(hours[i]->temp);
    if(valid) {
      const Point p{center(i),scale.project(hours[i]->temp,bottom,top)};
      if(previousValid)c.line(previous,p,chartWarm,4);
      c.circle(p,4,chartWarm);
      previous=p;
    }
    previousValid=valid;
  }
}

inline bool dayPresent(const ForecastPoint& day) {
  return day.valid;
}

inline void forecastRanges(Canvas& c,const Data& data,int x,int days) {
  using namespace home;
  if(x>right-350)return;
  const int lowEnd=x+138, highStart=right-144, rainEnd=right;
  const int graphLeft=lowEnd+8,graphRight=highStart-8;
  label(c,x,173,98,"日付",22,chartCaption);
  c.text((graphLeft+graphRight)/2,173,21,"最低 〜 最高",chartCaption,false,true);
  c.text(rainEnd,173,21,"降水確率",chartCaption,true);
  Scale scale;
  for(int i=1;i<days;++i) {
    const auto& day=data.forecast[i];
    if(dayPresent(day)&&!data.weatherLocation.expired) {
      scale.add(day.high);
      scale.add(day.low);
    }
  }
  scale.pad(2);
  const int step=days==7?46:62;
  for(int i=1;i<days;++i) {
    const int y=208+(i-1)*step;
    const auto& day=data.forecast[i];
    label(c,x,y,104,forecastDate(data.nowEpoch,i),23,ink);
    if(!dayPresent(day)||data.weatherLocation.expired) {
      c.text((graphLeft+graphRight)/2,y,21,"未取得",chartCaption,false,true);
      continue;
    }
    const bool validLow=std::isfinite(day.low),validHigh=std::isfinite(day.high);
    if(validLow)c.text(lowEnd,y,22,number(day.low)+"°",chartBlue,true);
    if(validHigh)c.text(highStart,y,22,number(day.high)+"°",chartWarm);
    c.text(rainEnd,y,22,validRain(day.precipitationPct)?number(day.precipitationPct)+"%":"--",ink,true);
    if(!validLow||!validHigh||day.low>day.high)continue;
    const int a=scale.project(day.low,graphLeft,graphRight),b=scale.project(day.high,graphLeft,graphRight);
    if(a==b)c.circle({a,y-9},5,mix(chartBlue,chartWarm,.5f));
    else {
      for(int k=0;k<16;++k) {
        const int left=a+(b-a)*k/16,rightEdge=a+(b-a)*(k+1)/16;
        if(rightEdge>left)c.rect(left,y-12,rightEdge-left,7,mix(chartBlue,chartWarm,k/15.f));
      }
      c.circle({a,y-9},3,chartBlue);
      c.circle({b,y-9},3,chartWarm);
    }
  }
}

// Only mark real observations. Short gaps get two dashes per quarter-hour.
inline bool indoorSegment(Canvas& c,Point a,Point b,size_t previous,size_t current) {
  if(current==previous+1){
    c.line(a,b,home::normal,4);
    return true;
  }
  if(!dashedIndoorGap(previous,current))return false;
  const int steps=4*int(current-previous);
  const auto at=[&](int k){return Point{a.x+(b.x-a.x)*k/steps,a.y+(b.y-a.y)*k/steps};};
  for(int k=0;k<steps;k+=2)c.line(at(k),at(k+1),home::muted,2);
  return true;
}

inline void indoorChart(Canvas& c,const Data& data) {
  using namespace home;
  divider(c);
  const auto history=indoorHistory(data);
  label(c,64,565,250,"室温の推移",30,ink);
  label(c,64,607,250,"過去6時間",23);
  label(c,64,647,255,history.count?"最低 "+number(history.minimum,1)+"°C":"履歴なし",25,ink);
  if(!history.count)return;
  if(history.count==1)label(c,64,692,248,"履歴を蓄積中",20,caution);
  else if(history.dashed)label(c,64,692,248,"破線は未観測区間",20,caution);
  else if(history.missing)label(c,64,692,248,"欠測あり",20,caution);
  constexpr int x=378, end=1208, top=547, bottom=657;
  const Scale scale{history.low,history.high};
  for(int i=0;i<=3;++i) {
    const float value=scale.low+(scale.high-scale.low)*i/3;
    const int y=scale.project(value,bottom,top);
    gridLine(c,x,y,end-x);
    c.text(x-13,y+6,19,number(value,1)+"°",muted,true);
  }
  size_t previous=data.indoorSeries.size();
  Point previousPoint{};
  const auto slots=std::min(data.indoorSeries.size(),data.indoorSeriesCount);
  for(size_t i=0;i<slots;++i) {
    const auto value=data.indoorSeries[i];
    if(!std::isfinite(value))continue;
    const Point p{x+int(i)*(end-x)/int(data.indoorSeries.size()-1),scale.project(value,bottom,top)};
    if(previous<slots&&!indoorSegment(c,previousPoint,p,previous,i))
      c.text((p.x+previousPoint.x)/2,604,21,"未観測",chartCaption,false,true);
    c.circle(p,3,normal);
    previous=i;
    previousPoint=p;
  }
  for(int i=0;i<=3;++i) {
    const auto name=i==3?"現在":std::to_string(6-i*2)+"時間前";
    c.text(x+i*(end-x)/3,698,20,name,muted,i==3,i!=0&&i!=3);
  }
}
} // namespace pixovue::classic
