#include <cassert>
#include <cstring>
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
  const char* history=R"({"source":"dmdata","observedAt":"2026-12-20T09:59:00Z","fetchedAt":"2026-12-20T09:59:10Z","expiresAt":"2026-12-20T10:04:10Z","status":"partial","payload":{"version":1,"kind":"earthquake","coverage":"partial","coveredFrom":null,"asOf":"2026-12-20T09:59:10Z","nextCursor":null,"items":[{"id":"small","reportedAt":"2026-12-20T09:59:00Z","maxIntensity":"1","hypocenter":null},{"id":"provisional","maxIntensity":null}]}})";
  pixovue::history::Page page{};
  assert(pixovue::history::decodePage(reinterpret_cast<const uint8_t*>(history),strlen(history),now,page));
  assert(page.count==2&&!strcmp(page.entries[0].intensity,"1")&&!page.entries[1].intensity[0]);
  SeismicSnapshot seismic{};assert(decodeSeismic(reinterpret_cast<const uint8_t*>(unavailable),strlen(unavailable),now,region,seismic)&&!seismic.meta.available);
}
