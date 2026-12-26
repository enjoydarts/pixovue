#pragma once

#include "HomeRender.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace pixovue::home {
inline constexpr int64_t hourSeconds = 3600;
inline constexpr int64_t daySeconds = 24 * hourSeconds;
inline constexpr int64_t jstOffset = 9 * hourSeconds;

inline int64_t hourStart(int64_t now) { return now - now % hourSeconds; }
inline int64_t jstDay(int64_t now) { return (now + jstOffset) / daySeconds; }
inline int jstHour(int64_t now) { return static_cast<int>((now + jstOffset) % daySeconds / hourSeconds); }
inline std::tm jstCalendar(int64_t now) {
  const auto local = static_cast<time_t>(now + jstOffset);
  std::tm calendar{};
  gmtime_r(&local, &calendar);
  return calendar;
}
inline std::string hourLabel(int64_t time, int64_t reference) {
  return std::string(jstDay(time) > jstDay(reference) ? "翌" : "") + std::to_string(jstHour(time)) + "時";
}

struct HourValue {
  int64_t time = 0;
  float value = 0;
  bool valid = false;
};
struct HourSeries {
  std::array<HourValue, 24> points{};
  size_t count = 0;
  size_t validCount = 0;
  int minimum = -1, maximum = -1;

  void add(int64_t time,float value,bool valid) {
    if (count >= points.size()) return;
    const bool present = valid && std::isfinite(value);
    points[count] = {time,value,present};
    if (present) {
      if (minimum < 0 || value < points[minimum].value) minimum = static_cast<int>(count);
      if (maximum < 0 || value > points[maximum].value) maximum = static_cast<int>(count);
      ++validCount;
    }
    ++count;
  }
};
inline bool consecutive(const HourValue& a,const HourValue& b) {
  return a.valid && b.valid && b.time > a.time && b.time - a.time <= hourSeconds;
}
inline bool hasMissingHours(const HourSeries& series,int64_t first,int64_t last) {
  return last >= first && series.validCount < size_t((last - first) / hourSeconds + 1);
}

struct HourAxis { float low,high,step; };
inline HourAxis temperatureAxis(const HourSeries& series,bool showFreezing) {
  if (!series.validCount) return {0,10,5};
  auto low = series.points[series.minimum].value;
  auto high = series.points[series.maximum].value;
  if (showFreezing) low = std::min(0.0f,low);
  high = std::max(0.0f,high);
  const auto step = std::max(1.0f,std::ceil((high-low)/4.f));
  low = std::floor(low/step)*step;
  high = std::max(low + 2*step,std::ceil(high/step)*step);
  return {low,high,step};
}
inline HourAxis aqiAxis(const HourSeries& series) {
  const auto max = series.validCount ? series.points[series.maximum].value : 0;
  if (max <= 50) return {0,50,10};
  if (max <= 100) return {0,100,25};
  if (max <= 150) return {0,150,50};
  if (max <= 200) return {0,200,50};
  if (max <= 300) return {0,300,100};
  return {0,500,100};
}
inline void filledHourlyChart(Canvas& c,int left,const HourSeries& series,int64_t first,int64_t last,
                              HourAxis axis,Color color,int highlight,bool aqi=false,bool currentPoint=false) {
  const int x0=left+50,x1=right-20,y0=226,y1=408;
  if (x1-x0<130) return;
  if (!series.validCount) {
    label(c,left,320,right-left,"予報データ未取得",26,ink);
    return;
  }
  const int64_t duration=std::max<int64_t>(last-first,hourSeconds);
  const auto xAt=[&](int64_t time) {return x0+int((time-first)*(x1-x0)/duration);};
  const auto yAt=[&](float value) {return y1-int((value-axis.low)*(y1-y0)/(axis.high-axis.low));};
  for(float tick=axis.low;tick<=axis.high+.01f;tick+=axis.step) {
    const int y=yAt(tick);
    c.text(x0-10,y+6,18,std::to_string(int(std::lround(tick))),ink,true);
    if (tick==0&&!aqi) {
      for(int x=x0;x<x1;x+=10)c.alphaRect(x,y,std::min(6,x1-x),2,muted,110);
    } else c.alphaRect(x0,y,x1-x0,1,muted,58);
  }
  for(size_t i=1;i<series.count;++i) {
    const auto& a=series.points[i-1];
    const auto& b=series.points[i];
    if(!consecutive(a,b))continue;
    const Point p{xAt(a.time),yAt(a.value)},q{xAt(b.time),yAt(b.value)};
    for(int x=p.x;x<q.x;++x) {
      const int y=p.y+(q.y-p.y)*(x-p.x)/(q.x-p.x);
      if(y<y1)c.alphaRect(x,y,1,y1-y,color,40);
    }
    c.line(p,q,color,4);
  }
  for(size_t i=0;i<series.count;++i) {
    const auto& point=series.points[i];
    if(point.valid)c.circle({xAt(point.time),yAt(point.value)},i==size_t(highlight)?7:3,color);
  }
  if(currentPoint)c.circle({x0,yAt(series.points[0].value)},6,ink);
  if(highlight>=0) {
    const auto& point=series.points[highlight];
    char number[20]{};
    const int precision=aqi||point.value==std::round(point.value)?0:1;
    std::snprintf(number,sizeof(number),"%.*f",precision,double(point.value));
    c.text(std::clamp(xAt(point.time),x0+28,x1-28),yAt(point.value)-12,21,
           std::string(number)+(aqi?"":"°"),ink,false,true);
  }
  // Sample the time axis and reserve a tick for midnight whenever the range crosses it.
  const int64_t midnight=(jstDay(first)+1)*daySeconds-jstOffset;
  const int stepHours=std::max(1,int((last-first+5*hourSeconds-1)/(5*hourSeconds)));
  const int spacing=74;
  c.text(x0,y1+31,19,hourLabel(first,first),ink,false,true);
  int previous=x0;
  for(int64_t time=first+stepHours*hourSeconds;time<last;time+=stepHours*hourSeconds) {
    const int x=xAt(time);
    if(x-previous<spacing||xAt(last)-x<spacing||
       (midnight<=last&&std::abs(x-xAt(midnight))<spacing))continue;
    c.text(x,y1+31,19,hourLabel(time,first),ink,false,true);
    previous=x;
  }
  if(midnight<last&&xAt(midnight)-x0>=spacing&&xAt(last)-xAt(midnight)>=spacing)
    c.text(xAt(midnight),y1+31,19,hourLabel(midnight,first),ink,false,true);
  if(last>first&&xAt(last)-x0>=spacing)c.text(xAt(last),y1+31,19,hourLabel(last,first),ink,false,true);
}
} // namespace pixovue::home
