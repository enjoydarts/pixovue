#pragma once
#include "ObservatoryClockWeather.hpp"
#include "ObservatoryIndoor.hpp"
#include "ObservatoryMoon.hpp"
#include "NewsRender.hpp"

namespace pixovue::observatory {
inline void forecast(Canvas& c,const Data& d,bool portrait,bool banner) {
  const auto p=palette(d);
  const int days=d.weatherForecastDays==7?7:5;
  const int width=portrait?704:1184;
  classic::Scale scale;
  int known=0;
  for(int i=0;i<days;++i){
    const auto& day=d.forecast[i];
    if(!day.valid||d.weatherLocation.expired)continue;
    scale.add(day.low);
    scale.add(day.high);
    known+=std::isfinite(day.low)&&std::isfinite(day.high)&&classic::validRain(day.precipitationPct);
  }
  scale.pad(4);
  const auto duration=std::to_string(days)+"日間予報";
  header(c,p,portrait,"週間予報",subtitle(d,false)+"　"+duration+
      (known==days?"":known?"　予報は一部未取得":"　予報を確認中"),d.weatherStale||d.weatherLocation.warning);
  const int step=(portrait?1008:560)/days;
  const int a=portrait?302:405,b=portrait?595:1040;
  label(c,a-44,154,b-a+88,"最低 〜 最高  (°C)",19,p.faint,true);
  label(c,width-112,154,160,"降水確率",19,p.faint,false,true);
  for(int i=0;i<days;++i) {
    const auto& day=d.forecast[i];
    const int top=164+step*i,y=top+step/2+(portrait?-10:5);
    if(i)c.rect(48,top,width,1,p.rule);
    label(c,48,y+6,portrait?115:155,i?classic::forecastDate(d.nowEpoch,i):"今日",27,p.ink);
    if(!day.valid||d.weatherLocation.expired){
      label(c,a-45,y+6,b-a+90,i?"予報未取得":"今日の予報未取得",24,p.faint,true);
      continue;
    }
    if(day.weatherCode>=0)symbol(c,p,{portrait?201:244,y-4},portrait?30:24,day.weatherCode,false);
    if(portrait) {
      label(c,48,y+55,215,day.condition,20,p.muted);
      if(std::isfinite(day.windSpeed))label(c,302,y+55,450,"最大風速 "+number(day.windSpeed,1)+" m/s",19,p.faint);
    }else label(c,282,y+4,80,day.condition,19,p.muted);
    const bool low=std::isfinite(day.low),high=std::isfinite(day.high);
    const int lo=low?scale.project(day.low,a,b):a,hi=high?scale.project(day.high,a,b):b;
    c.rect(a,y+5,b-a,2,p.rule);
    if(low&&high&&lo<hi)c.line({lo,y+6},{hi,y+6},p.accent,5);
    if(low)c.circle({lo,y+6},5,p.secondary);
    if(high)c.circle({hi,y+6},5,p.accent);
    const int mid=(lo+hi)/2;
    label(c,std::min(lo-45,mid-94),y-9,90,low?temperatureText(day.low)+"°":"--",22,p.secondary,true);
    label(c,std::max(hi-45,mid+4),y-9,90,high?temperatureText(day.high)+"°":"--",22,p.ink,true);
    label(c,width-18,y+6,66,classic::validRain(day.precipitationPct)?number(day.precipitationPct)+"%":"--",26,p.secondary,false,true);
  }
  const auto& today=d.forecast.front();
  std::string detail;
  if(!d.weatherLocation.expired&&today.valid){
    if(std::isfinite(today.high)&&std::isfinite(today.low)&&today.high>=today.low)
      detail="今日の日較差 "+temperatureText(today.high-today.low)+"°C";
    if(!portrait&&std::isfinite(today.windSpeed))detail+="　最大風速 "+number(today.windSpeed,1)+" m/s";
  }
  footer(c,p,portrait,banner,weatherFooter(d,detail));
}

inline std::string priceText(double price) {
  auto value=number(price,2);
  const auto dot=value.find('.');
  if(dot==std::string::npos)return value;
  for(int i=int(dot)-3;i>(value.front()=='-'?1:0);i-=3)value.insert(size_t(i),",");
  return value;
}

inline void markets(Canvas& c,const Data& d,bool portrait,bool banner) {
  const auto p=palette(d);
  const int width=portrait?704:1184;
  const bool valid=d.marketValid&&std::isfinite(d.marketValue);
  const bool pct=valid&&d.marketChangeValid&&std::isfinite(d.marketChangePct);
  const bool delta=valid&&d.marketAbsoluteChangeValid&&std::isfinite(d.change);
  const auto move=!pct?p.muted:d.marketChangePct>=0?p.secondary:p.alert;
  header(c,p,portrait,"マーケット",d.marketObserved+"　"+d.marketStatus,!valid);
  const auto slash=d.marketName.rfind(" / ");
  const auto unit=slash!=std::string::npos&&d.marketName.size()==slash+6?d.marketName.substr(slash+3):std::string{};
  if(!valid) {
    emptyState(c,p,portrait,"市場データ未取得","選択した銘柄の価格を取得できていません。");
    footer(c,p,portrait,banner,d.marketName);
    return;
  }
  const int room=portrait?704:552;
  label(c,48,195,room,d.marketName,29,p.muted);
  hero(c,p,48,portrait?346:349,room,priceText(d.marketValue),unit,portrait?172:139);
  const auto change=(delta?number(d.change,2,true)+"　":"")+(pct?number(d.marketChangePct,2,true)+"%":std::string{});
  label(c,48,400,room,change.empty()?"前日比未取得":"前日比　"+change,25,move);
  const int left=portrait?48:635, right=width+48, top=portrait?666:215, bottom=portrait?781:396;
  const size_t n=std::min(d.seriesCount,d.series.size());
  classic::Scale scale;
  size_t samples=0;
  for(size_t i=0;i<n;++i)if(std::isfinite(d.series[i])){scale.add(d.series[i]);++samples;}
  const float high=scale.high,low=scale.low;
  label(c,left,top-56,right-left,"価格推移"+(unit.empty()?std::string{}:"  ("+unit+")")+
      (n?"　直近 "+std::to_string(n)+" 営業日":""),25,p.muted);
  if(samples) {
    scale.pad(std::max(.04f,std::abs(scale.high)*.0001f));
    const int x=left+std::clamp(measure(number(high,2),20)+26,98,188);
    for(int i=0;i<=3;++i){
      const int y=top+(bottom-top)*i/3;
      c.rect(x,y,right-x,1,p.rule);
      label(c,left,y+6,x-left-16,number(scale.high-(scale.high-scale.low)*i/3,2),20,p.faint,false,true);
    }
    Point last{};
    for(size_t i=0;i<n;++i) {
      if(!std::isfinite(d.series[i])){last={};continue;}
      const Point point{x+(n==1?(right-x)/2:int((right-x)*i/(n-1))),scale.project(d.series[i],bottom,top)};
      if(last.x)c.line(last,point,p.secondary,3);
      c.circle(point,4,i+1==n?p.accent:p.secondary);
      last=point;
    }
    label(c,x,bottom+40,right-x,n>1?std::to_string(n-1)+" 営業日前":"履歴を蓄積中",19,p.faint);
    if(n>1)label(c,x,bottom+40,right-x,"最終営業日",19,p.faint,false,true);
  }else label(c,left,(top+bottom)/2,right-left,"系列データなし",28,p.faint,true);
  const bool complete=samples==n&&n>1;
  const int step=room/2;
  metric(c,p,48,473,step-14,"期間高値",complete?priceText(high):"--",p.ink);
  metric(c,p,48+step,473,step-14,"期間安値",complete?priceText(low):"--",p.ink);
  if(delta)label(c,48,portrait?563:598,room,"前日終値　"+priceText(d.marketValue-d.change),22,p.muted);
  for(size_t i=0;i<d.relatedQuotes.size();++i) {
    const auto& row=d.relatedQuotes[i];
    if(row.name.empty()||!std::isfinite(row.price))continue;
    const int y=(portrait?850:463)+int(i)*(portrait?137:105);
    const int w=right-left;
    c.rect(left,y,w,1,p.rule);
    label(c,left,y+41,w/2-15,row.name,29,p.ink);
    label(c,left+w/2,y+41,w/2,priceText(row.price),31,p.ink,false,true);
    label(c,left,y+79,w-190,row.asOf,21,p.muted);
    if(row.changeValid)label(c,right-190,y+79,190,number(row.changePct,2,true)+"%",23,
      row.changePct>=0?p.secondary:p.alert,false,true);
  }
  footer(c,p,portrait,banner,samples<n?"一部の営業日は価格未取得":"マーケット　・　価格は各銘柄の取得時点");
}

inline void astronomy(Canvas& c,const Data& d,bool portrait,bool banner) {
  const auto p=palette(d);
  header(c,p,portrait,"月と太陽",d.location+"　"+d.date);
  char* end=nullptr;
  const double age=std::strtod(d.moonAge.c_str(),&end);
  const bool valid=d.astroValid&&end!=d.moonAge.c_str()&&!*end&&age>=0&&age<29.531;
  const int moonLeft=portrait?185:98,moonTop=portrait?174:172,diameter=portrait?430:450;
  if(valid)moon::draw(c,moonLeft,moonTop,diameter,age,p.bg);
  else label(c,moonLeft,moonTop+diameter/2,diameter,"月齢未取得",32,p.faint,true);

  const int left=portrait?48:650,width=portrait?704:580;
  label(c,left,portrait?685:202,width,"月齢",28,p.muted);
  label(c,left,portrait?849:364,width,valid?d.moonAge:"--",164,p.ink);
  const int metricsTop=portrait?925:454;
  const auto metric=[&](int column,int row,std::string_view title,std::string_view value){
    const int x=left+column*width/2,y=metricsTop+row*106;
    label(c,x,y+23,width/2-20,title,22,p.muted);
    label(c,x,y+69,width/2-20,value,42,value=="--"?p.muted:p.ink);
  };
  metric(0,0,"日の出",d.astroValid&&!d.sunrise.empty()?d.sunrise:"--");
  metric(1,0,"日の入り",d.astroValid&&!d.sunset.empty()?d.sunset:"--");
  metric(0,1,"月の出",d.astroValid&&!d.moonrise.empty()?d.moonrise:"--");
  metric(1,1,"月の入",d.astroValid&&!d.moonset.empty()?d.moonset:"--");
  if(valid)footer(c,p,portrait,banner,"NASA / LROC 月面テクスチャ　月齢から位相を計算");
}

inline void traffic(Canvas& c,const Data& d,bool portrait,bool banner,bool detail) {
  const auto p=palette(d);
  const int width=portrait?704:1184;
  const bool expired=d.trafficLocation.expired;
  const auto context=trafficAreaLabel(d)+"　"+d.trafficObserved+"　"+d.trafficLocation.status;
  if(detail){
    c.fill(p.bg);
    label(c,188,68,width-318,"道路交通　道路別",32,p.ink);
    label(c,48,111,width,context,22,d.trafficLocation.warning?p.warn:p.muted);
    c.rect(48,128,width,1,p.rule);
  }else header(c,p,portrait,"道路交通",context,d.trafficLocation.warning);
  const char* names[]={"渋滞","事故","規制","通行止め"};
  const unsigned counts[]={d.trafficCongestion,d.trafficAccident,d.trafficRestrictions,d.trafficClosures};
  const bool complete=!expired&&d.trafficOverviewValid&&d.trafficRestrictionCountValid;
  const bool longNames=!expired&&std::any_of(d.trafficRoads.begin(),d.trafficRoads.end(),
    [](const auto& road){return measure(road.name,32)>704;});
  const bool list=detail||longNames;
  if(!list) {
    const unsigned total=counts[0]+counts[1]+counts[2]+counts[3];
    label(c,48,193,535,"交通規制・混雑　（延べ）",27,p.muted);
    hero(c,p,48,352,535,complete?std::to_string(total):"--","件",170);
    for(int i=0;i<4;++i) {
      const bool known=!expired&&(i==2?d.trafficRestrictionCountValid:d.trafficOverviewValid);
      metric(c,p,48+(i%2)*(portrait?352:270),(portrait?432:464)+i/2*105,250,
        names[i],known?std::to_string(counts[i])+"件":"--",known&&counts[i]?p.warn:p.ink);
    }
  }
  const size_t n=expired?0:std::min<size_t>(detail?5:2,d.trafficRoads.size());
  const int left=portrait||list?48:620;
  const int rowsWidth=width+48-left;
  const int top=list?(portrait?236:202):portrait?650:171;
  const int step=detail?(portrait?117:n>3?74:95):portrait?128:121;
  if(list)label(c,48,top-22,rowsWidth,"個別の交通事象"+(n&&d.trafficRoadTotal?"　"+std::to_string(n)+"/"+
      std::to_string(d.trafficRoadTotal)+"路線":std::string{}),28,p.muted);
  for(size_t i=0;i<n;++i) {
    const auto& r=d.trafficRoads[i];
    const int y=top+int(i)*step;
    c.rect(left,y,rowsWidth,1,p.rule);
    const int size=detail?23:32,leading=size+5;
    const auto lines=uitext::wrapPixels(r.name,rowsWidth,size,detail&&!portrait?1:2);
    for(size_t j=0;j<lines.size();++j)
      label(c,left,y+leading*(int(j)+1)+6,rowsWidth,detail&&!portrait?std::string(r.name):lines[j],size,p.ink);
    std::string events,impact;
    const unsigned reports[]={r.congestion,r.accident,r.restrictions,r.closures};
    for(int j=0;j<4;++j)if(reports[j])events+=std::string(names[j])+" "+std::to_string(reports[j])+"件　";
    if(r.delayValid)impact="遅延 "+std::to_string(r.delayMinutes)+"分";
    if(r.affectedValid)impact+="　影響 "+number(r.affectedKm,1)+" km";
    if(events.empty()&&impact.empty())events="報告中の事象なし";
    const int impactWidth=std::min(300,measure(impact,21));
    label(c,left,y+step-17,rowsWidth-impactWidth-12,events,21,r.accident||r.closures?p.warn:p.muted);
    label(c,left+rowsWidth-impactWidth,y+step-17,impactWidth,impact,21,p.secondary,false,true);
  }
  const int x=left,noteWidth=rowsWidth;
  int y=top+int(n)*step+5;
  if(detail&&d.trafficRoadsTruncated&&n) {
    label(c,48,y+17,rowsWidth,"影響の大きい路線を表示しています",17,p.faint);y+=22;
  }
  c.rect(x,y,noteWidth,1,p.rule);
  y+=31;
  const bool clear=d.trafficOverviewValid&&d.trafficRestrictionCountValid&&!counts[0]&&!counts[1]&&!counts[2]&&!counts[3];
  auto text=expired?std::string("位置の再取得待ち"):trafficLocationText(d,d.traffic.empty()?d.trafficWait:d.traffic);
  if(text.empty()&&!n)text=clear?"対象エリアで報告中の交通事象はありません":"個別の道路情報を取得できません";
  if(!text.empty()){
    label(c,x,y,noteWidth,d.traffic.empty()||expired?"取得状況":"事象の詳細",24,p.accent);
    const int bottom=portrait?(detail?1152:1104):detail?723:list?639:692;
    for(int size:{30,26,24,21,19}){
      const int leading=size+11,maxLines=std::max(1,(bottom-y-5)/leading);
      auto lines=uitext::wrapPixels(text,noteWidth,size,maxLines+1);
      if(int(lines.size())>maxLines&&size>19)continue;
      if(int(lines.size())>maxLines)lines=uitext::wrapPixels(text,noteWidth,size,maxLines);
      for(size_t i=0;i<lines.size();++i)
        label(c,x,y+int(i+1)*leading+5,noteWidth,lines[i],size,p.ink);
      break;
    }
  }
  if(!detail){
    const auto box=home::trafficAction(portrait);
    c.rect(box.x,box.y,box.w,1,p.rule);
    label(c,box.x,box.y+box.h/2+10,box.w,"道路別",24,p.accent,true);
  }
  footer(c,p,portrait,banner,d.trafficAttribution);
}

inline bool classicScene(Canvas& c,SceneId scene,const Data& d,bool portrait,bool banner,bool detail=false) {
  switch(scene) {
    case SceneId::Clock:clock(c,d,portrait,banner);break;
    case SceneId::Weather:weather(c,d,portrait,banner);break;
    case SceneId::Indoor:indoor(c,d,portrait,banner);break;
    case SceneId::Forecast:forecast(c,d,portrait,banner);break;
    case SceneId::Markets:markets(c,d,portrait,banner);break;
    case SceneId::Astronomy:astronomy(c,d,portrait,banner);break;
    case SceneId::Traffic:traffic(c,d,portrait,banner,detail);break;
    case SceneId::News:{
      const auto p=palette(d);
      header(c,p,portrait,"ニュース","Sifto");
      news_layout::draw(c,d,portrait);
      footer(c,p,portrait,banner,d.newsExcerpt?"Sifto　・　配信元の抜粋":"Sifto");
      break;
    }
    case SceneId::Night:render(c,scene,d,portrait?800:1280,portrait?1280:800,banner);break;
    default:return false;
  }
  return true;
}
} // namespace pixovue::observatory
