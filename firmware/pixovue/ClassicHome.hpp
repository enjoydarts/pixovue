#pragma once
#include "ClassicHomeCharts.hpp"
#include "HomePrimary.hpp"

namespace pixovue {
inline void drawHomeTime(Canvas& c,const Data& d) {
  home::primary(c,d.time,{},395,232,834);
}

// Draw the two silhouettes by scanline so their shading remains continuous
// across the overlapping circles. Other precipitation uses the WMO renderer.
inline void skyIcon(Canvas& c,Point p,int r,int code,bool night,Color bg) {
  using K=WeatherKind;
  const auto kind=weatherVisual(code).kind;
  if(night || (kind!=K::Clear && kind!=K::MostlyClear && kind!=K::PartlyCloudy && code!=3)){
    if(kind!=K::Unknown)weatherIcon(c,p,r,code,night,bg);
    return;
  }
  if(code!=3) {
    const bool clear=kind==K::Clear;
    const int radius=clear?r*3/4:r*61/100;
    const int x=p.x+(clear?0:r*42/100),y=p.y-(clear?0:r*36/100);
    for(int i=-radius;i<=radius;++i) {
      const int w=int(std::sqrt(radius*radius-i*i));
      c.rect(x-w,y+i,2*w+1,1,mix(rgb(0xffeca3),rgb(0xff9e40),float(i+radius)/(radius*2)));
    }
    if(clear)return;
  }
  const int cy=p.y+(code==3?0:r/4);
  for(int i=-r;i<=r/2;++i) {
    int left=r*2,rightEdge=-r*2;
    auto disk=[&](int offset,int dy,int radius) {
      const int y=i-dy*r/100,rad=r*radius/100;
      if(std::abs(y)>rad)return;
      const int w=int(std::sqrt(rad*rad-y*y));
      left=std::min(left,offset*r/100-w);
      rightEdge=std::max(rightEdge,offset*r/100+w);
    };
    disk(-77,0,50);disk(-20,-32,68);disk(41,6,44);
    if(rightEdge>=left)c.rect(p.x+left,cy+i,rightEdge-left+1,1,
        mix(rgb(0xf9ffff),rgb(0x98b2cb),float(i+r)/(r*1.5f)));
  }
}

inline void classicHeader(Canvas& c,std::string title,std::string subtitle,
                          const home::LocationFreshness& location,bool stale=false) {
  using namespace home;
  label(c,edge,87,750,title,36,ink);
  if(!location.status.empty()) {
    if(!subtitle.empty())subtitle+="　・　";
    subtitle+=location.status;
  }
  label(c,edge,131,750,subtitle,25,location.warning||stale?caution:classic::chartCaption);
}

inline std::string weatherFooter(const Data& d,std::string_view detail={}) {
  std::string source="Open-Meteo";
  if(!detail.empty())source+="　"+std::string(detail);
  if(d.weatherModelAt>0)source+="　気象モデル "+classic::timeLabel(d.weatherModelAt);
  if(d.weatherFetchedAt>0)source+="　取得 "+classic::timeLabel(d.weatherFetchedAt);
  if(d.weatherStale)source+="　旧データ";
  return source;
}

inline void hourStrip(Canvas& c,const Data& d) {
  using namespace home;
  divider(c);
  const auto hours=classic::hourWindow(d);
  const auto start=classic::nextHour(d.nowEpoch);
  for(size_t i=0;i<d.hours.size();++i) {
    const auto* h=hours[i];
    columnSeparator(c,int(i),4);
    const int x=columnRect(int(i),4).x;
    label(c,x,575,165,d.nowEpoch?classic::hourLabel(d.nowEpoch,start+i*classic::hourSeconds):"--",28);
    if(h&&h->weatherCode>=0)
      skyIcon(c,{x+196,569},30,h->weatherCode,classic::isNight(*h),rgb(0x17283a));
    label(c,x,660,117,h&&std::isfinite(h->temp)?number(h->temp)+"°":"--",52,ink);
    label(c,x+113,655,143,h&&classic::validRain(h->rainPct)?"降水 "+number(h->rainPct)+"%":
          h?"降水未取得":"予報なし",22,info);
  }
}

inline bool currentWeather(const Data& d) {
  return d.weatherValid&&!d.weatherLocation.expired&&std::isfinite(d.temperature);
}

inline std::string weatherPlace(std::string_view title,const Data& d) {
  const auto place=home::locationTitle(d.location,d.weatherLocation);
  return place.empty()?std::string(title):std::string(title)+"　"+place;
}

inline void weatherHome(Canvas& c,const Data& d,bool notificationVisible) {
  using namespace home;
  using namespace classic;
  const bool valid=currentWeather(d);
  const bool hasLocation=!d.weatherLocation.expired;
  const bool apparent=hasLocation&&std::isfinite(d.weatherFeelsLike);
  const bool humidity=hasLocation&&d.weatherHumidityValid&&std::isfinite(d.weatherHumidity);
  std::string subtitle=valid?"現在気温":"現在気温未取得";
  if(valid&&d.weatherStale)subtitle="現在気温の旧データ";
  if(hasLocation&&d.weatherCode>=0&&!d.condition.empty())subtitle+="　"+d.condition;
  classicHeader(c,weatherPlace("天気",d),subtitle,d.weatherLocation,d.weatherStale);
  const int panel=primary(c,valid?number(d.temperature):"--",valid?"°C":"",375,226,640);
  if(!valid&&!apparent&&!humidity)
    label(c,68,462,520,hasLocation?"現在気温を取得できません":"位置の再取得待ち",37,muted);
  else {
    std::string context="体感 "+(apparent?number(d.weatherFeelsLike)+"°":"--");
    context+="　湿度 "+(humidity?number(d.weatherHumidity)+"%":"--");
    label(c,68,462,520,context,39,ink);
  }
  const auto hours=hourWindow(d);
  weatherChart(c,d,hours,panel);
  divider(c);
  const auto peak=panel<=right-320?rainPeak(hours):RainPeak{};
  const auto period=peak.value>0?rainInterval(d.nowEpoch,nextHour(d.nowEpoch)+peak.index*classic::hourSeconds):"表示期間内";
  int expectedPoints=0;
  for(size_t i=0;i<hours.size();++i) {
    if(hours[i]&&(std::isfinite(hours[i]->temp)||validRain(hours[i]->rainPct)))expectedPoints=int(i)+1;
  }
  if(d.weatherForecastDays==7)expectedPoints=hours.size();
  const bool partial=peak.count<expectedPoints;
  column(c,0,3,"降水確率のピーク",peak.count?number(peak.value)+"%":"未取得",
         peak.count?period+(partial?"　取得分の最大":""):"表示期間内",chartBlue);
  const bool wind=hasLocation&&std::isfinite(d.weatherWindSpeed);
  constexpr const char* directions[]={"北","北東","東","南東","南","南西","西","北西"};
  const auto windLabel=wind&&d.weatherWindDirection>=0&&d.weatherWindDirection<=360?
    std::string(directions[((d.weatherWindDirection+22)/45)%8])+"の風":"風向未取得";
  column(c,1,3,"風速",wind?number(d.weatherWindSpeed,1)+" m/s":"未取得",windLabel);
  const bool pressure=hasLocation&&std::isfinite(d.weatherPressure);
  const auto pressureLabel=pressure&&d.weatherModelAt>0?timeLabel(d.weatherModelAt)+" のモデル値":"モデル値";
  column(c,2,3,"海面気圧",pressure?number(d.weatherPressure)+" hPa":"未取得",pressureLabel);
  footer(c,weatherFooter(d),notificationVisible);
}

inline void forecastHome(Canvas& c,const Data& d,bool notificationVisible) {
  using namespace home;
  using namespace classic;
  const auto& today=d.forecast.front();
  const bool present=dayPresent(today)&&!d.weatherLocation.expired;
  const bool high=present&&std::isfinite(today.high),low=present&&std::isfinite(today.low);
  const int days=d.weatherForecastDays==7?7:5;
  const auto known=std::count_if(d.forecast.begin(),d.forecast.begin()+days,[](const ForecastPoint& day) {
    return day.valid && std::isfinite(day.high) && std::isfinite(day.low) && validRain(day.precipitationPct);
  });
  const std::string duration=std::to_string(days)+"日間予報";
  auto subtitle=d.date+(days==7&&known<days?"　予報は一部未取得":"");
  if(d.weatherStale)subtitle+="　旧データ";
  classicHeader(c,weatherPlace("週間予報",d),subtitle,d.weatherLocation,d.weatherStale);
  const int panel=primary(c,high?number(today.high):"--",high?"°C":"",370,216,648);
  label(c,68,high?462:430,555,"今日の最高気温",40,ink);
  if(!high)label(c,68,475,555,"今日の予報未取得",24,muted);
  forecastRanges(c,d,panel,days);
  divider(c);
  column(c,0,3,"今日の最低気温",low?number(today.low)+"°C":"未取得",
         low&&high?"日較差 "+number(today.high-today.low)+"°C":"日較差未取得",chartBlue);
  column(c,1,3,"今日の天気",present&&!today.condition.empty()?today.condition:"未取得",
         present&&std::isfinite(today.windSpeed)?"最大風速 "+number(today.windSpeed,1)+" m/s":"最大風速未取得");
  column(c,2,3,"今日の最大降水確率",present&&validRain(today.precipitationPct)?number(today.precipitationPct)+"%":"未取得",
         "日別予報の最大値",chartBlue);
  footer(c,weatherFooter(d,duration),notificationVisible);
}

inline void humidityDial(Canvas& c,const Data& d) {
  using namespace home;
  const bool valid=d.humidityValid && d.humidity>=0 && d.humidity<=100;
  const auto arc=[](int i) {
    const double angle=(140+i*2.6)*.01745329252;
    return Point{954+int(160*std::cos(angle)),295+int(160*std::sin(angle))};
  };
  for(int i=1;i<=100;++i)
    {
      const auto p=arc(i);
      c.line(p,{954+(p.x-954)*9/10,295+(p.y-295)*9/10},
             valid && i<=std::round(d.humidity)?normal:rgb(0x44635f),5);
    }
  c.text(954,264,28,"相対湿度",muted,false,true);
  c.text(954,356,82,valid?number(d.humidity)+"%":"--",ink,false,true);
}

inline bool renderHome(Canvas& c,SceneId s,const Data& d,bool notificationVisible=false) {
  using namespace home;
  if(s==SceneId::Night) {render(c,s,d);return true;}
  if(int(s)>int(SceneId::Night))return false;
  const bool night=d.daylightKnown?!d.daylight:d.minuteOfDay<360||d.minuteOfDay>=1200;
  const bool dark=d.theme==Theme::Dark||(d.theme==Theme::Auto&&night);
  const Tone tone=sceneTone(s);
  background(c,tone,dark);
  switch(s) {
    case SceneId::Clock:
      classicHeader(c,d.date.empty()?"時計":d.date,locationTitle(d.location,d.weatherLocation),
                    d.weatherLocation,d.weatherStale);
      if(!d.weatherLocation.expired&&(currentWeather(d)||d.weatherCode>=0)) {
        skyIcon(c,{1000,294},176,d.weatherCode,night,rgb(0x17283a));
        std::string condition=d.weatherCode>=0?d.condition:std::string{};
        if(currentWeather(d))condition+=(condition.empty()?"":"　")+number(d.temperature)+"°";
        label(c,68,471,680,condition+(d.weatherStale?"　旧データ":""),38,d.weatherStale?caution:ink);
      }
      hourStrip(c,d);
      if(d.weatherFetchedAt>0||std::any_of(d.weatherHours.begin(),d.weatherHours.end(),classic::validHour))
        footer(c,weatherFooter(d),notificationVisible);
      c.clockBackdrop();
      drawHomeTime(c,d);
      break;
    case SceneId::Weather:weatherHome(c,d,notificationVisible);break;
    case SceneId::Forecast:forecastHome(c,d,notificationVisible);break;
    case SceneId::Markets: {
      header(c,d.marketName,d.marketObserved+"　"+d.marketStatus);
      metric(c,d.marketValid?number(d.marketValue,2):"--",{},64,360,605,182);
      const auto move=!d.marketChangeValid?muted:d.marketChangePct>=0?normal:issue;
      label(c,68,456,605,d.marketChangeValid?
            (d.marketAbsoluteChangeValid?number(d.change,2,true)+"　":"")+number(d.marketChangePct,2,true)+"%":"前日比未取得",44,move);
      const auto n=std::min(d.series.size(),d.seriesCount);
      graph(c,d.series,n,716,185,485,218,move);
      divider(c);
      const auto end=d.series.begin()+n;
      const bool complete=n>=2 && std::all_of(d.series.begin(),end,[](float v){return std::isfinite(v);});
      const auto range=std::minmax_element(d.series.begin(),end);
      column(c,0,3,"前日終値",d.marketValid&&d.marketAbsoluteChangeValid?number(d.marketValue-d.change,2):"--");
      column(c,1,3,"期間高値",complete?number(*range.second,2):"--");
      column(c,2,3,"期間安値",complete?number(*range.first,2):"--");
      footer(c,n?"直近 "+std::to_string(n)+" 営業日":"系列データなし",notificationVisible);
      break;
    }
    case SceneId::Indoor: {
      const bool temperature=d.indoorValid&&std::isfinite(d.indoorTemperature);
      const bool compare=temperature&&!d.indoorStale&&std::isfinite(d.indoorOutdoorDelta);
      const std::string subtitle=d.indoorObserved.empty()?"室温":
        "室温　・　"+d.indoorObserved;
      label(c,edge,87,750,"室内環境",36,ink);
      label(c,edge,131,750,subtitle,25,d.indoorStale?caution:muted);
      primary(c,temperature?number(d.indoorTemperature,1):"--",temperature?"°C":"",376,216,720);
      std::string context=temperature?comparisonMessage(d.indoorComparison):"室温未取得";
      if(compare) {
        const auto difference=std::round(d.indoorOutdoorDelta*10)/10;
        context="外気 "+number(d.temperature)+"°　"+
          (difference==0?"同じ温度":"室内が "+number(std::abs(difference),1)+"° "+(difference>0?"高い":"低い"));
      }
      label(c,68,462,650,context,38,temperature?ink:muted);
      humidityDial(c,d);
      classic::indoorChart(c,d);
      footer(c,compare?"Vistink　・　外気は Open-Meteo モデル値　・　外気は整数のため推定差":"Vistink",notificationVisible);
      break;
    }
    case SceneId::News:
      header(c,d.publisher.empty()?"Sifto":d.publisher,"ニュース");
      paragraph(c,64,250,57,1152,3,d.headline.empty()?"記事未取得":d.headline,ink);
      divider(c);
      paragraph(c,64,592,31,1152,3,d.summary,muted);
      footer(c,"Sifto",notificationVisible);
      break;
    case SceneId::Journey: {
      header(c,"今日の移動",d.journey);
      metric(c,d.journeyDistanceValid?number(d.journeyDistanceKm,1):"--","km");
      const bool map=d.journeyMap && c.mapPng(762,112,364,364,d.journeyMap.get(),d.journeyMapSize);
      if(!map)label(c,802,316,380,"地図未取得",36);
      const auto point=[](Point p){return Point{762+p.x*364/1000,112+p.y*364/1000};};
      const auto valid=[](Point p){return p.x>=0&&p.y>=0&&p.x<=1000&&p.y<=1000;};
      if(map && d.journeyRouteStatus!="insufficient") {
        for(size_t i=1;i<d.journeyPath.size();++i) {
          const auto a=d.journeyPath[i-1],b=d.journeyPath[i];
          if(valid(a)&&valid(b))c.line(point(a),point(b),rgb(0x2366be),4);
        }
        for(const auto p:d.journeyPath)if(valid(p))c.circle(point(p),6,rgb(0x4ca9ff));
      }
      divider(c);
      column(c,0,2,"更新時刻",d.journeyObserved.empty()?"未確認":d.journeyObserved);
      column(c,1,2,"移動軌跡",d.journeyRouteStatus=="insufficient"?"表示できる移動区間なし":
             d.journeyPath.empty()?"未取得":map?"表示中":"地図未取得");
      footer(c,d.journey.empty()
        ?"国土地理院の地理院タイルを加工して作成　https://maps.gsi.go.jp/development/siyou.html"
        :"出典：「位置参照情報ダウンロードサービス」（国土交通省）を加工して作成\n国土地理院の地理院タイルを加工して作成　https://maps.gsi.go.jp/development/siyou.html",
        notificationVisible);
      break;
    }
    case SceneId::Traffic: {
      const auto area=trafficAreaLabel(d);
      classicHeader(c,area.empty()?"交通情報":"交通情報　"+area,d.trafficObserved,d.trafficLocation);
      const bool expired=d.trafficOverviewValid&&d.trafficLocation.expired;
      const auto* road=expired||d.trafficRoads.empty()?nullptr:&d.trafficRoads.front();
      const bool restrictions=!expired&&d.trafficRestrictionCountValid&&d.trafficRestrictions;
      const bool visual=(road&&road->delayValid)||restrictions;
      const int width=visual?680:contentWidth;
      if(road)label(c,64,227,width,road->name,56,ink);
      const auto text=expired?std::string("位置の再取得待ち"):trafficLocationText(d,d.traffic.empty()?d.trafficWait:d.traffic);
      const int first=road?294:218;
      // Preserve the provider's section breaks. Use every available line before truncating.
      for(int size:{40,36,32,28,24}){
        const int step=size+10,limit=1+(473-first)/step;
        const auto lines=uitext::wrapPixels(text,width,size,limit+1);
        if(int(lines.size())>limit&&size>24)continue;
        int y=first;
        for(const auto& line:uitext::wrapPixels(text,width,size,limit)){
          c.text(64,y,size,line,ink);
          y+=step;
        }
        break;
      }
      if(road && road->delayValid) {
        metric(c,std::to_string(road->delayMinutes),"分",791,346,420,146);
        label(c,795,435,390,"遅延",32);
      } else if(restrictions) {
        c.circle({970,290},135,issue);
        c.rect(875,270,190,40,rgb(0x182941));
      }
      divider(c);
      const char* names[]={"渋滞","事故","規制","通行止め"};
      const unsigned counts[]={d.trafficCongestion,d.trafficAccident,d.trafficRestrictions,d.trafficClosures};
      for(int i=0;i<4;++i) {
        const bool valid=!expired&&(i==2?d.trafficRestrictionCountValid:d.trafficOverviewValid);
        column(c,i,4,names[i],valid?std::to_string(counts[i])+"件":"--",{},valid&&counts[i]?caution:ink);
      }
      footer(c,d.trafficAttribution,notificationVisible);
      break;
    }
    case SceneId::Astronomy: {
      header(c,"月と太陽",d.location);
      char* end=nullptr;
      const double age=std::strtod(d.moonAge.c_str(),&end);
      const bool valid=d.astroValid&&end!=d.moonAge.c_str()&&!*end&&age>=0&&age<29.531;
      metric(c,valid?d.moonAge:"--","日");
      label(c,68,458,480,"月齢",42,ink);
      if(valid) {
        constexpr int r=171;
        c.circle({955,295},r,rgb(0x38475f));
        const double phase=age/29.53059;
        const double terminator=std::cos(phase*6.283185307179586);
        for(int y=1-r;y<r;++y) {
          const int half=int(std::sqrt(r*r-y*y)), limb=int(std::round(terminator*half));
          if(half>limb)c.line({955+(phase<=.5?limb:-half),295+y},
                              {955+(phase<=.5?half:-limb),295+y},rgb(0xe4d9b2),1);
        }
      }
      divider(c);
      column(c,0,2,"日の出",d.astroValid?d.sunrise:"--");
      column(c,1,2,"日の入り",d.astroValid?d.sunset:"--");
      break;
    }
    case SceneId::Cost: {
      const auto amount=[&](double value) {
        if(!d.costValid)return std::string("--");
        if(value>0 && value<.0001)return std::string("<0.0001");
        return number(value,value>0 && value<.01?4:2);
      };
      header(c,"Sifto 利用コスト",d.costObserved);
      metric(c,amount(d.todayUsd),"USD",64,360,645,177);
      label(c,68,450,620,"今日の推定額",40,ink);
      label(c,779,233,410,"今月の累計",32);
      metric(c,amount(d.monthUsd),"USD",779,345,437,94);
      divider(c);
      column(c,0,2,d.costDate,d.costValid?std::to_string(d.todayCalls)+" 回":"未取得");
      column(c,1,2,d.costMonth,d.costValid?std::to_string(d.monthCalls)+" 回":"未取得");
      footer(c,"API 呼び出し回数と推定費用",notificationVisible);
      break;
    }
    default:return false;
  }
  return true;
}
} // namespace pixovue
