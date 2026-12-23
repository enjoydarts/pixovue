#pragma once

#include "DailyData.hpp"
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
struct CostUi { int view=0,selected=0,period=2,cpiMetric=0; };
struct OutdoorUi { int metric=0; };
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
  return rgb(kind==K::Suspended||kind==K::Cancelled?0xef7370:kind==K::Delay||kind==K::PartialService?0xe2ba6b:0x73e2bf);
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
inline void sourceLine(Canvas& c,const Palette& p,const dailydata::SourceMeta& meta,int y=689,int width=1200) {
  std::string text=meta.attribution[0]?meta.attribution:"出典未確認";
  text+=" / ";text+=statusText(meta.status);
  if(meta.issuedAtValid)text+=" / 発表 "+timeText(meta.issuedAt);
  else if(meta.fetchedAt>0)text+=" / 取得 "+timeText(meta.fetchedAt);
  paragraph(c,32,y,17,width,1,text,p.muted);
}
inline void railMap(Canvas& c,const Palette& p,const dailydata::Railway& s) {
  const disaster_map::Rect map{32,130,480,500};
  disaster_map::Viewport viewport;viewport.bounds={20,122,46,154};
  disaster_map::renderBase(c,viewport,map);
  c.rect(512,130,210,500,p.panel);
  c.text(524,151,16,"地域 / 取得済・路線数",p.muted);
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
    c.circle({531,y+1},10,marker);c.text(531,y+5,14,std::to_string(index+1),rgb(0x10222e),false,true);
    c.text(551,y+7,20,region.name,p.ink);
    c.text(551,y+27,17,(liveKnown?std::to_string(live):"--")+std::string(" / ")+(known?std::to_string(routes):"--"),p.muted);
    ++index;
  }
  c.text(map.x+12,map.y+map.h-10,16,"JMA/GSI 地図 / N02 路線マスター",p.muted);
}
inline void railway(Canvas& c,const dailydata::Railway& s,const RailUi& ui,int64_t now,bool dark) {
  const auto p=scenerender::palette(dark);
  heading(c,p,"全国鉄道 / RAILWAY MONITOR","公式運行発表・現在地域・お気に入り路線");
  freshness(c,p,s.meta,now);
  if(ui.view==0){
    if(s.staticRegistry.available)c.text(32,119,19,"路線マスター "+std::to_string(s.staticRegistry.routeCount)+"路線 / "+s.staticRegistry.baseDate,p.muted);
    railMap(c,p,s);
    c.text(746,121,26,"全国の受信報告",p.ink);
    c.rect(746,130,502,500,p.panel);
    const int first=std::clamp(ui.page,0,std::max(0,(int(s.nationwideCount)-1)/5))*5;
    for(int i=0;i<5&&first+i<s.nationwideCount;++i){const auto& e=s.nationwide[first+i];const int y=155+i*89;
      c.rect(762,y,5,70,railColor(e.kind));
      c.text(778,y+23,20,railKind(e.kind),railColor(e.kind));
      c.text(1230,y+23,16,e.issuedAtValid?timeText(e.issuedAt):"時刻未確認",p.muted,true);
      paragraph(c,778,y+48,24,445,1,e.routeName,p.ink);
      paragraph(c,778,y+71,18,445,1,e.section[0]?e.section:e.summary,p.muted);
    }
    if(!s.nationwideCount){c.text(770,210,28,"全国運行情報",p.ink);c.text(770,252,25,statusText(s.nationwideMeta.status),p.muted);c.text(770,290,19,"未掲載路線の運行状態は未確認",p.muted);}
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
      c.rect(x,y,598,70,p.panel);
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
  c.rect(r.x,r.y,r.w,r.h,p.panel);
  double lo=INFINITY,hi=-INFINITY;int64_t start=0,end=0;
  for(size_t i=0;i<n;++i){if(points[i].at>0){if(!start)start=points[i].at;end=points[i].at;}
    if(points[i].valid&&std::isfinite(points[i].value)){lo=std::min(lo,points[i].value);hi=std::max(hi,points[i].value);}}
  if(!std::isfinite(lo)||!start||end<=start){c.text(r.x+r.w/2,r.y+r.h/2,24,"比較できる履歴なし",p.muted,false,true);return;}
  if(hi<=lo){const double padding=std::max(std::abs(lo)*0.05,1.0);lo-=padding;hi+=padding;}
  const int l=r.x+88,rr=r.x+r.w-25,t=r.y+40,b=r.y+r.h-41;
  c.text(rr,r.y+24,16,unit,p.muted,true);
  c.line({l,t},{rr,t},p.grid,1);c.line({l,b},{rr,b},p.grid,1);
  c.text(l-10,t+7,17,number(hi,1),p.muted,true);c.text(l-10,b+6,17,number(lo,1),p.muted,true);
  Point previous{};int64_t previousAt=0;
  for(size_t i=0;i<n;++i){const auto& item=points[i];if(!item.valid||!std::isfinite(item.value)){previousAt=0;continue;}
    Point at{l+int(double(item.at-start)*(rr-l)/(end-start)),b-int((item.value-lo)/(hi-lo)*(b-t))};
    if(previousAt&&item.at>previousAt&&item.at-previousAt<=maximumGapDays*86400LL)c.line(previous,at,p.accent,4);
    c.circle(at,3,p.accent);previousAt=item.at;previous=at;
  }
  c.text(l,b+26,17,dateText(start),p.muted);c.text(rr,b+26,17,dateText(end),p.muted,true);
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
inline void fuelPrices(Canvas& c,const dailydata::FuelPrices& s,const FuelUi& ui,int64_t now,bool dark){
  const auto p=scenerender::palette(dark);heading(c,p,"燃料価格 / FUEL PRICES","資源エネルギー庁 給油所小売価格調査 / 週次平均");
  freshness(c,p,s.meta,now);
  const auto* current=fuelProduct(s.products,s.productCount,ui.product);const auto* national=fuelProduct(s.national,s.nationalCount,ui.product);
  if(ui.view==0){
    c.text(80,142,29,s.prefectureLabel[0]?s.prefectureLabel:"対象都道府県未確認",p.ink);
    c.text(80,270,112,fuelValue(current),p.ink);
    c.text(500,270,32,current&&current->unit[0]?current->unit:"単位未確認",p.muted);
    c.text(680,145,27,"全国平均",p.muted);
    c.text(680,206,48,fuelValue(national),p.ink);
    if(national&&national->unit[0])c.text(900,206,24,national->unit,p.muted);
    if(current&&national&&current->valueValid&&national->valueValid&&!std::strcmp(current->unit,national->unit)&&
       s.prefectureMeta.periodEndValid&&s.nationalMeta.periodEndValid&&s.prefectureMeta.periodEnd==s.nationalMeta.periodEnd){const double diff=current->value-national->value;c.text(680,254,24,"全国平均との差 "+std::string(diff>=0?"+":"")+number(diff,1)+" "+current->unit,p.accent);}
    c.text(80,306,20,"調査 "+dateText(s.prefectureMeta.periodEnd)+" / 公表 "+dateText(s.prefectureMeta.issuedAt),p.muted);
    if(current&&current->valueValid&&s.historyCount>=2&&int(s.comparisonProduct)==ui.product){const auto& prior=s.history[s.historyCount-2];const auto& last=s.history[s.historyCount-1];
      if(prior.valueValid&&last.valueValid&&last.periodEnd==s.prefectureMeta.periodEnd&&last.periodEnd-prior.periodEnd==7*86400&&prior.value>0){const double delta=last.value-prior.value;c.text(680,306,20,"前週差 "+std::string(delta>=0?"+":"")+number(delta,1)+" / "+number(delta*100/prior.value,1)+"%",p.accent);}}
    for(int i=0;i<4;++i){const auto* product=fuelProduct(s.products,s.productCount,i);const auto label=std::string(fuelLabel(i))+" "+fuelValue(product);button(c,p,scenerender::rowButton({80,331,1120,55},i,4,10),label.c_str(),ui.product==i);}
    constexpr int windows[]={13,26,52};const Rect periods{780,397,420,40};for(int i=0;i<3;++i){const auto label=std::to_string(windows[i])+"週";button(c,p,scenerender::rowButton(periods,i,3,8),label.c_str(),ui.period==i);}
    c.text(80,426,26,"週次価格推移",p.ink);
    std::array<PriceSample,dailydata::kFuelHistory> points{};size_t count=0;
    if(int(s.comparisonProduct)==ui.product){const int first=std::max(0,int(s.historyCount)-windows[std::clamp(ui.period,0,2)]);for(int i=first;i<s.historyCount;++i){const auto& row=s.history[i];points[count++]={row.periodEnd,row.value,row.valueValid};}}
    priceChart(c,p,{80,443,1120,212},points.data(),count,8,current?current->unit:"");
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
inline bool touchFuel(FuelUi& ui,int x,int y,int comparisonCount=47){
  if(const int tab=scenerender::tabAt(x,y,2);tab>=0){ui.view=tab;ui.page=0;return true;}
  if(ui.view==0){const int product=scenerender::rowButtonAt({80,331,1120,55},x,y,4,10);if(product>=0){ui.product=product;return true;}}
  if(ui.view==0){const int period=scenerender::rowButtonAt({780,397,420,40},x,y,3,8);if(period>=0){ui.period=period;return true;}}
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
inline void cost(Canvas& c,const dailydata::CostOfLiving& s,const CostUi& ui,int64_t now,bool dark){
  const auto p=scenerender::palette(dark);heading(c,p,"生活物価 / COST OF LIVING","公式統計 / 価格・調査地域・公表時点");
  const int cpiSelected=std::clamp(ui.selected,0,std::max(0,int(s.cpiSeriesCount)-1));
  const int cardSelected=std::clamp(ui.selected,0,std::max(0,int(s.cardCount)-1));
  const dailydata::SourceMeta* activeMeta=nullptr;
  if(ui.view==2&&s.cpiSeriesCount){
    activeMeta=&s.cpiSeries[cpiSelected].meta;
  }else if(ui.view==2)c.text(1240,86,20,"CPI未取得",p.muted,true);
  else if(s.cardCount){
    activeMeta=&s.cards[cardSelected].meta;
    if(ui.view==1&&s.selectedSeries.definitionValid&&!std::strcmp(s.selectedSeries.definition.seriesId,s.cards[cardSelected].seriesId))
      activeMeta=&s.selectedSeries.definition.meta;
  }else if(!cpiSource(s.meta.source))activeMeta=&s.meta.source;
  else c.text(1240,86,20,"価格データ未取得",p.muted,true);
  if(activeMeta){const auto state=activeMeta->expiresAtValid&&now>activeMeta->expiresAt?dailydata::Status::Stale:activeMeta->status;
    c.text(1240,86,20,statusText(state),state==dailydata::Status::Fresh?p.accent:p.muted,true);}
  if(ui.view==0){
    for(size_t i=0;i<s.cardCount;++i){const auto& item=s.cards[i];int x=32+int(i%3)*408,y=125+int(i/3)*257;
      c.rect(x,y,400,245,p.panel);c.rect(x,y,6,245,p.accent);
      paragraph(c,x+22,y+35,25,360,1,item.itemLabel,p.ink);
      c.text(x+22,y+117,57,amount(item.value,item.valueValid),p.ink);
      c.text(x+22,y+150,21,item.unit,p.muted);
      paragraph(c,x+22,y+182,19,355,1,item.geographyLabel,p.muted);
      c.text(x+22,y+210,18,dateText(item.periodEnd)+" "+frequencyLabel(item.frequency),p.muted);
      c.text(x+375,y+230,17,statusText(item.meta.status),p.accent,true);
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
      const auto fittedTitle=scenerender::fitText(chosen->itemLabel,550,30,18,20);
      c.text(80,229,fittedTitle.size,fittedTitle.value,p.ink);
      if(cpi){button(c,p,scenerender::rowButton({80,249,264,42},0,2,8),"指数",!yoy);button(c,p,scenerender::rowButton({80,249,264,42},1,2,8),"前年比",yoy);}
      const double currentValue=yoy?chosen->yearOverYearPct:chosen->value;
      const bool currentValid=yoy?chosen->yearOverYearValid:chosen->valueValid;
      const auto valueText=amount(currentValue,currentValid);
      const auto fittedValue=scenerender::fitText(valueText,230,70,30,8);
      c.text(80,cpi?365:300,fittedValue.size,fittedValue.value,p.ink);c.text(330,cpi?365:300,26,yoy?"%":chosen->unit,p.muted);
      const std::string detail=chosen->geographyLabel+std::string(" / ")+dateText(chosen->periodEnd);paragraph(c,650,229,23,585,1,detail,p.muted);
      std::string method=chosen->surveyMethod;
      if(chosen->baseYearValid)method+=" / "+std::to_string(chosen->baseYear)+" 年基準";
      paragraph(c,650,334,19,585,1,method,p.muted);
      const auto* raw=cpi?s.cpiHistory:s.selectedSeries.points;const int n=cpi?s.cpiHistoryCount:s.selectedSeries.count;
      std::array<PriceSample,dailydata::kSelectedCostHistory> points{};size_t samples=0;
      const bool weekly=chosen->frequency==dailydata::Frequency::Weekly,daily=chosen->frequency==dailydata::Frequency::Daily;
      constexpr int dailyWindows[]={7,14,30},weeklyWindows[]={13,26,52},monthlyWindows[]={12,24};
      const int* windows=daily?dailyWindows:weekly?weeklyWindows:monthlyWindows;
      const int options=daily||weekly?3:2;const int period=std::clamp(ui.period,0,options-1),window=windows[period];
      const Rect periods{780,268,420,42};
      for(int i=0;i<options;++i){const auto label=std::to_string(windows[i])+(daily?"日":weekly?"週":"か月");button(c,p,scenerender::rowButton(periods,i,options,8),label.c_str(),period==i);}
      const bool matching=cpi?s.cpiSelectedSeriesValid&&!std::strcmp(s.cpiSelectedSeriesId,chosen->seriesId):s.selectedSeries.definitionValid&&!std::strcmp(s.selectedSeries.definition.seriesId,chosen->seriesId);
      if(matching)for(int i=0;i<n;++i){const bool valid=yoy?raw[i].yearOverYearValid:raw[i].valueValid;points[samples++]={raw[i].periodEnd,yoy?raw[i].yearOverYearPct:raw[i].value,valid};}
      size_t first=samples>size_t(window)?samples-window:0;
      priceChart(c,p,cpi?Rect{80,400,1120,250}:Rect{80,365,1120,285},points.data()+first,samples-first,daily?1:weekly?8:32,yoy?"%":chosen->unit);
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
  }else if(activeMeta)sourceLine(c,p,*activeMeta);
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
  if(ui.view!=0){const int options=ui.view==2&&s.cpiSeriesCount?2:3;const int period=scenerender::rowButtonAt({780,268,420,42},x,y,options,8);if(period>=0){ui.period=period;return true;}}
  return false;
}

inline const char* wbgtLabel(double value){return value>=31?"危険":value>=28?"厳重警戒":value>=25?"警戒":"注意";}
inline Color wbgtColor(double value){return rgb(value>=31?0xef7370:value>=28?0xe7a567:value>=25?0xe2bd67:0x73e2bf);}
inline void outdoor(Canvas& c,const dailydata::OutdoorConditions& s,const OutdoorUi& ui,int64_t now,bool dark){
  const auto p=scenerender::palette(dark);heading(c,p,"外出環境 / OUTDOOR CONDITIONS","屋外モデル・暑さ指数・紫外線・風");
  freshness(c,p,s.meta,now);
  const auto& current=s.weather.current;
  c.rect(32,125,400,266,p.panel);c.rect(438,125,400,266,p.panel);c.rect(844,125,404,266,p.panel);
  c.text(54,159,26,"外気温・体感",p.muted);c.text(54,236,62,amount(current.temperatureC,s.weather.currentValid&&current.temperatureValid)+"°",p.ink);
  c.text(54,278,28,"体感 "+amount(current.apparentTemperatureC,current.apparentTemperatureValid)+"°",p.ink);
  c.text(54,320,22,"湿度 "+amount(current.humidityPct,current.humidityValid,0)+"%",p.muted);
  c.text(54,361,20,"風 "+amount(current.windKmh,current.windValid)+" km/h",p.muted);
  const auto& wbgt=s.wbgtObserved;const bool valid=wbgt.valueValid&&wbgt.meta.observedAtValid&&scenerender::within(now,wbgt.meta.observedAt,21600);
  c.text(460,159,26,"暑さ指数 WBGT",p.muted);
  c.text(460,236,62,amount(wbgt.value,valid),valid?wbgtColor(wbgt.value):p.muted);
  c.text(460,278,27,valid?(now-wbgt.meta.observedAt>7200?"旧情報":wbgtLabel(wbgt.value)):statusText(s.wbgtMeta.status),p.ink);
  paragraph(c,460,315,21,350,1,wbgt.location[0]?wbgt.location:"地点未確認",p.muted);
  c.text(460,358,18,valid?timeText(wbgt.meta.observedAt)+" / "+amount(wbgt.distanceKm,wbgt.distanceValid)+" km":statusText(wbgt.meta.status),p.muted);
  c.text(866,159,26,"紫外線 / UV",p.muted);c.text(866,225,54,amount(current.uvIndex,current.uvIndexValid),p.ink);
  const time_t jst=static_cast<time_t>(now+9*3600);struct tm local{};char today[11]{};
  if(gmtime_r(&jst,&local))strftime(today,sizeof today,"%Y-%m-%d",&local);
  const dailydata::OutdoorWeather::DailyUv* uvMax=nullptr;
  for(size_t i=0;i<s.weather.dailyUvMaxCount;++i)if(!std::strcmp(s.weather.dailyUvMax[i].date,today)){uvMax=&s.weather.dailyUvMax[i];break;}
  c.text(866,267,22,"今日の最大予報 "+(uvMax?amount(uvMax->uvIndexMax,uvMax->uvIndexMaxValid):"--"),p.muted);
  c.text(866,311,23,"突風 "+amount(current.windGustKmh,current.windGustValid)+" km/h",p.ink);
  c.text(866,357,20,"降水確率 "+amount(current.precipitationPct,current.precipitationValid,0)+"%",p.muted);
  constexpr const char* chartLabels[]={"体感温度","UV","WBGT予報"};c.text(32,428,26,chartLabels[std::clamp(ui.metric,0,2)],p.ink);
  std::array<scenerender::ChartPoint,24> points{};size_t count=0;float lo=0,hi=ui.metric==1?10:40;
  if(ui.metric==2){for(size_t i=0;i<s.wbgtForecastCount;++i){const auto& item=s.wbgtForecast[i];points[count++]={item.time,float(item.value),item.valueValid,true};}}
  else for(size_t i=0;i<s.weather.hourCount;++i){const auto& item=s.weather.hourly[i];const auto value=ui.metric==0?item.apparentTemperatureC:item.uvIndex;const bool present=ui.metric==0?item.apparentTemperatureValid:item.uvIndexValid;points[count++]={item.time,float(value),present,item.time>now};if(present){lo=std::min(lo,float(value));hi=std::max(hi,float(value));}}
  chart(c,p,{32,441,1216,211},points.data(),count,now,lo,hi,p.accent);
  if(s.alert.status==dailydata::Status::Fresh&&s.alert.validUntilValid&&s.alert.validUntil>=now)
    paragraph(c,32,673,18,1200,1,std::string(s.alert.level)+" / "+s.alert.area,p.accent);
  else paragraph(c,32,673,18,1200,1,"環境省 WBGT / Open-Meteo モデル / 公式警戒情報 "+std::string(statusText(s.alert.status)),p.muted);
  scenerender::tabBar(c,p,chartLabels,ui.metric);
}
inline bool touchOutdoor(OutdoorUi& ui,int x,int y){const int tab=scenerender::tabAt(x,y,3);if(tab<0)return false;ui.metric=tab;return true;}

} // namespace pixovue::daily_render
