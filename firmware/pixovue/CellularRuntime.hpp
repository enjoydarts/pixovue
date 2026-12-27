#pragma once

#include "CellularRoute.hpp"
#include "CellularUi.hpp"
#if PIXOVUE_CELLULAR
#include "CellularProbe.hpp"
#include "CellularUsb.hpp"
#include "CellularGnss.hpp"
#include <esp_netif.h>
#include <lwip/dns.h>
#include <lwip/tcpip.h>
#include <nvs.h>

namespace pixovue::cellular {
using Usb=d1001::CellularUsb;
enum class Action : uint8_t { None, Enumerate, Probe, Sim, Cancel, Once, StopFix, Test, Pause, Resume, Handover };
enum class TestStage : uint8_t { Idle, Pending, Usb, Sim, Ppp, Dns, Clock, Https, Passed, Failed, Cancelled };
struct Diagnostics {
  LinkSnapshot link{};
  LinkMode mode=LinkMode::WifiOnly;
  bool lteConfigured=false;
  LocalFix fix{};
  gnss::State state{};
  TestStage test{}, lastStep{};
  Reason testReason=Reason::None;
  Usb::Result dialResult=Usb::Result::None;
  Usb::Operation lastOperation{};
  Usb::Result result{};
  uint64_t bytes=0;
  uint32_t duration=0, elapsed=0, drops=0, testAt=0;
  uint32_t gnssPolls=0, gnssCme516=0, gnssRejects=0, gnssHdopHundredths=0;
  unsigned gnssSatellites=0;
  uint32_t diagId=0,diagMs=0;
  Usb::Operation diagOp{};
  Usb::Result diagResult{};
  bool paused=false, storageError=false;
#if PIXOVUE_EC21J_TEST_ONLY
  uint8_t switchPhase=0, switchBlockers=0;
  uint32_t switchDrainMs=0;
#endif
};
struct Transition {
  uint32_t at, generation, usb, elapsed, drops, stack, heap, dma;
  Route route;
  LinkState state;
  Reason reason;
  TestStage test;
  Usb::Result result;
};

inline constexpr bool reviewedProfile() {
#if PIXOVUE_EC21J_DIAL_APPROVED && PIXOVUE_EC21J_PROFILE_FINGERPRINT
  return true;
#else
  return false;
#endif
}
inline constexpr bool manualTrial() {
#if PIXOVUE_EC21J_TEST_ONLY
  return true;
#else
  return false;
#endif
}
inline bool ltePermitted(const Config& saved, const Diagnostics& view) {
  return reviewedProfile() && valid(saved) && saved.configured() && !saved.ltePaused &&
         !view.storageError && view.link.usage != UsageTier::Stopped &&
         (!saved.monthlyLimitBytes || view.bytes < saved.monthlyLimitBytes) &&
         (!saved.fitLimit || view.bytes < kFitStopBytes);
}

// Commissioning changes only the saved selection. The USB owner still checks
// the live profile, SIM and registration independently on every real dial.
inline bool canEnableAutomatic(const Config& saved, const Diagnostics& view,
                               const Usb::Snapshot& live, const Usb::Snapshot& previous) {
  return !manualTrial() && ltePermitted(saved,view) &&
         saved.mode==LinkMode::WifiOnly && saved.preset==ApnPreset::ExciteFit && !saved.roamingAllowed &&
         view.mode==LinkMode::WifiOnly && view.lteConfigured && !view.paused &&
         view.link.route==Route::Wifi && view.link.state==LinkState::Ready && view.test==TestStage::Idle &&
         !live.powered && !live.pppStarted && !live.pppOnline && !live.dials &&
         view.diagOp==Usb::Operation::Sim && view.diagResult==Usb::Result::Ok &&
         previous.profileApproved && previous.sim==cellular_usb::Sim::Ready && previous.registration==1;
}

inline const char* routeName(Route r) { return r==Route::Wifi?"wifi":r==Route::Lte?"lte":"offline"; }
inline const char* resultName(Usb::Result v) {
  constexpr const char* names[]={"none","ok","unavailable","busy","cancelled","power","usb_host","usb_timeout",
    "disconnected","unknown_profile","unreviewed","credentials","usb_transfer","at_timeout","at_error",
    "sim_not_ready","registration","pdp","authentication","dial","ppp_timeout","ppp"};
  return names[unsigned(v)];
}
inline const char* stageName(TestStage s) {
  constexpr const char* names[]={"idle","pending","usb","sim","ppp","dns","clock","https","passed","failed","cancelled"};
  return names[unsigned(s)];
}
inline const char* reasonName(Reason r) {
  constexpr const char* names[]={"—","Wi-Fi 未接続","Wi-Fi 切断","DNS 応答なし","接続タイムアウト","ログインが必要","API 応答","TLS エラー",
    "機器なし","USB 時間切れ","登録時間切れ","PPP 時間切れ","LTE 切断","SIM なし","PIN が必要","PUK が必要",
    "網登録拒否","ローミング不可","認証失敗","停止中","上限到達","設定を確認","中止"};
  return names[unsigned(r)];
}

// One task owns routing, policy and GNSS state. USB and bound probes have their
// own bounded mailboxes. None of these tasks takes App's display or API locks.
class Runtime {
  struct Options {
    Config config{};
    bool hasWifi=false;
    ProbeTarget targets[2]{};
    uint32_t revision=0, lteRevision=0;
  };
  portMUX_TYPE mux_=portMUX_INITIALIZER_UNLOCKED;
  Options desired_{}, options_{};
  Diagnostics view_{}, status_{};
  Usb::Snapshot lastDiagnostic_{};
  Transition history_[16]{};
  uint32_t transitions_=0;
  std::atomic<Action> action_{Action::None};
  std::atomic<bool> pause_{false}, cancelFix_{false}, cancel_{false};
  std::atomic<uint32_t> dropped_{0};
  std::atomic<bool> *clock_{}, *night_{}, *ota_{}, *otaCancel_{};
  std::atomic<uint32_t>* transfers_{};
  QueueHandle_t jobs_{}, answers_{};
  TaskHandle_t worker_{}, checker_{};
  Usb usb_{};
  UsagePolicy usage_{};
  LinkPolicy policy_{};
  gnss::Session gnss_{};
  LinkInputs input_{};
  Binding installed_{};
  Usb::Operation outstanding_=Usb::Operation::None;
  uint32_t requestId_=0, currentId_=0, lastWifiIp_=0, lastDns_=0, linkSession_=0;
  uint32_t dialDue_=0, persistAfter_=0, lastUsb_=0, idleAt_=0, diagAt_=0;
  uint64_t received_=0, sent_=0;
  bool needStart_=false, needStop_=false, once_=false, manual_=false, configuring_=false;
#if PIXOVUE_EC21J_TEST_ONLY
  bool skyRequested_=false;
  // Volatile one-shot: use the ordinary routing policy, never edit the user's settings.
  enum SwitchPhase : uint8_t { Inactive, Disconnect, UsingLte, Rejoin, Returned, Aborted, Cancelled };
  std::atomic<bool> holdWifi_{false};
  std::atomic<uint32_t> switchApi_{0},switchNtp_{0};
  uint32_t lteReadyAt_=0;
  uint64_t switchRx_=0, switchTx_=0;
  static constexpr uint32_t trialDurationMs=180000, trialLteMs=45000;
  static constexpr uint64_t trialBytes=3u*1024*1024;
  bool runningSwitch() const {
    return status_.switchPhase>=Disconnect && status_.switchPhase<=Rejoin;
  }
  void resumeStation() {
    if (holdWifi_.exchange(false)) wifiJoin=true;
  }
  void finishSwitch(SwitchPhase phase,Reason reason) {
    resumeStation();
    stopped_=true;
    status_.paused=true;
    status_.switchPhase=phase;
    status_.test=phase==Returned?TestStage::Passed:phase==Cancelled?TestStage::Cancelled:TestStage::Failed;
    status_.testReason=reason;
  }
  void startSwitch(uint32_t now,const Usb::Snapshot& m) {
    if (runningSwitch() || manual_) return;
    const auto& cfg=options_.config;
    if (!reviewedProfile() || m.dials || m.pppStarted || m.powered || !online() || !lastWifiIp_ ||
        !options_.hasWifi || manualWifi || switching || !options_.targets[0].host[0] ||
        installed_.link.route!=Route::Wifi || installed_.link.state!=LinkState::Ready ||
        cfg.mode!=LinkMode::WifiOnly || cfg.preset!=ApnPreset::ExciteFit || cfg.roamingAllowed ||
        cfg.ltePaused || stopped_ || configuring_ || needStart_ || needStop_ || storageError_ ||
        input_.usage==UsageTier::Stopped || ota_->load() || night_->load() ||
        outstanding_!=Usb::Operation::None || diagnostic_!=Action::None || gnss_.active()) {
      status_.switchPhase=Aborted;
      status_.test=TestStage::Failed;status_.testReason=Reason::SettingsRequired;
      return;
    }
    switchRx_=m.receivedBytes;switchTx_=m.sentBytes;
    switchApi_=switchNtp_=0;
    status_.switchBlockers=0;status_.switchDrainMs=0;
    status_.testAt=now;status_.test=TestStage::Pending;status_.switchPhase=Disconnect;
    status_.testReason=Reason::None;status_.dialResult=Usb::Result::None;
    holdWifi_=true;
  }
  void checkSwitch(uint32_t now,const Usb::Snapshot& m) {
    if (!runningSwitch()) return;
    const auto& cfg=options_.config;
    const auto rx=m.receivedBytes-switchRx_,tx=m.sentBytes-switchTx_;
    if (rx>=trialBytes || tx>=trialBytes || rx+tx>=trialBytes ||
        storageError_ || input_.usage==UsageTier::Stopped) finishSwitch(Aborted,Reason::UsageLimit);
    else if (now-status_.testAt>=trialDurationMs) finishSwitch(Aborted,Reason::TcpFailure);
    else if (!online() || cfg.mode!=LinkMode::WifiOnly || cfg.roamingAllowed ||
             cfg.preset!=ApnPreset::ExciteFit || configuring_ || cfg.ltePaused ||
             manualWifi || ota_->load() || night_->load() || !options_.hasWifi || stopped_)
      finishSwitch(Aborted,Reason::SettingsRequired);
    else if (status_.switchPhase==UsingLte && now-lteReadyAt_>=trialLteMs) {
      status_.switchPhase=Rejoin;
      resumeStation();
    }
  }
#endif
  bool fixInhibited_=false, idlePending_=false, stopped_=false, storageError_=false;
  Action diagnostic_=Action::None;
  bool online() const {return clock_->load();}
  static bool reached(uint32_t now,uint32_t at){return int32_t(now-at)>=0;}

  void loadUsage(uint32_t now) {
    nvs_handle_t h{};
    UsageCheckpoint point{};
    auto err=nvs_open("px-cell",NVS_READONLY,&h);
    if (err==ESP_OK) {
      size_t bytes=sizeof(point);
      err=nvs_get_blob(h,"usage",&point,&bytes);
      if (err==ESP_OK && bytes!=sizeof(point)) err=ESP_FAIL;
      nvs_close(h);
    }
    storageError_=err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND;
    usage_.restore(point,now);
    persistAfter_=now;
  }
  void account(uint32_t now,const Usb::Snapshot& modem) {
    usage_.observeTime(time(nullptr),online());
    usage_.addOctets(modem.receivedBytes>=received_?modem.receivedBytes-received_:modem.receivedBytes,
                     modem.sentBytes>=sent_?modem.sentBytes-sent_:modem.sentBytes);
    received_=modem.receivedBytes; sent_=modem.sentBytes;
    const auto& cfg=options_.config;
    const auto tier=usage_.tier(cfg.fitLimit,cfg.monthlyLimitBytes);
    const bool finalWrite=needStop_ || !modem.pppStarted || tier==UsageTier::Stopped;
    if (!storageError_ && reached(now,persistAfter_) && usage_.checkpointDue(now,finalWrite)) {
      const auto point=usage_.checkpoint();
      nvs_handle_t h{};
      bool saved=false;
      if (nvs_open("px-cell",NVS_READWRITE,&h)==ESP_OK) {
        saved=nvs_set_blob(h,"usage",&point,sizeof(point))==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
      }
      if (saved) usage_.markPersisted(now);
      else {storageError_=true;persistAfter_=now+30000;}
    }
    input_.usage=storageError_?UsageTier::Stopped:tier;
    status_.storageError=storageError_;status_.bytes=usage_.checkpoint().bytes;
  }
  static void checkTask(void* arg) {
    auto& owner=*static_cast<Runtime*>(arg);
    ProbeJob job{};
    for (;;) {
      if (xQueueReceive(owner.jobs_,&job,portMAX_DELAY)!=pdTRUE) continue;
      const auto result=runProbe(job);
      xQueueOverwrite(owner.answers_,&result);
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
  static uint32_t backupResolver(esp_netif_t* netif) {
    esp_netif_dns_info_t dns{};
    return netif && esp_netif_get_dns_info(netif,ESP_NETIF_DNS_BACKUP,&dns)==ESP_OK &&
           dns.ip.type==ESP_IPADDR_TYPE_V4 ? dns.ip.u_addr.ip4.addr : 0;
  }
  static uint32_t resolver(esp_netif_t* netif) {
    if (!netif) return 0;
    esp_netif_dns_info_t dns{};
    if (esp_netif_get_dns_info(netif,ESP_NETIF_DNS_MAIN,&dns)==ESP_OK &&
        dns.ip.type==ESP_IPADDR_TYPE_V4 && dns.ip.u_addr.ip4.addr) return dns.ip.u_addr.ip4.addr;
    // IPCP may negotiate only secondary DNS. Use this netif's IPv4 backup
    // for bound probes without changing the SDK resolver order.
    return backupResolver(netif);
  }
  void submitProbe(ProbeTicket ticket,esp_netif_t* netif) {
    if (!netif || !jobs_ || !answers_) return;
    if (!checker_ && xTaskCreatePinnedToCoreWithCaps(checkTask,"px-link-check",16384,this,1,&checker_,
        tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) {++dropped_;return;}
    ProbeJob job{};
    job.ticket=ticket;
    job.trusted=online();
    for (int i=0;i<2;++i) job.targets[i]=options_.targets[i];
    if (esp_netif_get_netif_impl_name(netif,job.iface.ifr_name)!=ESP_OK) return;
    job.dns=resolver(netif);
    job.backup=backupResolver(netif);
    if (xQueueSend(jobs_,&job,0)!=pdTRUE) ++dropped_;
  }
  void consumeReports(uint32_t now) {
    const auto s=policy_.snapshot();
    if (failureEpoch.exchange(0)==installed_.epoch && installed_.epoch)
      policy_.reportRequestFailure(now,s.route,s.generation,Reason::TcpFailure);
    if (successEpoch.exchange(0)==installed_.epoch && installed_.epoch)
      policy_.reportRequestSuccess(now,s.route,s.generation);
    ProbeAnswer answer{};
    if (answers_ && xQueueReceive(answers_,&answer,0)==pdTRUE) {
      if (policy_.reportProbe(now,answer.ticket,answer.result,answer.bound,answer.independent) &&
          answer.ticket.route==Route::Lte && manual_) {
        status_.test=answer.result==ProbeResult::Success?TestStage::Passed:TestStage::Failed;
        status_.testReason=detail::probeReason(answer.result);
        if (answer.result==ProbeResult::DnsFailure) status_.lastStep=TestStage::Dns;
        manual_=false;
        stopped_=true;
      }
    }
  }
  // Publish a closed gate first. The previous transfer and WebSocket are
  // cancelled by their owners before the default netif or DNS can change.
  bool selectRoute(const LinkSnapshot& next,esp_netif_t* netif,uint32_t session,uint32_t dns) {
    if (installed_.link.route!=next.route || installed_.link.generation!=next.generation ||
        linkSession_!=session || lastDns_!=dns || switching) {
      if (!switching.exchange(true)) {
        startHandover(millis(),installed_.link.route!=Route::None);
        ++epoch;publish({});
      }
      if (ota_->load()) otaCancel_->store(true);
      if (transfers_->load() || socketActive.load() || ota_->load()) return false;
      Binding chosen{};
      if (next.route!=Route::None) {
        if (!netif || esp_netif_get_netif_impl_name(netif,chosen.iface.ifr_name)!=ESP_OK ||
            esp_netif_set_default_netif(netif)!=ESP_OK) return false;
        if (tcpip_callback_wait([](void*){dns_clear_cache();},nullptr)!=ERR_OK) return false;
      }
      linkSession_=session;lastDns_=dns;
      chosen.epoch=epoch.load();
      chosen.dns=dns;
      if (next.route==Route::Lte) chosen.backupDns=backupResolver(netif);
      installed_=chosen;
    }
    installed_.link=next;
    publish(installed_);
    switching=false;
    return true;
  }
  static Reason failure(const Usb::Snapshot& m,Usb::Result r) {
    if (r==Usb::Result::Auth || r==Usb::Result::BadCredentials) return Reason::Authentication;
    if (r==Usb::Result::NotApproved||r==Usb::Result::UnknownProfile) return Reason::SettingsRequired;
    if (m.sim==cellular_usb::Sim::Pin) return Reason::SimPin;
    if (m.sim==cellular_usb::Sim::Puk) return Reason::SimPuk;
    if (m.sim==cellular_usb::Sim::Missing) return Reason::SimMissing;
    if (m.registration==3) return Reason::RegistrationDenied;
    if (m.registration==5) return Reason::RoamingDenied;
    if (r==Usb::Result::PppTimeout) return Reason::PppTimeout;
    return Reason::NoModem;
  }
  void complete(uint32_t now,Usb::Snapshot& m) {
    Usb::Completion reply{};
    if (!usb_.takeCompletion(reply)) return;
    if (reply.id!=currentId_) {wipe(&reply,sizeof(reply));return;}
    m=usb_.snapshot();
    outstanding_=Usb::Operation::None;
    if (reply.generation!=m.generation) {
      if (reply.operation==Usb::Operation::At) gnss_.disconnected(now);
      wipe(&reply,sizeof(reply));return;
    }
    status_.lastOperation=reply.operation;status_.result=reply.result;status_.duration=reply.elapsedMs;
    if (reply.operation==Usb::Operation::Probe || reply.operation==Usb::Operation::Enumerate ||
        reply.operation==Usb::Operation::Sim) {
      ++status_.diagId;
      status_.diagMs=reply.elapsedMs;status_.diagOp=reply.operation;status_.diagResult=reply.result;
      portENTER_CRITICAL(&mux_);lastDiagnostic_=m;portEXIT_CRITICAL(&mux_);
    }
    const bool ok=reply.result==Usb::Result::Ok;
    if (reply.operation==Usb::Operation::At) {
      if (reply.result==Usb::Result::Disconnected) gnss_.disconnected(now);
      else gnss_.complete(now,reply.id,ok,reply.result==Usb::Result::AtError?reply.cmeError:-1,
                          reply.response,online()?time(nullptr):0);
    } else if (reply.operation==Usb::Operation::Start && !needStop_) {
#if PIXOVUE_EC21J_TEST_ONLY
      if (runningSwitch()) status_.dialResult=reply.result;
#endif
      if (manual_) status_.dialResult=reply.result;
      if (ok && m.pppOnline) {needStart_=false;input_.lteStage=LteStage::IpReady;}
      else if (reply.result==Usb::Result::Registration && m.registration!=3 && m.registration!=5) {
        input_.lteStage=LteStage::Registration; dialDue_=now+5000;
      } else {
        needStart_=false;input_.lteStage=LteStage::Failed;
        input_.lteFailure=failure(m,reply.result);
      }
    } else if (reply.operation==Usb::Operation::Stop) {
      needStop_=!ok && m.pppStarted;
      input_.lteStage=LteStage::Idle;
    }
    wipe(&reply,sizeof(reply));
  }
  void commands(uint32_t now,const Usb::Snapshot& m) {
    Options options;
    portENTER_CRITICAL(&mux_); options=desired_; portEXIT_CRITICAL(&mux_);
    if (options.revision!=options_.revision) {
      const bool changed=options_.revision && options.lteRevision!=options_.lteRevision;
      if (changed && (needStart_||m.pppStarted)) configuring_=true;
      if (options.config.gnssMode==GnssMode::Off) {gnss_.clear(now);once_=false;}
      if (options.config.gnssMode!=options_.config.gnssMode) fixInhibited_=false;
      if (options_.config.ltePaused && !options.config.ltePaused) stopped_=false;
      options_=options;
    }
    auto act=action_.exchange(Action::None);
    if (cancel_.exchange(false)) {
      if (act==Action::Enumerate || act==Action::Probe || act==Action::Sim) act=Action::None;
      diagnostic_=Action::None;
      if (outstanding_==Usb::Operation::Probe || outstanding_==Usb::Operation::Sim ||
          outstanding_==Usb::Operation::Enumerate) usb_.cancel();
    }
    if (cancelFix_.exchange(false)) {if(act==Action::Once)act=Action::None;gnss_.clear(now);fixInhibited_=true;once_=false;}
#if PIXOVUE_EC21J_TEST_ONLY
    if (runningSwitch() && act!=Action::Once) act=Action::None;
#endif
    if (pause_.exchange(false)) {
#if PIXOVUE_EC21J_TEST_ONLY
      if (runningSwitch()) finishSwitch(Cancelled,Reason::Cancelled);
#endif
      if (manual_) status_.test=TestStage::Cancelled;
      stopped_=true;manual_=false;
    }
#if PIXOVUE_EC21J_TEST_ONLY
    else if (act==Action::Handover) startSwitch(now,m);
#endif
    else if (act==Action::Resume) stopped_=false;
    else if (act==Action::Test && !manual_ && !m.pppStarted && !needStart_ && reviewedProfile() &&
             (!manualTrial() || (options_.config.mode==LinkMode::WifiOnly && !options_.config.roamingAllowed &&
                                 options_.config.preset==ApnPreset::ExciteFit && online() && !m.dials &&
                                 installed_.link.route==Route::Wifi && !switching)) &&
             options_.config.configured() && !options_.config.ltePaused && !stopped_ &&
             input_.usage!=UsageTier::Stopped && options_.targets[0].host[0]) {
      manual_=true;status_.test=TestStage::Pending;status_.testAt=now;
      status_.testReason=Reason::None;status_.dialResult=Usb::Result::None;
    } else if (act==Action::Test && !manual_ && reviewedProfile()) {
      status_.test=TestStage::Failed;status_.lastStep=TestStage::Pending;
      status_.testReason=Reason::SettingsRequired;status_.dialResult=Usb::Result::None;
    } else if (act==Action::Once && options_.config.gnssMode!=GnssMode::Off) {
      fixInhibited_=false;once_=true;
    } else if (act==Action::Enumerate || act==Action::Sim || act==Action::Probe) {
      diagnostic_=act;diagAt_=now;
    }
    if (diagnostic_!=Action::None && now-diagAt_>=25000) diagnostic_=Action::None;
    if (now-diagAt_>=45000 && (outstanding_==Usb::Operation::Probe ||
        outstanding_==Usb::Operation::Enumerate || outstanding_==Usb::Operation::Sim)) usb_.cancel();
    if (manual_ && (now-status_.testAt>=150000 || input_.lteStage==LteStage::Failed ||
                    input_.usage==UsageTier::Stopped || storageError_)) {
      status_.testReason=input_.usage==UsageTier::Stopped || storageError_ ? Reason::UsageLimit :
        input_.lteStage==LteStage::Failed ? input_.lteFailure : Reason::TcpFailure;
      status_.test=TestStage::Failed;manual_=false;stopped_=true;
    }
    if (!fixInhibited_ && (once_ || (options_.config.gnssMode==GnssMode::Periodic && gnss_.due(now)))) {
#if PIXOVUE_EC21J_TEST_ONLY
      // A periodic fix must never open IF1, even if settings change mid-attempt.
      if (!gnss_.active()) skyRequested_=once_ && options_.config.gnssMode==GnssMode::OnDemand &&
          options_.config.mode==LinkMode::WifiOnly && !manual_;
#endif
      gnss_.start(now);once_=false;
    }
  }
  bool submit(Usb::Operation op,bool ok) {
    if (ok) {currentId_=requestId_;outstanding_=op;}
    else ++dropped_;
    return ok;
  }
  void service(uint32_t now,const Usb::Snapshot& m,bool routed) {
    using Op=Usb::Operation;
    if (outstanding_!=Op::None) {
      if (needStop_ && outstanding_==Op::Start) usb_.cancel();
      return;
    }
    if (needStop_) {
      if (routed && installed_.link.route!=Route::Lte) {
        if (m.powered || m.pppStarted) submit(Op::Stop,usb_.requestStop(++requestId_));
        else {needStop_=false;input_.lteStage=LteStage::Idle;}
      }
      return;
    }
    if (diagnostic_!=Action::None) {
      const auto a=diagnostic_;diagnostic_=Action::None;
      if (a==Action::Enumerate) submit(Op::Enumerate,usb_.requestEnumerate(++requestId_));
      else if (a==Action::Probe) submit(Op::Probe,usb_.requestProbe(++requestId_));
      else submit(Op::Sim,usb_.requestSim(++requestId_));
      return;
    }
    const auto command=gnss_.poll(now);
    if (command!=gnss::Command::None) {
      if (m.pppStarted && !m.atReady) {gnss_.disconnected(now);gnss_.state=gnss::State::Busy;return;}
      using At=Usb::AtCommand;
      constexpr At commands[]={At::GpsCapabilities,At::GpsCapabilities,At::GpsState,At::GpsStart,At::GpsLocation,At::GpsStop};
      auto request=commands[unsigned(command)];
#if PIXOVUE_EC21J_TEST_ONLY
      if (request==At::GpsStart && skyRequested_ && options_.config.gnssMode==GnssMode::OnDemand &&
          options_.config.mode==LinkMode::WifiOnly && !manual_ && !needStart_ && !m.pppStarted)
        request=At::GpsStartWithSky;
#endif
      if (submit(Op::At,usb_.requestAt(++requestId_,request))) gnss_.sent(currentId_);
      return;
    }
    if (needStart_ && reached(now,dialDue_) && routed) {
      Usb::Credentials credentials{};
      auto auth=SettingsStore{}.loadCellularCredentials();
      std::snprintf(credentials.apn,sizeof(credentials.apn),"%s",options_.config.apn());
      std::memcpy(credentials.username,auth.username,sizeof(auth.username));
      std::memcpy(credentials.password,auth.password,sizeof(auth.password));
      credentials.usernameSet=auth.usernameSet;credentials.passwordSet=auth.passwordSet;
      // Preserve method-only PAP/CHAP even when the provider specifies neither string.
      credentials.auth=auth.method==AuthMethod::Pap?Usb::Auth::Pap:Usb::Auth::Chap;
      bool permitted=!manualTrial() || (manual_ && !m.dials);
#if PIXOVUE_EC21J_TEST_ONLY
      if (runningSwitch()) permitted=holdWifi_ && !lastWifiIp_ && !m.dials;
#endif
      credentials.allowDial=reviewedProfile() && permitted &&
                            !pause_ && !stopped_ && !options_.config.ltePaused;
      credentials.allowRoaming=options_.config.roamingAllowed;
      submit(Op::Start,usb_.requestStart(++requestId_,credentials));
      wipe(&credentials,sizeof(credentials));wipe(&auth,sizeof(auth));
      dialDue_=now+5000;
      return;
    }
    if (m.powered && !m.pppStarted && !needStart_ && !gnss_.active()) {
      if (!idlePending_) {idlePending_=true;idleAt_=now;}
      if (now-idleAt_>=5000) {submit(Op::PowerOff,usb_.requestPowerOff(++requestId_));idleAt_=now;}
    } else idlePending_=false;
  }
  void tick(uint32_t now) {
    auto modem=usb_.snapshot();
    complete(now,modem);
    if (modem.generation!=lastUsb_) {
      if (lastUsb_ && !modem.enumerated && outstanding_!=Usb::Operation::At) gnss_.disconnected(now);
      lastUsb_=modem.generation;
    }
    commands(now,modem);
    account(now,modem);
    auto* sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip{};
    if (!sta || WiFi.status()!=WL_CONNECTED || esp_netif_get_ip_info(sta,&ip)!=ESP_OK) ip={};
    // The original bound probe cannot promote PPP if its Wi-Fi route is lost.
    if (manualTrial() && manual_ && (!ip.ip.addr || ip.ip.addr!=lastWifiIp_ || !online() ||
        options_.config.mode!=LinkMode::WifiOnly || options_.config.roamingAllowed || configuring_)) {
      manual_=false;stopped_=true;
      status_.test=TestStage::Failed;
      status_.testReason=(!ip.ip.addr || ip.ip.addr!=lastWifiIp_)?Reason::WifiLost:Reason::SettingsRequired;
    }
    if (ip.ip.addr!=lastWifiIp_) {lastWifiIp_=ip.ip.addr;++input_.wifiSession;}
    input_.wifiHasIp=lastWifiIp_!=0;
    input_.manualWifi=manualWifi.load();
    input_.wifiConfigured=options_.hasWifi;
    input_.mode=manualTrial()?LinkMode::WifiOnly:options_.config.mode;
#if PIXOVUE_EC21J_TEST_ONLY
    checkSwitch(now,modem);
    if (runningSwitch() && (!lastWifiIp_ || status_.switchPhase!=Disconnect || needStart_))
      input_.mode=LinkMode::Automatic;
#endif
    input_.lteConfigured=reviewedProfile() && options_.config.configured() && options_.targets[0].host[0];
    input_.configurationGeneration=options_.lteRevision;
    const bool diagnostic=diagnostic_!=Action::None || outstanding_==Usb::Operation::Enumerate ||
      outstanding_==Usb::Operation::Probe || outstanding_==Usb::Operation::Sim;
    input_.automaticLte=modem.pppStarted || needStart_ || (!diagnostic && (!night_->load() || !online()));
    input_.probeEnabled=options_.targets[0].host[0] && (!night_->load() || !online() || manual_ || needStart_ || modem.pppStarted);
    // A build with no approved profile stays usable on Wi-Fi, even after loading LTE-only settings.
    if (!reviewedProfile()) {input_.mode=LinkMode::WifiOnly;input_.probeEnabled=false;}
    if (needStart_ && modem.atReady) input_.lteStage=modem.pppStarted?LteStage::Ppp:LteStage::Registration;
    if (input_.lteStage==LteStage::IpReady && !modem.pppOnline) {
      input_.lteStage=LteStage::Failed;input_.lteFailure=Reason::LteLost;
    }
    consumeReports(now);
    // Only the bound probe uses manualLte. The handover uses the automatic policy.
    input_.manualLte=manual_;
    input_.ltePaused=stopped_ || options_.config.ltePaused || configuring_;
    policy_.setOtaActive(ota_->load() || diagnostic || needStop_);
    // selectRoute closes admission before it waits for the prior owners.
    // The modem cannot start during that wait. Do not charge those seconds to
    // USB enumeration, or turn a slow socket shutdown into a failed dial.
    const bool draining=switching.load() ||
        (installed_.link.route==Route::Wifi && !input_.wifiHasIp);
    const uint8_t owners=(transfers_->load()?1u:0u) | (socketActive.load()?2u:0u) |
                         (ota_->load()?4u:0u);
    input_.deferLteStart=draining && owners;
#if PIXOVUE_EC21J_TEST_ONLY
    if (status_.switchPhase==Disconnect && input_.deferLteStart) {
      status_.switchBlockers|=owners;
      status_.switchDrainMs=now-status_.testAt;
    }
#endif
    auto actions=policy_.update(now,input_);
    const auto next=policy_.snapshot();
#if PIXOVUE_EC21J_TEST_ONLY
    if (runningSwitch()) {
      if (actions.stopLte) {
        const bool restored=status_.switchPhase==Rejoin && next.route==Route::Wifi &&
            next.state==LinkState::Ready && next.wifiVerified && input_.lteStage==LteStage::IpReady &&
            modem.pppOnline && next.lteReason==Reason::None;
        finishSwitch(restored?Returned:Aborted,restored?Reason::None:
                     next.lteReason==Reason::None?Reason::LteLost:next.lteReason);
      } else if (next.route==Route::Lte && next.state==LinkState::Ready &&
                 status_.switchPhase==Disconnect) {
        lteReadyAt_=now;status_.switchPhase=UsingLte;
      }
    }
#endif
    if (actions.connectWifi && !holdWifi()) wifiJoin=true;
    if (actions.stopLte) {
      needStart_=false;needStop_=true;
      if (manual_) {manual_=false;stopped_=true;status_.test=TestStage::Failed;status_.testReason=next.lteReason;}
    }
    if (actions.startLte && !needStop_) {
      needStart_=true;input_.lteSession=actions.lteSession;input_.lteStage=LteStage::Usb;
      input_.lteFailure=Reason::None;dialDue_=now;
    }
    auto* ppp=usb_.netif();
    auto* selected=next.route==Route::Wifi?sta:next.route==Route::Lte?ppp:nullptr;
    const uint32_t dns=resolver(selected);
    auto session=next.route==Route::Wifi?input_.wifiSession:next.route==Route::Lte?input_.lteSession:0;
    const bool routed=selectRoute(next,selected,session,dns);
    if (routed && actions.probe && (online() || actions.probe.route==Route::Wifi))
      submitProbe(actions.probe,actions.probe.route==Route::Wifi?sta:ppp);
    if (manual_) status_.lastStep=status_.test=modem.pppOnline?(!resolver(ppp)?TestStage::Dns:!online()?TestStage::Clock:TestStage::Https)
      :modem.pppStarted?TestStage::Ppp:modem.atReady?TestStage::Sim:TestStage::Usb;
    service(now,modem,routed);
    if (!needStop_ && !modem.pppStarted) configuring_=false;
    status_.mode=input_.mode;
    status_.lteConfigured=input_.lteConfigured;
    status_.link=next;status_.paused=stopped_||options_.config.ltePaused;
    status_.fix=gnss_.fix;status_.state=gnss_.state;status_.elapsed=gnss_.elapsed(now)/1000;
    status_.gnssPolls=gnss_.locationPolls();status_.gnssCme516=gnss_.cme516Count();
    status_.gnssRejects=gnss_.parserRejects();status_.gnssSatellites=gnss_.attemptSatellites();
    status_.gnssHdopHundredths=gnss_.attemptHdopHundredths();
    status_.drops=dropped_.load()+modem.txQueueDrops;
    Transition row{now,epoch.load(),modem.generation,status_.duration,status_.drops,
      uxTaskGetStackHighWaterMark(nullptr),heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
      heap_caps_get_largest_free_block(MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL),next.route,next.state,next.reason,status_.test,status_.result};
    portENTER_CRITICAL(&mux_);
    if (!transitions_ || view_.link.generation!=next.generation || view_.link.state!=next.state ||
        view_.link.reason!=next.reason || view_.test!=status_.test || view_.result!=status_.result ||
        history_[(transitions_-1)%16].usb!=modem.generation)
      history_[transitions_++%16]=row;
    view_=status_;
    portEXIT_CRITICAL(&mux_);
  }
 public:
  std::atomic<bool> manualWifi{false};
#if PIXOVUE_EC21J_TEST_ONLY
  bool holdWifi() const {return holdWifi_.load();}
  void noteApi(){if (holdWifi() && isLte()) ++switchApi_;}
  void noteNtp(){if (holdWifi() && isLte()) ++switchNtp_;}
  uint32_t switchApi() const {return switchApi_.load();}
  uint32_t switchNtp() const {return switchNtp_.load();}
#else
  bool holdWifi() const {return false;}
#endif
  void configure(const Config& config,bool hasWifi,const char* api,const char* ambient,bool authChanged=false) {
    Options next{}; next.config=config;next.hasWifi=hasWifi;
    if (makeProbeTarget(ambient,next.targets[0])) makeProbeTarget(api,next.targets[1]);
    else makeProbeTarget(api,next.targets[0]);
    portENTER_CRITICAL(&mux_);
    next.revision=desired_.revision+1;
    // GNSS and unrelated UI edits must neither restart PPP nor clear a PIN/auth lock.
    const bool reconfigure=authChanged || desired_.config.roamingAllowed!=config.roamingAllowed ||
      std::strcmp(desired_.config.apn(),config.apn())!=0;
    next.lteRevision=desired_.lteRevision+unsigned(reconfigure);
    desired_=next;
    if (config.gnssMode==GnssMode::Off) view_.fix={};
    portEXIT_CRITICAL(&mux_);
  }
  bool begin(std::atomic<bool>& trusted,std::atomic<bool>& night,std::atomic<bool>& ota,
             std::atomic<bool>& cancel,std::atomic<uint32_t>& transfers) {
    clock_=&trusted;night_=&night;ota_=&ota;otaCancel_=&cancel;transfers_=&transfers;
    jobs_=xQueueCreate(1,sizeof(ProbeJob));answers_=xQueueCreate(1,sizeof(ProbeAnswer));
    // Persisting a checkpoint may disable flash cache. Keep this owner stack internal.
    return xTaskCreatePinnedToCore([](void* arg){
      auto& self=*static_cast<Runtime*>(arg);
      self.loadUsage(millis());
      for (;;) {self.tick(millis());vTaskDelay(pdMS_TO_TICKS(200));}
    },"px-link",12288,this,1,&worker_,tskNO_AFFINITY)==pdPASS;
  }
  // Called only from the network owner if the link task could not be allocated.
  // Never touch the USB controller or issue a cellular request on this path.
  bool fallbackWifi() {
    portENTER_CRITICAL(&mux_);
    const bool allowed=manualTrial() || !reviewedProfile() || desired_.config.mode!=LinkMode::LteOnly;
    portEXIT_CRITICAL(&mux_);
    auto* sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip{};
    esp_netif_dns_info_t dns{};
    LinkSnapshot link{};
    if (allowed && sta && WiFi.status()==WL_CONNECTED &&
        esp_netif_get_ip_info(sta,&ip)==ESP_OK && ip.ip.addr) {
      link.route=Route::Wifi;link.state=LinkState::Ready;
      esp_netif_get_dns_info(sta,ESP_NETIF_DNS_MAIN,&dns);
    }
    selectRoute(link,sta,ip.ip.addr,dns.ip.u_addr.ip4.addr);
    return allowed;
  }
  Diagnostics view() {
    portENTER_CRITICAL(&mux_);const auto copy=view_;portEXIT_CRITICAL(&mux_);return copy;
  }
  bool request(Action action) {
    if (!worker_) return false;
    if (action==Action::Pause) {pause_=true;return true;}
    if (action==Action::StopFix) {cancelFix_=true;return true;}
    if (action==Action::Cancel) {cancel_=true;return true;}
    auto none=Action::None;
    if (action_.compare_exchange_strong(none,action)) return true;
    ++dropped_;return false;
  }
  Usb::Snapshot modem() const { return usb_.snapshot(); }
  Usb::Snapshot lastDiagnostic() {
    portENTER_CRITICAL(&mux_);auto result=lastDiagnostic_;portEXIT_CRITICAL(&mux_);return result;
  }
  template<typename Port> void log(Port& port) {
    const auto timings=recovery();
    port.printf("LINK seismic start_ms=%lu subscribed_ms=%ld first_data_ms=%ld reconciled_ms=%ld\n",
      (unsigned long)timings.started,(long)int32_t(timings.elapsed[0]),
      (long)int32_t(timings.elapsed[1]),(long)int32_t(timings.elapsed[2]));
    uint32_t latest;
    portENTER_CRITICAL(&mux_);latest=transitions_;portEXIT_CRITICAL(&mux_);
    for (uint32_t i=latest>16?latest-16:0;i<latest;++i) {
      portENTER_CRITICAL(&mux_);auto r=history_[i%16];portEXIT_CRITICAL(&mux_);
      port.printf("LINK t=%lu gen=%lu usb=%lu route=%s state=%u reason=%u test=%s result=%s ms=%lu drops=%lu stack=%lu heap=%lu dma=%lu\n",
        (unsigned long)r.at,(unsigned long)r.generation,(unsigned long)r.usb,routeName(r.route),unsigned(r.state),unsigned(r.reason),
        stageName(r.test),resultName(r.result),(unsigned long)r.elapsed,(unsigned long)r.drops,(unsigned long)r.stack,(unsigned long)r.heap,(unsigned long)r.dma);
    }
  }
};
} // namespace pixovue::cellular
#endif
