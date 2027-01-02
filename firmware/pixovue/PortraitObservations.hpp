#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
// Keep the Equal Earth aspect ratio, with clearance for selected edge markers.
inline constexpr Rect earthMap{48,165,704,400};
inline constexpr Rect earthHomeMap{48,165,704,400};
inline constexpr Rect earthCategories{48,773,704,51};
inline constexpr Rect earthList{48,835,704,246};
inline constexpr int earthRows=scenerender::eventRows;
inline constexpr Rect earthButton(int column) {
  const auto box=observatory::detailAction(true,column);
  return {box.x,box.y,box.w,box.h};
}
inline constexpr Rect earthBack=earthButton(0),earthNext=earthButton(2);
inline Rect earthRow(int i) {
  constexpr int pitch=earthList.h/earthRows;
  return {earthList.x,earthList.y+i*pitch,earthList.w,pitch-6};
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
                  bool dark,bool detail,const uint8_t* image=nullptr,size_t bytes=0,bool notification=false,const Data* astro=nullptr) {
  if(ui.view==1)return scenerender::satelliteView(c,d.satellite,now,dark,true,notification,image,bytes,ui.fullSatellite);
  using scenerender::timeText;
  auto p=controls::palette(dark);
  home::background(c,Tone::Green,dark);
  p.land=rgb(dark?0x436761:0x59857d);
  p.sea=rgb(dark?0x10262f:0x15323c);
  p.grid=rgb(dark?0x253e44:0x2c4b52);
  if(ui.view==2){
    observatory::header(c,observatory::palette(dark),true,"昼夜境界","太陽位置から算出　・　Natural Earth / Equal Earth");
    scenerender::world(c,p,earthHomeMap,dark,true);
    scenerender::solarOverlay(c,earthHomeMap,now);
    return scenerender::solarReading(c,true,dark,notification,now,astro);
  }
  if(dark){p.sea=rgb(0x0f1b1c);p.land=rgb(0x263b37);p.grid=rgb(0x324440);}
  const bool visible=scenerender::earthDataVisible(d,now);
  const auto earthContext=visible?"自然現象 / NASA EONET":"NASA EONET　・　自然現象データ未取得";
  if(detail)observatory::header(c,observatory::palette(dark),true,"地球観測",visible?"事象の詳細":earthContext,!visible,true);
  else observatory::header(c,observatory::palette(dark),true,"地球観測",earthContext,!visible);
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
    if(detail){
      scenerender::eventSummary(c,observatory::palette(dark),item,true);
    }else{
      const auto style=observatory::palette(dark);
      for(int i=0;i<std::min(count,4);++i) {
        const auto& event=d.events[indices[i]];
        const int y=625+i*105;
        c.rect(48,y,704,1,style.rule);
        observatory::label(c,48,y+37,501,event.title,26,style.ink);
        const auto lat=event.latitudeValid&&event.longitudeValid?
          number(std::abs(event.latitude),1)+(event.latitude<0?"° S":"° N"):std::string("位置未取得");
        observatory::label(c,550,y+37,202,lat,25,event.latitudeValid&&event.longitudeValid?style.ink:style.warn,false,true);
        observatory::label(c,48,y+69,704,std::string(scenerender::earthCategories[scenerender::eventCategory(event.category)])+
            "　・　観測 "+timeText(event.observedAt),20,style.muted);
      }
    }
  } else centered(c,686,visible?"該当する自然現象なし":"自然現象データ未取得",33);
  if(detail){
    for(int i=0;i<6;++i){
      const auto box=controls::rowButton(earthCategories,i,6,10);
      observatory::action(c,observatory::palette(dark),box.x,box.y,box.w,box.h,
        scenerender::earthCategories[i],ui.category==i);
    }
    for(int i=first;i<limit;++i){
      const auto row=earthRow(i-first);
      const auto& item=d.events[indices[i]];
      c.rect(row.x,row.y,row.w,indices[i]==selected?3:1,indices[i]==selected?p.accent:p.grid);
      label(c,row.x,row.y+30,row.w,item.title,25,ink);
      const auto coordinate=item.latitudeValid&&item.longitudeValid?
        "　"+number(item.latitude,2)+"°, "+number(item.longitude,2)+"°":"";
      label(c,row.x,row.y+60,row.w,timeText(item.observedAt)+coordinate,20,muted);
    }
    observatory::detailActions(c,observatory::palette(dark),true,count>earthRows);
  }else for(int i=0;i<3;++i){
    const auto box=observatory::detailAction(true,i);
    const auto style=observatory::palette(dark);
    c.rect(box.x,box.y,box.w,1,style.rule);
    const int category=visible?scenerender::earthHomeCategoryAt(d,i):-1;
    if(category>=0)observatory::label(c,box.x,box.y+37,box.w,category?scenerender::earthCategories[category]:"事象一覧",23,style.accent,true);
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
  scenerender::airPanel(c,d,ui,now,dark,true,detail,notification);
}

inline spacehome::DetailTarget spaceDetailAt(spacehome::Family family,bool primary,bool proton,int x,int y) {
  using Target=spacehome::DetailTarget;
  if(spacePrimary.contains(x,y)||spaceChart.contains(x,y)||spaceNavigation[0].contains(x,y))
    return primary?spacehome::detailTarget(family):Target::None;
  if(spaceMetrics[0].contains(x,y))return Target::Flare;
  if(spaceMetrics[1].contains(x,y))return Target::Wind;
  if(spaceMetrics[2].contains(x,y))return Target::Magnetic;
  if(spaceMetrics[3].contains(x,y))return proton?Target::Radiation:Target::None;
  if(spaceFamilies[0].contains(x,y))return Target::Radio;
  if(spaceFamilies[1].contains(x,y))return Target::Geomagnetic;
  if(spaceFamilies[2].contains(x,y))return Target::Ionosphere;
  if(spaceNavigation[1].contains(x,y))return Target::Aurora;
  if(spaceNavigation[2].contains(x,y))return Target::AlertsHistory;
  return Target::None;
}
inline bool touchSpace(scenerender::SpaceUi& ui,int x,int y) {
  const int tab=controls::rowButtonAt(detailsTabs,x,y,5,10);
  if(tab<0)return false;
  ui={tab,scenerender::SpaceObservation::Overview};
  return true;
}
inline void spaceHome(Canvas& c,const spacehome::Model& model,int64_t now,bool dark,bool notification=false) {
  const auto p=observatory::palette(dark);
  const auto& primary=model.primary;
  const auto& selectedRow=model.rows[std::min<size_t>(model.selectedRow,std::size(model.rows)-1)];
  observatory::header(c,p,true,"宇宙天気","観測　・　"+(model.synthetic?std::string("合成データ"):std::string("NOAA SWPC")));
  const Color valueColor=primary.state==spacehome::ValueState::Current?p.ink:p.muted;
  observatory::label(c,48,165,704,primary.summary,25,p.muted);
  observatory::label(c,48,345,480,primary.value[0]?primary.value:"--",142,valueColor);
  if(primary.unit[0]&&primary.family!=spacehome::Family::Geomagnetic)
    observatory::label(c,480,345,272,primary.unit,24,p.muted);
  observatory::label(c,48,402,704,selectedRow.status[0]?selectedRow.status:
    primary.state==spacehome::ValueState::Current?"観測":"現況未確認",22,p.secondary);
  if(primary.observedAt)observatory::label(c,48,431,704,
    std::string(primary.origin==spacehome::Origin::Official||primary.origin==spacehome::Origin::Published?"発表 ":
      primary.origin==spacehome::Origin::Estimated?"推定 ":"観測 ")+spacehome::localTime(primary.observedAt)+" JST",16,p.faint);

  const auto* flare=spacehome::rowForFamily(model,spacehome::Family::Flare);
  struct Item {std::string_view label,value,unit;spacehome::ValueState state;};
  const std::array<Item,4> items{{
    {flare?std::string_view(flare->label):std::string_view("GOES X線"),flare?std::string_view(flare->value):std::string_view("--"),{},flare?flare->state:spacehome::ValueState::Unknown},
    {model.auxiliary[0].label,model.auxiliary[0].value,model.auxiliary[0].unit,model.auxiliary[0].state},
    {model.auxiliary[1].label,model.auxiliary[1].value,model.auxiliary[1].unit,model.auxiliary[1].state},
    {model.auxiliary[2].label,model.auxiliary[2].value,model.auxiliary[2].unit,model.auxiliary[2].state},
  }};
  for(size_t i=0;i<items.size();++i){
    const auto& item=items[i];
    const auto color=item.state==spacehome::ValueState::Current?p.ink:p.muted;
    const auto b=spaceMetrics[i];
    observatory::label(c,b.x,b.y+34,b.w,item.label,22,p.muted);
    observatory::label(c,b.x,b.y+82,b.w,std::string(item.value)+(item.unit.empty()?"":" "+std::string(item.unit)),31,color);
  }

  const bool flareFamily=primary.family==spacehome::Family::Flare||primary.family==spacehome::Family::Radio;
  const bool proton=primary.family==spacehome::Family::Radiation;
  const bool kp=primary.family==spacehome::Family::Geomagnetic;
  const bool logarithmic=flareFamily||proton;
  const int64_t window=(flareFamily||proton)?24*3600:48*3600;
  int64_t end=now;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i)
    if(model.trend[i].valid&&model.trend[i].forecast&&model.trend[i].at>now)end=std::max(end,model.trend[i].at);
  const int64_t start=spacehome::trendStart(model,now,window,logarithmic);
  const float minAxis=flareFamily?-8.f:proton?-2.f:0.f;
  const float maxAxis=flareFamily?-3.f:proton?5.f:kp?9.f:9.f;
  const int left=112,right=730,top=754,bottom=1015;
  observatory::label(c,48,708,704,primary.family==spacehome::Family::Flare?"X線の推移 / 24時間":
    proton?"陽子フラックスの推移 / 24時間":kp?"地磁気活動の推移 / Kp":"観測推移",22,p.muted);
  const auto xAt=[&](int64_t at){return left+int(std::clamp<double>(double(at-start)/double(std::max<int64_t>(1,end-start)),0,1)*(right-left));};
  const auto yAt=[&](float raw){float value=raw;if(logarithmic){if(raw<=0)return bottom;value=std::log10(raw);}return bottom-int(std::clamp((value-minAxis)/(maxAxis-minAxis),0.f,1.f)*(bottom-top));};
  for(int i=0;i<=2;++i){const int y=top+i*(bottom-top)/2;c.line({left,y},{right,y},p.rule,1);
    const float value=maxAxis-i*(maxAxis-minAxis)/2;observatory::label(c,48,y+6,left-60,
      logarithmic?"1e"+pixovue::number(value,value==std::floor(value)?0:1):pixovue::number(value,value==std::floor(value)?0:1),15,p.faint,false,true);}
  Point previous{};int64_t previousAt=0;bool priorForecast=false;int observed=0,forecast=0;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i){
    const auto& item=model.trend[i];
    if(!item.valid||item.at<start||item.at>end||!std::isfinite(item.value)||(logarithmic&&item.value<=0)){previousAt=0;continue;}
    const Point point{xAt(item.at),yAt(item.value)};
    if(previousAt>0&&item.at>previousAt&&item.forecast==priorForecast){
      if(item.forecast)observatory::dashed(c,previous,point,p.accent,2);else c.line(previous,point,p.secondary,3);
    }
    c.circle(point,3,item.forecast?p.accent:p.secondary);
    if(item.forecast)++forecast;else ++observed;
    previous=point;previousAt=item.at;priorForecast=item.forecast;
  }
  if(!observed&&!forecast)observatory::label(c,left,880,right-left,"履歴未取得",20,p.muted,true);
  c.line({xAt(now),top},{xAt(now),bottom},p.faint,1);
  const std::array<int64_t,3> ticks{start,now,end};
  const std::array<std::string,3> tickLabels{{spacehome::localTime(start),"現在 "+spacehome::localTime(now),"＋"+number(float(end-now)/3600,(end-now)%3600?1:0)+"h"}};
  for(size_t i=0;i<ticks.size();++i){
    if(i==2&&end==now)continue;
    const int x=xAt(ticks[i]);const int labelX=i==0?left:i==1?x-136:right-96;
    observatory::label(c,labelX,1044,i==1?128:96,tickLabels[i],15,p.faint,false,i!=0);}
  c.line({left,bottom},{right,bottom},p.rule,1);
  constexpr spacehome::Family otherFamilies[]={spacehome::Family::Radio,spacehome::Family::Geomagnetic,spacehome::Family::Ionosphere};
  for(size_t i=0;i<std::size(otherFamilies);++i){
    const auto* row=spacehome::rowForFamily(model,otherFamilies[i]);
    if(row)observatory::label(c,spaceFamilies[i].x,spaceFamilies[i].y+32,spaceFamilies[i].w-6,std::string(row->label)+"　"+row->value,14,p.faint);
  }
  c.line({48,1096},{752,1096},p.rule,1);
  constexpr const char* actions[]={"観測","オーロラ","速報"};
  for(int i=0;i<3;++i){
    const auto b=spaceNavigation[i];
    if(i)c.line({b.x,b.y+11},{b.x,b.y+b.h-1},p.rule,1);
    observatory::label(c,b.x,b.y+41,b.w,actions[i],18,p.accent,true);
  }
  observatory::footer(c,p,true,notification,std::string(model.footerLeft)+"　"+model.footerRight+(model.synthetic?"　合成データ":""));
}
inline void spaceDomestic(Canvas& c,const Palette&,const spacealert::NictPublicSnapshot& n,int64_t now) {
  using namespace spacealert::render;
  const bool imported=importedWdc(&n), visible=imported||(n.valid&&n.synthetic);
  label(c,48,195,704,imported?"NICT WDC アーカイブ":n.synthetic?"合成データ":"観測データ未取得",29,visible?info:caution);
  constexpr const char* stationIds[]={"WK546","TO536","YG431","OK426"};
  featureValue(c,48,352,704,std::to_string(std::size(stationIds)),"局",171,52,ink,muted);
  for(int i=0;i<4;++i){
    const int y=372+i*65;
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
    line(c,y);
    label(c,48,y+27,430,nictStationName(stationIds[i]),24,ink);
    label(c,752,y+29,270,text,25,info,true);
    label(c,48,y+52,704,at?(archived?"過去の観測 ":"観測 ")+localTime(at):"観測時刻未取得",17,muted);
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
  c.fill(observatory::palette(dark).bg);
  if(!detail){spaceHome(c,model,now,dark,notification);return;}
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
    const size_t count=current&&state!=spacealert::Coverage::Disabled?
      (ui.view==3?alerts->recentCount:alerts->activeCount):0;
    label(c,48,196,704,ui.view==3?"受信した速報履歴":"受信した掲載速報",28,muted);
    featureValue(c,48,354,704,current&&state!=spacealert::Coverage::Disabled?std::to_string(count):"--","件",168,49,ink,muted);
    label(c,48,401,704,spacealert::render::coverageLabel(state),25,state==spacealert::Coverage::Fresh?info:caution);
    label(c,48,433,704,"最終取得 "+spacealert::render::localTime(current?alerts->snapshotAt:0),19,muted);
    if(!count)label(c,48,553,704,ui.view==3?"履歴はありません":"有効な速報を確認できません",27);
    for(size_t i=0;i<std::min<size_t>(count,8);++i){
      const auto& event=ui.view==3?alerts->recent[i]:alerts->active[i];
      const int y=453+int(i)*72;
      const bool official=event.origin==spacealert::Origin::Official;
      const auto color=official?info:normal;
      line(c,y);
      label(c,48,y+26,425,event.summaryJa,24,ink);
      label(c,752,y+26,265,std::string(spacealert::render::lifecycleLabel(event.lifecycle))+" "+std::to_string(event.level),21,color,true);
      label(c,48,y+53,704,std::string(spacealert::render::originLabel(event))+"　"+
        (official?"発表 ":"観測 ")+spacealert::render::localTime(official?event.issuedAt:event.evidenceAt)+"　"+event.sourceRef,17,muted);
    }
    if(alerts&&(alerts->truncated||count>8))label(c,right,1049,width,"一部のみ表示",19,caution,true);
  }else if(ui.view==1) {
    int maximum=-1;
    if(d.auroraValid&&scenerender::within(now,d.auroraAt,43200))
      for(size_t i=0;i<std::min<size_t>(size_t(d.auroraRows)*d.auroraColumns,scenedata::kAuroraCells);++i)
        if(d.aurora[i]<=100)maximum=std::max(maximum,int(d.aurora[i]));
    scenerender::polar(c,p,d,{400,467},267,true,now);
    c.rect(345,438,110,55,rgb(0x101819));
    c.text(400,476,27,"北極",rgb(0xf3f3e7),false,true);
    label(c,48,801,704,"OVATION 格子の最大予測確率",25,muted);
    featureValue(c,48,912,512,maximum>=0?std::to_string(maximum):"--","%",115,38,ink,muted);
    label(c,48,956,494,"モデル時刻　"+scenerender::observedText(now,d.auroraAt,5400),21,muted);
    label(c,48,1004,494,"地上での可視性を保証しません",23,muted);
    scenerender::polar(c,p,d,{658,917},93,false,now);
    c.rect(610,889,96,47,rgb(0x101819));
    c.text(658,922,20,"南極",rgb(0xf3f3e7),false,true);
  }else if(ui.observation==Observation::Radiation){
    const bool known=d.protonValid&&d.protonObservedAt>0&&d.protonObservedAt<=now;
    const bool fresh=known&&d.meta.available&&!d.meta.stale&&now-d.protonObservedAt<=1200;
    label(c,48,206,704,"陽子フラックス　>=10 MeV",30);
    featureValue(c,48,350,704,known?number(d.protonPfu,1):"--","PFU",147,42,fresh?ink:muted,muted);
    centered(c,418,"観測 "+scenerender::observedText(now,d.protonObservedAt,1200),25);
    std::array<scenerender::ChartPoint,scenedata::kProtonSeries> series{};
    size_t count=0;
    for(size_t i=0;i<d.protonHistoryCount&&i<std::size(d.protonHistory);++i){
      const auto& point=d.protonHistory[i];
      if(scenerender::within(now,point.at,86400))series[count++]={point.at,point.pfu,point.valid,false};
    }
    scenerender::spaceCompanions(c,p,d,now,472,704);
    label(c,48,672,704,"過去24時間 / 対数表示",26,info);
    scenerender::chart(c,p,{48,689,704,218},series.data(),count,now,-2,5,info,true,3600);
    const bool usable=alerts&&alerts->valid&&coverage!=spacealert::Coverage::Disabled;
    const spacealert::Event* recent=nullptr;
    if(usable)for(size_t i=alerts->recentCount;i>0;--i)if(!strcmp(alerts->recent[i-1].family,"radiation")){
      recent=&alerts->recent[i-1];break;
    }
    if(recent)spacealert::render::eventCard(c,p,*recent,48,929,704);
    else scenerender::spaceReadingRow(c,p,{48,937,704,89},"測定エネルギー",">=10 MeV",
      "表示できる速報・履歴がありません");
  }else if(ui.observation==Observation::Solar){
    const bool xray=d.xrayValid&&scenerender::within(now,d.xrayAt,300);
    const bool wind=d.solarWindValid&&scenerender::within(now,d.solarWindAt,3600);
    label(c,48,206,704,"GOES X線 / 0.1-0.8 nm",32);
    featureValue(c,48,350,704,xray?d.xrayClass:"--",{},147,0,xray?caution:muted,muted);
    centered(c,417,(xray?"長波長X線の相当クラス　":"現況未確認　")+
      scenerender::observedText(now,d.xrayAt,300),24);
    scenerender::spaceCompanions(c,p,d,now,472,704);
    label(c,48,672,704,"X線強度 W/m2　過去24時間",26,info);
    scenerender::spaceXrayChart(c,p,d,{48,689,704,218},now);
    scenerender::spaceReadingRow(c,p,{48,929,704,69},"電波環境","公式発表は速報・履歴");
    label(c,48,1016,704,wind?"太陽風 観測 "+scenerender::observedText(now,d.solarWindAt,3600):"太陽風は未取得",19);
  }else if(ui.observation==Observation::Geomagnetic){
    const bool observed=d.kp.kind==scenedata::KpKind::Observed;
    const int age=observed?14400:5400;
    const bool kp=d.kp.valid&&(observed||d.kp.kind==scenedata::KpKind::Estimated)&&
      scenerender::within(now,d.kp.time,age);
    const bool field=scenerender::within(now,d.magneticAt,3600);
    label(c,48,206,704,"地磁気活動",32);
    featureValue(c,48,350,704,kp?number(d.kp.value,1):"--","Kp",147,42,kp&&d.kp.value>=5?caution:ink,muted);
    centered(c,417,std::string(kp?scenerender::kpKind(d.kp.kind):"現況未確認")+"　"+
      scenerender::observedText(now,d.kp.time,age),24);
    scenerender::spaceCompanions(c,p,d,now,472,704);
    label(c,48,672,704,"Kp　過去48時間・予報",26,info);
    scenerender::spaceKpChart(c,p,d,{48,689,704,218},now);
    scenerender::spaceReadingRow(c,p,{48,929,704,69},"惑星間磁場 Bt",
      field&&d.magneticBtValid?number(d.magneticBt,1)+" nT":"未取得",
      "実線 観測・推定 / 点線 予報");
  }else {
    const bool kp=d.kp.valid&&scenerender::within(now,d.kp.time,43200);
    const bool xray=d.xrayValid&&scenerender::within(now,d.xrayAt,43200);
    label(c,48,191,704,"地磁気 Kp",29,muted);
    featureValue(c,48,288,704,kp?number(d.kp.value,1):"--","Kp",108,36,ink,muted);
    label(c,752,295,310,kp?scenerender::kpKind(d.kp.kind):"未取得",21,muted,true);
    scenerender::spaceKpChart(c,p,d,{48,330,704,238},now);
    label(c,48,648,704,"GOES X線　・　過去24時間",29,muted);
    featureValue(c,48,733,704,xray?d.xrayClass:"--",{},98,0,ink,muted);
    scenerender::spaceXrayChart(c,p,d,{48,758,704,230},now);
    label(c,48,1040,704,"Kp 実線 観測・推定 / 点線 予報　　X線 W/m2",20,muted);
  }
  constexpr const char* labels[]={"Kp・X線","オーロラ","速報","履歴","国内電離圏"};
  const auto tabStyle=observatory::palette(dark);
  for(int i=0;i<5;++i){
    const auto b=controls::rowButton(detailsTabs,i,5,10);
    observatory::action(c,tabStyle,b.x,b.y,b.w,b.h,labels[i],i==ui.view);
  }
  footer(c,ui.view==4?"NICT WDC / ひまわりSEDA":"NOAA SWPC　・　観測と公式発表には時差があります");
}
} // namespace pixovue::portrait
