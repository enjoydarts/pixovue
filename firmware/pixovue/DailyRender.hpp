#pragma once

#include "DailyData.hpp"
#include "HomeRender.hpp"
#include "SceneRender.hpp"
#include <array>
#include <cstring>

namespace pixovue::daily_render {
using scenerender::Palette;
using scenerender::Rect;
using scenerender::button;
using scenerender::chart;
using scenerender::heading;
using scenerender::number;
using scenerender::timeText;

struct RailUi { int view=0,page=0,selected=-1;bool favoriteToggle=false; };
struct FuelUi { int view=0,product=0,period=2,page=0; };
struct CostUi { int view=2,selected=0,period=2,cpiMetric=0; };
struct OutdoorUi { int metric=0; };
inline const char* frequencyLabel(dailydata::Frequency frequency);
inline const char* costListStatus(const dailydata::CostOfLiving& data,int64_t now);
inline Color wbgtColor(double value);
inline bool costCpiNeedsRefresh(int previousView,int currentView,size_t cpiSeriesCount){
  return previousView!=2&&currentView==2&&cpiSeriesCount==0;
}

inline const char* statusText(dailydata::Status status) {
  using S=dailydata::Status;
  switch(status){
    case S::Fresh:return "最新取得";case S::Stale:return "旧情報";case S::Unavailable:return "取得不能";
    case S::Disabled:return "無効";case S::OutOfCoverage:return "提供地域外";case S::OutOfSeason:return "提供期間外";
    case S::NormalReported:return "平常発表";case S::DisruptionReported:return "障害発表";case S::NoReport:return "報告なし";
    default:return "未確認";
  }
}
inline void freshness(Canvas& c,const Palette& p,const dailydata::PayloadMeta& meta,int64_t now){
  using S=dailydata::Status;
  const auto state=meta.expiresAt>0&&now>meta.expiresAt?S::Stale:meta.status;
  c.text(1240,86,20,statusText(state),state==S::Fresh?p.accent:p.muted,true);
}
inline dailydata::Status effectiveStatus(dailydata::Status status,int64_t expiresAt,bool hasExpiry,int64_t now){
  return hasExpiry&&expiresAt>0&&now>expiresAt?dailydata::Status::Stale:status;
}
inline dailydata::Status effectiveStatus(const dailydata::SourceMeta& meta,int64_t now){
  return effectiveStatus(meta.status,meta.expiresAt,meta.expiresAtValid,now);
}
inline dailydata::Status effectiveStatus(const dailydata::PayloadMeta& meta,int64_t now){
  return effectiveStatus(meta.status,meta.expiresAt,meta.expiresAt>0,now);
}
inline std::string dateText(int64_t epoch) {
  if(epoch<=0)return "未確認";
  const time_t instant=static_cast<time_t>(epoch);struct tm tm{};
  if(!gmtime_r(&instant,&tm))return "未確認";
  char out[16]{};strftime(out,sizeof out,"%Y/%m/%d",&tm);return out;
}
inline std::string amount(double value,bool valid,int decimals=1) {return valid?number(value,decimals):"--";}
inline const char* railKind(dailydata::RailKind kind) {
  using K=dailydata::RailKind;
  switch(kind){case K::Delay:return "遅延";case K::Suspended:return "見合わせ";case K::Cancelled:return "運休";
    case K::PartialService:return "一部運行";case K::Resumed:return "再開";default:return "運行情報";}
}
inline Color railColor(dailydata::RailKind kind) {
  using K=dailydata::RailKind;
  return rgb(kind==K::Suspended||kind==K::Cancelled?0xffa58f:kind==K::Delay||kind==K::PartialService?0xe2ba6b:0x73e2bf);
}
inline void pagination(Canvas& c,const Palette& p,int page,int pages) {
  if(pages<=1)return;
  button(c,p,{800,651,140,44},"前へ",false);
  c.text(1020,680,20,std::to_string(page+1)+" / "+std::to_string(pages),p.muted,false,true);
  button(c,p,{1108,651,140,44},"次へ",false);
}
inline bool pageTouch(int& page,int x,int y,int pages) {
  if(pages<=1||y<651||y>=695)return false;
  if(x>=800&&x<940){page=(page+pages-1)%pages;return true;}
  if(x>=1108&&x<1248){page=(page+1)%pages;return true;}
  return false;
}
inline void sourceLine(Canvas& c,const Palette& p,const dailydata::SourceMeta& meta,int y=689,int width=1200,int64_t now=0) {
  std::string text=meta.attribution[0]?meta.attribution:"出典未確認";
  text+=" / ";text+=statusText(effectiveStatus(meta,now));
  if(meta.issuedAtValid)text+=" / 発表 "+timeText(meta.issuedAt);
  else if(meta.fetchedAt>0)text+=" / 取得 "+timeText(meta.fetchedAt);
  paragraph(c,32,y,17,width,1,text,p.muted);
}
inline void railMap(Canvas& c,const Palette& p,const dailydata::Railway& s) {
  const disaster_map::Rect map{768,130,480,500};
  disaster_map::Viewport viewport;viewport.bounds={20,122,46,154};
  disaster_map::renderBase(c,viewport,map);
  c.alphaRect(558,130,210,500,rgb(0x08121d),67);
  c.text(570,151,16,"地域 / 取得済・路線数",p.muted);
  struct Region {const char* name;int from,to;double lat,lon;};
  constexpr Region regions[]={{"北海道",1,1,43.2,142.5},{"東北",2,7,39.8,140.4},{"関東",8,14,36.0,139.3},
    {"中部",15,23,36.1,137.0},{"近畿",24,30,35.1,135.1},{"中国",31,35,34.9,132.8},
    {"四国",36,39,33.7,133.5},{"九州",40,46,32.7,130.7},{"沖縄",47,47,26.4,127.8}};
  int index=0;
  for(const auto& region:regions) {
    unsigned routes=0,live=0;bool known=false,liveKnown=false;
    for(size_t i=0;i<s.coverageCount;++i){const auto& row=s.coverage[i];const int code=std::atoi(row.prefectureCode);
      if(code<region.from||code>region.to)continue;
      if(row.routeCountValid){routes+=row.routeCount;known=true;}
      if(row.liveFreshValid){live+=row.liveFresh;liveKnown=true;}
    }
    const auto point=disaster_map::project({region.lat,region.lon},viewport.bounds,map.w,map.h);
    const Point pos{map.x+int(point.x),map.y+int(point.y)};
    const auto marker=liveKnown&&live?p.accent:rgb(0x8092a0);
    c.circle(pos,10,marker);
    c.text(pos.x,pos.y+4,14,std::to_string(index+1),rgb(0x10222e),false,true);
    const int y=177+index*49;
    c.circle({577,y+1},10,marker);c.text(577,y+5,14,std::to_string(index+1),rgb(0x10222e),false,true);
    c.text(597,y+7,20,region.name,p.ink);
    c.text(597,y+27,17,(liveKnown?std::to_string(live):"--")+std::string(" / ")+(known?std::to_string(routes):"--"),p.muted);
    ++index;
  }
  c.text(map.x+12,map.y+map.h-10,16,"JMA/GSI 地図 / N02 路線マスター",p.muted);
}
inline void railway(Canvas& c,const dailydata::Railway& s,const RailUi& ui,int64_t now,bool dark) {
  const auto p=scenerender::palette(dark);
  heading(c,p,"全国鉄道 / RAILWAY MONITOR","公式運行発表・現在地域・お気に入り路線",home::Tone::Green);
  freshness(c,p,s.meta,now);
  if(ui.view==0){
    if(s.staticRegistry.available)c.text(558,119,19,"路線マスター "+std::to_string(s.staticRegistry.routeCount)+"路線 / "+s.staticRegistry.baseDate,p.muted);
    railMap(c,p,s);
    c.rect(545,130,2,500,p.grid);
    c.text(32,121,26,"全国の受信報告",p.ink);
    c.alphaRect(32,130,502,500,rgb(0x08121d),67);
    const int first=std::clamp(ui.page,0,std::max(0,(int(s.nationwideCount)-1)/5))*5;
    for(int i=0;i<5&&first+i<s.nationwideCount;++i){const auto& e=s.nationwide[first+i];const int y=155+i*89;
      c.rect(48,y,5,70,railColor(e.kind));
      c.text(64,y+23,20,railKind(e.kind),railColor(e.kind));
      c.text(516,y+23,16,e.issuedAtValid?timeText(e.issuedAt):"時刻未確認",p.muted,true);
      paragraph(c,64,y+48,24,445,1,e.routeName,p.ink);
      paragraph(c,64,y+71,18,445,1,e.section[0]?e.section:e.summary,p.muted);
    }
    if(!s.nationwideCount){c.text(56,210,28,"全国運行情報",p.ink);c.text(56,252,25,statusText(s.nationwideMeta.status),p.muted);c.text(56,290,19,"未掲載路線の運行状態は未確認",p.muted);}
    c.text(32,653,18,"地域の取得済・路線数は都道府県別の延べ数",p.muted);
    sourceLine(c,p,s.nationwideMeta,689,720);
    pagination(c,p,ui.page,(s.nationwideCount+4)/5);
  }else if(ui.view==1||ui.view==2){
    const auto* entries=ui.view==1?s.region.routes:s.favoriteRoutes;
    const bool region=ui.view==1;
    const bool pending=region&&s.region.page!=static_cast<uint32_t>(ui.page);
    const int count=pending?0:region?s.region.routeCount:s.favoriteRouteCount;
    const auto& meta=ui.view==1?s.region.meta:s.favoritesMeta;
    c.text(32,128,30,ui.view==1?(s.region.label[0]?s.region.label:"滞在地域未確認"):"お気に入り路線",p.ink);
    const int first=region?0:std::clamp(ui.page,0,std::max(0,(count-1)/5))*5;
    for(int i=0;i<5&&first+i<count;++i){const auto& r=entries[first+i];const int y=148+i*87;
      c.rect(32,y,1216,78,first+i==ui.selected?p.grid:p.panel);
      paragraph(c,54,y+29,26,560,1,r.routeName,p.ink);
      paragraph(c,54,y+58,20,550,1,r.operatorName,p.muted);
      const auto state=r.eventValid?railKind(r.event.kind):statusText(r.status);
      c.text(666,y+33,24,state,r.eventValid?railColor(r.event.kind):p.muted);
      if(r.eventValid)paragraph(c,666,y+61,19,465,1,r.event.section[0]?r.event.section:r.event.summary,p.ink);
      c.text(1228,y+31,17,r.eventValid&&r.event.issuedAtValid?timeText(r.event.issuedAt):"時刻未確認",p.muted,true);
    }
    if(!count)c.text(55,230,30,pending?"路線一覧を取得中":region?"対象地域の路線なし・情報未取得":"登録路線なし",p.muted);
    if(ui.selected>=0&&ui.selected<count){const auto& r=entries[ui.selected];
      paragraph(c,32,594,17,720,2,r.eventValid?r.event.summary:"公式運行状態を確認できません",p.muted);
      button(c,p,{32,649,300,46},ui.view==2?"お気に入り解除":"お気に入り登録",false);
    }
    pagination(c,p,ui.page,region?static_cast<int>(s.region.pageCount):(count+4)/5);
    // Keep attribution above the pagination strip when the route list is empty.
    if(!count)sourceLine(c,p,meta,620,1200);
  }else{
    c.text(32,125,26,"47都道府県の取得範囲",p.ink);
    c.text(530,125,18,"路線数 / 対応 / 取得済",p.muted);
    const int first=std::clamp(ui.page,0,std::max(0,(int(s.coverageCount)-1)/12))*12;
    for(int i=0;i<12&&first+i<s.coverageCount;++i){const auto& row=s.coverage[first+i];int x=32+(i/6)*612,y=145+(i%6)*78;
      c.alphaRect(x,y,598,70,rgb(0x08121d),67);
      c.text(x+18,y+29,24,row.prefectureLabel,p.ink);
      auto cnt=[](unsigned n,bool valid){return valid?std::to_string(n):"--";};
      c.text(x+578,y+29,23,cnt(row.routeCount,row.routeCountValid)+" / "+cnt(row.liveSupported,row.liveSupportedValid)+" / "+cnt(row.liveFresh,row.liveFreshValid),p.ink,true);
      c.text(x+18,y+56,18,statusText(row.status),p.muted);
    }
    if(!s.coverageCount)c.text(54,220,29,"全国路線マスター未取得",p.muted);
    c.text(32,640,19,s.staticRegistry.available?"全国 "+std::to_string(s.staticRegistry.routeCount)+"路線 / 県境を跨ぐ "+std::to_string(s.staticRegistry.crossPrefectureRouteCount)+"路線（各県に計上）":"路線数は県別 / 県境を跨ぐ路線は各県に記載",p.muted);
    sourceLine(c,p,s.nationwideMeta,689,720);
    pagination(c,p,ui.page,(s.coverageCount+11)/12);
  }
  (void)now;
  constexpr const char* labels[]={"全国","滞在地域","お気に入り","取得範囲"};scenerender::tabBar(c,p,labels,ui.view);
}
inline bool touchRailway(const dailydata::Railway& s,RailUi& ui,int x,int y){
  const int tab=scenerender::tabAt(x,y,4);if(tab>=0){ui.view=tab;ui.page=0;ui.selected=-1;return true;}
  const bool region=ui.view==1;
  const int count=ui.view==0?s.nationwideCount:region?s.region.routeCount:ui.view==2?s.favoriteRouteCount:s.coverageCount;
  const int pages=region?static_cast<int>(s.region.pageCount):(count+(ui.view==3?11:4))/(ui.view==3?12:5);
  if(pageTouch(ui.page,x,y,pages)){ui.selected=-1;return true;}
  if(region&&s.region.page!=static_cast<uint32_t>(ui.page))return false;
  if((ui.view==1||ui.view==2)&&Rect{32,148,1216,435}.contains(x,y)){
    const int index=(region?0:ui.page*5)+(y-148)/87;if(index<count){ui.selected=index;return true;}
  }
  if((ui.view==1||ui.view==2)&&ui.selected>=0&&ui.selected<count&&Rect{32,649,300,46}.contains(x,y)){ui.favoriteToggle=true;return true;}
  return false;
}

struct PriceSample {int64_t at=0;double value=0;bool valid=false;};
inline void priceChart(Canvas& c,const Palette& p,Rect r,const PriceSample* points,size_t n,int maximumGapDays,const char* unit) {
  double lo=INFINITY,hi=-INFINITY;int64_t start=0,end=0;
  for(size_t i=0;i<n;++i){if(points[i].at>0){if(!start)start=points[i].at;end=points[i].at;}
    if(points[i].valid&&std::isfinite(points[i].value)){lo=std::min(lo,points[i].value);hi=std::max(hi,points[i].value);}}
  if(!std::isfinite(lo)||!start||end<=start){c.text(r.x+r.w/2,r.y+r.h/2,24,"比較できる履歴なし",p.muted,false,true);return;}
  if(hi<=lo){const double padding=std::max(std::abs(lo)*0.05,1.0);lo-=padding;hi+=padding;}
  const int l=r.x+94,rr=r.x+r.w-28,t=r.y+48,b=r.y+r.h-48;
  c.text(rr,r.y+25,20,unit,p.muted,true);
  c.line({l,t},{rr,t},p.grid,2);c.line({l,(t+b)/2},{rr,(t+b)/2},p.grid,1);c.line({l,b},{rr,b},p.grid,2);
  c.text(l-12,t+8,19,number(hi,1),p.muted,true);c.text(l-12,b+8,19,number(lo,1),p.muted,true);
  Point previous{};int64_t previousAt=0;
  for(size_t i=0;i<n;++i){const auto& item=points[i];if(!item.valid||!std::isfinite(item.value)){previousAt=0;continue;}
    Point at{l+int(double(item.at-start)*(rr-l)/(end-start)),b-int((item.value-lo)/(hi-lo)*(b-t))};
    if(previousAt&&item.at>previousAt&&item.at-previousAt<=maximumGapDays*86400LL)c.line(previous,at,p.accent,5);
    c.circle(at,5,p.accent);previousAt=item.at;previous=at;
  }
  c.text(l,b+29,19,dateText(start),p.muted);c.text(rr,b+29,19,dateText(end),p.muted,true);
}
inline const char* fuelLabel(int id){constexpr const char* labels[]={"レギュラー","ハイオク","軽油","灯油"};return labels[std::clamp(id,0,3)];}
inline std::string fuelValue(const dailydata::FuelProduct* product){
  if(!product||!product->valueValid)return "--";
  return number(product->value,product->product==dailydata::FuelKind::Kerosene?0:1);
}
inline const dailydata::FuelProduct* fuelProduct(const dailydata::FuelProduct* values,size_t count,int id){
  for(size_t i=0;i<count;++i)if(static_cast<int>(values[i].product)==id)return values+i;
  return nullptr;
}
inline constexpr Rect fuelProductsRow{80,110,1120,48},fuelPeriodRow{780,186,420,40};
inline void fuelPrices(Canvas& c,const dailydata::FuelPrices& s,const FuelUi& ui,int64_t now,bool dark){
  const auto p=scenerender::palette(dark);heading(c,p,"燃料価格 / FUEL PRICES","資源エネルギー庁 給油所小売価格調査 / 週次平均",home::Tone::Finance);
  freshness(c,p,s.meta,now);
  const auto* current=fuelProduct(s.products,s.productCount,ui.product);const auto* national=fuelProduct(s.national,s.nationalCount,ui.product);
  if(ui.view==0){
    c.rect(490,186,2,464,p.grid);
    c.text(80,220,25,s.prefectureLabel[0]?s.prefectureLabel:"対象都道府県未確認",p.ink);
    c.text(80,265,22,fuelLabel(ui.product),p.muted);
    c.text(80,338,62,fuelValue(current),p.ink);
    c.text(80,375,22,current&&current->unit[0]?current->unit:"単位未確認",p.muted);
    c.text(80,482,19,"同じ調査週の全国平均",p.muted);
    c.text(80,525,30,fuelValue(national)+(national&&national->unit[0]?std::string(" ")+national->unit:""),p.ink);
    if(current&&national&&current->valueValid&&national->valueValid&&!std::strcmp(current->unit,national->unit)&&
       s.prefectureMeta.periodEndValid&&s.nationalMeta.periodEndValid&&s.prefectureMeta.periodEnd==s.nationalMeta.periodEnd){const double diff=current->value-national->value;c.text(80,565,19,"全国平均との差 "+std::string(diff>=0?"+":"")+number(diff,1)+" "+current->unit,p.accent);}
    c.text(80,627,18,"調査 "+dateText(s.prefectureMeta.periodEnd)+" / 公表 "+dateText(s.prefectureMeta.issuedAt),p.muted);
    if(current&&current->valueValid&&s.historyCount>=2&&int(s.comparisonProduct)==ui.product){const auto& prior=s.history[s.historyCount-2];const auto& last=s.history[s.historyCount-1];
      if(prior.valueValid&&last.valueValid&&last.periodEnd==s.prefectureMeta.periodEnd&&last.periodEnd-prior.periodEnd==7*86400&&prior.value>0){const double delta=last.value-prior.value;c.text(80,418,19,"前週差 "+std::string(delta>=0?"+":"")+number(delta,1)+" "+current->unit+"  /  "+number(delta*100/prior.value,1)+"%",p.accent);}}
    constexpr int windows[]={13,26,52};for(int i=0;i<3;++i){const auto label=std::to_string(windows[i])+"週";button(c,p,scenerender::rowButton(fuelPeriodRow,i,3,8),label.c_str(),ui.period==i);}
    for(int i=0;i<4;++i){const auto* product=fuelProduct(s.products,s.productCount,i);const auto label=std::string(fuelLabel(i))+" "+fuelValue(product);button(c,p,scenerender::rowButton(fuelProductsRow,i,4,8),label.c_str(),ui.product==i);}
    c.text(518,216,24,"週次価格推移",p.ink);
    std::array<PriceSample,dailydata::kFuelHistory> points{};size_t count=0;
    if(int(s.comparisonProduct)==ui.product){const int first=std::max(0,int(s.historyCount)-windows[std::clamp(ui.period,0,2)]);for(int i=first;i<s.historyCount;++i){const auto& row=s.history[i];points[count++]={row.periodEnd,row.value,row.valueValid};}}
    priceChart(c,p,{510,250,710,400},points.data(),count,8,current?current->unit:"");
  }else{
    const char* unit=current&&current->unit[0]?current->unit:national&&national->unit[0]?national->unit:"単位未確認";
    c.text(32,124,24,std::string(fuelLabel(ui.product))+" / 都道府県比較 / "+unit,p.ink);
    for(int i=0;i<4;++i)button(c,p,scenerender::rowButton({650,99,598,44},i,4,8),fuelLabel(i),ui.product==i);
    const int first=std::clamp(ui.page,0,std::max(0,(int(s.comparisonCount)-1)/12))*12;
    if(int(s.comparisonProduct)==ui.product)for(int i=0;i<12&&first+i<s.comparisonCount;++i){const auto& row=s.prefectureComparison[first+i];const int x=32+i/6*612,y=158+i%6*76;
      c.rect(x,y,598,68,!std::strcmp(row.code,s.prefectureCode)?p.grid:p.panel);c.text(x+20,y+43,26,row.label,p.ink);
      c.text(x+578,y+43,29,amount(row.value,row.valueValid,ui.product==int(dailydata::FuelKind::Kerosene)?0:1),row.valueValid?p.ink:p.muted,true);}
    if(!s.comparisonCount||int(s.comparisonProduct)!=ui.product)c.text(54,240,26,"この品目の比較を取得中・未取得",p.muted);
    c.text(32,626,18,"同じ週・同じ品目の都道府県平均 / 個別店舗価格ではありません",p.muted);
    pagination(c,p,ui.page,(s.comparisonCount+11)/12);
  }
  (void)now;const std::string attribution=s.meta.source.attribution[0]?s.meta.source.attribution:"出典未確認";
  std::string sourceStatus=" / ";sourceStatus+=statusText(s.meta.source.status);
  if(s.meta.source.issuedAtValid)sourceStatus+=" / 公表 "+dateText(s.meta.source.issuedAt);else if(s.meta.source.fetchedAt>0)sourceStatus+=" / 取得 "+dateText(s.meta.source.fetchedAt);
  if(ui.view==1){
    const auto url=attribution.find(" https://");
    if(url!=std::string::npos){
      paragraph(c,32,650,17,720,1,attribution.substr(0,url),p.muted);
      paragraph(c,32,685,17,720,1,attribution.substr(url+1)+sourceStatus,p.muted);
    }else paragraph(c,32,650,17,720,2,attribution+sourceStatus,p.muted);
  }else paragraph(c,32,689,17,1200,1,attribution+sourceStatus,p.muted);
  constexpr const char* labels[]={"価格・推移","都道府県比較"};scenerender::tabBar(c,p,labels,ui.view);
}
inline int fuelHomeProductAt(const FuelUi& ui,int column){
  if(column<=0)return std::clamp(ui.product,0,3);
  int remaining=column;
  for(int product=0;product<4;++product){if(product==std::clamp(ui.product,0,3))continue;if(--remaining==0)return product;}
  return -1;
}
inline void fuelHome(Canvas& c,const dailydata::FuelPrices& data,const FuelUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Finance,dark);
  const auto* current=fuelProduct(data.products,data.productCount,ui.product);
  const auto* national=fuelProduct(data.national,data.nationalCount,ui.product);
  home::header(c,data.prefectureLabel[0]?data.prefectureLabel:"対象地域未確認",
      std::string("燃料価格  /  ")+fuelLabel(ui.product)+"  /  "+(data.prefectureMeta.periodEndValid?dateText(data.prefectureMeta.periodEnd)+" 調査":"調査日未確認"));
  home::metric(c,fuelValue(current),current&&current->unit[0]?current->unit:"単位未確認",64,360,600,188);
  bool weekDeltaValid=false;double weekDelta=0;
  if(current&&current->valueValid&&data.historyCount>=2&&int(data.comparisonProduct)==ui.product){
    const auto& prior=data.history[data.historyCount-2];const auto& latest=data.history[data.historyCount-1];
    if(prior.valueValid&&latest.valueValid&&latest.periodEnd==data.prefectureMeta.periodEnd&&latest.periodEnd-prior.periodEnd==7*86400LL){weekDelta=latest.value-prior.value;weekDeltaValid=true;}
  }
  bool nationalDeltaValid=false;double nationalDelta=0;
  if(current&&national&&current->valueValid&&national->valueValid&&!std::strcmp(current->unit,national->unit)&&data.prefectureMeta.periodEndValid&&data.nationalMeta.periodEndValid&&data.prefectureMeta.periodEnd==data.nationalMeta.periodEnd){nationalDelta=current->value-national->value;nationalDeltaValid=true;}
  const auto signedAmount=[](double value,bool valid){return valid?std::string(value>=0?"+":"")+number(value,1)+" 円":"未確認";};
  home::label(c,64,429,280,"前週比  "+signedAmount(weekDelta,weekDeltaValid),24,weekDeltaValid&&weekDelta>0?home::caution:home::muted);
  home::label(c,394,429,290,"全国比  "+signedAmount(nationalDelta,nationalDeltaValid),24,nationalDeltaValid&&nationalDelta>0?home::caution:home::muted);
  constexpr int windows[]={13,26,52};
  c.text(734,179,24,std::to_string(windows[std::clamp(ui.period,0,2)])+"週間の推移",home::muted);
  const size_t first=data.historyCount>size_t(windows[std::clamp(ui.period,0,2)])?data.historyCount-size_t(windows[std::clamp(ui.period,0,2)]):0;
  double lo=INFINITY,hi=-INFINITY;int64_t start=0,end=0;
  for(size_t i=first;i<data.historyCount;++i){const auto& row=data.history[i];if(row.periodEnd>0){if(!start)start=row.periodEnd;end=row.periodEnd;}if(row.valueValid){lo=std::min(lo,row.value);hi=std::max(hi,row.value);}}
  const int left=744,right=1208,top=220,bottom=395;
  if(int(data.comparisonProduct)!=ui.product||!std::isfinite(lo)||!start||end<=start)c.text(744,310,24,"価格推移未取得",home::muted);
  else{
    if(hi<=lo){const double pad=std::max(1.0,std::abs(lo)*.04);lo-=pad;hi+=pad;}
    const double pad=(hi-lo)*.12;lo-=pad;hi+=pad;c.line({left,bottom},{right,bottom},scenerender::palette(dark).grid,1);
    Point previous{};int64_t previousAt=0;
    for(size_t i=first;i<data.historyCount;++i){const auto& row=data.history[i];if(!row.valueValid){previousAt=0;continue;}
      Point point{left+int(double(row.periodEnd-start)*(right-left)/(end-start)),bottom-int((row.value-lo)*(bottom-top)/(hi-lo))};
      if(previousAt&&row.periodEnd>previousAt&&row.periodEnd-previousAt<=8*86400LL)c.line(previous,point,home::caution,4);
      c.circle(point,3,home::caution);previous=point;previousAt=row.periodEnd;
    }
    c.circle(previous,8,home::caution);c.text(left,bottom+32,17,dateText(start),home::muted);c.text(right,bottom+32,17,dateText(end),home::muted,true);
  }
  home::divider(c,505);
  home::column(c,0,4,"全国平均",fuelValue(national)+std::string(" ")+(national&&national->unit[0]?national->unit:"未取得"),{},home::ink);
  for(int column=1;column<4;++column){const int id=fuelHomeProductAt(ui,column);const auto* item=fuelProduct(data.products,data.productCount,id);home::column(c,column,4,fuelLabel(id),fuelValue(item)+std::string(" ")+(item&&item->unit[0]?item->unit:"未取得"),{},home::ink);}
  std::string source=data.meta.source.attribution[0]?data.meta.source.attribution:"出典未確認";source+=" / ";source+=statusText(effectiveStatus(data.meta.source,now));
  if(data.prefectureMeta.periodEndValid)source+=" / 調査 "+dateText(data.prefectureMeta.periodEnd);
  if(data.prefectureMeta.issuedAtValid)source+=" / 公表 "+dateText(data.prefectureMeta.issuedAt);
  home::footer(c,source,notificationVisible);
}
inline int costHomeSeriesAt(const CostUi& ui,int column,size_t count){
  (void)ui;
  return column>=0&&column<3&&column<int(count)?column:-1;
}
inline int costHomeCpiSeriesIndex(const dailydata::CostOfLiving& data){
  for(size_t i=0;i<data.cpiSeriesCount;++i)if(!std::strcmp(data.cpiSeries[i].seriesId,"estat:cpi:2025:overall"))return int(i);
  return -1;
}
inline int railHomeRouteAt(const dailydata::Railway& d,const RailUi& ui,int column){
  if(column<0||column>=3)return -1;
  const int count=ui.view==1?d.region.routeCount:ui.view==2?d.favoriteRouteCount:d.nationwideCount;
  const int main=count?std::clamp(ui.selected<0?0:ui.selected,0,count-1):-1;
  int nth=0;for(int i=0;i<count;++i){if(i==main)continue;if(nth++==column)return i;}
  return -1;
}
inline void railwayHome(Canvas& c,const dailydata::Railway& d,const RailUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Green,dark);const bool region=ui.view==1,favorite=ui.view==2;
  const auto* routes=region?d.region.routes:favorite?d.favoriteRoutes:nullptr;
  const int count=region?d.region.routeCount:favorite?d.favoriteRouteCount:d.nationwideCount;
  const int selected=count?std::clamp(ui.selected,0,count-1):0;const dailydata::RailEvent* e=nullptr;const char* name="路線名未確認";
  if(region&&count){name=routes[selected].routeName;if(routes[selected].eventValid)e=&routes[selected].event;}
  else if(favorite&&count){name=routes[selected].routeName;if(routes[selected].eventValid)e=&routes[selected].event;}
  else if(!region&&!favorite&&count){e=&d.nationwide[selected];name=e->routeName;}
  home::header(c,region?(d.region.label[0]?d.region.label:"滞在地域未確認"):favorite?"お気に入り路線":"全国の鉄道運行",e?"鉄道運行情報":"鉄道運行  /  報告なし / 状態未確認");
  home::label(c,64,276,620,name,68,home::ink);home::label(c,64,378,620,e?(e->kind==dailydata::RailKind::Suspended?"運転見合わせ":railKind(e->kind)):"運行状態未確認",54,e?railColor(e->kind):home::muted);
  home::label(c,64,432,620,e?(e->section[0]?e->section:e->summary):"未掲載路線の運行状態は未確認",25);
  home::label(c,64,473,620,e&&e->issuedAtValid?timeText(e->issuedAt)+" 発表":"発表時刻未確認",22);
  // Front elevation, with a separate pair of lights below the windows.
  const auto rounded=[&](int x,int y,int w,int h,int r,Color color) {
    c.rect(x+r,y,w-2*r,h,color);
    c.rect(x,y+r,w,h-2*r,color);
    for(int cx:{x+r,x+w-r})for(int cy:{y+r,y+h-r})c.circle({cx,cy},r,color);
  };
  for(int i=0;i<23;++i) {
    const double a=(150+i*270./22)*.01745329252;
    c.circle({951+int(std::cos(a)*183),292+int(std::sin(a)*183)},i%6?4:7,
             i%6?rgb(0x639886):home::normal);
  }
  const auto rail=rgb(0x84afa5);
  c.line({867,397},{810,465},rail,6);c.line({1035,397},{1092,465},rail,6);
  c.line({849,424},{1053,424},rail,5);c.line({828,449},{1074,449},rail,5);
  rounded(867,355,168,52,16,rgb(0x739da0));
  rounded(830,168,242,213,46,rgb(0xc1dede));
  rounded(843,181,216,181,34,rgb(0x1b353b));
  rounded(919,193,64,9,4,rgb(0xc3db8d));
  for(int x:{855,958})rounded(x,218,89,84,12,rgb(0x6e949c));
  for(int x:{879,1023}) {
    c.circle({x,329},22,rgb(0x565840));
    c.circle({x,329},12,rgb(0xffedaf));
  }
  c.rect(833,353,236,19,rgb(0xb4d878));
  if(count>1)home::divider(c);
  for(int col=0;col<3;++col){const int idx=railHomeRouteAt(d,ui,col);if(idx<0)continue;const dailydata::RailEvent* item=nullptr;const char* label="路線名未確認";
    if(region&&idx>=0){const auto&r=d.region.routes[idx];label=r.routeName;if(r.eventValid)item=&r.event;}
    else if(favorite&&idx>=0){const auto&r=d.favoriteRoutes[idx];label=r.routeName;if(r.eventValid)item=&r.event;}
    else if(!region&&!favorite&&idx>=0){item=&d.nationwide[idx];label=item->routeName;}
    home::column(c,col,3,label,item?railKind(item->kind):"運行状態未確認",item&&item->issuedAtValid?timeText(item->issuedAt)+" 発表":"報告なし",item?railColor(item->kind):home::muted);
  }
  const auto& meta=region?d.region.meta:favorite?d.favoritesMeta:d.nationwideMeta;
  home::footer(c,std::string(meta.attribution[0]?meta.attribution:"出典未確認")+" / "+statusText(effectiveStatus(meta,now)),notificationVisible);
}
inline void outdoorHome(Canvas& c,const dailydata::OutdoorConditions& d,const OutdoorUi&,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Sky,dark);const auto& w=d.weather;const auto& p=w.current;
  home::header(c,w.meta.attribution[0]?"屋外環境":"地点未確認","現在の天候  /  外気・暑さ指数・紫外線");
  home::metric(c,amount(p.temperatureC,w.currentValid&&p.temperatureValid),"°C",64,365,570,208);
  home::label(c,64,432,570,"体感温度  "+amount(p.apparentTemperatureC,p.apparentTemperatureValid)+" °C",24);
  home::label(c,64,473,570,"相対湿度  "+amount(p.humidityPct,p.humidityValid,0)+" %",24);
  c.text(744,179,24,"24時間の体感温度（°C）",home::ink);double lo=INFINITY,hi=-INFINITY;
  for(size_t i=0;i<w.hourCount;++i)if(w.hourly[i].apparentTemperatureValid){lo=std::min(lo,w.hourly[i].apparentTemperatureC);hi=std::max(hi,w.hourly[i].apparentTemperatureC);}
  if(!std::isfinite(lo)||w.hourCount<2)home::label(c,744,312,464,"予報データ未取得",26);
  else{
    const double step=std::max(1.0,std::ceil((hi-lo)/3));
    lo=std::floor(lo/step)*step;
    hi=std::max(lo+2*step,std::ceil(hi/step)*step);
    for(double tick=lo;tick<=hi;tick+=step){
      const int y=395-int((tick-lo)*175/(hi-lo));
      c.alphaRect(744,y,464,1,home::muted,55);
      c.text(731,y+7,20,number(tick,0),home::muted,true);
    }
    const int64_t first=w.hourly[0].time,last=w.hourly[w.hourCount-1].time;Point prev{};int64_t previous=0;
    for(size_t i=0;i<w.hourCount;++i){const auto& q=w.hourly[i];if(!q.apparentTemperatureValid){previous=0;continue;}Point at{744+int(double(q.time-first)*464/std::max<int64_t>(1,last-first)),395-int((q.apparentTemperatureC-lo)*175/(hi-lo))};if(previous&&q.time>previous&&q.time-previous<=10800)c.line(prev,at,home::info,4);c.circle(at,3,home::info);prev=at;previous=q.time;}c.circle(prev,8,home::info);}
  home::divider(c);home::column(c,0,3,"風・突風",p.windValid?number(p.windKmh,1)+" km/h":"未確認",p.windGustValid?"突風 "+number(p.windGustKmh,1)+" km/h":"突風 未確認",home::info);
  home::column(c,1,3,"降水・紫外線",p.precipitationValid?number(p.precipitationPct,0)+"%":"未確認",p.uvIndexValid?"UV "+number(p.uvIndex,1):"UV 未確認",home::caution);
  const auto& b=d.wbgtObserved;const bool valid=b.valueValid&&b.meta.observedAtValid&&scenerender::within(now,b.meta.observedAt,21600);
  const std::string alert=d.alert.status==dailydata::Status::Fresh&&d.alert.validUntilValid&&d.alert.validUntil>=now?std::string(d.alert.level)+" / "+d.alert.area:"公式警報情報未確認";
  home::column(c,2,3,"暑さ指数 WBGT",valid?number(b.value,1)+" °C":"未確認",alert,valid?wbgtColor(b.value):home::muted);
  home::footer(c,std::string(w.meta.attribution[0]?w.meta.attribution:"気象データ出典未確認")+" / "+statusText(effectiveStatus(w.meta,now)),notificationVisible);
}
inline void costHome(Canvas& c,const dailydata::CostOfLiving& d,const CostUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  home::background(c,home::Tone::Finance,dark);
  const int cpiIndex=costHomeCpiSeriesIndex(d);const dailydata::PricePoint* p=cpiIndex>=0?&d.cpiSeries[cpiIndex]:nullptr;
  home::header(c,p&&p->geographyLabel[0]?p->geographyLabel:"生活物価",p?"消費者物価指数  /  総合  /  "+dateText(p->periodEnd):"消費者物価指数 総合 / 未取得");
  home::metric(c,p?amount(p->value,p->valueValid):"--",p?p->unit:"指数未取得",64,365,570,190);
  home::label(c,64,432,560,p?std::string("前年比  ")+(p->yearOverYearValid?number(p->yearOverYearPct,1)+"%":"未確認"):"CPIデータ未取得",24);
  const auto* history=d.cpiHistory;const size_t hCount=d.cpiHistoryCount;
  const bool matching=p&&d.cpiSelectedSeriesValid&&!std::strcmp(d.cpiSelectedSeriesId,p->seriesId);
  std::array<PriceSample,dailydata::kSelectedCostHistory> points{};size_t used=0;if(matching)for(size_t i=0;i<hCount&&i<points.size();++i)points[used++]={history[i].periodEnd,history[i].value,history[i].valueValid};
  c.text(744,179,24,"総合指数の推移",home::muted);double lo=INFINITY,hi=-INFINITY;int64_t start=0,end=0;
  for(size_t i=0;i<used;++i){if(points[i].at>0){if(!start)start=points[i].at;end=points[i].at;}if(points[i].valid){lo=std::min(lo,points[i].value);hi=std::max(hi,points[i].value);}}
  if(!std::isfinite(lo)||end<=start)home::label(c,744,312,464,"推移データ未取得",26);
  else{if(hi<=lo){lo-=1;hi+=1;}const double pad=(hi-lo)*.12;lo-=pad;hi+=pad;Point prev{};int64_t prevAt=0;for(size_t i=0;i<used;++i){if(!points[i].valid){prevAt=0;continue;}Point at{744+int(double(points[i].at-start)*464/(end-start)),395-int((points[i].value-lo)*175/(hi-lo))};if(prevAt&&points[i].at-prevAt<=32*86400LL)c.line(prev,at,home::caution,4);c.circle(at,3,home::caution);prev=at;prevAt=points[i].at;}c.circle(prev,8,home::caution);}
  home::divider(c);for(int col=0;col<3;++col){const int idx=costHomeSeriesAt(ui,col,d.cardCount);if(idx<0)continue;const auto& item=d.cards[idx];home::column(c,col,3,item.itemLabel,amount(item.value,item.valueValid),item.unit,home::ink);}
  const auto state=p?effectiveStatus(p->meta,now):effectiveStatus(d.meta.source,now);
  const char* cpiSourceName=p&&p->meta.attribution[0]?p->meta.attribution:"e-Stat / 総務省統計局";
  const char* retailSourceName=d.cardCount&&d.cards[0].meta.attribution[0]?d.cards[0].meta.attribution:"農林水産省 卸売統計";
  const std::string priceSource=d.cardCount&&std::strcmp(cpiSourceName,retailSourceName)?std::string("  ・  ")+retailSourceName:"";
  home::footer(c,std::string(cpiSourceName)+" / "+(p?statusText(state):"CPI未取得")+priceSource,notificationVisible);
}
inline bool touchFuel(FuelUi& ui,int x,int y,int comparisonCount=47){
  if(const int tab=scenerender::tabAt(x,y,2);tab>=0){ui.view=tab;ui.page=0;return true;}
  if(ui.view==0){const int product=scenerender::rowButtonAt(fuelProductsRow,x,y,4,8);if(product>=0){ui.product=product;return true;}}
  if(ui.view==0){const int period=scenerender::rowButtonAt(fuelPeriodRow,x,y,3,8);if(period>=0){ui.period=period;return true;}}
  if(ui.view==1){const int product=scenerender::rowButtonAt({650,99,598,44},x,y,4,8);if(product>=0){ui.product=product;ui.page=0;return true;}}
  return ui.view==1&&pageTouch(ui.page,x,y,(comparisonCount+11)/12);
}

inline const char* frequencyLabel(dailydata::Frequency frequency){
  switch(frequency){case dailydata::Frequency::Daily:return "日次";case dailydata::Frequency::Weekly:return "週次";case dailydata::Frequency::Monthly:return "月次";}
  return "";
}
inline bool cpiSource(const dailydata::SourceMeta& meta){
  return std::strstr(meta.sourceId,"estat")||std::strstr(meta.attribution,"e-Stat")||std::strstr(meta.attribution,"総務省統計局");
}
inline const char* cpiTabLabel(const dailydata::PricePoint& point){
  const char* id=point.seriesId;
  if(!std::strcmp(id,"estat:cpi:2025:overall"))return "総合";
  if(!std::strcmp(id,"estat:cpi:2025:excluding-fresh-food"))return "生鮮食品除く";
  if(!std::strcmp(id,"estat:cpi:2025:food"))return "食料";
  if(!std::strcmp(id,"estat:cpi:2025:rice"))return "米類";
  if(!std::strcmp(id,"estat:cpi:2025:utilities-water"))return "光熱・水道";
  if(!std::strcmp(id,"estat:cpi:2025:excluding-fresh-food-energy"))return "生鮮・エネ除く";
  return point.itemLabel;
}
inline const char* costListStatus(const dailydata::CostOfLiving& data,int64_t now){
  if(data.cardCount==0)return "価格データ未取得";
  bool allFresh=true;
  bool stale=false;
  for(size_t i=0;i<data.cardCount;++i){
    const auto state=effectiveStatus(data.cards[i].meta,now);
    if(state!=dailydata::Status::Fresh)allFresh=false;
    if(state==dailydata::Status::Stale)stale=true;
  }
  if(allFresh)return "全件最新";
  return stale?"旧情報あり":"要確認";
}
inline void cost(Canvas& c,const dailydata::CostOfLiving& s,const CostUi& ui,int64_t now,bool dark){
  const auto p=scenerender::palette(dark);heading(c,p,"生活物価 / COST OF LIVING","公式統計 / 価格・調査地域・公表時点",home::Tone::Finance);
  const int cpiSelected=std::clamp(ui.selected,0,std::max(0,int(s.cpiSeriesCount)-1));
  const int cardSelected=std::clamp(ui.selected,0,std::max(0,int(s.cardCount)-1));
  const dailydata::SourceMeta* activeMeta=nullptr;
  if(ui.view==2&&s.cpiSeriesCount){
    activeMeta=&s.cpiSeries[cpiSelected].meta;
  }else if(ui.view==2)c.text(1240,86,20,"CPI未取得",p.muted,true);
  else if(ui.view!=0&&s.cardCount){
    activeMeta=&s.cards[cardSelected].meta;
    if(ui.view==1&&s.selectedSeries.definitionValid&&!std::strcmp(s.selectedSeries.definition.seriesId,s.cards[cardSelected].seriesId))
      activeMeta=&s.selectedSeries.definition.meta;
  }else if(ui.view!=0&&!cpiSource(s.meta.source))activeMeta=&s.meta.source;
  if(activeMeta){const auto state=activeMeta->expiresAtValid&&now>activeMeta->expiresAt?dailydata::Status::Stale:activeMeta->status;
    c.text(1240,86,20,statusText(state),state==dailydata::Status::Fresh?p.accent:p.muted,true);}
  else if(ui.view==0){
    const auto* state=costListStatus(s,now);
    c.text(1240,86,20,state,std::strcmp(state,"全件最新")==0?p.accent:p.muted,true);
  }
  if(ui.view==0){
    for(size_t i=0;i<s.cardCount;++i){const auto& item=s.cards[i];int x=32+int(i%3)*408,y=125+int(i/3)*257;
      const auto state=effectiveStatus(item.meta,now);
      c.alphaRect(x,y,400,245,rgb(0x08121d),67);c.rect(x,y+18,3,209,int(i)==cardSelected?p.accent:p.grid);
      paragraph(c,x+22,y+35,25,360,1,item.itemLabel,p.ink);
      c.text(x+375,y+117,40,amount(item.value,item.valueValid),p.ink,true);
      c.text(x+22,y+150,21,item.unit,p.muted);
      paragraph(c,x+22,y+182,19,355,1,item.geographyLabel,p.muted);
      c.text(x+22,y+210,18,dateText(item.periodEnd)+" "+frequencyLabel(item.frequency),p.muted);
      c.text(x+375,y+230,17,statusText(state),state==dailydata::Status::Fresh?p.accent:p.muted,true);
    }
    if(!s.cardCount)c.text(80,220,34,"生活物価データ未取得",p.muted);
    c.text(32,664,18,"公的代表統計 / 店舗ごとの販売価格ではありません",p.muted);
  }else{
    const bool cpi=ui.view==2;
    const auto* items=cpi?s.cpiSeries:s.cards;const int count=cpi?s.cpiSeriesCount:s.cardCount;
    const int selected=std::clamp(ui.selected,0,std::max(0,count-1));const auto* chosen=count?&items[selected]:nullptr;
    const Rect seriesRow{32,118,1216,52};
    for(int i=0;i<count;++i)button(c,p,scenerender::rowButton(seriesRow,i,count),cpi?cpiTabLabel(items[i]):items[i].itemLabel,i==selected);
    if(chosen){
      const bool yoy=cpi&&ui.cpiMetric==1;
      const auto fittedTitle=scenerender::fitText(chosen->itemLabel,420,36,22,20);
      c.text(80,220,fittedTitle.size,fittedTitle.value,p.ink);
      if(cpi){button(c,p,scenerender::rowButton({80,249,264,42},0,2,8),"指数",!yoy);button(c,p,scenerender::rowButton({80,249,264,42},1,2,8),"前年比",yoy);}
      const double currentValue=yoy?chosen->yearOverYearPct:chosen->value;
      const bool currentValid=yoy?chosen->yearOverYearValid:chosen->valueValid;
      const auto valueText=amount(currentValue,currentValid);
      const auto fittedValue=scenerender::fitText(valueText,360,54,30,8);
      const int valueY=cpi?367:316;
      c.text(80,valueY,fittedValue.size,fittedValue.value,p.ink);
      const int valueWidth=aa::SmoothFont::measureScaled(fittedValue.value,fittedValue.size,aa::SmoothFont::kUiSize).advance;
      home::label(c,88+valueWidth,valueY,424-valueWidth,yoy?"%":chosen->unit,23,p.muted);
      c.rect(524,186,2,464,p.grid);
      home::label(c,80,445,425,std::string("調査地域  ")+chosen->geographyLabel,25,p.ink);

      home::label(c,80,502,425,"調査時点  "+dateText(chosen->periodEnd)+" / "+frequencyLabel(chosen->frequency),24,p.ink);
      std::string method=chosen->surveyMethod;
      if(chosen->baseYearValid)method+=" / "+std::to_string(chosen->baseYear)+" 年基準";
      paragraph(c,80,558,19,425,3,method,p.muted);
      const auto* raw=cpi?s.cpiHistory:s.selectedSeries.points;const int n=cpi?s.cpiHistoryCount:s.selectedSeries.count;
      std::array<PriceSample,dailydata::kSelectedCostHistory> points{};size_t samples=0;
      const bool weekly=chosen->frequency==dailydata::Frequency::Weekly,daily=chosen->frequency==dailydata::Frequency::Daily;
      constexpr int dailyWindows[]={7,14,30},weeklyWindows[]={13,26,52},monthlyWindows[]={12,24};
      const int* windows=daily?dailyWindows:weekly?weeklyWindows:monthlyWindows;
      const int options=daily||weekly?3:2;const int period=std::clamp(ui.period,0,options-1),window=windows[period];
      const Rect periods{780,186,420,42};
      for(int i=0;i<options;++i){const auto label=std::to_string(windows[i])+(daily?"日":weekly?"週":"か月");button(c,p,scenerender::rowButton(periods,i,options,8),label.c_str(),period==i);}
      const bool matching=cpi?s.cpiSelectedSeriesValid&&!std::strcmp(s.cpiSelectedSeriesId,chosen->seriesId):s.selectedSeries.definitionValid&&!std::strcmp(s.selectedSeries.definition.seriesId,chosen->seriesId);
      if(matching)for(int i=0;i<n;++i){const bool valid=yoy?raw[i].yearOverYearValid:raw[i].valueValid;points[samples++]={raw[i].periodEnd,yoy?raw[i].yearOverYearPct:raw[i].value,valid};}
      size_t first=samples>size_t(window)?samples-window:0;
      priceChart(c,p,Rect{540,250,680,400},points.data()+first,samples-first,daily?1:weekly?8:32,yoy?"%":chosen->unit);
    }else c.text(80,275,32,cpi?"CPI未取得":"価格系列未取得",p.muted);
  }
  if(ui.view==2){
    if(s.cpiSeriesCount){
      const auto& meta=s.cpiSeries[cpiSelected].meta;
      const auto state=meta.expiresAtValid&&now>meta.expiresAt?dailydata::Status::Stale:meta.status;
      std::string text=meta.attribution[0]?meta.attribution:"出典未確認";
      text+=" / ";text+=statusText(state);
      if(meta.issuedAtValid)text+=" / 公表 "+dateText(meta.issuedAt);
      else if(meta.fetchedAt>0)text+=" / 取得 "+dateText(meta.fetchedAt);
      paragraph(c,32,689,17,1200,1,text,p.muted);
    }else paragraph(c,32,689,17,1200,1,"CPIデータ未取得 / 出典・公表日未確認",p.muted);
  }else if(activeMeta)sourceLine(c,p,*activeMeta,689,1200,now);
  else paragraph(c,32,689,17,1200,1,"価格データ未取得 / 出典・公表日未確認",p.muted);
  constexpr const char* labels[]={"品目一覧","価格推移","CPI"};scenerender::tabBar(c,p,labels,ui.view);
}
inline bool touchCost(const dailydata::CostOfLiving& s,CostUi& ui,int x,int y){
  if(const int tab=scenerender::tabAt(x,y,3);tab>=0){ui.view=tab;ui.selected=0;return true;}
  if(ui.view==2){const int metric=scenerender::rowButtonAt({80,249,264,42},x,y,2,8);if(metric>=0){ui.cpiMetric=metric;return true;}}
  if(ui.view==0){
    for(int row=0;row<2;++row)for(int column=0;column<3;++column){
      const int index=row*3+column;
      if(index<s.cardCount&&Rect{32+column*408,125+row*257,400,245}.contains(x,y)){ui.selected=index;ui.view=1;return true;}
    }
  }
  if(ui.view!=0){const int count=ui.view==2?s.cpiSeriesCount:s.cardCount;const int selected=scenerender::rowButtonAt({32,118,1216,52},x,y,count);if(selected>=0){ui.selected=selected;return true;}}
  if(ui.view!=0){const int options=ui.view==2&&s.cpiSeriesCount?2:3;const int period=scenerender::rowButtonAt({780,186,420,42},x,y,options,8);if(period>=0){ui.period=period;return true;}}
  return false;
}

inline const char* wbgtLabel(double value){return value>=31?"危険":value>=28?"厳重警戒":value>=25?"警戒":"注意";}
inline Color wbgtColor(double value){return rgb(value>=31?0xffa58f:value>=28?0xe7a567:value>=25?0xe2bd67:0x73e2bf);}
inline void outdoor(Canvas& c,const dailydata::OutdoorConditions& s,const OutdoorUi& ui,int64_t now,bool dark){
  const auto p=scenerender::palette(dark);heading(c,p,"外出環境 / OUTDOOR CONDITIONS","屋外モデル・暑さ指数・紫外線・風",home::Tone::Sky);
  freshness(c,p,s.meta,now);
  const auto& current=s.weather.current;
  const auto& wbgt=s.wbgtObserved;const bool valid=wbgt.valueValid&&wbgt.meta.observedAtValid&&scenerender::within(now,wbgt.meta.observedAt,21600);
  const auto apparent=amount(current.apparentTemperatureC,current.apparentTemperatureValid)+"°";
  const auto uv=amount(current.uvIndex,current.uvIndexValid);
  const auto heat=amount(wbgt.value,valid);
  const bool showUv=ui.metric==1,showHeat=ui.metric==2,showHumidity=ui.metric==3;
  c.text(48,156,22,showUv?"紫外線  /  UV":showHeat?"暑さ指数  /  WBGT":showHumidity?"相対湿度":"体感温度",p.muted);
  c.text(48,234,76,showUv?uv:showHeat?heat:showHumidity?amount(current.humidityPct,current.humidityValid,0)+"%":apparent,showHeat&&valid?wbgtColor(wbgt.value):p.ink);
  c.text(48,279,23,"外気温  "+amount(current.temperatureC,s.weather.currentValid&&current.temperatureValid)+"°",p.ink);
  c.text(48,316,21,showHumidity?"体感温度  "+apparent:"湿度  "+amount(current.humidityPct,current.humidityValid,0)+"%",p.muted);
  c.text(48,350,21,"風速  "+amount(current.windKmh,current.windValid)+" km/h",p.muted);
  c.text(48,380,19,"突風 "+amount(current.windGustKmh,current.windGustValid)+" km/h / 降水 "+amount(current.precipitationPct,current.precipitationValid,0)+"%",p.muted);
  c.rect(440,126,2,510,p.grid);
  c.text(48,438,21,showHeat?"体感温度":"暑さ指数  /  WBGT",p.muted);
  c.text(48,492,44,showHeat?apparent:heat,!showHeat&&valid?wbgtColor(wbgt.value):p.muted);
  c.text(410,showHeat?156:492,20,valid?(now-wbgt.meta.observedAt>7200?"旧情報":wbgtLabel(wbgt.value)):statusText(s.wbgtMeta.status),p.ink,true);
  paragraph(c,48,534,20,360,1,wbgt.location[0]?wbgt.location:"地点未確認",p.muted);
  if(valid)c.text(48,574,18,timeText(wbgt.meta.observedAt)+" / 距離 "+amount(wbgt.distanceKm,wbgt.distanceValid)+" km",p.muted);
  c.text(48,628,20,showUv?"体感 "+apparent:"UV  "+uv,p.ink);
  const time_t jst=static_cast<time_t>(now+9*3600);struct tm local{};char today[11]{};
  if(gmtime_r(&jst,&local))strftime(today,sizeof today,"%Y-%m-%d",&local);
  const dailydata::OutdoorWeather::DailyUv* uvMax=nullptr;
  for(size_t i=0;i<s.weather.dailyUvMaxCount;++i)if(!std::strcmp(s.weather.dailyUvMax[i].date,today)){uvMax=&s.weather.dailyUvMax[i];break;}
  c.text(190,628,18,"UV 今日の最大予報 "+(uvMax?amount(uvMax->uvIndexMax,uvMax->uvIndexMaxValid):"--"),p.ink);
  constexpr const char* chartLabels[]={"体感温度","紫外線 / UV","WBGT予報","相対湿度"};
  c.text(478,155,26,showHumidity?"相対湿度（%）":chartLabels[std::clamp(ui.metric,0,3)],p.ink);
  std::array<scenerender::ChartPoint,24> points{};size_t count=0;float lo=0,hi=ui.metric==1?10:ui.metric==3?100:40;
  if(ui.metric==2){for(size_t i=0;i<s.wbgtForecastCount;++i){const auto& item=s.wbgtForecast[i];points[count++]={item.time,float(item.value),item.valueValid,true};}}
  else for(size_t i=0;i<s.weather.hourCount;++i){const auto& item=s.weather.hourly[i];const auto value=ui.metric==3?item.humidityPct:ui.metric==0?item.apparentTemperatureC:item.uvIndex;const bool present=ui.metric==3?item.humidityValid:ui.metric==0?item.apparentTemperatureValid:item.uvIndexValid;points[count++]={item.time,float(value),present,item.time>now};if(present&&ui.metric!=3){lo=std::min(lo,float(value));hi=std::max(hi,float(value));}}
  chart(c,p,{470,182,774,454},points.data(),count,now,lo,hi,p.accent);
  if(s.alert.status==dailydata::Status::Fresh&&s.alert.validUntilValid&&s.alert.validUntil>=now)
    paragraph(c,32,673,18,1200,1,std::string(s.alert.level)+" / "+s.alert.area,p.accent);
  else paragraph(c,32,673,18,1200,1,"環境省 WBGT / Open-Meteo モデル / 公式警戒情報 "+std::string(statusText(s.alert.status)),p.muted);
  scenerender::tabBar(c,p,chartLabels,ui.metric);
}
inline bool touchOutdoor(OutdoorUi& ui,int x,int y){const int tab=scenerender::tabAt(x,y,4);if(tab<0)return false;ui.metric=tab;return true;}

} // namespace pixovue::daily_render
