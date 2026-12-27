#include "CellularRuntimeUnderTest.hpp"

namespace pixovue::cellular {
struct RuntimeTest {
  static void load(Runtime& runtime, uint32_t now) { runtime.loadUsage(now); }
  static void tick(Runtime& runtime, uint32_t now) { runtime.tick(now); }
  static ProbeJob job(Runtime& runtime) {
    ProbeJob job{};
    assert(xQueueReceive(runtime.jobs_, &job, 0) == pdTRUE);
    return job;
  }
  static void answer(Runtime& runtime, const ProbeJob& job, ProbeResult result, bool bound = true) {
    const ProbeAnswer answer{job.ticket, result, bound, false};
    assert(xQueueSend(runtime.answers_, &answer, 0) == pdTRUE);
  }
};
}  // namespace pixovue::cellular

using namespace pixovue::cellular;
using namespace cellular_test;

namespace {

using Op = Usb::Operation;
using Result = Usb::Result;
using At = Usb::AtCommand;

struct Harness {
  Runtime runtime;
  std::atomic<bool> trusted{true}, night{false}, ota{false}, otaCancel{false};
  std::atomic<uint32_t> transfers{0};

  explicit Harness(bool timeTrusted = true, std::optional<UsageCheckpoint> checkpoint = std::nullopt) {
    reset();
    trusted = timeTrusted;
    if (checkpoint) {
      const auto* data = reinterpret_cast<const unsigned char*>(&*checkpoint);
      fake.storedUsage.assign(data, data + sizeof *checkpoint);
    }
    assert(runtime.begin(trusted, night, ota, otaCancel, transfers));
    RuntimeTest::load(runtime, 0);
  }
  void config(Config options, bool hasWifi = false) {
    runtime.configure(options, hasWifi, "https://api.pixovue.com", "https://ambient.pixovue.com");
  }
  void tick(uint32_t now) {
    fake.clock.now = now;
    RuntimeTest::tick(runtime, now);
  }
  void answer(const ProbeJob& job, ProbeResult result) { RuntimeTest::answer(runtime, job, result); }
};

Config cellularConfig(LinkMode mode = LinkMode::Automatic) {
  Config config{};
  config.mode = mode;
  config.preset = ApnPreset::ExciteFit;
  return config;
}

void establishLte(Harness& io, uint32_t now, bool oneShot=false) {
  assert(fake.pending && fake.pending->op == Op::Start && fake.pending->allowDial);
  fake.modem.generation = 1;
  fake.modem.pppStarted = fake.modem.pppOnline = fake.modem.powered = fake.modem.atReady = true;
  usbComplete(Result::Ok);
  io.tick(now);
  assert(binding().link.route == Route::Lte);
  assert(binding().link.state == LinkState::Probing);
  assert(!binding().allows(RequestClass::Weather));
  const auto job = RuntimeTest::job(io.runtime);
  assert(job.ticket.route == Route::Lte && job.trusted);
  assert(std::string_view(job.iface.ifr_name) == "pp0");
  assert(job.dns == fake.ppp.dns);
  io.answer(job, ProbeResult::Success);
  io.tick(now + 1);
  if (oneShot) {
    assert(binding().link.route == Route::None && !disaster() && !light());
  } else assert(binding().link.state == LinkState::Ready);
}

void wifiClock() {
  Harness io(false);
  io.config({}, true);
  setWifi(0x0100100a);
  io.tick(10);
  assert(binding().link.route == Route::Wifi);
  assert(binding().allows(RequestClass::TimeAndConnectivity));
  assert(fake.defaultNetif == &fake.wifi && fake.dnsClears == 1);
  io.trusted = true;
  io.tick(11);
  assert(binding().allows(RequestClass::Weather));
  assert(requests(Op::Start) == 0 && fake.queues.front()->items.empty());
}

void automaticModeReflectsRuntimePolicy() {
  Harness io;
  auto config = cellularConfig(LinkMode::WifiOnly);
  io.config(config, true);
  setWifi(0x0100100a);
  io.tick(0);
  assert(io.runtime.view().mode == LinkMode::WifiOnly);
  assert(io.runtime.view().lteConfigured == reviewedProfile());

  config.mode = LinkMode::Automatic;
  io.config(config, true);
  io.tick(1);
  const auto effectiveMode = reviewedProfile() && !manualTrial() ? LinkMode::Automatic : LinkMode::WifiOnly;
  assert(io.runtime.view().mode == effectiveMode);
  assert(io.runtime.view().lteConfigured == reviewedProfile());
  assert(binding().link.route == Route::Wifi && requests(Op::Start) == 0);

  io.runtime.configure(config, true, "http://api.pixovue.com", "https://ambient.local");
  io.tick(2);
  assert(!io.runtime.view().lteConfigured);
}

void automaticActivationRequiresReadyWifiAndHomeSim() {
  using pixovue::cellular_usb::Sim;
  const auto saved = cellularConfig(LinkMode::WifiOnly);
  Diagnostics view{};
  view.mode = LinkMode::WifiOnly;
  view.lteConfigured = true;
  view.link.route = Route::Wifi;
  view.link.state = LinkState::Ready;
  view.diagOp = Op::Sim;
  view.diagResult = Result::Ok;
  const Usb::Snapshot live{};
  Usb::Snapshot previous{};
  previous.profileApproved = true;
  previous.sim = Sim::Ready;
  previous.registration = 1;
  const bool approved = reviewedProfile() && !manualTrial();
  assert(canEnableAutomatic(saved, view, live, previous) == approved);
  if (!approved) return;

  const auto rejectsConfig = [&](auto field, auto value) {
    auto changed = saved;
    changed.*field = value;
    assert(!canEnableAutomatic(changed, view, live, previous));
  };
  rejectsConfig(&Config::mode, LinkMode::Automatic);
  rejectsConfig(&Config::preset, ApnPreset::Unset);
  rejectsConfig(&Config::roamingAllowed, true);
  rejectsConfig(&Config::ltePaused, true);
  rejectsConfig(&Config::monthlyLimitBytes, kMaxMonthlyLimitBytes + 1);
  auto custom = saved;
  custom.preset = ApnPreset::Custom;
  std::strcpy(custom.customApn, "vmobile.jp");
  assert(!canEnableAutomatic(custom, view, live, previous));

  const auto rejectsStatus = [&](auto field, auto value) {
    auto changed = view;
    changed.*field = value;
    assert(!canEnableAutomatic(saved, changed, live, previous));
  };
  rejectsStatus(&Diagnostics::mode, LinkMode::Automatic);
  rejectsStatus(&Diagnostics::lteConfigured, false);
  rejectsStatus(&Diagnostics::test, TestStage::Pending);
  rejectsStatus(&Diagnostics::paused, true);
  rejectsStatus(&Diagnostics::storageError, true);
  rejectsStatus(&Diagnostics::diagOp, Op::Probe);
  rejectsStatus(&Diagnostics::diagResult, Result::Cancelled);
  auto link = view.link;
  link.route = Route::Lte;
  rejectsStatus(&Diagnostics::link, link);
  link = view.link;
  link.state = LinkState::Probing;
  rejectsStatus(&Diagnostics::link, link);
  link = view.link;
  link.usage = UsageTier::Stopped;
  rejectsStatus(&Diagnostics::link, link);

  for (const auto field : {&Usb::Snapshot::powered, &Usb::Snapshot::pppStarted, &Usb::Snapshot::pppOnline}) {
    auto changed = live;
    changed.*field = true;
    assert(!canEnableAutomatic(saved, view, changed, previous));
  }
  auto usedModem = live;
  usedModem.dials = 1;
  assert(!canEnableAutomatic(saved, view, usedModem, previous));

  const auto rejectsDiagnostic = [&](auto field, auto value) {
    auto changed = previous;
    changed.*field = value;
    assert(!canEnableAutomatic(saved, view, live, changed));
  };
  rejectsDiagnostic(&Usb::Snapshot::profileApproved, false);
  rejectsDiagnostic(&Usb::Snapshot::sim, Sim::Pin);
  rejectsDiagnostic(&Usb::Snapshot::registration, 5);

  auto fit = saved;
  fit.fitLimit = true;
  view.bytes = kFitStopBytes;
  assert(!canEnableAutomatic(fit, view, live, previous));
  fit.monthlyLimitBytes = 1024;
  view.bytes = 1024;
  assert(!canEnableAutomatic(fit, view, live, previous));
  --view.bytes;
  assert(canEnableAutomatic(fit, view, live, previous));
}

void gnssIndependence() {
  Harness io;
  auto config = cellularConfig(LinkMode::WifiOnly);
  config.gnssMode = GnssMode::OnDemand;
  io.config(config, true);
  setWifi(0x0100100a);
  fake.modem.generation = 1;
  assert(io.runtime.request(Action::Once));
  io.tick(0);
  const auto selected = binding().epoch;
  assert(binding().link.route == Route::Wifi);
  assert(fake.pending && fake.pending->at == At::GpsCapabilities);
  usbComplete(Result::Ok, "+QGPS: (1-4)");
  io.tick(1);
  assert(fake.pending && fake.pending->at == At::GpsState);
  usbComplete(Result::Ok, "+QGPS: 1");
  io.tick(2);
  assert(fake.pending && fake.pending->at == At::GpsLocation);

  fake.modem.generation = 2;
  usbComplete(Result::Ok, "+QGPSLOC: 120000,0,0,1,0,3,0,0,0,261226,01", -1, 1);
  io.tick(3);
  assert(!io.runtime.view().fix.utc && io.runtime.view().state == gnss::State::NoFix);
  assert(binding().link.route == Route::Wifi && binding().epoch == selected);
  assert(requests(Op::Start) == 0 && requests(Op::Stop) == 0);
}

At requestedGnssStart(Config config, bool explicitOnce) {
  Harness io;
  io.config(config, true);
  setWifi(0x0100100a);
  fake.modem.generation = 1;
  if (explicitOnce) assert(io.runtime.request(Action::Once));
  io.tick(0);
  assert(fake.pending && fake.pending->at == At::GpsCapabilities);
  usbComplete(Result::Ok, "+QGPS: (1-4)");
  io.tick(1);
  assert(fake.pending && fake.pending->at == At::GpsState);
  usbComplete(Result::Ok, "+QGPS: 0");
  io.tick(2);
  assert(fake.pending && (fake.pending->at == At::GpsStart || fake.pending->at == At::GpsStartWithSky));
  return fake.pending->at;
}

void gnssSkyStartIsExplicitAndNarrow() {
  auto onDemand = cellularConfig(LinkMode::WifiOnly);
  onDemand.gnssMode = GnssMode::OnDemand;
  const At onceStart = requestedGnssStart(onDemand, true);
  assert(onceStart == (manualTrial() ? At::GpsStartWithSky : At::GpsStart));

  auto periodic = onDemand;
  periodic.gnssMode = GnssMode::Periodic;
  assert(requestedGnssStart(periodic, false) == At::GpsStart);

  auto otherMode = onDemand;
  otherMode.mode = LinkMode::Automatic;
  assert(requestedGnssStart(otherMode, true) == At::GpsStart);

  Harness noOnce;
  noOnce.config(onDemand, true);
  setWifi(0x0100100a);
  noOnce.tick(0);
  assert(!fake.pending);
}

void armHandover(Harness& io) {
  auto config=cellularConfig(LinkMode::WifiOnly);
  config.gnssMode=GnssMode::Off;
  io.config(config,true);
  setWifi(0x0100100a);
  io.tick(0);
  io.tick(20000);  // Let the normal startup Wi-Fi grace elapse before the outage.
  assert(binding().link.route==Route::Wifi && binding().link.state==LinkState::Ready);
  assert(fake.modem.dials==0 && !fake.modem.pppStarted);
  assert(io.runtime.request(Action::Handover));
  io.tick(20001);
  assert(io.runtime.holdWifi());
}

uint32_t handoverDial(Harness& io) {
  setWifi(0);
  io.tick(20002);
  assert(!fake.pending || fake.pending->op!=Op::Start);
  io.tick(25001);
  assert(!fake.pending || fake.pending->op!=Op::Start);
  io.tick(25002);
  assert(fake.pending && fake.pending->op==Op::Start && fake.pending->allowDial);
  return 25002;
}

uint32_t establishHandoverLte(Harness& io,uint32_t dialAt) {
  fake.modem.generation=1;
  fake.modem.dials=1;
  fake.modem.pppStarted=fake.modem.pppOnline=fake.modem.powered=fake.modem.atReady=true;
  usbComplete(Result::Ok);
  io.tick(dialAt+1);
  assert(binding().link.route==Route::Lte && binding().link.state==LinkState::Probing);
  assert(!fake.queues.front()->items.empty());
  const auto job=RuntimeTest::job(io.runtime);
  assert(job.ticket.route==Route::Lte && job.trusted);
  io.answer(job,ProbeResult::Success);
  io.tick(dialAt+2);
  assert(binding().link.route==Route::Lte && binding().link.state==LinkState::Ready);
  assert(io.runtime.view().test==TestStage::Pending && io.runtime.holdWifi());
  return dialAt+2;
}

void handoverRestoresWifiAfterProof() {
  Harness io;
  armHandover(io);
  const auto dialAt=handoverDial(io);
  const auto readyAt=establishHandoverLte(io,dialAt);
  io.tick(readyAt+45000);
  assert(!io.runtime.holdWifi());
  setWifi(0x0100100a);
  io.tick(readyAt+45001);
  assert(binding().link.route==Route::Lte);
  assert(!fake.queues.front()->items.empty());
  auto first=RuntimeTest::job(io.runtime);
  assert(first.ticket.route==Route::Wifi && first.ticket.kind==ProbeKind::Recover);
  io.answer(first,ProbeResult::Success);
  io.tick(readyAt+45002);
  assert(binding().link.route==Route::Lte);

  io.tick(readyAt+60002);
  assert(!fake.queues.front()->items.empty());
  auto second=RuntimeTest::job(io.runtime);
  assert(second.ticket.route==Route::Wifi && second.ticket.kind==ProbeKind::Recover);
  io.answer(second,ProbeResult::Success);
  io.tick(readyAt+60003);
  const auto status=io.runtime.view();
  assert(binding().link.route==Route::Wifi && binding().link.state==LinkState::Ready);
  assert(status.test==TestStage::Passed && status.paused && !io.runtime.holdWifi());
  assert(fake.pending && fake.pending->op==Op::Stop);
}

void handoverRejectsUnsafeGates() {
  {
    Harness io(false);
    io.config(cellularConfig(LinkMode::WifiOnly),true);
    setWifi(0x0100100a);io.tick(0);
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && io.runtime.view().test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
  {
    Harness io;
    auto config=cellularConfig(LinkMode::WifiOnly);config.preset=ApnPreset::Custom;
    io.config(config,true);setWifi(0x0100100a);io.tick(0);
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && io.runtime.view().test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
  {
    Harness io;
    auto config=cellularConfig(LinkMode::WifiOnly);config.roamingAllowed=true;
    io.config(config,true);setWifi(0x0100100a);io.tick(0);
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && io.runtime.view().test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
  {
    Harness io;
    auto config=cellularConfig(LinkMode::Automatic);
    io.config(config,true);setWifi(0x0100100a);io.tick(0);
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && io.runtime.view().test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
  {
    Harness io;
    io.config(cellularConfig(LinkMode::WifiOnly),true);setWifi(0);io.tick(0);
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && requests(Op::Start)==0);
  }
  {
    Harness io;
    io.config(cellularConfig(LinkMode::WifiOnly),true);setWifi(0x0100100a);io.tick(0);
    fake.modem.dials=1;
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && io.runtime.view().test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
  {
    Harness io;
    io.config(cellularConfig(LinkMode::WifiOnly),true);setWifi(0x0100100a);io.tick(0);
    fake.modem.powered=fake.modem.atReady=fake.modem.pppStarted=fake.modem.pppOnline=true;
    assert(io.runtime.request(Action::Handover));io.tick(1);
    assert(!io.runtime.holdWifi() && io.runtime.view().test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
}

void handoverTimesOutAndStopsAtByteCap() {
  {
    Harness io;
    armHandover(io);
    io.tick(200001);
    const auto status=io.runtime.view();
    assert(!io.runtime.holdWifi() && status.paused && status.test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
  {
    Harness io;
    armHandover(io);
    const auto dialAt=handoverDial(io);
    const auto readyAt=establishHandoverLte(io,dialAt);
    fake.modem.receivedBytes=3u*1024u*1024u;
    io.tick(readyAt+1);
    const auto status=io.runtime.view();
    assert(!io.runtime.holdWifi() && status.paused && status.test==TestStage::Failed);
    assert(fake.pending && fake.pending->op==Op::Stop);
  }
}

void lteStopReleasesHandoverHold() {
  Harness io;
  armHandover(io);
  const auto dialAt=handoverDial(io);
  establishHandoverLte(io,dialAt);
  assert(io.runtime.request(Action::Pause));
  io.tick(dialAt+3);
  const auto status=io.runtime.view();
  assert(!io.runtime.holdWifi() && status.paused && status.test==TestStage::Cancelled);
  assert(fake.pending && fake.pending->op==Op::Stop);
}

void handoverWaitsForRouteDrainBeforeUsbDeadline() {
  {
    Harness io;
    armHandover(io);
    io.transfers=1;
    socketActive=true;
    setWifi(0);
    io.tick(20002);
    io.tick(25002);
    io.tick(40002);
    io.tick(45002);
    const auto blocked=io.runtime.view();
    assert(io.runtime.holdWifi() && blocked.test==TestStage::Pending);
    assert(requests(Op::Start)==0 && !fake.pending);

    io.transfers=0;
    socketActive=false;
    io.tick(45003);
    assert(fake.pending && fake.pending->op==Op::Start && fake.pending->allowDial);
    const uint32_t dispatchAt=45003;
    io.tick(dispatchAt+19999);
    assert(fake.pending && fake.pending->op==Op::Start);
    assert(io.runtime.view().test==TestStage::Pending && io.runtime.holdWifi());
    fake.modem.generation=1;
    fake.modem.dials=1;
    fake.modem.pppStarted=fake.modem.pppOnline=fake.modem.powered=fake.modem.atReady=true;
    usbComplete(Result::Ok);
    io.tick(dispatchAt+20000);
    assert(io.runtime.view().test!=TestStage::Failed);
    assert(binding().link.route==Route::Lte && binding().link.state==LinkState::Probing);
  }
  {
    Harness io;
    armHandover(io);
    io.transfers=1;
    socketActive=true;
    setWifi(0);
    io.tick(20002);
    io.tick(45002);
    assert(io.runtime.holdWifi() && requests(Op::Start)==0);
    io.tick(200001);
    const auto status=io.runtime.view();
    assert(!io.runtime.holdWifi() && status.paused && status.test==TestStage::Failed);
    assert(requests(Op::Start)==0);
  }
}

void unapproved() {
  assert(!reviewedProfile());
  Harness io;
  io.config(cellularConfig(LinkMode::LteOnly));
  assert(io.runtime.request(Action::Test));
  io.tick(0);
  io.tick(60000);
  assert(io.runtime.view().test == TestStage::Idle);
  assert(requests(Op::Start) == 0 && binding().link.route == Route::None);
  assert(io.runtime.request(Action::Enumerate));
  io.tick(60001);
  assert(fake.pending && fake.pending->op == Op::Enumerate);
  usbComplete(Result::Ok);
  io.tick(60002);
  assert(requests(Op::Start) == 0);
}

void diagnosticDefersDial() {
  Harness io;
  io.config(cellularConfig(LinkMode::LteOnly));
  assert(io.runtime.request(Action::Enumerate));
  io.tick(0);
  assert(fake.pending && fake.pending->op == Op::Enumerate);
  io.tick(1);
  assert(requests(Op::Start) == 0);
  assert(io.runtime.request(Action::Cancel));
  io.tick(2);
  assert(fake.cancellations == 1 && requests(Op::Start) == 0);
  usbComplete(Result::Cancelled);
  io.tick(3);
  assert(fake.pending && fake.pending->op == Op::Start && fake.pending->allowDial);
}

void diagnosticWithActivePpp() {
  Harness io;
  io.config(cellularConfig());
  io.tick(0);
  establishLte(io, 10);
  const auto selected = binding().epoch;
  assert(io.runtime.request(Action::Probe));
  io.tick(12);
  assert(fake.pending && fake.pending->op == Op::Probe);
  assert(binding().link.route == Route::Lte && binding().epoch == selected);
  usbComplete(Result::Ok);
  io.tick(13);
  assert(binding().link.route == Route::Lte && binding().epoch == selected);
  assert(requests(Op::Start) == 1 && requests(Op::Stop) == 0);
}

void gnssConfigRetainsSession() {
  Harness io;
  auto config = cellularConfig();
  io.config(config);
  io.tick(0);
  establishLte(io, 10);
  const auto initial = binding().epoch;
  config.gnssMode = GnssMode::OnDemand;
  io.config(config);
  io.tick(20);
  config.gnssMode = GnssMode::Off;
  io.config(config);
  io.tick(30);
  assert(binding().epoch == initial && binding().link.route == Route::Lte);
  assert(requests(Op::Stop) == 0 && requests(Op::Start) == 1);
  io.runtime.configure(config, false, "https://api.pixovue.com", "https://ambient.pixovue.com",true);
  io.tick(40);
  assert(requests(Op::Stop) == 1);
}

void fallbackWifi() {
  Harness io;
  io.config({},true);
  setWifi(0x0100100a);
  assert(io.runtime.fallbackWifi() && wifiOnly());
  assert(requests(Op::Start)==0);
  io.config(cellularConfig(LinkMode::LteOnly));
  assert(io.runtime.fallbackWifi() == (manualTrial() || !reviewedProfile()));
  assert(wifiOnly() == (manualTrial() || !reviewedProfile()));
}

void lteColdClock() {
  Harness io(false);
  io.config(cellularConfig(LinkMode::LteOnly));
  io.tick(0);
  assert(requests(Op::Start)==1);
  fake.modem.generation = 1;
  fake.modem.pppStarted = fake.modem.pppOnline = fake.modem.powered = fake.modem.atReady = true;
  usbComplete(Result::Ok);
  io.tick(20);
  assert(binding().link.route==Route::Lte && fake.defaultNetif==&fake.ppp);
  assert(can(RequestClass::TimeAndConnectivity) && !disaster() && !light());
  assert(fake.queues.front()->items.empty());
  io.trusted=true;
  io.tick(10020);
  const auto job=RuntimeTest::job(io.runtime);
  assert(job.trusted && job.ticket.route==Route::Lte);
  io.answer(job,ProbeResult::Success);
  io.tick(10021);
  assert(disaster() && can(RequestClass::Weather) && can(RequestClass::Market) && !wifiOnly());
  assert(can(RequestClass::Gallery) && galleryRequestAllowed(binding().link, true, false));
  assert(!galleryRequestAllowed(binding().link, false, false));
  assert(!galleryRequestAllowed(binding().link, true, true));
  assert(requests(Op::Start)==1 && requests(Op::Stop)==0);
}

void manualTestOnWifi() {
  Harness io;
  io.config(cellularConfig(LinkMode::WifiOnly), true);
  setWifi(0x0100100a);
  io.tick(0);
  const auto original = binding().epoch;
  socketActive = true;
  assert(io.runtime.request(Action::Test));
  io.tick(1);
  assert(requests(Op::Start) == 1 && binding().epoch == original && wifiOnly());
  fake.ppp.backup = fake.ppp.dns;
  fake.ppp.dns = 0;
  fake.modem.generation = 1;
  fake.modem.pppStarted = fake.modem.pppOnline = fake.modem.powered = fake.modem.atReady = true;
  usbComplete(Result::Ok);
  io.tick(2);
  const auto job = RuntimeTest::job(io.runtime);
  assert(job.ticket.route == Route::Lte && job.dns == fake.ppp.backup && job.dns != fake.wifi.dns);
  assert(std::string_view(job.iface.ifr_name) == "pp0");
  assert(fake.defaultNetif == &fake.wifi && wifiOnly() && binding().epoch == original);
  io.answer(job, ProbeResult::Success);
  io.tick(3);
  assert(io.runtime.view().test == TestStage::Passed && socketActive && !switching);
  assert(requests(Op::Stop) == 1 && wifiOnly() && binding().epoch == original);
}

void trialNeverAutomaticallyDialsSavedMode() {
  for (const auto mode : {LinkMode::Automatic, LinkMode::LteOnly}) {
    Harness io;
    io.config(cellularConfig(mode), true);
    io.tick(0);
    io.tick(60000);
    assert(requests(Op::Start) == 0);
    assert(binding().link.route == Route::None);
  }
}

void trialRejectsTestWithoutReadyWifi() {
  Harness io;
  io.config(cellularConfig(LinkMode::WifiOnly), true);
  io.tick(0);
  assert(binding().link.route == Route::None);
  assert(io.runtime.request(Action::Test));
  io.tick(1);
  assert(io.runtime.view().test == TestStage::Failed);
  assert(requests(Op::Start) == 0);
}

void trialRejectsTestAfterPriorDial() {
  Harness io;
  io.config(cellularConfig(LinkMode::WifiOnly), true);
  setWifi(0x0100100a);
  io.tick(0);
  assert(binding().link.route == Route::Wifi);
  fake.modem.dials = 1;
  assert(io.runtime.request(Action::Test));
  io.tick(1);
  assert(io.runtime.view().test == TestStage::Failed);
  assert(requests(Op::Start) == 0);
}

void manualFailureIsRetained() {
  Harness io;
  io.config(cellularConfig(LinkMode::WifiOnly));
  assert(io.runtime.request(Action::Test));
  io.tick(0);
  fake.modem.generation = 1;
  fake.modem.pppStarted = fake.modem.pppOnline = fake.modem.powered = fake.modem.atReady = true;
  usbComplete(Result::Ok);
  io.tick(1);
  io.answer(RuntimeTest::job(io.runtime),ProbeResult::DnsFailure);
  io.tick(2);
  assert(requests(Op::Stop) == 1);
  fake.modem.pppStarted = fake.modem.pppOnline = false;
  usbComplete(Result::Ok);
  io.tick(3);
  const auto status=io.runtime.view();
  assert(status.paused && status.test==TestStage::Failed && status.lastStep==TestStage::Dns);
  assert(status.testReason==Reason::DnsFailure && status.dialResult==Result::Ok);
}

void manualTestAndPause() {
  Harness io;
  io.config(cellularConfig(LinkMode::WifiOnly));
  assert(io.runtime.request(Action::Test));
  assert(io.runtime.request(Action::Pause));
  io.tick(0);
  assert(io.runtime.view().paused);
  assert(requests(Op::Start) == 0);
  assert(io.runtime.request(Action::Resume));
  io.tick(1);
  assert(!io.runtime.view().paused && requests(Op::Start) == 0);
  assert(io.runtime.request(Action::Test));
  io.tick(2);
  assert(io.runtime.view().test == TestStage::Usb);
  establishLte(io, 10, true);
  assert(io.runtime.view().test == TestStage::Passed);
  io.tick(12);
  assert(io.runtime.view().paused);
  assert(binding().link.route == Route::None);
  assert(fake.pending && fake.pending->op == Op::Stop);
  fake.modem.pppStarted = fake.modem.pppOnline = false;
  usbComplete(Result::Ok);
  io.tick(13);
  assert(requests(Op::Start) == 1);
  assert(io.runtime.request(Action::Resume));
  io.tick(14);
  assert(!io.runtime.view().paused && requests(Op::Start) == 1);
}

void pauseWhileDialQueued() {
  Harness io;
  io.config(cellularConfig());
  io.tick(0);
  assert(fake.pending && fake.pending->op == Op::Start);
  assert(io.runtime.request(Action::Pause));
  io.tick(1);
  assert(io.runtime.view().paused);
  assert(fake.cancellations > 0 && requests(Op::Stop) == 0);
  assert(binding().link.route == Route::None);
  usbComplete(Result::Cancelled);
  io.tick(2);
  assert(binding().link.route == Route::None && requests(Op::Start) == 1);
}

void staleUsbStart() {
  Harness io;
  fake.modem.generation = 1;
  io.config(cellularConfig());
  io.tick(0);
  assert(fake.pending && fake.pending->op == Op::Start);
  fake.modem.generation = 2;
  fake.modem.pppStarted = fake.modem.pppOnline = fake.modem.atReady = true;
  usbComplete(Result::Ok, {}, -1, 1);
  io.tick(1);
  assert(binding().link.route != Route::Lte);
  assert(io.runtime.view().result != Result::Ok);
}

void staleProbeAfterPause() {
  Harness io;
  io.config(cellularConfig(LinkMode::WifiOnly));
  assert(io.runtime.request(Action::Test));
  io.tick(0);
  assert(fake.pending && fake.pending->op == Op::Start);
  fake.modem.generation = 1;
  fake.modem.pppStarted = fake.modem.pppOnline = fake.modem.atReady = true;
  usbComplete(Result::Ok);
  io.tick(1);
  const auto pending = RuntimeTest::job(io.runtime);
  assert(binding().link.state == LinkState::Probing);
  assert(io.runtime.request(Action::Pause));
  io.tick(2);
  assert(binding().link.route == Route::None);
  assert(io.runtime.view().test == TestStage::Cancelled);
  io.answer(pending, ProbeResult::Success);
  io.tick(3);
  assert(binding().link.route == Route::None);
  assert(io.runtime.view().test == TestStage::Cancelled);
  assert(fake.pending && fake.pending->op == Op::Stop);
}

void usageStopsAndPersists() {
  Config config = cellularConfig();
  config.fitLimit = true;
  UsageCheckpoint checkpoint{UsagePolicy::stopBytes - 10, 202612};
  {
    Harness io(true, checkpoint);
    io.config(config);
    io.tick(0);
    establishLte(io, 10);
    assert(binding().link.usage == UsageTier::EssentialOnly);
    assert(!binding().allows(RequestClass::Weather) && binding().allows(RequestClass::Disaster));
    assert(!can(RequestClass::Gallery) && !galleryRequestAllowed(binding().link, true, false));
    fake.modem.receivedBytes = 9;
    io.tick(12);
    assert(binding().link.route == Route::Lte);
    fake.modem.sentBytes = 1;
    io.tick(13);
    assert(binding().link.route == Route::None);
    assert(!galleryRequestAllowed(binding().link, true, false));
    assert(fake.pending && fake.pending->op == Op::Stop);
    assert(io.runtime.view().link.reason == Reason::UsageLimit);
    assert(fake.nvsWrites && fake.storedUsage.size() == sizeof checkpoint);
    std::memcpy(&checkpoint, fake.storedUsage.data(), sizeof checkpoint);
  }
  assert(checkpoint.bytes == UsagePolicy::stopBytes);
  Harness reboot(false, checkpoint);
  reboot.config(config);
  reboot.tick(0);
  assert(reboot.runtime.view().bytes == UsagePolicy::stopBytes);
  assert(reboot.runtime.view().link.reason == Reason::UsageLimit);
  assert(requests(Op::Start) == 0);
}

void switchExcludesTransfers() {
  Harness io;
  io.config(cellularConfig(), true);
  io.tick(0);
  assert(requests(Op::Start) == 0);
  io.tick(20000);
  establishLte(io, 20010);
  const auto previous = binding().epoch;
  assert(valid(previous));

  setWifi(0x0100100a);
  io.transfers = 1;
  socketActive = true;
  io.ota = true;
  assert(io.runtime.request(Action::Pause));
  io.tick(20012);
  assert(switching && !valid(previous) && io.otaCancel);
  assert(binding().link.route == Route::None && fake.defaultNetif == &fake.ppp);
  assert(requests(Op::Stop) == 0);

  io.transfers = 0;
  io.tick(20013);
  recordRecovery(Recovery::Subscribed,20013);
  assert(recovery().elapsed[0]==UINT32_MAX);
  assert(switching && fake.defaultNetif == &fake.ppp && requests(Op::Stop) == 0);
  socketActive = false;
  io.tick(20014);
  assert(switching && fake.defaultNetif == &fake.ppp && requests(Op::Stop) == 0);

  io.ota = false;
  io.tick(20015);
  assert(!switching && binding().link.route == Route::Wifi);
  recordRecovery(Recovery::Subscribed,20016);
  recordRecovery(Recovery::FirstData,20020);
  recordRecovery(Recovery::FirstData,20025);
  recordRecovery(Recovery::Reconciled,20032);
  const auto r=recovery();
  assert(r.started==20012 && r.elapsed[0]==4 && r.elapsed[1]==8 && r.elapsed[2]==20);
  assert(fake.defaultNetif == &fake.wifi && fake.routeChanges.size() == 2 && fake.dnsClears == 2);
  assert(fake.pending && fake.pending->op == Op::Stop);
}

enum class Approval { Either, Unapproved, Approved, TestOnly };
struct Case { const char* name; void (*run)(); Approval approval; };
constexpr Case cases[] = {
  {"wifi-clock", wifiClock, Approval::Either},
  {"automatic-mode-reflects-runtime-policy", automaticModeReflectsRuntimePolicy, Approval::Either},
  {"automatic-activation-requires-ready-wifi-and-home-sim", automaticActivationRequiresReadyWifiAndHomeSim, Approval::Either},
  {"wifi-fallback", fallbackWifi, Approval::Either},
  {"gnss-settings-during-ppp", gnssConfigRetainsSession, Approval::Approved},
  {"gnss-independence", gnssIndependence, Approval::Either},
  {"gnss-sky-start-is-explicit-and-narrow", gnssSkyStartIsExplicitAndNarrow, Approval::Either},
  {"trial-handover-restores-wifi-after-proof", handoverRestoresWifiAfterProof, Approval::TestOnly},
  {"trial-handover-rejects-unsafe-gates", handoverRejectsUnsafeGates, Approval::TestOnly},
  {"trial-handover-timeout-and-byte-cap", handoverTimesOutAndStopsAtByteCap, Approval::TestOnly},
  {"trial-handover-stop-releases-hold", lteStopReleasesHandoverHold, Approval::TestOnly},
  {"trial-handover-waits-for-route-drain", handoverWaitsForRouteDrainBeforeUsbDeadline, Approval::TestOnly},
  {"unapproved", unapproved, Approval::Unapproved},
  {"diagnostic-defers-dial", diagnosticDefersDial, Approval::Approved},
  {"diagnostic-with-active-ppp", diagnosticWithActivePpp, Approval::Approved},
  {"manual-test-and-pause", manualTestAndPause, Approval::Approved},
  {"manual-on-wifi", manualTestOnWifi, Approval::Approved},
  {"trial-manual-on-wifi", manualTestOnWifi, Approval::TestOnly},
  {"trial-no-automatic-dial", trialNeverAutomaticallyDialsSavedMode, Approval::TestOnly},
  {"trial-requires-ready-wifi", trialRejectsTestWithoutReadyWifi, Approval::TestOnly},
  {"trial-refuses-prior-dial", trialRejectsTestAfterPriorDial, Approval::TestOnly},
  {"lte-cold-clock", lteColdClock, Approval::Approved},
  {"manual-failure-retained", manualFailureIsRetained, Approval::Approved},
  {"pause-while-dial-queued", pauseWhileDialQueued, Approval::Approved},
  {"stale-usb-start", staleUsbStart, Approval::Approved},
  {"stale-probe-after-pause", staleProbeAfterPause, Approval::Approved},
  {"usage-stops-and-persists", usageStopsAndPersists, Approval::Approved},
  {"switch-excludes-transfers", switchExcludesTransfers, Approval::Approved},
};

bool enabled(const Case& test) {
#if PIXOVUE_EC21J_TEST_ONLY
  return test.approval == Approval::Either || test.approval == Approval::TestOnly;
#else
  return test.approval == Approval::Either ||
      test.approval == (reviewedProfile() ? Approval::Approved : Approval::Unapproved);
#endif
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) return 1;
  const std::string_view requested = argv[1];
  for (const auto& test : cases) {
    if (!enabled(test)) continue;
    if (requested == "--list") std::puts(test.name);
    else if (requested == test.name) { test.run(); return 0; }
  }
  return requested == "--list" ? 0 : 1;
}
