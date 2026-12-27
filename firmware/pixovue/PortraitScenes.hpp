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
inline void title(Canvas& c,std::string_view name,std::string_view context={},bool detail=false,
                  Color contextColor=muted) {
  const int y=detail?141:89;
  label(c,edge,y,width,name,42,ink);
  label(c,edge,y+39,width,context,26,contextColor);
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
inline int homeRegionAt(SceneId scene,int x,int y) {
  if(!home::hasDetail(scene)||scene==SceneId::SpaceWeather||home::usesServiceLayout(scene))return -1;
  if(scene==SceneId::Transit){
    if(railPrimary.contains(x,y))return 0;
    for(int i=0;i<3;++i)if(railNext(i).contains(x,y))return i+1;
    return -1;
  }
  if(primaryTap.contains(x,y))return 0;
  const auto count=home::detailColumns(scene);
  for(int i=0;i<count;++i){
    if(scene==SceneId::AirQuality&&i==2)continue;
    if(detailTile(i,count).contains(x,y))return i+1;
  }
  return -1;
}
template<size_t N>
inline void tabs(Canvas& c,const Palette& p,Rect row,const char* const (&labels)[N],int active) {
  for(size_t i=0;i<N;++i)
    controls::button(c,p,controls::rowButton(row,int(i),int(N),10),labels[i],int(i)==active);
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
  value(c,clockTimeRect.x,387,clockTimeRect.w,d.time,{},260,night?rgb(0xb48066):ink,true);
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
  c.text(48,85,date.size,date.value,tone);
  c.alphaRect(48,122,704,2,secondary,48);
  c.clockBackdrop();
  drawClockTime(c,d,night);
  const auto place=locationContext(d.location,d.weatherLocation);
  const auto location=uitext::fitText(place,704,32,24,0);
  c.text(400,470,location.size,location.value,secondary,false,true);
  const bool valid=currentWeather(d);
  const bool placeValid=!d.weatherLocation.expired;
  const auto condition=placeValid&&!d.condition.empty()?d.condition:std::string("現在の天気");
  if(!night && placeValid && weatherVisual(d.weatherCode).kind!=WeatherKind::Unknown)
    skyIcon(c,{179,610},69,d.weatherCode,nightSky(d),rgb(0x21394c));
  featureValue(c,night?48:318,646,night?704:434,valid?number(d.temperature):"--","°C",
               145,65,tone,night?secondary:tone,night);
  if(night)centered(c,720,condition,43,secondary);
  else label(c,322,720,430,condition,43,ink);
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
  title(c,"天気",locationContext(d.location,d.weatherLocation),false,
        d.weatherLocation.warning||d.weatherStale?caution:muted);
  currentWeatherPanel(c,d,178,306);
  label(c,edge,552,width,"時間別の気温と降水確率",32,ink);
  label(c,right,552,168,"棒 0-100%",22,info,true);
  const auto hours=classic::hourWindow(d);
  classic::Scale scale;
  size_t last=0;
  for(size_t i=0;i<hours.size();++i)if(hours[i]){
    scale.add(hours[i]->temp);
    last=i+1;
  }
  scale.pad(4);
  if(last) {
    constexpr int left=edge+64,top=590,bottom=810,span=right-left-10;
    for(int i=0;i<=3;++i){
      const int y=top+(bottom-top)*i/3;
      c.rect(left,y,span,1,rgb(0x3a5363));
      if(scale.valid())c.text(left-7,y+7,19,number(scale.high-(scale.high-scale.low)*i/3)+"°",muted,true);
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
        c.text(x,bottom+39,21,classic::hourLabel(d.nowEpoch,classic::nextHour(d.nowEpoch)+i*classic::hourSeconds),muted,false,true);
    }
  }else label(c,edge,693,width,d.nowEpoch?"時間別予報未取得":"時計未同期",30);
  const auto peak=classic::rainPeak(hours);
  const auto wind=!d.weatherLocation.expired&&std::isfinite(d.weatherWindSpeed);
  const auto pressure=!d.weatherLocation.expired&&std::isfinite(d.weatherPressure);
  column(c,tile(0,3,896,222),"最大降水確率",peak.count?number(peak.value)+"%":"未取得",
       peak.value>0?classic::rainInterval(d.nowEpoch,classic::nextHour(d.nowEpoch)+peak.index*classic::hourSeconds):"表示期間内",info);
  constexpr const char* directions[]={"北","北東","東","南東","南","南西","西","北西"};
  const auto direction=wind&&d.weatherWindDirection>=0&&d.weatherWindDirection<=360?
    std::string(directions[((d.weatherWindDirection+22)/45)%8])+"の風":"風向未取得";
  column(c,tile(1,3,896,222),"風速",wind?number(d.weatherWindSpeed,1)+" m/s":"未取得",direction);
  column(c,tile(2,3,896,222),"海面気圧",pressure?number(d.weatherPressure)+" hPa":"未取得","モデル値");
  footer(c,weatherFooter(d));
}
inline void forecast(Canvas& c,const Data& d) {
  title(c,"週間予報",locationContext(d.location,d.weatherLocation),false,
        d.weatherLocation.warning||d.weatherStale?caution:muted);
  const int count=d.weatherForecastDays==7?7:5;
  const auto& today=d.forecast.front();
  const bool valid=today.valid&&!d.weatherLocation.expired;
  centered(c,214,"今日の最高気温",30);
  temperatureReading(c,404,valid?number(today.high):"--",192,79,valid?today.weatherCode:-1,false);
  label(c,edge,480,162,"日付",23);
  label(c,264,480,350,"最低　〜　最高",23);
  label(c,right,480,150,"降水確率",23,info,true);
  classic::Scale scale;
  for(int i=0;i<count;++i)if(d.forecast[i].valid&&!d.weatherLocation.expired){
    scale.add(d.forecast[i].low);
    scale.add(d.forecast[i].high);
  }
  scale.pad(4);
  const int step=count==7?90:126;
  for(int i=0;i<count;++i){
    const int y=505+step*i;
    const int middle=y+step/2;
    const auto& day=d.forecast[i];
    line(c,y);
    label(c,edge,middle+12,156,i==0?"今日":classic::forecastDate(d.nowEpoch,i),27,ink);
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
  footer(c,weatherFooter(d,std::to_string(count)+"日間予報"));
}
inline void markets(Canvas& c,const Data& d) {
  title(c,d.marketName,d.marketObserved+"　"+d.marketStatus);
  const bool pct=d.marketChangeValid&&std::isfinite(d.marketChangePct);
  const Color move=!pct?muted:d.marketChangePct>=0?normal:home::issue;
  const auto separator=d.marketName.find(" / ");
  // Base and quote currencies are present in configured FX names.
  const auto unit=separator!=std::string::npos&&d.marketName.size()==separator+6?std::string_view(d.marketName).substr(separator+3):std::string_view{};
  value(c,edge,377,width,d.marketValid?number(d.marketValue,2):"--",unit,168);
  centered(c,461,pct?(d.marketAbsoluteChangeValid?number(d.change,2,true)+"　":"")+number(d.marketChangePct,2,true)+"%":"前日比未取得",38,move);
  const auto count=std::min(d.seriesCount,d.series.size());
  const bool complete=count>=2&&std::all_of(d.series.begin(),d.series.begin()+count,[](float v){return std::isfinite(v);});
  const auto range=std::minmax_element(d.series.begin(),d.series.begin()+count);
  label(c,edge,566,width,count?"直近 "+std::to_string(count)+" 営業日":"価格推移",33,ink);
  for(int y:{610,694,778,862})line(c,y);
  const auto known=std::count_if(d.series.begin(),d.series.begin()+count,[](float v){return std::isfinite(v);});
  if(count>=2&&known>0)graph(c,d.series,count,edge+8,612,width-16,248,move);
  else centered(c,751,"系列データなし",31);
  column(c,tile(0,3,945,225),"前日終値",d.marketValid&&d.marketAbsoluteChangeValid?number(d.marketValue-d.change,2):"--");
  column(c,tile(1,3,945,225),"期間高値",complete?number(*range.second,2):"--");
  column(c,tile(2,3,945,225),"期間安値",complete?number(*range.first,2):"--");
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
        else if(gap<=3600)for(int k=0;k<8;k+=2){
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
  title(c,"月と太陽",d.location);
  char* end=nullptr;
  const auto age=std::strtod(d.moonAge.c_str(),&end);
  const bool valid=d.astroValid&&end!=d.moonAge.c_str()&&!*end&&age>=0&&age<29.531;
  centered(c,222,"月齢",30);
  value(c,edge,391,width,valid?d.moonAge:"--","日",170);
  constexpr int radius=218;
  constexpr Point center{400,676};
  c.circle(center,radius,rgb(0x38475f));
  if(valid){
    const double phase=age/29.53059,terminator=std::cos(phase*6.283185307179586);
    for(int y=1-radius;y<radius;++y){
      const int half=int(std::sqrt(radius*radius-y*y)),limb=int(std::round(terminator*half));
      if(half>limb)c.rect(center.x+(phase<=.5?limb:-half),center.y+y,half-limb+1,1,rgb(0xe4d9b2));
    }
  }else c.text(center.x,center.y+20,62,"--",muted,false,true);
  column(c,tile(0,2,955,232),"日の出",d.astroValid?d.sunrise:"--");
  column(c,tile(1,2,955,232),"日の入り",d.astroValid?d.sunset:"--");
}
inline void traffic(Canvas& c,const Data& d,bool detail) {
  const bool expired=d.trafficLocation.expired;
  const auto area=trafficAreaLabel(d);
  title(c,"交通情報",area+"　"+d.trafficObserved,detail,d.trafficLocation.warning?caution:muted);
  const auto text=expired?std::string("位置の再取得待ち"):trafficLocationText(d,d.traffic.empty()?d.trafficWait:d.traffic);
  const auto* road=expired||d.trafficRoads.empty()?nullptr:&d.trafficRoads.front();
  if(road&&!detail){
    centered(c,258,road->name,44,ink);
    if(road->delayValid){
      centered(c,337,"遅延",29);
      value(c,edge,523,width,std::to_string(road->delayMinutes),"分",175,caution);
    }
  }
  const char* captions[]={"渋滞","事故","規制","通行止め"};
  const unsigned counts[]={d.trafficCongestion,d.trafficAccident,d.trafficRestrictions,d.trafficClosures};
  for(int i=0;i<4;++i){
    const bool valid=!expired&&(i==2?d.trafficRestrictionCountValid:d.trafficOverviewValid);
    column(c,tile(i,4,detail?216:877,detail?118:238),captions[i],valid?std::to_string(counts[i])+"件":"--",{},
         valid&&counts[i]?caution:ink);
  }
  if(!detail){
    const bool delay=road&&road->delayValid;
    const int top=delay?555:road?297:175;
    const auto rows=uitext::wrapPixels(text.empty()?"交通情報を取得できません":text,width-24,34,
                                       (homeTiles.y-30-top)/50);
    const int first=(top+homeTiles.y-int(rows.size())*50)/2+30;
    for(size_t i=0;i<rows.size();++i)
      c.text(400,first+int(i)*50,34,rows[i],ink,false,true);
  }else{
    const auto n=expired?0:std::min<size_t>(5,d.trafficRoads.size());
    for(size_t i=0;i<n;++i){
      const auto& item=d.trafficRoads[i];
      const int y=370+int(i)*91;
      line(c,y);
      label(c,edge,y+37,523,item.name,30,ink);
      const auto impact=item.delayValid?"遅延 "+std::to_string(item.delayMinutes)+"分":item.affectedValid?number(item.affectedKm,1)+" km":"";
      label(c,right,y+37,190,impact,24,caution,true);
      std::string events;
      for(int j=0;j<4;++j){
        const unsigned reports[]={item.congestion,item.accident,item.restrictions,item.closures};
        if(reports[j])events+=std::string(captions[j])+" "+std::to_string(reports[j])+"件　";
      }
      label(c,edge,y+70,width,events.empty()?"報告中の事象なし":events,24);
    }
    const int y=382+int(n)*91;
    if(d.trafficRoadsTruncated)label(c,edge,y,width,"影響の大きい路線を表示しています",21);
    paragraph(c,edge,y+43,24,width,std::max(1,(1088-y)/42),text.empty()&&!n?"個別の道路情報を取得できません":text,ink);
  }
  footer(c,d.trafficAttribution);
}
inline void news(Canvas& c,const Data& d) {
  title(c,"ニュース",d.publisher.empty()?"Sifto":d.publisher);
  news_layout::draw(c,d,true);
  footer(c,d.newsExcerpt?"Sifto　・　配信元の抜粋":"Sifto");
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

namespace pixovue::portrait {
// Keep the Equal Earth aspect ratio, with clearance for selected edge markers.
inline constexpr Rect earthMap{14,193,772,382};
inline constexpr Rect earthHomeMap{14,169,772,388};
inline constexpr Rect earthCategories{edge,706,width,60};
inline constexpr Rect earthList{edge,782,width,279};
inline constexpr int earthRows=scenerender::eventRows;
inline constexpr Rect earthBack{edge,detailsTabs.y,pageBack.w,detailsTabs.h};
inline constexpr Rect earthNext{right-pageNext.w,detailsTabs.y,pageNext.w,detailsTabs.h};
inline Rect earthRow(int i) {
  constexpr int pitch=earthList.h/earthRows;
  return {edge,earthList.y+i*pitch,width,pitch-10};
}

inline int earthMatches(const scenedata::Earth& data,int category,std::array<int,scenedata::kEarthEvents>& indices) {
  int n=0;
  for(int i=0;i<std::min<int>(data.count,scenedata::kEarthEvents);++i)
    if(scenerender::earthMatch(data.events[i],category))indices[n++]=i;
  return n;
}
inline bool touchEarth(const scenedata::Earth& data,scenerender::EarthUi& ui,int x,int y) {
  if(ui.view!=0)return false;
  const int category=controls::rowButtonAt(earthCategories,x,y,6,10);
  if(category>=0){ui.category=category;ui.page=0;ui.selected=-1;return true;}
  std::array<int,scenedata::kEarthEvents> indices{};
  const int count=earthMatches(data,ui.category,indices);
  const int first=scenerender::firstEvent(ui.page,count);
  if(pageTouch(ui.page,x,y,(count+earthRows-1)/earthRows,earthBack,earthNext)){
    ui.selected=-1;
    return true;
  }
  if(earthList.contains(x,y)){
    const int index=first+(y-earthList.y)/(earthList.h/earthRows);
    if(index<count&&earthRow(index-first).contains(x,y)){ui.selected=indices[index];return true;}
  }
  if(!earthMap.contains(x,y))return false;
  int nearest=-1,distance=28*28;
  for(int i=0;i<count;++i){
    const auto& row=data.events[indices[i]];
    if(!row.latitudeValid||!row.longitudeValid)continue;
    const auto at=scenerender::project(earthMap,row.latitude,row.longitude);
    const int delta=(x-at.x)*(x-at.x)+(y-at.y)*(y-at.y);
    if(delta<distance){nearest=i;distance=delta;}
  }
  if(nearest<0)return false;
  ui.page=nearest/earthRows;ui.selected=indices[nearest];
  return true;
}
inline void earth(Canvas& c,const scenedata::Earth& d,const scenerender::EarthUi& ui,int64_t now,
                  bool dark,bool detail,const uint8_t* image=nullptr,size_t bytes=0,bool notification=false) {
  (void)notification;
  using scenerender::timeText;
  auto p=controls::palette(dark);
  home::background(c,Tone::Green,dark);
  if(ui.view==1){
    const auto& sat=d.satellite;
    title(c,"衛星画像","ひまわり / 赤外輝度画像");
    constexpr Rect frame{144,316,512,512};
    const bool shown=image&&bytes&&scenerender::satelliteMetadataValid(sat,now)&&
      c.mapPng(frame.x,frame.y,frame.w,frame.h,image,bytes);
    const auto state=scenerender::satelliteImageState(sat,now,image&&bytes,shown);
    centered(c,223,sat.japanRegion?"日本周辺":"アジア・西太平洋",42,ink);
    centered(c,280,scenerender::satelliteImageLabel(state),29,shown?info:caution);
    if(!shown){
      c.circle({400,572},221,rgb(0x254352));
      c.circle({400,572},212,rgb(0x122d39));
      c.text(400,595,52,"--",muted,false,true);
    }
    column(c,tile(0,2,889,229),"観測時刻",shown?timeText(sat.observedAt):"--");
    column(c,tile(1,2,889,229),"取得時刻",sat.fetchedAt?timeText(sat.fetchedAt):"--");
    footer(c,sat.attribution[0]?sat.attribution:"NASA GIBS / NASA MSFC SPoRT");
    return;
  }
  p.land=rgb(dark?0x436761:0x59857d);
  p.sea=rgb(dark?0x10262f:0x15323c);
  p.grid=rgb(dark?0x253e44:0x2c4b52);
  if(ui.view==2){
    title(c,"昼夜境界","太陽位置から算出");
    const auto sun=solar::subsolar(now);
    const Rect map{14,388,772,386};
    scenerender::world(c,p,map,dark,true);
    scenerender::solarOverlay(c,map,now);
    centered(c,237,"太陽直下点",30);
    value(c,edge,329,width,sun.valid?number(sun.latitude,1)+"°, "+number(sun.longitude,1)+"°":"--",{},74);
    column(c,tile(0,2,845,199),"計算時刻",timeText(now));
    column(c,tile(1,2,845,199),"世界時",timeText(now,true));
    centered(c,1093,"明部は昼、暗部は夜",30,ink);
    footer(c,"Natural Earth / Equal Earth / 太陽中心による昼夜境界の概算");
    return;
  }
  const bool visible=scenerender::earthDataVisible(d,now);
  title(c,"地球観測",visible?"自然現象 / NASA EONET":"NASA EONET　・　自然現象データ未取得",detail);
  const Rect map=detail?earthMap:earthHomeMap;
  scenerender::world(c,p,map,dark,true);
  std::array<int,scenedata::kEarthEvents> indices{};
  const int count=visible?earthMatches(d,ui.category,indices):0;
  const int first=detail?scenerender::firstEvent(ui.page,count):0;
  int selected=count?indices[first]:-1;
  const int limit=detail?std::min(count,first+earthRows):count;
  for(int i=first;i<limit;++i)if(indices[i]==ui.selected)selected=ui.selected;
  for(int pass=0;pass<2;++pass)for(int i=0;i<count;++i){
    const int index=indices[i];
    const auto& item=d.events[index];
    if((index==selected)!=(pass==1)||!item.latitudeValid||!item.longitudeValid)continue;
    scenerender::eventMarker(c,scenerender::project(map,item.latitude,item.longitude),
      scenerender::eventCategory(item.category),index==selected,p);
  }
  if(selected>=0){
    const auto& item=d.events[selected];
    const std::string category=scenerender::earthCategories[scenerender::eventCategory(item.category)];
    if(detail){
      label(c,edge,620,width,category+"　・　"+timeText(item.observedAt),25,info);
      const auto lines=uitext::wrapPixels(item.title,width,26,2);
      for(size_t i=0;i<lines.size();++i)c.text(edge,654+int(i)*33,26,lines[i],ink);
    }else{
      const auto lines=uitext::wrapPixels(item.title,width,48,2);
      const int firstLine=lines.size()<2?680:646;
      for(size_t i=0;i<lines.size();++i)c.text(400,firstLine+int(i)*62,48,lines[i],ink,false,true);
      const int caption=firstLine+int(lines.size())*62+20;
      centered(c,caption,category+"　・　"+timeText(item.observedAt),28,
               mix(scenerender::eventColor(scenerender::eventCategory(item.category)),ink,.42f));
    }
  } else centered(c,686,visible?"該当する自然現象なし":"自然現象データ未取得",33);
  if(detail){
    tabs(c,p,earthCategories,scenerender::earthCategories,ui.category);
    for(int i=first;i<limit;++i){
      const auto row=earthRow(i-first);
      const auto& item=d.events[indices[i]];
      panel(c,row,indices[i]==selected?p.grid:p.panel);
      label(c,edge+16,row.y+36,width-32,item.title,27,ink);
      const auto coordinate=item.latitudeValid&&item.longitudeValid?
        "　"+number(item.latitude,2)+"°, "+number(item.longitude,2)+"°":"";
      label(c,edge+16,row.y+68,width-32,timeText(item.observedAt)+coordinate,21,muted);
    }
    paging(c,p,ui.page,(count+earthRows-1)/earthRows,earthBack,earthNext);
  }else for(int i=0;i<3;++i){
    const int category=visible?scenerender::earthHomeCategoryAt(d,i):-1;
    if(category<0)continue;
    unsigned n=category==0?d.total:0;
    if(category!=0&&d.categoryCount){
      for(const auto& item:d.categories)if(scenerender::eventCategory(item.category)==category)n+=item.count;
    }else if(category!=0) {
      for(int k=0;k<d.count;++k)if(scenerender::eventCategory(d.events[k].category)==category)++n;
    }
    column(c,detailTile(i,3),scenerender::earthCategories[category],std::to_string(n),"公開事象",info);
  }
  footer(c,std::string("NASA EONET　・　")+(visible?(d.meta.stale?"旧データ　":"取得 ")+timeText(d.meta.fetchedAt):"未取得")+
    (d.truncated?"　・　部分取得":"")+"\n公開事象のみ。全世界の災害を網羅する情報ではありません。");
}

inline bool touchAir(scenerender::AirUi& ui,int x,int y) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,3,10);
  if(tab<0)return false;
  ui.metric=tab;
  return true;
}
inline void air(Canvas& c,const scenedata::AirQuality& d,const scenerender::AirUi& ui,int64_t now,
                bool dark,bool detail,bool notification=false) {
  (void)notification;
  using namespace scenerender;
  const auto p=controls::palette(dark);
  home::background(c,Tone::Blue,dark);
  const auto place=home::locationFreshness(now,d.locationAt);
  title(c,"屋外大気質",locationContext(d.location[0]?d.location:"地点未確認",place),detail,place.warning?caution:muted);
  const auto current=airCurrent(d,now);
  const int metric=detail?std::clamp(ui.metric,0,2):0;
  const bool known=airMetricValid(current,metric);
  const float currentValue=airMetric(current,metric);
  const Color severity=current.aqiValid?airHomeColor(std::round(current.aqiUs)):muted;
  constexpr const char* names[]={"米国 AQI","PM2.5","PM10","オゾン","NO2","SO2","CO"};
  centered(c,detail?226:206,names[metric],31,muted);
  value(c,edge,detail?350:385,width,known?pixovue::number(currentValue,metric?1:0):"--",metric?"ug/m3":"",detail?122:177,metric?ink:severity);
  centered(c,detail?401:446,current.aqiValid?aqiLabel(std::round(current.aqiUs)):airMissingReason(d,now,place.expired),32,severity);
  centered(c,detail?447:490,current.time?"モデル値 "+timeText(current.time):"モデル時刻未確認",24);
  label(c,edge+14,detail?518:558,430,std::string(names[metric])+" の推移",27,ink);
  label(c,right-12,detail?518:558,276,"実線 モデル値 / 点線 予報",20,muted,true);
  std::array<ChartPoint,scenedata::kAirHours> samples{};
  const bool available=airDataFresh(d,now)&&!place.expired;
  float maximum=metric?20.f:50.f;
  const size_t count=available?std::min<size_t>(d.count,samples.size()):0;
  for(size_t i=0;i<count;++i){
    const auto& h=d.hourly[i];
    samples[i]={h.time,airMetric(h,metric),airMetricValid(h,metric),h.time>now};
    if(samples[i].valid)maximum=std::max(maximum,samples[i].value);
  }
  chart(c,p,{edge+4,detail?530:574,width-8,detail?245:259},samples.data(),count,now,0,std::ceil(maximum/20)*20,info,false,home::hourSeconds,true);
  const float reading[]={current.aqiUs,current.pm25,current.pm10,current.ozone,current.nitrogenDioxide,
                         current.sulphurDioxide,current.carbonMonoxide};
  const bool valid[]={current.aqiValid,current.pm25Valid,current.pm10Valid,current.ozoneValid,current.nitrogenDioxideValid,
                       current.sulphurDioxideValid,current.carbonMonoxideValid};
  auto pollutant=[&](int index,Rect r){
    column(c,r,names[index],valid[index]?pixovue::number(reading[index],1):"未取得",valid[index]?"ug/m3":"");
  };
  if(detail){
    for(int i=0;i<6;++i)pollutant(i+1,tile(i%3,3,798+i/3*135,121));
    tabs(c,p,detailsTabs,{"米国 AQI","PM2.5","PM10"},metric);
  }else{
    pollutant(1,detailTile(0,3));
    pollutant(2,detailTile(1,3));
    pollutant(3,detailTile(2,3));
  }
  footer(c,"Open-Meteo / CAMS global　・　取得 "+timeText(d.meta.fetchedAt)+
    "\n屋外モデル値。米国 AQI は日本の注意喚起基準とは異なります。");
}

inline spacehome::DetailTarget spaceDetailAt(spacehome::Family family,bool primary,bool proton,int x,int y) {
  using Target=spacehome::DetailTarget;
  if(spacePrimary.contains(x,y))return primary?spacehome::detailTarget(family):Target::None;
  if(spaceRows.contains(x,y)){
    constexpr spacehome::Family families[]={spacehome::Family::Flare,spacehome::Family::Geomagnetic,
      spacehome::Family::Radio,spacehome::Family::Radiation,spacehome::Family::Ionosphere};
    const int selected=int(family), row=std::min(3,(y-spaceRows.y)/76);
    return spacehome::detailTarget(families[row>=selected?row+1:row]);
  }
  if(spaceAux.contains(x,y)){
    const int cell=std::min(2,(x-spaceAux.x)*3/spaceAux.w);
    return cell==0?Target::Wind:cell==1?Target::Magnetic:proton?Target::Radiation:Target::None;
  }
  if(spaceHistory.contains(x,y))return Target::AlertsHistory;
  return Target::None;
}
inline bool touchSpace(scenerender::SpaceUi& ui,int x,int y) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,5,10);
  if(tab<0)return false;
  ui={tab,scenerender::SpaceObservation::Overview};
  return true;
}
inline void spaceHome(Canvas& c,const Palette& p,const spacehome::Model& model,int64_t now) {
  const auto& primary=model.primary;
  const auto& row=model.rows[std::min<size_t>(model.selectedRow,std::size(model.rows)-1)];
  const Color color=spacehome::stateColor(primary.state,primary.level);
  featureHeader(c,"宇宙天気");
  label(c,48,209,704,std::string(row.label)+"　／　"+primary.summary,32,color);
  featureValue(c,48,394,446,primary.value,primary.unit,183,57,
               primary.level?color:ink,color);
  label(c,752,336,238,primary.source,25,muted,true);
  label(c,752,390,238,scenerender::timeText(primary.observedAt),22,muted,true);
  const bool xray=primary.family==spacehome::Family::Flare||primary.family==spacehome::Family::Radio;
  const bool proton=primary.family==spacehome::Family::Radiation;
  const bool kp=primary.family==spacehome::Family::Geomagnetic;
  const bool logarithmic=xray||proton;
  const auto lower=now-((xray||proton)?24:48)*3600;
  const auto valid=[&](const auto& sample){
    return sample.valid&&!sample.forecast&&sample.at>=lower&&sample.at<=now&&
      std::isfinite(sample.value)&&(!logarithmic||sample.value>0);
  };
  int64_t oldest=now,newest=lower;
  float peak=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i){
    const auto& sample=model.trend[i];
    if(!valid(sample))continue;
    oldest=std::min<int64_t>(oldest,sample.at);
    newest=std::max<int64_t>(newest,sample.at);
    peak=std::max(peak,float(sample.value));
  }
  label(c,48,486,704,xray?"X線の推移":proton?"陽子フラックスの推移":kp?"Kp の推移":"観測履歴",31,ink);
  const auto window=std::max<int64_t>(1,newest-oldest);
  const float minimum=xray?-8.f:proton?-2.f:0.f;
  const float maximum=xray?-3.f:proton?5.f:kp?std::min(9.f,std::max(4.f,2.f*std::ceil(peak/2.f))):9.f;
  constexpr int top=528,bottom=659,left=122,span=620;
  if(newest>=oldest)for(int i=0;i<3;++i){
    const int y=top+i*(bottom-top)/2;
    c.rect(left,y,span,1,p.grid);
    const float tick=maximum-i*(maximum-minimum)/2;
    const auto caption=logarithmic?"1e"+number(tick,tick==std::floor(tick)?0:1):number(tick,tick==std::floor(tick)?0:1);
    label(c,left-12,y+8,64,caption,21,muted,true);
  }
  bool drawn=false;
  Point previous{};
  int64_t previousAt=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i){
    const auto& sample=model.trend[i];
    if(!valid(sample)){
      previousAt=0;
      continue;
    }
    const auto sampleValue=logarithmic?std::log10(sample.value):sample.value;
    const float fraction=std::clamp((sampleValue-minimum)/(maximum-minimum),0.f,1.f);
    const Point at{left+int((sample.at-oldest)*span/window),bottom-int(fraction*(bottom-top))};
    if(previousAt&&sample.at>previousAt&&sample.at-previousAt<=(logarithmic?5400:11400))
      c.line(previous,at,color,4);
    c.circle(at,sample.at==newest?7:4,color);
    previousAt=sample.at;previous=at;drawn=true;
  }
  if(drawn){
    label(c,left,705,300,v2::localTime(oldest,true),23);
    label(c,752,705,300,v2::localTime(newest,true),23,muted,true);
  }else label(c,48,610,704,"履歴未取得",24);
  int displayRow=0;
  for(int i=0;i<5;++i){
    const auto& item=model.rows[i];
    if(i==int(primary.family))continue;
    const auto severity=spacehome::stateColor(item.state,item.level);
    const int y=spaceRows.y+displayRow++*76;
    c.alphaRect(48,y,704,1,muted,48);
    label(c,48,y+34,300,item.label,27,ink);
    label(c,752,y+34,350,item.value,31,severity,true);
    label(c,48,y+63,704,std::string(item.status)+"　"+item.source+"　"+scenerender::timeText(item.observedAt),19,muted);
  }
  for(int i=0;i<3;++i){
    const auto& item=model.auxiliary[i];
    const int x=spaceAux.x+i*spaceAux.w/3;
    label(c,x,1090,spaceAux.w/3-8,item.label,20,muted);
    label(c,x,1126,spaceAux.w/3-8,std::string(item.value)+(item.unit[0]?" "+std::string(item.unit):""),23,spacehome::stateColor(item.state,0));
    label(c,x,1152,spaceAux.w/3-8,item.secondary,18,muted);
  }
  controls::button(c,p,spaceHistory,"速報履歴",false);
  featureFooter(c,std::string(model.footerLeft)+"　"+model.footerRight+(model.synthetic?"　合成データ":""));
}
inline void spaceDomestic(Canvas& c,const Palette& p,const spacealert::NictPublicSnapshot& n,int64_t now) {
  using namespace spacealert::render;
  const bool imported=importedWdc(&n), visible=imported||(n.valid&&n.synthetic);
  label(c,edge,232,width,imported?"NICT WDC アーカイブ":n.synthetic?"合成データ":"観測データ未取得",29,visible?info:caution);
  constexpr const char* stationIds[]={"WK546","TO536","YG431","OK426"};
  for(int i=0;i<4;++i){
    const auto area=tile(i%2,2,261+i/2*169,157);
    const spacealert::NictStation* station=nullptr;
    if(visible)for(size_t j=0;j<n.stationCount;++j)
      if(!strcmp(n.stations[j].station,stationIds[i])){station=&n.stations[j];break;}
    const spacealert::NictPoint* last=nullptr;
    if(station&&!station->hasFoF2)for(size_t j=station->pointCount;j>0;--j)
      if(station->points[j-1].hasValue){last=&station->points[j-1];break;}
    const int64_t at=station&&station->hasFoF2?station->observedAt:last?last->epoch:0;
    const bool archived=at<=0||at>now||now-at>3*3600;
    const auto text=station&&station->hasFoF2?number(station->foF2MHz,2)+" MHz":
      last?"前回 "+number(last->value,2)+" MHz":"foF2 未取得";
    panel(c,area,p.panel);
    label(c,area.x+14,area.y+37,area.w-28,nictStationName(stationIds[i]),27,ink);
    label(c,area.x+14,area.y+91,area.w-28,text,30,info);
    label(c,area.x+14,area.y+134,area.w-28,at?(archived?"過去の観測 ":"観測 ")+localTime(at):"観測時刻未取得",21);
    if(station&&station->pointCount>=2){
      std::array<float,spacealert::kNictMaxPoints> history{};
      const size_t count=std::min<size_t>(station->pointCount,history.size());
      for(size_t j=0;j<count;++j)history[j]=station->points[j].hasValue?station->points[j].value:NAN;
      graph(c,history,count,area.x+area.w-112,area.y+59,94,31,info);
    }
  }
  label(c,edge,647,width,"放射線観測（SEDA）",30,ink);
  if(!n.radiationCount)label(c,edge,691,width,"SEDA の観測値は未取得",24,caution);
  for(size_t i=0;i<n.radiationCount&&i<2;++i){
    const auto& item=n.radiation[i];
    const bool electron=!strcmp(item.particle,"electron");
    char reading[44]{};
    std::snprintf(reading,sizeof(reading),"%.3g %s",item.value,item.unit);
    label(c,edge,688+int(i)*40,width,
      std::string(electron?"電子　":"プロトン　")+reading+"　"+item.channel+"　"+item.quality,24);
  }
  label(c,edge,827,width,"宇宙天気レポート",30,ink);
  if(!n.reportCount)label(c,edge,875,width,"メール配信データは未取得",24,caution);
  for(size_t i=0;i<n.reportCount&&i<2;++i){
    const auto& item=n.reports[i];
    label(c,edge,875+int(i)*66,width,item.label,25);
    label(c,edge,902+int(i)*66,width,"受信 "+localTime(item.receivedAt),20);
  }
}
inline void space(Canvas& c,const scenedata::SpaceWeather& d,const scenerender::SpaceUi& ui,
                  const spacehome::Model& model,int64_t now,bool dark,bool detail,
                  const spacealert::Snapshot* alerts,spacealert::Coverage coverage,bool notification=false) {
  (void)notification;
  using Observation=scenerender::SpaceObservation;
  const auto p=controls::palette(dark);
  home::background(c,Tone::Blue,dark);
  if(!detail){spaceHome(c,p,model,now);return;}
  std::string_view heading="宇宙天気";
  if(ui.view==1)heading="オーロラ予測";
  else if(ui.view==2)heading="宇宙天気速報";
  else if(ui.view==3)heading="速報履歴";
  else if(ui.view==4)heading="国内電離圏";
  else if(ui.observation==Observation::Solar)heading="太陽活動・電波環境";
  else if(ui.observation==Observation::Geomagnetic)heading="地磁気・磁気嵐";
  else if(ui.observation==Observation::Radiation)heading="放射線嵐";
  title(c,heading,ui.view==4?"NICT WDC / 公式 I-scale とは別の観測情報":"NOAA SWPC / 観測・公式発表",true);
  if(ui.view==4){
    spaceDomestic(c,p,d.nict,now);
  }else if(ui.view==2||ui.view==3){
    const bool current=alerts&&alerts->valid;
    const auto state=coverage==spacealert::Coverage::Disabled?coverage:
      current&&scenerender::within(now,alerts->snapshotAt,180)?coverage:spacealert::Coverage::Unknown;
    label(c,edge,235,width,spacealert::render::coverageLabel(state),30,state==spacealert::Coverage::Fresh?info:caution);
    const size_t count=current&&state!=spacealert::Coverage::Disabled?
      (ui.view==3?alerts->recentCount:alerts->activeCount):0;
    label(c,edge,281,width,"最終取得 "+spacealert::render::localTime(current?alerts->snapshotAt:0),23);
    if(!count)label(c,edge,441,width,ui.view==3?"履歴はありません":"有効な速報を確認できません",31);
    for(size_t i=0;i<std::min<size_t>(count,8);++i){
      const auto& event=ui.view==3?alerts->recent[i]:alerts->active[i];
      const int y=301+int(i)*90;
      const auto color=event.origin==spacealert::Origin::Official?info:normal;
      panel(c,{edge,y,width,84},p.panel);
      c.rect(edge,y+12,4,57,color);
      label(c,edge+14,y+24,width-28,std::string(spacealert::render::originLabel(event))+" / "+
        spacealert::render::lifecycleLabel(event.lifecycle)+" "+std::to_string(event.level),20,color);
      label(c,edge+14,y+51,width-28,event.summaryJa,25,ink);
      const bool official=event.origin==spacealert::Origin::Official;
      label(c,edge+14,y+76,width-28,std::string(event.sourceRef)+"　"+
        (official?"発表 ":"観測 ")+spacealert::render::localTime(official?event.issuedAt:event.evidenceAt),19);
    }
    if(alerts&&(alerts->truncated||count>8))label(c,right,1038,width,"一部のみ表示",21,caution,true);
  }else if(ui.view==1) {
    int maximum=-1;
    if(d.auroraValid&&scenerender::within(now,d.auroraAt,43200))
      for(size_t i=0;i<std::min<size_t>(size_t(d.auroraRows)*d.auroraColumns,scenedata::kAuroraCells);++i)
        if(d.aurora[i]<=100)maximum=std::max(maximum,int(d.aurora[i]));
    centered(c,237,"OVATION 格子の最大予測確率",30);
    value(c,edge,360,width,maximum>=0?std::to_string(maximum):"--","%",104,info);
    centered(c,417,"モデル時刻　"+scenerender::observedText(now,d.auroraAt,5400),25);
    for(int i=0;i<2;++i){
      const int x=215+370*i;
      c.text(x,497,30,i==0?"北極":"南極",ink,false,true);
      scenerender::polar(c,p,d,{x,679},155,i==0,now);
    }
    constexpr const char* legend[]={"1-24","25-49","50-74","75-100"};
    for(int i=0;i<4;++i){
      const int x=edge+24+i*176;
      c.rect(x,886,32,17,scenerender::auroraColor(i?i*25:1));
      label(c,x+42,904,124,legend[i],23);
    }
    label(c,edge,982,width,"地上での可視性を保証しません",27,muted);
  }else if(ui.observation==Observation::Radiation){
    const bool known=d.protonValid&&d.protonObservedAt>0&&d.protonObservedAt<=now;
    const bool fresh=known&&d.meta.available&&!d.meta.stale&&now-d.protonObservedAt<=1200;
    centered(c,243,"陽子フラックス　>=10 MeV",30);
    value(c,edge,365,width,known?number(d.protonPfu,1):"--","PFU",115,fresh?ink:muted);
    centered(c,418,"観測 "+scenerender::observedText(now,d.protonObservedAt,1200),25);
    std::array<scenerender::ChartPoint,scenedata::kProtonSeries> series{};
    size_t count=0;
    for(size_t i=0;i<d.protonHistoryCount&&i<std::size(d.protonHistory);++i){
      const auto& point=d.protonHistory[i];
      if(scenerender::within(now,point.at,86400))series[count++]={point.at,point.pfu,point.valid,false};
    }
    label(c,edge,482,width,"過去24時間 / 対数表示",28,info);
    scenerender::chart(c,p,{edge,502,width,306},series.data(),count,now,-2,5,info,true,3600);
    const bool usable=alerts&&alerts->valid&&coverage!=spacealert::Coverage::Disabled;
    const spacealert::Event* recent=nullptr;
    if(usable)for(size_t i=alerts->recentCount;i>0;--i)if(!strcmp(alerts->recent[i-1].family,"radiation")){
      recent=&alerts->recent[i-1];break;
    }
    if(recent)spacealert::render::eventCard(c,p,*recent,edge,865,width);
    else label(c,edge,933,width,"表示できる速報・履歴がありません",26);
  }else if(ui.observation==Observation::Solar){
    const bool xray=d.xrayValid&&scenerender::within(now,d.xrayAt,300);
    const bool wind=d.solarWindValid&&scenerender::within(now,d.solarWindAt,3600);
    centered(c,243,"GOES X線 / 0.1-0.8 nm",32);
    value(c,edge,365,width,xray?d.xrayClass:"--",{},115,xray?caution:muted);
    centered(c,417,(xray?"長波長X線の相当クラス　":"現況未確認　")+
      scenerender::observedText(now,d.xrayAt,300),24);
    label(c,edge,485,width,"X線強度 W/m2　過去24時間",31,info);
    scenerender::spaceXrayChart(c,p,d,{edge,500,width,275},now);
    column(c,tile(0,2,815,159),"太陽風速度",wind?number(d.solarWindSpeed)+" km/s":"未取得",
      scenerender::observedText(now,d.solarWindAt,3600));
    column(c,tile(1,2,815,159),"電波障害","速報・履歴","公式発表");
  }else if(ui.observation==Observation::Geomagnetic){
    const bool observed=d.kp.kind==scenedata::KpKind::Observed;
    const int age=observed?14400:5400;
    const bool kp=d.kp.valid&&(observed||d.kp.kind==scenedata::KpKind::Estimated)&&
      scenerender::within(now,d.kp.time,age);
    const bool field=scenerender::within(now,d.magneticAt,3600);
    centered(c,243,"地磁気活動",32);
    value(c,edge,365,width,kp?number(d.kp.value,1):"--","Kp",115,kp&&d.kp.value>=5?caution:ink);
    centered(c,417,std::string(kp?scenerender::kpKind(d.kp.kind):"現況未確認")+"　"+
      scenerender::observedText(now,d.kp.time,age),24);
    label(c,edge,485,width,"Kp　過去48時間・予報",31,info);
    scenerender::spaceKpChart(c,p,d,{edge,500,width,275},now);
    column(c,tile(0,2,815,159),"惑星間磁場 Bz",field&&d.magneticBzValid?number(d.magneticBz,1)+" nT":"未取得",
      scenerender::observedText(now,d.magneticAt,3600));
    column(c,tile(1,2,815,159),"惑星間磁場 Bt",field&&d.magneticBtValid?number(d.magneticBt,1)+" nT":"未取得",
      "実線 観測・推定 / 点線 予報");
  }else {
    const bool kp=d.kp.valid&&scenerender::within(now,d.kp.time,43200);
    const bool xray=d.xrayValid&&scenerender::within(now,d.xrayAt,43200);
    const auto geomagnetic=[&](int y){
      label(c,edge,y,width,"Kp　過去48時間・予報",31,info);
      label(c,right,y,272,kp?number(d.kp.value,1)+"　"+scenerender::kpKind(d.kp.kind):"未取得",32,kp&&d.kp.value>=5?caution:ink,true);
      scenerender::spaceKpChart(c,p,d,{edge,y+21,width,284},now);
    };
    const auto solar=[&](int y){
      label(c,edge,y,width,"GOES X線　過去24時間",31,caution);
      label(c,right,y,204,xray?d.xrayClass:"未取得",30,ink,true);
      scenerender::spaceXrayChart(c,p,d,{edge,y+21,width,284},now);
    };
    geomagnetic(241);
    solar(628);
    label(c,edge,1002,width,"Kp 実線 観測・推定 / 点線 予報　　X線 W/m2",22);
  }
  tabs(c,p,detailsTabs,{"Kp・X線","オーロラ","速報","履歴","国内電離圏"},ui.view);
  footer(c,ui.view==4?"NICT WDC / ひまわりSEDA":"NOAA SWPC　・　観測と公式発表には時差があります");
}
} // namespace pixovue::portrait

namespace pixovue::portrait {
inline std::string sourceText(const dailydata::SourceMeta& m,int64_t now) {
  using namespace daily_render;
  std::string text=m.attribution[0]?m.attribution:"出典未確認";
  text+="　・　";text+=statusText(effectiveStatus(m,now));
  if(m.issuedAtValid)text+="　発表 "+timeText(m.issuedAt);
  else if(m.fetchedAt>0)text+="　取得 "+timeText(m.fetchedAt);
  if(m.expiresAtValid)text+="　期限 "+timeText(m.expiresAt);
  return text;
}
inline constexpr Rect railFavorite{right-338,484,338,56};
inline constexpr Rect railMap{edge,213,width,309};
inline Rect railRow(int i){return {edge,550+i*87,width,78};}
inline int railPages(const dailydata::Railway& d,int view) {
  if(view==1)return static_cast<int>(d.region.pageCount);
  if(view==0)return (d.nationwideCount+4)/5;
  if(view==2)return (d.favoriteRouteCount+4)/5;
  return (d.coverageCount+11)/12;
}
inline bool touchRailway(const dailydata::Railway& d,daily_render::RailUi& ui,int x,int y) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,4,10);
  if(tab>=0){ui.view=tab;ui.page=0;ui.selected=-1;return true;}
  if(pageTouch(ui.page,x,y,railPages(d,ui.view))){ui.selected=-1;return true;}
  if(ui.view!=1&&ui.view!=2)return false;
  const bool region=ui.view==1;
  if(region&&d.region.page!=static_cast<uint32_t>(ui.page))return false;
  const int count=region?d.region.routeCount:d.favoriteRouteCount;
  if(ui.selected>=0&&ui.selected<count&&railFavorite.contains(x,y)){ui.favoriteToggle=true;return true;}
  for(int i=0;i<5;++i)if(railRow(i).contains(x,y)){
    const int index=(region?0:ui.page*5)+i;
    if(index<count){ui.selected=index;return true;}
  }
  return false;
}
inline void railCoverageMap(Canvas& c,const dailydata::Railway& rail,Rect area) {
  const disaster_map::Rect clip{area.x,area.y,area.w,area.h};
  disaster_map::Viewport view;
  view.bounds={20,122,46,154};
  disaster_map::renderBase(c,view,clip);
  const auto bounds=disaster_map::effective(view,area.w,area.h);
  struct Region{int first,last;double latitude,longitude;};
  constexpr Region regions[]={{1,1,43.2,142.5},{2,7,39.8,140.4},{8,14,36.0,139.3},
    {15,23,36.1,137.0},{24,30,35.1,135.1},{31,35,34.9,132.8},
    {36,39,33.7,133.5},{40,46,32.7,130.7},{47,47,26.4,127.8}};
  for(const auto& region:regions){
    bool known=false,reported=false;
    for(size_t i=0;i<rail.coverageCount;++i){
      const auto& item=rail.coverage[i];
      const int code=std::atoi(item.prefectureCode);
      if(code<region.first||code>region.last)continue;
      known|=item.liveFreshValid;
      reported|=item.liveFreshValid&&item.liveFresh>0;
    }
    if(!known)continue;
    const auto p=disaster_map::project({region.latitude,region.longitude},bounds,area.w,area.h);
    constexpr int radius=5;
    if(p.x>=radius&&p.x<area.w-radius&&p.y>=radius&&p.y<area.h-radius){
      const Point at{area.x+int(p.x),area.y+int(p.y)};
      c.circle(at,radius,reported?normal:info);
      if(!reported)c.circle(at,2,rgb(0x1c3447));
    }
  }
  label(c,area.x+16,area.y+area.h-12,area.w-32,"地域別の取得状況（取得済・未取得）",20);
}
inline void railName(Canvas& c,std::string_view name,int y,int w,int single,int twoLine,int step){
  if(measure(name,single)<=w){
    c.text(48,y,single,name,ink);
    return;
  }
  // A line name may occupy all 96 bytes. Reserve both lines for the name
  // and keep the service status in its own region.
  for(int px=twoLine;px>=8;--px){
    const auto lines=uitext::wrapPixels(name,w,px,3);
    if(lines.size()>2)continue;
    const int first=lines.size()==2?y-step/2:y;
    for(size_t i=0;i<lines.size();++i)c.text(48,first+int(i)*step,px,lines[i],ink);
    return;
  }
  paragraph(c,48,y-step/2,18,w,2,name,ink);
}
inline void railway(Canvas& c,const dailydata::Railway& d,const daily_render::RailUi& ui,int64_t now,
                    bool dark,bool detail,bool notification=false) {
  (void)notification;
  using daily_render::railColor;
  using daily_render::railKind;
  using daily_render::statusText;
  using scenerender::timeText;
  const auto p=controls::palette(dark);
  const bool region=ui.view==1,favorite=ui.view==2;
  const auto* routes=region?d.region.routes:favorite?d.favoriteRoutes:nullptr;
  const bool pending=detail&&region&&d.region.page!=static_cast<uint32_t>(ui.page);
  const int count=pending?0:region?d.region.routeCount:favorite?d.favoriteRouteCount:d.nationwideCount;
  const auto& meta=region?d.region.meta:favorite?d.favoritesMeta:d.nationwideMeta;
  const auto name=region?(d.region.label[0]?d.region.label:"滞在地域未確認"):favorite?"お気に入り路線":"全国の鉄道運行";
  home::background(c,Tone::Green,dark);
  if(detail)title(c,name,std::string("公式運行発表　・　")+statusText(daily_render::effectiveStatus(meta,now)),true);
  auto eventAt=[&](int i)->const dailydata::RailEvent*{
    if(i<0||i>=count)return nullptr;
    return routes?(routes[i].eventValid?&routes[i].event:nullptr):&d.nationwide[i];
  };
  auto routeName=[&](int i){
    return i<0||i>=count?"路線名未確認":routes?routes[i].routeName:d.nationwide[i].routeName;
  };
  if(!detail){
    const int selected=count?std::clamp(ui.selected,0,count-1):-1;
    const auto* e=eventAt(selected);
    const auto status=daily_render::effectiveStatus(meta,now);
    const auto state=e?(e->kind==dailydata::RailKind::Suspended?"運転見合わせ":railKind(e->kind)):
      selected>=0&&routes?statusText(routes[selected].status):"運行状態未確認";
    featureHeader(c,name,statusText(status));
    const auto segment=e&&e->section[0]?std::string(e->section)+"　／　":std::string{};
    label(c,48,219,704,segment+(e&&e->issuedAtValid?timeText(e->issuedAt)+" 発表":"発表時刻未確認"),30,muted);
    railName(c,routeName(selected),354,704,79,56,68);
    const auto stateText=uitext::fitText(selected<0?statusText(status):state,704,109,40,0);
    c.text(48,518,stateText.size,stateText.value,e?railColor(e->kind):muted);
    label(c,48,635,704,count>1?"その他の路線":"他の路線の運行状況は未確認",30,muted);
    for(int i=0;i<3;++i){
      const int index=daily_render::railHomeRouteAt(d,ui,i);
      if(index<0)continue;
      const auto* item=eventAt(index);
      const int y=railNext(i).y;
      c.alphaRect(48,y,704,2,muted,56);
      railName(c,routeName(index),y+69,430,40,32,42);
      const auto text=item?railKind(item->kind):routes?statusText(routes[index].status):"未確認";
      const auto fit=uitext::fitText(text,255,43,25,0);
      c.text(752,y+73,fit.size,fit.value,item?railColor(item->kind):muted,true);
      label(c,48,y+130,704,item&&item->issuedAtValid?timeText(item->issuedAt)+" 発表":"発表時刻未確認",23,muted);
    }
  }else if(ui.view==3){
    label(c,edge,242,width,"都道府県別の路線数／対応／取得済み",28,ink);
    const int first=std::clamp(ui.page,0,std::max(0,(int(d.coverageCount)-1)/12))*12;
    for(int i=0;i<12&&first+i<d.coverageCount;++i){
      const auto& row=d.coverage[first+i];
      const auto area=tile(i%2,2,277+i/2*110,99);
      const auto n=[](unsigned value,bool known){return known?std::to_string(value):"--";};
      column(c,area,row.prefectureLabel,n(row.routeCount,row.routeCountValid)+" / "+
        n(row.liveSupported,row.liveSupportedValid)+" / "+n(row.liveFresh,row.liveFreshValid));
    }
    if(!d.coverageCount)label(c,edge,430,width,"全国路線マスター未取得",30);
    label(c,edge,957,width,d.staticRegistry.available?
      std::to_string(d.staticRegistry.routeCount)+" 路線（県境を跨ぐ路線は各県に計上）":"県境を跨ぐ路線は各県に計上します",21);
  }else {
    if(ui.view==0){
      railCoverageMap(c,d,railMap);
      label(c,edge+12,railMap.y+35,320,"全国の受信報告",29,ink);
      if(d.staticRegistry.available)
        label(c,edge+12,railMap.y+69,283,"路線マスター "+std::to_string(d.staticRegistry.routeCount)+" 路線",22);
    }else if(ui.selected>=0&&ui.selected<count){
      const auto* event=eventAt(ui.selected);
      label(c,edge,246,width,routeName(ui.selected),37,ink);
      paragraph(c,edge,299,26,width,4,event?event->summary:"公式運行状態を確認できません",muted);
      if(event&&event->issuedAtValid)label(c,edge,480,width,"発表 "+timeText(event->issuedAt),24);
    }
    const int first=region?0:std::clamp(ui.page,0,std::max(0,(count-1)/5))*5;
    for(int i=0;i<5&&first+i<count;++i){
      const int index=first+i;
      const auto r=railRow(i);
      const auto* event=eventAt(index);
      const auto status=event?railKind(event->kind):statusText(routes[index].status);
      panel(c,r,ui.selected==index?p.grid:p.panel);
      label(c,r.x+14,r.y+34,505,routeName(index),29,ink);
      label(c,right-14,r.y+34,190,status,26,event?railColor(event->kind):muted,true);
      label(c,r.x+14,r.y+62,width-28,event?(event->section[0]?event->section:event->summary):
        routes?routes[index].operatorName:"発表時刻未確認",22);
    }
    if(!count)label(c,edge,626,width,pending?"路線一覧を取得中":region?"対象地域の路線なし・情報未取得":
      favorite?"登録路線なし":"未掲載路線の運行状態は未確認",30);
    if(routes&&ui.selected>=0&&ui.selected<count)
      controls::button(c,p,railFavorite,favorite?"お気に入り解除":"お気に入り登録",false);
  }
  if(detail){
    paging(c,p,ui.page,railPages(d,ui.view));
    tabs(c,p,detailsTabs,{"全国","滞在地域","お気に入り","取得範囲"},ui.view);
  }
  if(detail)footer(c,sourceText(meta,now));
  else featureFooter(c,sourceText(meta,now));
}

inline constexpr Rect fuelProducts{edge,202,width,56},fuelPeriods{edge,474,width,56};
inline bool touchFuel(daily_render::FuelUi& ui,int x,int y,int comparisonCount=47) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,2,10);
  if(tab>=0){ui.view=tab;ui.page=0;return true;}
  const int product=controls::rowButtonAt(fuelProducts,x,y,4,10);
  if(product>=0){ui.product=product;if(ui.view==1)ui.page=0;return true;}
  if(ui.view==0){
    const int period=controls::rowButtonAt(fuelPeriods,x,y,3,10);
    if(period>=0){ui.period=period;return true;}
  }
  return ui.view==1&&pageTouch(ui.page,x,y,(comparisonCount+11)/12);
}
inline void fuelPrices(Canvas& c,const dailydata::FuelPrices& d,const daily_render::FuelUi& ui,int64_t now,
                       bool dark,bool detail,bool notification=false) {
  (void)notification;
  using daily_render::fuelProduct;
  using daily_render::fuelValue;
  using daily_render::fuelLabel;
  const auto p=controls::palette(dark);
  const auto* current=fuelProduct(d.products,d.productCount,ui.product);
  const auto* national=fuelProduct(d.national,d.nationalCount,ui.product);
  const char* region=d.prefectureLabel[0]?d.prefectureLabel:"対象都道府県未確認";
  const char* unit=current&&current->unit[0]?current->unit:national&&national->unit[0]?national->unit:"";
  home::background(c,Tone::Finance,dark);
  title(c,"燃料価格",std::string(region)+"　・　"+daily_render::statusText(daily_render::effectiveStatus(d.prefectureMeta,now)),detail);
  const auto first=std::clamp(ui.page,0,std::max(0,(int(d.comparisonCount)-1)/12))*12;
  const bool matching=int(d.comparisonProduct)==ui.product;
  if(detail&&ui.view==1) {
    label(c,edge,314,width,std::string(fuelLabel(ui.product))+"　都道府県平均　"+unit,30,ink);
    for(int i=0;matching&&i<12&&first+i<d.comparisonCount;++i){
      const auto& item=d.prefectureComparison[first+i];
      const auto area=tile(i%2,2,342+i/2*107,94);
      column(c,area,item.label,daily_render::amount(item.value,item.valueValid,ui.product==3?0:1),{},
           !strcmp(item.code,d.prefectureCode)?info:ink);
    }
    if(!matching||!d.comparisonCount)label(c,edge,562,width,"この品目の比較を取得中・未取得",30);
    paging(c,p,ui.page,(d.comparisonCount+11)/12);
  }else{
    const int y=detail?315:209;
    centered(c,y,fuelLabel(ui.product),32,ink);
    value(c,edge,y+(detail?124:173),width,fuelValue(current),unit,detail?115:174);
    if(!detail)centered(c,441,"調査 "+daily_render::dateText(d.prefectureMeta.periodEnd)+
      "　公表 "+daily_render::dateText(d.prefectureMeta.issuedAt),25);
    constexpr int windows[]={13,26,52};
    const int window=windows[std::clamp(ui.period,0,2)];
    std::array<daily_render::PriceSample,dailydata::kFuelHistory> samples{};
    size_t count=0;
    if(matching)for(int i=std::max(0,int(d.historyCount)-window);i<d.historyCount;++i){
      const auto& item=d.history[i];
      samples[count++]={item.periodEnd,item.value,item.valueValid};
    }
    const bool comparable=current&&national&&current->valueValid&&national->valueValid&&
      !std::strcmp(current->unit,national->unit)&&d.prefectureMeta.periodEndValid&&d.nationalMeta.periodEndValid&&
      d.prefectureMeta.periodEnd==d.nationalMeta.periodEnd;
    const int chartY=detail?572:512;
    label(c,edge,chartY,width,"週次価格推移",32,ink);
    daily_render::priceChart(c,p,{edge,chartY+18,width,detail?282:264},samples.data(),count,8,unit);
    if(detail){
      column(c,tile(0,2,889,130),"全国平均",fuelValue(national)+
        (national&&national->unit[0]?" "+std::string(national->unit):""),daily_render::dateText(d.nationalMeta.periodEnd));
      column(c,tile(1,2,889,130),"全国平均との差",comparable?number(current->value-national->value,1,true)+" "+unit:"比較未確認",
           "同じ調査週の比較");
      tabs(c,p,fuelPeriods,{"13週","26週","52週"},std::clamp(ui.period,0,2));
    }else for(int i=0;i<4;++i){
      const int product=daily_render::fuelHomeProductAt(ui,i);
      const auto* item=product>=0?
        (i==0?fuelProduct(d.national,d.nationalCount,product):fuelProduct(d.products,d.productCount,product)):nullptr;
      column(c,detailTile(i,4),i==0?"全国平均":fuelLabel(product),fuelValue(item),item?item->unit:"");
    }
  }
  if(detail){
    tabs(c,p,fuelProducts,{"レギュラー","ハイオク","軽油","灯油"},ui.product);
    tabs(c,p,detailsTabs,{"価格・推移","都道府県比較"},ui.view);
  }
  footer(c,sourceText(d.meta.source,now));
}

inline constexpr Rect livingMetrics{edge,543,336,60};
inline constexpr Rect livingPeriods{edge+360,543,width-360,60};
inline Rect livingSeriesCard(int index,int count) {
  const int cols=std::clamp(count,1,3);
  return controls::rowButton({edge,208+index/cols*70,width,58},index%cols,cols,10);
}
inline int periodChoices(dailydata::Frequency f){return f==dailydata::Frequency::Monthly?2:3;}
inline bool touchCost(const dailydata::CostOfLiving& d,daily_render::CostUi& ui,int x,int y) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,3,10);
  if(tab>=0){ui.view=tab;ui.selected=0;return true;}
  if(ui.view==0){
    for(int i=0;i<d.cardCount;++i)if(tile(i%2,2,219+i/2*241,215).contains(x,y)){
      ui.selected=i;ui.view=1;
      return true;
    }
    return false;
  }
  const auto* items=ui.view==2?d.cpiSeries:d.cards;
  const int count=ui.view==2?d.cpiSeriesCount:d.cardCount;
  if(count<=0)return false;
  for(int i=0;i<count;++i)if(livingSeriesCard(i,count).contains(x,y)){
    ui.selected=i;return true;
  }
  if(ui.view==2){
    const int metric=controls::rowButtonAt(livingMetrics,x,y,2,10);
    if(metric>=0){ui.cpiMetric=metric;return true;}
  }
  const auto frequency=items[std::clamp(ui.selected,0,count-1)].frequency;
  const int period=controls::rowButtonAt(livingPeriods,x,y,periodChoices(frequency),10);
  if(period>=0){ui.period=period;return true;}
  return false;
}
inline void costOfLiving(Canvas& c,const dailydata::CostOfLiving& d,const daily_render::CostUi& ui,int64_t now,
                         bool dark,bool detail,bool notification=false) {
  (void)notification;
  const auto p=controls::palette(dark);
  home::background(c,Tone::Finance,dark);
  const bool cpi=!detail||ui.view==2, list=detail&&ui.view==0;
  const auto* values=cpi?d.cpiSeries:d.cards;
  const int count=cpi?d.cpiSeriesCount:d.cardCount;
  const int index=detail?std::clamp(ui.selected,0,std::max(0,count-1)):daily_render::costHomeCpiSeriesIndex(d);
  const auto* chosen=index>=0&&index<count?&values[index]:nullptr;
  const bool yoy=detail&&cpi&&ui.cpiMetric==1;
  title(c,"生活物価",list?daily_render::costListStatus(d,now):cpi?"消費者物価指数":"公式価格統計",detail);
  if(list){
    for(int i=0;i<d.cardCount;++i){
      const auto& item=d.cards[i];
      const auto box=tile(i%2,2,219+i/2*241,215);
      const auto status=daily_render::statusText(daily_render::effectiveStatus(item.meta,now));
      column(c,box,item.itemLabel,daily_render::amount(item.value,item.valueValid)+" "+item.unit,
           daily_render::dateText(item.periodEnd)+"　"+status);
      label(c,box.x+16,box.y+87,box.w-32,item.geographyLabel,24);
    }
    if(!d.cardCount)label(c,edge,420,width,"生活物価データ未取得",33);
  }else {
    if(detail)for(int i=0;i<count;++i){
      controls::button(c,p,livingSeriesCard(i,count),
        cpi?daily_render::cpiTabLabel(values[i]):values[i].itemLabel,index==i);
    }
    const int heading=detail?(count>3?395:330):199;
    centered(c,heading,chosen?chosen->itemLabel:cpi?"CPI未取得":"価格系列未取得",35,ink);
    value(c,edge,heading+(detail?117:169),width,chosen?daily_render::amount(yoy?chosen->yearOverYearPct:chosen->value,
      yoy?chosen->yearOverYearValid:chosen->valueValid):"--",chosen?(yoy?"%":chosen->unit):"",detail?115:163);
    if(chosen){
      const auto status=daily_render::statusText(daily_render::effectiveStatus(chosen->meta,now));
      centered(c,detail?646:421,std::string(chosen->geographyLabel)+"　"+daily_render::dateText(chosen->periodEnd)+
        "　"+status,24);
      if(cpi&&!detail)centered(c,470,"前年比　"+
        (chosen->yearOverYearValid?number(chosen->yearOverYearPct,1,true)+"%":"未確認"),30,info);
      const auto freq=chosen->frequency;
      const bool daily=freq==dailydata::Frequency::Daily,weekly=freq==dailydata::Frequency::Weekly;
      constexpr int day[]={7,14,30},week[]={13,26,52},month[]={12,24};
      const int* windows=daily?day:weekly?week:month;
      const int options=periodChoices(freq),period=std::clamp(ui.period,0,options-1);
      if(detail){
        if(cpi)tabs(c,p,livingMetrics,{"指数","前年比"},ui.cpiMetric);
        for(int i=0;i<options;++i){
          const auto name=std::to_string(windows[i])+(daily?"日":weekly?"週":"か月");
          controls::button(c,p,controls::rowButton(livingPeriods,i,options,10),name.c_str(),period==i);
        }
      }
      const bool matching=cpi?d.cpiSelectedSeriesValid&&!strcmp(d.cpiSelectedSeriesId,chosen->seriesId):
        d.selectedSeries.definitionValid&&!strcmp(d.selectedSeries.definition.seriesId,chosen->seriesId);
      const auto* raw=cpi?d.cpiHistory:d.selectedSeries.points;
      const int n=cpi?d.cpiHistoryCount:d.selectedSeries.count;
      std::array<daily_render::PriceSample,dailydata::kSelectedCostHistory> points{};
      size_t used=0;
      if(matching)for(int i=detail?std::max(0,n-windows[period]):0;i<n&&used<points.size();++i)
        points[used++]={raw[i].periodEnd,yoy?raw[i].yearOverYearPct:raw[i].value,yoy?raw[i].yearOverYearValid:raw[i].valueValid};
      const int chartY=detail?702:548;
      label(c,edge,chartY,width,cpi?"指数の推移":"価格の推移",29,ink);
      daily_render::priceChart(c,p,{edge,chartY+16,width,detail?294:265},points.data(),used,
        daily?1:weekly?8:32,yoy?"%":chosen->unit);
      if(detail&&chosen->surveyMethod[0])label(c,edge,1030,width,chosen->surveyMethod,22);
    }
    if(!detail)for(int i=0;i<3&&i<d.cardCount;++i){
      const auto& item=d.cards[i];
      column(c,detailTile(i,3),item.itemLabel,daily_render::amount(item.value,item.valueValid),item.unit);
    }
  }
  if(detail)tabs(c,p,detailsTabs,{"品目一覧","価格推移","CPI"},ui.view);
  footer(c,chosen?sourceText(chosen->meta,now):list?"公的代表統計　・　個別店舗の販売価格ではありません":
    "e-Stat / 総務省統計局　・　出典・公表日未確認");
}

inline bool touchOutdoor(daily_render::OutdoorUi& ui,int x,int y) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,4,10);
  if(tab<0)return false;
  ui.metric=tab;
  return true;
}
inline void outdoor(Canvas& c,const dailydata::OutdoorConditions& d,const daily_render::OutdoorUi& ui,
                    int64_t now,bool dark,bool detail,bool notification=false,bool wbgtEnabled=true) {
  (void)notification;
  using namespace daily_render;
  const auto p=controls::palette(dark);
  const auto place=home::locationFreshness(now,d.locationAt);
  const auto content=outdoorContent(d,now,wbgtEnabled);
  const auto& current=d.weather.current;
  const auto* uvMax=content.forecast?outdoorTodayUv(d.weather,now):nullptr;
  const bool wbgt=content.wbgt.time>0;
  const int metric=detail?std::clamp(ui.metric,0,3):0;
  const bool isUv=metric==1,isHeat=metric==2,isHumidity=metric==3;
  constexpr const char* names[]={"体感温度","紫外線 UV","暑さ指数 WBGT","相対湿度"};
  home::background(c,Tone::Sky,dark);
  title(c,"外出環境",locationContext(d.location[0]?d.location:"地点未確認",place),detail,place.warning?caution:muted);
  centered(c,detail?230:210,names[metric],30);
  const auto apparent=content.current&&current.apparentTemperatureValid?outdoorTemperature(current.apparentTemperatureC):"--";
  const auto humidity=content.humidity?pixovue::number(current.humidityPct):"--";
  const auto uv=amount(current.uvIndex,content.current&&current.uvIndexValid);
  const auto heat=amount(content.wbgt.value,wbgt);
  value(c,edge,detail?352:384,width,isUv?uv:isHeat?heat:isHumidity?humidity:apparent,
        isUv?"":isHumidity?"%":"°C",detail?118:174,isHeat&&wbgt?wbgtColor(content.wbgt.value):ink);
  const auto stamp=isHeat&&wbgt?timeText(content.wbgt.time)+(content.wbgt.forecast?" 予報":" 観測"):
    content.current?"モデル値 "+timeText(current.time):outdoorMissingReason(d,now,place.expired);
  centered(c,detail?402:449,stamp,26,muted);
  const bool alert=!place.expired&&outdoorAlertActive(d.alert,now,wbgtEnabled);
  if(alert)centered(c,detail?445:494,std::string(d.alert.level)+"　"+d.alert.area+
    (d.alert.validUntilValid?"　期限 "+timeText(d.alert.validUntil):""),23,caution);
  label(c,edge,detail?497:557,width,detail&&isHeat?"暑さ指数の予報":std::string(names[metric])+"の推移",30,info);
  std::array<scenerender::ChartPoint,24> samples{};
  size_t used=0;
  float lo=0,hi=isUv?10.f:isHumidity?100.f:40.f;
  if(isHeat){
    const auto period=outdoorWbgtPeriod(d.wbgtMeta,now);
    const bool available=!place.expired&&wbgtEnabled&&period!=WbgtPeriod::Closed&&
       period!=WbgtPeriod::Unconfirmed&&wbgtSourceFresh(d.wbgtMeta,now);
    if(available)for(size_t i=0;i<d.wbgtForecastCount&&used<samples.size();++i){
      const auto& h=d.wbgtForecast[i];
      if(h.time<home::hourStart(now))continue;
      const bool present=h.valueValid&&wbgtSourceFresh(h.meta,now);
      samples[used++]={h.time,float(h.value),present,true};
      if(present)hi=std::max(hi,float(h.value));
    }
  }else if(content.forecast)for(size_t i=0;i<d.weather.hourCount&&used<samples.size();++i){
    const auto& h=d.weather.hourly[i];
    if(h.time<home::hourStart(now))continue;
    const float reading=isHumidity?h.humidityPct:isUv?h.uvIndex:h.apparentTemperatureC;
    const bool present=isHumidity?h.humidityValid:isUv?h.uvIndexValid:h.apparentTemperatureValid;
    samples[used++]={h.time,reading,present,h.time>now};
    if(present&&!isHumidity){lo=std::min(lo,reading);hi=std::max(hi,reading);}
  }
  scenerender::chart(c,p,{edge,detail?512:576,width,detail?266:259},samples.data(),used,now,lo,hi,info,false,home::hourSeconds,true);
  const auto wind=amount(current.windKmh/3.6,content.current&&current.windValid)+" m/s";
  const auto gust=amount(current.windGustKmh/3.6,content.current&&current.windGustValid)+" m/s";
  if(detail){
    column(c,tile(0,2,800,122),"風速 / 突風",wind+" / "+gust);
    column(c,tile(1,2,800,122),"外気温",amount(current.temperatureC,content.current&&current.temperatureValid)+"°C");
    column(c,tile(0,2,936,122),"今日の最大 UV",uvMax?pixovue::number(uvMax->uvIndexMax,1):"--");
    column(c,tile(1,2,936,122),"暑さ指数",wbgt?heat+"°C":"--",
      wbgt?(content.wbgt.forecast?"予報":wbgtLabel(content.wbgt.value)):outdoorWbgtStatus(d,now,wbgtEnabled));
    tabs(c,p,detailsTabs,{"体感温度","紫外線","暑さ指数","湿度"},metric);
  }else{
    column(c,detailTile(0,3),"風速",wind,"突風 "+gust);
    column(c,detailTile(1,3),"紫外線 UV",uv,uvMax?"今日の最大 "+pixovue::number(uvMax->uvIndexMax,1):"モデル値");
    if(content.extra==OutdoorExtra::Wbgt)
      column(c,detailTile(2,3),"暑さ指数",heat+"°C",content.wbgt.forecast?"予報":wbgtLabel(content.wbgt.value),wbgtColor(content.wbgt.value));
    else if(content.extra==OutdoorExtra::Extreme)
      column(c,detailTile(2,3),content.extreme.warm?"体感温度の最高":"体感温度の最低",
           outdoorTemperature(content.extreme.value)+"°C",
           outdoorExtremeHours(content.extreme,now));
    else column(c,detailTile(2,3),"湿度",humidity=="--"?humidity:humidity+"%",outdoorWbgtStatus(d,now,wbgtEnabled));
  }
  footer(c,"Open-Meteo モデル / 環境省 WBGT");
}
} // namespace pixovue::portrait

namespace pixovue::portrait {
inline constexpr Rect serviceClose{edge,24,128,66};
inline constexpr Rect altitudeLink{right-255,1007,255,56};
inline constexpr Rect journeyMap{144,293,512,512};
inline Rect personalRow(int i,bool ambient,int count=5){
  if(!ambient)return {edge,218+i*90,width,83};
  const int stride=std::min(113,385/std::max(1,count));
  const int top=460+(385-count*stride)/2;
  return {edge,top+i*stride,width,stride-7};
}
inline void fact(Canvas& c,int y,std::string_view caption,std::string_view measure,
                 std::string_view note={},Color color=ink) {
  line(c,y);
  label(c,edge,y+38,267,caption,26,muted);
  label(c,right,y+38,width-283,measure,30,color,true);
  if(!note.empty())label(c,right,y+69,width,note,21,muted,true);
}
inline void journey(Canvas& c,const Data& d,const v2::JourneyV2* snapshot,v2::Ui ui={},
                    bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  const bool fresh=snapshot&&v2::current(snapshot->base.meta,d.nowEpoch);
  const auto* extras=fresh&&snapshot->extrasValid?&snapshot->extras:nullptr;
  const auto* logger=extras&&extras->loggerValid?&extras->logger:nullptr;
  int64_t fix=0;
  if(logger&&logger->lastLocationValid)ambient::isoEpoch(logger->lastLocationAt,fix);
  const auto position=home::locationFreshness(d.nowEpoch,fix);
  const auto fixText=position.known?"最終測位 "+v2::localTime(fix):
    position.expired?"測位更新待ち":"最終測位未確認";
  const auto observed=d.journeyObserved.empty()?"集計取得時刻未確認":d.journeyObserved;
  const std::string unavailable=snapshot&&snapshot->locationConsent==home_services::Consent::NotGranted?
    "追加データの同意なし":snapshot&&!fresh?d.nowEpoch>0?"追加データの期限切れ":"時計未同期":"追加データ未取得";
  home::background(c,Tone::Green,dark);
  if(ui.page==Page::JourneyLogger){
    title(c,"移動の詳細　ロガー",logger?v2::charging(logger):unavailable,true);
    centered(c,248,"ロガーの電池",31);
    value(c,edge,387,width,logger&&logger->batteryPct.valid?number(logger->batteryPct.value,1):"--","%",133);
    fact(c,452,"最終測位",fixText);
    fact(c,542,"測位精度",logger?v2::quantity(logger->accuracyM," m",1):"未確認");
    fact(c,632,"RSRP",logger?v2::quantity(logger->rsrpDbm," dBm",1):"未確認");
    fact(c,722,"RSRQ",logger?v2::quantity(logger->rsrqDb," dB",1):"未確認");
    fact(c,812,"SNR",logger?v2::quantity(logger->snrDb," dB",1):"未確認");
    fact(c,902,"測位種別",logger&&logger->locationSourceValid?logger->locationSource:"未確認",observed);
    footer(c,"GeoLogKit　・　残時間の推定には電池の残量履歴が必要です");
    return;
  }
  if(ui.page==Page::JourneyHistory){
    title(c,"移動の詳細　7日間","完了6日と当日暫定（JST）",true);
    const int64_t day=d.nowEpoch>0?(d.nowEpoch+9*3600)/86400:-1;
    std::array<v2::PlotPoint,7> points{};
    if(extras&&day>0)for(size_t i=0;i<extras->dayCount;++i){
      const auto& item=extras->days[i];
      const auto date=v2::dayIndex(item.date);
      if(date<day-6||date>day)continue;
      const bool valid=item.distanceKm.valid&&(item.status==home_services::Freshness::Fresh||
        (date==day&&item.status==home_services::Freshness::Partial));
      points[size_t(date-day+6)]={date,item.distanceKm.value,valid,date!=day};
    }
    label(c,edge,264,width,"日別の有効移動距離（km）",32,ink);
    v2::plot(c,points.data(),points.size(),{{118,325,619,365}},day-6,day,normal,
      [](int64_t date){return v2::dayLabel(date,true);});
    column(c,tile(0,3,796,180),"本日・暫定",points[6].valid?number(points[6].value,1)+" km":"未確認",
         extras?"空白は未取得":unavailable);
    column(c,tile(1,3,796,180),"前日",points[5].valid?number(points[5].value,1)+" km":"未確認","完了日");
    column(c,tile(2,3,796,180),"今回の集計",extras?v2::quantity(extras->validPoints," 点"):"未確認","有効点数");
    footer(c,"GeoLogKit / 当日0時（JST）から集計");
    return;
  }
  const bool detail=ui.page==Page::JourneyMap;
  title(c,detail?"移動の詳細　軌跡":"今日の移動",detail?fixText:d.journey.empty()?observed:d.journey,detail);
  const std::string_view status=extras&&extras->distanceStatusValid?extras->distanceStatus:"";
  const bool valid=d.journeyDistanceValid&&std::isfinite(d.journeyDistanceKm)&&status!="no_fix"&&status!="unknown";
  if(detail){
    label(c,edge,242,width,position.known&&!d.journey.empty()?home::locationTitle(d.journey,position):observed,32,ink);
  }else{
    value(c,edge,337,width,valid?number(d.journeyDistanceKm,1):"--","km",179);
  }
  const auto map=detail?journeyMap:Rect{172,374,456,456};
  panel(c,map,rgb(0x172f3a));
  const auto rendered=v2::route(c,d,{map.x,map.y,map.w,map.h});
  if(!rendered.map&&!rendered.points)c.text(400,map.y+map.h/2+15,32,
    status=="no_fix"||d.journeyRouteStatus=="insufficient"?"有効な移動区間なし":"地図・軌跡未取得",muted,false,true);
  if(detail){
    label(c,edge,865,width,rendered.map?"有効移動区間　・　空白は未測位":
      rendered.points?"地図未取得　・　軌跡の模式図":"表示できる移動区間なし",26);
    label(c,edge,920,width,extras?"有効点数 "+v2::quantity(extras->validPoints," 点")+"　・　区間 "+v2::quantity(extras->acceptedSegments):
      unavailable,27,ink);
    label(c,edge,970,width,extras&&extras->maxSpeedMps.valid?"最高速度 "+number(extras->maxSpeedMps.value*3.6,1)+" km/h":observed,25);
    controls::button(c,controls::palette(dark),altitudeLink,"標高の詳細",false);
  }else{
    column(c,detailTile(0,3),"移動時間",extras?v2::duration(extras->movingSeconds):"未確認",
         extras&&extras->stoppedSeconds.valid?"停止 "+v2::duration(extras->stoppedSeconds):"7日間の移動履歴");
    column(c,detailTile(1,3),"平均速度",extras&&extras->averageSpeedMps.valid?
         number(extras->averageSpeedMps.value*3.6,1)+" km/h":"未確認",extras?"提供元の集計":unavailable);
    column(c,detailTile(2,3),"ロガーの電池",logger?v2::quantity(logger->batteryPct,"%",0):"未確認",
         logger?v2::charging(logger):unavailable);
    centered(c,1134,fixText+"　・　"+observed,24);
  }
  auto credit=d.journey.empty()?std::string("GeoLogKit　・　当日0時（JST）から集計"):"GeoLogKit　・　"+std::string(v2::geoLocality);
  if(rendered.map)credit+="\n"+std::string(v2::geoCredit);
  footer(c,credit);
}
inline void journeyAltitude(Canvas& c,const v2::ElevationProfile* profile,v2::Ui ui={},bool notification=false,bool dark=true) {
  (void)notification;
  const bool allowed=v2::altitudeAvailable(profile,ui);
  const int index=v2::altitudeBasis(allowed?profile:nullptr,ui.selected);
  constexpr std::string_view names[]={"楕円体高","標高","地形標高"};
  const auto basis=names[index-1];
  home::background(c,Tone::Green,dark);
  title(c,"移動の詳細　標高",profile&&profile->date[0]?profile->date:"対象日未確認",true);
  const size_t count=allowed?std::min<size_t>(profile->count,std::size(profile->samples)):0;
  std::array<v2::PlotPoint,96> points{};
  double highest=-INFINITY;
  int64_t start=0,end=0;
  unsigned gaps=0;
  bool prior=false;
  for(size_t i=0;i<count;++i){
    const auto& sample=profile->samples[i];
    const auto ref=sample.altitudeReference;
    const auto reading=index==3?sample.terrainElevationM:sample.altitudeM;
    const bool matches=index==3||(index==1?ref==decltype(ref)::Ellipsoid:ref==decltype(ref)::Orthometric);
    const bool valid=sample.atValid&&sample.at>end&&sample.at<=ui.nowEpoch&&matches&&
      (index==3?sample.terrainValid:sample.valid)&&std::isfinite(reading);
    points[i]={sample.at,reading,valid,!sample.breakBefore};
    if(!valid){prior=false;continue;}
    if(start&&(!prior||sample.breakBefore))++gaps;
    if(!start)start=sample.at;
    end=sample.at;highest=std::max(highest,double(reading));prior=true;
  }
  const bool valid=std::isfinite(highest);
  centered(c,236,valid?"有効点の最高高度":!ui.elevationEnabled?"標高データを設定で有効化":
    profile&&profile->consent==home_services::Consent::NotGranted?"標高データの同意なし":"選択基準の標高データ未取得",29);
  value(c,edge,366,width,valid?number(highest,std::trunc(highest)==highest?0:1):"--","m",117);
  centered(c,442,basis,32,info);
  v2::plot(c,points.data(),count,{{117,511,621,269}},start==end?start-30:start,start==end?end+30:end,
    normal,[](int64_t t){return v2::localTime(t);},true);
  column(c,detailTile(0,3),"高度の基準",basis,allowed?"タップして切替":"基準別のデータ未取得");
  column(c,detailTile(1,3),"欠測区間",valid?std::to_string(gaps)+" 区間":"未確認","空白は補間しません");
  column(c,detailTile(2,3),"上昇・下降",allowed?v2::quantity(profile->ascentM," m")+" / "+v2::quantity(profile->descentM," m"):
       "未確認","提供元の算出値");
  footer(c,std::string("GeoLogKit　・　")+(profile&&profile->terrainSourceValid?profile->terrainSource:"高度の基準別に表示"));
}
inline void cost(Canvas& c,const Data& d,const v2::CostV2* snapshot,v2::Ui ui={},bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  using v2::quantity;
  using v2::amount;
  const bool valid=d.costValid&&std::isfinite(d.todayUsd)&&d.todayUsd>=0;
  const auto* source=snapshot&&v2::current(snapshot->base.meta,d.nowEpoch)?snapshot:nullptr;
  const auto asOf=source&&source->asOfValid?v2::localTime(source->asOf)+" 集計":
    d.costObserved.empty()?"集計時刻未確認":d.costObserved;
  const auto scope=source&&source->executionScopeValid?source->executionScope:"対象範囲未確認";
  const int64_t day=d.nowEpoch>0?(d.nowEpoch+9*3600)/86400:v2::dayIndex(d.costDate.c_str());
  using home_services::Optional;
  const auto previous=valid&&source&&source->sameCutoffYesterday.complete&&source->sameCutoffYesterday.usd.valid&&
    source->sameCutoffYesterday.usd.value>0?source->comparison.yesterdayPct:Optional<double>{};
  const auto week=valid&&source&&source->sameCutoff7d.complete&&source->sameCutoff7d.usd.valid&&
    source->sameCutoff7d.usd.value>0?source->comparison.sevenDayMeanPct:Optional<double>{};
  const bool evaluation=source&&source->evaluationDetail.evaluated.valid&&
    source->evaluationDetail.evaluated.value>0&&source->evaluationDetail.accepted.valid&&
    source->evaluationDetail.accepted.value<=source->evaluationDetail.evaluated.value&&source->evaluationDetail.acceptedPct.valid;
  const auto today=source?source->articles.todaySummarized:Optional<uint32_t>{};
  const auto subtitle=asOf+"　・　"+scope;
  home::background(c,Tone::Finance,dark);
  if(ui.page==Page::CostProviders){
    title(c,"Sifto プロバイダー別費用",subtitle,true);
    label(c,edge,236,width,source?v2::coverage(source->coverage):"内訳未取得",30);
    if(source)for(size_t i=0;i<std::min<size_t>(source->providerCount,std::size(source->providers));++i){
      const auto& row=source->providers[i];
      fact(c,274+int(i)*91,std::string_view(row.provider)=="other"?"その他":row.provider,amount(row.usd),
           quantity(row.calls," 回")+"　・　"+quantity(row.articles," 記事"));
    }
    if(valid)label(c,edge,1077,width,"今日 "+std::to_string(d.todayCalls)+" 回　・　今月 "+std::to_string(d.monthCalls)+" 回",25);
  }else if(ui.page==Page::CostEvaluation){
    title(c,"Sifto 評価と処理",subtitle,true);
    if(source){
      const auto& e=source->evaluationDetail;
      fact(c,230,"今日の処理記事",quantity(today," 件"));
      fact(c,328,"今月の処理記事",quantity(source->articles.monthSummarized," 件"));
      fact(c,426,"費用／記事",amount(source->articleCost.usdPerArticle));
      fact(c,524,"評価の通過率",evaluation?quantity(e.acceptedPct,"%",1):"保留",
           evaluation?quantity(e.accepted)+" / "+quantity(e.evaluated," 件"):"通過件数と評価対象数が必要");
      fact(c,622,"評価期間と評価版",e.from[0]?v2::localTime(e.from,true)+" ～ "+v2::localTime(e.to,true):"未確認",e.judgeVersion);
      fact(c,720,"factsトークン／記事",quantity(e.factsTokensPerArticle," tokens",1));
      fact(c,818,"処理待ち",quantity(source->operations.backlog," 件"),
           source->operations.lastSuccessAt[0]?"最終成功 "+v2::localTime(source->operations.lastSuccessAt,true):"最終成功未確認");
      for(size_t i=0;i<source->alertCount;++i)if(source->criticalAlerts[i].state==v2::CostV2::AlertState::Active){
        paragraph(c,edge,954,25,width,3,std::string("要確認　")+source->criticalAlerts[i].reason,caution);
        break;
      }
    }else label(c,edge,378,width,"評価・処理の集計データ未取得",32);
  }else {
    const bool detail=ui.page==Page::CostHistory;
    if(detail)title(c,"Sifto 支出推移",subtitle,true);
    else featureHeader(c,"Sifto 利用コスト");
    if(detail){
      centered(c,242,"本日の推定費用",30);
      value(c,edge,404,width,valid?v2::usd(d.todayUsd):"--","USD",146);
      centered(c,474,"前日同時刻比　"+v2::signedPercent(previous),30,info);
      v2::costTrend(c,d,source,day,{110,601,625,196},552,true,29);
    }else{
      label(c,48,212,410,"本日の推定費用",34,muted);
      label(c,752,212,270,asOf,24,muted,true);
      const std::string estimate=valid?v2::usd(d.todayUsd):"--";
      if(valid&&measure(estimate,182)+measure("USD",62)+16>704){
        featureValue(c,48,355,704,estimate,{},162,0,ink,info);
        c.text(48,422,48,"USD",info);
      }else featureValue(c,48,419,704,estimate,"USD",207,62,ink,info);
      label(c,48,497,704,"前日同時刻比　"+v2::signedPercent(previous),32,info);
      c.alphaRect(48,558,704,1,muted,48);
      v2::costTrend(c,d,source,day,{122,680,601,220},627,true,29);
    }
    if(detail){
      const auto projection=source&&source->monthProjection.complete&&source->monthProjection.basisValid&&
        std::string_view(source->monthProjection.basis)=="confirmed_plus_7d_average"?source->monthProjection.usd:Optional<double>{};
      column(c,detailTile(0,3),"前日同時刻比",v2::signedPercent(previous),
           source?amount(source->sameCutoffYesterday.usd):"比較対象未取得");
      column(c,detailTile(1,3),"7日平均の同時刻比",v2::signedPercent(week),
           source?amount(source->sameCutoff7d.usd):"比較対象未取得");
      column(c,detailTile(2,3),"月末見込み",amount(projection),
           projection.valid?"今月確定分と7日平均":"完了日の実績が必要");
    }else{
      const bool budget=valid&&ui.costBudgetUsd>0&&std::isfinite(d.monthUsd)&&d.monthUsd>=0;
      column(c,costMetric(0),"今月の累計",valid?v2::usd(d.monthUsd)+" USD":"未取得",
           budget?"予算 "+std::to_string(ui.costBudgetUsd)+" USD　"+number(d.monthUsd*100/ui.costBudgetUsd)+"%":"プロバイダー別費用");
      column(c,costMetric(1),"本日の処理記事",quantity(today," 件"),today.valid?"完了記事":
           valid?std::to_string(d.todayCalls)+" 回のAPI呼び出し":"未取得");
      column(c,costMetric(2),"評価通過率",evaluation?quantity(source->evaluationDetail.acceptedPct,"%",1):"未確認",
           evaluation?quantity(source->evaluationDetail.accepted)+" / "+quantity(source->evaluationDetail.evaluated," 件"):"評価集計未取得");
    }
  }
  if(ui.page==Page::Home)featureFooter(c,source?"Sifto 推定値　／　"+v2::coverage(source->coverage)+"　・　請求は明細を参照":
    "Sifto　・　API呼び出し回数と推定費用");
  else footer(c,source?"Sifto　・　利用記録による推定　・　"+v2::coverage(source->coverage)+"　・　請求は請求明細を参照":
    "Sifto　・　API呼び出し回数と推定費用");
}
inline void myInfra(Canvas& c,const v2::MyInfraV2* data,int64_t now,v2::Ui ui={},
                    bool notification=false,bool dark=true) {
  (void)notification;
  using v2::Page;
  const auto view=v2::infraRows(data,now,ui.page);
  const bool ambient=ui.page==Page::Home;
  const int known=view.attention+view.normal,total=known+view.unknown;
  const auto p=controls::palette(dark);
  const auto summary=data?(view.fresh?"集計 "+v2::localTime(data->checkedAt,true):
    now>0?"集計の期限切れ":"時計未同期"):"サービス集計未取得";
  home::background(c,Tone::Blue,dark);
  if(ui.page==Page::MyInfraService){
    title(c,"サービスの詳細",summary,true);
    if(data&&ui.selected<data->serviceCount&&ui.selected<std::size(data->services)){
      const auto& item=data->services[ui.selected];
      const auto state=view.states[ui.selected];
      paragraph(c,edge,266,45,width,2,item.name,ink);
      fact(c,391,"サービスの状態",v2::infraLabel(state,item),{},v2::infraColor(state));
      fact(c,495,"確認内容",v2::entryReason(item,state,now,view.fresh));
      fact(c,599,"最終報告",item.checkedAtValid?v2::localTime(item.checkedAt,true):"未確認","JST");
      fact(c,703,"報告の有効期限",item.expiresAtValid?v2::localTime(item.expiresAt,true):"未確認","JST");
      fact(c,807,"処理の遅れ",state!=home_services::MyInfraState::Unknown?v2::duration(item.lagSeconds):"未確認");
    }else label(c,edge,430,width,"サービス詳細未取得",35);
  }else{
    title(c,ambient?"自分のサービス":ui.page==Page::MyInfraAttention?"要確認のサービス":
      ui.page==Page::MyInfraNormal?"正常のサービス":"未確認のサービス",summary,!ambient);
    const bool multiple=ambient&&view.size>home::serviceLayout::homeRows;
    const auto summaryColumn=[&](int i){return multiple?tile(i,3,853,130):detailTile(i,3);};
    if(ambient){
      centered(c,211,"要確認のサービス　・　監視対象 "+std::to_string(total)+" 件",28);
      value(c,edge,371,width,known?std::to_string(view.attention):"--","件",159,view.attention?caution:ink);
      centered(c,433,known?view.attention?"遅延・機能低下・障害":view.unknown?
        "確認済み範囲で0件・未確認あり":"全対象が正常":total?"全件未確認":"監視対象未確認",27);
      column(c,summaryColumn(0),"正常",data?v2::infraCount(view.normal):"未確認","監視対象のうち",normal);
      column(c,summaryColumn(1),"要確認",known?v2::infraCount(view.attention):"未確認","遅延・機能低下・障害",caution);
      column(c,summaryColumn(2),"未確認",data?v2::infraCount(view.unknown):"未確認","期限切れ・未報告を含む");
    }
    const int first=v2::infraStart(ui,view),n=v2::infraPageSize(ui.page);
    if(!view.size)label(c,edge,ambient?560:401,width,view.fresh?"該当サービスなし":"一覧未取得",31);
    if(data)for(int i=0;i<n&&first+i<view.size;++i){
      const int index=view.indices[first+i];
      const auto& item=data->services[index];
      const auto state=view.states[index];
      const auto r=personalRow(i,ambient,std::min(n,int(view.size)-first));
      const int offset=ambient?(r.h-62)/2:0;
      if(ambient)line(c,r.y);
      else panel(c,r,p.panel);
      c.circle({edge+17,r.y+offset+25},6,v2::infraColor(state));
      label(c,edge+33,r.y+offset+33,430,item.name,27,ink);
      label(c,right-12,r.y+offset+33,252,v2::infraLabel(state,item),26,v2::infraColor(state),true);
      label(c,edge+33,r.y+offset+(ambient?57:66),width-45,v2::entryReason(item,state,now,view.fresh),20);
    }
    if(first>0)controls::button(c,p,pageBack,"前へ",false);
    if(first+n<view.size)controls::button(c,p,pageNext,"次へ",false);
  }
  footer(c,"Pixovue　・　許可済みサービスの読み取り専用集計");
}
inline v2::Hit serviceTap(SceneId scene,v2::Ui ui,int x,int y,const v2::MyInfraV2* infra=nullptr,
                         int64_t now=0,const v2::ElevationProfile* elevation=nullptr) {
  using v2::Page;
  using v2::TapAction;
  if(ui.page!=Page::Home&&serviceClose.contains(x,y))return {TapAction::Close};
  int column=-1;
  for(int i=0;i<3;++i)if(detailTile(i,3).contains(x,y))column=i;
  if(scene==SceneId::Journey){
    if(ui.page==Page::JourneyMap&&altitudeLink.contains(x,y))return {TapAction::Open,Page::JourneyAltitude};
    if(ui.page==Page::JourneyAltitude&&column==0&&v2::altitudeAvailable(elevation,ui))
      return {TapAction::Open,Page::JourneyAltitude,static_cast<uint8_t>(v2::altitudeBasis(elevation,ui.selected)%3+1)};
    if(ui.page!=Page::Home)return {};
    if(primaryTap.contains(x,y))return {TapAction::Open,Page::JourneyMap};
    if(column==0)return {TapAction::Open,Page::JourneyHistory};
    if(column==2)return {TapAction::Open,Page::JourneyLogger};
  }else if(scene==SceneId::Cost&&ui.page==Page::Home){
    column=-1;
    for(int i=0;i<3;++i)if(costMetric(i).contains(x,y))column=i;
    if(costPrimary.contains(x,y))return {TapAction::Open,Page::CostHistory};
    if(column==0)return {TapAction::Open,Page::CostProviders};
    if(column>0)return {TapAction::Open,Page::CostEvaluation};
  }else if(scene==SceneId::MyInfra&&(v2::infraList(ui.page)||ui.page==Page::Home)){
    const auto view=v2::infraRows(infra,now,ui.page);
    if(ui.page==Page::Home&&view.size>home::serviceLayout::homeRows){
      column=-1;
      for(int i=0;i<3;++i)if(tile(i,3,853,130).contains(x,y))column=i;
    }
    const int first=v2::infraStart(ui,view),n=v2::infraPageSize(ui.page);
    if(first>0&&pageBack.contains(x,y))return {TapAction::PageBack,ui.page,static_cast<uint8_t>(first-n)};
    if(first+n<view.size&&pageNext.contains(x,y))return {TapAction::PageForward,ui.page,static_cast<uint8_t>(first+n)};
    for(int i=0;i<n&&first+i<view.size;++i)if(personalRow(i,ui.page==Page::Home,std::min(n,int(view.size)-first)).contains(x,y))
      return {TapAction::Open,Page::MyInfraService,view.indices[first+i]};
    if(ui.page==Page::Home){
      if(column==0)return {TapAction::Open,Page::MyInfraNormal};
      if(column==2)return {TapAction::Open,Page::MyInfraUnknown};
      if(column==1||Rect{edge,174,width,276}.contains(x,y))return {TapAction::Open,Page::MyInfraAttention};
    }
  }
  return {};
}
} // namespace pixovue::portrait

namespace pixovue::portrait {
inline constexpr int infraServiceRows=12,infraWorldRows=5,infraAwsRows=6;
inline constexpr Rect infraAwsLink{182,24,156,66};
inline constexpr Rect infraReturnLink{182,24,216,66};
inline constexpr Rect infraAwsGlobal{edge,888,356,68},infraAwsUnknown{408,888,356,68};
inline constexpr Rect infraDetailNext{right-156,1029,156,56};
inline constexpr Rect infraWorldMap{edge,204,width,(width*3+2)/5};

inline Rect infraServiceCard(int index) {return tile(index%2,2,210+index/2*128,116);}
inline Rect infraWorldCard(int index) {return {edge,infraWorldMap.y+infraWorldMap.h+52+index*74,width,69};}
inline Rect infraAwsCard(int index) {return tile(index%2,2,216+index/2*220,206);}
template<class Row>
inline int rowAt(Row row,int count,int x,int y){
  for(int i=0;i<count;++i)if(row(i).contains(x,y))return i;
  return -1;
}
inline int infraServiceCardAt(int x,int y) {return rowAt(infraServiceCard,infraServiceRows,x,y);}
inline int infraWorldCardAt(int x,int y) {return rowAt(infraWorldCard,infraWorldRows,x,y);}
inline int infraAwsCardAt(int x,int y) {return rowAt(infraAwsCard,infraAwsRows,x,y);}
inline std::string infraStatus(const char* quality,const char* at,bool stale) {
  return std::string(stale?"更新停止":infra::qualityLabel(quality))+"　"+infra::timestamp(at);
}
inline void infraServiceLogo(Canvas& c,const infra::Service& service,int x,int y,int side,
                             const uint8_t* cached=nullptr,size_t count=0) {
  if(cached&&count&&c.logoPng(x,y,side,cached,count))return;
  const auto* brand=infra::logos::find(service.id);
  if(brand){
    c.rect(x,y,side,side,rgb(0xe8eef1));
    if(c.logoPng(x,y,side,brand->png,brand->size))return;
  }
  c.circle({x+side/2,y+side/2},side/2,info);
  c.text(x+side/2,y+side/2+8,20,std::string(service.id).substr(0,3),rgb(0x19324a),false,true);
}
inline void renderInfraServices(Canvas& c,const infra::Snapshot& d,size_t offset=0,
                               const uint8_t* const* cached=nullptr,const size_t* cachedSizes=nullptr,
                               bool stale=false) {
  const auto p=controls::palette(true);
  home::background(c,Tone::Blue,true);
  title(c,"サービス稼働",infraStatus(d.quality,d.lastSuccess,stale),true,stale?caution:muted);
  controls::button(c,p,infraAwsLink,"AWS",false);
  if(!d.available||!d.serviceCount){
    label(c,edge,421,width,d.available?"登録サービスなし":"サービス状況を取得できません",35);
    return;
  }
  const auto* important=stale?nullptr:infra::incidentAt(d,0);
  for(int i=0;i<infraServiceRows&&offset+size_t(i)<d.serviceCount;++i){
    const auto& service=d.services[offset+size_t(i)];
    const auto r=infraServiceCard(i);
    panel(c,r,p.panel);
    infraServiceLogo(c,service,r.x+12,r.y+11,45,cached?cached[i]:nullptr,cachedSizes?cachedSizes[i]:0);
    label(c,r.x+68,r.y+31,r.w-80,service.name[0]?service.name:service.id,25,ink);
    const auto color=stale?muted:mix(infra::serviceColor(service),ink,.46f);
    label(c,r.x+68,r.y+59,r.w-80,infra::serviceLabel(service),21,color);
    const auto scope=service.observationScope[0]?service.observationScope:service.scope[0]?service.scope:"対象範囲未確認";
    label(c,r.x+12,r.y+82,r.w-24,scope,19);
    label(c,r.x+12,r.y+104,r.w-24,
      infraStatus(service.quality,service.observationAt[0]?service.observationAt:service.lastSuccess,stale),18,
      stale?caution:muted);
  }
  if(d.serviceCount>infraServiceRows){
    controls::button(c,p,pageNext,"次の一覧",false);
    label(c,edge,pageNext.y+40,378,
      std::to_string(offset+1)+"-"+std::to_string(std::min(offset+infraServiceRows,d.serviceCount))+
      " / "+std::to_string(d.serviceCount),25);
  }
  if(important)label(c,edge,1108,width,std::string(important->name)+"　・　"+infra::serviceLabel(*important),27,caution);
  footer(c,"各サービスの公式発表と観測値");
}
inline void renderInfraAws(Canvas& c,const infra::Snapshot& d,bool stale=false,size_t offset=0) {
  const auto p=controls::palette(true);
  home::background(c,Tone::Blue,true);
  title(c,"AWS リージョン",infraStatus(d.regionCount?d.regions[0].quality:d.quality,
    d.regionCount?d.regions[0].lastSuccess:d.lastSuccess,stale),true,stale?caution:muted);
  controls::button(c,p,infraReturnLink,"一覧に戻る",false);
  if(!d.available||!d.regionCount){
    label(c,edge,421,width,"AWS の地域状況を取得できません",34);
    return;
  }
  if(offset>=d.regionCount)offset=0;
  for(int i=0;i<infraAwsRows&&offset+size_t(i)<d.regionCount;++i){
    const auto& row=d.regions[offset+size_t(i)];
    const auto box=infraAwsCard(i);
    const Color color=mix(infra::severityColor(row.severity),ink,.47f);
    panel(c,box,p.panel);
    label(c,box.x+18,box.y+36,box.w-36,row.name,26,ink);
    label(c,box.x+18,box.y+70,box.w-36,row.id,21);
    label(c,box.x+18,box.y+105,box.w-36,std::to_string(row.affected)+" 影響サービス / 取得対象 "+std::to_string(row.covered),22);
    label(c,box.x+18,box.y+153,box.w-36,infra::awsRegionLabel(row),34,color);
    label(c,box.x+18,box.y+187,box.w-36,stale?"更新停止":infra::qualityLabel(row.quality),20);
  }
  if(d.regionCount>6)
    controls::button(c,p,infraAwsGlobal,("グローバル　"+std::string(infra::awsRegionLabel(d.regions[6]))).c_str(),false);
  if(d.regionCount>7&&d.regions[7].eventId[0])
    controls::button(c,p,infraAwsUnknown,("未特定　"+std::string(infra::awsRegionLabel(d.regions[7]))).c_str(),false);
  if(d.regionCount>8)controls::button(c,p,pageNext,infra::nextAwsPage(offset,d.regionCount)?"次の地域":"優先地域に戻る",false);
  footer(c,"AWS Health　・　公開情報");
}
inline void drawInfraWorldMap(Canvas& c,const infra::Snapshot& d,Rect map,const char* selected="") {
  infra_world::renderWorldMap(c,d,map.x,map.y,map.w,map.h);
  if(!selected||!*selected)return;
  const auto* point=internet_health::worldPoint(selected);
  if(!point)return;
  const Point at{map.x+point->x*map.w/1000,map.y+point->y*map.h/600};
  c.circle(at,9,ink);
  c.circle(at,5,info);
}
inline void renderInfraWorld(Canvas& c,const infra::Snapshot& d,const char* country="",bool stale=false,size_t offset=0) {
  home::background(c,Tone::Blue,true);
  title(c,"世界の通信障害",infraStatus(d.worldQuality,d.worldLastSuccess,stale),true,stale?caution:muted);
  drawInfraWorldMap(c,d,infraWorldMap,country);
  infra::WorldRow rows[infra::kEvents]{};
  const size_t count=infra::worldRows(d,country,rows,std::size(rows));
  const size_t active=std::count_if(rows,rows+count,[](const infra::WorldRow& r){return !r.event->endedAt[0];});
  label(c,edge,679,width,(country&&*country?std::string(country)+"　":"全世界　")+
    "進行中 "+std::to_string(active)+" / 終了7日 "+std::to_string(count-active)+(count>5?
    "　"+std::to_string(std::min(offset+1,count))+"-"+std::to_string(std::min(offset+infraWorldRows,count)):""),25,info);
  for(int i=0;i<infraWorldRows&&offset+size_t(i)<count;++i){
    const auto& e=*rows[offset+size_t(i)].event;
    const auto r=infraWorldCard(i);
    const bool outage=!strcmp(e.kind,"outage"), provider=!strcmp(e.kind,"provider");
    auto color=e.endedAt[0]?rgb(0x7cbfb9):provider?rgb(0x9d8aef):outage?infra::severityColor(e.severity):rgb(0xf0d35e);
    panel(c,r);
    c.circle({r.x+14,r.y+24},6,color);
    label(c,r.x+29,r.y+34,r.w-41,e.title,26,ink);
    const auto status=std::string(provider?"公式地域障害":outage?"通信障害":"通信異常")+"　"+
      infra::worldEventState(e)+"　"+infra::timestamp(e.endedAt[0]?e.endedAt:e.updatedAt);
    label(c,r.x+29,r.y+60,r.w-41,status,20,mix(color,ink,.53f));
  }
  if(!count)label(c,edge,810,width,country&&*country?"選択地域の公表なし":
    !strcmp(d.worldQuality,"fresh")?"対象の進行中・過去7日公表なし":"Radar情報を取得できていません",30);
  footer(c,"Natural Earth / Cloudflare Radar / AWS　・　国をタップして絞り込み");
}
inline void renderInfraDetailPending(Canvas& c,bool failed=false) {
  const auto p=controls::palette(true);
  home::background(c,Tone::Blue,true);
  title(c,"障害の詳細",failed?"接続を確認して再取得します":"公式発表の内容を取得しています",true);
  controls::button(c,p,infraReturnLink,"戻る",false);
  label(c,edge,405,width,failed?"詳細を取得できませんでした":"詳細を読み込んでいます",35);
}
inline void renderInfraDetail(Canvas& c,const infra::Detail& detail) {
  const auto p=controls::palette(true);
  const auto& event=detail.event;
  home::background(c,Tone::Blue,true);
  title(c,"障害の詳細",infra::timestamp(event.observedAt[0]?event.observedAt:event.updatedAt),true);
  controls::button(c,p,infraReturnLink,"戻る",false);
  label(c,edge,240,width,std::string(infra::severityLabel(event.severity))+"　・　"+infra::worldEventState(event),
        32,mix(infra::severityColor(event.severity),ink,.45f));
  paragraph(c,edge,296,37,width,2,event.title,ink);
  const auto published=event.providerTimeLabel[0]?event.providerTimeLabel:event.publishedDate;
  label(c,edge,403,width,std::string(event.providerTimeLabel[0]?"公式発表　":published[0]?"掲載日　":"発生　")+
    (published[0]?std::string(published):infra::timestamp(event.startedAt)),26);
  label(c,edge,442,width,"継続時間　"+infra::elapsed(event),26);
  std::string scope,services;
  for(size_t i=0;i<event.regionCount;++i){
    if(i)scope+=" / ";
    scope+=event.regions[i];
  }
  for(size_t i=0;i<event.serviceCount;++i){
    if(i)services+=" / ";
    services+=event.services[i];
  }
  label(c,edge,485,width,"対象地域　"+(scope.empty()?"地域未特定":scope),26,ink);
  label(c,edge,525,width,"対象サービス　"+(services.empty()?"対象未確認":services),26,ink);
  label(c,edge,578,width,"更新履歴",33,info);
  if(!detail.count)label(c,edge,667,width,"更新履歴なし",27);
  for(size_t i=0;i<std::min<size_t>(detail.count,infra::kUpdates);++i){
    const int y=600+int(i)*140;
    const auto& update=detail.updates[i];
    line(c,y);
    label(c,edge,y+27,width,infra::timestamp(update.at),22,info);
    const auto rows=uitext::wrapPixels(update.text,width,22,4);
    for(size_t j=0;j<rows.size();++j)c.text(edge,y+53+int(j)*25,22,rows[j],ink);
  }
  if(detail.nextCursor[0])controls::button(c,p,infraDetailNext,"次の更新",false);
  if(event.sourceUrl[0])footer(c,std::string("公式情報　")+event.sourceUrl);
}
inline bool renderInfraHome(Canvas& c,const infra::Snapshot& d,infra::View view,
                            bool notification=false,size_t page=0,bool stale=false,
                            const uint8_t* logo=nullptr,size_t logoBytes=0) {
  (void)notification;
  home::background(c,Tone::Blue,true);
  if(view==infra::View::World){
    title(c,"世界の通信障害",infraStatus(d.worldQuality,d.worldLastSuccess,stale),false,stale?caution:muted);
    const auto active=std::count_if(d.events,d.events+d.eventCount,[](const infra::Event& e){return !e.endedAt[0];});
    value(c,edge,311,width,d.worldLastSuccess[0]?std::to_string(active):"--","件",159,active?caution:ink);
    centered(c,370,"進行中の公表",27);
    drawInfraWorldMap(c,d,{edge,405,width,436});
    for(int i=0;i<3&&size_t(i)<d.eventCount;++i){
      const auto& e=d.events[i];
      label(c,edge,901+i*78,width,e.title,28,ink);
      label(c,edge,934+i*78,width,std::string(infra::worldEventState(e))+"　"+infra::timestamp(e.updatedAt),22,info);
    }
    footer(c,"Natural Earth / Cloudflare Radar / AWS");
    return true;
  }
  stale=stale||!strcmp(d.quality,"stale");
  const bool known=!stale&&infra::serviceSnapshotCurrent(d);
  const auto counts=infra::incidentCounts(d,known);
  const auto incidents=counts.total();
  const auto* selected=page&&page<=incidents?infra::incidentAt(d,page-1):nullptr;
  if(selected){
    title(c,"サービス稼働","進行中の障害　"+std::to_string(page)+" / "+std::to_string(incidents));
    const auto tone=!strcmp(selected->severity,"major_outage")?home::issue:caution;
    const auto* brand=infra::logos::find(selected->id);
    if((logo&&logoBytes)||brand)infraServiceLogo(c,*selected,312,257,176,logo,logoBytes);
    else{
      infra::serviceRing(c,{400,372},tone);
      c.text(400,413,108,"!",tone,false,true);
    }
    const auto name=uitext::fitText(selected->name[0]?selected->name:selected->id,width,87,38,0);
    c.text(400,657,name.size,name.value,ink,false,true);
    const auto state=uitext::fitText(infra::severityLabel(selected->severity),width,58,30,0);
    c.text(400,762,state.size,state.value,tone,false,true);
    const auto* impact=selected->observationScope[0]?selected->observationScope:selected->scope;
    column(c,detailTile(0,3),"影響範囲",impact[0]?impact:"未確認","公式発表");
    column(c,detailTile(1,3),"最終確認",infra::timestamp(selected->observationAt[0]?selected->observationAt:selected->lastSuccess),"JST");
    column(c,detailTile(2,3),"監視対象",std::to_string(d.serviceCount),"サービス");
  }else{
    featureHeader(c,"サービス稼働");
    const auto tone=!known?muted:counts.major?home::issue:incidents?caution:normal;
    label(c,48,224,704,stale?"最新のサービス状況を確認できません":
      known?(incidents?"障害・性能低下を公表中":"公表中の障害・性能低下なし"):"サービスデータを取得できません",34,muted);
    const std::string total=known?std::to_string(incidents):"--";
    const auto monitored=known?"監視対象 "+std::to_string(d.serviceCount)+"件":"監視対象 未確認";
    const auto note=uitext::fitText(monitored,274,37,23,0);
    featureValue(c,48,486,704-note.size-measure(note.value,note.size),total,"件",266,60,
                 known&&!incidents?ink:tone,ink);
    c.text(752,482,note.size,note.value,muted,true);
    label(c,48,620,704,"公表内容の内訳",29,muted);
    const char* names[]={"重大障害","一部障害","性能低下"};
    const size_t values[]={counts.major,counts.partial,counts.degraded};
    for(int i=0;i<3;++i){
      const int y=672+i*140;
      c.alphaRect(48,y,704,2,muted,56);
      label(c,48,y+84,410,names[i],36,ink);
      label(c,752,y+84,260,known?std::to_string(values[i])+" 件":"未確認",36,
        !known?muted:values[i]?(i?caution:home::issue):muted,true);
    }
    label(c,48,1152,704,stale?"更新停止":!d.lastSuccess[0]?std::string("最終確認 未取得"):"最終確認　"+infra::timestamp(d.lastSuccess)+" JST",24,muted);

  }
  if(selected)footer(c,"サービス提供元の公開情報 / 状態が未公表の場合があります");
  else featureFooter(c,"サービス提供元の公開情報 / 状態が未公表の場合があります");
  return true;
}

inline constexpr Rect internetMap{edge,412,width,(width*3+2)/5};
inline constexpr Rect internetTabs{edge,204,width,56};
inline int homeRootActionAt(int x,int y,size_t current) {
  return internet_health::otherRoot(current,homeRegionAt(SceneId::InternetHealth,x,y)-3);
}
inline internet_health::MapControlHit internetMapControlAt(int x,int y) {
  const int i=controls::rowButtonAt(internetTabs,x,y,4,10);
  if(i==0)return {true,-1};
  if(i>0)return {false,i-1};
  return {};
}
inline void internetHealth(Canvas& c,const internet_health::WorldSnapshot& d,const internet_health::WorldDetail* detail,
                           const char* country,bool ipv6,size_t root,bool trusted,int64_t now,bool detailView,
                           bool notification=false) {
  (void)notification;
  using namespace internet_health;
  home::background(c,Tone::Blue,true);
  const auto p=controls::palette(true);
  constexpr const char* labels[]={"Root A","Root F","Root K"};
  const auto rootIndex=std::min(root,kRoots-1);
  const auto* summary=find(d,country);
  const auto* sf=summary?(ipv6?&summary->v6:&summary->v4):nullptr;
  const auto* df=detail&&country&&!strcmp(detail->code,country)?(ipv6?&detail->v6:&detail->v4):nullptr;
  const bool matching=trusted&&df&&df->supported&&sf&&sf->supported&&sf->windowEnd&&sf->windowEnd==df->windowEnd;
  const auto* probe=matching?&df->region.roots[rootIndex]:nullptr;
  const bool stale=sf&&sf->windowEnd&&now-sf->windowEnd>1800;
  const auto time=sf&&sf->windowEnd?atText(sf->windowEnd):"時刻未確認";
  const std::string_view location=country&&*country?(!strcmp(country,"JP")?"日本":country):"国未選択";
  const std::string status=!trusted?"時刻未同期 / 状態未確認":d.unavailable?"世界一覧を取得中":
    !sf||!sf->supported?"このAFの観測なし":stale?"過去の観測":matching?familyStateText(df->region):
    sf->quality==Quality::Partial?"一部取得":"国別詳細を取得中";
  title(c,"通信実測",std::string(location)+"　・　"+(ipv6?"IPv6":"IPv4")+"　・　"+labels[rootIndex],detailView);
  if(detailView){
    for(int i=0;i<4;++i)
      controls::button(c,p,controls::rowButton(internetTabs,i,4,10),i==0?(ipv6?"IPv6":"IPv4"):labels[i-1],
                       i==0||size_t(i-1)==rootIndex);
    value(c,edge,357,width,probe&&probe->hasP50?std::to_string(int(probe->p50+.5f)):"--","ms",88);
    centered(c,393,status+"　"+time,24,stale?caution:info);
    worldMap(c,d,country,ipv6,now,internetMap.x,internetMap.y,internetMap.w,internetMap.h);
    label(c,edge,893,width,"観測 "+std::to_string(recentReportingCountries(d,ipv6,now))+" / "+std::to_string(d.count)+
      "　・　選択した国の RTT 中央値",23,info);
    for(int i=0;i<3;++i){
      const auto* item=matching?&df->region.roots[i]:nullptr;
      column(c,tile(i,3,908,153),labels[i],item&&item->hasP50?std::to_string(int(item->p50+.5f))+" ms":"未取得",
        item?"P95 "+(item->hasP95?std::to_string(int(item->p95+.5f))+" ms":"--")+"　損失 "+lossText(item):"観測値未取得",
        size_t(i)==rootIndex?info:ink);
    }
  }else{
    value(c,edge,303,width,probe&&probe->hasP50?std::to_string(int(probe->p50+.5f)):"--","ms",161);
    centered(c,359,status+"　・　往復時間の中央値",28,stale?caution:info);
    worldMap(c,d,country,ipv6,now,edge,384,width,437);
    column(c,detailTile(0,4),"パケット損失",probe&&probe->sent?lossText(probe):"未取得");
    column(c,detailTile(1,4),"プローブ",probe?std::to_string(probe->reporting)+" / "+
      std::to_string(probe->expected):"未取得");
    for(int i=0;i<2;++i){
      const int index=otherRoot(rootIndex,i);
      const auto* item=matching?&df->region.roots[index]:nullptr;
      column(c,detailTile(i+2,4),labels[index],item&&item->hasP50?std::to_string(int(item->p50+.5f))+" ms":"未取得");
    }
  }
  footer(c,std::string("RIPE Atlas (RIPE NCC)　")+time+"　・　公開Probeによる観測値"+
    (d.synthetic?"　合成データ":""));
}
} // namespace pixovue::portrait
