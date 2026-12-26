#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>

#include "../firmware/pixovue/CellularPolicy.hpp"

using namespace pixovue::cellular;

namespace {

constexpr unsigned hours24 = 24 * 60 * 60;
constexpr unsigned cycles = 20;
constexpr unsigned firstOutage = 10 * 60;
constexpr unsigned cycleSpacing = 4000;
constexpr unsigned monthBoundary = 6 * 60 * 60;
constexpr int64_t januaryJst = 1798729200;
constexpr uint32_t startMillis = std::numeric_limits<uint32_t>::max() - 30 * 60 * 1000;
constexpr uint64_t baselineBytes = UsagePolicy::warningBytes - 2048;
constexpr uint64_t rxPerSecond = 1024, txPerSecond = 512;

struct PendingProbe {
  ProbeTicket ticket;
  bool bound;
};

struct Cycle {
  unsigned dialAt = 0;
  unsigned lteAt = 0;
  unsigned offlineAt = 0;
  unsigned wifiProofs = 0;
  uint32_t session = 0;
  uint32_t lteGeneration = 0;
  ProbeTicket lastProbe{};
};

void simulate24Hours() {
  LinkPolicy link;
  LinkInputs inputs;
  inputs.mode = LinkMode::Automatic;
  inputs.wifiConfigured = inputs.lteConfigured = true;
  UsagePolicy usage;
  usage.restore({baselineBytes, 202612}, startMillis);
  auto saved = usage.checkpoint();

  std::array<Cycle, cycles> runs{};
  std::optional<PendingProbe> pending;
  Route previousRoute = Route::None;
  bool previousWifiIp = false, pppRequested = false;
  unsigned starts = 0, stops = 0, offlineEvents = 0, routeChanges = 0;
  unsigned observedFlaps = 0, checkpointWrites = 0, monthRolls = 0;
  unsigned lteReadySeconds = 0, wifiReadySeconds = 0, offlineSeconds = 0;
  bool observedWarning = false;
  uint64_t meteredBytes = baselineBytes;

  for (unsigned elapsed = 0; elapsed < hours24; ++elapsed) {
    const uint32_t now = startMillis + elapsed * 1000;
    const unsigned index = elapsed >= firstOutage ? (elapsed - firstOutage) / cycleSpacing : cycles;
    auto* run = index < cycles ? &runs[index] : nullptr;
    const unsigned outageAt = run ? firstOutage + index * cycleSpacing : elapsed;
    const unsigned outageAge = elapsed - outageAt;
    const bool shortWifiFlap = run && outageAge >= 28 && outageAge < 31;
    const bool wifiIp = !run || shortWifiFlap || outageAge >= 40;

    const bool trusted = elapsed < monthBoundary || elapsed >= monthBoundary + 20;
    const bool backwardTick = elapsed == monthBoundary + 120;
    const int64_t utc = backwardTick ? januaryJst - 1 : januaryJst - monthBoundary + elapsed;
    if (usage.observeTime(utc, trusted)) {
      assert(elapsed == monthBoundary + 20 && monthRolls == 0);
      ++monthRolls;
      meteredBytes = 0;
    }
    assert(usage.checkpoint().jstMonth == (monthRolls ? 202701u : 202612u));
    assert(usage.checkpoint().bytes == meteredBytes);
    inputs.usage = usage.tier(true);
    if (inputs.usage == UsageTier::Warning) {
      assert(monthRolls == 0);
      observedWarning = true;
    }

    if (wifiIp != previousWifiIp) ++inputs.wifiSession;
    previousWifiIp = inputs.wifiHasIp = wifiIp;
    if (pppRequested) {
      assert(run && run->session == inputs.lteSession);
      const auto afterDial = elapsed - run->dialAt;
      if (afterDial >= 8) inputs.lteStage = LteStage::IpReady;
      else if (afterDial >= 4) inputs.lteStage = LteStage::Ppp;
      else if (afterDial >= 1) inputs.lteStage = LteStage::Registration;
    }

    if (pending) {
      const auto ticket = pending->ticket;
      const bool accepted = link.reportProbe(now, ticket, ProbeResult::Success, pending->bound);
      assert(accepted == pending->bound);
      if (accepted && ticket.kind == ProbeKind::Recover) {
        assert(run && pppRequested && outageAge >= 40);
        ++run->wifiProofs;
      }
      if (!accepted) {
        assert(run && pppRequested && ticket.route == Route::Wifi && shortWifiFlap);
        ++observedFlaps;
      }
      assert(!link.reportProbe(now, ticket, ProbeResult::Success, true));
      pending.reset();
    }

    const auto actions = link.update(now, inputs);
    const auto result = link.snapshot();
    assert(!(actions.startLte && actions.stopLte));
    if (actions.startLte) {
      assert(run && !pppRequested && !run->session && !wifiIp);
      assert(elapsed - run->offlineAt == LinkPolicy::wifiLossGraceMs / 1000);
      assert(actions.lteSession > inputs.lteSession);
      run->session = inputs.lteSession = actions.lteSession;
      run->dialAt = elapsed;
      inputs.lteStage = LteStage::Usb;
      pppRequested = true;
      ++starts;
    }
    if (actions.stopLte) {
      assert(run && pppRequested && actions.lteSession == run->session);
      assert(run->lteAt && elapsed - run->lteAt >= LinkPolicy::minimumLteStayMs / 1000);
      assert(run->wifiProofs >= 2 && result.route == Route::Wifi);
      assert(!link.reportRequestFailure(now, Route::Lte, run->lteGeneration, Reason::TcpFailure));
      assert(!link.reportProbe(now, run->lastProbe, ProbeResult::Success, true));
      inputs.lteStage = LteStage::Idle;
      pppRequested = false;
      ++stops;
    }
    if (actions.probe) {
      assert(!pending);
      if (actions.probe.route == Route::Lte) {
        assert(run && pppRequested && actions.probe.session == run->session);
        run->lastProbe = actions.probe;
      } else {
        assert(actions.probe.route == Route::Wifi && wifiIp);
      }
      pending = PendingProbe{actions.probe, !shortWifiFlap};
    }

    if (previousRoute != result.route) {
      ++routeChanges;
      if (result.route == Route::None) {
        assert(previousRoute == Route::Wifi && run && outageAge == 0);
        run->offlineAt = elapsed;
        ++offlineEvents;
      }
      if (result.route == Route::Lte) {
        assert(previousRoute == Route::None && run && pppRequested);
        run->lteAt = elapsed;
        run->lteGeneration = result.generation;
      }
      previousRoute = result.route;
    }
    if (result.route == Route::None) {
      ++offlineSeconds;
      assert(!result.canFetch(RequestClass::TimeAndConnectivity));
      assert(!result.canFetch(RequestClass::Disaster));
      assert(!result.canFetch(RequestClass::Weather));
    } else if (result.route == Route::Lte) {
      assert(pppRequested && run && !result.canFetch(RequestClass::WifiOnly));
      if (result.state == LinkState::Ready) {
        ++lteReadySeconds;
        assert(result.canFetch(RequestClass::Disaster) && result.canFetch(RequestClass::Weather));
        usage.addOctets(rxPerSecond, txPerSecond);
        meteredBytes += rxPerSecond + txPerSecond;
      }
    } else if (result.state == LinkState::Ready) {
      ++wifiReadySeconds;
      assert(!pppRequested && result.canFetch(RequestClass::Weather));
    }

    if (usage.checkpointDue(now, actions.stopLte)) {
      const auto current = usage.checkpoint();
      assert(current.bytes != saved.bytes || current.jstMonth != saved.jstMonth);
      saved = current;
      usage.markPersisted(now);
      ++checkpointWrites;
    }
  }

  assert(starts == cycles && stops == cycles && offlineEvents == cycles);
  assert(observedFlaps == cycles && routeChanges == 1 + 3 * cycles);
  assert(observedWarning && monthRolls == 1 && !pppRequested && link.snapshot().route == Route::Wifi);
  assert(wifiReadySeconds > hours24 - cycles * 90 && lteReadySeconds >= cycles * 58);
  assert(offlineSeconds == cycles * (LinkPolicy::wifiLossGraceMs / 1000 + 8));
  assert(checkpointWrites >= cycles && checkpointWrites <= 2 * cycles + 1);
  const unsigned firstNewMonthCycle = (monthBoundary - firstOutage + cycleSpacing - 1) / cycleSpacing;
  const auto readySecondsPerCycle = LinkPolicy::minimumLteStayMs / 1000 - 1;
  const uint64_t expectedNewMonthBytes =
      (cycles - firstNewMonthCycle) * readySecondsPerCycle * (rxPerSecond + txPerSecond);
  assert(saved.jstMonth == 202701 && saved.bytes == meteredBytes && meteredBytes == expectedNewMonthBytes);
  UsagePolicy restored;
  restored.restore(saved, startMillis + hours24 * 1000);
  assert(restored.checkpoint().bytes == meteredBytes && restored.tier(true) == UsageTier::Normal);
  assert(!restored.checkpointDue(startMillis + hours24 * 1000));

  std::printf("CellularPolicy simulation: 24h, %u round trips, %u dial/stop pairs, %u offline events, "
              "%u rejected Wi-Fi flaps, %u checkpoints, %llu B in the new JST month.\n",
              cycles, starts, offlineEvents, observedFlaps, checkpointWrites,
              static_cast<unsigned long long>(meteredBytes));
}

}  // namespace

int main() {
  simulate24Hours();
}
