#pragma once

#include <cstring>
#include <string_view>

#include "CellularUi.hpp"
#include "SettingsStore.hpp"
#if PIXOVUE_CELLULAR
#include "CellularRuntime.hpp"
#endif

namespace pixovue::cellular {

#if !PIXOVUE_CELLULAR
struct Runtime {};
#endif

namespace controls {
enum class Command {
  None, Status, Enumerate, Probe, Sim, StopModem, Once, StopFix, Test, Handover, Pause, Resume, Log, Authentication, Apn
};

inline Command parse(std::string_view line) {
  constexpr struct { std::string_view text; Command command; } commands[] = {
      {"MODEM STATUS", Command::Status}, {"MODEM ENUMERATE", Command::Enumerate},
      {"MODEM PROBE", Command::Probe}, {"MODEM SIM", Command::Sim}, {"MODEM STOP", Command::StopModem},
      {"GNSS ONCE", Command::Once}, {"GNSS STOP", Command::StopFix}, {"LTE TEST CONFIRM", Command::Test},
#if PIXOVUE_EC21J_TEST_ONLY
      {"LTE SWITCH CONFIRM", Command::Handover},
#endif
      {"LTE STOP", Command::Pause}, {"LTE RESUME", Command::Resume}, {"LINK LOG", Command::Log},
      {"LTEAUTH", Command::Authentication}, {"LTEAPN", Command::Apn},
  };
  for (const auto& entry : commands)
    if (line == entry.text) return entry.command;
  if (line.substr(0, 8) == "LTEAUTH ") return Command::Authentication;
  if (line.substr(0, 7) == "LTEAPN ") return Command::Apn;
  return Command::None;
}

#if PIXOVUE_CELLULAR

inline std::string_view safeRevision(const Usb::Snapshot& modem) {
  auto revision = std::string_view(modem.revision, strnlen(modem.revision, sizeof modem.revision));
  constexpr std::string_view label = "Revision: ";
  if (revision.substr(0, label.size()) == label) revision.remove_prefix(label.size());
  if (revision.size() <= 32 && revision.substr(0, 5) == "EC21J" &&
      revision.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == std::string_view::npos)
    return revision;
  return "unknown";
}

template<typename Port>
void printStatus(Runtime& runtime, Port& port) {
  const auto modem = runtime.modem();
  const auto view = runtime.view();
  // Retain a sanitized record through automatic idle power-off.
  const auto diagnostic = runtime.lastDiagnostic();
  const auto& observed = modem.enumerated ? modem : diagnostic;
  const auto& descriptor = observed.descriptor;
  const auto revision = safeRevision(observed);
  port.printf("MODEM test=%s step=%s cause=%u dial_result=%s gnss=%u elapsed_s=%lu gnss_poll=%lu gnss_cme516=%lu gnss_reject=%lu",
    stageName(view.test),stageName(view.lastStep),unsigned(view.testReason),resultName(view.dialResult),
    unsigned(view.state),static_cast<unsigned long>(view.elapsed),
    static_cast<unsigned long>(view.gnssPolls),static_cast<unsigned long>(view.gnssCme516),
    static_cast<unsigned long>(view.gnssRejects));
#if PIXOVUE_EC21J_TEST_ONLY
  port.printf(" switch_phase=%u switch_api=%lu switch_ntp=%lu",unsigned(view.switchPhase),
    static_cast<unsigned long>(runtime.switchApi()),static_cast<unsigned long>(runtime.switchNtp()));
  port.printf(" switch_wait_ms=%lu switch_owners=%u",
    static_cast<unsigned long>(view.switchDrainMs),unsigned(view.switchBlockers));
  port.printf(" gsv_state=%u nmea_valid=%lu gsv_valid=%lu gsv_view_peak=%u gsv_snr_peak=%u",
    unsigned(modem.gsvState),static_cast<unsigned long>(modem.nmeaValid),
    static_cast<unsigned long>(modem.gsvValid),unsigned(modem.gsvViewPeak),unsigned(modem.gsvSnrPeak));
#endif
  if (view.state==gnss::State::Fixed)
    port.printf(" gnss_sat=%u gnss_hdop100=%lu",view.gnssSatellites,
      static_cast<unsigned long>(view.gnssHdopHundredths));
  port.printf("\n");
  port.printf("MODEM observation=%s diag_sim=%u diag_reg=%d diag_csq=%d\n",
    modem.enumerated?"live":"last",unsigned(diagnostic.sim),int(diagnostic.registration),int(diagnostic.signal));
  port.printf("MODEM power=%u enumerated=%u at=%u ppp=%u ip=%u sim=%u registration=%d csq=%d dials=%lu drops=%lu\n",
    unsigned(modem.powered), unsigned(modem.enumerated), unsigned(modem.atReady), unsigned(modem.pppStarted),
    unsigned(modem.pppOnline), unsigned(modem.sim), int(modem.registration), int(modem.signal),
    static_cast<unsigned long>(modem.dials), static_cast<unsigned long>(view.drops));
  port.printf("MODEM usb_vid=%04x usb_pid=%04x cfg=%u interfaces=%u complete=%u model=%s firmware=%.*s profile_fingerprint=%016llx approved=%u usb_step=%u usb_error=%d\n",
    unsigned(descriptor.vid), unsigned(descriptor.pid), unsigned(descriptor.configuration), unsigned(descriptor.declaredInterfaces),
    unsigned(descriptor.complete), revision == "unknown" ? "unknown" : "ec21j", static_cast<int>(revision.size()),
    revision.data(), static_cast<unsigned long long>(observed.profileFingerprint), unsigned(observed.profileApproved),
    unsigned(observed.usbStep), int(observed.usbError));
  for (size_t i = 0; i < std::min<size_t>(descriptor.count, descriptor.interfaces.size()); ++i) {
    const auto& item = descriptor.interfaces[i];
    port.printf("MODEM if=%u alt=%u class=%02x subclass=%02x protocol=%02x ep=%u bulk_in=%02x:%u bulk_out=%02x:%u\n",
      unsigned(item.number), unsigned(item.alternate), unsigned(item.deviceClass), unsigned(item.subclass),
      unsigned(item.protocol), unsigned(item.endpoints), unsigned(item.in.address), unsigned(item.in.packetSize),
      unsigned(item.out.address), unsigned(item.out.packetSize));
  }
  port.printf("LINK route=%s state=%u reason=%u usage=%u bytes=%llu paused=%u storage_error=%u test=%s op=%u result=%s ms=%lu diag_id=%lu diag_op=%u diag_result=%s diag_ms=%lu\n",
    routeName(view.link.route), unsigned(view.link.state), unsigned(view.link.reason), unsigned(view.link.usage),
    static_cast<unsigned long long>(view.bytes), unsigned(view.paused), unsigned(view.storageError),
    stageName(view.test), unsigned(view.lastOperation), resultName(view.result), static_cast<unsigned long>(view.duration),
    static_cast<unsigned long>(view.diagId),unsigned(view.diagOp),resultName(view.diagResult),static_cast<unsigned long>(view.diagMs));
}

inline bool ltePermitted(const Config& saved, const Diagnostics& view) {
  return reviewedProfile() && valid(saved) && saved.configured() && !saved.ltePaused &&
         !view.storageError && view.link.usage != UsageTier::Stopped &&
         (!saved.monthlyLimitBytes || view.bytes < saved.monthlyLimitBytes) &&
         (!saved.fitLimit || view.bytes < kFitStopBytes);
}

#endif
}  // namespace controls

template<typename Port>
bool serial(Runtime& runtime, Port& port, const char* line, bool settingsOpen,
            SettingsStore& store, Config& draft, const Config& saved, bool* authChanged = nullptr) {
  const auto text = std::string_view(line ? line : "");
  using Command = controls::Command;
  const auto command = controls::parse(text);
  if (command == Command::None) return false;
#if PIXOVUE_CELLULAR
  if (command == Command::Status) {
    controls::printStatus(runtime, port);
    return true;
  }
  if (command == Command::Log) {
    runtime.log(port);
    return true;
  }

  const char* response = "ERR CELLULAR BUSY";
  if (command == Command::Authentication || command == Command::Apn) {
    response = "ERR CELLULAR SETTINGS";
    if (settingsOpen && command == Command::Authentication && text.size() > 8) {
      const bool stored = store.setCellularAuthentication(text.data() + 8, text.size() - 8);
      if (stored && authChanged) *authChanged = true;
      response = stored ? "OK LTEAUTH" : "ERR CELLULAR AUTH";
    } else if (settingsOpen && command == Command::Apn && text.size() > 7) {
      const auto apn = text.substr(7);
      if (validApn(apn)) {
        std::memset(draft.customApn, 0, sizeof draft.customApn);
        std::memcpy(draft.customApn, apn.data(), apn.size());
        draft.preset = ApnPreset::Custom;
        response = "OK LTEAPN DRAFT";
      } else response = "ERR CELLULAR APN";
    }
  } else {
    Action action = Action::None;
    switch (command) {
      case Command::Enumerate: action = Action::Enumerate; break;
      case Command::Probe: action = Action::Probe; break;
      case Command::Sim: action = Action::Sim; break;
      case Command::StopModem: action = Action::Cancel; break;
      case Command::StopFix: action = Action::StopFix; break;
      case Command::Pause: action = Action::Pause; break;
      case Command::Once:
        if (saved.gnssMode != GnssMode::Off) action = Action::Once;
        else response = "ERR GNSS SETTINGS";
        break;
#if PIXOVUE_EC21J_TEST_ONLY
      case Command::Handover: {
        const auto previous=runtime.lastDiagnostic();
        const auto view=runtime.view();
        const auto live=runtime.modem();
        if (!settingsOpen && controls::ltePermitted(saved,view) &&
            saved.mode==LinkMode::WifiOnly && saved.preset==ApnPreset::ExciteFit && !saved.roamingAllowed &&
            !view.paused && view.test==TestStage::Idle && !live.powered && !live.dials &&
            view.diagOp==Usb::Operation::Sim && view.diagResult==Usb::Result::Ok &&
            previous.profileApproved && previous.sim==cellular_usb::Sim::Ready && previous.registration==1)
          action=Action::Handover;
        else response="ERR LTE GATE";
        break;
      }
#endif
      case Command::Test:
      case Command::Resume: {
        const auto view = runtime.view();
        const auto modem = runtime.modem();
        if (!controls::ltePermitted(saved, view) || (modem.profileFingerprint && !modem.profileApproved))
          response = "ERR LTE GATE";
        else if (command == Command::Resume) action = Action::Resume;
        else if (!view.paused && !modem.pppStarted) action = Action::Test;
        else response = "ERR LTE BUSY";
        break;
      }
      default: break;
    }
    if (action != Action::None && runtime.request(action)) response = "OK CELLULAR QUEUED";
  }
  port.printf("PIXOVUE %s\n", response);
#else
  (void)runtime;
  (void)settingsOpen;
  (void)store;
  (void)authChanged;
  (void)draft;
  (void)saved;
  port.printf("PIXOVUE ERR CELLULAR UNSUPPORTED\n");
#endif
  return true;
}

inline void drawLink(Runtime& runtime, Canvas& canvas, int page, const Config& draft,
                     const Config& saved, bool showCoordinates) {
  ui::CommunicationView comm{};
  ui::LocationView location{};
#if PIXOVUE_CELLULAR
  const auto view = runtime.view();
  const auto now = millis();
  char lastSuccess[32]{};
  if (view.link.lastSuccess)
    std::snprintf(lastSuccess, sizeof lastSuccess, "%lu 秒前", static_cast<unsigned long>((now - view.link.lastSuccess) / 1000));
  const auto modem = runtime.modem();
  comm.supported = location.supported = true;
  comm.dialLocked = saved.mode != LinkMode::WifiOnly &&
      (!reviewedProfile() || (modem.profileFingerprint && !modem.profileApproved));
  switch (view.link.usage) {
    case UsageTier::Warning: comm.usage = ui::UsageState::Warning; break;
    case UsageTier::EssentialOnly: comm.usage = ui::UsageState::Restricted; break;
    case UsageTier::Stopped: comm.usage = ui::UsageState::Stopped; break;
    default: break;
  }
  comm.active = view.link.route == Route::Wifi ? ui::ActiveLink::Wifi :
                view.link.route == Route::Lte ? ui::ActiveLink::Lte : ui::ActiveLink::Offline;
  comm.status = modem.pppOnline ? "IP 取得済" : modem.pppStarted ? "接続中" : view.paused ? "停止中" : "未接続";
  comm.failure = reasonName(view.link.route == Route::Lte ? view.link.wifiReason :
                            view.link.lteReason != Reason::None ? view.link.lteReason : view.link.reason);
  comm.signalKnown = modem.powered && modem.signal >= 0 && modem.signal <= 31;
  comm.signalDbm = comm.signalKnown ? -113 + 2 * modem.signal : 0;
  const auto msUntil = [](uint32_t now, uint32_t deadline) -> uint32_t {
    const int32_t delta = static_cast<int32_t>(deadline - now);
    return deadline && delta > 0 ? static_cast<uint32_t>(delta) : 0;
  };
  const auto retry = msUntil(now, view.link.route == Route::Lte ? view.link.nextWifiAttempt : view.link.nextLteAttempt);
  comm.retrySeconds = (retry + 999) / 1000;
  comm.usageBytes = view.bytes;
  if (lastSuccess[0]) comm.lastSuccess = lastSuccess;

  const auto& fix = view.fix;
  switch (view.state) {
    case gnss::State::Locating: location.state = ui::FixState::Locating; break;
    case gnss::State::Unsupported: location.state = ui::FixState::Unsupported; break;
    case gnss::State::Busy: location.state = ui::FixState::Busy; break;
    case gnss::State::NoFix: location.state = ui::FixState::NoFix; break;
    default: break;
  }
  const uint32_t age = fix.utc ? (now - fix.receivedMs) / 1000 : 0;
  location.state = ui::fixWithHistory(location.state, fix.utc != 0, age);
  if (location.state == ui::FixState::Current || location.state == ui::FixState::Previous) {
    location.satellites = fix.satellites;
    location.hdop = fix.hdop;
    location.ageSeconds = age;
    location.showCoordinates = showCoordinates && saved.gnssMode != GnssMode::Off && draft.gnssMode != GnssMode::Off;
    if (location.showCoordinates) {
      location.latitude = fix.latitude;
      location.longitude = fix.longitude;
    }
  }
  location.elapsedSeconds = view.elapsed;
#else
  (void)runtime;
  (void)showCoordinates;
  comm.dialLocked = saved.mode != LinkMode::WifiOnly;
#endif
  if (page == settings_navigation::kCommunicationPage) ui::drawCommunication(canvas, draft, comm);
  else if (page == settings_navigation::kLocationPage) ui::drawLocation(canvas, draft, location);
}

inline const char* editLink(Runtime& runtime, int page, int x, int y, Config& draft, const Config& saved,
                            bool& showCoordinates) {
#if PIXOVUE_CELLULAR
  switch (ui::edit(page, x, y, draft)) {
    case ui::Action::None:
    case ui::Action::Changed: return "";
    case ui::Action::PauseLte: return runtime.request(Action::Pause) ? "LTE 停止要求" : "停止を再試行";
    case ui::Action::LocateOnce:
      if (saved.gnssMode == GnssMode::Off || draft.gnssMode == GnssMode::Off) return "測位モードを保存";
      showCoordinates = false;
      return runtime.request(Action::Once) ? "測位を要求" : "測位を再試行";
    case ui::Action::StopLocation:
      showCoordinates = false;
      return runtime.request(Action::StopFix) ? "測位停止要求" : "停止を再試行";
    case ui::Action::ToggleLocationDetails:
      if (draft.gnssMode == GnssMode::Off || saved.gnssMode == GnssMode::Off || !runtime.view().fix.utc) {
        showCoordinates = false;
        return "位置を取得してから表示";
      }
      showCoordinates = !showCoordinates;
      return "";
  }
  return "";
#else
  (void)runtime;
  (void)page;
  (void)x;
  (void)y;
  (void)draft;
  (void)saved;
  showCoordinates = false;
  return "利用不可";
#endif
}

}  // namespace pixovue::cellular
