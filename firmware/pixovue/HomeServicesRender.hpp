#pragma once

#include "HomePrimary.hpp"
#include "HomeServices.hpp"
#include "ObservatoryStyle.hpp"

#include <ctime>

namespace pixovue::v2 {
enum class Page : uint8_t {
  Home, JourneyMap, JourneyHistory, JourneyLogger, JourneyAltitude,
  CostHistory, CostProviders, CostEvaluation,
  MyInfraAttention, MyInfraNormal, MyInfraUnknown, MyInfraService
};
struct Ui {
  Page page=Page::Home;
  uint8_t offset=0;
  uint8_t selected=0;
  uint16_t costBudgetUsd=0;
  bool elevationEnabled=false;
  int64_t nowEpoch=0;
  bool syntheticJourneyMap=false;
};
enum class TapAction : uint8_t {
  None, Open, Close, PageBack, PageForward, SelectProfile, SelectDuration, ToggleAutomatic
};
struct Hit {
  TapAction action=TapAction::None;
  Page page=Page::Home;
  uint8_t index=0;
};
struct RotationView {
  SmartProfile profile=SmartProfile::Automatic;
  bool enabled=false, automatic=true;
  std::string until,reason;
  std::array<std::string,5> candidates{};
  size_t candidateCount=0;
};

using namespace home;
using home_services::CostV2;
using home_services::ElevationProfile;
using home_services::JourneyV2;
using home_services::MyInfraService;
using home_services::MyInfraState;
using home_services::MyInfraV2;
using home_services::Optional;
namespace layout = home::serviceLayout;

inline std::string localTime(int64_t epoch,bool date=false) {
  if(epoch<=0)return "時刻未確認";
  const time_t jst=epoch+9*3600;
  std::tm tm{};
  if(!gmtime_r(&jst,&tm))return "時刻未確認";
  char text[24]{};
  std::strftime(text,sizeof(text),date?"%m/%d %H:%M":"%H:%M",&tm);
  return text;
}
inline std::string localTime(const char* text,bool date=false) {
  int64_t at=0;
  return ambient::isoEpoch(text,at)?localTime(at,date):"時刻未確認";
}
inline int64_t dayIndex(const char* text) {
  if(!text||std::strlen(text)!=10)return -1;
  char stamp[21]{};
  std::snprintf(stamp,sizeof(stamp),"%.10sT00:00:00Z",text);
  int64_t at=0;
  return ambient::isoEpoch(stamp,at)?at/86400:-1;
}
inline std::string dayLabel(int64_t day,bool month=false) {
  const time_t midnight=day*86400;
  std::tm tm{};
  if(!gmtime_r(&midnight,&tm))return {};
  return month?std::to_string(tm.tm_mon+1)+"/"+std::to_string(tm.tm_mday):std::to_string(tm.tm_mday)+"日";
}
// The device supplies its trusted render time in Ui. Direct renderers and previews may use Data.
inline int64_t serviceNow(const Data& data,const Ui& ui) {
  return ui.nowEpoch>0?ui.nowEpoch:data.nowEpoch;
}
inline bool current(const ambient::Meta& meta,int64_t now) {
  return meta.available&&!meta.stale&&now>0&&meta.observedAt>0&&meta.observedAt<=now&&meta.expiresAt>now;
}
inline std::string usd(double value) {
  if(!std::isfinite(value)||value<0)return "--";
  if(value>0&&value<.0001)return "<0.0001";
  return number(value,value>0&&value<.01?4:2);
}
template <class T>
inline std::string quantity(const Optional<T>& value,std::string_view unit={},int decimals=0) {
  if(!value.valid)return "未確認";
  return number(value.value,decimals)+std::string(unit);
}
inline std::string duration(double seconds) {
  const auto minutes=static_cast<uint32_t>(seconds/60);
  if(minutes==0&&seconds>0)return "1分未満";
  if(minutes<60)return std::to_string(minutes)+"分";
  return std::to_string(minutes/60)+"時間"+std::to_string(minutes%60)+"分";
}
inline std::string duration(const Optional<double>& seconds) {
  return seconds.valid?duration(seconds.value):"未確認";
}
inline bool darkTheme(const Data& d) {
  return d.theme==Theme::Dark||(d.theme==Theme::Auto&&observatory::nightSky(d));
}
inline void viewHeader(Canvas& c,std::string_view title,std::string_view subtitle,bool detail,bool dark=true) {
  const auto p=observatory::palette(dark);
  c.fill(p.bg);
  const int left=detail?184:48;
  observatory::label(c,left,65,detail?670:900,title,34,p.ink);
  observatory::label(c,left,103,detail?800:1184,subtitle,22,p.muted);
  c.rect(48,123,1184,1,p.rule);
}
inline void attribution(Canvas& c,std::string_view text,bool notification) {
  footer(c,text,notification);
}
inline void button(Canvas& c,Rect r,std::string_view caption,bool use=false) {
  surface(c,r.x,r.y,r.w,r.h,use?rgb(0x244a5d):rgb(0x304b60),8);
  label(c,r.x+13,r.y+r.h/2+10,r.w-26,caption,25,ink);
}
inline void detailLine(Canvas& c,int row,std::string_view title,std::string_view value,
                       std::string_view context={},int valueSize=30,Color valueColor=ink) {
  const Rect r=layout::row(row,false);
  label(c,r.x,r.y+36,386,title,28);
  label(c,464,r.y+36,350,value,valueSize,valueColor);
  if(!context.empty())label(c,836,r.y+36,380,context,23);
  c.alphaRect(r.x,r.y+r.h,r.w,1,muted,42);
}
inline int largeValue(Canvas& c,std::string_view value,std::string_view unit,Color color=ink,
                      int maxSpan=650) {
  constexpr int standard=224;
  const int unitWidth=unit.empty()?0:advance(unit,46)+14;
  const int valueWidth=std::max(1,maxSpan-unitWidth);
  int size=advance(value,standard)>valueWidth?
    std::max(1,standard*valueWidth/advance(value,standard)):standard;
  while(size>1&&advance(value,size)>valueWidth)--size;
  const bool unitFits=primaryLayout(value,unit,size,maxSpan).unitX+advance(unit,46)<=edge+maxSpan;
  const int rightX=primary(c,value,unitFits?unit:std::string_view{},374,size,maxSpan,color);
  if(!unitFits&&!unit.empty())label(c,edge,414,220,unit,36,ink);
  return unitFits?rightX:right;
}

struct PlotPoint {
  int64_t time=0;
  double value=0;
  bool valid=false;
  bool join=true;
};
struct PlotBox {
  Rect area;
  int gridLines=4;
};
inline double gridStep(double span,int intervals) {
  const double required=span/intervals;
  const double power=std::pow(10.,std::floor(std::log10(required)));
  const double scale=required/power;
  return power*(scale<=1.000001?1:scale<=2.000001?2:scale<=2.500001?2.5:scale<=5.000001?5:10);
}
inline std::string plotNumber(double value,double step) {
  int decimals=0;
  for(double scaled=step;decimals<6&&std::abs(scaled-std::round(scaled))>1e-6;scaled*=10)++decimals;
  return number(std::abs(value)<step*.000001?0.:value,decimals);
}
template<class Tick>
inline void plot(Canvas& c,const PlotPoint* data,size_t count,PlotBox box,
                 int64_t start,int64_t end,Color color,Tick tick,bool fillArea=false) {
  const Rect r=box.area;
  double low=0,high=0;
  bool available=false;
  for(size_t i=0;i<count;++i)if(data[i].valid) {
    low=std::min(low,data[i].value);
    high=std::max(high,data[i].value);
    available=true;
  }
  if(!available||end<=start) {
    label(c,r.x,r.y+r.h/2,r.w,"系列データ未取得",32,muted);
    return;
  }
  const double step=gridStep(high>low?high-low:1,box.gridLines);
  const double bottom=std::floor(low/step)*step;
  const double top=high>low?std::ceil(high/step)*step:step*box.gridLines;
  const int n=int(std::lround((top-bottom)/step));
  for(int i=0;i<=n;++i) {
    const int y=r.y+r.h-i*r.h/n;
    c.alphaRect(r.x,y,r.w,1,muted,52);
    label(c,r.x-76,y+7,67,plotNumber(bottom+i*step,step),21);
  }
  for(int i=0;i<=3;++i) {
    const int x=r.x+i*(r.w-1)/3;
    const auto caption=tick(start+(end-start)*i/3);
    const int left=std::clamp(x-home::advance(caption,21)/2,r.x-24,r.x+r.w-60);
    label(c,left,r.y+r.h+37,99,caption,21);
  }
  Point previous{};
  bool prior=false;
  for(size_t i=0;i<count;++i) {
    const auto& p=data[i];
    if(!p.valid||p.time<start||p.time>end){prior=false;continue;}
    const Point currentPoint{r.x+int((p.time-start)*(r.w-1)/(end-start)),
      r.y+r.h-int(std::lround((p.value-bottom)/(top-bottom)*r.h))};
    if(prior&&p.join) {
      if(fillArea&&currentPoint.x>previous.x) {
        for(int x=previous.x;x<currentPoint.x;x+=2) {
          const int y=previous.y+(currentPoint.y-previous.y)*(x-previous.x)/(currentPoint.x-previous.x);
          c.alphaRect(x,y,std::min(2,currentPoint.x-x),r.y+r.h-y,color,32);
        }
      }
      c.line(previous,currentPoint,color,4);
    }
    c.circle(currentPoint,4,color);
    previous=currentPoint;
    prior=true;
  }
}

inline bool routePoint(Point p) { return p.x>=0&&p.x<=1000&&p.y>=0&&p.y<=1000; }
struct RouteDraw { bool map=false; unsigned points=0; };
inline RouteDraw route(Canvas& c,const Data& d,Rect r) {
  RouteDraw result{};
  result.map=d.journeyMap&&d.journeyMapSize&&c.mapPng(r.x,r.y,r.w,r.h,d.journeyMap.get(),d.journeyMapSize);
  const size_t n=std::min<size_t>(d.journeyPath.size(),128);
  if(d.journeyRouteStatus=="insufficient"||d.journeyRouteStatus=="unavailable")return result;
  const auto project=[r](Point p) {
    return Point{r.x+p.x*(r.w-1)/1000,r.y+p.y*(r.h-1)/1000};
  };
  for(size_t i=0;i<n;++i) {
    if(i%16==0)c.renderCheckpoint();
    if(!routePoint(d.journeyPath[i]))continue;
    ++result.points;
    const Point to=project(d.journeyPath[i]);
    if(i>0&&routePoint(d.journeyPath[i-1])) {
      const Point from=project(d.journeyPath[i-1]);
      if(result.map)c.line(from,to,rgb(0x183948),9);
      c.line(from,to,result.map?rgb(0x9ee7f4):normal,5);
    }
    const bool endpoint=i==0||i+1==n;
    if(endpoint&&result.map)c.circle(to,9,rgb(0x183948));
    if(endpoint)c.circle(to,6,ink);
    else if(i==1||!routePoint(d.journeyPath[i-1]))c.circle(to,4,normal);
  }
  return result;
}
inline constexpr std::string_view geoCredit="国土地理院の地理院タイルを加工して作成　https://maps.gsi.go.jp/development/siyou.html";
inline constexpr std::string_view geoLocality="出典：「位置参照情報ダウンロードサービス」（国土交通省）を加工して作成";
inline void journeyFooter(Canvas& c,const Data& d,bool map,bool notification,bool synthetic=false) {
  if(synthetic&&map){
    attribution(c,"GeoLogKit　・　Natural Earth の合成参考図",notification);
    return;
  }
  std::string credit="GeoLogKit　・　当日0時（JST）から集計";
  if(!d.journey.empty())credit="GeoLogKit　・　"+std::string(geoLocality);
  if(map)credit+="\n"+std::string(geoCredit);
  attribution(c,credit,notification);
}
inline std::string charging(const home_services::JourneyLogger* logger) {
  if(!logger||!logger->chargingStateValid)return "充電状態未確認";
  const std::string_view state=logger->chargingState;
  if(state=="charging")return "充電中";
  if(state=="not_charging"||state=="discharging")return "放電中";
  if(state=="full"||state=="charged")return "満充電";
  return "充電状態未確認";
}
inline void monitorMetric(Canvas& c,int x,int y,int w,std::string_view caption,
                          std::string_view reading,Color tone=ink) {
  label(c,x,y,w,caption,23,muted);
  label(c,x,y+42,w,reading,40,tone);
}
inline void monitorRow(Canvas& c,Rect r,std::string_view caption,std::string_view reading,
                       std::string_view sub={},Color tone=ink) {
  c.alphaRect(r.x,r.y,r.w,1,muted,52);
  label(c,r.x,r.y+33,r.w*3/5,caption,25,ink);
  observatory::label(c,r.x+r.w*3/5+8,r.y+33,r.w*2/5-8,reading,28,tone,false,true);
  if(!sub.empty())label(c,r.x,r.y+61,r.w,sub,19,muted);
}
inline Rect serviceNavBox(int index,int count,bool vertical) {
  const int width=vertical?704:1184;
  const int first=index*width/count;
  return {48+first,vertical?1129:649,(index+1)*width/count-first,52};
}
inline void serviceNav(Canvas& c,std::initializer_list<std::string_view> items,bool vertical=false) {
  const int count=static_cast<int>(items.size());
  int i=0;
  for(const auto item:items){
    const auto r=serviceNavBox(i++,count,vertical);
    c.alphaRect(r.x,r.y,r.w,1,muted,52);
    if(i>1)c.alphaRect(r.x,r.y+8,1,r.h-12,muted,45);
    observatory::label(c,r.x,r.y+34,r.w,item,23,caution,true);
  }
}
inline int serviceNavAt(int x,int y,int count,bool vertical=false) {
  for(int i=0;i<count;++i)if(serviceNavBox(i,count,vertical).contains(x,y))return i;
  return -1;
}
inline Hit journeyDetailAction(Page page,int x,int y,bool portrait=false) {
  constexpr Page pages[]={Page::JourneyMap,Page::JourneyHistory,Page::JourneyLogger,Page::JourneyAltitude};
  const int nav=serviceNavAt(x,y,3,portrait);
  if(nav<0||page<Page::JourneyMap||page>Page::JourneyAltitude)return {};
  if(nav==1)return {TapAction::Close};
  for(int i=0;i<4;++i)if(page==pages[i])return {TapAction::Open,pages[(i+(nav==0?3:1))%4]};
  return {};
}
inline void journeyBars(Canvas& c,const std::array<PlotPoint,7>& points,int64_t day,Rect r) {
  double maximum=0;
  bool hasData=false;
  for(const auto& point:points)if(point.valid){
    maximum=std::max(maximum,point.value);
    hasData=true;
  }
  if(!hasData){
    observatory::label(c,r.x,r.y+r.h/2,r.w,"日別履歴未取得",27,muted,true);
    return;
  }
  const int bottom=r.y+r.h-32,axisRight=r.x+62,left=axisRight+9;
  const int slot=(r.x+r.w-left)/7;
  for(int i=0;i<3;++i){
    const int y=r.y+(bottom-r.y)*i/2;
    c.alphaRect(left,y,r.x+r.w-left,1,muted,50);
    c.text(axisRight,y+6,18,number(maximum*(2-i)/2,1),muted,true);
  }
  for(size_t i=0;i<points.size();++i){
    const int x=left+int(i)*slot;
    if(points[i].valid){
      const int h=maximum>0?std::max(2,int((bottom-r.y)*points[i].value/maximum)):2;
      c.rect(x+slot/6,bottom-h,slot*2/3,h,i+1==points.size()?caution:normal);
    }
    observatory::label(c,x,bottom+25,slot,dayLabel(day-6+int(i),true),18,muted,true);
  }
}
inline void journey(Canvas& c,const Data& d,const JourneyV2* snapshot,Ui ui={},bool notification=false) {
  const auto now=serviceNow(d,ui);
  const bool fresh=snapshot&&current(snapshot->base.meta,now);
  const auto* extras=fresh&&snapshot->extrasValid?&snapshot->extras:nullptr;
  const auto* logger=extras&&extras->loggerValid?&extras->logger:nullptr;
  int64_t fix=0;
  if(logger&&logger->lastLocationValid)ambient::isoEpoch(logger->lastLocationAt,fix);
  const auto position=locationFreshness(now,fix);
  const std::string fixText=position.known?"最終測位 "+localTime(fix):
    position.expired?"測位更新待ち":"最終測位未確認";
  const std::string observed=d.journeyObserved.empty()?"取得時刻未確認":d.journeyObserved;
  const std::string extrasStatus=snapshot&&snapshot->locationConsent==home_services::Consent::NotGranted?
      "追加データの同意なし":snapshot&&!fresh?now>0?"追加データの期限切れ":"時計未同期":"追加データ未取得";

  if(ui.page==Page::JourneyMap) {
    viewHeader(c,"移動の詳細　軌跡","GeoLogKit　・　"+fixText,true,darkTheme(d));
    constexpr Rect fullMap{48,155,780,488};
    const auto map=route(c,d,fullMap);
    if(!map.map&&!map.points)
      label(c,fullMap.x+24,360,480,"地図・軌跡未取得",40);
    monitorMetric(c,866,257,348,"有効点数",extras?quantity(extras->validPoints," 点"):"未確認");
    monitorMetric(c,866,371,348,"区間",extras?quantity(extras->acceptedSegments," 区間"):"未確認");
    label(c,866,459,348,fixText,23,muted);
    label(c,866,493,348,"集計 "+observed,20,muted);
    label(c,866,536,348,map.map?"欠測区間はつなぎません":map.points?"模式図・地図未取得":"有効区間未取得",21,muted);
    if(extras&&extras->maxSpeedMps.valid)
      label(c,866,579,348,"最高速度 "+number(extras->maxSpeedMps.value*3.6,1)+" km/h",22,muted);
    button(c,{942,588,274,49},"標高の詳細");
    serviceNav(c,{"前へ","戻る","次へ"});
    journeyFooter(c,d,map.map,notification,ui.syntheticJourneyMap);
    return;
  }
  if(ui.page==Page::JourneyHistory) {
    viewHeader(c,"移動の詳細　7日間","GeoLogKit　・　完了6日と当日暫定（JST）",true,darkTheme(d));
    const auto day=now>0?(now+9*3600)/86400:-1;
    std::array<PlotPoint,7> points{};
    if(extras&&day>0)for(size_t i=0;i<extras->dayCount;++i) {
      const auto& row=extras->days[i];
      const auto date=dayIndex(row.date);
      if(date<day-6||date>day)continue;
      const bool valid=row.distanceKm.valid&&(row.status==home_services::Freshness::Fresh||
        (date==day&&row.status==home_services::Freshness::Partial));
      points[size_t(date-day+6)]={date,row.distanceKm.value,valid,date!=day};
    }
    label(c,edge,171,900,"日別の有効移動距離（km）",28,ink);
    journeyBars(c,points,day,{48,215,1172,299});
    divider(c,520);
    const std::string_view details=extras?"空白は未取得":std::string_view(extrasStatus);
    column(c,0,3,"本日・暫定",points[6].valid?number(points[6].value,1)+" km":"未確認",details);
    column(c,1,3,"前日",points[5].valid?number(points[5].value,1)+" km":"未確認","完了日");
    column(c,2,3,"今回の集計",extras?quantity(extras->validPoints," 点"):"未確認","有効点数");
    serviceNav(c,{"前へ","戻る","次へ"});
    journeyFooter(c,Data{},false,notification);
    return;
  }
  if(ui.page==Page::JourneyLogger) {
    viewHeader(c,"移動の詳細　ロガー","GeoLogKit　・　"+(logger?charging(logger):extrasStatus),true,darkTheme(d));
    const auto p=observatory::palette(darkTheme(d));
    observatory::hero(c,p,48,342,560,logger&&logger->batteryPct.valid?number(logger->batteryPct.value,1):"--","%",157);
    label(c,48,386,550,"ロガー電池残量",29,muted);
    label(c,48,451,550,fixText,24,muted);
    label(c,48,491,550,"集計 "+observed,20,muted);
    label(c,48,552,550,"推定残り時間　・　残量履歴が必要",19,muted);
    const bool source=logger&&logger->locationSourceValid;
    const std::string locationType=source&&std::string_view(logger->locationSource)=="gnss"?"GNSS":
      source?logger->locationSource:"未確認";
    monitorRow(c,{629,164,603,88},"測位精度",logger?quantity(logger->accuracyM," m",1):"未確認");
    monitorRow(c,{629,260,603,88},"RSRP",logger?quantity(logger->rsrpDbm," dBm",1):"未確認");
    monitorRow(c,{629,356,603,88},"RSRQ",logger?quantity(logger->rsrqDb," dB",1):"未確認");
    monitorRow(c,{629,452,603,88},"SNR",logger?quantity(logger->snrDb," dB",1):"未確認");
    monitorRow(c,{629,548,603,88},"測位元",locationType);
    serviceNav(c,{"前へ","戻る","次へ"});
    attribution(c,"GeoLogKit　・　ロガーの状態",notification);
    return;
  }
  const auto positionLabel=position.lastKnown?"最終確認地点　"+localTime(fix):
    position.known?fixText:observed;
  viewHeader(c,"今日の移動","GeoLogKit　・　"+positionLabel,false,darkTheme(d));
  const std::string_view distanceStatus=extras&&extras->distanceStatusValid?extras->distanceStatus:"";
  const bool valid=d.journeyDistanceValid&&std::isfinite(d.journeyDistanceKm)&&
    distanceStatus!="no_fix"&&distanceStatus!="unknown";
  const auto p=observatory::palette(darkTheme(d));
  observatory::hero(c,p,48,350,575,valid?number(d.journeyDistanceKm,1):"--","km",154);
  label(c,48,184,548,valid?"本日の移動距離":
    distanceStatus=="no_fix"?"有効な測位なし":"本日の移動距離は未確認",28,muted);
  const Rect mapArea{652,164,580,458};
  const auto map=route(c,d,mapArea);
  if(!map.map&&!map.points)label(c,mapArea.x+20,mapArea.y+mapArea.h/2,540,
    d.journeyRouteStatus=="insufficient"?"有効な移動区間なし":"軌跡未取得",29,muted);
  if(map.map)c.alphaRect(mapArea.x,mapArea.y+mapArea.h-33,mapArea.w,33,rgb(0x081414),232);
  label(c,mapArea.x+10,mapArea.y+mapArea.h-12,mapArea.w-20,
    map.map?"地図上の軌跡　・　空白は未測位":map.points?"地図未取得　・　模式図（地理座標ではない）":"軌跡未取得",18,ink);
  const auto fact=[&](int x,int y,std::string_view name,std::string_view reading,Color color=ink){
    label(c,x,y,258,name,23,muted);
    label(c,x,y+39,258,reading,34,color);
  };
  fact(48,455,"移動時間",extras?duration(extras->movingSeconds):"未確認");
  fact(330,455,"停止時間",extras&&extras->stoppedSeconds.valid?duration(extras->stoppedSeconds):"停止時間未確認");
  fact(48,544,"平均速度",extras&&extras->averageSpeedMps.valid?
    number(extras->averageSpeedMps.value*3.6,1)+" km/h":"未確認");
  fact(330,544,"最高速度",extras&&extras->maxSpeedMps.valid?
    number(extras->maxSpeedMps.value*3.6,1)+" km/h":"未確認");
  if(logger&&logger->batteryPct.valid){
    label(c,64,631,170,"ロガーの電池",19,muted);
    label(c,243,631,85,quantity(logger->batteryPct,"%",0),19,muted);
  }
  if(logger&&logger->chargingStateValid)label(c,348,631,230,charging(logger),19,muted);
  serviceNav(c,{"地図","履歴","ロガー","標高"});
  journeyFooter(c,d,map.map,notification,ui.syntheticJourneyMap);
}

inline TapAction rotationTap(int x,int y) {
  if(closeRegion.contains(x,y))return TapAction::Close;
  if(layout::column(0).contains(x,y))return TapAction::SelectProfile;
  if(layout::column(1).contains(x,y))return TapAction::SelectDuration;
  if(layout::column(2).contains(x,y))return TapAction::ToggleAutomatic;
  return TapAction::None;
}
inline void rotation(Canvas& c,const RotationView& v,bool notification=false,bool dark=true) {
  viewHeader(c,"スマートローテーション",v.enabled?"プロファイル設定　・　有効":"プロファイル設定　・　無効",true,dark);
  const std::string_view profile=v.enabled?profileLabel(v.profile):"従来モード";
  const int rightX=primary(c,profile,{},374,160,709);
  label(c,edge,455,std::max(550,rightX-edge-20),
    v.enabled&&!v.until.empty()?"次の切替　"+v.until:v.reason.empty()?
      (v.enabled?"次の切替時刻未確認":"従来の順序で表示"):v.reason,36,ink);
  if(rightX<right) {
    label(c,rightX,174,right-rightX,"表示を増やす画面",27);
    const auto count=std::min(v.candidateCount,v.candidates.size());
    if(!count||!v.enabled)label(c,rightX,297,right-rightX,"優先候補なし",32);
    else for(size_t i=0;i<count;++i) {
      const int y=223+int(i)*56;
      c.circle({rightX+5,y-10},5,normal);
      label(c,rightX+28,y,right-rightX-121,v.candidates[i],28,ink);
      label(c,right-67,y,67,"優先",24,normal);
      if(i+1<count)c.alphaRect(rightX,y+16,right-rightX,1,muted,47);
    }
  }
  divider(c);
  column(c,0,3,"選択中",profile,v.enabled?"タップで変更":"タップで有効化");
  column(c,1,3,"適用期間",v.enabled&&!v.until.empty()?v.until+" まで":"未設定",
    v.enabled&&v.automatic?"終了後は自動":"終了後は従来の順序");
  column(c,2,3,"自動選択",v.automatic?"有効":"無効","時刻と移動状況",v.automatic?normal:ink);
  attribution(c,"設定のプレビュー　・　災害通知と夜間設定は維持",notification);
}

inline MyInfraState infraState(const MyInfraService& row,int64_t now,bool snapshotFresh) {
  int64_t checked=0,expires=0;
  if(!snapshotFresh||!row.checkedAtValid||!row.expiresAtValid||
     !ambient::isoEpoch(row.checkedAt,checked)||!ambient::isoEpoch(row.expiresAt,expires)||
     checked>now||expires<=now)return MyInfraState::Unknown;
  return row.state;
}
inline std::string_view infraReason(const MyInfraService& row) {
  if(!row.reasonCodeValid)return "理由未報告";
  const std::string_view reason=row.reasonCode;
  if(reason=="processing_delayed")return "処理の遅れ";
  if(reason=="upstream_outage")return "上流の障害報告";
  if(reason=="upstream_degraded")return "上流の機能低下";
  if(reason=="scheduled_pause")return "予定された休止";
  if(reason=="awaiting_confirmation")return "遅れを再確認中";
  if(reason=="not_connected"||reason=="not_configured")return "未接続";
  if(reason=="expired")return "最終報告が期限切れ";
  if(reason=="invalid_timestamp")return "報告時刻が不明";
  if(reason=="no_lag")return "処理時刻が未報告";
  if(reason=="no_report")return "報告未取得";
  if(reason=="timeout")return "応答なし";
  if(reason=="unauthorized")return "権限を確認";
  return "理由未確認";
}
inline std::string_view infraLabel(MyInfraState state,const MyInfraService& row) {
  switch(state) {
    case MyInfraState::Ok:return "正常";
    case MyInfraState::Degraded:
      return std::string_view(row.reasonCode)=="processing_delayed"?"処理遅延":"機能低下";
    case MyInfraState::Outage:return "障害";
    case MyInfraState::Excluded:return "対象外";
    default:return "未確認";
  }
}
inline Color infraColor(MyInfraState state) {
  if(home_services::attention(state))return caution;
  return state==MyInfraState::Ok?normal:muted;
}
struct InfraRows {
  std::array<uint8_t,32> indices{};
  std::array<MyInfraState,32> states{};
  uint8_t size=0,attention=0,normal=0,unknown=0,excluded=0;
  bool fresh=false;
};
inline InfraRows infraRows(const MyInfraV2* data,int64_t now,Page page) {
  InfraRows view{};
  if(!data)return view;
  view.fresh=current(data->meta,now);
  const size_t count=std::min<size_t>(data->serviceCount,std::size(data->services));
  for(size_t i=0;i<count;++i) {
    const auto s=infraState(data->services[i],now,view.fresh);
    view.states[i]=s;
    view.attention+=home_services::attention(s);
    view.normal+=s==MyInfraState::Ok;
    view.unknown+=s==MyInfraState::Unknown;
    view.excluded+=s==MyInfraState::Excluded;
  }
  for(const auto state:{MyInfraState::Outage,MyInfraState::Degraded,MyInfraState::Ok,
                        MyInfraState::Unknown,MyInfraState::Excluded}) {
    const bool included=page==Page::Home||(page==Page::MyInfraAttention&&home_services::attention(state))||
      (page==Page::MyInfraNormal&&state==MyInfraState::Ok)||
      (page==Page::MyInfraUnknown&&state==MyInfraState::Unknown);
    if(!included)continue;
    for(size_t i=0;i<count;++i)
      if(view.states[i]==state)view.indices[view.size++]=static_cast<uint8_t>(i);
  }
  return view;
}
inline bool infraList(Page page) {
  return page==Page::MyInfraAttention||page==Page::MyInfraNormal||page==Page::MyInfraUnknown;
}
inline int infraPageSize(Page page) { return page==Page::Home?layout::homeRows:layout::detailRows; }
inline int infraStart(Ui ui,const InfraRows& view) {
  const int size=infraPageSize(ui.page);
  const int last=view.size?((view.size-1)/size)*size:0;
  return std::min(int(ui.offset)/size*size,last);
}
inline std::string entryReason(const MyInfraService& row,MyInfraState state,int64_t now,bool fresh) {
  int64_t expiry=0;
  if(state==MyInfraState::Unknown&&row.expiresAtValid&&ambient::isoEpoch(row.expiresAt,expiry)&&expiry<=now)
    return "最終報告が期限切れ";
  if(!fresh)return now>0?"集計の期限切れ":"時計未同期";
  return std::string(infraReason(row));
}
inline Rect myInfraRow(int index,bool home) {
  return home?layout::row(index,true):Rect{635,172+index*57,597,54};
}
inline void drawInfraRows(Canvas& c,const MyInfraV2& data,Ui ui,const InfraRows& view,int64_t now) {
  const bool home=ui.page==Page::Home;
  const int size=infraPageSize(ui.page);
  const int start=infraStart(ui,view);
  if(start>0)button(c,layout::previous,"<");
  if(start+size<view.size)button(c,layout::next,">");
  for(int i=0;i<size&&start+i<view.size;++i) {
    const uint8_t index=view.indices[start+i];
    const auto& row=data.services[index];
    const auto state=view.states[index];
    const Rect r=myInfraRow(i,home);
    const auto reason=state==MyInfraState::Ok&&row.checkedAtValid?"確認 "+localTime(row.checkedAt):
      entryReason(row,state,now,view.fresh);
    const auto status=infraLabel(state,row);
    c.alphaRect(r.x,r.y,r.w,1,muted,50);
    observatory::label(c,r.x,r.y+24,r.w*3/5,row.name,23,ink);
    observatory::label(c,r.x+r.w*3/5+8,r.y+24,r.w*2/5-8,status,23,infraColor(state),false,true);
    observatory::label(c,r.x,r.y+44,r.w,reason,17,muted);
  }
}
inline std::string infraCount(unsigned value) { return std::to_string(value)+" 件"; }
inline int infraNeighbor(const MyInfraV2* data,uint8_t selected,int delta) {
  if(!data||selected>=std::min<size_t>(data->serviceCount,std::size(data->services)))return -1;
  const int neighbor=int(selected)+delta;
  return neighbor>=0&&neighbor<int(std::min<size_t>(data->serviceCount,std::size(data->services)))?neighbor:-1;
}
inline void infraServiceNavigation(Canvas& c,const MyInfraV2* data,uint8_t selected,bool portrait=false) {
  serviceNav(c,{infraNeighbor(data,selected,-1)>=0?"前へ":"","戻る",
    infraNeighbor(data,selected,1)>=0?"次へ":""},portrait);
}
inline Hit infraServiceAction(const MyInfraV2* data,uint8_t selected,int x,int y,bool portrait=false) {
  const int nav=serviceNavAt(x,y,3,portrait);
  if(nav<0)return {};
  if(nav==1)return {TapAction::Close};
  const int neighbor=infraNeighbor(data,selected,nav-1);
  return neighbor>=0?Hit{TapAction::Open,Page::MyInfraService,static_cast<uint8_t>(neighbor)}:Hit{};
}
inline void myInfra(Canvas& c,const MyInfraV2* data,int64_t now,Ui ui={},bool notification=false,bool dark=true) {
  const auto view=infraRows(data,now,ui.page);
  const int known=view.attention+view.normal;
  const int total=known+view.unknown;
  const std::string summary=data?(view.fresh?"集計 "+localTime(data->checkedAt):
    now>0?"集計の期限切れ":"時計未同期"):"サービス集計未取得";
  if(ui.page==Page::MyInfraService) {
    const MyInfraService* service=data&&ui.selected<data->serviceCount&&ui.selected<std::size(data->services)?
      &data->services[ui.selected]:nullptr;
    viewHeader(c,"サービスの詳細",summary,true,dark);
    if(service) {
      const auto state=view.states[ui.selected];
      label(c,48,185,1184,service->name,36,ink);
      monitorRow(c,{48,227,1184,74},"状態",infraLabel(state,*service),{},infraColor(state));
      monitorRow(c,{48,306,1184,74},"最終確認",service->checkedAtValid?localTime(service->checkedAt,true):"未確認");
      monitorRow(c,{48,385,1184,74},"処理の遅れ",state!=MyInfraState::Unknown?duration(service->lagSeconds):"未確認");
      monitorRow(c,{48,464,1184,74},"理由",entryReason(*service,state,now,view.fresh));
      monitorRow(c,{48,543,1184,74},"報告の有効期限",service->expiresAtValid?localTime(service->expiresAt,true):"未確認");
    }else label(c,48,315,1184,"サービス詳細未取得",35);
    infraServiceNavigation(c,data,ui.selected);
    attribution(c,"Pixovue　・　許可済みサービスの読み取り専用集計",notification);
    return;
  }
  if(infraList(ui.page)) {
    const std::string title=ui.page==Page::MyInfraAttention?"要確認のサービス":
      ui.page==Page::MyInfraNormal?"正常のサービス":"未確認のサービス";
    viewHeader(c,title,summary,true,dark);
    const bool attention=ui.page==Page::MyInfraAttention;
    label(c,48,185,546,title,27,muted);
    largeValue(c,view.fresh?std::to_string(view.size):"--","件",attention&&view.size?caution:ink,550);
    monitorMetric(c,48,455,250,"対象",data?infraCount(total):"未確認");
    monitorMetric(c,334,455,250,"正常",data?infraCount(view.normal):"未確認");
    monitorMetric(c,48,549,250,"未確認",data?infraCount(view.unknown):"未確認");
    if(data&&view.size)drawInfraRows(c,*data,ui,view,now);
    else label(c,635,252,597,view.fresh?"該当サービスなし":"一覧未取得",28);
    attribution(c,"Pixovue　・　サービス行をタップして詳細表示",notification);
    return;
  }
  viewHeader(c,"自分のサービス",data?"要確認のサービス　・　監視対象 "+infraCount(total)+"　・　"+summary:
    std::string_view(summary),false,dark);
  const auto p=observatory::palette(dark);
  label(c,48,185,550,"要確認サービス",27,muted);
  observatory::hero(c,p,48,351,560,known?std::to_string(view.attention):"--","件",169);
  if(!view.attention){
    const std::string_view status=view.unknown?"確認済み範囲で0件・未確認あり":"全対象が正常";
    label(c,48,403,585,known?status:total?"全件未確認":"監視対象未確認",22,muted);
  }
  label(c,712,173,504,"サービス別の状態",24);
  if(data&&view.size)drawInfraRows(c,*data,ui,view,now);
  else label(c,712,329,504,"サービス未取得",32);
  const MyInfraService* first=view.attention&&data?&data->services[view.indices[0]]:nullptr;
  const bool lag=first&&first->lagSeconds.valid&&std::string_view(first->reasonCode)=="processing_delayed";
  monitorMetric(c,48,461,249,"対象",data?infraCount(total):"未確認");
  monitorMetric(c,330,461,249,"正常",data?infraCount(view.normal):"未確認");
  monitorMetric(c,48,558,249,"未確認",data?infraCount(view.unknown):"未確認");
  if(lag)monitorMetric(c,330,558,249,"処理の遅れ",duration(first->lagSeconds),caution);
  serviceNav(c,{"要確認一覧"});
  attribution(c,"Pixovue　・　許可済みサービスの集計　・　未確認は要確認件数から除外",notification);
}

inline bool altitudeAvailable(const ElevationProfile* profile,Ui ui) {
  return ui.elevationEnabled&&profile&&current(profile->meta,ui.nowEpoch)&&
    profile->consent==home_services::Consent::Granted&&
    (profile->status==home_services::Freshness::Fresh||profile->status==home_services::Freshness::Partial);
}
inline int altitudeBasis(const ElevationProfile* profile,uint8_t selected);
inline Hit serviceTap(SceneId scene,Ui ui,int x,int y,const MyInfraV2* infra=nullptr,int64_t now=0,
                      const ElevationProfile* elevation=nullptr) {
  if(ui.page!=Page::Home&&closeRegion.contains(x,y))return {TapAction::Close};
  int columnIndex=-1;
  for(int i=0;i<3;++i)if(layout::column(i).contains(x,y))columnIndex=i;
  if(scene==SceneId::Journey) {
    if(ui.page==Page::JourneyMap&&Rect{942,588,274,49}.contains(x,y))return {TapAction::Open,Page::JourneyAltitude};
    if(const auto nav=journeyDetailAction(ui.page,x,y);nav.action!=TapAction::None)return nav;
    if(ui.page==Page::JourneyAltitude&&columnIndex==0&&altitudeAvailable(elevation,ui))
      return {TapAction::Open,Page::JourneyAltitude,static_cast<uint8_t>(altitudeBasis(elevation,ui.selected)%3+1)};
    if(ui.page!=Page::Home)return {};
    if(const int nav=serviceNavAt(x,y,4);nav>=0){
      constexpr Page pages[]={Page::JourneyMap,Page::JourneyHistory,Page::JourneyLogger,Page::JourneyAltitude};
      return {TapAction::Open,pages[nav]};
    }
    if(primaryRegion.contains(x,y))return {TapAction::Open,Page::JourneyMap};
    if(columnIndex==0)return {TapAction::Open,Page::JourneyHistory};
    if(columnIndex==2)return {TapAction::Open,Page::JourneyLogger};
    return {};
  }
  if(scene==SceneId::Cost) {
    if(const int nav=serviceNavAt(x,y,3);nav>=0){
      constexpr Page pages[]={Page::CostHistory,Page::CostProviders,Page::CostEvaluation};
      if(ui.page==pages[nav])return {TapAction::Close};
      return {TapAction::Open,pages[nav]};
    }
    if(ui.page!=Page::Home)return {};
    if(primaryRegion.contains(x,y))return {TapAction::Open,Page::CostHistory};
    if(columnIndex==0)return {TapAction::Open,Page::CostProviders};
    if(columnIndex==1||columnIndex==2)return {TapAction::Open,Page::CostEvaluation};
    return {};
  }
  if(scene!=SceneId::MyInfra)return {};
  if(ui.page==Page::MyInfraService)return infraServiceAction(infra,ui.selected,x,y);
  if(!infraList(ui.page)&&ui.page!=Page::Home)return {};
  const auto view=infraRows(infra,now,ui.page);
  const int start=infraStart(ui,view);
  const int pageSize=infraPageSize(ui.page);
  if(start>0&&layout::previous.contains(x,y))
    return {TapAction::PageBack,ui.page,static_cast<uint8_t>(start-pageSize)};
  if(start+pageSize<view.size&&layout::next.contains(x,y))
    return {TapAction::PageForward,ui.page,static_cast<uint8_t>(start+pageSize)};
  for(int i=0;i<pageSize&&start+i<view.size;++i)
    if(myInfraRow(i,ui.page==Page::Home).contains(x,y))
      return {TapAction::Open,Page::MyInfraService,view.indices[start+i]};
  if(ui.page!=Page::Home)return {};
  if(serviceNavAt(x,y,1)==0)return {TapAction::Open,Page::MyInfraAttention};
  if(Rect{330,435,249,96}.contains(x,y))return {TapAction::Open,Page::MyInfraNormal};
  if(Rect{48,532,249,99}.contains(x,y))return {TapAction::Open,Page::MyInfraUnknown};
  if(Rect{48,164,540,270}.contains(x,y))return {TapAction::Open,Page::MyInfraAttention};
  return {};
}

inline std::string amount(const Optional<double>& value) {
  return value.valid?usd(value.value)+" USD":"未確認";
}
inline std::string coverage(CostV2::Coverage value) {
  switch(value) {
    case CostV2::Coverage::Complete:return "対象範囲確認済み";
    case CostV2::Coverage::Partial:return "一部取得";
    default:return "対象範囲未確認";
  }
}
inline std::string signedPercent(const Optional<double>& value) {
  return value.valid?number(value.value,1,true)+"%":"比較保留";
}
inline std::array<PlotPoint,14> costDays(const CostV2* cost,int64_t today,
                                        std::array<bool,14>* observations=nullptr) {
  std::array<PlotPoint,14> points{};
  if(cost&&today>0)for(size_t i=0;i<cost->dayCount;++i) {
    const auto& day=cost->days[i];
    const auto stamp=dayIndex(day.date);
    if(stamp<today-14||stamp>=today||(!day.complete&&!day.observed)||!day.usd.valid)continue;
    const auto index=size_t(stamp-today+14);
    points[index]={stamp,day.usd.value,true,true};
    if(observations)(*observations)[index]=day.observed;
  }
  return points;
}
inline void costTrend(Canvas& c,const Data& d,const CostV2* source,int64_t day,
                      Rect area,int heading,bool month,int font) {
  const auto points=costDays(source,day);
  const auto count=std::count_if(points.begin(),points.end(),[](const auto& p){return p.valid;});
  const bool estimates=source&&std::any_of(source->days,source->days+source->dayCount,
                                          [](const auto& row){return row.observed;});
  const int x=area.x-74,w=area.w+103;
  if(count<2){
    const bool today=d.costValid&&std::isfinite(d.todayUsd)&&d.todayUsd>=0;
    if(count==0&&!today){label(c,x,heading,w,"日別推定費用　未取得",font,muted);return;}
    auto point=std::find_if(points.begin(),points.end(),[](const auto& p){return p.valid;});
    const std::string name=count?dayLabel(point->time,true)+(estimates?"　最終観測額":"　推定費用"):"本日の API 呼び出し";
    if(c.height()>c.width()){
      c.text(x+w/2,heading,font,name,ink,false,true);
      const auto reading=count?usd(point->value)+" USD":std::to_string(d.todayCalls)+" 回";
      const auto fit=uitext::fitText(reading,w,68,28,0);
      c.text(x+w/2,area.y+area.h/2,fit.size,fit.value,info,false,true);
      c.text(x+w/2,area.y+area.h-8,25,count&&estimates?"日末未確定　・　履歴を蓄積中":
             source?"日別履歴を蓄積中":"日別の集計は未提供",muted,false,true);
      return;
    }
    label(c,x,heading,w,name,font,ink);
    label(c,x,area.y+area.h/2,w,count?usd(point->value)+" USD":std::to_string(d.todayCalls)+" 回",43,info);
    label(c,x,area.y+area.h-8,w,count&&estimates?"日末未確定　・　履歴を蓄積中":
          source?"日別履歴を蓄積中":"日別の集計は未提供",24,muted);
    return;
  }
  label(c,x,heading,w,estimates?"日別 USD　最終観測額を含む（未確定）":
        month?"日別推定費用　直近14完了日（USD・JST）":"日別推定費用　直近14完了日（USD）",font,ink);
  plot(c,points.data(),points.size(),{area},day-14,day-1,info,
       [month](int64_t date){return dayLabel(date,month);},true);
}

inline void costBar(Canvas& c,Rect bar,bool observed) {
  if(!observed||bar.h<=4) {
    c.rect(bar.x,bar.y,bar.w,bar.h,observed?caution:normal);
    return;
  }
  c.rect(bar.x,bar.y,bar.w,2,caution);
  c.rect(bar.x,bar.y+bar.h-2,bar.w,2,caution);
  c.rect(bar.x,bar.y+2,2,bar.h-4,caution);
  c.rect(bar.x+bar.w-2,bar.y+2,2,bar.h-4,caution);
}

inline void costBars(Canvas& c,const CostV2* source,int64_t day,Rect area) {
  std::array<bool,14> observations{};
  const auto points=costDays(source,day,&observations);
  double high=0;
  int present=0;
  for(const auto& item:points)if(item.valid&&std::isfinite(item.value)){
    high=std::max(high,item.value);++present;
  }
  const int observed=static_cast<int>(std::count(observations.begin(),observations.end(),true));
  label(c,area.x,area.y-20,area.w,observed?"日別 USD　最終観測額を含む（未確定）":"日別の推定費用　/　USD",24,muted);
  if(!present){
    const auto* status=source?"日別履歴を蓄積中":"日別履歴未取得";
    c.text(area.x+area.w/2,area.y+area.h/2,24,status,muted,false,true);
    return;
  }
  const bool mixed=observed>0&&observed<present;
  if(mixed){
    costBar(c,{area.x,area.y,13,13},false);
    label(c,area.x+19,area.y+13,116,"完了日集計",17,muted);
    costBar(c,{area.x+131,area.y,13,13},true);
    label(c,area.x+150,area.y+13,area.w-150,"最終観測額",17,muted);
  }
  constexpr int axisSize=17;
  const int scaleWidth=std::max(advance(usd(high),axisSize),advance(usd(high/2),axisSize));
  const int axisRight=area.x+std::max(52,scaleWidth+4);
  const int top=area.y+(mixed?31:14),bottom=area.y+area.h-22;
  const int left=axisRight+10,right=area.x+area.w-10;
  for(int i=0;i<3;++i){
    const int y=top+(bottom-top)*i/2;
    c.alphaRect(left,y,right-left,1,muted,48);
    c.text(axisRight,y+6,axisSize,usd(high*(2-i)/2.0),muted,true);
  }
  const int slot=(right-left)/14,bar=std::max(5,slot-8);
  for(size_t i=0;i<points.size();++i){
    if(!points[i].valid||!std::isfinite(points[i].value))continue;
    const int h=high>0?std::max(2,int((bottom-top)*points[i].value/high)):2;
    costBar(c,{left+int(i)*slot+(slot-bar)/2,bottom-h,bar,h},observations[i]);
  }
  label(c,left,bottom+20,72,dayLabel(day-14,true),17,muted);
  c.text(right,bottom+20,17,dayLabel(day-1,true),muted,true);
}

inline void drawCostAlerts(Canvas& c,const CostV2& data) {
  const size_t count=std::min<size_t>(data.alertCount,std::size(data.criticalAlerts));
  if(!count)return;
  size_t first=0,active=0;
  for(size_t i=0;i<count;++i) {
    const auto state=data.criticalAlerts[i].state;
    if(state==decltype(state)::Active) {
      if(!active)first=i;
      ++active;
    }
  }
  const auto& alert=data.criticalAlerts[first];
  const auto state=alert.state;
  const std::string_view name=state==decltype(state)::Active?"継続中":
    state==decltype(state)::Resolved?"解消済み":"状態未確認";
  std::string detail=std::string(name)+"　"+(alert.startedAt[0]?localTime(alert.startedAt,true):"開始未確認");
  if(alert.endedAt[0])detail+=" ～ "+localTime(alert.endedAt,true);
  label(c,48,583,550,"重要アラート "+std::to_string(count)+" 件　・　"+detail,21,active?caution:muted);
  label(c,48,621,550,alert.reason[0]?alert.reason:"根拠未取得",19);
}
inline const CostV2* costSource(const CostV2* snapshot,int64_t now) {
  if(!snapshot||now<=0)return nullptr;
  const auto& meta=snapshot->base.meta;
  const auto today=(now+9*3600)/86400;
  const bool hasDate=snapshot->base.date[0];
  if((hasDate&&dayIndex(snapshot->base.date)!=today)||
     meta.observedAt<=0||(meta.observedAt+9*3600)/86400!=today)return nullptr;
  if(current(meta,now))return snapshot;
  const bool recent=meta.observedAt<=now&&now-meta.observedAt<=3600&&
    meta.fetchedAt>0&&meta.fetchedAt<=now&&now-meta.fetchedAt<=3600;
  return meta.available&&hasDate&&recent?snapshot:nullptr;
}
struct CostEvaluation {
  Optional<uint32_t> accepted{},evaluated{};
  Optional<double> rate{};
  bool complete=false;
};
inline CostEvaluation costEvaluation(const CostV2* source) {
  if(!source)return {};
  const auto valid=[](const Optional<uint32_t>& accepted,const Optional<uint32_t>& evaluated) {
    return accepted.valid&&evaluated.valid&&evaluated.value>0&&accepted.value<=evaluated.value;
  };
  const auto& detail=source->evaluationDetail;
  const bool complete=detail.coverageValid&&std::string_view(detail.coverage)=="complete";
  if(complete&&valid(detail.accepted,detail.evaluated)&&detail.acceptedPct.valid)
    return {detail.accepted,detail.evaluated,detail.acceptedPct,true};
  auto observed=[](const Optional<uint32_t>& accepted,const Optional<uint32_t>& evaluated) {
    return CostEvaluation{accepted,evaluated,{100.0*accepted.value/evaluated.value,true},false};
  };
  if(valid(detail.accepted,detail.evaluated))return observed(detail.accepted,detail.evaluated);
  const auto& basic=source->evaluation;
  if(valid(basic.acceptedToday,basic.today))return observed(basic.acceptedToday,basic.today);
  return {};
}
inline std::string costEvaluationCounts(const CostEvaluation& evaluation) {
  if(!evaluation.rate.valid)return "評価集計未取得";
  return quantity(evaluation.accepted)+" / "+quantity(evaluation.evaluated," 件");
}
inline void cost(Canvas& c,const Data& d,const CostV2* snapshot,Ui ui={},bool notification=false) {
  const bool valid=d.costValid&&std::isfinite(d.todayUsd)&&d.todayUsd>=0;
  const auto now=serviceNow(d,ui);
  const auto* source=costSource(snapshot,now);
  const bool sourceStale=source&&!current(source->base.meta,now);
  const std::string scope=source&&source->executionScopeValid?source->executionScope:"対象範囲未確認";
  const std::string asOf=source&&source->asOfValid?localTime(source->asOf)+" 集計":
    d.costObserved.empty()?"集計時刻未確認":d.costObserved;
  const std::string update=sourceStale?"　・　前回集計（更新待ち）":"";
  const std::string subtitle="本日の推定費用　・　"+asOf+update;
  const int64_t day=now>0?(now+9*3600)/86400:dayIndex(d.costDate.c_str());
  const auto today=source?source->articles.todaySummarized:Optional<uint32_t>{};
  const auto previous=valid&&source&&!sourceStale&&source->sameCutoffYesterday.complete&&
    source->sameCutoffYesterday.usd.valid&&source->sameCutoffYesterday.usd.value>0?
    source->comparison.yesterdayPct:Optional<double>{};
  const auto week=valid&&source&&!sourceStale&&source->sameCutoff7d.complete&&source->sameCutoff7d.usd.valid&&
    source->sameCutoff7d.usd.value>0?source->comparison.sevenDayMeanPct:Optional<double>{};
  const auto projected=source&&!sourceStale&&source->monthProjection.complete&&source->monthProjection.basisValid&&
    std::string_view(source->monthProjection.basis)=="confirmed_plus_7d_average"?
    source->monthProjection.usd:Optional<double>{};
  const auto evaluation=costEvaluation(source);
  const auto evaluationCounts=costEvaluationCounts(evaluation);
  const bool observedEvaluation=evaluation.rate.valid&&!evaluation.complete;
  const bool budget=valid&&ui.costBudgetUsd>0&&std::isfinite(d.monthUsd)&&d.monthUsd>=0;
  const std::string budgetText=budget?"予算 "+std::to_string(ui.costBudgetUsd)+" USD　"+
    number(d.monthUsd*100/ui.costBudgetUsd)+"%":"API推定費用";
  const auto evaluationTitle=observedEvaluation?"観測内通過率":"評価通過率";
  const bool monthValid=valid&&std::isfinite(d.monthUsd)&&d.monthUsd>=0;
  const std::string monthCost=monthValid?usd(d.monthUsd)+" USD":"未取得";
  const std::string todayCost=valid?usd(d.todayUsd)+" USD":"未取得";
  const auto todayCalls=valid?std::to_string(d.todayCalls)+" 回":"未取得";
  const auto monthCalls=valid?std::to_string(d.monthCalls)+" 回":"未取得";
  const auto evaluationRate=quantity(evaluation.rate,"%",1);
  const auto comparisonText=sourceStale?"更新待ち　・　前回の有効な集計":previous.valid?
    "前日同時刻 "+amount(source->sameCutoffYesterday.usd)+"　・　"+signedPercent(previous):
    "前日同時刻比　保留";
  const auto summary=[&](){
    monitorMetric(c,48,465,265,"月累計",monthCost);
    monitorMetric(c,330,465,265,"API呼出",todayCalls);
    monitorMetric(c,48,562,265,"本日の処理記事",quantity(today," 件"));
    monitorMetric(c,330,562,265,evaluationTitle,evaluationRate);
  };
  const auto providers=[&](int y,int maxRows){
    const int count=source?std::min({int(source->providerCount),int(std::size(source->providers)),maxRows}):0;
    for(int i=0;i<count;++i){
      const auto& row=source->providers[i];
      monitorRow(c,{635,y+i*76,597,75},std::string_view(row.provider)=="other"?"その他":row.provider,
        amount(row.usd),quantity(row.calls," 回")+"　・　"+quantity(row.articles," 記事"));
    }
    if(!count)label(c,635,y+32,597,"プロバイダー別の集計データ未取得",23,muted);
  };
  if(ui.page==Page::CostHistory){
    viewHeader(c,"Sifto　支出推移",asOf+"　・　"+scope+update,true,darkTheme(d));
    label(c,48,191,550,"月累計の推定費用",28,muted);
    largeValue(c,monthValid?usd(d.monthUsd):"--","USD",ink,565);
    monitorMetric(c,48,447,270,"当日の推定費用",todayCost);
    monitorMetric(c,334,447,275,"前日同時刻",source?amount(source->sameCutoffYesterday.usd):"未確認");
    label(c,48,558,550,"7日平均の同時刻比　"+signedPercent(week),22,muted);
    label(c,48,605,550,"月末見込み　"+amount(projected),22,muted);
    costBars(c,source,day,{635,206,597,383});
    serviceNav(c,{"戻る","提供元","評価"});
  }else if(ui.page==Page::CostEvaluation){
    viewHeader(c,"Sifto　評価と処理",asOf+"　・　"+scope+update,true,darkTheme(d));
    label(c,48,191,550,evaluationTitle,28,muted);
    largeValue(c,evaluation.rate.valid?quantity(evaluation.rate,{},1):"--","%",ink,565);
    label(c,48,424,552,evaluation.rate.valid?evaluationCounts:"通過件数と評価対象数が必要",25,info);
    monitorMetric(c,48,471,265,"月間要約",source?quantity(source->articles.monthSummarized," 件"):"未確認");
    monitorMetric(c,330,471,265,"月間API呼出",monthCalls);
    label(c,48,548,550,"本日の処理記事　"+quantity(today," 件"),24,muted);
    if(source){
      monitorRow(c,{635,156,597,71},"評価件数",quantity(evaluation.evaluated," 件"));
      monitorRow(c,{635,229,597,71},"採用",quantity(evaluation.accepted," 件"));
      monitorRow(c,{635,302,597,71},"factsトークン／記事",quantity(source->evaluationDetail.factsTokensPerArticle," tokens",1));
      monitorRow(c,{635,375,597,71},"費用／記事",amount(source->articleCost.usdPerArticle),"同じ記事群から算出");
      monitorRow(c,{635,448,597,71},"処理待ち",quantity(source->operations.backlog," 件"),
        source->operations.lastSuccessAt[0]?"最終成功 "+localTime(source->operations.lastSuccessAt,true):"最終成功未確認");
      monitorRow(c,{635,521,597,71},"評価版",source->evaluationDetail.judgeVersionValid?source->evaluationDetail.judgeVersion:"未確認",
        source->evaluationDetail.fromValid?localTime(source->evaluationDetail.from,true)+" ～ "+localTime(source->evaluationDetail.to,true):"評価期間未確認");
      if(!sourceStale)drawCostAlerts(c,*source);
    }else label(c,635,225,597,"評価・処理の集計データ未取得",25,muted);
    serviceNav(c,{"推移","提供元","戻る"});
  }else{
    const bool detail=ui.page==Page::CostProviders;
    viewHeader(c,detail?"Sifto　プロバイダー別費用":"Sifto 利用コスト",subtitle,detail,darkTheme(d));
    label(c,48,191,550,detail?"今日の提供元別費用":"本日の推定費用",28,muted);
    largeValue(c,valid?usd(d.todayUsd):"--","USD",ink,565);
    label(c,48,414,555,comparisonText,24,sourceStale?caution:info);
    summary();
    if(detail)providers(163,6);
    else if(sourceStale){
      monitorRow(c,{635,174,597,80},"評価件数",quantity(evaluation.evaluated," 件"));
      monitorRow(c,{635,264,597,80},"採用",quantity(evaluation.accepted," 件"));
    }else{
      const auto points=costDays(source,day);
      const bool hasHistory=std::any_of(points.begin(),points.end(),[](const auto& point){return point.valid;});
      if(hasHistory){
        costBars(c,source,day,{635,213,597,211});
        if(source&&source->providerCount)providers(455,2);
      }else{
        if(source&&source->providerCount)providers(163,3);
        else costBars(c,source,day,{635,217,597,217});
      }
    }
    if(budget)label(c,48,632,274,budgetText,18,muted);
    label(c,330,632,272,evaluationCounts,18,muted);
    serviceNav(c,{"推移",detail?"戻る":"提供元","評価"});
  }
  attribution(c,source?"Sifto　・　利用記録による推定　・　"+coverage(source->coverage)+"　・　請求は請求明細を参照":
    "Sifto　・　API呼び出し回数と推定費用",notification);
}

inline int altitudeBasis(const ElevationProfile* profile,uint8_t selected) {
  if(selected>=1&&selected<=3)return selected;
  if(!profile)return 1;
  bool orthometric=false,terrain=false;
  for(size_t i=0;i<profile->count;++i) {
    const auto& sample=profile->samples[i];
    const auto ref=sample.altitudeReference;
    if(sample.atValid&&sample.valid&&ref==decltype(ref)::Ellipsoid)return 1;
    orthometric|=sample.atValid&&sample.valid&&ref==decltype(ref)::Orthometric;
    terrain|=sample.atValid&&sample.terrainValid;
  }
  return orthometric?2:terrain?3:1;
}
inline void journeyAltitude(Canvas& c,const ElevationProfile* profile,Ui ui={},bool notification=false,bool dark=true) {
  const bool fresh=profile&&current(profile->meta,ui.nowEpoch);
  const bool allowed=altitudeAvailable(profile,ui);
  const int index=altitudeBasis(allowed?profile:nullptr,ui.selected);
  constexpr std::string_view names[]={"楕円体高","標高","地形標高"};
  const auto basis=names[index-1];
  const std::string date=profile&&profile->date[0]?std::string(profile->date):
    ui.nowEpoch>0?dayLabel((ui.nowEpoch+9*3600)/86400,true):"対象日未確認";
  viewHeader(c,"移動の詳細　標高","GeoLogKit　・　"+date+"（JST）　・　"+std::string(basis),true,dark);
  std::array<PlotPoint,96> points{};
  double highest=-INFINITY;
  int64_t start=0,end=0;
  unsigned gaps=0;
  bool previous=false,hasTerrain=false;
  const size_t count=allowed?std::min<size_t>(profile->count,points.size()):0;
  for(size_t i=0;i<count;++i) {
    const auto& sample=profile->samples[i];
    const auto ref=sample.altitudeReference;
    const auto height=index==3?sample.terrainElevationM:sample.altitudeM;
    hasTerrain|=sample.atValid&&sample.at<=ui.nowEpoch&&sample.terrainValid;
    const bool matches=index==3||(index==1?ref==decltype(ref)::Ellipsoid:ref==decltype(ref)::Orthometric);
    const bool valid=sample.atValid&&sample.at>end&&sample.at<=ui.nowEpoch&&matches&&
      (index==3?sample.terrainValid:sample.valid)&&std::isfinite(height);
    points[i]={sample.at,height,valid,!sample.breakBefore};
    if(!valid){previous=false;continue;}
    if(start&&(!previous||sample.breakBefore))++gaps;
    if(!start)start=sample.at;
    end=sample.at;
    highest=std::max(highest,double(height));
    previous=true;
  }
  const bool valid=std::isfinite(highest);
  label(c,48,183,1184,valid?(index==3?"地形標高の推移（m）":"移動中の高度（m）　・　欠測区間は切断"):!ui.elevationEnabled?
    "標高データを設定で有効化":profile&&profile->consent==home_services::Consent::NotGranted?
    "標高データの同意なし":profile&&!fresh?ui.nowEpoch>0?"標高データの期限切れ":"時計未同期":
    "選択基準の標高データ未取得",28,ink);
  if(valid){
    observatory::label(c,926,183,306,"最高 "+number(highest,std::trunc(highest)==highest?0:1)+" m",24,muted,false,true);
    plot(c,points.data(),count,{{119,220,1060,274}},
      start==end?start-30:start,start==end?end+30:end,normal,[](int64_t t){return localTime(t);});
  }
  divider(c,541);
  monitorMetric(c,64,558,365,"高度の基準",basis);
  label(c,64,630,365,allowed?"タップして基準を切替":"基準別のデータ未取得",19,muted);
  monitorMetric(c,448,558,365,"欠測区間",valid?std::to_string(gaps)+" 区間":"未確認",gaps?caution:ink);
  label(c,448,630,365,"空白を補間せず表示",19,muted);
  if(allowed&&(profile->ascentM.valid||profile->descentM.valid)) {
    monitorMetric(c,832,558,365,"上昇・下降",quantity(profile->ascentM," m",0)+" / "+quantity(profile->descentM," m",0));
    label(c,832,630,365,"提供元の算出値",19,muted);
  } else {
    monitorMetric(c,832,558,365,"地形標高",hasTerrain?"取得済み":"未確認");
    label(c,832,630,365,"地形標高は別系列",19,muted);
  }
  serviceNav(c,{"前へ","戻る","次へ"});
  attribution(c,"GeoLogKit　・　"+std::string(index==3?"地形標高は測位高度と別系列":"端末の測位高度")+
    (allowed&&profile->terrainSource[0]&&index==3?"　・　"+std::string(profile->terrainSource):""),notification);
}

} // namespace pixovue::v2
