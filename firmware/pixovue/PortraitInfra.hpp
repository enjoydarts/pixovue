#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
inline constexpr int infraServiceRows=4,infraWorldRows=2,infraAwsRows=3,infraUpdateRows=2;
inline constexpr Rect infraAwsLink{596,132,156,56};
inline constexpr Rect infraReturnLink{536,132,216,56};
inline constexpr Rect infraDetailBack{edge,1029,156,56};
inline constexpr Rect infraDetailNext{right-156,1029,156,56};
inline constexpr Rect infraWorldMap{edge,370,width,(width*3+2)/5};

inline Rect infraServiceCard(int index) {return {edge,197+index*191,width,170};}
inline Rect infraWorldCard(int index) {return {edge,852+index*92,width,84};}
inline Rect infraAwsCard(int index) {return {edge,206+index*238,width,207};}
template<class Row>
inline int rowAt(Row row,int count,int x,int y){
  for(int i=0;i<count;++i)if(row(i).contains(x,y))return i;
  return -1;
}
inline int infraServiceCardAt(int x,int y) {return rowAt(infraServiceCard,infraServiceRows,x,y);}
inline int infraWorldCardAt(int x,int y) {return rowAt(infraWorldCard,infraWorldRows,x,y);}
inline int infraAwsCardAt(int x,int y) {return rowAt(infraAwsCard,infraAwsRows,x,y);}
inline size_t infraListOffset(size_t offset,size_t count,size_t rows) {
  return count?std::min(offset/rows,(count-1)/rows)*rows:0;
}
inline size_t infraListStep(size_t offset,size_t count,size_t rows,bool forward) {
  offset=infraListOffset(offset,count,rows);
  if(forward)return offset+rows<count?offset+rows:offset;
  return offset>=rows?offset-rows:0;
}
inline void infraPager(Canvas& c,const Palette& p,size_t offset,size_t count,size_t rows) {
  if(count<=rows)return;
  if(offset)controls::button(c,p,pageBack,"前へ",false);
  if(offset+rows<count)controls::button(c,p,pageNext,"次へ",false);
  centered(c,pageBack.y+39,std::to_string(offset/rows+1)+" / "+
           std::to_string((count+rows-1)/rows),25,muted);
}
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
  offset=infraListOffset(offset,d.serviceCount,infraServiceRows);
  for(int i=0;i<infraServiceRows&&offset+size_t(i)<d.serviceCount;++i){
    const auto& service=d.services[offset+size_t(i)];
    const auto r=infraServiceCard(i);
    line(c,r.y+r.h);
    infraServiceLogo(c,service,r.x+12,r.y+15,54,cached?cached[i]:nullptr,cachedSizes?cachedSizes[i]:0);
    label(c,r.x+88,r.y+47,r.w-102,service.name[0]?service.name:service.id,34,ink);
    const auto color=stale?muted:mix(infra::serviceColor(service),ink,.46f);
    label(c,r.x+88,r.y+93,r.w-102,infra::serviceLabel(service),30,color);
    const auto scope=service.observationScope[0]?service.observationScope:service.scope;
    if(scope[0])label(c,r.x+88,r.y+126,r.w-102,scope,23);
    label(c,r.x+88,r.y+157,r.w-102,
      infraStatus(service.quality,service.observationAt[0]?service.observationAt:service.lastSuccess,stale),21);
  }
  infraPager(c,p,offset,d.serviceCount,infraServiceRows);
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
  offset=infraListOffset(offset,d.regionCount,infraAwsRows);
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
  infraPager(c,p,offset,d.regionCount,infraAwsRows);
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
  label(c,edge,252,width,(country&&*country?std::string(country)+"　":"全世界　")+
    "進行中 "+std::to_string(active)+" / 終了7日 "+std::to_string(count-active)+(count>infraWorldRows?
    "　"+std::to_string(std::min(offset+1,count))+"-"+std::to_string(std::min(offset+infraWorldRows,count)):""),25,info);
  for(int i=0;i<infraWorldRows&&offset+size_t(i)<count;++i){
    const auto& e=*rows[offset+size_t(i)].event;
    const auto r=infraWorldCard(i);
    const bool outage=!strcmp(e.kind,"outage"), provider=!strcmp(e.kind,"provider");
    auto color=e.endedAt[0]?rgb(0x7cbfb9):provider?rgb(0x9d8aef):outage?infra::severityColor(e.severity):rgb(0xf0d35e);
    panel(c,r);
    c.circle({r.x+14,r.y+24},6,color);
    label(c,r.x+29,r.y+36,r.w-41,e.title,26,ink);
    const auto status=std::string(provider?"公式地域障害":outage?"通信障害":"通信異常")+"　"+
      infra::worldEventState(e)+"　"+infra::timestamp(e.endedAt[0]?e.endedAt:e.updatedAt);
    label(c,r.x+29,r.y+67,r.w-41,status,20,mix(color,ink,.53f));
  }
  if(!count)label(c,edge,810,width,country&&*country?"選択地域の公表なし":
    !strcmp(d.worldQuality,"fresh")?"対象の進行中・過去7日公表なし":"Radar情報を取得できていません",30);
  footer(c,"Natural Earth / Cloudflare Radar / AWS　・　国をタップして絞り込み");
}
inline void renderInfraDetailPending(Canvas& c,bool failed=false) {
  const auto p=controls::palette(true);
  home::background(c,Tone::Blue,true);
  title(c,"障害の詳細",failed?"接続を確認して再取得します":"公式発表の内容を取得しています",true);
  controls::button(c,p,infraReturnLink,"一覧に戻る",false);
  label(c,edge,405,width,failed?"詳細を取得できませんでした":"詳細を読み込んでいます",35);
}
inline void renderInfraDetail(Canvas& c,const infra::Detail& detail,int64_t asOf=0,size_t offset=0) {
  const auto p=controls::palette(true);
  const auto& event=detail.event;
  home::background(c,Tone::Blue,true);
  title(c,"障害の詳細",infra::timestamp(event.observedAt[0]?event.observedAt:event.updatedAt),true);
  controls::button(c,p,infraReturnLink,"一覧に戻る",false);
  label(c,edge,240,width,std::string(infra::severityLabel(event.severity))+"　・　"+infra::worldEventState(event),
        32,mix(infra::severityColor(event.severity),ink,.45f));
  paragraph(c,edge,296,37,width,2,event.title,ink);
  const auto published=event.providerTimeLabel[0]?event.providerTimeLabel:event.publishedDate;
  label(c,edge,403,width,std::string(event.providerTimeLabel[0]?"公式発表　":published[0]?"掲載日　":"発生　")+
    (published[0]?std::string(published):infra::timestamp(event.startedAt)),26);
  label(c,edge,442,width,"継続時間　"+infra::elapsed(event,asOf),26);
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
  const size_t count=std::min<size_t>(detail.count,infra::kUpdates);
  offset=infraListOffset(offset,count,infraUpdateRows);
  for(size_t i=0;i<infraUpdateRows&&offset+i<count;++i){
    const int y=606+int(i)*182;
    const auto& update=detail.updates[offset+i];
    line(c,y);
    label(c,edge,y+27,width,infra::timestamp(update.at),22,info);
    const auto rows=uitext::wrapPixels(update.text,width,22,5);
    for(size_t j=0;j<rows.size();++j)c.text(edge,y+53+int(j)*25,22,rows[j],ink);
  }
  if(offset)controls::button(c,p,infraDetailBack,"前へ",false);
  if(offset+infraUpdateRows<count||detail.nextCursor[0])
    controls::button(c,p,infraDetailNext,"次へ",false);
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
    centered(c,350,"進行中の公表",27);
    drawInfraWorldMap(c,d,{edge,370,width,(width*3+2)/5});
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
    const bool hasLogo=(logo&&logoBytes)||infra::logos::find(selected->id);
    if(hasLogo)infraServiceLogo(c,*selected,48,226,86,logo,logoBytes);
    const int left=hasLogo?158:48;
    const std::string_view name=selected->name[0]?selected->name:selected->id;
    const int px=measure(name,80)<=752-left?80:50;
    const auto lines=uitext::wrapPixels(name,752-left,px,2);
    for(size_t i=0;i<lines.size();++i)c.text(left,304+int(i)*65,px,lines[i],ink);
    label(c,48,522,704,infra::severityLabel(selected->severity),86,tone);
    c.alphaRect(48,597,704,2,muted,56);
    const auto* impact=selected->observationScope[0]?selected->observationScope:selected->scope;
    label(c,48,672,704,"公式発表の影響範囲",29,muted);
    paragraph(c,48,742,37,704,2,impact[0]?impact:"未確認",ink);
    column(c,detailTile(0,3),"公表中",std::to_string(incidents),"障害・性能低下");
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

inline constexpr Rect internetMap{edge,165,width,400};
inline constexpr Rect internetTabs{edge,595,width,68};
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
  using namespace internet_health;
  const auto p=observatory::palette(true);
  root=std::min(root,kRoots-1);
  const auto r=reading(d,detail,country,ipv6,root,trusted,now);
  observatory::header(c,p,true,"通信実測",countryLine(country,ipv6,root),!trusted||d.unavailable,detailView);
  worldMap(c,d,country,ipv6,now,internetMap.x,internetMap.y,internetMap.w,internetMap.h);
  if(detailView){
    for(int i=0;i<4;++i)
      tabButton(c,controls::palette(true),controls::rowButton(internetTabs,i,4,10),
                i==0?(ipv6?"IPv6":"IPv4"):rootNames[i-1],i==0||size_t(i-1)==root);
    observatory::label(c,48,742,704,r.status+"　・　"+atText(r.window),23,p.muted);
    observatory::label(c,48,832,444,roundTrip(r.probe),74,p.ink);
    observatory::label(c,506,824,246,"往復時間の中央値",23,p.muted,false,true);
    const auto response=measureAt(r,root,1);
    observatory::label(c,48,886,704,response.first+"　"+response.second+
        (r.probe?"　AS "+std::to_string(r.probe->asns):""),24,p.muted);
    for(size_t i=0;i<kRoots;++i){
      const int y=914+int(i)*70;
      const auto* probe=selectedRoot(r.values,i);
      c.rect(48,y,704,1,p.rule);
      observatory::label(c,48,y+43,110,rootNames[i],23,i==root?p.accent:p.ink);
      observatory::label(c,171,y+43,150,roundTrip(probe),23,p.ink);
      observatory::label(c,336,y+43,416,probe?"95%値 "+percentile(*probe)+"　損失 "+lossText(probe):"--",22,p.muted,false,true);
    }
  }else{
    observatory::label(c,48,649,704,r.status+"　・　"+atText(r.window),23,p.muted);
    observatory::label(c,48,774,444,roundTrip(r.probe),96,p.ink);
    observatory::label(c,502,768,250,"往復時間の中央値",24,p.muted,false,true);
    for(int i=0;i<4;++i){
      const auto b=detailTile(i,4);
      const auto item=measureAt(r,root,i);
      c.rect(b.x,b.y,b.w-8,1,p.rule);
      observatory::label(c,b.x,b.y+42,b.w-12,item.first,24,p.muted);
      observatory::label(c,b.x,b.y+108,b.w-12,item.second,46,i>=2?p.accent:p.ink);
    }
  }
  observatory::footer(c,p,true,notification,std::string("RIPE Atlas (RIPE NCC)　・　公開Probeによる観測値。障害判定ではありません")+
                      (d.synthetic?"　合成データ":""));
}

} // namespace pixovue::portrait
