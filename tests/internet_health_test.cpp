#include "InternetHealthData.hpp"
#include "InternetHealthRender.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
using namespace pixovue::internet_health;
struct RenderCanvas : pixovue::Canvas {
  std::vector<std::string> labels;
  struct TextAt { int x; int y; std::string value; };
  std::vector<TextAt> textPositions;
  void fill(pixovue::Color) override {}
  void rect(int,int,int,int,pixovue::Color) override {}
  void line(pixovue::Point,pixovue::Point,pixovue::Color,int) override {}
  void circle(pixovue::Point,int,pixovue::Color) override {}
  void text(int x,int y,int,std::string_view label,pixovue::Color,bool,bool) override {labels.emplace_back(label);textPositions.push_back({x,y,std::string(label)});}
};
int main(){
  std::ifstream input("tests/fixtures/internet-health/synthetic.json");const std::string json((std::istreambuf_iterator<char>(input)),{});assert(!json.empty());
  Snapshot s;assert(decode(reinterpret_cast<const uint8_t*>(json.data()),json.size(),1797919800,s));assert(s.count==5&&s.synthetic&&s.partial);assert(!strcmp(s.countries[0].code,"JP"));assert(s.countries[0].v4.roots[0].hasP50&&s.countries[0].v4.roots[0].p50==22);assert(s.countries[0].v6.quality==Quality::Partial);assert(find(s,"BR")&&find(s,"BR")->v4.quality==Quality::Unknown);
  Snapshot stale;assert(decode(reinterpret_cast<const uint8_t*>(json.data()),json.size(),1797921001,stale)&&stale.stale);
  RenderCanvas rendered;panelText(rendered,540,15,std::string(120,'9')+" probes · "+std::string(120,'A')+" ASNs",pixovue::rgb(0xffffff));
  assert(rendered.labels.size()==1&&rendered.labels[0].find("…")!=std::string::npos&&rendered.labels[0].size()<200);
  auto makePartial=[&](const std::string& roots,bool fresh=false){std::string value=json;const auto family=value.find("\"v4\":{");assert(family!=std::string::npos);const auto quality=value.find("\"q\":1",family);assert(quality!=std::string::npos);if(!fresh)value.replace(quality,5,"\"q\":2");const auto rootKey=value.find("\"roots\":",family);assert(rootKey!=std::string::npos);const auto start=value.find('[',rootKey);const auto end=value.find("],\"lastKnownState\"",start);assert(start!=std::string::npos&&end!=std::string::npos);value.replace(start,end-start+1,roots);return value;};
  auto partialEmpty=makePartial("[]");Snapshot emptyRoots;assert(decode(reinterpret_cast<const uint8_t*>(partialEmpty.data()),partialEmpty.size(),1797919800,emptyRoots));assert(emptyRoots.countries[0].v4.quality==Quality::Partial&&emptyRoots.countries[0].v4.roots[0].measurement==0&&emptyRoots.countries[0].v4.roots[1].measurement==0&&emptyRoots.countries[0].v4.roots[2].measurement==0);
  auto partialFamily=makePartial("[[1004,20,15,4,45,45,17,null,1,0]]");Snapshot oneRoot;assert(decode(reinterpret_cast<const uint8_t*>(partialFamily.data()),partialFamily.size(),1797919800,oneRoot));assert(oneRoot.countries[0].v4.roots[0].measurement==0&&oneRoot.countries[0].v4.roots[1].measurement==1004&&oneRoot.countries[0].v4.roots[2].measurement==0);
  auto incompleteFresh=makePartial("[[1009,20,15,4,45,44,22,null,1,0],[1004,20,15,4,45,45,17,null,1,0]]",true);Snapshot rejectFresh;assert(!decode(reinterpret_cast<const uint8_t*>(incompleteFresh.data()),incompleteFresh.size(),1797919800,rejectFresh));
  auto invalidFreshRoot=makePartial("[[1009,20,5,2,15,15,22,null,1,0]]");Snapshot rejectRoot;assert(!decode(reinterpret_cast<const uint8_t*>(invalidFreshRoot.data()),invalidFreshRoot.size(),1797919800,rejectRoot));
  std::string bad=json;const auto at=bad.find("[1009,20");assert(at!=std::string::npos);bad.replace(at,8,"[1009,1");Snapshot invalid;assert(!decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid));
  bad=json;const auto extra=bad.find("\"status\":\"partial\"");bad.insert(extra,"\"unexpected\":1,");assert(!decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid));
  const std::string unavailable="{\"source\":\"ripe-atlas\",\"observedAt\":null,\"fetchedAt\":\"2026-12-22T06:10:00Z\",\"expiresAt\":\"2026-12-22T06:11:00Z\",\"status\":\"unavailable\",\"payload\":null}";Snapshot empty;assert(decode(reinterpret_cast<const uint8_t*>(unavailable.data()),unavailable.size(),1797919800,empty)&&empty.unavailable);
  assert(!strcmp(kTargetCountries[0],"JP")&&targetCountry("KR")&&targetCountry("TW")&&targetCountry("SG")&&targetCountry("AU")&&targetCountry("US"));assert(!targetCountry("DE")&&!targetCountry("GB")&&!targetCountry("BR"));
  assert(mapControlAt(kAfControl.x,kAfControl.y).family&&mapControlAt(kAfControl.x+kAfControl.w-1,kAfControl.y+kAfControl.h-1).family);
  assert(!mapControlAt(kAfControl.x-1,kAfControl.y).family&&!mapControlAt(kAfControl.x+kAfControl.w,kAfControl.y).family&&!mapControlAt(kAfControl.x,kAfControl.y+kAfControl.h).family);
  assert(mapControlAt(kRootControls[0].x,kRootControls[0].y).root==0&&mapControlAt(kRootControls[0].x+kRootControls[0].w-1,kRootControls[0].y+kRootControls[0].h-1).root==0);
  assert(mapControlAt(kRootControls[0].x+kRootControls[0].w,kRootControls[0].y).root==-1&&mapControlAt(kRootControls[1].x,kRootControls[1].y).root==1&&mapControlAt(kRootControls[1].x+kRootControls[1].w-1,kRootControls[1].y+kRootControls[1].h-1).root==1);
  assert(mapControlAt(kRootControls[1].x+kRootControls[1].w,kRootControls[1].y).root==-1&&mapControlAt(kRootControls[2].x,kRootControls[2].y).root==2&&mapControlAt(kRootControls[2].x+kRootControls[2].w-1,kRootControls[2].y+kRootControls[2].h-1).root==2);
  assert(mapControlAt(kRootControls[2].x+kRootControls[2].w,kRootControls[2].y).root==-1&&mapControlAt(kRootControls[0].x,kRootControls[0].y+kRootControls[0].h).root==-1);
  assert(kMapRect.x==48&&kMapRect.y==165&&kMapRect.w==760&&kMapRect.h==470);
  assert(kMapRect.x+kMapRect.w<=808&&kMapRect.y+kMapRect.h<=635);
  assert(homeEvidenceAt(784,600,false)&&!homeEvidenceAt(1072,600,false));
  assert(homeProtocolAt(784,600)==-1&&homeProtocolAt(1072,600)==-1);
  assert(homeEvidenceAt(900,300,false)&&homeEvidenceAt(600,700,true));
  assert(homeEvidenceAt(100,300,true)&&!homeEvidenceAt(600,1040,true));
  assert(homeProtocolAt(600,1040,true)==-1);
  for(bool vertical:{false,true})for(int i=0;i<3;++i){
    const auto tab=homeProtocolControl(i,vertical);
    assert(homeProtocolAt(tab.x+tab.w/2,tab.y+tab.h/2,vertical)==i);
    assert(homeProtocolAt(tab.x,tab.y+tab.h,vertical)==-1);
  }
  rendered.labels.clear();render(rendered,s,"JP",false,0,true,1797919800,1280,800);
  for(const auto* label:{"部分取得","観測上の変動","過去の観測","IPv4 → IPv6","Root A","Root F","Root K"})
    assert(std::find(rendered.labels.begin(),rendered.labels.end(),label)!=rendered.labels.end());
  assert(mapMarker(empty,"JP",false,false)==MapMarker::Unobserved);assert(mapMarker(s,"JP",true,false)==MapMarker::Partial);assert(mapMarker(s,"JP",false,false)==MapMarker::BaselineWarming);assert(mapMarker(stale,"JP",false,true)==MapMarker::Stale);
  assert(!strcmp(markerCountryAt(empty,kMapRect.x+856*kMapRect.w/1000,kMapRect.y+178*kMapRect.h/600,false,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h),"KR"));assert(!strcmp(markerCountryAt(empty,kMapRect.x+836*kMapRect.w/1000,kMapRect.y+221*kMapRect.h/600,true,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h),"TW"));assert(!strcmp(markerCountryAt(empty,kMapRect.x+788*kMapRect.w/1000,kMapRect.y+296*kMapRect.h/600,false,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h),"SG"));assert(!markerCountryAt(empty,10,10,false,kMapRect.x,kMapRect.y,kMapRect.w,kMapRect.h));
  WorldSummaryFamily recentCoverage;recentCoverage.supported=true;recentCoverage.quality=Quality::Partial;recentCoverage.windowEnd=1797919200;recentCoverage.reporting=20;assert(recentCoverageOnly(&recentCoverage,1797919800));recentCoverage.reporting=0;assert(!recentCoverageOnly(&recentCoverage,1797919800));recentCoverage.reporting=20;assert(!recentCoverageOnly(&recentCoverage,1797921001));recentCoverage.quality=Quality::Fresh;recentCoverage.state=State::Unknown;recentCoverage.baselineReady=false;assert(recentCoverageOnly(&recentCoverage,1797919800));recentCoverage.state=State::WithinBaseline;recentCoverage.baselineReady=true;assert(!recentCoverageOnly(&recentCoverage,1797919800));
  WorldSnapshot coverageWorld;coverageWorld.count=4;coverageWorld.countries[0].v4={Quality::Partial,State::Unknown,Reason::LowCoverage,false,true,1797919200,3};coverageWorld.countries[1].v4={Quality::Partial,State::Unknown,Reason::LowCoverage,false,true,1797919200,0};coverageWorld.countries[2].v4={Quality::Stale,State::Unknown,Reason::Stale,false,true,1797917000,4};coverageWorld.countries[3].v6={Quality::Partial,State::Unknown,Reason::LowCoverage,false,true,1797919200,2};assert(recentReportingCountries(coverageWorld,false,1797919800)==1);assert(recentReportingCountries(coverageWorld,true,1797919800)==1);
  std::string world="{\"schemaVersion\":2,\"synthetic\":true,\"sourceLabel\":\"RIPE Atlas (RIPE NCC) — SYNTHETIC\",\"sourceUrl\":\"https://atlas.ripe.net/\",\"fetchedAt\":1797919800,\"countries\":[";for(int i=0;i<250;++i){if(i)world+=',';const char a=char('A'+i/26),b=char('A'+i%26);world+="[\""+std::string(1,a)+b+"\",[0,0,3,false,0,0],null]";}world+="]}";WorldSnapshot all;assert(decodeWorldSummary(reinterpret_cast<const uint8_t*>(world.data()),world.size(),all));assert(all.count==250&&find(all,"JP")&&find(all,"AA")&&find(all,"JJ"));assert(!strcmp(mapCountryAt(all,kMapRect.x+310*kMapRect.w/1000,kMapRect.y+240*kMapRect.h/600),"BQ"));
  std::string overWorld=world;const auto closeCountries=overWorld.rfind("]}");assert(closeCountries!=std::string::npos);overWorld.insert(closeCountries,",[\"ZZ\",null,null]");WorldSnapshot rejectWorld;assert(!decodeWorldSummary(reinterpret_cast<const uint8_t*>(overWorld.data()),overWorld.size(),rejectWorld));
  std::string wrongProductionCount=world;const auto syntheticFlag=wrongProductionCount.find("\"synthetic\":true");wrongProductionCount.replace(syntheticFlag,16,"\"synthetic\":false");const auto syntheticLabel=wrongProductionCount.find(" — SYNTHETIC");wrongProductionCount.erase(syntheticLabel,12);WorldSnapshot rejectCount;assert(!decodeWorldSummary(reinterpret_cast<const uint8_t*>(wrongProductionCount.data()),wrongProductionCount.size(),rejectCount));
  const std::string detail="{\"schemaVersion\":2,\"synthetic\":true,\"sourceLabel\":\"RIPE Atlas (RIPE NCC) — SYNTHETIC\",\"sourceUrl\":\"https://atlas.ripe.net/\",\"cc\":\"JP\",\"v4\":{\"windowEnd\":1797919200,\"fetchedAt\":1797919800,\"asOf\":null,\"region\":{\"q\":0,\"s\":0,\"r\":3,\"b\":false,\"roots\":[],\"lastKnownState\":null,\"lastKnownAt\":null}},\"v6\":null}";WorldDetail selected;assert(decodeWorldDetail(reinterpret_cast<const uint8_t*>(detail.data()),detail.size(),1797919800,selected));assert(!strcmp(selected.code,"JP")&&selected.v4.supported&&!selected.v6.supported&&!selected.v4.hasAsOf);
  WorldSnapshot layoutWorld{};layoutWorld.count=1;layoutWorld.unavailable=false;layoutWorld.fetchedAt=1797919800;std::strcpy(layoutWorld.countries[0].code,"JP");layoutWorld.countries[0].v4={Quality::Fresh,State::WithinBaseline,Reason::None,true,true,1797919200,3};
  WorldDetail layoutDetail{};std::strcpy(layoutDetail.code,"JP");layoutDetail.v4.supported=true;layoutDetail.v4.windowEnd=1797919200;layoutDetail.v4.region.quality=Quality::Fresh;layoutDetail.v4.region.state=State::WithinBaseline;layoutDetail.v4.region.roots[0].hasP50=true;layoutDetail.v4.region.roots[0].p50=42;
  RenderCanvas layoutCanvas;renderWorld(layoutCanvas,layoutWorld,&layoutDetail,"JP",false,0,true,1797919800);
  const auto mainValue=std::find_if(layoutCanvas.textPositions.begin(),layoutCanvas.textPositions.end(),[](const auto& item){return item.value=="42 ms";});
  assert(mainValue!=layoutCanvas.textPositions.end()&&mainValue->x>=kMapRect.x+kMapRect.w);
  for(const auto* label:{"IPv4 → IPv6","Root A","Root F","Root K","損失率","集計終了","観測範囲"})
    assert(std::find(layoutCanvas.labels.begin(),layoutCanvas.labels.end(),label)!=layoutCanvas.labels.end());
  assert(!reading(layoutWorld,&layoutDetail,"JP",false,0,false,1797919800).probe);
  RenderCanvas home;assert(renderHome(home,all,&selected,"JP",false,0,true,1797919800));
  assert(std::any_of(home.labels.begin(),home.labels.end(),[](const std::string& v){return v.find("合成データ")!=std::string::npos;}));
  assert(std::none_of(home.labels.begin(),home.labels.end(),[](const std::string& v){return v.find("—")!=std::string::npos||v.find("·")!=std::string::npos;}));
  std::string partialDetail=detail;const auto noSample=partialDetail.find("\"q\":0,\"s\":0,\"r\":3");assert(noSample!=std::string::npos);partialDetail.replace(noSample,17,"\"q\":2,\"s\":0,\"r\":1");WorldDetail partialSelected;assert(decodeWorldDetail(reinterpret_cast<const uint8_t*>(partialDetail.data()),partialDetail.size(),1797919800,partialSelected));assert(partialSelected.v4.region.quality==Quality::Partial);
  std::string badAsOf=detail;const auto asOfNull=badAsOf.find("\"asOf\":null");badAsOf.replace(asOfNull,11,"\"asOf\":1797919200");WorldDetail rejectAsOf;assert(!decodeWorldDetail(reinterpret_cast<const uint8_t*>(badAsOf.data()),badAsOf.size(),1797919800,rejectAsOf));
  std::string wrongDetail=detail;const auto countryAt=wrongDetail.find("JP");wrongDetail.replace(countryAt,2,"JPN");WorldDetail rejectDetail;assert(!decodeWorldDetail(reinterpret_cast<const uint8_t*>(wrongDetail.data()),wrongDetail.size(),1797919800,rejectDetail));
  bad=json;const auto asof=bad.find("\"asOf\":\"2026-12-22T05:59:00Z\"");const auto asofEnd=bad.find(',',asof);bad.replace(asof,asofEnd-asof,"\"asOf\":null");assert(decode(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),1797919800,invalid)&&!invalid.hasAsOf);
  std::string oversized(32769,' ');assert(!decode(reinterpret_cast<const uint8_t*>(oversized.data()),oversized.size(),1797919800,invalid));
  std::cout<<"internet health: ok\n";
}
