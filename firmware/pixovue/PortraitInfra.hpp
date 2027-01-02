#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
inline constexpr int infraServiceRows=4,infraWorldRows=2,infraAwsRows=3,infraUpdateRows=2;
inline constexpr Rect infraAwsLink{182,24,156,66};
inline constexpr Rect infraReturnLink{182,24,216,66};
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
inline constexpr Rect internetTabs{edge,204,width,56};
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
  constexpr const char* labels[]={"Root A","Root F","Root K"};
  const auto p=observatory::palette(true);
  const auto rootIndex=std::min(root,kRoots-1);
  const auto* selected=country&&*country?find(d,country):nullptr;
  const auto* sf=selected?(ipv6?&selected->v6:&selected->v4):nullptr;
  const auto* df=detail&&country&&!strcmp(detail->code,country)?(ipv6?&detail->v6:&detail->v4):nullptr;
  const bool matching=trusted&&df&&df->supported&&sf&&sf->supported&&sf->windowEnd&&sf->windowEnd==df->windowEnd;
  const Root* probe=matching?&df->region.roots[rootIndex]:nullptr;
  const bool stale=sf&&sf->windowEnd&&now-sf->windowEnd>1800;
  const auto window=sf&&sf->windowEnd?atText(sf->windowEnd):"時刻未確認";
  const std::string titleText=detailView?"国別詳細":"世界の観測　・　RIPE Atlas";
  observatory::header(c,p,true,"通信実測",titleText+(d.synthetic?"　・　合成データ":""),!trusted||d.unavailable,detailView);
  worldMap(c,d,country,ipv6,now,internetMap.x,internetMap.y,internetMap.w,internetMap.h);
  if(detailView){
    const std::string status=!trusted?"時刻未同期":d.unavailable?"世界一覧を取得中":!sf||!sf->supported?"このAFの観測なし":
      stale?"過去の観測":matching?familyStateText(df->region):"国別詳細を取得中";
    const int x=48,w=704;
    c.line({x,607},{x+w,607},p.rule,1);
    observatory::label(c,x,642,w-150,std::string(country&&*country?country:"国未選択")+"　・　"+
      (ipv6?"IPv6":"IPv4")+"　・　Root "+labels[rootIndex],21,p.ink);
    observatory::label(c,x+w-150,642,150,probe&&probe->hasP50?std::to_string(int(probe->p50+.5f))+" ms":"未取得",23,
      probe&&probe->hasP50?p.ink:p.warn,false,true);
    observatory::label(c,x,672,w,status+"　・　"+window,16,p.muted);
    const std::array<std::pair<std::string_view,std::string>,3> facts{{
      {"損失率",probe&&probe->sent?lossText(probe):"未取得"},
      {"集計終了",window},
      {"観測範囲","国・地域の代表点"},
    }};
    for(size_t i=0;i<facts.size();++i){const int y=730+int(i)*98;
      c.line({x,y-18},{x+w,y-18},p.rule,1);
      observatory::label(c,x,y+13,270,facts[i].first,21,p.ink);
      observatory::label(c,x+270,y+13,w-270,facts[i].second,22,p.ink,false,true);
    }
  }else{
    const char* first=country&&*country?country:"JP";
    const auto* firstRow=find(d,first);
    const auto* firstSummary=firstRow?(ipv6?&firstRow->v6:&firstRow->v4):nullptr;
    const auto* firstDetail=detail&&first&&!strcmp(detail->code,first)?(ipv6?&detail->v6:&detail->v4):nullptr;
    const bool firstMatch=trusted&&firstSummary&&firstSummary->supported&&firstDetail&&firstDetail->supported&&
      firstSummary->windowEnd==firstDetail->windowEnd;
    const Root* firstProbe=firstMatch?&firstDetail->region.roots[rootIndex]:nullptr;
    const int y0=608;
    const std::array<const char*,2> countries{{first,"AU"}};
    for(size_t i=0;i<countries.size();++i){
      const char* code=countries[i];const auto* row=find(d,code);const auto* f=row?(ipv6?&row->v6:&row->v4):nullptr;
      const bool isSelected=code&&country&&!strcmp(code,country);
      const bool haveDetail=isSelected&&firstMatch;
      const Root* r=haveDetail?firstProbe:nullptr;
      const int y=y0+int(i)*100;
      c.line({48,y},{752,y},p.rule,1);
      observatory::label(c,48,y+31,430,std::string(code?code:"--")+"　・　"+(ipv6?"IPv6":"IPv4")+"　・　DNS",21,p.ink);
      observatory::label(c,480,y+31,272,r&&r->hasP50?std::to_string(int(r->p50+.5f))+" ms":"詳細未取得",21,
        r&&r->hasP50?p.ink:p.muted,false,true);
      const std::string sub=f&&f->supported?std::to_string(f->reporting)+" 観測点　・　"+
        (f->windowEnd&&now-f->windowEnd>1800?"過去の観測":f->quality==Quality::Partial?"一部取得":
         f->quality==Quality::Fresh?"観測対象":"状態未判定"):"このAFの観測なし";
      observatory::label(c,48,y+61,704,sub,16,f&&f->supported?p.muted:p.warn);
    }
  }
  c.line({48,1096},{752,1096},p.rule,1);
  constexpr const char* actions[]={"IPv4","IPv6","ルートDNS"};
  for(int i=0;i<3;++i){const int x=48+i*235;if(i)c.line({x,1107},{x,1151},p.rule,1);
    observatory::label(c,x,1137,235,actions[i],18,p.accent,true);}
  observatory::footer(c,p,true,notification,"RIPE Atlas (RIPE NCC)　・　公開Probeによる観測値。障害判定ではありません");
}

} // namespace pixovue::portrait
