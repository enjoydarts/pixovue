#include "InfraRender.hpp"
#include <cassert>
#include <cstring>
#include <tuple>
using namespace pixovue::infra;
struct DetailCanvas : pixovue::Canvas {
  std::vector<std::string> labels;
  std::vector<std::tuple<int,int,int,std::string>> draws;
  void fill(pixovue::Color) override {}
  void rect(int,int,int,int,pixovue::Color) override {}
  void line(pixovue::Point,pixovue::Point,pixovue::Color,int) override {}
  void circle(pixovue::Point,int,pixovue::Color) override {}
  void text(int x,int y,int px,std::string_view label,pixovue::Color,bool,bool) override {labels.emplace_back(label);draws.emplace_back(x,y,px,label);}
  bool has(std::string_view label) const {return std::find(labels.begin(),labels.end(),label)!=labels.end();}
};
int main(){
  // Horizontal tap regions match the seven service rows and four AWS rows.
  assert(serviceCardAt(48,202)==0&&serviceCardAt(1231,261)==0);
  assert(serviceCardAt(47,250)==-1&&serviceCardAt(48,262)==1);
  assert(serviceCardAt(48,562)==6&&serviceCardAt(48,622)==-1);
  assert(awsCardAt(48,215)==0&&awsCardAt(1231,298)==0);
  assert(awsCardAt(47,250)==-1&&awsCardAt(48,299)==1);
  assert(awsCardAt(48,467)==3&&awsCardAt(48,550)==3&&awsCardAt(48,551)==-1);
  assert(worldCardAt(840,196)==0&&worldCardAt(1231,325)==0);
  assert(worldCardAt(839,200)==-1&&worldCardAt(840,346)==1);
  assert(worldCardAt(840,496)==-1);
  const char summary[]="{\"payload\":{\"version\":1,\"revision\":42,\"asOf\":\"2026-12-21T00:00:00Z\",\"quality\":\"fresh\",\"services\":[{\"id\":\"aws\",\"name\":\"AWS\",\"severity\":\"major_outage\",\"quality\":\"fresh\",\"scope\":\"global\",\"lastSuccess\":\"2026-12-21T00:00:00Z\",\"eventId\":\"e1\",\"logoHash\":\"abc\"}],\"nextCursor\":\"\"}}";
  Snapshot s{};assert(decodeSummary(reinterpret_cast<const uint8_t*>(summary),strlen(summary),s));assert(s.available&&s.serviceCount==1&&!strcmp(s.revision,"42")&&!strcmp(s.services[0].name,"AWS"));
  DetailCanvas serviceScreen;renderServices(serviceScreen,s,1280,800);
  assert(serviceScreen.has("AWS")&&!serviceScreen.has("世界地図"));
  struct LogoEntry { char hash[65]{}; };
  Snapshot logos{};logos.serviceCount=64;
  char logoHashes[64][65]{};
  for(size_t i=0;i<64;++i){std::snprintf(logoHashes[i],sizeof(logoHashes[i]),"%064x",static_cast<unsigned>(i+1));std::strcpy(logos.services[i].logoHash,logoHashes[i]);}
  auto uncached=[](const char*){return true;};
  assert(!std::strcmp(nextLogoHash(logos,36,uncached),logoHashes[36]));
  auto pageCached=[&](const char* hash){return std::strcmp(hash,logoHashes[36])!=0;};
  assert(!std::strcmp(nextLogoHash(logos,36,pageCached),logoHashes[37]));
  auto allCached=[](const char*){return false;};
  assert(nextLogoHash(logos,36,allCached)==nullptr);
  logos.services[36].logoHash[0]='x';logos.services[36].logoHash[1]=0;
  assert(!std::strcmp(nextLogoHash(logos,36,uncached),logoHashes[37]));
  LogoEntry cache[2]{};std::strcpy(cache[0].hash,logoHashes[0]);std::strcpy(cache[1].hash,logoHashes[1]);
  assert(logoCacheSlot(logos,cache,logoHashes[1])==1);
  LogoEntry cachedOne[2]{};std::strcpy(cachedOne[0].hash,logoHashes[0]);
  assert(logoCacheSlot(logos,cachedOne,logoHashes[1])==1);
  std::strcpy(logos.services[0].logoHash,logoHashes[63]);
  assert(logoCacheSlot(logos,cache,logoHashes[0])==0);
  std::strcpy(logos.services[0].logoHash,logoHashes[0]);
  assert(logoCacheSlot(logos,cache,logoHashes[2])==2);
  std::strcpy(logos.services[36].logoHash,logoHashes[36]);
  LogoEntry allLogos[kServices]{};
  auto missing=[&](const char* hash){return std::none_of(std::begin(allLogos),std::end(allLogos),[&](const LogoEntry& entry){return !std::strcmp(entry.hash,hash);});};
  for(size_t i=0;i<kServices;++i){
    const char* hash=nextLogoHash(logos,36,missing);
    assert(hash);
    if(i<12)assert(!std::strcmp(hash,logoHashes[36+i]));
    if(i==12)assert(!std::strcmp(hash,logoHashes[0]));
    const auto slot=logoCacheSlot(logos,allLogos,hash);assert(slot<kServices);
    std::strcpy(allLogos[slot].hash,hash);
  }
  for(size_t page=0;page<kServices;page+=12)assert(!nextLogoHash(logos,page,missing));
  char changedHash[65];std::memset(changedHash,'a',64);changedHash[64]=0;
  std::strcpy(logos.services[0].logoHash,changedHash);
  assert(!std::strcmp(nextLogoHash(logos,36,missing),changedHash));
  const auto replacement=logoCacheSlot(logos,allLogos,changedHash);
  assert(replacement<kServices&&!std::strcmp(allLogos[replacement].hash,logoHashes[0]));
  std::strcpy(allLogos[replacement].hash,changedHash);
  assert(!nextLogoHash(logos,0,missing));
  const char world[]="{\"payload\":{\"revision\":43,\"quality\":\"partial\",\"lastSuccess\":\"2026-12-21T00:01:00Z\",\"events\":[{\"id\":\"e1\",\"title\":\"incident\",\"kind\":\"outage\",\"severity\":\"major_outage\",\"phase\":\"investigating\",\"countries\":[\"JP\"],\"asns\":[123],\"verification\":\"VERIFIED\",\"sourceUrl\":\"https://example.com\"}]}}";
  assert(!decodeWorld(reinterpret_cast<const uint8_t*>(world),strlen(world),s));
  Snapshot worldSnapshot{};assert(decodeWorld(reinterpret_cast<const uint8_t*>(world),strlen(world),worldSnapshot));assert(worldSnapshot.eventCount==1&&worldSnapshot.events[0].countryCount==1&&!strcmp(worldSnapshot.events[0].countries[0],"JP"));
  Snapshot partialSnapshot{};assert(decodeSummary(reinterpret_cast<const uint8_t*>(summary),strlen(summary),partialSnapshot));
  assert(preserveWorldAfterFetchFailure(partialSnapshot,&worldSnapshot));
  assert(partialSnapshot.partial&&!strcmp(partialSnapshot.worldQuality,"stale")&&!strcmp(partialSnapshot.worldLastSuccess,worldSnapshot.worldLastSuccess));
  assert(partialSnapshot.eventCount==worldSnapshot.eventCount&&!strcmp(partialSnapshot.events[0].id,worldSnapshot.events[0].id));
  DetailCanvas staleWorldScreen;renderWorld(staleWorldScreen,partialSnapshot,1280,800);
  assert(staleWorldScreen.has("世界の掲載観測　・　12/21 09:01")&&staleWorldScreen.has("世界の通信障害"));
  Snapshot noWorld{};strcpy(noWorld.worldQuality,"partial");strcpy(noWorld.worldLastSuccess,"2026-12-21T00:00:00Z");noWorld.eventCount=1;
  assert(!preserveWorldAfterFetchFailure(noWorld,nullptr));assert(!noWorld.worldQuality[0]&&!noWorld.worldLastSuccess[0]&&!noWorld.eventCount);
  const char emptyWorld[]="{\"payload\":{\"revision\":43,\"quality\":\"fresh\",\"lastSuccess\":\"2026-12-21T00:02:00Z\",\"events\":[]}}";
  std::strcpy(partialSnapshot.revision,"43");
  assert(decodeWorld(reinterpret_cast<const uint8_t*>(emptyWorld),strlen(emptyWorld),partialSnapshot));
  assert(!partialSnapshot.eventCount&&!strcmp(partialSnapshot.worldQuality,"fresh"));
  DetailCanvas worldScreen;renderWorld(worldScreen,worldSnapshot,1280,800);
  assert(worldScreen.has("世界の通信障害")&&!worldScreen.has("一覧に戻る"));
  assert(!decodeSummary(reinterpret_cast<const uint8_t*>("{}"),2,s));
  Region region{};strcpy(region.severity,"unknown");strcpy(region.quality,"partial");
  assert(!strcmp(awsRegionLabel(region),"状態不明"));
  region.covered=1;assert(!strcmp(awsRegionLabel(region),"公表なし"));
  strcpy(region.severity,"major_outage");assert(!strcmp(awsRegionLabel(region),"重大障害"));
  assert(nextAwsPage(0,8)==4&&awsPageRows(4,8)==2&&nextAwsPage(4,8)==4);
  assert(nextAwsPage(4,10)==8&&nextAwsPage(8,10)==8&&previousAwsPage(8,10)==4);
  assert(pendingReturnAt(650,680)&&retryDetailAt(160,680)&&worldPageAt(1100,680)==2);
  assert(nextAwsPage(8,20)==12&&nextAwsPage(16,20)==16&&previousAwsPage(16,20)==12);
  Detail detail{};strcpy(detail.event.id,"e1");
  assert(!detailMatchesSelection(nullptr,"e1",true));
  assert(!detailMatchesSelection(&detail,"e1",false));
  assert(!detailMatchesSelection(&detail,"e2",true));
  assert(!detailMatchesSelection(&detail,"",true));
  assert(detailMatchesSelection(&detail,"e1",true));
  DetailCanvas canvas;
  strcpy(detail.event.title,"主要サービスで通信障害が発生");strcpy(detail.event.severity,"partial_outage");strcpy(detail.event.phase,"investigating");
  strcpy(detail.event.startedAt,"2026-12-21T01:00:00Z");strcpy(detail.event.regions[0],"日本");detail.event.regionCount=1;
  strcpy(detail.event.services[0],"主要 API");detail.event.serviceCount=1;strcpy(detail.updates[0].at,"2026-12-21T02:00:00Z");strcpy(detail.updates[0].text,"原因を調査しています");detail.count=1;
  renderDetail(canvas,detail,1280,800);
  assert(std::any_of(canvas.labels.begin(),canvas.labels.end(),[](const auto& text){return text.find("一部障害　・　調査中")!=std::string::npos;})&&canvas.has("対象地域　日本")&&canvas.has("対象サービス　主要 API")&&canvas.has("障害の更新履歴"));
  canvas.labels.clear();canvas.draws.clear();
  renderDetailPending(canvas,1280,800);
  assert(canvas.has("障害詳細を取得中")&&canvas.has("戻る"));
  assert(!canvas.has("世界の通信障害"));
  canvas.labels.clear();canvas.draws.clear();
  std::string longLabel(180,'W');paragraph(canvas,32,100,18,300,1,longLabel,sub);
  assert(canvas.draws.size()==1&&std::get<0>(canvas.draws[0])==32&&std::get<1>(canvas.draws[0])==100);
  assert(std::get<3>(canvas.draws[0]).size()<longLabel.size()&&std::get<3>(canvas.draws[0]).find("…")!=std::string::npos);
  canvas.labels.clear();renderDetailPending(canvas,1280,800,true);
  assert(canvas.has("詳細を取得できませんでした")&&canvas.has("戻る"));
  Snapshot worldHistory{};worldHistory.eventCount=3;
  auto& provider=worldHistory.events[0];strcpy(provider.kind,"provider");strcpy(provider.id,"aws-event");strcpy(provider.countries[0],"AE");provider.countryCount=1;strcpy(provider.phase,"reported");
  auto& ended=worldHistory.events[1];strcpy(ended.kind,"outage");strcpy(ended.id,"radar-event");strcpy(ended.countries[0],"CO");ended.countryCount=1;strcpy(ended.endedAt,"2026-12-16T00:15:00Z");
  auto& anomaly=worldHistory.events[2];strcpy(anomaly.kind,"anomaly");strcpy(anomaly.countries[0],"CG");anomaly.countryCount=1;strcpy(anomaly.endedAt,"2026-12-20T07:45:00Z");strcpy(anomaly.verification,"UNVERIFIED");
  WorldRow rows[kEvents]{};
  assert(worldRows(worldHistory,"",rows,kEvents)==3);
  assert(worldRows(worldHistory,"CO",rows,kEvents)==1&&rows[0].index==1);
  assert(worldRows(worldHistory,"AE",rows,kEvents)==1&&rows[0].event==&provider);
  assert(worldRows(worldHistory,"JP",rows,kEvents)==0);
  assert(!strcmp(worldEventState(ended),"復旧"));
  assert(!strcmp(worldEventState(anomaly),"観測終了"));
  assert(pixovue::infra_world::statusFor(worldHistory,"AE")==pixovue::infra_world::ProviderRegion);
  assert(pixovue::infra_world::statusFor(worldHistory,"CO")==pixovue::infra_world::RecentReport);
  assert(pixovue::infra_world::statusFor(worldHistory,"JP")==pixovue::infra_world::None);
  const auto geoStates=pixovue::infra_world::countryStatuses(worldHistory);
  const auto geoKey=pixovue::infra_world::worldMapCacheKey(geoStates);
  Snapshot freshnessOnly=worldHistory;strcpy(freshnessOnly.worldLastSuccess,"2026-12-22T00:00:00Z");
  strcpy(freshnessOnly.events[0].updatedAt,"2026-12-22T00:00:00Z");
  assert(pixovue::infra_world::worldMapCacheKey(pixovue::infra_world::countryStatuses(freshnessOnly))==geoKey);
  Snapshot changedScope=worldHistory;strcpy(changedScope.events[0].countries[0],"JP");
  assert(pixovue::infra_world::worldMapCacheKey(pixovue::infra_world::countryStatuses(changedScope))!=geoKey);
  Service service{};strcpy(service.severity,"unknown");strcpy(service.observationKind,"page_only");
  assert(!strcmp(serviceLabel(service),"サイト応答・状態不明"));
  strcpy(service.observationKind,"no_report");assert(!strcmp(serviceLabel(service),"障害公表なし"));
  strcpy(service.observationKind,"passive");strcpy(service.observationStatus,"responding");assert(!strcmp(serviceLabel(service),"API応答確認（実績）"));
  strcpy(service.observationKind,"official_status");strcpy(service.severity,"operational");assert(!strcmp(serviceLabel(service),"正常（公式）"));
  strcpy(service.observationKind,"stale");assert(!strcmp(serviceLabel(service),"更新停止"));
  strcpy(service.observationKind,"fetch_error");assert(!strcmp(serviceLabel(service),"取得失敗"));

  Snapshot serviceHome{};serviceHome.available=true;serviceHome.serviceCount=6;strcpy(serviceHome.quality,"fresh");strcpy(serviceHome.lastSuccess,"2026-12-24T01:00:00Z");
  const char* ids[]={"slow","partial","major","old","failed","degraded"};
  const char* names[]={"性能低下サービス","一部障害サービス","重大障害サービス","古い障害","取得失敗サービス","低下サービス"};
  const char* severities[]={"degraded","partial_outage","major_outage","major_outage","major_outage","degraded"};
  for(size_t i=0;i<6;++i){auto& q=serviceHome.services[i];strcpy(q.id,ids[i]);strcpy(q.name,names[i]);strcpy(q.severity,severities[i]);strcpy(q.quality,"fresh");strcpy(q.observationKind,"official_incident");strcpy(q.observationAt,"2026-12-24T01:00:00Z");}
  strcpy(serviceHome.services[3].quality,"stale");strcpy(serviceHome.services[4].observationKind,"fetch_error");
  assert(incidentCount(serviceHome)==4);
  assert(incidentAt(serviceHome,0)==&serviceHome.services[2]);
  assert(incidentAt(serviceHome,1)==&serviceHome.services[1]);
  assert(incidentAt(serviceHome,2)==&serviceHome.services[0]);
  assert(incidentAt(serviceHome,3)==&serviceHome.services[5]);
  assert(incidentAt(serviceHome,4)==nullptr);
  strcpy(serviceHome.services[1].eventId,"displayed-event");
  assert(homeIncidentTarget(serviceHome,"","",false)==&serviceHome.services[2]);
  assert(homeIncidentTarget(serviceHome,"partial","displayed-event",false)==&serviceHome.services[1]);
  assert(homeIncidentTarget(serviceHome,"slow","",false)==&serviceHome.services[0]);
  assert(homeIncidentTarget(serviceHome,"partial","replaced-event",false)==nullptr);
  assert(homeIncidentTarget(serviceHome,"missing","",false)==nullptr);
  assert(homeIncidentTarget(serviceHome,"old","",false)==nullptr);
  assert(homeIncidentTarget(serviceHome,"partial","displayed-event",true)==nullptr);
  auto& legacyIncident=serviceHome.services[4];strcpy(legacyIncident.observationKind," ");strcpy(legacyIncident.eventId,"old-format-event");strcpy(legacyIncident.quality,"fresh");strcpy(legacyIncident.severity,"major_outage");
  assert(!currentServiceIncident(legacyIncident));
  legacyIncident.observationKind[0]=0;
  assert(currentServiceIncident(legacyIncident)&&incidentCount(serviceHome)==5);
  strcpy(legacyIncident.quality,"stale");assert(!currentServiceIncident(legacyIncident));
  strcpy(legacyIncident.quality,"fresh");strcpy(legacyIncident.observationKind,"fetch_error");assert(!currentServiceIncident(legacyIncident));
  DetailCanvas homeCanvas;
  assert(renderHome(homeCanvas,serviceHome,View::Services));
  assert(homeCanvas.has("重大障害"));
  homeCanvas.labels.clear();
  assert(renderHome(homeCanvas,serviceHome,View::Services,false,1));
  assert(homeCanvas.has("重大障害サービス　・　重大障害")&&homeCanvas.has("障害発生"));
  homeCanvas.labels.clear();
  assert(renderHome(homeCanvas,serviceHome,View::Services,false,4));
  assert(homeCanvas.has("低下サービス　・　性能低下")&&homeCanvas.has("障害発生"));
  homeCanvas.labels.clear();
  assert(renderHome(homeCanvas,serviceHome,View::Services,false,1,true));
  assert(homeCanvas.has("前回取得した状態")&&homeCanvas.has("サービス一覧"));


}
