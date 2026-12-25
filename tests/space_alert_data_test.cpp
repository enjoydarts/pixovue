#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include "SpaceAlertData.hpp"
using namespace pixovue::spacealert;
static const char* fixture =
    R"({"schemaVersion":1,"revision":3,"snapshotAt":1798228800,"coverage":"fresh","synthetic":false,"sourceHealth":[{"source":"noaa-alerts","state":"fresh","lastSuccessAt":1798228790,"observedAt":1798228780,"issueAt":null}],"active":[{"id":"swpc:ALTK06:123","revision":3,"family":"flare","origin":"official","kind":"published","lifecycle":"alert","level":2,"eventAt":1798228780,"issuedAt":1798228790,"evidenceAt":1798228780,"summaryJa":"M2.1 フレア速報","sourceRef":"ALTK06","correlationId":"flare-123","notificationEligibleUntil":1798229400}],"recent":[],"truncated":false})";
int main() {
  Snapshot s{};
  assert(decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(fixture), strlen(fixture), 1798228800, s));
  assert(s.valid && s.coverage == Coverage::Fresh && s.activeCount == 1);
  assert(s.active[0].origin == Origin::Official && s.active[0].level == 2 &&
         notificationEligible(s, s.active[0], 1798228800));
  s.synthetic = true;
  assert(!notificationEligible(s, s.active[0], 1798228800));
  s.synthetic = false;
  assert(!s.nict.valid);  // Legacy/NOAA-only payloads remain valid and NICT stays optional.
  s.coverage = Coverage::Partial;
  assert(notificationEligible(s, s.active[0], 1798228800));
  s.truncated = true;
  assert(!notificationEligible(s, s.active[0], 1798228800));
  s.truncated = false;
  s.coverage = Coverage::Fresh;
  assert(!notificationEligible(s, s.active[0], 1798229400));
  const std::string original(fixture);
  const std::string badCoverage = original.substr(0, original.find("\"fresh\"")) + "\"ready\"" +
                                  original.substr(original.find("\"fresh\"") + 7);
  const std::string badLevel = original.substr(0, original.find("\"level\":2")) + "\"level\":9" +
                               original.substr(original.find("\"level\":2") + 9);
  const std::string badRevision = original.substr(0, original.find("\"revision\":3")) + "\"revision\":\"3\"" +
                                  original.substr(original.find("\"revision\":3") + 12);
  const std::string badTime = original.substr(0, original.find("\"eventAt\":1798228780")) +
                              "\"eventAt\":\"1798228780\"" +
                              original.substr(original.find("\"eventAt\":1798228780") + 22);
  for (const auto& bad : {badCoverage, badLevel, badRevision, badTime})
    assert(!decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), 1798228800, s));
  const std::string nict = R"(,"synthetic":true,"nict":{"schemaVersion":1,"synthetic":true,"sources":[{"id":"nict_wdc_archive","state":"fixture"}],"stations":[{"station":"TO536","observedAt":1798228700,"foF2MHz":8.4,"quality":"valid","points":[1798221500,7.1,1798225100,null,1798228700,8.4]}],"radiation":[{"particle":"electron","observedAt":1798228700,"value":-2.5,"channel":"fixture-electron","unit":"fixture-count","quality":"synthetic_fixture"}],"reports":[{"label":"Test alert","category":"flare-start","issuedAt":null,"receivedAt":1798228700}]})";
  const std::string withNict = original.substr(0, original.size() - 1) + nict + "}";
  assert(decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(withNict.data()), withNict.size(), 1798228800, s));
  assert(s.valid && s.synthetic && s.nict.valid && s.nict.synthetic && s.activeCount == 1);
  assert(s.nict.stationCount == 1 && s.nict.stations[0].pointCount == 3);
  assert(s.nict.stations[0].points[1].epoch == 1798225100 && !s.nict.stations[0].points[1].hasValue);
  assert(s.nict.radiationCount == 1 && s.nict.radiation[0].value == -2.5);
  assert(s.nict.reportCount == 1 && s.nict.reports[0].issuedAt == 0);
  assert(!notificationEligible(s, s.active[0], 1798228800));
  const std::string statusOnly = original.substr(0, original.size() - 1) +
      R"(,"nict":{"schemaVersion":1,"synthetic":false,"sources":[{"id":"nict_seda_public_files","state":"verification_pending"},{"id":"nict_wdc_archive","state":"verification_pending"},{"id":"nict_email","state":"subscription_pending"}],"stations":[],"radiation":[],"reports":[]})" + "}";
  assert(decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(statusOnly.data()), statusOnly.size(), 1798228800, s));
  assert(s.valid && s.nict.valid && !s.nict.synthetic && s.nict.sourceCount == 3 && s.nict.stationCount == 0);
  auto malformedNictKeepsNoaa = [&](const std::string& suffix) {
    const std::string payload = original.substr(0, original.size() - 1) + suffix + "}";
    assert(decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(payload.data()), payload.size(), 1798228800, s));
    assert(s.valid && s.activeCount == 1 && !s.nict.valid);
    assert(notificationEligible(s, s.active[0], 1798228800));
  };
  malformedNictKeepsNoaa(R"(,"nict":{"schemaVersion":1,"synthetic":true,"sources":[],"stations":[],"radiation":[],"reports":[]})");
  malformedNictKeepsNoaa(R"(,"nict":{"schemaVersion":1,"synthetic":false,"sources":[],"stations":[{"station":"XX000","observedAt":null,"foF2MHz":null,"quality":"missing","points":[]}],"radiation":[],"reports":[]})");
  malformedNictKeepsNoaa(R"(,"nict":{"schemaVersion":1,"synthetic":false,"sources":[],"stations":[{"station":"TO536","observedAt":1798228700,"foF2MHz":8.4,"quality":"valid","points":[1798228700,8,1798228701,null,1798228702,8,1798228703,8,1798228704,8,1798228705,8,1798228706,8,1798228707,8,1798228708,8,1798228709,8,1798228710,8,1798228711,8,1798228712,8]}],"radiation":[],"reports":[]})");
  std::string huge(kMaxResponseBytes + 1, ' ');
  assert(!decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(huge.data()), huge.size(), 1798228800, s));
  return 0;
}
