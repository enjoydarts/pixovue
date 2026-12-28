#pragma once

#include "ClassicHome.hpp"
#include "DailyRender.hpp"
#include "HomeServicesRender.hpp"
#include "InfraRender.hpp"
#include "InternetHealthRender.hpp"

namespace pixovue::portrait {
using controls::Palette;
using controls::Rect;
using home::caution;
using home::info;
using home::ink;
using home::muted;
using home::normal;
using home::Tone;

inline constexpr int edge=36, right=764, width=right-edge;
// Leave the attribution strip clear. The metric band and its hit boxes move together.
inline constexpr Rect primaryTap{edge,165,width,662};
inline constexpr Rect homeTiles{edge,877,width,238};
inline constexpr int pairedMetricsTop=839;
// Leave room for two lines of attribution above the single-line alert strip.
inline constexpr int footerRule=1156, footerFirst=1184, footerLeading=26;
inline constexpr Rect detailsTabs{edge,1076,width,62};
inline constexpr Rect pageBack{edge,994,168,60}, pageNext{right-168,994,168,60};
inline constexpr Rect clockTimeRect{home::portraitClockTimeRect.x,home::portraitClockTimeRect.y,
  home::portraitClockTimeRect.w,home::portraitClockTimeRect.h};
inline constexpr Rect railPrimary{48,150,704,500};
inline constexpr Rect railNext(int i){return {48,677+160*i,704,160};}
inline constexpr Rect costPrimary{48,150,704,810};
inline constexpr Rect costMetric(int i){return {48+240*i,995,224,165};}
inline constexpr Rect spacePrimary{48,150,704,570};
inline constexpr Rect spaceRows{48,742,704,304};
inline constexpr Rect spaceAux{48,1058,510,92};
inline constexpr Rect spaceHistory{575,1076,177,76};

inline void label(Canvas& c,int x,int baseline,int w,std::string_view value,
                  int preferred=28,Color color=muted,bool alignRight=false) {
  const auto fitted=uitext::fitText(value,w,preferred,std::min(preferred,std::max(18,preferred-6)),0);
  c.text(x,baseline,fitted.size,fitted.value,color,alignRight);
}
inline void centered(Canvas& c,int baseline,std::string_view text,int size=28,Color color=muted) {
  const auto fit=uitext::fitText(text,width,size,std::min(size,22),0);
  c.text(edge+width/2,baseline,fit.size,fit.value,color,false,true);
}
inline void line(Canvas& c,int baseline) {
  c.rect(edge,baseline,width,1,rgb(0x3a5363));
}
inline void panel(Canvas& c,Rect r,Color color=rgb(0x20374a)) {
  home::surface(c,r.x,r.y,r.w,r.h,color,12);
}
inline int measure(std::string_view value,int size);
inline void title(Canvas& c,std::string_view name,std::string_view context={},bool detail=false,
                  Color contextColor=muted) {
  const int left=detail?edge:48, span=800-2*left;
  const int y=detail?141:85;
  const int gap=24;
  const auto heading=uitext::fitText(name,span,detail?40:39,28,0);
  c.text(left,y,heading.size,heading.value,ink);
  const int room=span-measure(heading.value,heading.size)-gap;
  const bool sameLine=!detail&&room>0&&measure(context,25)<=room;
  if(!context.empty()){
    if(sameLine)
      label(c,800-left,y,room,context,25,contextColor,true);
    else label(c,left,y+39,span,context,26,contextColor);
  }
  if(!detail)c.alphaRect(left,context.empty()||sameLine?122:143,span,2,muted,56);
}
inline void footer(Canvas& c,std::string_view source) {
  if(source.empty())return;
  line(c,footerRule);
  const auto lines=uitext::wrapPixels(source,width,20,2);
  for(size_t i=0;i<lines.size();++i)c.text(edge,footerFirst+int(i)*footerLeading,20,lines[i],muted);
}
inline int measure(std::string_view value,int size) {
  const int source=size>=100?aa::SmoothFont::kClockSize:aa::SmoothFont::kUiSize;
  auto metric=aa::SmoothFont::measureScaled(value,size,source);
  if(!metric.complete&&source!=aa::SmoothFont::kUiSize)
    metric=aa::SmoothFont::measureScaled(value,size,aa::SmoothFont::kUiSize);
  return metric.complete?metric.advance:uitext::conservativeTextAdvance(value,size);
}
// The six feature homes share the same reading width, regardless of the
// presence of the alert strip. The device status overlay ends at y=44.
inline constexpr int featureLeft=48,featureWidth=704,featureRight=752;
inline void featureHeader(Canvas& c,std::string_view name,std::string_view context={}) {
  const int budget=context.empty()?featureWidth:475;
  const auto heading=uitext::fitText(name,budget,39,28,0);
  c.text(featureLeft,85,heading.size,heading.value,ink);
  if(!context.empty()){
    const int room=featureWidth-measure(heading.value,heading.size)-22;
    const auto note=uitext::fitText(context,room,26,20,0);
    c.text(featureRight-measure(note.value,note.size),85,note.size,note.value,muted);
  }
  c.alphaRect(featureLeft,122,featureWidth,2,muted,56);
}
inline void featureFooter(Canvas& c,std::string_view source) {
  if(source.empty())return;
  const bool single=measure(source,20)<=featureWidth;
  c.alphaRect(featureLeft,single?1174:1169,featureWidth,2,muted,56);
  if(single){
    c.text(featureLeft,1208,20,source,muted);
    return;
  }
  int px=20;
  while(px>16&&measure(source,px)>2*featureWidth-px)--px;
  const auto text=uitext::wrapPixels(source,featureWidth,px,2);
  for(size_t i=0;i<text.size();++i)c.text(featureLeft,1190+int(i)*23,px,text[i],muted);
}

// Measure the number and unit independently. Leave the unit at its natural
// baseline, including when the digits use the larger clock typeface.
inline void featureValue(Canvas& c,int x,int y,int w,std::string_view text,std::string_view unit,
                         int px,int unitPx,Color tone,Color unitTone,bool centered=false) {
  if(text=="--"||text.empty())unit={};
  const int suffix=unit.empty()?0:16+measure(unit,unitPx);
  while(px>24&&measure(text,px)+suffix>w)--px;
  const int digits=measure(text,px);
  const int left=centered?x+(w-digits-suffix)/2:x;
  c.text(left,y,px,text,tone);
  if(!unit.empty())c.text(left+digits+16,y+unitPx/9,unitPx,unit,unitTone);
}
inline void value(Canvas& c,int x,int baseline,int w,std::string_view amount,std::string_view unit={},
                  int preferred=118,Color color=ink,bool center=false) {
  if(amount.empty())amount="--";
  if(amount=="--")unit={};
  const int unitSize=preferred>=96?34:26;
  const int suffix=unit.empty()?0:14+measure(unit,unitSize);
  int size=preferred;
  while(size>20&&measure(amount,size)+suffix>w)--size;
  const int advance=measure(amount,size);
  // A full-width reading includes the unit in its optical group.
  const int left=(center||(x==edge&&w==width))?x+(w-advance-suffix)/2:x;
  label(c,left,baseline,w-suffix,amount,size,color);
  if(!unit.empty())label(c,left+advance+14,baseline+unitSize/9,suffix-14,unit,unitSize,muted);
}
// The same label, value and qualifier hierarchy as home::column. No
// background fill: the continuous scene gradient runs behind all values.
inline void column(Canvas& c,Rect area,std::string_view title,std::string_view amount,
                   std::string_view context={},Color color=ink) {
  const bool tight=area.h<140;
  const int mid=area.x+area.w/2;
  const int w=area.w-4;
  if(area.x==featureLeft)c.alphaRect(featureLeft,area.y-5,featureWidth,2,muted,48);
  else if(area.x==edge)c.alphaRect(edge,area.y-5,width,2,muted,48);
  else c.alphaRect(area.x-7,area.y+18,2,area.h-31,muted,42);
  const auto draw=[&](int y,std::string_view text,int preferred,int minimum,Color tone){
    const auto fit=uitext::fitText(text,w,preferred,minimum,0);
    c.text(mid,area.y+y,fit.size,fit.value,tone,false,true);
  };
  const bool note=!context.empty();
  const bool roomy=area.h>=220;
  // Content is centred within its column even when one column has no note.
  draw(tight?32:area.h*(note?23:30)/100+5,title,tight?22:roomy?29:27,18,muted);
  draw(area.h*(note?58:73)/100,amount,tight?32:note?(roomy?44:39):(roomy?52:46),tight?19:22,color);
  if(note)draw(area.h-(tight?12:roomy?25:18),context,tight?19:roomy?23:22,17,muted);
}
inline Rect tile(int index,int columns,int y=homeTiles.y,int height=120) {
  constexpr int gap=14;
  const int start=index*(width+gap)/columns;
  const int end=(index+1)*(width+gap)/columns-gap;
  return {edge+start,y,end-start,height};
}
inline Rect detailTile(int index,int count) {
  if(count<=3)return tile(index,count,homeTiles.y,homeTiles.h);
  return tile(index%2,2,pairedMetricsTop+index/2*150,137);
}
inline constexpr bool hasCompactMetrics(SceneId scene){
  return scene==SceneId::AirQuality||scene==SceneId::Earth||
         scene==SceneId::OutdoorConditions||scene==SceneId::CostOfLiving;
}
inline Rect detailTile(SceneId scene,int index,int count) {
  return hasCompactMetrics(scene)
      ?tile(index,count,988,160):detailTile(index,count);
}
inline Rect homePrimary(SceneId scene){
  return hasCompactMetrics(scene)
      ?Rect{edge,165,width,804}:primaryTap;
}
inline int homeRegionAt(SceneId scene,int x,int y) {
  if(!home::hasDetail(scene)||scene==SceneId::SpaceWeather||home::usesServiceLayout(scene))return -1;
  if(scene==SceneId::Transit){
    if(railPrimary.contains(x,y))return 0;
    for(int i=0;i<3;++i)if(railNext(i).contains(x,y))return i+1;
    return -1;
  }
  if(homePrimary(scene).contains(x,y))return 0;
  const auto count=home::detailColumns(scene);
  for(int i=0;i<count;++i){
    if(scene==SceneId::AirQuality&&i==2)continue;
    if(detailTile(scene,i,count).contains(x,y))return i+1;
  }
  return -1;
}
inline void tabButton(Canvas& c,const Palette& p,Rect box,const char* label,bool active) {
  controls::button(c,p,box,label,active);
  if(active)home::portraitSelection(c,box,rgb(0x10252b));
}
template<size_t N>
inline void tabs(Canvas& c,const Palette& p,Rect row,const char* const (&labels)[N],int active) {
  for(size_t i=0;i<N;++i)
    tabButton(c,p,controls::rowButton(row,int(i),int(N),10),labels[i],int(i)==active);
}
inline void paging(Canvas& c,const Palette& p,int current,int count,Rect back=pageBack,Rect next=pageNext) {
  if(count<=1)return;
  controls::button(c,p,back,"前へ",false);
  controls::button(c,p,next,"次へ",false);
  c.text(400,back.y+40,24,std::to_string(current+1)+" / "+std::to_string(count),muted,false,true);
}
inline bool pageTouch(int& page,int x,int y,int count,Rect back=pageBack,Rect next=pageNext) {
  if(count<=1)return false;
  if(back.contains(x,y))page=(page+count-1)%count;
  else if(next.contains(x,y))page=(page+1)%count;
  else return false;
  return true;
}
inline std::string locationContext(std::string_view name,const home::LocationFreshness& location) {
  auto text=home::locationTitle(name,location);
  if(!location.status.empty()){
    if(!text.empty())text+="　・　";
    text+=location.status;
  }
  return text;
}
inline bool nightSky(const Data& d) {
  return d.daylightKnown?!d.daylight:d.minuteOfDay<360||d.minuteOfDay>=1200;
}
inline void drawClockTime(Canvas& c,const Data& d,bool night=false) {
  value(c,clockTimeRect.x,night?560:387,clockTimeRect.w,d.time,{},night?249:260,night?rgb(0xb48066):ink,true);
}
// Centre the complete pair, including the icon or gauge, using the actual
// digit width. A missing illustration must not leave an empty right column.
inline int pairedReading(Canvas& c,int y,std::string_view amount,std::string_view unit,
                         int size,int radius,Color tone=ink) {
  const int gap=radius?48:0;
  const int available=width-gap-2*radius;
  const int suffix=amount=="--"?0:14+measure(unit,34);
  while(size>96&&measure(amount,size)+suffix>available)--size;
  const int w=std::min(available,measure(amount,size)+suffix);
  const int x=edge+(available-w)/2;
  value(c,x,y,w,amount,unit,size,tone);
  return x+w+gap+radius;
}
inline void temperatureReading(Canvas& c,int y,std::string_view amount,int size,int radius,int code,bool night) {
  const bool icon=weatherVisual(code).kind!=WeatherKind::Unknown;
  const int x=pairedReading(c,y,amount,"°C",size,icon?radius+9:0);
  if(icon)skyIcon(c,{x,y-size*37/100},radius,code,night,rgb(0x20374a));
}
inline void currentWeatherPanel(Canvas& c,const Data& d,int y,int height,bool prominent=false) {
  const bool valid=currentWeather(d);
  const bool location=!d.weatherLocation.expired;
  centered(c,y+36,location&&!d.condition.empty()?d.condition:"現在の天気",34,ink);
  temperatureReading(c,y+(prominent?188:224),valid?number(d.temperature):"--",
                     prominent?148:196,prominent?66:87,location?d.weatherCode:-1,nightSky(d));
  if(!prominent) {
    const auto feels=location&&std::isfinite(d.weatherFeelsLike)?number(d.weatherFeelsLike)+"°":"--";
    const auto humidity=location&&d.weatherHumidityValid&&std::isfinite(d.weatherHumidity)?number(d.weatherHumidity)+"%":"--";
    centered(c,y+height-12,"体感 "+feels+"　　湿度 "+humidity,29,info);
  }
}
inline void clock(Canvas& c,const Data& d,bool night) {
  if(night)c.fill(rgb(0x0e1018));
  else home::background(c,Tone::Blue,d.theme==Theme::Dark||(d.theme==Theme::Auto&&nightSky(d)));
  const Color tone=night?rgb(0xb48066):ink;
  const Color secondary=night?rgb(0xa08378):muted;
  const auto date=uitext::fitText(d.date.empty()?"時計":d.date,450,38,26,0);
  if(night){
    c.text(48,85,39,"夜間時計",tone);
    c.text(400,262,date.size,date.value,secondary,false,true);
  }else c.text(48,85,date.size,date.value,tone);
  c.alphaRect(48,122,704,2,secondary,48);
  c.clockBackdrop();
  drawClockTime(c,d,night);
  const auto place=locationContext(d.location,d.weatherLocation);
  const auto location=uitext::fitText(place,704,32,24,0);
  c.text(400,night?648:470,location.size,location.value,secondary,false,true);
  const bool valid=currentWeather(d);
  const bool placeValid=!d.weatherLocation.expired;
  const auto condition=placeValid&&!d.condition.empty()?d.condition:std::string("現在の天気");
  if(!night && placeValid && weatherVisual(d.weatherCode).kind!=WeatherKind::Unknown)
    skyIcon(c,{179,610},69,d.weatherCode,nightSky(d),rgb(0x21394c));
  if(night){
    if(valid)featureValue(c,48,838,704,number(d.temperature),"°C",98,40,tone,secondary,true);
    centered(c,valid?906:824,nightWeatherSummary(d,false),34,secondary);
    c.alphaRect(48,966,704,2,secondary,42);
    const auto hours=classic::hourWindow(d);
    if(std::none_of(hours.begin(),hours.begin()+4,[](const auto* hour){
      return hour&&(std::isfinite(hour->temp)||classic::validRain(hour->rainPct));
    })){
      centered(c,1078,"時間別予報は未取得",27,secondary);
      return;
    }
    for(int i=0;i<4;++i){
      const int x=136+176*i;
      const auto* h=hours[i];
      c.text(x,1045,27,classic::hourLabel(d.nowEpoch,classic::nextHour(d.nowEpoch)+i*classic::hourSeconds),secondary,false,true);
      c.text(x,1118,48,h&&std::isfinite(h->temp)?number(h->temp)+"°":"--",tone,false,true);
      c.text(x,1164,24,h&&classic::validRain(h->rainPct)?number(h->rainPct)+"%":"--",secondary,false,true);
    }
    return;
  }
  featureValue(c,318,646,434,valid?number(d.temperature):"--","°C",145,65,tone,tone);
  label(c,322,720,430,condition,43,ink);
  c.alphaRect(48,790,704,2,secondary,48);
  label(c,48,859,260,"今後4時間",34,tone);
  label(c,752,859,320,"気温 / 降水確率",26,secondary,true);
  const auto hours=classic::hourWindow(d);
  const int64_t start=classic::nextHour(d.nowEpoch);
  for(int i=0;i<4;++i) {
    const int center=136+176*i;
    const auto* row=hours[i];
    c.text(center,935,30,classic::hourLabel(d.nowEpoch,start+i*classic::hourSeconds),secondary,false,true);
    if(row&&row->weatherCode>=0&&!night)skyIcon(c,{center,1002},35,row->weatherCode,classic::isNight(*row),rgb(0x20374a));
    c.text(center,1102,54,row&&std::isfinite(row->temp)?number(row->temp)+"°":"--",tone,false,true);
    c.text(center,1153,27,row&&classic::validRain(row->rainPct)?number(row->rainPct)+"%":"--",night?secondary:info,false,true);
  }
  if(!night&&(d.weatherFetchedAt>0||d.weatherValid))featureFooter(c,weatherFooter(d));
}
inline void weather(Canvas& c,const Data& d) {
  featureHeader(c,"天気");
  const bool fresh=!d.weatherLocation.expired;
  label(c,48,191,704,locationContext(d.location,d.weatherLocation),30,
        d.weatherLocation.warning||d.weatherStale?caution:muted);
  const bool icon=fresh&&weatherVisual(d.weatherCode).kind!=WeatherKind::Unknown;
  featureValue(c,48,416,icon?453:704,currentWeather(d)?number(d.temperature):"--","°C",218,62,ink,ink);
  if(icon)skyIcon(c,{627,325},85,d.weatherCode,nightSky(d),rgb(0x20374a));
  label(c,48,496,704,fresh&&!d.condition.empty()?d.condition:"現在の天気を取得できません",41,ink);
  c.alphaRect(48,538,704,2,muted,56);
  label(c,48,602,478,"気温と降水確率",33,ink);
  label(c,752,602,210,"降水 0-100%",23,info,true);
  const auto hours=classic::hourWindow(d);
  classic::Scale scale;
  size_t last=0;
  for(size_t i=0;i<hours.size();++i)if(hours[i]){
    scale.add(hours[i]->temp);
    last=i+1;
  }
  scale.pad(4);
  if(last) {
    constexpr int left=126,top=653,bottom=894,span=620;
    for(int i=0;i<=3;++i){
      const int y=top+(bottom-top)*i/3;
      c.rect(left,y,span,1,rgb(0x3a5363));
      if(scale.valid())c.text(left-12,y+8,22,number(scale.high-(scale.high-scale.low)*i/3)+"°",muted,true);
    }
    const int step=span/int(last);
    bool previous=false;
    Point prev{};
    for(int i=0;i<int(last);++i){
      const int x=left+step*i+step/2;
      const auto* h=hours[i];
      if(h&&classic::validRain(h->rainPct)){
        const int bar=std::max(2,int(std::lround(h->rainPct*(bottom-top)/100)));
        c.rect(x-12,bottom-bar,24,bar,classic::barBlue);
      }
      if(h&&std::isfinite(h->temp)){
        const Point current{x,scale.project(h->temp,bottom,top)};
        if(previous)c.line(prev,current,classic::chartWarm,4);
        c.circle(current,4,classic::chartWarm);
        prev=current;
      }
      previous=h&&std::isfinite(h->temp);
      if((i%3==0&&i+1<int(last))||i+1==int(last))
        c.text(x,bottom+44,23,classic::hourLabel(d.nowEpoch,classic::nextHour(d.nowEpoch)+i*classic::hourSeconds),muted,false,true);
    }
  }else centered(c,775,d.nowEpoch?"時間別予報未取得":"時計未同期",30);
  const auto feels=fresh&&std::isfinite(d.weatherFeelsLike)?number(d.weatherFeelsLike)+"°":"--";
  const auto humidity=fresh&&d.weatherHumidityValid&&std::isfinite(d.weatherHumidity)?number(d.weatherHumidity)+"%":"--";
  const bool wind=fresh&&std::isfinite(d.weatherWindSpeed);
  const bool pressure=fresh&&std::isfinite(d.weatherPressure);
  const auto& today=d.forecast.front();
  const auto peak=classic::rainPeak(hours);
  constexpr const char* directions[]={"北","北東","東","南東","南","南西","西","北西"};
  const auto direction=wind&&d.weatherWindDirection>=0&&d.weatherWindDirection<=360?
    std::string(directions[((d.weatherWindDirection+22)/45)%8])+"の風":"風向未取得";
  column(c,tile(0,3,979,166),"体感 / 湿度",feels+"　"+humidity,
    fresh&&today.valid&&std::isfinite(today.low)&&std::isfinite(today.high)?
    "最低 "+number(today.low)+"°　最高 "+number(today.high)+"°":"日別未取得");
  column(c,tile(1,3,979,166),"風速",wind?number(d.weatherWindSpeed,1)+" m/s":"未取得",direction);
  column(c,tile(2,3,979,166),"海面気圧",pressure?number(d.weatherPressure)+" hPa":"未取得",
    peak.count?"最大降水確率 "+number(peak.value)+"%":"モデル値");
  featureFooter(c,weatherFooter(d));
}
inline void forecast(Canvas& c,const Data& d) {
  featureHeader(c,"週間予報");
  label(c,48,187,704,locationContext(d.location,d.weatherLocation),30,
        d.weatherLocation.warning||d.weatherStale?caution:muted);
  const int count=d.weatherForecastDays==7?7:5;
  const auto& today=d.forecast.front();
  const bool valid=today.valid&&!d.weatherLocation.expired;
  featureValue(c,48,337,265,valid&&std::isfinite(today.high)?number(today.high):"--","°",142,52,ink,ink);
  label(c,330,259,243,"今日の最高",33,ink);
  label(c,330,335,160,valid&&std::isfinite(today.low)?number(today.low)+"°":"--",56,info);
  label(c,496,333,80,"最低",29);
  if(valid&&today.weatherCode>=0)skyIcon(c,{671,281},55,today.weatherCode,false,rgb(0x20374a));
  label(c,48,425,162,"日付",26);
  label(c,275,425,350,"最低　〜　最高",26);
  label(c,752,425,150,"降水確率",26,info,true);
  classic::Scale scale;
  for(int i=0;i<count;++i)if(d.forecast[i].valid&&!d.weatherLocation.expired){
    scale.add(d.forecast[i].low);
    scale.add(d.forecast[i].high);
  }
  scale.pad(4);
  const int step=count==7?99:138;
  for(int i=0;i<count;++i){
    const int y=450+step*i;
    const int middle=y+step/2;
    const auto& day=d.forecast[i];
    line(c,y);
    label(c,48,middle+12,110,i==0?"今日":classic::forecastDate(d.nowEpoch,i),27,ink);
    if(!day.valid||d.weatherLocation.expired){
      label(c,264,middle+12,312,"予報未取得",24,muted);
      continue;
    }
    if(day.weatherCode>=0)skyIcon(c,{180,middle-2},23,day.weatherCode,false,rgb(0x20374a));
    label(c,304,middle+12,97,std::isfinite(day.low)?number(day.low)+"°":"--",28,info,true);
    label(c,618,middle+12,88,std::isfinite(day.high)?number(day.high)+"°":"--",28,classic::chartWarm,true);
    if(scale.valid()&&std::isfinite(day.low)&&std::isfinite(day.high)&&day.low<=day.high) {
      const int lo=scale.project(day.low,322,528),hi=scale.project(day.high,322,528);
      c.rect(322,middle-2,206,4,rgb(0x3a5363));
      if(lo==hi)c.circle({lo,middle},5,classic::chartWarm);
      else c.line({lo,middle},{hi,middle},mix(info,classic::chartWarm,.65f),8);
    }
    label(c,right,middle+12,115,classic::validRain(day.precipitationPct)?number(day.precipitationPct)+"%":"--",26,info,true);
  }
  featureFooter(c,weatherFooter(d,std::to_string(count)+"日間予報"));
}
inline void markets(Canvas& c,const Data& d) {
  featureHeader(c,d.marketName);
  label(c,48,195,704,d.marketObserved+"　"+d.marketStatus,32,muted);
  const bool pct=d.marketChangeValid&&std::isfinite(d.marketChangePct);
  const Color move=!pct?muted:d.marketChangePct>=0?normal:home::issue;
  const auto separator=d.marketName.find(" / ");
  // Base and quote currencies are present in configured FX names.
  const auto unit=separator!=std::string::npos&&d.marketName.size()==separator+6?std::string_view(d.marketName).substr(separator+3):std::string_view{};
  featureValue(c,48,409,704,d.marketValid?number(d.marketValue,2):"--",unit,185,42,ink,muted);
  label(c,48,477,704,pct?(d.marketAbsoluteChangeValid?number(d.change,2,true)+"　":"")+number(d.marketChangePct,2,true)+"%":"前日比未取得",36,move);
  c.alphaRect(48,521,704,2,muted,56);
  const auto count=std::min(d.seriesCount,d.series.size());
  const bool complete=count>=2&&std::all_of(d.series.begin(),d.series.begin()+count,[](float v){return std::isfinite(v);});
  const auto range=std::minmax_element(d.series.begin(),d.series.begin()+count);
  label(c,48,587,704,count?"直近 "+std::to_string(count)+" 営業日":"価格推移",35,ink);
  label(c,48,632,704,unit.empty()?"価格推移":"価格推移（"+std::string(unit)+"）",26,muted);
  classic::Scale scale;
  for(size_t i=0;i<count;++i)scale.add(d.series[i]);
  if(scale.valid()){
    constexpr int left=174,span=568,top=684,bottom=898;
    scale.pad(std::max(0.01f,std::abs(scale.high)*0.001f));
    for(int i=0;i<4;++i){
      const int y=top+i*(bottom-top)/3;
      c.alphaRect(left,y,span,1,muted,71);
      label(c,left-14,y+8,118,number(scale.high-(scale.high-scale.low)*i/3,2),22,muted,true);
    }
    bool previous=false;
    Point last{};
    for(size_t i=0;i<count;++i){
      if(!std::isfinite(d.series[i])){previous=false;continue;}
      const Point point{left+(count>1?int(i*span/(count-1)):span/2),scale.project(d.series[i],bottom,top)};
      if(previous)c.line(last,point,move,4);
      c.circle(point,5,move);
      last=point;previous=true;
    }
    if(count>1){
      label(c,left,948,232,std::to_string(count-1)+" 営業日前",23);
      label(c,752,948,232,"最終営業日",23,muted,true);
    }else centered(c,948,"1営業日分",24);
  }else centered(c,789,"系列データなし",31);
  column(c,tile(0,3,990,160),"前日終値",d.marketValid&&d.marketAbsoluteChangeValid?number(d.marketValue-d.change,2):"--");
  column(c,tile(1,3,990,160),"期間高値",complete?number(*range.second,2):"--");
  column(c,tile(2,3,990,160),"期間安値",complete?number(*range.first,2):"--");
}
inline void indoor(Canvas& c,const Data& d) {
  featureHeader(c,"室内環境");
  const bool temperature=d.indoorValid&&std::isfinite(d.indoorTemperature);
  const bool humidity=d.humidityValid&&std::isfinite(d.humidity)&&d.humidity>=0&&d.humidity<=100;
  const bool compare=temperature&&!d.indoorStale&&std::isfinite(d.indoorOutdoorDelta);
  label(c,48,219,250,d.indoorStale?"室温　旧データ":"室温",34,d.indoorStale?caution:muted);
  label(c,752,219,420,d.indoorObserved,27,d.indoorStale?caution:muted,true);
  featureValue(c,48,430,704,temperature?number(d.indoorTemperature,1):"--","°C",213,74,
               d.indoorStale?muted:ink,d.indoorStale?muted:normal);
  c.alphaRect(48,494,704,2,muted,48);
  label(c,48,559,250,"相対湿度",31);
  label(c,752,559,420,humidity?number(d.humidity)+" %":"--",43,humidity?normal:muted,true);
  c.alphaRect(48,603,704,2,muted,48);
  const auto difference=compare?std::round(d.indoorOutdoorDelta*10)/10:0;
  const auto description=compare?(difference==0?std::string("同じ温度"):
    "室内が "+number(std::abs(difference),1)+"° "+(difference>0?"高い":"低い")):
    temperature?home::comparisonMessage(d.indoorComparison):std::string("室温未取得");
  label(c,48,671,230,compare?"外気 "+number(d.temperature)+"°":"外気との差",30);
  label(c,752,671,460,description,31,compare?ink:muted,true);
  c.alphaRect(48,712,704,2,muted,48);
  label(c,48,794,400,"直近6時間の室温",35,ink);
  classic::Scale scale;
  size_t count=0; bool dashed=false,missing=false; int64_t last=0;
  const auto slots=std::min(d.indoorSeriesCount,d.indoorSeries.size());
  for(size_t i=0;i<slots;++i) {
    const auto at=d.indoorTimes[i];
    if(!std::isfinite(d.indoorSeries[i])||at<=0||at>d.nowEpoch||d.nowEpoch-at>6*3600)continue;
    scale.add(d.indoorSeries[i]); ++count;
    if(last>0){const auto gap=at-last; if(gap>900&&gap<=3600)dashed=true; if(gap>3600)missing=true;}
    last=at;
  }
  if(count>=2) {
    if(dashed)label(c,752,794,360,"破線は観測間隔が長い区間",21,muted,true);
    scale.pad(3);
    constexpr int left=116,top=848,bottom=1083,span=636;
    for(int i=0;i<=3;++i){
      const int y=top+i*(bottom-top)/3;
      c.rect(left,y,span,1,rgb(0x3a5363));
      c.text(left-10,y+7,21,number(scale.high-(scale.high-scale.low)*i/3,1)+"°",muted,true);
    }
    Point previous{}; int64_t previousAt=0;
    for(size_t i=0;i<slots;++i){
      const auto at=d.indoorTimes[i];
      if(!std::isfinite(d.indoorSeries[i])||at<=0||at>d.nowEpoch||d.nowEpoch-at>6*3600)continue;
      const Point point{left+int((at-(d.nowEpoch-6*3600))*span/(6*3600)),scale.project(d.indoorSeries[i],bottom,top)};
      if(previousAt>0 && at>previousAt){
        const auto gap=at-previousAt;
        if(gap<=900)c.line(previous,point,normal,4);
        else if(gap<=6*3600)for(int k=0;k<8;k+=2){
          const auto p=[&](int t){return Point{previous.x+(point.x-previous.x)*t/8,previous.y+(point.y-previous.y)*t/8};};
          c.line(p(k),p(k+1),muted,2);
        }
      }
      c.circle(point,4,normal); previous=point; previousAt=at;
    }
    c.text(left,1132,22,"6時間前",muted);
    c.text(left+span,1132,22,"現在",muted,true);
    if(missing)centered(c,1162,"欠測あり",22,caution);
  } else if(count==1){
    centered(c,940,"履歴を蓄積中",36,ink);
    centered(c,1005,"次の観測値から推移を表示します",25);
  } else centered(c,940,"室温の時系列未取得",30);
  featureFooter(c,compare?"Vistink　・　外気は Open-Meteo モデル値、温度差は推定":"Vistink");
}
inline void astronomy(Canvas& c,const Data& d) {
  featureHeader(c,"月と太陽");
  label(c,48,193,704,d.location+"　"+d.date,30);
  char* end=nullptr;
  const auto age=std::strtod(d.moonAge.c_str(),&end);
  const bool valid=d.astroValid&&end!=d.moonAge.c_str()&&!*end&&age>=0&&age<29.531;
  label(c,48,265,704,"月齢",31);
  featureValue(c,48,449,704,valid?d.moonAge:"--","日",175,58,ink,muted);
  constexpr int radius=193;
  constexpr Point center{400,701};
  c.circle(center,radius,rgb(0x38475f));
  if(valid){
    const double phase=age/29.53059,terminator=std::cos(phase*6.283185307179586);
    for(int y=1-radius;y<radius;++y){
      const int half=int(std::sqrt(radius*radius-y*y)),limb=int(std::round(terminator*half));
      if(half>limb)c.rect(center.x+(phase<=.5?limb:-half),center.y+y,half-limb+1,1,rgb(0xe4d9b2));
    }
  }else c.text(center.x,center.y+20,62,"--",muted,false,true);
  centered(c,951,valid?"月齢から計算した月相":"月齢未取得",26);
  for(int i=0;i<2;++i){
    const int left=48+360*i;
    c.alphaRect(left,983,344,2,muted,56);
    label(c,left,1032,344,i?"日の入り":"日の出",30);
    label(c,left,1100,344,d.astroValid?(i?d.sunset:d.sunrise):"--",54,ink);
    label(c,left,1140,344,"JST",24);
  }
}
inline void traffic(Canvas& c,const Data& d,bool detail) {
  const bool expired=d.trafficLocation.expired;
  const auto area=trafficAreaLabel(d);
  if(detail)title(c,"道路交通",area+"　"+d.trafficObserved,true,d.trafficLocation.warning?caution:muted);
  else{
    featureHeader(c,"道路交通");
    label(c,48,192,704,area+"　"+d.trafficObserved,31,d.trafficLocation.warning?caution:muted);
  }
  const auto text=expired?std::string("位置の再取得待ち"):trafficLocationText(d,d.traffic.empty()?d.trafficWait:d.traffic);
  const auto* road=expired||d.trafficRoads.empty()?nullptr:&d.trafficRoads.front();
  const char* captions[]={"渋滞","事故","規制","通行止め"};
  const unsigned counts[]={d.trafficCongestion,d.trafficAccident,d.trafficRestrictions,d.trafficClosures};
  const auto countKnown=[&](int i){return !expired&&(i==2?d.trafficRestrictionCountValid:d.trafficOverviewValid);};
  const auto wasEllipsized=[](const std::vector<std::string>& rows){
    return !rows.empty()&&rows.back().size()>=3&&rows.back().compare(rows.back().size()-3,3,"…")==0;
  };
  if(!detail){
    if(road){
      const auto name=uitext::wrapPixels(road->name,704,34,4);
      for(size_t i=0;i<name.size();++i)c.text(48,268+int(i)*40,34,name[i],ink);
      if(road->delayValid||road->affectedValid)
        featureValue(c,48,492,704,road->delayValid?std::to_string(road->delayMinutes):number(road->affectedKm,1),
                     road->delayValid?"分":"km",148,62,caution,caution);
      else label(c,48,453,704,"影響量未取得",54,muted);
      label(c,48,553,704,road->delayValid?"遅延":road->affectedValid?"影響区間":"道路情報",34);
      const auto rows=uitext::wrapPixels(text.empty()?"交通情報を取得できません":text,704,24,6);
      for(size_t i=0;i<rows.size();++i)c.text(48,585+int(i)*30,24,rows[i],ink);
      if(wasEllipsized(rows))label(c,48,761,704,"詳細の末尾を省略",17,caution);
    }else{
      const auto rows=uitext::wrapPixels(text.empty()?"交通情報を取得できません":text,704,24,12);
      for(size_t i=0;i<rows.size();++i)c.text(48,349+int(i)*32,24,rows[i],ink);
      if(wasEllipsized(rows))label(c,48,733,704,"詳細の末尾を省略",17,caution);
    }
    for(int j=0;j<4;++j){
      const int i=3-j,top=778+j*94;
      c.alphaRect(48,top,704,2,muted,56);
      label(c,48,top+71,380,captions[i],34,ink);
      label(c,752,top+72,312,countKnown(i)?std::to_string(counts[i])+" 件":"未取得",39,
            !countKnown(i)?muted:counts[i]?caution:ink,true);
    }
  }else{
    for(int i=0;i<4;++i)
      column(c,tile(i,4,216,118),captions[i],countKnown(i)?std::to_string(counts[i])+"件":"--",{},
             countKnown(i)&&counts[i]?caution:ink);
    const auto n=expired?0:std::min<size_t>(5,d.trafficRoads.size());
    for(size_t i=0;i<n;++i){
      const auto& item=d.trafficRoads[i];
      const int y=360+int(i)*100;
      line(c,y);
      const auto nameLines=uitext::wrapPixels(item.name,width,22,2);
      for(size_t row=0;row<nameLines.size();++row)c.text(edge,y+25+int(row)*24,22,nameLines[row],ink);
      const auto impact=item.delayValid?"遅延 "+std::to_string(item.delayMinutes)+"分":item.affectedValid?number(item.affectedKm,1)+" km":"";
      const int impactY=y+(nameLines.size()>1?64:43);
      if(!impact.empty())label(c,edge,impactY,width,impact,19,caution);
      std::string events;
      for(int j=0;j<4;++j){
        const unsigned reports[]={item.congestion,item.accident,item.restrictions,item.closures};
        if(reports[j])events+=std::string(captions[j])+" "+std::to_string(reports[j])+"件　";
      }
      const auto eventLines=uitext::wrapPixels(events.empty()?"報告中の事象なし":events,width,14,2);
      const int eventY=impact.empty()?impactY:impactY+18;
      for(size_t row=0;row<eventLines.size();++row)c.text(edge,eventY+int(row)*14,14,eventLines[row],muted);
    }
    const int y=384+int(n)*100;
    const int bodyY=y+(d.trafficRoadsTruncated?43:31);
    if(d.trafficRoadsTruncated)label(c,edge,y,width,"影響の大きい路線を表示しています",19);
    const auto rows=uitext::wrapPixels(text.empty()&&!n?"個別の道路情報を取得できません":text,
      width,20,std::clamp((1128-bodyY)/38,1,6));
    for(size_t i=0;i<rows.size();++i)c.text(edge,bodyY+int(i)*25,20,rows[i],ink);
    if(wasEllipsized(rows))label(c,edge,1134,width,"事象詳細の末尾を省略",16,caution);
  }
  footer(c,d.trafficAttribution);
}
inline void news(Canvas& c,const Data& d) {
  featureHeader(c,"ニュース");
  label(c,48,192,704,d.publisher.empty()?"Sifto":d.publisher,28);
  news_layout::draw(c,d,true);
  featureFooter(c,d.newsExcerpt?"Sifto　・　配信元の抜粋":"Sifto");
}
enum class Startup { Initial, Connecting, WaitingForTime };
inline void startup(Canvas& c,Startup stage){
  home::background(c,Tone::Blue,true);
  featureHeader(c,"Pixovue");
  centered(c,513,stage==Startup::Initial?"初期設定":stage==Startup::Connecting?"接続中":"時刻を確認中",61,ink);
  c.alphaRect(48,616,704,2,muted,56);
  centered(c,710,stage==Startup::Initial?"Wi-Fi を設定してください":stage==Startup::Connecting?
      "保存した接続設定を読み込みました":"時刻の同期を待っています",30,muted);
}
inline bool classic(Canvas& c,SceneId scene,const Data& d,bool detail=false,bool notification=false) {
  (void)notification;
  if(scene==SceneId::Clock||scene==SceneId::Night){
    clock(c,d,scene==SceneId::Night);
    return true;
  }
  if(scene!=SceneId::Weather&&scene!=SceneId::Forecast&&scene!=SceneId::Markets&&scene!=SceneId::Indoor&&
     scene!=SceneId::Astronomy&&scene!=SceneId::Traffic&&scene!=SceneId::News)return false;
  const bool dark=d.theme==Theme::Dark||(d.theme==Theme::Auto&&nightSky(d));
  home::background(c,scene==SceneId::Indoor?Tone::Green:Tone::Blue,dark);
  switch(scene){
    case SceneId::Weather:weather(c,d);break;
    case SceneId::Forecast:forecast(c,d);break;
    case SceneId::Markets:markets(c,d);break;
    case SceneId::Indoor:indoor(c,d);break;
    case SceneId::Astronomy:astronomy(c,d);break;
    case SceneId::Traffic:traffic(c,d,detail);break;
    case SceneId::News:news(c,d);break;
    default:break;
  }
  return true;
}

} // namespace pixovue::portrait

#include "PortraitObservations.hpp"
#include "PortraitDaily.hpp"
#include "PortraitServices.hpp"
#include "PortraitInfra.hpp"
