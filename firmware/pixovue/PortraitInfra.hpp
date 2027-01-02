#pragma once

// Included by PortraitScenes.hpp after the shared layout helpers.
namespace pixovue::portrait {
inline constexpr int infraServiceRows=7,infraWorldRows=2,infraAwsRows=4,infraUpdateRows=2;
inline constexpr Rect infraAwsLink{596,132,156,56};
inline constexpr Rect infraControl(home::Rect box) {return {box.x,box.y,box.w,box.h};}
inline constexpr Rect infraReturnLink=infraControl(infra::portraitReturnLink);
inline constexpr Rect infraDetailBack=infraControl(infra::navigation(0,true));
inline constexpr Rect infraDetailNext=infraControl(infra::navigation(2,true));
inline constexpr Rect infraWorldMap{48,165,704,400};

inline Rect infraServiceCard(int index) {return {48,218+index*105,704,96};}
inline Rect infraWorldCard(int index) {return {48,630+index*100,704,96};}
inline Rect infraAwsCard(int index) {return {48,226+index*163,704,151};}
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
  c.circle({x+side/2,y+side/2},side/2,rgb(0x34424a));
  c.text(x+side/2,y+side/2+6,16,std::string(service.id).substr(0,3),ink,false,true);
}
inline void renderInfraServices(Canvas& c,const infra::Snapshot& d,size_t offset=0,
                               const uint8_t* const* cached=nullptr,const size_t* cachedSizes=nullptr,
                               bool stale=false) {
  const auto p=controls::palette(true);
  c.fill(observatory::palette(true).bg);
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
    line(c,r.y);
    infraServiceLogo(c,service,r.x+2,r.y+21,37,cached?cached[i]:nullptr,cachedSizes?cachedSizes[i]:0);
    label(c,r.x+53,r.y+39,374,service.name[0]?service.name:service.id,29,ink);
    const auto color=stale?muted:mix(infra::serviceColor(service),ink,.46f);
    label(c,r.x+r.w,r.y+39,268,stale?infra::priorServiceLabel(service):infra::serviceLabel(service),26,color,true);
    const auto scope=service.observationScope[0]?service.observationScope:service.scope;
    label(c,r.x+53,r.y+68,r.w-56,scope[0]?scope:infraStatus(service.quality,
      service.observationAt[0]?service.observationAt:service.lastSuccess,stale),20,muted);
  }
  infraPager(c,p,offset,d.serviceCount,infraServiceRows);
  footer(c,"各サービスの公式発表と観測値");
}
inline void renderInfraAws(Canvas& c,const infra::Snapshot& d,bool stale=false,size_t offset=0) {
  c.fill(observatory::palette(true).bg);
  title(c,"AWS リージョン",infraStatus(d.regionCount?d.regions[0].quality:d.quality,
    d.regionCount?d.regions[0].lastSuccess:d.lastSuccess,stale),true,stale?caution:muted);
  if(!d.available||!d.regionCount){
    label(c,edge,421,width,"AWS の地域状況を取得できません",34);
    infra::footerNav(c,{"","戻る",""},true);
    return;
  }
  offset=infraListOffset(offset,d.regionCount,infraAwsRows);
  for(int i=0;i<infraAwsRows&&offset+size_t(i)<d.regionCount;++i){
    const auto& row=d.regions[offset+size_t(i)];
    const auto box=infraAwsCard(i);
    const Color color=mix(infra::severityColor(row.severity),ink,.47f);
    line(c,box.y);
    label(c,box.x,box.y+39,430,row.id,31,ink);
    label(c,box.x+box.w,box.y+39,247,infra::awsRegionLabel(row),28,color,true);
    label(c,box.x,box.y+77,430,row.name,24,muted);
    label(c,box.x+box.w,box.y+77,247,stale?"更新停止":infra::qualityLabel(row.quality),20,muted,true);
    label(c,box.x,box.y+108,box.w,"対象 "+std::to_string(row.covered)+"　・　影響 "+std::to_string(row.affected),19,muted);
  }
  infra::footerNav(c,{offset?"前へ":"","戻る",offset+infraAwsRows<d.regionCount?"次へ":""},true);
  featureFooter(c,"AWS Health　・　公開情報");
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
  c.fill(observatory::palette(true).bg);
  title(c,"世界の通信障害",infraStatus(d.worldQuality,d.worldLastSuccess,stale),true,stale?caution:muted);
  drawInfraWorldMap(c,d,infraWorldMap,country);
  infra::WorldRow rows[infra::kEvents]{};
  const size_t count=infra::worldRows(d,country,rows,std::size(rows));
  const size_t active=std::count_if(rows,rows+count,[](const infra::WorldRow& r){return !r.event->endedAt[0];});
  label(c,edge,601,width,(country&&*country?std::string(country)+"　":"全世界　")+
    "進行中 "+std::to_string(active)+" / 終了7日 "+std::to_string(count-active)+(count>infraWorldRows?
    "　"+std::to_string(std::min(offset+1,count))+"-"+std::to_string(std::min(offset+infraWorldRows,count)):""),25,info);
  for(int i=0;i<infraWorldRows&&offset+size_t(i)<count;++i){
    const auto& e=*rows[offset+size_t(i)].event;
    const auto r=infraWorldCard(i);
    const bool outage=!strcmp(e.kind,"outage"), provider=!strcmp(e.kind,"provider");
    auto color=e.endedAt[0]?rgb(0x7cbfb9):provider?rgb(0x9d8aef):outage?infra::severityColor(e.severity):rgb(0xf0d35e);
    line(c,r.y);
    c.circle({r.x+9,r.y+26},5,color);
    label(c,r.x+25,r.y+37,r.w-37,e.title,28,ink);
    const auto status=std::string(provider?"公式地域障害":outage?"通信障害":"通信異常")+"　"+
      infra::worldEventState(e)+"　"+infra::timestamp(e.endedAt[0]?e.endedAt:e.updatedAt);
    label(c,r.x+29,r.y+67,r.w-41,status,20,mix(color,ink,.53f));
  }
  if(!count)label(c,edge,690,width,country&&*country?"選択地域の公表なし":
    !strcmp(d.worldQuality,"fresh")?"対象の進行中・過去7日公表なし":"Radar情報を取得できていません",30);
  infra::footerNav(c,{offset>0?"前へ":"","戻る",offset+infraWorldRows<count?"次へ":""},true);
  featureFooter(c,"Natural Earth / Cloudflare Radar / AWS　・　国をタップして絞り込み");
}
inline void renderInfraDetailPending(Canvas& c,bool failed=false,bool retryAvailable=true) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,true,"サービス稼働",failed?"詳細取得失敗":"詳細の取得中",failed,true);
  observatory::emptyState(c,p,true,failed?"詳細を取得できませんでした":"障害詳細を取得中",
    failed?retryAvailable?"既知の障害状態は維持します。":"既知の障害状態は維持し、自動再取得を待ちます。":
      "掲載情報を確認しています。");
  infra::footerNav(c,{failed&&retryAvailable?"再取得":"","戻る",""},true);
  featureFooter(c,"サービス提供元の公式情報");
}
inline void renderInfraDetail(Canvas& c,const infra::Detail& detail,int64_t asOf=0,size_t offset=0) {
  const auto& event=detail.event;
  c.fill(observatory::palette(true).bg);
  title(c,"サービス稼働","障害の詳細　・　"+infra::timestamp(event.observedAt[0]?event.observedAt:event.updatedAt),true);
  const auto count=std::min(detail.count,infra::kUpdates);
  offset=infraListOffset(offset,count,infraUpdateRows);
  label(c,48,204,704,"障害の更新履歴",39,ink);
  if(!count)label(c,48,365,704,"更新履歴なし",27);
  for(size_t i=0;i<infraUpdateRows&&offset+i<count;++i){
    const int y=246+int(i)*177;
    const auto& update=detail.updates[offset+i];
    line(c,y);
    label(c,48,y+38,704,infra::timestamp(update.at),26,info);
    const auto rows=uitext::wrapPixels(update.text,704,25,4);
    for(size_t j=0;j<rows.size();++j)c.text(48,y+75+int(j)*27,25,rows[j],ink);
  }
  line(c,661);
  paragraph(c,48,706,29,704,2,event.title,ink);
  label(c,48,764,704,std::string(infra::severityLabel(event.severity))+"　・　"+
    infra::worldEventState(event)+"　・　継続 "+infra::elapsed(event,asOf),23,infra::severityColor(event.severity));
  std::string scope,services;
  for(size_t i=0;i<event.regionCount;++i){if(i)scope+=" / ";scope+=event.regions[i];}
  for(size_t i=0;i<event.serviceCount;++i){if(i)services+=" / ";services+=event.services[i];}
  label(c,48,826,704,"対象地域　"+(scope.empty()?"地域未特定":scope),22,muted);
  label(c,48,868,704,"対象サービス　"+(services.empty()?"対象未確認":services),22,muted);
  const std::string published=event.providerTimeLabel[0]?event.providerTimeLabel:
    event.publishedDate[0]?event.publishedDate:infra::timestamp(event.startedAt);
  label(c,48,914,704,published,21,muted);
  infra::footerNav(c,{offset?"前へ":"","戻る",offset+infraUpdateRows<count||detail.nextCursor[0]?"次へ":""},true);
  featureFooter(c,event.sourceUrl[0]?std::string("公式情報　")+event.sourceUrl:"サービス提供元の公式情報");
}
inline bool renderInfraHome(Canvas& c,const infra::Snapshot& d,infra::View view,
                            bool notification=false,size_t page=0,bool stale=false,
                            const uint8_t* logo=nullptr,size_t logoBytes=0) {
  (void)notification;
  c.fill(observatory::palette(true).bg);
  if(view==infra::View::World){
    title(c,"世界の通信障害",infraStatus(d.worldQuality,d.worldLastSuccess,stale),false,stale?caution:muted);
    drawInfraWorldMap(c,d,infraWorldMap);
    for(size_t i=0;i<std::min<size_t>(3,d.eventCount);++i){
      const auto& e=d.events[i];
      const auto tone=infra::severityColor(e.severity);
      v2::monitorRow(c,{48,630+int(i)*100,704,96},e.countryCount?e.countries[0]:"地域未特定",
        infra::worldEventState(e),e.title,tone);
    }
    if(!d.eventCount)label(c,48,662,704,d.worldLastSuccess[0]?"対象期間の掲載なし":"通信障害情報を取得できません",25,muted);
    infra::footerNav(c,{"","地域別一覧",""},true);
    featureFooter(c,"Natural Earth / Cloudflare Radar / AWS");
    return true;
  }
  stale=stale||!strcmp(d.quality,"stale");
  const bool known=!stale&&infra::serviceSnapshotCurrent(d);
  const bool hasPrior=stale&&d.available&&d.lastSuccess[0]&&d.serviceCount;
  const auto counts=known?infra::incidentCounts(d,true):hasPrior?infra::previousIncidents(d):infra::IncidentCounts{};
  const auto* selected=known&&page&&page<=counts.total()?infra::incidentAt(d,page-1):nullptr;
  title(c,"サービス稼働",infraStatus(d.quality,d.lastSuccess,stale));
  label(c,48,193,704,hasPrior?"前回取得した状態":selected?"障害発生":"公表中の障害・性能低下",30,muted);
  featureValue(c,48,351,704,known||hasPrior?std::to_string(counts.total()):"--","件",174,53,ink,muted);
  if(selected){
    if((logo&&logoBytes)||infra::logos::find(selected->id))infraServiceLogo(c,*selected,686,276,62,logo,logoBytes);
    label(c,48,399,704,std::string(selected->name)+"　・　"+infra::severityLabel(selected->severity),27,
      infra::severityColor(selected->severity));
  }else label(c,48,399,704,hasPrior?"更新待ち　・　前回観測 "+infra::timestamp(d.lastSuccess):
    known?"監視対象 "+std::to_string(d.serviceCount)+" 件":"サービスデータを取得できません",23,muted);
  const size_t unknown=std::count_if(d.services,d.services+std::min(d.serviceCount,infra::kServices),[](const auto& row){
    return !strcmp(row.severity,"unknown")||!strcmp(row.quality,"unavailable");
  });
  const std::array<std::pair<std::string_view,size_t>,4> summary{{
    {"重大障害",counts.major},{"一部障害",counts.partial},{"性能低下",counts.degraded},{"未確認",unknown}
  }};
  for(size_t i=0;i<summary.size();++i)v2::monitorMetric(c,48+int(i%2)*355,458+int(i/2)*84,342,
    summary[i].first,known||hasPrior?std::to_string(summary[i].second)+" 件":"未確認");
  if(known||hasPrior)for(size_t i=0;i<std::min<size_t>(d.serviceCount,4);++i){
    const auto& row=d.services[i];
    v2::monitorRow(c,{48,645+int(i)*92,704,88},row.name[0]?row.name:row.id,
      hasPrior?infra::priorServiceLabel(row):infra::serviceLabel(row),
      row.observationScope[0]?row.observationScope:row.scope,hasPrior?muted:infra::serviceColor(row));
  }
  infra::footerNav(c,{"サービス一覧",d.regionCount?"AWS":"",counts.total()&&known?"障害詳細":""},true);
  featureFooter(c,"サービス提供元の公開情報 / 状態が未公表の場合があります");
  return true;
}

inline constexpr auto internetMap=internet_health::kPortraitMapRect;
inline constexpr Rect internetTabs{48,1129,704,52};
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
    const auto& tab=internetTabs;
    c.rect(tab.x,tab.y,tab.w,1,p.rule);
    for(int i=0;i<4;++i)
      tabButton(c,controls::palette(true),controls::rowButton(tab,i,4,10),
                i==0?(ipv6?"IPv6 → IPv4":"IPv4 → IPv6"):rootNames[i-1],i==0||size_t(i-1)==root);
    v2::monitorRow(c,{48,629,704,81},countryLine(country,ipv6,root),roundTrip(r.probe),r.status);
    const auto loss=measureAt(r,root,0),response=measureAt(r,root,1);
    v2::monitorRow(c,{48,726,704,76},loss.first,loss.second,
      "応答プローブ "+response.second+(r.probe?"　・　"+std::to_string(r.probe->asns)+" AS":""));
    v2::monitorRow(c,{48,819,704,76},"集計終了",atText(r.window));
    v2::monitorRow(c,{48,912,704,76},"観測範囲","国・地域の代表点");
    if(r.values&&r.values->hasLastKnown)
      observatory::label(c,48,1046,704,std::string("最終確認　")+stateText(r.values->lastKnownState)+" "+
        atText(r.values->lastKnownAt),20,p.faint);
  }else{
    const auto other=reading(d,detail,country,!ipv6,root,trusted,now);
    const auto response=measureAt(r,root,1),loss=measureAt(r,root,0);
    v2::monitorRow(c,{48,629,704,96},countryLine(country,ipv6,root),roundTrip(r.probe),
      response.second+" プローブ　・　損失 "+loss.second);
    const auto otherResponse=measureAt(other,root,1),otherLoss=measureAt(other,root,0);
    v2::monitorRow(c,{48,731,704,96},countryLine(country,!ipv6,root),roundTrip(other.probe),
      other.probe?otherResponse.second+" プローブ　・　損失 "+otherLoss.second:other.status);
    observatory::label(c,48,891,704,r.status+"　・　"+atText(r.window),22,p.muted);
    drawHomeProtocols(c,ipv6,true);
  }
  (void)notification;
  c.rect(48,1180,704,48,p.bg);
  observatory::label(c,48,1208,704,std::string("RIPE Atlas　・　公開Probeの実測　・　障害判定なし")+
                    (d.synthetic?"　合成データ":""),18,p.ink);
}

} // namespace pixovue::portrait
