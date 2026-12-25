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
  std::string huge(kMaxResponseBytes + 1, ' ');
  assert(!decodeSpaceAlerts(reinterpret_cast<const uint8_t*>(huge.data()), huge.size(), 1798228800, s));
  return 0;
}
