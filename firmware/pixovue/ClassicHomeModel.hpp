#pragma once

#include "render.hpp"

#include <ctime>
#include <limits>

namespace pixovue::classic {
inline constexpr int64_t hourSeconds=3600, daySeconds=24*hourSeconds, jstOffset=9*hourSeconds;

inline int64_t nextHour(int64_t now) {
  return now>0 ? now-now%hourSeconds+hourSeconds : 0;
}

inline bool localTime(int64_t epoch, std::tm& local) {
  if(epoch<=0 || epoch>std::numeric_limits<time_t>::max()-jstOffset)return false;
  const time_t shifted=static_cast<time_t>(epoch+jstOffset);
  return gmtime_r(&shifted,&local)!=nullptr;
}

inline int64_t localDay(int64_t epoch) {
  return (epoch+jstOffset)/daySeconds;
}

inline std::string hourLabel(int64_t now,int64_t epoch) {
  if(!now||!epoch)return "--";
  return std::string(localDay(epoch)>localDay(now)?"翌":"")+
    std::to_string((epoch%daySeconds+jstOffset)%daySeconds/hourSeconds)+"時";
}

inline std::string rainInterval(int64_t now,int64_t ending) {
  if(now<=0||ending<=hourSeconds)return "--";
  auto opening=hourLabel(now,ending-hourSeconds);
  opening.resize(opening.size()-std::string_view("時").size());
  return opening+"〜"+hourLabel(now,ending);
}

inline std::string timeLabel(int64_t epoch) {
  std::tm local{};
  if(!localTime(epoch,local))return "未確認";
  char text[6]{};
  std::strftime(text,sizeof text,"%H:%M",&local);
  return text;
}

inline bool isNight(const HourPoint& point) {
  if(point.daylightKnown)return !point.daylight;
  const auto hour=(point.validAt%daySeconds+jstOffset)%daySeconds/hourSeconds;
  return hour<6||hour>=20;
}

inline bool validRain(float rain) {
  return std::isfinite(rain)&&rain>=0&&rain<=100;
}

inline bool validHour(const HourPoint& hour) {
  return hour.valid&&(std::isfinite(hour.temp)||validRain(hour.rainPct)||
    weatherVisual(hour.weatherCode).kind!=WeatherKind::Unknown);
}

using HourWindow=std::array<const HourPoint*,12>;
inline HourWindow hourWindow(const Data& data) {
  HourWindow hours{};
  const auto start=nextHour(data.nowEpoch);
  if(!start||data.weatherLocation.expired)return hours;
  const auto assign=[&](const auto& points) {
    for(const auto& hour:points) {
      if(!validHour(hour)||hour.validAt<start)continue;
      const auto offset=hour.validAt-start;
      if(offset%hourSeconds||offset/hourSeconds>=static_cast<int64_t>(hours.size()))continue;
      hours[offset/hourSeconds]=&hour;
    }
  };
  assign(data.hours);
  assign(data.weatherHours);
  return hours;
}

struct RainPeak {
  int count=0,index=-1;
  float value=0;
};
inline RainPeak rainPeak(const HourWindow& hours) {
  RainPeak peak;
  for(size_t i=0;i<hours.size();++i) {
    if(!hours[i]||!validRain(hours[i]->rainPct))continue;
    if(!peak.count||hours[i]->rainPct>peak.value) {
      peak.index=static_cast<int>(i);
      peak.value=hours[i]->rainPct;
    }
    ++peak.count;
  }
  return peak;
}

inline std::string forecastDate(int64_t today,size_t offset) {
  std::tm local{};
  if(!localTime(today+static_cast<int64_t>(offset)*daySeconds,local)||!today)return "--";
  std::tm start{};
  localTime(today,start);
  const bool crossed=local.tm_year!=start.tm_year||local.tm_mon!=start.tm_mon;
  constexpr const char* weekdays[]={"日","月","火","水","木","金","土"};
  return (crossed?std::to_string(local.tm_mon+1)+"/":std::string{})+
    std::to_string(local.tm_mday)+" "+weekdays[local.tm_wday];
}

struct Scale {
  float low=std::numeric_limits<float>::infinity(),high=-std::numeric_limits<float>::infinity();
  void add(float value) {
    if(std::isfinite(value)) {low=std::min(low,value);high=std::max(high,value);}
  }
  bool valid() const {return low<=high;}
  void pad(float minWidth) {
    if(!valid())return;
    const float padding=std::max(0.f,minWidth-(high-low))*.5f;
    low-=padding;
    high+=padding;
  }
  int project(float value,int first,int last) const {
    return first+int(std::lround((value-low)/(high-low)*(last-first)));
  }
};

inline bool dashedIndoorGap(size_t previous,size_t current) {
  // Distinguish sparse readings (up to one hour apart) from a long outage.
  return current>previous+1 && current-previous<=4;
}

struct IndoorHistory {
  size_t count=0;
  float minimum=NAN,maximum=NAN,low=NAN,high=NAN;
  bool dashed=false,missing=false;
};
inline IndoorHistory indoorHistory(const Data& data) {
  IndoorHistory history;
  Scale scale;
  const auto slots=std::min(data.indoorSeries.size(),data.indoorSeriesCount);
  size_t previous=slots;
  for(size_t i=0;i<slots;++i) {
    const auto value=data.indoorSeries[i];
    if(!std::isfinite(value))continue;
    scale.add(value);
    if(previous<slots&&dashedIndoorGap(previous,i))history.dashed=true;
    previous=i;
    ++history.count;
  }
  history.missing=history.count<slots;
  if(history.count) {
    history.minimum=scale.low;
    history.maximum=scale.high;
    scale.pad(3);
    history.low=scale.low;
    history.high=scale.high;
  }
  return history;
}
} // namespace pixovue::classic
