#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "DisasterData.hpp"
#include "DisasterSnapshot.hpp"
#include "DisasterTelegram.hpp"
#include "LiveSeismic.hpp"
#include "DisasterHistory.hpp"

// All reports below are synthetic; no live alarm is produced by this test.
using namespace pixovue::ambient;
constexpr int64_t now=1797760800;
static const char* warning=R"(<Report xmlns="http://xml.kishou.go.jp/jmaxml1/"><Control><Title>緊急地震速報（警報）</Title><Status>通常</Status></Control><Head xmlns="http://xml.kishou.go.jp/jmaxml1/informationBasis1/"><Title>緊急地震速報（警報）</Title><ReportDateTime>2026-12-20T18:59:59+09:00</ReportDateTime><EventID>20261220185958</EventID><InfoType>発表</InfoType><Serial>1</Serial><InfoKind>緊急地震速報</InfoKind><Headline><Information type="緊急地震速報（細分区域）"><Item><Kind><Code>31</Code></Kind><Areas><Area><Code>341</Code></Area></Areas></Item></Information></Headline></Head><Body xmlns="http://xml.kishou.go.jp/jmaxml1/body/seismology1/"><Earthquake><Hypocenter><Area><Name>合成震央</Name></Area></Hypocenter></Earthquake></Body></Report>)";
int main(){
  WeatherAlerts a{};
  const char* json=R"({"source":"jma","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"version":1,"areaRevision":"synthetic","area":{"name":"合成地域","mode":"fixed"},"issuer":"合成","coverage":"complete","alerts":[{"key":"synthetic:03","name":"レベル３大雨警報","targetName":"合成地域","kind":"warning","level":3,"issuedAt":"2026-12-20T09:59:00Z"}],"totalActive":1,"truncated":false}})";
  assert(decodeWeatherAlerts(reinterpret_cast<const uint8_t*>(json),strlen(json),now,a));
  assert(!a.lastKnown);
  std::string lastKnownJson=json;
  const std::string fixedMode="\"mode\":\"fixed\"";
  lastKnownJson.replace(lastKnownJson.find(fixedMode),fixedMode.size(),fixedMode+",\"locationBasis\":\"last_known\"");
  WeatherAlerts lastKnown{};
  assert(decodeWeatherAlerts(reinterpret_cast<const uint8_t*>(lastKnownJson.data()),lastKnownJson.size(),now,lastKnown));
  assert(lastKnown.fixed&&lastKnown.lastKnown);
  DisasterState state{};assert(reduceAlerts(state,a)&&state.interruptPending&&state.alerts.count==1);
  state.interruptPending=false;assert(reduceAlerts(state,a)&&!state.interruptPending);
  auto partial=a;partial.count=partial.total=0;partial.meta.partial=true;assert(reduceAlerts(state,partial)&&state.alerts.count==1);
  auto clear=a;clear.count=clear.total=0;assert(reduceAlerts(state,clear)&&state.alerts.count==0);
  const auto parsed=pixovue::eew::parseTelegram(reinterpret_cast<const uint8_t*>(warning),strlen(warning),"VXSE43","synthetic-id",{"341"},now);
  assert(parsed.valid&&parsed.update.target==pixovue::eew::Target::In);
  auto unknown=pixovue::eew::parseTelegram(reinterpret_cast<const uint8_t*>(warning),strlen(warning),"VXSE43","synthetic-id",{},now);
  assert(unknown.valid&&unknown.update.target==pixovue::eew::Target::Unknown);
  std::string bad="<!DOCTYPE Report [<!ENTITY x SYSTEM 'file:///etc/passwd'>]>"+std::string(warning);
  assert(!pixovue::eew::parseTelegram(reinterpret_cast<const uint8_t*>(bad.data()),bad.size(),"VXSE43","synthetic-id",{},now).valid);
  Region region{};const char* unavailable=R"({"source":"dmdata","status":"unavailable","payload":null})";
  const char* lastKnownRegion=R"({"source":"jma","observedAt":"2026-12-20T00:00:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"version":1,"areaRevision":"synthetic","validUntil":"2026-12-20T10:04:10Z","area":{"code":"1220700","name":"合成地域（最終測位 12/20 09:00）","mode":"fixed","locationBasis":"last_known"},"eew":{"state":"unavailable","codes":[]},"observed":{"state":"resolved","codes":["1220700"]},"tsunami":{"state":"not_applicable","codes":[]}}})";
  Region lastRegion{};
  assert(decodeRegion(reinterpret_cast<const uint8_t*>(lastKnownRegion),strlen(lastKnownRegion),now,lastRegion));
  assert(lastRegion.fixed&&lastRegion.lastKnown&&lastRegion.eewCount==0&&lastRegion.observedCount==1);
  LiveSeismic ledger{};
  Tsunami area{};strcpy(area.id,"synthetic");strcpy(area.code,"310");strcpy(area.kindCode,"62");strcpy(area.reportedAt,"2026-12-20T18:59:55+09:00");area.active=true;
  assert(tsunamiSeverity(area)==1);
  assert(mergeTsunamiArea(ledger,area));assert(!mergeTsunamiArea(ledger,area));
  normalizeTsunamiLedger(ledger,region,now);assert(ledger.major&&!ledger.areas[0].local);
  auto raised=area;strcpy(raised.kindCode,"51");strcpy(raised.reportedAt,"2026-12-20T18:59:56+09:00");
  assert(mergeTsunamiArea(ledger,raised)&&tsunamiSeverity(ledger.areas[0])==2);
  assert(!mergeTsunamiArea(ledger,area));
  auto cleared=raised;cleared.active=false;strcpy(cleared.reportedAt,"2026-12-20T18:59:57+09:00");
  assert(mergeTsunamiArea(ledger,cleared));normalizeTsunamiLedger(ledger,region,now);assert(!ledger.major);
  // TS-03: cancellation is an event-level tombstone, even with no area rows.
  LiveSeismic cancelFirst{};auto t1=area;t1.active=true;strcpy(t1.reportedAt,"2026-12-20T18:59:55+09:00");
  auto t2=t1;strcpy(t2.reportedAt,"2026-12-20T18:59:56+09:00");
  const char* t3="2026-12-20T18:59:57+09:00";
  assert(mergeTsunamiArea(cancelFirst,t1));
  assert(mergeTsunamiTombstone(cancelFirst,"synthetic",t3));
  assert(cancelFirst.areaCount==1&&!cancelFirst.areas[0].active&&cancelFirst.areas[0].cancel);
  assert(!mergeTsunamiArea(cancelFirst,t2));
  LiveSeismic cancelFirstOrder{};
  assert(mergeTsunamiTombstone(cancelFirstOrder,"synthetic",t3));
  assert(mergeTsunamiArea(cancelFirstOrder,t1));
  assert(cancelFirstOrder.tombstoneCount==1&&cancelFirstOrder.areaCount==1&&!cancelFirstOrder.areas[0].active&&cancelFirstOrder.areas[0].cancel);
  LiveSeismic sharedRegion{};auto eventB=t1;strcpy(eventB.id,"synthetic-b");
  assert(mergeTsunamiArea(sharedRegion,t1)&&mergeTsunamiArea(sharedRegion,eventB));
  assert(sharedRegion.areaCount==2);
  LiveSeismic snapshotThenLive{};assert(mergeTsunamiArea(snapshotThenLive,t1));
  assert(mergeTsunamiLiveArea(snapshotThenLive,t1));
  assert(!mergeTsunamiLiveArea(snapshotThenLive,t1));
  LiveSeismic sameTimeLedger{};assert(mergeTsunamiArea(sameTimeLedger,t1));
  auto sameTimeConflict=t1;sameTimeConflict.active=false;
  assert(!mergeTsunamiArea(sameTimeLedger,sameTimeConflict));
  assert(sameTimeLedger.conflicts==1&&sameTimeLedger.coveragePartial&&sameTimeLedger.areas[0].conflict);
  LiveSeismic cancelOlderThanArea{};auto newerArea=t1;strcpy(newerArea.reportedAt,"2026-12-20T18:59:58+09:00");
  assert(mergeTsunamiArea(cancelOlderThanArea,newerArea));
  assert(mergeTsunamiTombstone(cancelOlderThanArea,"synthetic",t3));
  assert(cancelOlderThanArea.areas[0].active&&!cancelOlderThanArea.areas[0].cancel&&cancelOlderThanArea.areas[0].conflict);
  assert(!strcmp(cancelOlderThanArea.areas[0].reportedAt,"2026-12-20T18:59:58+09:00")&&cancelOlderThanArea.coveragePartial);
  LiveSeismic recoveryWatermarked{};recoveryWatermarked.recoveryWatermark=tsunamiTime(t3);
  assert(!mergeTsunamiArea(recoveryWatermarked,t2)&&recoveryWatermarked.coveragePartial);
  LiveSeismic compacted{};assert(mergeTsunamiArea(compacted,t1)&&mergeTsunamiArea(compacted,eventB));
  assert(mergeTsunamiTombstone(compacted,t1.id,t3));
  compactTsunamiLedger(compacted,tsunamiTime(t3)+8*86400);
  assert(compacted.areaCount==1&&compacted.areas[0].active&&!strcmp(compacted.areas[0].id,eventB.id));
  assert(compacted.tombstoneCount==0&&compacted.recoveryWatermark==tsunamiTime(t3));
  assert(!mergeTsunamiLiveArea(compacted,t2));
  assert(!mergeTsunamiArea(compacted,eventB,true));
  LiveSeismic tombstoneCapacity{};char tombstoneId[32]{};
  for(int i=0;i<32;++i){snprintf(tombstoneId,sizeof(tombstoneId),"old-event-%02d",i);assert(mergeTsunamiTombstone(tombstoneCapacity,tombstoneId,t1.reportedAt));}
  auto knownAtCapacity=t1;strcpy(knownAtCapacity.id,"capacity-event");assert(mergeTsunamiArea(tombstoneCapacity,knownAtCapacity));
  assert(!mergeTsunamiTombstone(tombstoneCapacity,"capacity-event",t3));
  assert(tombstoneCapacity.tombstoneOverflow&&tombstoneCapacity.coveragePartial&&tombstoneCapacity.areas[0].cancel&&!tombstoneCapacity.areas[0].active);
  assert(!mergeTsunamiArea(tombstoneCapacity,knownAtCapacity));
  auto makeTsunamiXml=[](const std::vector<std::pair<std::string,std::string>>& entries){
    std::string xml=R"(<Report xmlns="http://xml.kishou.go.jp/jmaxml1/"><Control><Status>通常</Status></Control><Head xmlns="http://xml.kishou.go.jp/jmaxml1/informationBasis1/"><ReportDateTime>2026-12-20T09:59:00Z</ReportDateTime><EventID>20261220095900</EventID><InfoType>発表</InfoType></Head><Body xmlns="http://xml.kishou.go.jp/jmaxml1/body/seismology1/"><Tsunami><Forecast>)";
    for(const auto& [code,kind]:entries)xml+="<Item><Area><Code>"+code+"</Code><Name>合成沿岸</Name></Area><Category><Kind><Name>合成区分</Name><Code>"+kind+"</Code></Kind></Category></Item>";
    return xml+"</Forecast></Tsunami></Body></Report>";
  };
  auto parseSynthetic=[&](const std::vector<std::pair<std::string,std::string>>& entries,LiveSeismic& parsed){auto xml=makeTsunamiXml(entries);assert(parseLiveSeismic(reinterpret_cast<const uint8_t*>(xml.data()),xml.size(),"VTSE41",region,now,parsed));};
  LiveSeismic unknownKind{};parseSynthetic({{"310","99"}},unknownKind);assert(unknownKind.areaCount==0&&unknownKind.unknownAreas==1&&unknownKind.coveragePartial);
  LiveSeismic unknownRegion{};parseSynthetic({{"999","51"}},unknownRegion);assert(unknownRegion.areaCount==1&&unknownRegion.unknownAreas==1&&unknownRegion.coveragePartial&&!unknownRegion.areas[0].local);
  std::vector<std::pair<std::string,std::string>> officialRows;for(auto code:tsunamiForecastCodes)officialRows.emplace_back(std::to_string(code),"51");
  LiveSeismic officialAreas{};parseSynthetic(officialRows,officialAreas);assert(officialAreas.areaCount==66&&!officialAreas.coveragePartial);
  LiveSeismic duplicateRows{};parseSynthetic({{"310","51"},{"310","51"}},duplicateRows);assert(duplicateRows.areaCount==1&&duplicateRows.duplicateAreas==1);
  LiveSeismic conflictingRows{};parseSynthetic({{"310","51"},{"310","52"}},conflictingRows);assert(conflictingRows.areaCount==1&&conflictingRows.conflicts==1&&conflictingRows.coveragePartial&&conflictingRows.areas[0].conflict);
  std::vector<std::pair<std::string,std::string>> overflowRows;for(int i=1;i<=129;++i){char code[8]{};snprintf(code,sizeof(code),"%03d",i);overflowRows.emplace_back(code,"51");}
  LiveSeismic liveOverflow{};parseSynthetic(overflowRows,liveOverflow);assert(liveOverflow.areaCount==128&&liveOverflow.overflowAreas==1&&liveOverflow.coveragePartial);
  // Snapshot capacity covers all 66 official forecast regions and 81 synthetic rows.
  static_assert(kTsunamiRegions>=81,"snapshot must not truncate the 81-row regression");
  std::string currentRows;
  for(int i=1;i<=81;++i){if(i>1)currentRows+=',';char code[8];snprintf(code,sizeof(code),"%03u",unsigned(tsunamiForecastCodes[(i-1)%66]));const char* eventId=i<=66?"synthetic":"synthetic-b";currentRows+="{\"eventId\":\""+std::string(eventId)+"\",\"reportedAt\":\"2026-12-20T09:59:00Z\",\"code\":\""+std::string(code)+"\",\"kindCode\":\"51\",\"name\":\"合成区域\",\"kind\":\"津波警報\",\"active\":true,\"canceled\":false,\"observations\":[]}";}
  std::string snapshotJson=R"({"source":"dmdata","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"version":2,"earthquakes":{"coverage":"complete","events":[]},"tsunami":{"coverage":"complete","expectedAreas":66,"decodedAreas":66,"unknownAreas":0,"duplicateAreas":0,"overflowAreas":0,"conflicts":0,"unresolvedConflicts":0,"total":82,"returned":82,"truncated":false,"lastSuccessfulAt":"2026-12-20T09:58:00Z","recoveryWatermark":null,"current":[)"+currentRows+R"(],"tombstones":[{"eventId":"canceled-event","reportedAt":"2026-12-20T09:58:00Z","reportType":"VTSE41"}],"reports":[]}}})";
  SeismicSnapshot capacitySnapshot{};
  assert(decodeSeismic(reinterpret_cast<const uint8_t*>(snapshotJson.data()),snapshotJson.size(),now,region,capacitySnapshot));
  assert(capacitySnapshot.currentCount==81&&capacitySnapshot.expectedAreas==66&&capacitySnapshot.decodedAreas==66&&capacitySnapshot.tsunamiComplete);
  assert(capacitySnapshot.schemaVersion==2&&capacitySnapshot.returnedRows==82&&capacitySnapshot.tsunamiLastSuccessfulAt>0);
  assert(capacitySnapshot.tombstoneCount==1&&!strcmp(capacitySnapshot.tombstones[0].id,"canceled-event"));
  const char* legacySnapshot=R"({"source":"dmdata","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"ok","payload":{"version":1,"earthquakes":{"coverage":"complete","events":[]},"tsunami":{"coverage":"partial","current":[],"reports":[]}}})";
  SeismicSnapshot legacyDecoded{};assert(decodeSeismic(reinterpret_cast<const uint8_t*>(legacySnapshot),strlen(legacySnapshot),now,region,legacyDecoded));
  assert(legacyDecoded.schemaVersion==1&&!legacyDecoded.tsunamiComplete);
  LiveSeismic tombstonesFromSnapshot{};assert(mergeTsunamiTombstone(tombstonesFromSnapshot,capacitySnapshot.tombstones[0].id,capacitySnapshot.tombstones[0].reportedAt,capacitySnapshot.tombstones[0].reportType));
  auto canceledEventArea=t1;strcpy(canceledEventArea.id,"canceled-event");
  assert(mergeTsunamiArea(tombstonesFromSnapshot,canceledEventArea));
  assert(tombstonesFromSnapshot.areaCount==1&&!tombstonesFromSnapshot.areas[0].active&&tombstonesFromSnapshot.areas[0].cancel);
  auto partialSnapshotJson=snapshotJson;
  auto tsunamiAt=partialSnapshotJson.find("\"tsunami\":{");assert(tsunamiAt!=std::string::npos);
  auto coverageAt=partialSnapshotJson.find("\"coverage\":\"complete\"",tsunamiAt);assert(coverageAt!=std::string::npos);
  partialSnapshotJson.replace(coverageAt,strlen("\"coverage\":\"complete\""),"\"coverage\":\"partial\"");
  auto totalAt=partialSnapshotJson.find("\"total\":82");assert(totalAt!=std::string::npos);partialSnapshotJson.replace(totalAt,strlen("\"total\":82"),"\"total\":83");
  auto overflowAt=partialSnapshotJson.find("\"overflowAreas\":0");assert(overflowAt!=std::string::npos);partialSnapshotJson.replace(overflowAt,strlen("\"overflowAreas\":0"),"\"overflowAreas\":1");
  auto truncatedAt=partialSnapshotJson.find("\"truncated\":false");assert(truncatedAt!=std::string::npos);partialSnapshotJson.replace(truncatedAt,strlen("\"truncated\":false"),"\"truncated\":true");
  SeismicSnapshot partialSnapshot{};
  assert(decodeSeismic(reinterpret_cast<const uint8_t*>(partialSnapshotJson.data()),partialSnapshotJson.size(),now,region,partialSnapshot));
  assert(!partialSnapshot.tsunamiComplete&&partialSnapshot.tsunamiOverflow&&partialSnapshot.currentCount==81);
  std::ifstream fixtureFile("server/test/fixtures/tsunami_cancel_race.json");
  assert(fixtureFile.good());
  std::string fixtureText((std::istreambuf_iterator<char>(fixtureFile)),std::istreambuf_iterator<char>());
  JsonDocument fixtureDoc;assert(!deserializeJson(fixtureDoc,fixtureText));
  for(JsonObjectConst testCase:fixtureDoc["cases"].as<JsonArrayConst>()){
    LiveSeismic replay{};
    for(JsonObjectConst report:testCase["reports"].as<JsonArrayConst>()){
      const char* eventId=report["id"]|"";const char* reportedAt=report["reportedAt"]|"";
      if(report["cancel"]|false){assert(mergeTsunamiTombstone(replay,eventId,reportedAt,"VTSE41"));continue;}
      for(JsonObjectConst sourceArea:report["areas"].as<JsonArrayConst>()){
        Tsunami replayArea{};strcpy(replayArea.id,eventId);strcpy(replayArea.reportedAt,reportedAt);
        assert(copyText(sourceArea["code"],replayArea.code,sizeof(replayArea.code)));
        assert(copyText(sourceArea["name"],replayArea.name,sizeof(replayArea.name)));
        assert(copyText(sourceArea["kind"],replayArea.kind,sizeof(replayArea.kind)));
        assert(copyText(sourceArea["kindCode"],replayArea.kindCode,sizeof(replayArea.kindCode)));
        replayArea.active=true;mergeTsunamiArea(replay,replayArea);
      }
    }
    const auto expected=testCase["expected"].as<JsonObjectConst>();
    const char* eventId=expected["eventId"]|"";const char* areaCode=expected["areaCode"]|"";
    assert(tsunamiTombstone(replay,eventId));bool found=false;
    for(size_t i=0;i<replay.areaCount;++i){const auto& replayArea=replay.areas[i];if(strcmp(replayArea.id,eventId)||strcmp(replayArea.code,areaCode))continue;
      assert(replayArea.active==expected["active"].as<bool>()&&replayArea.cancel==expected["canceled"].as<bool>());
      assert(replayArea.conflict==(expected["conflict"]|false));
      assert(!strcmp(replayArea.reportedAt,expected["reportedAt"].as<const char*>()));found=true;}
    assert(found&&expected["tombstone"].as<bool>());
  }
  const char* history=R"({"source":"dmdata","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"partial","payload":{"version":1,"kind":"earthquake","coverage":"partial","coveredFrom":null,"asOf":"2026-12-20T09:59:10Z","nextCursor":null,"items":[{"id":"small","reportedAt":"2026-12-20T09:59:00Z","maxIntensity":"1","hypocenter":null},{"id":"provisional","maxIntensity":null}]}})";
  pixovue::history::Page page{};
  assert(pixovue::history::decodePage(reinterpret_cast<const uint8_t*>(history),strlen(history),now,page));
  assert(page.count==2&&!strcmp(page.entries[0].intensity,"1")&&!page.entries[1].intensity[0]);
  SeismicSnapshot seismic{};assert(decodeSeismic(reinterpret_cast<const uint8_t*>(unavailable),strlen(unavailable),now,region,seismic)&&!seismic.meta.available);
}
