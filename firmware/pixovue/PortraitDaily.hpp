#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
inline void dailyTitle(Canvas& c,std::string_view name,std::string_view subtitle={},bool dark=true,
                       bool detail=false,bool warning=false) {
  Data theme{};
  theme.theme=dark?Theme::Dark:Theme::Light;
  const auto p=observatory::palette(theme);
  if(detail){
    c.fill(p.bg);
    observatory::label(c,184,65,568,name,32,p.ink);
    observatory::label(c,184,103,568,subtitle,20,warning?p.warn:p.muted);
    c.rect(48,123,704,1,p.rule);
  }else observatory::header(c,p,true,name,subtitle,warning);
}
inline std::string sourceText(const dailydata::SourceMeta& m,int64_t now) {
  using namespace daily_render;
  std::string text=m.attribution[0]?m.attribution:"出典未確認";
  text+="　・　";text+=statusText(effectiveStatus(m,now));
  if(m.issuedAtValid)text+="　発表 "+timeText(m.issuedAt);
  else if(m.fetchedAt>0)text+="　取得 "+timeText(m.fetchedAt);
  if(m.expiresAtValid)text+="　期限 "+timeText(m.expiresAt);
  return text;
}
template<size_t N>
inline void dailyStrip(Canvas& c,const Palette& p,Rect bar,const char* const (&labels)[N],int selected){
  for(size_t i=0;i<N;++i)
    daily_render::dailyAction(c,p,controls::rowButton(bar,int(i),int(N),10),labels[i],selected==int(i));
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
  {auto theme=Data{};theme.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(theme).bg);}
  if(detail)dailyTitle(c,name,std::string("公式運行発表　・　")+statusText(daily_render::effectiveStatus(meta,now)),dark,true);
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
    }else if(count>0){
      // Show the first report while no row has been explicitly selected.
      // Registration stays disabled until the user actually selects a route.
      const int preview=ui.selected>=0&&ui.selected<count?ui.selected:
                        region?0:std::clamp(ui.page,0,(count-1)/5)*5;
      const auto* event=eventAt(preview);
      label(c,edge,254,width,routeName(preview),40,ink);
      label(c,edge,327,width,event?railKind(event->kind):statusText(routes[preview].status),49,
            event?railColor(event->kind):muted);
      paragraph(c,edge,379,26,width,3,event?event->summary:"公式運行状態を確認できません",muted);
      label(c,edge,514,350,event&&event->issuedAtValid?"発表 "+timeText(event->issuedAt):"発表時刻未確認",23);
    }
    const int first=region?0:std::clamp(ui.page,0,std::max(0,(count-1)/5))*5;
    for(int i=0;i<5&&first+i<count;++i){
      const int index=first+i;
      const auto r=railRow(i);
      const auto* event=eventAt(index);
      const auto status=event?railKind(event->kind):statusText(routes[index].status);
      c.rect(r.x,r.y,r.w,ui.selected==index?3:1,ui.selected==index?p.accent:p.grid);
      label(c,r.x+14,r.y+34,505,routeName(index),29,ink);
      label(c,right-14,r.y+34,190,status,26,event?railColor(event->kind):muted,true);
      label(c,r.x+14,r.y+62,width-28,event?(event->section[0]?event->section:event->summary):
        routes?routes[index].operatorName:"発表時刻未確認",22);
    }
    if(!count)label(c,edge,626,width,pending?"路線一覧を取得中":region?"対象地域の路線なし・情報未取得":
      favorite?"登録路線なし":"未掲載路線の運行状態は未確認",30);
    if(routes&&ui.selected>=0&&ui.selected<count)
      daily_render::dailyAction(c,p,railFavorite,favorite?"お気に入り解除":"お気に入り登録",false);
  }
  if(detail){
    paging(c,p,ui.page,railPages(d,ui.view));
    dailyStrip(c,p,detailsTabs,{"全国","滞在地域","お気に入り","取得範囲"},ui.view);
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
  if(!detail)return daily_render::fuelHome(c,d,ui,now,dark,notification,true);
  using daily_render::fuelProduct;
  using daily_render::fuelValue;
  using daily_render::fuelLabel;
  const auto p=controls::palette(dark);
  const auto* current=fuelProduct(d.products,d.productCount,ui.product);
  const auto* national=fuelProduct(d.national,d.nationalCount,ui.product);
  const char* region=d.prefectureLabel[0]?d.prefectureLabel:"対象都道府県未確認";
  const char* unit=current&&current->unit[0]?current->unit:national&&national->unit[0]?national->unit:"";
  {auto theme=Data{};theme.theme=dark?Theme::Dark:Theme::Light;c.fill(observatory::palette(theme).bg);}
  dailyTitle(c,"燃料価格",std::string(region)+"　・　"+
    daily_render::statusText(daily_render::effectiveStatus(d.prefectureMeta,now)),dark,true);
  const auto first=std::clamp(ui.page,0,std::max(0,(int(d.comparisonCount)-1)/12))*12;
  const bool matching=int(d.comparisonProduct)==ui.product;
  if(ui.view==1) {
    const auto style=observatory::palette(dark);
    observatory::label(c,48,306,704,std::string(fuelLabel(ui.product))+"　都道府県比較",26,p.muted);
    observatory::hero(c,style,48,427,704,fuelValue(current),unit,128);
    if(matching)for(int i=0;i<12&&first+i<d.comparisonCount;++i){
      const auto& item=d.prefectureComparison[first+i];
      const int y=459+i*43;
      c.rect(48,y,704,1,p.grid);
      observatory::label(c,48,y+30,360,item.label,24,!strcmp(item.code,d.prefectureCode)?p.accent:p.ink);
      observatory::label(c,408,y+30,344,daily_render::amount(item.value,item.valueValid,ui.product==3?0:1)+" "+unit,25,p.ink,false,true);
    }
    if(!matching||!d.comparisonCount)label(c,edge,562,width,"この品目の比較を取得中・未取得",30);
    paging(c,p,ui.page,(d.comparisonCount+11)/12);
  }else{
    const auto style=observatory::palette(dark);
    observatory::label(c,48,313,704,fuelLabel(ui.product),29,style.muted);
    observatory::hero(c,style,48,437,704,fuelValue(current),unit,132);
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
    const int chartY=590;
    label(c,edge,chartY,width,"週次価格推移",32,ink);
    daily_render::priceChart(c,p,{edge,chartY+18,width,264},samples.data(),count,8,unit);
    {
      column(c,tile(0,2,889,130),"全国平均",fuelValue(national)+
        (national&&national->unit[0]?" "+std::string(national->unit):""),daily_render::dateText(d.nationalMeta.periodEnd));
      column(c,tile(1,2,889,130),"全国平均との差",comparable?number(current->value-national->value,1,true)+" "+unit:"比較未確認",
           "同じ調査週の比較");
      dailyStrip(c,p,fuelPeriods,{"13週","26週","52週"},std::clamp(ui.period,0,2));
    }
  }
  {
    dailyStrip(c,p,fuelProducts,{"レギュラー","ハイオク","軽油","灯油"},ui.product);
    dailyStrip(c,p,detailsTabs,{"価格・推移","都道府県比較"},ui.view);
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
    for(int i=0;i<d.cardCount;++i)if(daily_render::priceRow(true,i).contains(x,y)){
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
  if(!detail)return daily_render::costHome(c,d,ui,now,dark,notification,true);
  const auto p=controls::palette(dark);
  c.fill(observatory::palette(dark).bg);
  const bool cpi=ui.view==2, list=ui.view==0;
  const auto* values=cpi?d.cpiSeries:d.cards;
  const int count=cpi?d.cpiSeriesCount:d.cardCount;
  const int index=std::clamp(ui.selected,0,std::max(0,count-1));
  const auto* chosen=index>=0&&index<count?&values[index]:nullptr;
  const bool yoy=cpi&&ui.cpiMetric==1;
  dailyTitle(c,"生活物価",list?daily_render::costListStatus(d,now):cpi?"消費者物価指数":"公式価格統計",dark,true);
  if(list){
    daily_render::priceList(c,d,ui.selected,now,dark,true);
  }else {
    for(int i=0;i<count;++i){
      daily_render::dailyAction(c,p,livingSeriesCard(i,count),
        cpi?daily_render::cpiTabLabel(values[i]):values[i].itemLabel,index==i);
    }
    const auto style=observatory::palette(dark);
    const int heading=count>3?385:330;
    observatory::label(c,48,heading,704,chosen?chosen->itemLabel:cpi?"CPI未取得":"価格系列未取得",29,style.muted);
    observatory::hero(c,style,48,heading+111,704,chosen?daily_render::amount(yoy?chosen->yearOverYearPct:chosen->value,
      yoy?chosen->yearOverYearValid:chosen->valueValid):"--",chosen?(yoy?"%":cpi?"":chosen->unit):"",118);
    if(cpi&&chosen&&!yoy)observatory::label(c,48,heading+139,704,chosen->unit,19,style.faint);
    if(chosen){
      const auto status=daily_render::statusText(daily_render::effectiveStatus(chosen->meta,now));
      centered(c,646,std::string(chosen->geographyLabel)+"　"+daily_render::dateText(chosen->periodEnd)+
        "　"+status,24);
      const auto freq=chosen->frequency;
      const bool daily=freq==dailydata::Frequency::Daily,weekly=freq==dailydata::Frequency::Weekly;
      constexpr int day[]={7,14,30},week[]={13,26,52},month[]={12,24};
      const int* windows=daily?day:weekly?week:month;
      const int options=periodChoices(freq),period=std::clamp(ui.period,0,options-1);
      {
        if(cpi)dailyStrip(c,p,livingMetrics,{"指数","前年比"},ui.cpiMetric);
        for(int i=0;i<options;++i){
          const auto name=std::to_string(windows[i])+(daily?"日":weekly?"週":"か月");
          daily_render::dailyAction(c,p,controls::rowButton(livingPeriods,i,options,10),name.c_str(),period==i);
        }
      }
      const bool matching=cpi?d.cpiSelectedSeriesValid&&!strcmp(d.cpiSelectedSeriesId,chosen->seriesId):
        d.selectedSeries.definitionValid&&!strcmp(d.selectedSeries.definition.seriesId,chosen->seriesId);
      const auto* raw=cpi?d.cpiHistory:d.selectedSeries.points;
      const int n=cpi?d.cpiHistoryCount:d.selectedSeries.count;
      std::array<daily_render::PriceSample,dailydata::kSelectedCostHistory> points{};
      size_t used=0;
      if(matching)for(int i=std::max(0,n-windows[period]);i<n&&used<points.size();++i)
        points[used++]={raw[i].periodEnd,yoy?raw[i].yearOverYearPct:raw[i].value,yoy?raw[i].yearOverYearValid:raw[i].valueValid};
      const int chartY=702;
      label(c,edge,chartY,width,cpi?"指数の推移":"価格の推移",29,ink);
      daily_render::priceChart(c,p,{edge,chartY+16,width,294},points.data(),used,
        daily?1:weekly?8:32,yoy?"%":chosen->unit);
      if(chosen->surveyMethod[0])label(c,edge,1030,width,chosen->surveyMethod,22);
    }
  }
  dailyStrip(c,p,detailsTabs,{"品目一覧","価格推移","CPI"},ui.view);
  footer(c,list?"公的代表統計　・　個別店舗の販売価格ではありません":chosen?sourceText(chosen->meta,now):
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
  if(!detail)return daily_render::outdoorHome(c,d,ui,now,dark,notification,wbgtEnabled,true);
  daily_render::outdoor(c,d,ui,now,dark,wbgtEnabled,true);
}
} // namespace pixovue::portrait
