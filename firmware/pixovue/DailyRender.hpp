#pragma once

#include "DailyData.hpp"
#include "HomeRender.hpp"
#include "SceneRender.hpp"
#include "ObservatoryStyle.hpp"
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

inline Palette observatoryPalette(bool dark) {
  Data theme{};
  theme.theme=dark?Theme::Dark:Theme::Light;
  const auto o=observatory::palette(theme);
  return {o.bg,o.soft,o.ink,o.muted,o.accent,o.rule,o.bg,o.soft,dark};
}
inline void observatoryHeading(Canvas& c,const Palette& p,std::string_view name,std::string_view subtitle,
                               bool detail=false) {
  Data theme{};
  theme.theme=p.dark?Theme::Dark:Theme::Light;
  const auto style=observatory::palette(theme);
  if(detail){
    c.fill(style.bg);
    observatory::label(c,184,65,900,name,32,style.ink);
    observatory::label(c,184,103,1000,subtitle,20,style.muted);
    c.rect(48,123,1184,1,style.rule);
  }else observatory::header(c,style,false,name,subtitle);
}
inline void observatoryFooter(Canvas& c,bool dark,bool banner,std::string_view source) {
  if(banner){home::footer(c,source,true);return;}
  Data theme{};
  theme.theme=dark?Theme::Dark:Theme::Light;
  observatory::footer(c,observatory::palette(theme),false,false,source);
}

inline void dailyAction(Canvas& c,const Palette& p,Rect box,const char* text,bool selected) {
  observatory::action(c,observatory::palette(p.dark),box.x,box.y,box.w,box.h,text,selected);
}
template<size_t N>
inline void dailyTabs(Canvas& c,const Palette& p,const char* const (&labels)[N],int selected){
  for(size_t i=0;i<N;++i)dailyAction(c,p,scenerender::rowButton(scenerender::tabs,int(i),int(N)),labels[i],selected==int(i));
}

struct RailUi { int view=0,page=0,selected=-1;bool favoriteToggle=false,expanded=false; };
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
  dailyAction(c,p,{800,651,140,44},"前へ",false);
  c.text(1020,680,20,std::to_string(page+1)+" / "+std::to_string(pages),p.muted,false,true);
  dailyAction(c,p,{1108,651,140,44},"次へ",false);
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
  const disaster_map::Rect map{768,165,480,460};
  disaster_map::Viewport viewport;viewport.bounds={20,122,46,154};
  disaster_map::renderBase(c,viewport,map);
  c.alphaRect(558,165,210,460,rgb(0x08121d),67);
  c.text(570,186,16,"地域 / 取得済・路線数",p.muted);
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
    const int y=218+index*43;
    c.circle({577,y+1},10,marker);c.text(577,y+5,14,std::to_string(index+1),rgb(0x10222e),false,true);
    c.text(597,y+7,20,region.name,p.ink);
    c.text(597,y+27,17,(liveKnown?std::to_string(live):"--")+std::string(" / ")+(known?std::to_string(routes):"--"),p.muted);
    ++index;
  }
  c.text(map.x+12,map.y+map.h-10,16,"JMA/GSI 地図 / N02 路線マスター",p.muted);
}
inline constexpr Rect railExpand(bool portrait){
  return portrait?Rect{497,146,255,55}:Rect{955,142,277,49};
}
inline constexpr Rect railFavoriteArea(bool portrait){
  return portrait?Rect{48,895,310,60}:Rect{48,546,282,52};
}
inline constexpr Rect timetableRow(bool portrait,int i){
  return portrait?Rect{48,236+i*102,704,101}:Rect{48,206+i*67,1184,66};
}
inline constexpr Rect railSections(bool portrait){
  return portrait?Rect{48,1017,704,60}:Rect{48,600,1184,47};
}
inline constexpr Rect railPage(bool portrait,bool next){
  return portrait?Rect{next?632:370,895,120,60}:Rect{next?1080:756,546,152,48};
}
inline int timetablePages(const dailydata::Railway& d,int view) {
  return view==1?int(d.region.pageCount):view==2?(d.favoriteRouteCount+4)/5:(d.nationwideCount+4)/5;
}
inline bool touchTimetable(const dailydata::Railway& d,RailUi& ui,int x,int y,bool portrait) {
  if((ui.view==0||ui.view==3)&&railExpand(portrait).contains(x,y)){
    ui.expanded=!ui.expanded;ui.page=0;ui.selected=-1;return true;
  }
  const int tab=scenerender::rowButtonAt(railSections(portrait),x,y,4,8);
  const bool previous=observatory::detailAction(portrait,0).contains(x,y);
  const bool next=observatory::detailAction(portrait,2).contains(x,y);
  if(tab>=0||previous||next){
    ui.view=tab>=0?tab:(ui.view+(next?1:3))%4;
    ui.page=0;ui.selected=-1;ui.expanded=false;return true;
  }
  if(ui.view==3)return false;
  const int pages=timetablePages(d,ui.view);
  for(bool forward:{false,true})if(pages>1&&railPage(portrait,forward).contains(x,y)){
    ui.page=(std::clamp(ui.page,0,pages-1)+(forward?1:pages-1))%pages;
    ui.selected=-1;return true;
  }
  const bool region=ui.view==1;
  if(ui.view==0||(region&&d.region.page!=uint32_t(ui.page)))return false;
  const int count=region?d.region.routeCount:d.favoriteRouteCount;
  if(ui.selected>=0&&ui.selected<count&&railFavoriteArea(portrait).contains(x,y)){
    ui.favoriteToggle=true;return true;
  }
  for(int i=0;i<5;++i)if(timetableRow(portrait,i).contains(x,y)){
    const int index=(region?0:ui.page*5)+i;
    if(index<count){ui.selected=index;return true;}
  }
  return false;
}
inline void railOverview(Canvas& c,const dailydata::Railway& d,const RailUi& ui,int64_t now,bool dark,bool portrait) {
  const auto p=observatory::palette(dark);
  const bool region=ui.view==1,favorite=ui.view==2,coverage=ui.view==3;
  const auto& meta=region?d.region.meta:favorite?d.favoritesMeta:d.nationwideMeta;
  const char* sections[]={"全国","滞在地域","お気に入り","取得範囲"};
  const std::string area=d.region.label[0]?d.region.label:"滞在地域未確認";
  const int width=portrait?704:1184,right=width+48;
  observatory::header(c,p,portrait,"鉄道運行",std::string(sections[ui.view])+"　・　"+statusText(effectiveStatus(meta,now)),false,true);
  const auto expand=railExpand(portrait);
  const std::string title=coverage?"取得範囲と鮮度":region?"滞在地域　・　"+area:favorite?"お気に入り":"全国掲載情報";
  observatory::label(c,48,portrait?196:181,region||favorite?width:width-280,title,33,p.ink);
  if(!region&&!favorite)
    observatory::action(c,p,expand.x,expand.y,expand.w,expand.h,coverage?"都道府県別":"取得状況の地図");
  if(coverage){
    const int height=portrait?128:73;
    const auto pair=[&](int index,const char* key,std::string value,Color color){
      const int y=(portrait?258:219)+index*height;
      c.rect(48,y,width,1,p.rule);
      observatory::label(c,48,y+height/2+9,210,key,24,p.muted);
      observatory::label(c,264,y+height/2+9,width-216,value,28,color,false,true);
    };
    pair(0,"取得範囲","掲載情報のみ",p.ink);
    pair(1,"対象地域",d.staticRegistry.available?"全国　"+std::to_string(d.staticRegistry.routeCount)+"路線":"全国　路線数未確認",p.ink);
    pair(2,"地域設定",area,p.ink);
    int missing=0,known=0;
    for(int i=0;i<d.coverageCount;++i){
      const auto& item=d.coverage[i];
      if(!item.routeCountValid||!item.liveFreshValid)continue;
      ++known;missing+=item.liveFresh<item.routeCount;
    }
    pair(3,"未取得",missing?"一部路線":known!=47?"確認中":"全県で取得済み",missing||known!=47?p.warn:p.ink);
    pair(4,"更新",meta.fetchedAt>0?timeText(meta.fetchedAt):"未確認",p.ink);
  }else{
    const auto* routes=region?d.region.routes:favorite?d.favoriteRoutes:nullptr;
    const bool pending=region&&d.region.page!=uint32_t(ui.page);
    const int count=pending?0:region?d.region.routeCount:favorite?d.favoriteRouteCount:d.nationwideCount;
    const int pages=timetablePages(d,ui.view);
    const int first=region?0:std::clamp(ui.page,0,std::max(0,(count-1)/5))*5;
    for(int i=0;i<5&&first+i<count;++i){
      const int n=first+i;const auto row=timetableRow(portrait,i);
      const auto* r=routes?routes+n:nullptr;
      const auto* e=r?(r->eventValid?&r->event:nullptr):d.nationwide+n;
      const auto state=e?railKind(e->kind):statusText(r->status);
      const bool selected=r&&n==ui.selected;
      const int top=row.y+(portrait?38:33);
      c.rect(row.x,row.y,row.w,selected?2:1,selected?p.accent:p.rule);
      observatory::label(c,48,top,width-236,r?r->routeName:e->routeName,27,p.ink);
      observatory::label(c,right-228,top,228,state,28,e?railColor(e->kind):p.muted,false,true);
      const std::string note=e?(e->section[0]?e->section:e->summary):r->operatorName;
      observatory::label(c,48,top+(portrait?34:26),width-194,note,19,p.muted);
      observatory::label(c,right-185,top+(portrait?34:26),185,e&&e->issuedAtValid?timeText(e->issuedAt):"時刻未確認",17,p.faint,false,true);
    }
    if(!count)observatory::label(c,48,portrait?328:289,width,pending?"路線一覧を取得中":region?
      "対象地域の路線なし・情報未取得":favorite?"登録路線なし":"未掲載路線の運行状態は未確認",27,p.muted);
    if(routes&&ui.selected>=0&&ui.selected<count){
      const auto& r=routes[ui.selected];
      const auto b=railFavoriteArea(portrait);
      observatory::action(c,p,b.x,b.y,b.w,b.h,favorite?"お気に入り解除":"お気に入り登録");
      paragraph(c,portrait?48:341,portrait?793:565,18,portrait?704:400,portrait?3:2,
                r.eventValid?r.event.summary:"公式運行状態を確認できません",p.muted);
    }
    if(pages>1){
      for(bool forward:{false,true}){
        const auto b=railPage(portrait,forward);
        observatory::action(c,p,b.x,b.y,b.w,b.h,forward?"次の頁":"前の頁");
      }
      observatory::label(c,portrait?491:909,portrait?933:579,portrait?140:170,std::to_string(ui.page+1)+" / "+std::to_string(pages),20,p.muted,true);
    }
  }
  for(int i=0;i<4;++i){
    const auto b=scenerender::rowButton(railSections(portrait),i,4,8);
    observatory::action(c,p,b.x,b.y,b.w,b.h,sections[i],i==ui.view);
  }
  observatory::detailActions(c,p,portrait);
  const std::string source=meta.attribution[0]?meta.attribution:"出典未確認";
  observatory::footer(c,p,portrait,true,source+(meta.fetchedAt>0?"　取得 "+timeText(meta.fetchedAt):"　取得時刻未確認"));
}
inline void railway(Canvas& c,const dailydata::Railway& s,const RailUi& ui,int64_t now,bool dark) {
  if(!ui.expanded||(ui.view!=0&&ui.view!=3))return railOverview(c,s,ui,now,dark,false);
  const auto p=observatoryPalette(dark);
  observatoryHeading(c,p,"鉄道運行","全国・滞在地域・お気に入り　/　公式発表",true);
  freshness(c,p,s.meta,now);
  if(ui.view==0){
    if(s.staticRegistry.available)c.text(558,151,19,"路線マスター "+std::to_string(s.staticRegistry.routeCount)+"路線 / "+s.staticRegistry.baseDate,p.muted);
    railMap(c,p,s);
    c.rect(545,165,2,460,p.grid);
    c.text(32,160,26,"全国の受信報告",p.ink);
    c.alphaRect(32,165,502,460,rgb(0x08121d),67);
    const int first=std::clamp(ui.page,0,std::max(0,(int(s.nationwideCount)-1)/5))*5;
    for(int i=0;i<5&&first+i<s.nationwideCount;++i){const auto& e=s.nationwide[first+i];const int y=181+i*86;
      c.rect(48,y,5,68,railColor(e.kind));
      c.text(64,y+23,20,railKind(e.kind),railColor(e.kind));
      c.text(516,y+23,16,e.issuedAtValid?timeText(e.issuedAt):"時刻未確認",p.muted,true);
      paragraph(c,64,y+48,24,445,1,e.routeName,p.ink);
      paragraph(c,64,y+71,18,445,1,e.section[0]?e.section:e.summary,p.muted);
    }
    if(!s.nationwideCount){c.text(56,210,28,"全国運行情報",p.ink);c.text(56,252,25,statusText(s.nationwideMeta.status),p.muted);c.text(56,290,19,"未掲載路線の運行状態は未確認",p.muted);}
    c.text(32,653,18,"地域の取得済・路線数は都道府県別の延べ数",p.muted);
    sourceLine(c,p,s.nationwideMeta,689,720);
    pagination(c,p,ui.page,(s.nationwideCount+4)/5);
  }else{
    c.text(32,157,26,"47都道府県の取得範囲",p.ink);
    c.text(530,157,18,"路線数 / 対応 / 取得済",p.muted);
    const int first=std::clamp(ui.page,0,std::max(0,(int(s.coverageCount)-1)/12))*12;
    for(int i=0;i<12&&first+i<s.coverageCount;++i){const auto& row=s.coverage[first+i];int x=32+(i/6)*612,y=175+(i%6)*76;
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
  constexpr const char* labels[]={"全国","滞在地域","お気に入り","取得範囲"};dailyTabs(c,p,labels,ui.view);
}
inline bool touchRailway(const dailydata::Railway& s,RailUi& ui,int x,int y){
  if(!ui.expanded||(ui.view!=0&&ui.view!=3))return touchTimetable(s,ui,x,y,false);
  const int tab=scenerender::tabAt(x,y,4);if(tab>=0){ui.view=tab;ui.page=0;ui.selected=-1;ui.expanded=false;return true;}
  const int pages=ui.view==0?(s.nationwideCount+4)/5:(s.coverageCount+11)/12;
  return pageTouch(ui.page,x,y,pages);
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
    if(previousAt&&item.at>previousAt&&item.at-previousAt<=maximumGapDays*86400LL)c.line(previous,at,observatory::palette(p.dark).secondary,3);
    if(n<=14||i==0||i+1==n)c.circle(at,n<=14?4:3,p.accent);
    previousAt=item.at;previous=at;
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
inline constexpr Rect fuelProductsRow{48,576,1184,50},fuelPeriodRow{803,468,429,48};
inline constexpr Rect priceSeries{48,579,1184,49},pricePeriods{803,468,429,48},priceMetrics{48,449,300,48};
inline constexpr int fuelComparisonRows=5;
inline int fuelPages(int count){return (count+fuelComparisonRows-1)/fuelComparisonRows;}
inline int priceDirection(bool portrait,int x,int y){
  return observatory::detailAction(portrait,0).contains(x,y)?-1:
         observatory::detailAction(portrait,2).contains(x,y)?1:0;
}
inline void marketRow(Canvas& c,const observatory::Palette& p,int x,int y,int w,std::string_view label,
                      const std::string& value,bool selected=false){
  c.rect(x,y,w,1,p.rule);
  observatory::label(c,x,y+37,w/2-12,label,24,selected?p.accent:p.ink);
  observatory::label(c,x+w/2,y+37,w/2,value,26,p.ink,false,true);
}
inline constexpr Rect comparisonPage(bool portrait,bool next){
  if(portrait)return {next?582:48,870,170,56};
  return {next?1072:635,495,160,52};
}
inline void comparisonPaging(Canvas& c,const Palette& p,bool portrait,int page,int count){
  const int total=fuelPages(count);
  if(total<2)return;
  const auto a=comparisonPage(portrait,false),b=comparisonPage(portrait,true);
  dailyAction(c,p,a,"前の頁",false);
  dailyAction(c,p,b,"次の頁",false);
  observatory::label(c,a.x+a.w,a.y+34,b.x-a.x-a.w,std::to_string(std::clamp(page,0,total-1)+1)+" / "+std::to_string(total),21,p.muted,true);
}
inline bool comparisonTouch(FuelUi& ui,int x,int y,bool portrait,int count){
  const int total=fuelPages(count);
  if(total<2||ui.view!=1)return false;
  for(bool next:{false,true})if(comparisonPage(portrait,next).contains(x,y)){
    ui.page=(std::clamp(ui.page,0,total-1)+(next?1:total-1))%total;
    return true;
  }
  return false;
}
inline void valueCell(Canvas& c,bool dark,bool portrait,int index,std::string_view name,
                      std::string_view value,std::string_view note={}) {
  const auto p=observatory::palette(dark);
  const auto cell=home::metricTile(portrait,index);
  observatory::metric(c,p,cell.x,cell.y+25,cell.w,name,value,p.ink);
  if(!note.empty())observatory::label(c,cell.x,cell.y+106,cell.w,note,18,p.muted);
}
inline Rect homePlot(bool portrait) {return portrait?Rect{48,724,704,360}:Rect{635,202,597,390};}
inline void fuelPrices(Canvas& c,const dailydata::FuelPrices& s,const FuelUi& ui,int64_t now,bool dark){
  const auto p=observatoryPalette(dark);observatoryHeading(c,p,"燃料価格",ui.view==0?"価格と推移":"都道府県比較",true);
  freshness(c,p,s.meta,now);
  const auto* current=fuelProduct(s.products,s.productCount,ui.product);const auto* national=fuelProduct(s.national,s.nationalCount,ui.product);
  if(ui.view==0){
    const auto style=observatory::palette(dark);
    observatory::label(c,48,188,530,fuelLabel(ui.product),28,p.muted);
    observatory::hero(c,style,48,339,555,fuelValue(current),current&&current->unit[0]?current->unit:"",142);
    observatory::label(c,48,391,540,s.prefectureLabel[0]?s.prefectureLabel:"対象都道府県未確認",24,style.secondary);
    marketRow(c,style,635,395,597,"全国平均",fuelValue(national)+(national&&national->unit[0]?std::string(" ")+national->unit:""));
    if(current&&national&&current->valueValid&&national->valueValid&&!std::strcmp(current->unit,national->unit)&&
       s.prefectureMeta.periodEndValid&&s.nationalMeta.periodEndValid&&s.prefectureMeta.periodEnd==s.nationalMeta.periodEnd){const double diff=current->value-national->value;c.text(48,496,21,"全国平均との差 "+std::string(diff>=0?"+":"")+number(diff,1)+" "+current->unit,p.accent);}
    c.text(48,539,18,"調査 "+dateText(s.prefectureMeta.periodEnd)+" / 公表 "+dateText(s.prefectureMeta.issuedAt),p.muted);
    if(current&&current->valueValid&&s.historyCount>=2&&int(s.comparisonProduct)==ui.product){const auto& prior=s.history[s.historyCount-2];const auto& last=s.history[s.historyCount-1];
      if(prior.valueValid&&last.valueValid&&last.periodEnd==s.prefectureMeta.periodEnd&&last.periodEnd-prior.periodEnd==7*86400&&prior.value>0){const double delta=last.value-prior.value;c.text(48,448,21,"前週差 "+std::string(delta>=0?"+":"")+number(delta,1)+" "+current->unit+"  /  "+number(delta*100/prior.value,1)+"%",p.accent);}}
    constexpr int windows[]={13,26,52};for(int i=0;i<3;++i){const auto label=std::to_string(windows[i])+"週";dailyAction(c,p,scenerender::rowButton(fuelPeriodRow,i,3,8),label.c_str(),ui.period==i);}
    for(int i=0;i<4;++i){const auto* product=fuelProduct(s.products,s.productCount,i);const auto label=std::string(fuelLabel(i))+" "+fuelValue(product);dailyAction(c,p,scenerender::rowButton(fuelProductsRow,i,4,8),label.c_str(),ui.product==i);}
    c.text(635,187,27,"週次価格推移",p.ink);
    std::array<PriceSample,dailydata::kFuelHistory> points{};size_t count=0;
    if(int(s.comparisonProduct)==ui.product){const int first=std::max(0,int(s.historyCount)-windows[std::clamp(ui.period,0,2)]);for(int i=first;i<s.historyCount;++i){const auto& row=s.history[i];points[count++]={row.periodEnd,row.value,row.valueValid};}}
    priceChart(c,p,{605,182,650,203},points.data(),count,8,current?current->unit:"");
  }else{
    const char* unit=current&&current->unit[0]?current->unit:national&&national->unit[0]?national->unit:"単位未確認";
    const auto style=observatory::palette(dark);
    observatory::label(c,48,191,540,std::string(fuelLabel(ui.product))+" / 都道府県比較",27,p.muted);
    observatory::hero(c,style,48,349,528,fuelValue(current),unit,139);
    observatory::label(c,48,401,526,s.prefectureLabel[0]?s.prefectureLabel:"対象都道府県未確認",24,style.secondary);
    observatory::metric(c,style,48,480,528,"全国平均",fuelValue(national),p.ink);
    for(int i=0;i<4;++i)dailyAction(c,p,scenerender::rowButton(fuelProductsRow,i,4,8),fuelLabel(i),ui.product==i);
    const int first=std::clamp(ui.page,0,std::max(0,fuelPages(s.comparisonCount)-1))*fuelComparisonRows;
    if(int(s.comparisonProduct)==ui.product)for(int i=0;i<fuelComparisonRows&&first+i<s.comparisonCount;++i){
      const auto& row=s.prefectureComparison[first+i];
      marketRow(c,style,635,165+i*65,597,row.label,amount(row.value,row.valueValid,
          ui.product==int(dailydata::FuelKind::Kerosene)?0:1)+" "+unit,!std::strcmp(row.code,s.prefectureCode));
    }
    if(!s.comparisonCount||int(s.comparisonProduct)!=ui.product)c.text(650,280,26,"この品目の比較を取得中・未取得",p.muted);
    observatory::label(c,48,559,566,"同じ週・同じ品目の都道府県平均 / 個別店舗価格ではありません",17,p.muted);
    if(int(s.comparisonProduct)==ui.product)comparisonPaging(c,p,false,ui.page,s.comparisonCount);
  }
  (void)now;const std::string attribution=s.meta.source.attribution[0]?s.meta.source.attribution:"出典未確認";
  std::string sourceStatus=" / ";sourceStatus+=statusText(s.meta.source.status);
  if(s.meta.source.issuedAtValid)sourceStatus+=" / 公表 "+dateText(s.meta.source.issuedAt);else if(s.meta.source.fetchedAt>0)sourceStatus+=" / 取得 "+dateText(s.meta.source.fetchedAt);
  observatory::detailActions(c,observatory::palette(dark),false);
  paragraph(c,48,731,17,1184,2,attribution+sourceStatus,p.muted);
}
inline int fuelHomeProductAt(const FuelUi& ui,int column){
  if(column<=0)return std::clamp(ui.product,0,3);
  int remaining=column;
  for(int product=0;product<4;++product){if(product==std::clamp(ui.product,0,3))continue;if(--remaining==0)return product;}
  return -1;
}
inline void fuelHome(Canvas& c,const dailydata::FuelPrices& data,const FuelUi& ui,int64_t now,bool dark,
                     bool notificationVisible=false,bool portrait=false) {
  const auto style=observatory::palette(dark);
  const auto* current=fuelProduct(data.products,data.productCount,ui.product);
  const auto* national=fuelProduct(data.national,data.nationalCount,ui.product);
  const int w=portrait?704:550;
  observatory::header(c,style,portrait,"燃料価格",std::string(data.prefectureLabel[0]?data.prefectureLabel:"対象地域未確認")+
    "　・　"+(data.prefectureMeta.periodEndValid?dateText(data.prefectureMeta.periodEnd)+" 調査":"調査日未確認"));
  observatory::label(c,48,192,w,fuelLabel(ui.product),29,style.muted);
  observatory::hero(c,style,48,346,w,fuelValue(current),current&&current->unit[0]?current->unit:"",portrait?172:139);
  bool weekDeltaValid=false;double weekDelta=0;
  if(current&&current->valueValid&&data.historyCount>=2&&int(data.comparisonProduct)==ui.product){
    const auto& prior=data.history[data.historyCount-2];const auto& latest=data.history[data.historyCount-1];
    if(prior.valueValid&&latest.valueValid&&latest.periodEnd==data.prefectureMeta.periodEnd&&latest.periodEnd-prior.periodEnd==7*86400LL){weekDelta=latest.value-prior.value;weekDeltaValid=true;}
  }
  bool nationalDeltaValid=false;double nationalDelta=0;
  if(current&&national&&current->valueValid&&national->valueValid&&!std::strcmp(current->unit,national->unit)&&data.prefectureMeta.periodEndValid&&data.nationalMeta.periodEndValid&&data.prefectureMeta.periodEnd==data.nationalMeta.periodEnd){nationalDelta=current->value-national->value;nationalDeltaValid=true;}
  const auto signedAmount=[](double value,bool valid){return valid?std::string(value>=0?"+":"")+number(value,1)+" 円":"未確認";};
  observatory::label(c,48,400,w/2-10,"前週比  "+signedAmount(weekDelta,weekDeltaValid),22,weekDeltaValid&&weekDelta>0?style.warn:style.secondary);
  observatory::label(c,48+w/2,400,w/2,"全国比  "+signedAmount(nationalDelta,nationalDeltaValid),22,nationalDeltaValid&&nationalDelta>0?style.warn:style.secondary);
  const int windows[]={13,26,52};
  const int window=windows[std::clamp(ui.period,0,2)];
  const auto plot=homePlot(portrait);
  observatory::label(c,plot.x,plot.y-10,plot.w,std::to_string(window)+"週間の推移",24,style.muted);
  std::array<PriceSample,dailydata::kFuelHistory> samples{};
  size_t used=0;
  if(int(data.comparisonProduct)==ui.product)
    for(int i=std::max(0,int(data.historyCount)-window);i<data.historyCount&&used<samples.size();++i){
      const auto& h=data.history[i];samples[used++]={h.periodEnd,h.value,h.valueValid};
    }
  priceChart(c,observatoryPalette(dark),plot,samples.data(),used,8,current?current->unit:"");
  for(int i=0;i<4;++i){
    const int id=fuelHomeProductAt(ui,i);
    const auto* item=i?fuelProduct(data.products,data.productCount,id):national;
    valueCell(c,dark,portrait,i,i?fuelLabel(id):"全国平均",fuelValue(item),item&&item->unit[0]?item->unit:"未取得");
  }
  std::string source=data.meta.source.attribution[0]?data.meta.source.attribution:"出典未確認";source+=" / ";source+=statusText(effectiveStatus(data.meta.source,now));
  if(data.prefectureMeta.periodEndValid)source+=" / 調査 "+dateText(data.prefectureMeta.periodEnd);
  if(data.prefectureMeta.issuedAtValid)source+=" / 公表 "+dateText(data.prefectureMeta.issuedAt);
  observatory::footer(c,style,portrait,notificationVisible,source);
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
inline void trainIllustration(Canvas& c,Point center) {
  // Translate the drawing as a unit so both orientations use the same artwork.
  const auto rounded=[&](int x,int y,int w,int h,int r,Color color) {
    c.rect(x+r,y,w-2*r,h,color);
    c.rect(x,y+r,w,h-2*r,color);
    for(int cx:{x+r,x+w-r})for(int cy:{y+r,y+h-r})c.circle({cx,cy},r,color);
  };
  for(int i=0;i<23;++i) {
    const double a=(150+i*270./22)*.01745329252;
    c.circle({center.x+int(std::cos(a)*183),center.y+int(std::sin(a)*183)},i%6?4:7,
             i%6?rgb(0x639886):home::normal);
  }
  const auto rail=rgb(0x84afa5);
  c.line({center.x-84,center.y+105},{center.x-141,center.y+173},rail,6);c.line({center.x+84,center.y+105},{center.x+141,center.y+173},rail,6);
  c.line({center.x-102,center.y+132},{center.x+102,center.y+132},rail,5);c.line({center.x-123,center.y+157},{center.x+123,center.y+157},rail,5);
  rounded(center.x-84,center.y+63,168,52,16,rgb(0x739da0));
  rounded(center.x-121,center.y-124,242,213,46,rgb(0xc1dede));
  rounded(center.x-108,center.y-111,216,181,34,rgb(0x1b353b));
  rounded(center.x-32,center.y-99,64,9,4,rgb(0xc3db8d));
  for(int x:{center.x-96,center.x+7})rounded(x,center.y-74,89,84,12,rgb(0x6e949c));
  for(int x:{center.x-72,center.x+72}) {
    c.circle({x,center.y+37},22,rgb(0x565840));
    c.circle({x,center.y+37},12,rgb(0xffedaf));
  }
  c.rect(center.x-118,center.y+61,236,19,rgb(0xb4d878));
}
inline void railwayHome(Canvas& c,const dailydata::Railway& d,const RailUi& ui,int64_t now,bool dark,bool notificationVisible=false){
  const auto palette=observatoryPalette(dark);c.fill(palette.background);const bool region=ui.view==1,favorite=ui.view==2;
  const auto* routes=region?d.region.routes:favorite?d.favoriteRoutes:nullptr;
  const int count=region?d.region.routeCount:favorite?d.favoriteRouteCount:d.nationwideCount;
  const int selected=count?std::clamp(ui.selected,0,count-1):0;const dailydata::RailEvent* e=nullptr;const char* name="路線名未確認";
  if(region&&count){name=routes[selected].routeName;if(routes[selected].eventValid)e=&routes[selected].event;}
  else if(favorite&&count){name=routes[selected].routeName;if(routes[selected].eventValid)e=&routes[selected].event;}
  else if(!region&&!favorite&&count){e=&d.nationwide[selected];name=e->routeName;}
  observatoryHeading(c,palette,region?(d.region.label[0]?d.region.label:"滞在地域未確認"):favorite?"お気に入り路線":"鉄道運行",e?"全国　/　掲載運行情報":"全国　/　公式報告未取得");
  home::label(c,48,194,515,name,34,palette.ink);
  home::label(c,48,315,515,e?(e->kind==dailydata::RailKind::Suspended?"運転見合わせ":railKind(e->kind)):"運行状態未確認",88,e?railColor(e->kind):palette.muted);
  home::label(c,48,357,515,e?(e->section[0]?e->section:e->summary):"未掲載路線の運行状態は未確認",26,palette.muted);
  home::label(c,48,390,515,e&&e->issuedAtValid?timeText(e->issuedAt)+" 発表":"発表時刻未確認",20,palette.muted);
  c.rect(605,165,1,458,palette.grid);
  for(int col=0;col<3;++col){const int idx=railHomeRouteAt(d,ui,col);if(idx<0)continue;const dailydata::RailEvent* item=nullptr;const char* label="路線名未確認";
    if(region&&idx>=0){const auto&r=d.region.routes[idx];label=r.routeName;if(r.eventValid)item=&r.event;}
    else if(favorite&&idx>=0){const auto&r=d.favoriteRoutes[idx];label=r.routeName;if(r.eventValid)item=&r.event;}
    else if(!region&&!favorite&&idx>=0){item=&d.nationwide[idx];label=item->routeName;}
    const int y=204+col*139;
    c.rect(646,y-39,586,1,palette.grid);
    home::label(c,646,y,385,label,27,palette.ink);
    home::label(c,1040,y,180,item?railKind(item->kind):"未確認",27,item?railColor(item->kind):palette.muted);
    home::label(c,646,y+33,586,item&&item->section[0]?item->section:item?item->summary:"発表内容未取得",21,palette.muted);
  }
  const auto& meta=region?d.region.meta:favorite?d.favoritesMeta:d.nationwideMeta;
  observatoryFooter(c,dark,notificationVisible,std::string(meta.attribution[0]?meta.attribution:"出典未確認")+" / "+statusText(effectiveStatus(meta,now)));
}
inline bool outdoorWeatherFresh(const dailydata::OutdoorConditions& data,int64_t now) {
  using S=dailydata::Status;
  const auto& meta=data.weather.meta;
  const auto usableStatus=[](S status){return status==S::Fresh||status==S::Unknown;};
  // The legacy projection can mark partial data Unknown inside a current envelope.
  return now>0&&meta.fetchedAt>0&&meta.fetchedAt<=now&&usableStatus(data.weather.status)&&
    usableStatus(meta.status)&&(!meta.expiresAtValid||now<=meta.expiresAt)&&
    usableStatus(data.meta.status)&&std::strcmp(data.meta.envelopeStatus,"stale")&&
    data.meta.expiresAt>0&&now<=data.meta.expiresAt;
}
inline const char* outdoorMissingReason(const dailydata::OutdoorConditions& data,int64_t now,bool locationExpired) {
  if(locationExpired)return "地点を再取得待ち";
  if(now<=0)return "モデル時刻未確認";
  if(data.weather.meta.fetchedAt>0&&!outdoorWeatherFresh(data,now))return "気象データが古いため未表示";
  if(data.weather.currentValid&&data.weather.current.time>0&&now-data.weather.current.time>home::hourSeconds)
    return "モデル値が古いため未表示";
  return "体感温度未取得";
}
inline const dailydata::OutdoorWeather::DailyUv* outdoorTodayUv(const dailydata::OutdoorWeather& weather,int64_t now) {
  if(now<=0)return nullptr;
  const auto today=home::jstCalendar(now);
  char date[11]{};
  std::strftime(date,sizeof(date),"%Y-%m-%d",&today);
  for(size_t i=0;i<weather.dailyUvMaxCount;++i)
    if(!std::strcmp(weather.dailyUvMax[i].date,date)&&weather.dailyUvMax[i].uvIndexMaxValid)return &weather.dailyUvMax[i];
  return nullptr;
}
inline bool currentOutdoorFresh(const dailydata::OutdoorWeather& weather,int64_t now) {
  return weather.currentValid&&scenerender::within(now,weather.current.time,home::hourSeconds);
}
inline bool wbgtSourceFresh(const dailydata::SourceMeta& meta,int64_t now) {
  return dailydata::usable(meta,now)&&scenerender::within(now,meta.fetchedAt,6*home::hourSeconds);
}
enum class WbgtPeriod { Unspecified, Unconfirmed, Closed, Open };
inline WbgtPeriod outdoorWbgtPeriod(const dailydata::SourceMeta& meta,int64_t now) {
  if(now<=0)return WbgtPeriod::Unconfirmed;
  if(!meta.periodStartValid||!meta.periodEndValid)return WbgtPeriod::Unspecified;
  const auto first=home::jstCalendar(meta.periodStart);
  const auto date=home::jstCalendar(now);
  if(first.tm_year!=date.tm_year||meta.periodEnd<meta.periodStart)return WbgtPeriod::Unconfirmed;
  const auto day=home::jstDay(now)*home::daySeconds;
  return day<meta.periodStart||day>meta.periodEnd?WbgtPeriod::Closed:WbgtPeriod::Open;
}
struct WbgtCurrent { double value=0; int64_t time=0; bool forecast=false; };
inline WbgtCurrent outdoorWbgt(const dailydata::OutdoorConditions& data,int64_t now,bool enabled) {
  if(!enabled||now<=0||home::locationExpired(now,data.locationAt)||!wbgtSourceFresh(data.wbgtMeta,now))return {};
  const auto period=outdoorWbgtPeriod(data.wbgtMeta,now);
  if(period==WbgtPeriod::Closed||period==WbgtPeriod::Unconfirmed)return {};
  const auto& observed=data.wbgtObserved;
  if(observed.valueValid&&observed.meta.observedAtValid&&wbgtSourceFresh(observed.meta,now)&&
     scenerender::within(now,observed.meta.observedAt,2*home::hourSeconds))
    return {observed.value,observed.meta.observedAt,false};
  for(size_t i=0;i<data.wbgtForecastCount;++i) {
    const auto& forecast=data.wbgtForecast[i];
    if(forecast.time==home::hourStart(now)&&forecast.valueValid&&wbgtSourceFresh(forecast.meta,now))
      return {forecast.value,forecast.time,true};
  }
  return {};
}
inline bool outdoorAlertActive(const dailydata::OutdoorAlert& alert,int64_t now,bool wbgtEnabled) {
  return wbgtEnabled&&alert.status==dailydata::Status::Fresh&&alert.level[0]&&dailydata::usable(alert.meta,now)&&
    alert.issuedAtValid&&alert.issuedAt<=now&&alert.validUntilValid&&alert.validUntil>=now;
}
inline const char* outdoorWbgtStatus(const dailydata::OutdoorConditions& data,int64_t now,bool enabled) {
  if(!enabled)return "設定OFF";
  using S=dailydata::Status;
  const auto& meta=data.wbgtMeta;
  const auto period=outdoorWbgtPeriod(meta,now);
  if(period==WbgtPeriod::Closed)return "提供期間外";
  if(period==WbgtPeriod::Unconfirmed)return "提供期間未確認";
  if(period==WbgtPeriod::Open&&meta.status==S::OutOfSeason)return "提供期間内 / 取得待ち";
  if(meta.status==S::OutOfSeason&&!std::strcmp(meta.reasonCode,"season_closed")&&
     std::strcmp(meta.revision,"wbgt-seasonal"))return "提供期間外";
  if(meta.status==S::Unavailable&&!std::strcmp(meta.reasonCode,"provider_not_configured")&&
     std::strcmp(meta.revision,"wbgt-seasonal"))return "未接続";
  if(meta.status==S::OutOfCoverage)return "提供地域外";
  if(meta.status==S::Stale||meta.status==S::Fresh)return "有効な値を取得待ち";
  return "提供期間未確認";
}

struct OutdoorExtreme {
  double value=0;
  int64_t first=0,last=0;
  bool partial=false,warm=false;
};
inline OutdoorExtreme outdoorExtreme(const dailydata::OutdoorWeather& weather,int64_t now) {
  const auto local=home::jstCalendar(now);
  const bool warm=local.tm_mon>=3&&local.tm_mon<=9;
  const int firstHour=warm?12:5,lastHour=warm?17:9;
  const auto today=home::jstDay(now);
  for(int day=0;day<=1;++day) {
    OutdoorExtreme result{};
    result.warm=warm;
    int count=0;
    for(size_t i=0;i<weather.hourCount;++i) {
      const auto& hour=weather.hourly[i];
      const int at=home::jstHour(hour.time);
      if(hour.time<now||hour.time%home::hourSeconds||home::jstDay(hour.time)!=today+day||
         at<firstHour||at>lastHour||!hour.apparentTemperatureValid)continue;
      ++count;
      const auto value=hour.apparentTemperatureC;
      if(!result.first||(warm?value>result.value:value<result.value)) {
        result.value=value;
        result.first=result.last=hour.time;
      } else if(value==result.value&&hour.time-result.last==home::hourSeconds)result.last=hour.time;
    }
    if(result.first) {
      result.partial=count<lastHour-firstHour+1;
      return result;
    }
  }
  return {};
}
inline std::string outdoorExtremeHours(const OutdoorExtreme& extreme,int64_t now) {
  const std::string period=home::jstDay(extreme.first)==home::jstDay(now)?"今日 ":"明日 ";
  const auto first=std::to_string(home::jstHour(extreme.first));
  const auto times=extreme.first==extreme.last?first:first+"〜"+std::to_string(home::jstHour(extreme.last));
  return period+times+"時の予報"+(extreme.partial?" / 取得分":"");
}
inline home::HourSeries outdoorApparentSeries(const dailydata::OutdoorWeather& weather,int64_t now) {
  home::HourSeries series{};
  const auto start=home::hourStart(now);
  for(size_t i=0;i<weather.hourCount;++i) {
    const auto& hour=weather.hourly[i];
    if(hour.time>=start&&hour.time<start+home::daySeconds)
      series.add(hour.time,hour.apparentTemperatureC,hour.apparentTemperatureValid);
  }
  return series;
}
enum class OutdoorExtra { Humidity, Extreme, Wbgt };
struct OutdoorHomeContent {
  bool forecast=false,current=false;
  bool apparent=false,uv=false,humidity=false;
  OutdoorExtra extra=OutdoorExtra::Humidity;
  WbgtCurrent wbgt{};
  OutdoorExtreme extreme{};
};
inline OutdoorHomeContent outdoorContent(const dailydata::OutdoorConditions& data,int64_t now,bool wbgtEnabled) {
  OutdoorHomeContent result{};
  if(home::locationExpired(now,data.locationAt))return result;
  result.forecast=outdoorWeatherFresh(data,now);
  const auto& weather=data.weather;
  const auto& current=weather.current;
  result.current=result.forecast&&currentOutdoorFresh(weather,now);
  result.apparent=result.current&&current.apparentTemperatureValid;
  result.uv=(result.current&&current.uvIndexValid)||(result.forecast&&outdoorTodayUv(weather,now));
  result.humidity=result.current&&current.humidityValid;
  const auto start=home::hourStart(now);
  if(result.forecast)for(size_t i=0;i<weather.hourCount;++i) {
    const auto& hour=weather.hourly[i];
    if(hour.time<start||hour.time>=start+home::daySeconds)continue;
    result.apparent|=hour.apparentTemperatureValid;
    result.uv|=hour.uvIndexValid;
  }
  result.wbgt=outdoorWbgt(data,now,wbgtEnabled);
  if(result.wbgt.time)result.extra=OutdoorExtra::Wbgt;
  else {
    if(result.forecast)result.extreme=outdoorExtreme(weather,now);
    if(result.extreme.first)result.extra=OutdoorExtra::Extreme;
  }
  return result;
}
inline int outdoorHomeMetric(const dailydata::OutdoorConditions& data,int64_t now,int region,bool wbgtEnabled) {
  const auto content=outdoorContent(data,now,wbgtEnabled);
  if(region==0)return content.apparent?0:-1;
  if(region==2)return content.uv?1:-1;
  if(region!=3)return -1;
  switch(content.extra) {
    case OutdoorExtra::Wbgt:return 2;
    case OutdoorExtra::Extreme:return 0;
    case OutdoorExtra::Humidity:return content.humidity?3:-1;
  }
  return -1;
}
inline uint64_t outdoorRenderState(const dailydata::OutdoorConditions& data,int64_t now,bool wbgtEnabled) {
  const auto place=home::locationFreshness(now,data.locationAt);
  const auto wbgt=outdoorWbgt(data,now,wbgtEnabled);
  const unsigned location=place.expired?3:place.lastKnown?2:place.warning?1:0;
  const uint64_t time=now>0?uint64_t(now/60):0;
  const bool alert=outdoorAlertActive(data.alert,now,wbgtEnabled);
  const bool forecast=outdoorWeatherFresh(data,now);
  const bool current=forecast&&currentOutdoorFresh(data.weather,now);
  return (time<<8)|(location<<6)|(unsigned(wbgt.time>0)<<5)|(unsigned(wbgt.forecast)<<4)|
    (unsigned(current)<<3)|(unsigned(forecast)<<2)|(unsigned(alert)<<1)|unsigned(now>0&&now%home::hourSeconds==0);
}
inline std::string outdoorTemperature(double value) {
  return number(value,value==std::round(value)?0:1);
}
inline void outdoorHome(Canvas& c,const dailydata::OutdoorConditions& d,const OutdoorUi&,int64_t now,bool dark,
                        bool notificationVisible=false,bool wbgtEnabled=true,bool portrait=false){
  const auto style=observatory::palette(dark);
  const int w=portrait?704:550;
  const auto place=home::locationFreshness(now,d.locationAt);
  const auto content=outdoorContent(d,now,wbgtEnabled);
  const auto& weather=d.weather;
  const auto& current=weather.current;
  const auto* uv=content.forecast?outdoorTodayUv(weather,now):nullptr;
  std::string subtitle="体感温度";
  if(content.current)subtitle+=" / モデル値 "+timeText(current.time);
  if(!place.status.empty())subtitle+=" / "+place.status;
  observatory::header(c,style,portrait,"屋外環境",home::locationTitle(d.location[0]?d.location:"地点未確認",place)+"　・　"+subtitle,place.warning);
  const bool hasApparent=content.current&&current.apparentTemperatureValid;
  observatory::label(c,48,192,w,"体感温度",29,style.muted);
  observatory::hero(c,style,48,346,w,hasApparent?outdoorTemperature(current.apparentTemperatureC):"--","°C",portrait?172:139);
  if(!hasApparent)
    observatory::label(c,48,433,w,outdoorMissingReason(d,now,place.expired),20,style.warn);
  std::string support;
  if(content.current&&current.temperatureValid)support="外気 "+outdoorTemperature(current.temperatureC)+"°C";
  if(content.humidity)support+=(support.empty()?"":"  /  ")+std::string("湿度 ")+number(current.humidityPct)+"%";
  observatory::label(c,48,398,w,support,25,style.secondary);
  const auto plot=homePlot(portrait);
  const auto series=content.forecast?outdoorApparentSeries(weather,now):home::HourSeries{};
  const int64_t first=series.count?series.points[0].time:0;
  const int64_t last=series.count?series.points[series.count-1].time:0;
  const std::string period=series.count==24?"24時間":series.count>1?
    home::hourLabel(first,first)+"〜"+home::hourLabel(last,first):series.count==1?home::hourLabel(first,first):"";
  observatory::label(c,plot.x,plot.y-10,plot.w,"体感温度の予報 "+period,24,style.muted);
  const int month=home::jstCalendar(now).tm_mon;
  const bool warm=month>=3&&month<=9;
  const int highlight=warm?series.maximum:series.minimum;
  const auto axis=home::temperatureAxis(series,!warm);
  std::array<scenerender::ChartPoint,24> samples{};
  const size_t count=std::min<size_t>(samples.size(),series.count);
  for(size_t i=0;i<count;++i){
    const auto& h=series.points[i];samples[i]={h.time,h.value,h.valid,h.time>now};
  }
  chart(c,observatoryPalette(dark),plot,samples.data(),count,now,axis.low,axis.high,style.secondary,false,home::hourSeconds,true);
  if(highlight>=0) {
    const auto& peak=series.points[highlight];
    observatory::label(c,plot.x,plot.y+plot.h+22,plot.w,
      std::string(warm?"最高 ":"最低 ")+home::hourLabel(peak.time,now)+(home::hasMissingHours(series,first,last)?" / 欠測あり":""),19,style.muted);
  }
  if(!place.expired&&outdoorAlertActive(d.alert,now,wbgtEnabled))
    observatory::label(c,48,portrait?1148:708,portrait?704:1184,std::string(d.alert.level)+"　"+d.alert.area+
      (d.alert.validUntilValid?"　期限 "+timeText(d.alert.validUntil):""),23,style.warn);
  valueCell(c,dark,portrait,0,"風速",content.current&&current.windValid?number(current.windKmh/3.6,1)+" m/s":"--",
      content.current&&current.windGustValid?"突風 "+number(current.windGustKmh/3.6,1)+" m/s":"突風 未取得");
  valueCell(c,dark,portrait,1,"紫外線指数",content.current&&current.uvIndexValid?number(current.uvIndex,1):"--",
      uv?"今日の最大 "+number(uv->uvIndexMax,1):"今日の最大 未取得");
  const auto& wbgt=content.wbgt;
  switch(content.extra) {
    case OutdoorExtra::Wbgt:
      valueCell(c,dark,portrait,2,"暑さ指数 WBGT",number(wbgt.value,1)+" °C",
                   timeText(wbgt.time)+(wbgt.forecast?" 予報":" 観測"));break;
    case OutdoorExtra::Extreme:{
      const auto& extreme=content.extreme;
      const char* title=extreme.warm?"午後の最高体感":"朝の最低体感";
      valueCell(c,dark,portrait,2,title,outdoorTemperature(extreme.value)+"°C",outdoorExtremeHours(extreme,now));break;}
    case OutdoorExtra::Humidity:
      valueCell(c,dark,portrait,2,"相対湿度",content.humidity?number(current.humidityPct)+"%":"--",
                   content.humidity?"モデル値":"未取得");break;
  }
  std::string source="Open-Meteo";
  if(weather.meta.fetchedAt>0)source+=" / 取得 "+timeText(weather.meta.fetchedAt);
  if(wbgt.time)source+=" / 環境省 WBGT";
  else if(wbgtEnabled)source+=" / 暑さ指数 "+std::string(outdoorWbgtStatus(d,now,true));
  observatory::footer(c,style,portrait,notificationVisible,source);
}
inline void costHome(Canvas& c,const dailydata::CostOfLiving& d,const CostUi& ui,int64_t now,bool dark,
                     bool notificationVisible=false,bool portrait=false) {
  const auto style=observatory::palette(dark);
  const int index=costHomeCpiSeriesIndex(d);
  const auto* p=index>=0?&d.cpiSeries[index]:nullptr;
  const int w=portrait?704:550;
  observatory::header(c,style,portrait,"生活物価",p?std::string(p->geographyLabel)+"　・　"+dateText(p->periodEnd):"消費者物価指数　・　総合　・　未取得");
  observatory::label(c,48,188,w,"CPI 総合指数",29,style.muted);
  if(p)observatory::label(c,48,223,w,p->unit,19,style.faint);
  observatory::hero(c,style,48,350,w,p?amount(p->value,p->valueValid):"--","",portrait?147:134);
  observatory::label(c,48,400,w,p?std::string("前年比　")+(p->yearOverYearValid?number(p->yearOverYearPct,1)+"%":"未確認"):
      "CPIデータ未取得",25,p?style.secondary:style.warn);
  const bool match=p&&d.cpiSelectedSeriesValid&&!std::strcmp(d.cpiSelectedSeriesId,p->seriesId);
  std::array<PriceSample,dailydata::kSelectedCostHistory> points{};
  size_t used=0;
  if(match)for(size_t i=0;i<d.cpiHistoryCount&&used<points.size();++i){
    const auto& row=d.cpiHistory[i];
    points[used++]={row.periodEnd,row.value,row.valueValid};
  }
  const auto plot=homePlot(portrait);
  observatory::label(c,plot.x,plot.y-10,plot.w,"総合指数の推移",24,style.muted);
  priceChart(c,observatoryPalette(dark),plot,points.data(),used,32,"指数");
  for(int i=0;i<3;++i){
    const int k=costHomeSeriesAt(ui,i,d.cardCount);
    if(k<0)continue;
    const auto& item=d.cards[k];
    valueCell(c,dark,portrait,i,item.itemLabel,amount(item.value,item.valueValid),item.unit);
  }
  const auto state=p?effectiveStatus(p->meta,now):effectiveStatus(d.meta.source,now);
  const char* cpiSourceName=p&&p->meta.attribution[0]?p->meta.attribution:"e-Stat / 総務省統計局";
  const char* retailSourceName=d.cardCount&&d.cards[0].meta.attribution[0]?d.cards[0].meta.attribution:"農林水産省 卸売統計";
  const std::string priceSource=d.cardCount&&std::strcmp(cpiSourceName,retailSourceName)?std::string("  ・  ")+retailSourceName:"";
  observatory::footer(c,style,portrait,notificationVisible,std::string(cpiSourceName)+" / "+(p?statusText(state):"CPI未取得")+priceSource);
}
inline bool touchFuel(FuelUi& ui,int x,int y,int comparisonCount=47){
  if(priceDirection(false,x,y)){ui.view=1-ui.view;ui.page=0;return true;}
  const int product=scenerender::rowButtonAt(fuelProductsRow,x,y,4,8);
  if(product>=0){ui.product=product;ui.page=0;return true;}
  if(ui.view==0){const int period=scenerender::rowButtonAt(fuelPeriodRow,x,y,3,8);if(period>=0){ui.period=period;return true;}}
  return comparisonTouch(ui,x,y,false,comparisonCount);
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
inline Rect priceRow(bool portrait,int index) {
  return portrait?Rect{48,450+index*101,704,97}:Rect{620,156+index*83,612,79};
}
inline void priceList(Canvas& c,const dailydata::CostOfLiving& s,int selected,int64_t now,bool dark,bool portrait) {
  const auto p=observatory::palette(dark);
  if(!s.cardCount){
    observatory::emptyState(c,p,portrait,"生活物価データ未取得","公表データを待っています。");
    return;
  }
  const auto& first=s.cards[std::clamp(selected,0,int(s.cardCount)-1)];
  const int w=portrait?704:540;
  observatory::label(c,48,portrait?215:189,w,"生活物価の品目一覧",28,p.muted);
  observatory::hero(c,p,48,346,w,amount(first.value,first.valueValid),first.unit,portrait?136:128);
  observatory::label(c,48,400,w,std::string(first.itemLabel)+"　・　"+first.geographyLabel,24,p.secondary);
  for(int i=0;i<int(s.cardCount);++i) {
    const auto& item=s.cards[i];
    const auto r=priceRow(portrait,i);
    c.rect(r.x,r.y,r.w,1,p.rule);
    observatory::label(c,r.x,r.y+35,r.w-295,item.itemLabel,26,p.ink);
    observatory::label(c,r.x+r.w-290,r.y+35,290,amount(item.value,item.valueValid)+" "+item.unit,26,p.ink,false,true);
    const auto state=effectiveStatus(item.meta,now);
    observatory::label(c,r.x,r.y+67,r.w-90,std::string(item.geographyLabel)+"　"+dateText(item.periodEnd)+"　"+frequencyLabel(item.frequency),19,p.muted);
    observatory::label(c,r.x+r.w-88,r.y+67,88,statusText(state),18,state==dailydata::Status::Fresh?p.muted:p.warn,false,true);
  }
}
inline void cost(Canvas& c,const dailydata::CostOfLiving& s,const CostUi& ui,int64_t now,bool dark){
  const auto p=observatoryPalette(dark);observatoryHeading(c,p,"生活物価",ui.view==2?"消費者物価指数":ui.view==1?"価格推移":"品目一覧",true);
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
    priceList(c,s,cardSelected,now,dark,false);
    c.text(48,664,18,"公的代表統計 / 店舗ごとの販売価格ではありません",p.muted);
  }else{
    const bool cpi=ui.view==2;
    const auto* items=cpi?s.cpiSeries:s.cards;const int count=cpi?s.cpiSeriesCount:s.cardCount;
    const int selected=std::clamp(ui.selected,0,std::max(0,count-1));const auto* chosen=count?&items[selected]:nullptr;
    const Rect seriesRow=priceSeries;
    for(int i=0;i<count;++i)dailyAction(c,p,scenerender::rowButton(seriesRow,i,count),cpi?cpiTabLabel(items[i]):items[i].itemLabel,i==selected);
    if(chosen){
      const bool yoy=cpi&&ui.cpiMetric==1;
      const auto fittedTitle=scenerender::fitText(chosen->itemLabel,535,31,22,20);
      c.text(48,188,fittedTitle.size,fittedTitle.value,p.muted);
      if(cpi){dailyAction(c,p,scenerender::rowButton(priceMetrics,0,2,8),"指数",!yoy);dailyAction(c,p,scenerender::rowButton(priceMetrics,1,2,8),"前年比",yoy);}
      const double currentValue=yoy?chosen->yearOverYearPct:chosen->value;
      const bool currentValid=yoy?chosen->yearOverYearValid:chosen->valueValid;
      const auto valueText=amount(currentValue,currentValid);
      const auto style=observatory::palette(dark);
      observatory::hero(c,style,48,342,541,valueText,yoy?"%":cpi?"指数":chosen->unit,141);
      if(cpi&&!yoy)observatory::label(c,48,374,541,chosen->unit,19,p.muted);
      observatory::label(c,48,419,541,std::string(chosen->geographyLabel)+"　"+dateText(chosen->periodEnd)+"　"+frequencyLabel(chosen->frequency),22,style.secondary);
      std::string method=chosen->surveyMethod;
      if(chosen->baseYearValid)method+=" / "+std::to_string(chosen->baseYear)+" 年基準";
      paragraph(c,48,527,18,544,2,method,p.muted);
      const auto* raw=cpi?s.cpiHistory:s.selectedSeries.points;const int n=cpi?s.cpiHistoryCount:s.selectedSeries.count;
      std::array<PriceSample,dailydata::kSelectedCostHistory> points{};size_t samples=0;
      const bool weekly=chosen->frequency==dailydata::Frequency::Weekly,daily=chosen->frequency==dailydata::Frequency::Daily;
      constexpr int dailyWindows[]={7,14,30},weeklyWindows[]={13,26,52},monthlyWindows[]={12,24};
      const int* windows=daily?dailyWindows:weekly?weeklyWindows:monthlyWindows;
      const int options=daily||weekly?3:2;const int period=std::clamp(ui.period,0,options-1),window=windows[period];
      const Rect periods=pricePeriods;
      for(int i=0;i<options;++i){const auto label=std::to_string(windows[i])+(daily?"日":weekly?"週":"か月");dailyAction(c,p,scenerender::rowButton(periods,i,options,8),label.c_str(),period==i);}
      const bool matching=cpi?s.cpiSelectedSeriesValid&&!std::strcmp(s.cpiSelectedSeriesId,chosen->seriesId):s.selectedSeries.definitionValid&&!std::strcmp(s.selectedSeries.definition.seriesId,chosen->seriesId);
      if(matching)for(int i=0;i<n;++i){const bool valid=yoy?raw[i].yearOverYearValid:raw[i].valueValid;points[samples++]={raw[i].periodEnd,yoy?raw[i].yearOverYearPct:raw[i].value,valid};}
      size_t first=samples>size_t(window)?samples-window:0;
      observatory::label(c,635,188,597,cpi?(yoy?"前年比の推移":"消費者物価指数の推移"):
         std::string(frequencyLabel(chosen->frequency))+"の価格推移",26,p.ink);
      priceChart(c,p,{603,193,650,cpi?199:242},points.data()+first,samples-first,daily?1:weekly?8:32,yoy?"%":cpi?"指数":chosen->unit);
      if(cpi)marketRow(c,style,635,399,597,chosen->itemLabel,valueText+(yoy?" %":" 指数"));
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
      paragraph(c,48,745,17,1184,1,text,p.muted);
    }else paragraph(c,48,745,17,1184,1,"CPIデータ未取得 / 出典・公表日未確認",p.muted);
  }else if(activeMeta)sourceLine(c,p,*activeMeta,745,1184,now);
  else if(ui.view!=0)paragraph(c,48,745,17,1184,1,"価格データ未取得 / 出典・公表日未確認",p.muted);
  if(ui.view==0){constexpr const char* labels[]={"品目一覧","価格推移","CPI"};dailyTabs(c,p,labels,ui.view);}
  else observatory::detailActions(c,observatory::palette(dark),false);
}
inline bool touchCost(const dailydata::CostOfLiving& s,CostUi& ui,int x,int y){
  if(ui.view==0){if(const int tab=scenerender::tabAt(x,y,3);tab>=0){ui.view=tab;ui.selected=0;return true;}}
  else if(const int dir=priceDirection(false,x,y)){ui.view=(ui.view+dir+3)%3;ui.selected=0;return true;}
  if(ui.view==2){const int metric=scenerender::rowButtonAt(priceMetrics,x,y,2,8);if(metric>=0){ui.cpiMetric=metric;return true;}}
  if(ui.view==0){
    for(int i=0;i<int(s.cardCount);++i)if(priceRow(false,i).contains(x,y)){
      ui.selected=i;ui.view=1;return true;
    }
  }
  if(ui.view!=0){const int count=ui.view==2?s.cpiSeriesCount:s.cardCount;const int selected=scenerender::rowButtonAt(priceSeries,x,y,count);if(selected>=0){ui.selected=selected;return true;}}
  if(ui.view!=0){
    const int count=ui.view==2?s.cpiSeriesCount:s.cardCount;
    if(!count)return false;
    const int index=ui.selected<0?0:ui.selected>=count?count-1:ui.selected;
    const auto freq=ui.view==2?s.cpiSeries[index].frequency:s.cards[index].frequency;
    const int options=freq==dailydata::Frequency::Monthly?2:3;
    const int period=scenerender::rowButtonAt(pricePeriods,x,y,options,8);
    if(period>=0){ui.period=period;return true;}
  }
  return false;
}

inline const char* wbgtLabel(double value){return value>=31?"危険":value>=28?"厳重警戒":value>=25?"警戒":"注意";}
inline Color wbgtColor(double value){return rgb(value>=31?0xffa58f:value>=28?0xe7a567:value>=25?0xe2bd67:0x73e2bf);}
inline void outdoor(Canvas& c,const dailydata::OutdoorConditions& s,const OutdoorUi& ui,int64_t now,bool dark,
                    bool wbgtEnabled=true,bool portrait=false){
  const auto p=observatoryPalette(dark);
  const auto style=observatory::palette(dark);
  const auto content=outdoorContent(s,now,wbgtEnabled);
  const auto place=home::locationFreshness(now,s.locationAt);
  const auto& current=s.weather.current;
  const auto& wbgt=s.wbgtObserved;
  const bool valid=content.wbgt.time>0;
  const auto apparent=content.current&&current.apparentTemperatureValid?outdoorTemperature(current.apparentTemperatureC)+"°C":"--";
  const auto uv=amount(current.uvIndex,content.current&&current.uvIndexValid);
  const auto heat=amount(content.wbgt.value,valid);
  const bool showUv=ui.metric==1,showHeat=ui.metric==2,showHumidity=ui.metric==3;
  const auto humidity=content.humidity?number(current.humidityPct)+"%":"--";
  const auto* uvMax=content.forecast?outdoorTodayUv(s.weather,now):nullptr;
  constexpr const char* chartLabels[]={"体感温度","紫外線 / UV","WBGT予報","相対湿度"};
  const auto name=chartLabels[std::clamp(ui.metric,0,3)];
  const auto location=home::locationTitle(s.location[0]?s.location:"地点未確認",place);
  observatory::header(c,style,portrait,"屋外環境",location+"　"+place.status,place.warning,true);
  const int w=portrait?704:550;
  observatory::label(c,48,192,w,showHeat?"暑さ指数  /  WBGT":name,29,style.muted);
  const auto mainValue=showUv?uv:showHeat?heat:showHumidity?amount(current.humidityPct,content.humidity,0):
    content.current&&current.apparentTemperatureValid?outdoorTemperature(current.apparentTemperatureC):"--";
  observatory::hero(c,style,48,346,w,mainValue,showUv||mainValue=="--"?"":showHumidity?"%":"°C",portrait?150:136);
  const auto heatStatus=valid?(content.wbgt.forecast?"予報":wbgtLabel(content.wbgt.value)):outdoorWbgtStatus(s,now,wbgtEnabled);
  const auto model=content.current?"モデル値 "+timeText(current.time):std::string("モデル時刻未確認");
  const auto stamp=valid?timeText(content.wbgt.time)+(content.wbgt.forecast?" 予報":
      " 観測 / "+amount(wbgt.distanceKm,wbgt.distanceValid)+" km"):std::string{};
  const auto heatNote=stamp.empty()?std::string(heatStatus):std::string(heatStatus)+"　"+stamp;
  observatory::label(c,48,400,w,showHeat?heatNote:model,23,
    showHeat&&valid?wbgtColor(content.wbgt.value):style.secondary);
  valueCell(c,dark,portrait,0,"外気温",amount(current.temperatureC,content.current&&current.temperatureValid)+"°C",
    "湿度 "+humidity+"　降水 "+amount(current.precipitationPct,content.current&&current.precipitationValid,0)+"%");
  valueCell(c,dark,portrait,1,"風速",amount(current.windKmh/3.6,content.current&&current.windValid)+" m/s",
    "突風 "+amount(current.windGustKmh/3.6,content.current&&current.windGustValid)+" m/s");
  valueCell(c,dark,portrait,2,showUv?"体感温度":"紫外線 UV",showUv?apparent:uv,"UV 今日の最大予報 "+(uvMax?number(uvMax->uvIndexMax,1):"--"));
  valueCell(c,dark,portrait,3,showHeat?"体感温度":"暑さ指数 WBGT",showHeat?apparent:heat,
    showHeat?model:heatNote);
  const auto plot=portrait?Rect{48,733,704,313}:Rect{635,204,597,396};
  observatory::label(c,plot.x,plot.y-10,plot.w,showHumidity?"相対湿度（%）":name,24,style.muted);
  std::array<scenerender::ChartPoint,24> points{};
  size_t count=0;
  float lo=0,hi=showUv?10:showHumidity?100:40;
  if(showHeat) {
    const auto period=outdoorWbgtPeriod(s.wbgtMeta,now);
    if(!place.expired&&wbgtEnabled&&period!=WbgtPeriod::Closed&&period!=WbgtPeriod::Unconfirmed&&
       wbgtSourceFresh(s.wbgtMeta,now))for(size_t i=0;i<s.wbgtForecastCount;++i) {
      const auto& item=s.wbgtForecast[i];
      if(item.time<home::hourStart(now))continue;
      const bool present=item.valueValid&&wbgtSourceFresh(item.meta,now);
      points[count++]={item.time,float(item.value),present,true};
      if(present)hi=std::max(hi,float(item.value));
    }
  } else if(content.forecast)for(size_t i=0;i<s.weather.hourCount;++i) {
    const auto& item=s.weather.hourly[i];
    if(item.time<home::hourStart(now))continue;
    const auto value=showHumidity?item.humidityPct:showUv?item.uvIndex:item.apparentTemperatureC;
    const bool present=showHumidity?item.humidityValid:showUv?item.uvIndexValid:item.apparentTemperatureValid;
    points[count++]={item.time,float(value),present,item.time>now};
    if(present&&!showHumidity){lo=std::min(lo,float(value));hi=std::max(hi,float(value));}
  }
  chart(c,p,plot,points.data(),count,now,lo,hi,style.secondary,false,home::hourSeconds,true);
  const bool alert=!place.expired&&outdoorAlertActive(s.alert,now,wbgtEnabled);
  observatory::label(c,48,portrait?1184:690,portrait?704:1184,alert?
      std::string(s.alert.level)+" / "+s.alert.area+(s.alert.validUntilValid?"　期限 "+timeText(s.alert.validUntil):""):
      "環境省 WBGT / Open-Meteo モデル / 公式警戒情報未確認",18,alert?style.warn:p.muted);
  if(portrait)for(int i=0;i<4;++i)
    dailyAction(c,p,scenerender::rowButton({36,1076,728,62},i,4,10),chartLabels[i],i==ui.metric);
  else dailyTabs(c,p,chartLabels,ui.metric);
}
inline bool touchOutdoor(OutdoorUi& ui,int x,int y){const int tab=scenerender::tabAt(x,y,4);if(tab<0)return false;ui.metric=tab;return true;}

} // namespace pixovue::daily_render
