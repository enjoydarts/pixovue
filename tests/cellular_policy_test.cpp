#include <cassert>
#include <cstdint>
#include <limits>
#include <string>

#include "../firmware/pixovue/CellularPolicy.hpp"

using namespace pixovue::cellular;

namespace {

LinkInputs automaticInputs() {
  LinkInputs input;
  input.mode = LinkMode::Automatic;
  input.lteConfigured = true;
  return input;
}

void verifyLte(LinkPolicy& policy, LinkInputs& input, uint32_t at, uint32_t session) {
  input.lteSession = session;
  input.lteStage = LteStage::IpReady;
  const auto actions = policy.update(at, input);
  assert(policy.snapshot().route == Route::Lte);
  assert(policy.snapshot().state == LinkState::Probing);
  assert(policy.snapshot().canFetch(RequestClass::TimeAndConnectivity));
  assert(!policy.snapshot().canFetch(RequestClass::Weather));
  assert(actions.probe.route == Route::Lte);
  assert(policy.reportProbe(at, actions.probe, ProbeResult::Success, true));
  policy.update(at, input);
  assert(policy.snapshot().state == LinkState::Ready);
}

void deliberateRecovery() {
  LinkPolicy policy;
  auto input = automaticInputs();
  const auto start = policy.update(0, input);
  assert(start.startLte && !start.connectWifi);
  assert(!policy.update(1, input).startLte);
  verifyLte(policy, input, 1000, start.lteSession);
  const auto lteGeneration = policy.snapshot().generation;

  input.wifiConfigured = input.wifiHasIp = true;
  input.wifiSession = 1;
  auto flap = policy.update(5000, input);
  assert(flap.probe.kind == ProbeKind::Recover);
  assert(!policy.reportProbe(5000, flap.probe, ProbeResult::Success, false));
  input.wifiHasIp = false;
  assert(!policy.update(10000, input).stopLte);
  assert(policy.snapshot().route == Route::Lte);
  assert(!policy.reportProbe(10000, flap.probe, ProbeResult::Success, true));

  input.wifiHasIp = true;
  input.wifiSession = 2;
  auto first = policy.update(47000, input);
  assert(first.probe.kind == ProbeKind::Recover);
  assert(policy.reportProbe(47000, first.probe, ProbeResult::Success, true));
  assert(!policy.reportProbe(47001, first.probe, ProbeResult::Success, true));
  assert(!policy.update(61999, input).probe);
  assert(policy.snapshot().route == Route::Lte);
  input.manualWifi = true;
  assert(!policy.update(62000, input).probe);
  assert(policy.snapshot().route == Route::Lte);
  input.manualWifi = false;
  auto second = policy.update(62000, input);
  assert(second.probe.kind == ProbeKind::Recover);
  assert(policy.reportProbe(62000, second.probe, ProbeResult::Success, true));
  auto returned = policy.update(62000, input);
  assert(returned.stopLte && returned.lteSession == start.lteSession);
  assert(policy.snapshot().route == Route::Wifi);
  assert(policy.snapshot().generation != lteGeneration);
  assert(!policy.reportRequestSuccess(62000, Route::Lte, lteGeneration));
  input.lteStage = LteStage::Failed;
  input.lteFailure = Reason::LteLost;
  assert(!policy.update(63000, input).stopLte);
  assert(policy.snapshot().route == Route::Wifi);
}

void independentlyDiagnose() {
  LinkPolicy policy;
  auto input = automaticInputs();
  input.wifiConfigured = input.wifiHasIp = true;
  input.wifiSession = 1;
  auto actions = policy.update(0, input);
  assert(actions.probe.kind == ProbeKind::Verify);
  assert(policy.reportProbe(0, actions.probe, ProbeResult::Success, true));
  policy.update(0, input);
  const auto generation = policy.snapshot().generation;
  for (const auto reason : {Reason::ApiError, Reason::Authentication, Reason::TlsError}) {
    assert(!policy.reportRequestFailure(1, Route::Wifi, generation, reason));
    assert(!policy.update(1, input).probe);
  }

  assert(policy.reportRequestFailure(10, Route::Wifi, generation, Reason::DnsFailure));
  actions = policy.update(10, input);
  assert(actions.probe.kind == ProbeKind::Diagnose);
  assert(!policy.reportProbe(10, actions.probe, ProbeResult::Success, false));
  assert(!policy.update(10009, input).probe);
  assert(policy.reportRequestFailure(10010, Route::Wifi, generation, Reason::DnsFailure));
  actions = policy.update(10010, input);
  assert(policy.reportProbe(10010, actions.probe, ProbeResult::DnsFailure, true, false));
  assert(!policy.update(10011, input).startLte);

  assert(policy.reportRequestFailure(11000, Route::Wifi, generation, Reason::TcpFailure));
  for (uint32_t now : {20010U, 30010U, 40010U}) {
    actions = policy.update(now, input);
    assert(actions.probe.kind == ProbeKind::Diagnose);
    assert(!actions.startLte);
    assert(policy.reportProbe(now, actions.probe, ProbeResult::TcpFailure, true, true));
  }
  assert(policy.update(40010, input).startLte);
  assert(policy.snapshot().route == Route::None);
  input.mode = LinkMode::WifiOnly;
  actions = policy.update(40011, input);
  assert(actions.stopLte && !actions.probe);
  assert(policy.snapshot().route == Route::Wifi && policy.snapshot().canFetch(RequestClass::Weather));
}

void provisionalWifiAndFailedLteVerification() {
  LinkPolicy wifi;
  auto input = automaticInputs();
  input.wifiConfigured = input.wifiHasIp = true;
  input.wifiSession = 1;
  const auto startup = wifi.update(0, input);
  assert(startup.probe.kind == ProbeKind::Verify);
  assert(wifi.reportProbe(0, startup.probe, ProbeResult::DnsFailure, true, false));
  auto actions = wifi.update(1, input);
  assert(!actions.startLte && !actions.probe);
  assert(wifi.snapshot().state == LinkState::Degraded && !wifi.snapshot().wifiVerified);
  assert(wifi.snapshot().canFetch(RequestClass::Weather));
  actions = wifi.update(120000, input);
  assert(!actions.startLte && !actions.probe);

  LinkPolicy deferred;
  assert(deferred.update(0, input).probe);
  assert(!deferred.update(20000, input).probe);
  assert(deferred.update(20001, input).startLte == false);
  assert(deferred.snapshot().state == LinkState::Degraded);
  assert(deferred.snapshot().canFetch(RequestClass::Weather));

  for (const auto failure : {ProbeResult::DnsFailure, ProbeResult::TcpFailure,
                             ProbeResult::CaptivePortal, ProbeResult::TlsError, ProbeResult::ServiceError}) {
    LinkPolicy lte;
    auto lteInput = automaticInputs();
    lteInput.mode = LinkMode::LteOnly;
    const auto start = lte.update(0, lteInput);
    lteInput.lteSession = start.lteSession;
    lteInput.lteStage = LteStage::IpReady;
    actions = lte.update(1, lteInput);
    assert(lte.reportProbe(1, actions.probe, failure, true));
    lte.update(2, lteInput);
    assert(lte.snapshot().state == LinkState::Probing && !lte.snapshot().lteVerified);
    assert(!lte.snapshot().canFetch(RequestClass::Weather));
    assert(!lte.update(30001, lteInput).stopLte);
    assert(lte.snapshot().lteHasIp);
    assert(lte.update(90001, lteInput).stopLte);
  }

  // One failed request starts a diagnostic without revoking a recent proof.
  // The first failed bound recheck preserves the proof; a second one drops it.
  LinkPolicy tcp;
  auto tcpInput = automaticInputs();
  tcpInput.mode = LinkMode::LteOnly;
  const auto tcpStart = tcp.update(0, tcpInput);
  tcpInput.lteSession = tcpStart.lteSession;
  tcpInput.lteStage = LteStage::IpReady;
  auto tcpProbe = tcp.update(1, tcpInput);
  assert(tcp.reportProbe(1, tcpProbe.probe, ProbeResult::Success, true));
  tcp.update(1, tcpInput);
  assert(tcp.reportRequestFailure(2, Route::Lte, tcp.snapshot().generation, Reason::TcpFailure));
  assert(tcp.snapshot().lteVerified && tcp.snapshot().canFetch(RequestClass::Weather));
  tcpProbe = tcp.update(2, tcpInput);
  assert(tcpProbe.probe.route == Route::Lte && tcpProbe.probe.kind == ProbeKind::Diagnose);
  assert(tcp.reportProbe(2, tcpProbe.probe, ProbeResult::TcpFailure, true));
  assert(tcp.snapshot().lteVerified && tcp.snapshot().canFetch(RequestClass::Weather));
  tcpProbe = tcp.update(10002, tcpInput);
  assert(tcpProbe.probe.route == Route::Lte && tcpProbe.probe.kind == ProbeKind::Diagnose);
  assert(tcp.reportProbe(10002, tcpProbe.probe, ProbeResult::TcpFailure, true));
  assert(!tcp.snapshot().lteVerified && !tcp.snapshot().canFetch(RequestClass::Weather));
  assert(tcp.snapshot().lteHasIp);

  LinkPolicy unboundTcp;
  const auto unboundStart = unboundTcp.update(0, tcpInput);
  auto unboundInput = tcpInput;
  unboundInput.lteSession = unboundStart.lteSession;
  auto unboundProbe = unboundTcp.update(1, unboundInput);
  assert(unboundTcp.reportProbe(1, unboundProbe.probe, ProbeResult::Success, true));
  unboundTcp.update(1, unboundInput);
  assert(unboundTcp.reportRequestFailure(2, Route::Lte, unboundTcp.snapshot().generation, Reason::TcpFailure));
  unboundProbe = unboundTcp.update(2, unboundInput);
  assert(!unboundTcp.reportProbe(2, unboundProbe.probe, ProbeResult::TcpFailure, false));
  assert(unboundTcp.reportRequestFailure(20000, Route::Lte, unboundTcp.snapshot().generation, Reason::TcpFailure));
  unboundTcp.update(20002, unboundInput);
  assert(unboundTcp.snapshot().lteVerified);
  unboundTcp.update(30002, unboundInput);
  assert(!unboundTcp.snapshot().lteVerified && !unboundTcp.snapshot().canFetch(RequestClass::Weather));
  assert(unboundTcp.snapshot().lteHasIp);

  LinkPolicy idle;
  LinkInputs gnssOnly;
  gnssOnly.lteConfigured = true;
  const auto idleActions = idle.update(0, gnssOnly);
  assert(!idleActions.startLte && !idleActions.stopLte && !idleActions.connectWifi && !idleActions.probe);
  assert(idle.snapshot().route == Route::None);
}

void emergencyAndPreparationCancellation() {
  LinkPolicy emergency;
  auto input = automaticInputs();
  const auto start = emergency.update(0, input);
  verifyLte(emergency, input, 1000, start.lteSession);
  input.wifiConfigured = input.wifiHasIp = true;
  input.wifiSession = 1;
  const auto tryWifi = emergency.update(1500, input);
  assert(emergency.reportProbe(1500, tryWifi.probe, ProbeResult::Success, true));
  assert(emergency.update(1500, input).stopLte == false);
  input.lteStage = LteStage::Failed;
  input.lteFailure = Reason::LteLost;
  assert(emergency.update(2000, input).stopLte);
  assert(emergency.snapshot().route == Route::Wifi);

  LinkPolicy pending;
  input = automaticInputs();
  const auto dialing = pending.update(0, input);
  input.lteSession = dialing.lteSession;
  input.lteStage = LteStage::Registration;
  input.wifiConfigured = input.wifiHasIp = true;
  input.wifiSession = 1;
  const auto probeWifi = pending.update(300, input);
  assert(probeWifi.probe.route == Route::Wifi);
  assert(pending.reportProbe(300, probeWifi.probe, ProbeResult::Success, true));
  assert(pending.update(300, input).stopLte);
  assert(pending.snapshot().route == Route::Wifi);
}

void limitsTimeoutsAndLateEvents() {
  LinkPolicy policy;
  auto input = automaticInputs();
  input.wifiConfigured = true;
  const uint32_t boot = std::numeric_limits<uint32_t>::max() - 1000;
  assert(policy.update(boot, input).connectWifi);
  assert(!policy.update(boot + 9999, input).connectWifi);
  const auto second = policy.update(boot + 10000, input);
  assert(second.connectWifi && !second.startLte);
  LinkPolicy recovered = policy;
  auto available = input;
  available.wifiHasIp = true;
  available.wifiSession = 1;
  const auto verify = recovered.update(boot + 14200, available);
  assert(!verify.startLte && verify.probe.route == Route::Wifi);
  assert(recovered.reportProbe(boot + 15000, verify.probe, ProbeResult::Success, true));
  const auto ready = recovered.update(boot + 20000, available);
  assert(!ready.startLte && !ready.connectWifi && recovered.snapshot().route == Route::Wifi);
  assert(!policy.update(boot + 19999, input).startLte);
  auto start = policy.update(boot + 20000, input);
  assert(start.startLte);
  assert(!policy.update(boot + 39999, input).stopLte);
  assert(policy.update(boot + 40000, input).stopLte);
  assert(policy.snapshot().lteReason == Reason::UsbTimeout);

  const auto retry = policy.snapshot().nextLteAttempt;
  assert(retry - (boot + 40000) >= 5000 && retry - (boot + 40000) < 6000);
  assert(!policy.update(retry - 1, input).startLte);
  const auto redial = policy.update(retry, input);
  assert(redial.startLte && redial.lteSession != start.lteSession);

  input.lteStage = LteStage::Failed;
  input.lteFailure = Reason::SimPin;
  input.lteSession = start.lteSession;
  assert(!policy.update(retry + 1, input).stopLte);
  input.lteSession = redial.lteSession;
  assert(policy.update(retry + 2, input).stopLte);
  assert(policy.snapshot().lteReason == Reason::SimPin);
  assert(!policy.update(retry + 300000, input).startLte);
  ++input.configurationGeneration;
  input.usage = UsageTier::Stopped;
  assert(!policy.update(retry + 300001, input).startLte);
  assert(policy.snapshot().reason == Reason::UsageLimit);
  input.usage = UsageTier::Normal;
  policy.setOtaActive(true);
  assert(!policy.update(retry + 300002, input).startLte);
  policy.setOtaActive(false);
  assert(policy.update(retry + 300003, input).startLte);
  policy.setForcedPause(true);
  assert(policy.update(retry + 300004, input).stopLte);
  assert(policy.snapshot().reason == Reason::Paused);
}

void wifiOnlyAndLossGrace() {
  LinkPolicy policy;
  auto input = automaticInputs();
  input.mode = LinkMode::WifiOnly;
  input.wifiConfigured = input.wifiHasIp = true;
  input.wifiSession = 1;
  auto actions = policy.update(0, input);
  assert(!actions.startLte && !actions.probe);
  assert(policy.snapshot().canFetch(RequestClass::Weather));
  input.manualLte = true;
  assert(policy.update(1, input).startLte);
  input.ltePaused = true;
  assert(policy.update(2, input).stopLte);
  assert(policy.snapshot().route == Route::Wifi);
  input.manualLte = input.ltePaused = false;
  input.mode = LinkMode::Automatic;
  assert(policy.reportRequestSuccess(100, Route::Wifi, policy.snapshot().generation));
  input.wifiHasIp = false;
  assert(!policy.update(21000, input).startLte);
  assert(!policy.update(25999, input).startLte);
  assert(policy.update(26000, input).startLte);
}

void accounting() {
  UsagePolicy usage;
  usage.restore({UsagePolicy::warningBytes - 1, 202612}, 100);
  assert(usage.tier(true) == UsageTier::Normal);
  usage.addOctets(1, 0);
  assert(usage.tier(true) == UsageTier::Warning);
  assert(!usage.checkpointDue(101));
  assert(usage.checkpointDue(100 + UsagePolicy::checkpointMs));
  assert(usage.checkpointDue(101, true));
  usage.markPersisted(101);
  usage.addOctets(UsagePolicy::essentialBytes - UsagePolicy::warningBytes, 0);
  assert(usage.tier(true) == UsageTier::EssentialOnly);
  assert(usage.checkpointDue(102));
  usage.addOctets(UsagePolicy::stopBytes - UsagePolicy::essentialBytes, 0);
  assert(usage.tier(true) == UsageTier::Stopped);
  assert(usage.tier(false, UsagePolicy::stopBytes) == UsageTier::Stopped);
  const auto stopped = usage.checkpoint();

  usage.restore(stopped);
  assert(!usage.observeTime(1798729199, true));  // Before January in JST.
  assert(!usage.observeTime(1798729200, false));
  assert(usage.tier(true) == UsageTier::Stopped);
  assert(usage.observeTime(1798729200, true));
  assert(usage.checkpoint().jstMonth == 202701 && usage.checkpoint().bytes == 0);
  assert(usage.checkpointDue(0));
  usage.addOctets(55, 22);
  assert(!usage.observeTime(1798729199, true));
  assert(!usage.observeTime(1798729200, true));
  assert(usage.checkpoint().bytes == 77);

  usage.restore({19, 0}, UINT32_MAX - 10);
  assert(usage.observeTime(1798729200, true));
  assert(usage.checkpoint().bytes == 19);
  usage.markPersisted(UINT32_MAX - 10);
  usage.addOctets(1, 0);
  assert(usage.checkpointDue(UsagePolicy::checkpointMs));
  usage.addOctets(UINT64_MAX, UINT64_MAX);
  assert(usage.checkpoint().bytes == UINT64_MAX);
}

void requestGate() {
  assert(classifyRequest("/v1/board") == RequestClass::Market);
  assert(classifyRequest("/v1/favorites/TSE:1234") == RequestClass::Market);
  assert(classifyRequest("/v1/pixovue/traffic/nearby") == RequestClass::Traffic);
  assert(classifyRequest("/v2/pixovue/scenes/journey?extras=1") == RequestClass::LightJson);
  assert(classifyRequest("/v2/pixovue/seismic-snapshot") == RequestClass::Disaster);
  assert(classifyRequest("/v1/pixovue/journey/map/location.png") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/favorites/something.PNG") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/favorites/%2e%2e/board") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/internet-health/world?country=JP") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/seismic-history?kind=earthquake") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/seismic-history/20261228-000000-event?cursor=next") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/seismic-history/%2e%2e") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/infra/events/aws:0123abcd?cursor=next") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/infra/regions?service=aws") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/infra/world") == RequestClass::LightJson);
  const std::string hash64(64, 'a');
  assert(classifyRequest("/v1/pixovue/journey/map/01234567-89ab-cdef-0123-456789abcdef") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/journey/map/" + hash64) == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/earth/assets/" + hash64 + ".png") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/infra/logos/" + hash64 + ".png") == RequestClass::LightJson);
  assert(classifyRequest("/v1/pixovue/infra/logos/not-a-hash.png") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/earth/assets/" + hash64 + ".jpg") == RequestClass::WifiOnly);
  assert(lteAllowsOrigin("https://api.example.com"));
  assert(lteAllowsOrigin("https://api.example.com:443/"));
  assert(!lteAllowsOrigin("https://127.0.0.1/"));
  assert(!lteAllowsOrigin("https://[::1]"));
  assert(!lteAllowsOrigin("https://airport.Local"));
  assert(!lteAllowsOrigin("https://api"));
  assert(!lteAllowsOrigin("http://api.example.com"));
  assert(!lteAllowsOrigin("https://user@api.example.com"));
  assert(!lteAllowsOrigin("https://api.example.com/image"));
  assert(!lteAllowsIpv4(0xc0a80101));
  assert(!lteAllowsIpv4(0x64400001));
  assert(lteAllowsIpv4(0x01010101));

  LinkSnapshot link;
  link.route = Route::Lte;
  link.state = LinkState::Ready;
  assert(link.canFetch(RequestClass::News));
  assert(!link.canFetch(RequestClass::WifiOnly));
  link.usage = UsageTier::EssentialOnly;
  assert(!link.canFetch(RequestClass::News));
  assert(link.canFetch(RequestClass::Disaster));
  link.usage = UsageTier::Stopped;
  assert(!link.canFetch(RequestClass::Disaster));
  link.route = Route::Wifi;
  assert(link.canFetch(RequestClass::News));
}

void galleryGate() {
  assert(classifyRequest("/v1/pixovue/scenes/gallery") == RequestClass::Gallery);
  assert(classifyRequest("/v1/pixovue/scenes/gallery?theme=western&translate=1") == RequestClass::Gallery);
  assert(classifyRequest("/v2/pixovue/scenes/gallery?artwork=id&detail=1") == RequestClass::Gallery);
  const std::string imageId = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
  const std::string assets = "/v1/pixovue/gallery/assets/";
  const std::string image = assets + imageId + ".jpg";
  assert(classifyRequest(image) == RequestClass::Gallery);
  assert(classifyRequest(image + "?") == RequestClass::WifiOnly);
  assert(classifyRequest(image + "?other=1") == RequestClass::WifiOnly);
  assert(classifyRequest(image + "#fragment") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + imageId.substr(1) + ".jpg") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + imageId + "0.jpg") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + "A" + imageId.substr(1) + ".jpg") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + "%30" + imageId.substr(1) + ".jpg") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + "folder/" + imageId + ".jpg") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + imageId + ".png") == RequestClass::WifiOnly);
  assert(classifyRequest(assets + imageId + ".JPG") == RequestClass::WifiOnly);
  assert(classifyRequest("/v2/pixovue/gallery/assets/" + imageId + ".jpg") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/scenes/gallery/other") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/journey/map/" + imageId + ".png") == RequestClass::WifiOnly);
  assert(classifyRequest("/v1/pixovue/infra/logos/" + imageId + ".png") == RequestClass::LightJson);

  LinkSnapshot link;
  assert(!galleryRequestAllowed(link, true, false));
  link.route = Route::Wifi;
  link.state = LinkState::Probing;
  assert(!galleryRequestAllowed(link, true, false));
  link.state = LinkState::Ready;
  assert(galleryRequestAllowed(link, true, false));
  assert(galleryRequestAllowed(link, false, false));
  assert(galleryRequestAllowed(link, false, true));
  link.usage = UsageTier::Stopped;
  assert(galleryRequestAllowed(link, false, true));

  link.route = Route::Lte;
  link.usage = UsageTier::Normal;
  link.state = LinkState::Probing;
  assert(!galleryRequestAllowed(link, true, false));
  link.state = LinkState::Ready;
  for (auto tier : {UsageTier::Normal, UsageTier::Warning}) {
    link.usage = tier;
    assert(link.canFetch(RequestClass::Gallery));
    assert(galleryRequestAllowed(link, true, false));
    assert(galleryRequestAllowed(link, true, true));
    assert(galleryRequestAllowed(link, false, false));
    assert(galleryRequestAllowed(link, false, true));
  }
  for (auto tier : {UsageTier::EssentialOnly, UsageTier::Stopped}) {
    link.usage = tier;
    assert(!link.canFetch(RequestClass::Gallery));
    assert(!galleryRequestAllowed(link, true, false));
  }
}

void galleryLteRetry() {
  struct RetryCase { uint32_t retryAfter, waitSeconds; };
  const RetryCase cases[] = {{0, 60}, {30, 60}, {60, 60}, {120, 120},
                             {86400, 86400}, {86401, 86400}, {UINT32_MAX, 86400}};
  for (const auto& test : cases) {
    constexpr uint32_t failedAt = UINT32_MAX - 500;
    GalleryLteRetry retry;
    assert(retry.ready(failedAt));
    retry.failed(failedAt, test.retryAfter);
    const uint32_t allowedAt = failedAt + test.waitSeconds * 1000u;
    assert(!retry.ready(failedAt));
    assert(!retry.ready(0));
    assert(!retry.ready(allowedAt - 1));
    assert(retry.ready(allowedAt));
    assert(retry.ready(allowedAt + 1));
  }
  GalleryLteRetry exactlyWrap;
  exactlyWrap.failed(UINT32_MAX - 59999u, 0);
  assert(!exactlyWrap.ready(UINT32_MAX));
  assert(exactlyWrap.ready(0));
}

void galleryFailureKeepsDisasterRoute() {
  assert(!reportsLinkFailure(RequestClass::Gallery));
  assert(reportsLinkFailure(RequestClass::Weather));
  assert(reportsLinkFailure(RequestClass::Disaster));

  LinkPolicy policy;
  auto input = automaticInputs();
  input.mode = LinkMode::LteOnly;
  const auto start = policy.update(0, input);
  assert(start.startLte);
  verifyLte(policy, input, 1000, start.lteSession);
  const auto activeGeneration = policy.snapshot().generation;
  assert(policy.snapshot().canFetch(RequestClass::Disaster));

  auto requestFailed = [&](uint32_t now, RequestClass request) {
    if (reportsLinkFailure(request))
      assert(policy.reportRequestFailure(now, Route::Lte, activeGeneration, Reason::TcpFailure));
    return policy.update(now, input);
  };

  const auto gallery = classifyRequest("/v2/pixovue/scenes/gallery?detail=1");
  const auto galleryFailure = requestFailed(2000, gallery);
  assert(!galleryFailure.probe && !galleryFailure.stopLte);
  assert(policy.snapshot().route == Route::Lte && policy.snapshot().generation == activeGeneration);
  assert(policy.snapshot().lteVerified && policy.snapshot().canFetch(RequestClass::Disaster));

  const auto ordinaryFailure = requestFailed(2001, RequestClass::Weather);
  assert(ordinaryFailure.probe.route == Route::Lte && ordinaryFailure.probe.kind == ProbeKind::Diagnose);
  assert(policy.snapshot().lteVerified && policy.snapshot().canFetch(RequestClass::Disaster));
}

} // namespace

int main() {
  deliberateRecovery();
  independentlyDiagnose();
  provisionalWifiAndFailedLteVerification();
  emergencyAndPreparationCancellation();
  limitsTimeoutsAndLateEvents();
  wifiOnlyAndLossGrace();
  accounting();
  requestGate();
  galleryGate();
  galleryLteRetry();
  galleryFailureKeepsDisasterRoute();
}
