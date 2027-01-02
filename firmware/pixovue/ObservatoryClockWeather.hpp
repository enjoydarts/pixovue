#pragma once
#include "ObservatoryStyle.hpp"

namespace pixovue {
inline bool currentWeather(const Data& d) {
  return d.weatherValid&&!d.weatherLocation.expired&&std::isfinite(d.temperature);
}

inline std::string weatherFooter(const Data& d,std::string_view detail={}) {
  std::string source="Open-Meteo";
  if(!detail.empty())source+="　"+std::string(detail);
  if(d.weatherModelAt>0)source+="　気象モデル "+classic::timeLabel(d.weatherModelAt);
  if(d.weatherFetchedAt>0)source+="　取得 "+classic::timeLabel(d.weatherFetchedAt);
  if(d.weatherStale)source+="　旧データ";
  return source;
}

namespace observatory {
inline std::string subtitle(const Data& d,bool clock) {
  auto value=home::locationTitle(d.location,d.weatherLocation);
  auto add=[&](const std::string& text){
    if(text.empty())return;
    if(!value.empty())value+="  ・  ";
    value+=text;
  };
  if(clock)add("JST");
  else if(!d.weatherLocation.expired&&d.weatherModelAt>0)add("モデル "+classic::timeLabel(d.weatherModelAt));
  if(d.weatherLocation.expired&&d.weatherLocation.status.empty())add("位置の再取得待ち");
  else add(d.weatherLocation.status);
  if(d.weatherStale)add("旧データ");
  return value;
}

// The simple sky conditions use the same outline weight at either size.
// Keep the existing detailed WMO symbols for hail, freezing rain, snow, etc.
inline void symbol(Canvas& c,const Palette& p,Point center,int r,int code,bool night) {
  using K=WeatherKind;
  const auto kind=weatherVisual(code).kind;
  if(kind==K::Unknown)return;
  const bool clear=kind==K::Clear;
  if(!clear&&kind!=K::PartlyCloudy&&kind!=K::MostlyClear&&kind!=K::Overcast){
    weatherIcon(c,center,r,code,night,p.bg);
    return;
  }
  const int weight=std::max(2,r/13);
  if(kind!=K::Overcast){
    const int disk=clear?r*54/100:kind==K::MostlyClear?r*47/100:r*36/100;
    const Point sun=clear?center:Point{center.x+r*37/100,center.y-r*40/100};
    c.circle(sun,disk,p.accent);
    if(night)c.circle({sun.x+disk/3,sun.y-disk/3},disk-1,p.bg);
    else {
      c.circle(sun,disk-weight,p.bg);
      for(int i=0;i<8;++i)
        c.line(polar(sun,disk*1.32f,i*45),polar(sun,disk*1.65f,i*45),p.accent,weight);
    }
    if(clear)return;
    center.y+=r/4;
    center.x-=r/8;
    r=r*(kind==K::MostlyClear?65:85)/100;
  }
  auto cloud=[&](int inset,Color color) {
    const int x=center.x,y=center.y;
    const int left=x-r*62/100,right=x+r*55/100,base=y+r*64/100;
    const int a=r*38/100,b=r*45/100;
    c.rect(left,y,right-left,base-y-inset,color);
    c.circle({left,base-a},a-inset,color);
    c.circle({x-r/6,y-r/11},r*56/100-inset,color);
    c.circle({right,base-b},b-inset,color);
  };
  cloud(0,p.muted);
  cloud(weight,p.bg);
}

inline std::string timeSlot(int64_t now,int i) {
  if(!now)return "--:--";
  const auto at=classic::nextHour(now)+i*classic::hourSeconds;
  return (classic::localDay(at)>classic::localDay(now)?"翌":"")+classic::timeLabel(at);
}

inline void outlook(Canvas& c,const Palette& p,const Data& d,const classic::HourWindow& hours,
                    bool portrait,bool clock) {
  const bool compact=!portrait&&!clock;
  const int pitch=compact?151:portrait?176:296;
  const int top=compact?535:!portrait?533:clock?985:955;
  if(!compact)c.rect(48,top,pitch*4,1,p.rule);
  if(std::none_of(hours.begin(),hours.begin()+4,[](auto h){return h!=nullptr;})) {
    if(clock)label(c,48,top+108,pitch*4,d.nowEpoch?"今後4時間の予報なし":"時刻同期後に予報を表示",23,p.faint,true);
    return;
  }
  for(int i=0;i<4;++i) {
    const int x=(compact?630:48)+pitch*i;
    const int width=compact?pitch-14:pitch;
    if(compact)c.rect(x,top,width,1,p.rule);
    const auto* h=hours[i];
    label(c,x,top+(compact?33:38),width,timeSlot(d.nowEpoch,i),21,p.muted,!compact);
    if(!compact&&h)symbol(c,p,{x+width/2,top+84},24,h->weatherCode,classic::isNight(*h));
    label(c,x,top+(compact?79:158),width,h&&std::isfinite(h->temp)?number(h->temp)+"°":"--",
          compact?38:32,p.ink,!compact);
    const bool rain=h&&classic::validRain(h->rainPct);
    label(c,x,top+(compact?118:194),width,rain?number(h->rainPct)+"%":h?"降水未取得":"予報なし",
          rain?(compact?22:20):18,rain?p.secondary:p.faint,!compact);
  }
}

inline Point clockCenter(bool portrait) {return portrait?Point{400,670}:Point{286,346};}

inline bool clockSynced(const Data& d) {
  return d.trusted&&d.minuteOfDay>=0&&d.minuteOfDay<1440&&d.time!="--:--"&&!d.time.empty();
}
inline void clockTime(Canvas& c,const Data& d,bool portrait) {
  const auto p=palette(d);
  const auto center=clockCenter(portrait);
  // Clear just the two moving regions. The rim and the forecast are static.
  // This same operation is used for first paint and each minute tick.
  const auto box=portrait?home::portraitClockDigits:home::landscapeClockDigits;
  c.rect(box.x,box.y,box.w,box.h,p.bg);
  c.circle(center,161,p.bg);
  const bool synced=clockSynced(d);
  label(c,portrait?box.x:552,portrait?314:322,box.w-(portrait?0:32),
        synced?d.time:"--:--",portrait?188:180,p.ink,portrait);
  label(c,portrait?box.x:562,portrait?420:412,box.w-(portrait?0:42),
        synced?d.date:"時計未同期",portrait?30:32,synced?p.muted:p.warn,portrait);
  if(!synced)return;
  c.line(center,polar(center,98,(d.minuteOfDay%720)*.5f),p.ink,5);
  c.line(center,polar(center,154,(d.minuteOfDay%60)*6),p.accent,3);
  c.circle(center,5,p.accent);
}


// Clock captions age independently of the wall clock. Forecast slots move
// at the hour. Neither change needs to rebuild the static face or the status.
struct ClockKeys {
  uint64_t time=0,caption=0,forecast=0;
  bool operator!=(const ClockKeys& other)const {
    return time!=other.time||caption!=other.caption||forecast!=other.forecast;
  }
};

inline home::Rect clockPatch(Canvas& c,const Data& d,bool portrait,
                             const ClockKeys& old,const ClockKeys& next) {
  const auto p=palette(d);
  home::Rect dirty{};
  const auto include=[&](home::Rect box) {
    if(!dirty.w){dirty=box;return;}
    const int x=std::min(dirty.x,box.x),y=std::min(dirty.y,box.y);
    dirty={x,y,std::max(dirty.x+dirty.w,box.x+box.w)-x,std::max(dirty.y+dirty.h,box.y+box.h)-y};
  };
  if(old.time!=next.time) {
    clockTime(c,d,portrait);
    include(portrait?home::portraitClockTimeRect:home::landscapeClockTimeRect);
  }
  if(old.caption!=next.caption) {
    const home::Rect box{48,72,portrait?704:1184,44};
    c.rect(box.x,box.y,box.w,box.h,p.bg);
    label(c,box.x,104,box.w,subtitle(d,true),23,d.weatherLocation.warning||d.weatherStale?p.warn:p.muted);
    include(box);
  }
  if(old.forecast!=next.forecast) {
    const home::Rect box=portrait?home::Rect{48,984,704,200}:home::Rect{48,532,1184,196};
    c.rect(box.x,box.y,box.w,box.h,p.bg);
    outlook(c,p,d,classic::hourWindow(d),portrait,true);
    include(box);
  }
  return dirty;
}

inline void clock(Canvas& c,const Data& d,bool portrait,bool banner) {
  const auto p=palette(d);
  header(c,p,portrait,"時計",subtitle(d,true),d.weatherLocation.warning||d.weatherStale);
  if(!clockSynced(d)) {
    emptyState(c,p,portrait,"時計未同期","ネットワーク接続を確認しています。同期前の推測時刻は表示しません。");
    footer(c,p,portrait,banner,"--:--");
    return;
  }
  dial(c,p,clockCenter(portrait),portrait?194:181);
  const bool available=!d.weatherLocation.expired;
  const auto condition=available&&d.weatherCode>=0?d.condition:std::string{};
  const auto temp=currentWeather(d)?temperatureText(d.temperature)+"°C":std::string{};
  const auto gap=condition.empty()||temp.empty()?"":"  ";
  auto text=portrait?condition+gap+temp:temp+gap+condition;
  if(text.empty())text="天気未取得";
  const bool icon=available&&weatherVisual(d.weatherCode).kind!=WeatherKind::Unknown;
  if(!portrait&&icon)symbol(c,p,{586,471},30,d.weatherCode,nightSky(d));
  const int x=portrait?48:icon?637:562;
  label(c,x,portrait?927:487,(portrait?752:1232)-x,text,portrait?38:41,
        d.weatherStale?p.warn:p.ink,portrait);
  outlook(c,p,d,classic::hourWindow(d),portrait,true);
  if(d.weatherFetchedAt||d.weatherValid)footer(c,p,portrait,banner,weatherFooter(d));
  c.clockBackdrop();
  clockTime(c,d,portrait);
}

inline void weatherPlot(Canvas& c,const Palette& p,const Data& d,const classic::HourWindow& hours,
                        bool portrait) {
  const int x=portrait?48:625,left=portrait?100:678,right=portrait?730:1210;
  const int top=portrait?653:192,bottom=portrait?894:478;
  classic::Scale scale;
  int first=-1,last=-1,span=0,count=0;
  for(int i=0;i<int(hours.size());++i) {
    if(!hours[i])continue;
    span=i+1;
    if(!std::isfinite(hours[i]->temp))continue;
    if(first<0)first=i;
    last=i;
    scale.add(hours[i]->temp);
    ++count;
  }
  const auto title=span?std::to_string(span)+"時間の気温予報  /  °C":"時間別の気温予報  /  °C";
  label(c,x,top-19,right-x,title+(count<span?"　欠測あり":""),22,p.muted);
  if(!span) {
    label(c,x,(top+bottom)/2,right-x,d.nowEpoch?"時間別予報未取得":"時計未同期",27,p.faint,true);
    return;
  }
  const auto px=[&](int i){return span==1?(left+right)/2:left+i*(right-left)/(span-1);};
  if(scale.valid()) {
    scale.low=std::floor(scale.low)-1;
    scale.high=std::ceil(scale.high)+1;
    scale.pad(4);
    for(int i=0;i<3;++i) {
      const int y=top+(bottom-top)*i/2;
      const float tick=scale.high+(scale.low-scale.high)*i/2;
      c.rect(left,y,right-left+1,1,p.rule);
      label(c,x,y+6,left-x-9,number(tick,tick==std::round(tick)?0:1),16,p.faint,false,true);
    }
  }else label(c,x,(top+bottom)/2,right-x,"気温未取得",26,p.faint,true);
  Point previous{};
  bool connected=false;
  for(int i=0;i<span;++i) {
    const auto* h=hours[i];
    const int xx=px(i);
    if(i==0||i==span-1||(span>3&&i==span/2)) {
      const int at=std::clamp(xx-39,x,portrait?674:1154);
      label(c,at,bottom+27,78,timeSlot(d.nowEpoch,i),16,p.faint,true);
    }
    // Keep all hourly precipitation probabilities, aligned with the plot.
    const bool rain=h&&classic::validRain(h->rainPct);
    label(c,xx-22,bottom+50,44,rain?number(h->rainPct)+"%":"--",16,rain?p.secondary:p.faint,true);
    if(!h||!std::isfinite(h->temp)) {connected=false;continue;}
    const Point point{xx,scale.project(h->temp,bottom,top)};
    if(connected)dashed(c,previous,point,p.secondary,1);
    c.circle(point,3,p.accent);
    if(i==first||i==last)
      label(c,xx-21,point.y-10,42,number(h->temp),17,p.ink,true);
    previous=point;
    connected=true;
  }
  label(c,x-8,bottom+50,36,"降水",16,p.faint);
}

inline std::string rainSummary(const Data& d,const classic::HourWindow& hours) {
  const auto peak=classic::rainPeak(hours);
  if(!peak.count)return "降水確率未取得";
  const std::string period=peak.value>0?
    classic::rainInterval(d.nowEpoch,classic::nextHour(d.nowEpoch)+peak.index*classic::hourSeconds):
    "表示期間内";
  return std::string(peak.count<int(hours.size())?"降水確率  取得分の最大 ":"最大降水確率 ")+
      number(peak.value)+"%　"+period;
}

inline void weather(Canvas& c,const Data& d,bool portrait,bool banner) {
  const auto p=palette(d);
  const bool fresh=!d.weatherLocation.expired;
  std::string context=subtitle(d,false);
  if(fresh&&d.weatherStale&&d.weatherFetchedAt>0){
    context=home::locationTitle(d.location,d.weatherLocation)+
       "　・　前回取得 "+classic::timeLabel(d.weatherFetchedAt)+"　・　旧データ";
    if(!d.weatherLocation.status.empty())context+="　・　"+d.weatherLocation.status;
  }
  header(c,p,portrait,"天気",context,d.weatherLocation.warning||d.weatherStale);
  if(!fresh) {
    emptyState(c,p,portrait,"地点情報が失効しました","最新の位置情報または天気データの取得を待っています。");
    footer(c,p,portrait,banner,"天気を表示できません");
    return;
  }
  const bool valid=currentWeather(d);
  const auto value=valid?temperatureText(d.temperature):"--";
  const bool icon=fresh&&weatherVisual(d.weatherCode).kind!=WeatherKind::Unknown;
  const int room=portrait?(icon?474:704):(icon?398:531);
  const int unit=measure("°C",40);
  const int px=fitSize(value,portrait?180:164,room-unit-15);
  const int y=portrait?350:339;
  label(c,48,y,room-unit-15,value,px,p.ink);
  const int unitX=63+measure(value,px);
  label(c,unitX,y-3,unit,"°C",40,p.muted);
  if(icon) {
    const int radius=portrait?70:55;
    const int x=std::max(portrait?610:444,unitX+unit+18+radius);
    symbol(c,p,{x,portrait?264:231},radius,d.weatherCode,nightSky(d));
  }
  const auto condition=!fresh?"天気を表示できません":!valid?"現在気温未取得":
    d.condition.empty()?"天気未取得":d.condition;
  label(c,48,y+51,portrait?704:537,condition,34,valid?p.muted:p.warn);
  const auto& today=d.forecast.front();
  const auto dailyTemperature=[&](float v){return fresh&&today.valid&&std::isfinite(v)?number(v)+"°":"--";};
  const auto humidity=fresh&&d.weatherHumidityValid&&d.weatherHumidity>=0&&d.weatherHumidity<=100?
    number(d.weatherHumidity)+"%":"--";
  const bool wind=fresh&&std::isfinite(d.weatherWindSpeed);
  constexpr const char* directions[]={"北","北東","東","南東","南","南西","西","北西"};
  const auto direction=wind&&d.weatherWindDirection>=0&&d.weatherWindDirection<=360?
    std::string(directions[((d.weatherWindDirection+22)/45)%8])+"の風":"風向未取得";
  const auto measureAt=[&](int x,int y,const std::string& name,const std::string& text) {
    const int w=portrait?222:250;
    label(c,x,y,w,name,22,p.muted);
    label(c,x,y+(portrait?49:47),w,text,42,p.ink);
  };
  measureAt(48,portrait?485:467,"最高 / 最低",dailyTemperature(today.high)+" / "+dailyTemperature(today.low));
  measureAt(portrait?282:319,portrait?485:467,"湿度",humidity);
  measureAt(portrait?518:48,portrait?485:572,"風速  "+direction,wind?number(d.weatherWindSpeed,1)+" m/s":"--");
  const auto pressure=fresh&&std::isfinite(d.weatherPressure)?number(d.weatherPressure)+" hPa":"--";
  const auto feels=fresh&&std::isfinite(d.weatherFeelsLike)?number(d.weatherFeelsLike)+"°":"--";
  const auto hours=classic::hourWindow(d);
  if(portrait)
    label(c,48,581,704,"体感 "+feels+"　海面気圧 "+pressure+"　"+rainSummary(d,hours),20,p.muted);
  else {
    measureAt(319,572,"海面気圧",pressure);
    label(c,48,689,541,"体感 "+feels+"　"+rainSummary(d,hours),22,p.muted);
  }
  weatherPlot(c,p,d,hours,portrait);
  outlook(c,p,d,hours,portrait,false);
  std::string source="Open-Meteo";
  if(fresh&&d.weatherFetchedAt>0)source+="　取得 "+classic::timeLabel(d.weatherFetchedAt);
  footer(c,p,portrait,banner,source);
}
} // namespace observatory
} // namespace pixovue
