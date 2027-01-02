#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
// Keep the Equal Earth aspect ratio, with clearance for selected edge markers.
inline constexpr Rect earthMap{14,193,772,382};
inline constexpr Rect earthHomeMap{14,237,772,388};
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
  title(c,"衛星画像","",false);
  label(c,edge,191,width,"ひまわり / 赤外輝度画像",30,muted);
    constexpr Rect frame{144,316,512,512};
    const bool shown=image&&bytes&&scenerender::satelliteMetadataValid(sat,now)&&
      c.mapPng(frame.x,frame.y,frame.w,frame.h,image,bytes);
    const auto state=scenerender::satelliteImageState(sat,now,image&&bytes,shown);
    centered(c,244,sat.japanRegion?"日本周辺":"アジア・西太平洋",42,ink);
    if(state!=scenerender::SatelliteImageState::Current)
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
    title(c,"昼夜境界","",false);
    label(c,edge,191,width,"太陽位置から算出",30,muted);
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
  const auto earthContext=visible?"自然現象 / NASA EONET":"NASA EONET　・　自然現象データ未取得";
  title(c,"地球観測",detail?earthContext:"",detail);
  if(!detail)label(c,edge,190,width,earthContext,30,muted);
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
      label(c,edge,690,width,"選択中の事象",31,muted);
      int px=48;
      while(px>40&&measure(item.title,px)>704)--px;
      const auto lines=uitext::wrapPixels(item.title,704,px,2);
      const int firstLine=lines.size()==1?804:773;
      for(size_t i=0;i<lines.size();++i)c.text(400,firstLine+int(i)*62,px,lines[i],ink,false,true);
      const auto eventTone=mix(scenerender::eventColor(scenerender::eventCategory(item.category)),ink,.42f);
      label(c,edge,903,width,category,34,eventTone);
      label(c,right,903,width,timeText(item.observedAt),27,muted,true);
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
    column(c,detailTile(SceneId::Earth,i,3),scenerender::earthCategories[category],std::to_string(n),"公開事象",info);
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
  title(c,"屋外大気質",detail?locationContext(d.location[0]?d.location:"地点未確認",place):"",detail,
        place.warning?caution:muted);
  const auto current=airCurrent(d,now);
  const int metric=detail?std::clamp(ui.metric,0,2):0;
  const bool known=airMetricValid(current,metric);
  const float currentValue=airMetric(current,metric);
  const Color severity=current.aqiValid?airHomeColor(std::round(current.aqiUs)):muted;
  constexpr const char* names[]={"米国 AQI","PM2.5","PM10","オゾン","NO2","SO2","CO"};
  if(detail)centered(c,226,names[metric],31,muted);
  else label(c,edge,195,width,std::string(d.location[0]?d.location:"地点未確認")+"　"+names[metric],30,muted);
  if(detail){
    value(c,edge,350,width,known?pixovue::number(currentValue,metric?1:0):"--",metric?"ug/m3":"",122,metric?ink:severity);
    centered(c,401,current.aqiValid?aqiLabel(std::round(current.aqiUs)):airMissingReason(d,now,place.expired),32,severity);
    centered(c,447,current.time?"モデル値 "+timeText(current.time):"モデル時刻未確認",24);
    label(c,edge+14,468,430,std::string(names[metric])+" の推移",27,ink);
    label(c,right-12,468,276,"実線 モデル値 / 点線 予報",20,muted,true);
  }else{
    value(c,48,437,704,known?pixovue::number(currentValue,metric?1:0):"--",{},235,metric?ink:severity);
    label(c,edge,509,width,current.aqiValid?aqiLabel(std::round(current.aqiUs)):airMissingReason(d,now,place.expired),47,severity);
    label(c,right,509,width,current.time?"モデル "+timeText(current.time):"モデル時刻未確認",27,muted,true);
    label(c,edge+14,626,430,"AQI の予測　24時間",34,ink);
  }
  std::array<ChartPoint,scenedata::kAirHours> samples{};
  const bool available=airDataFresh(d,now)&&!place.expired;
  float maximum=metric?20.f:50.f;
  size_t count=0;
  if(available)for(size_t i=0;i<d.count&&count<samples.size();++i){
    const auto& h=d.hourly[i];
    if(!detail&&(h.time<now||h.time>now+24*3600))continue;
    samples[count]={h.time,airMetric(h,metric),airMetricValid(h,metric),h.time>now};
    if(samples[count].valid)maximum=std::max(maximum,samples[count].value);
    ++count;
  }
  chart(c,p,{edge+4,detail?485:646,width-8,detail?290:322},samples.data(),count,now,0,std::ceil(maximum/20)*20,info,false,home::hourSeconds,true);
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
    pollutant(1,detailTile(SceneId::AirQuality,0,3));
    pollutant(2,detailTile(SceneId::AirQuality,1,3));
    pollutant(3,detailTile(SceneId::AirQuality,2,3));
  }
  footer(c,"Open-Meteo / CAMS global　・　取得 "+timeText(d.meta.fetchedAt)+
    "\n屋外モデル値。米国 AQI は日本の注意喚起基準とは異なります。");
}

inline spacehome::DetailTarget spaceDetailAt(spacehome::Family family,bool primary,bool proton,int x,int y) {
  using Target=spacehome::DetailTarget;
  if(Rect{48,150,704,286}.contains(x,y))return primary?spacehome::detailTarget(family):Target::None;
  const std::array<Rect,4> metrics{{{48,448,352,96},{400,448,352,96},{48,560,352,96},{400,560,352,96}}};
  for(size_t i=0;i<metrics.size();++i)if(metrics[i].contains(x,y)){
    if(i==0)return Target::Flare;
    if(i==1)return Target::Wind;
    if(i==2)return Target::Magnetic;
    return proton?Target::Radiation:Target::None;
  }
  if(Rect{48,680,704,398}.contains(x,y))return primary?spacehome::detailTarget(family):Target::None;
  if(x>=48&&x<286&&y>=1048&&y<1094)return Target::Radio;
  if(x>=286&&x<524&&y>=1048&&y<1094)return Target::Geomagnetic;
  if(x>=524&&x<752&&y>=1048&&y<1094)return Target::Ionosphere;
  if(y>=1096&&y<1152){
    if(x<283)return primary?spacehome::detailTarget(family):Target::None;
    if(x<518)return Target::Aurora;
    return Target::AlertsHistory;
  }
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
  constexpr int xs[]={48,400,48,400},ys[]={482,482,594,594};
  for(size_t i=0;i<items.size();++i){
    const auto& item=items[i];
    const auto color=item.state==spacehome::ValueState::Current?p.ink:p.muted;
    observatory::label(c,xs[i],ys[i],352,item.label,22,p.muted);
    observatory::label(c,xs[i],ys[i]+48,352,std::string(item.value)+(item.unit.empty()?"":" "+std::string(item.unit)),31,color);
  }

  const bool flareFamily=primary.family==spacehome::Family::Flare||primary.family==spacehome::Family::Radio;
  const bool proton=primary.family==spacehome::Family::Radiation;
  const bool kp=primary.family==spacehome::Family::Geomagnetic;
  const bool logarithmic=flareFamily||proton;
  const int64_t window=(flareFamily||proton)?24*3600:48*3600;
  int64_t end=now+12*3600;
  for(size_t i=0;i<model.trendCount&&i<std::size(model.trend);++i)
    if(model.trend[i].valid&&model.trend[i].forecast&&model.trend[i].at>now)end=std::max(end,model.trend[i].at);
  const int64_t start=now-window;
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
  const std::array<std::string,3> tickLabels{{flareFamily||proton?"−24h":"−48h","現在 "+spacehome::localTime(now),"＋12h"}};
  for(size_t i=0;i<ticks.size();++i){const int x=xAt(ticks[i]);const int labelX=i==0?left:i==1?x-136:right-96;
    observatory::label(c,labelX,1044,i==1?128:96,tickLabels[i],15,p.faint,false,i!=0);}
  c.line({left,bottom},{right,bottom},p.rule,1);
  constexpr spacehome::Family otherFamilies[]={spacehome::Family::Radio,spacehome::Family::Geomagnetic,spacehome::Family::Ionosphere};
  constexpr int rowXs[]={48,286,524};
  for(size_t i=0;i<std::size(otherFamilies);++i){
    const auto* row=spacehome::rowForFamily(model,otherFamilies[i]);
    if(row)observatory::label(c,rowXs[i],1080,228,std::string(row->label)+"　"+row->value,14,p.faint);
  }
  c.line({48,1096},{752,1096},p.rule,1);
  constexpr const char* actions[]={"観測","オーロラ","速報"};
  for(int i=0;i<3;++i){const int x=48+i*235;if(i)c.line({x,1107},{x,1151},p.rule,1);
    observatory::label(c,x,1137,235,actions[i],18,p.accent,true);}
  observatory::footer(c,p,true,notification,std::string(model.footerLeft)+"　"+model.footerRight+(model.synthetic?"　合成データ":""));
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
