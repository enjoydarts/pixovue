#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_app_desc.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <freertos/idf_additions.h>
#include <mbedtls/sha256.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <new>
#include <memory>
#include <tuple>

#include "AmbientData.hpp"
#include "AmbientEndpoint.hpp"
#include "BoardTransport.hpp"
#include "Chime.hpp"
#include "DevicePlatform.hpp"
#include "Diagnostic.hpp"
#include "DisasterData.hpp"
#include "DisasterRender.hpp"
#include "DmdataTransport.hpp"
#include "DisasterTelegram.hpp"
#include "DisasterSnapshot.hpp"
#include "LiveSeismic.hpp"
#include "DisasterHistory.hpp"
#include "DisasterMap.hpp"
#include "InfraMonitor.hpp"
#include "InfraRender.hpp"
#include "InfraWorldData.hpp"
#include "InternetHealthData.hpp"
#include "InternetHealthRender.hpp"
#include "OtaUpdate.hpp"
#include "DisplayCanvas.hpp"
#include "SettingsStore.hpp"
#include "SceneData.hpp"
#include "SceneRender.hpp"
#include "DailyData.hpp"
#include "DailyRender.hpp"
#include "SmartSettingsControls.hpp"
#include "StatusOverlay.hpp"
#include "TrafficRestrictions.hpp"
#include "Weather.hpp"
#include "WifiSettings.hpp"
#include "generated/Traffic.hpp"
#include "render.hpp"
#include "ResetDiagnostics.hpp"

namespace pixovue {
inline std::string clockText(time_t epoch) {
  if (epoch <= 0) return "—";
  struct tm t{};
  localtime_r(&epoch, &t);
  char text[12];
  strftime(text, sizeof text, "%H:%M", &t);
  return text;
}
inline std::string localDate(time_t epoch) {
  struct tm t{};
  localtime_r(&epoch, &t);
  char text[11];
  strftime(text, sizeof text, "%Y-%m-%d", &t);
  return text;
}
inline std::string marketTimestamp(time_t epoch) {
  auto date = localDate(epoch);
  std::replace(date.begin(), date.end(), '-', '/');
  return date + " " + clockText(epoch);
}
inline std::string forecastDate(const char* date) {
  int32_t numericDate = 0;
  if (!tab5::detail::date(date, numericDate)) return date;
  struct tm local{};
  local.tm_year = numericDate / 10000 - 1900;
  local.tm_mon = numericDate / 100 % 100 - 1;
  local.tm_mday = numericDate % 100;
  local.tm_hour = 12;
  local.tm_isdst = -1;
  mktime(&local);
  constexpr const char* days[] = {"日", "月", "火", "水", "木", "金", "土"};
  return std::to_string(local.tm_mon + 1) + "/" + std::to_string(local.tm_mday) + " " + days[local.tm_wday];
}
inline bool notExpired(int64_t observed, time_t now, int maxSeconds) {
  return observed > 0 && observed <= now && now - observed <= maxSeconds;
}

struct FavoriteChart {
  char ticker[32]{};
  int32_t day = 0;
  std::array<float, 20> series{};
  size_t count = 0;
};
struct SharedData {
  miruba::WeatherData weather{};
  int64_t weatherFetchedAt = 0;
  tab5::Board board{};
  tab5::TrafficSnapshot traffic{};
  tab5::TrafficIncidentSnapshot restrictions{};
  ambient::Indoor indoor{};
  ambient::News news{};
  ambient::Journey journey{};
  std::shared_ptr<const uint8_t> journeyMap;
  size_t journeyMapSize = 0;
  char journeyMapId[37]{};
  ambient::Astronomy astronomy{};
  ambient::Cost cost{};
  miruba::FavoriteSummaryData favorites{};
  std::array<FavoriteChart, 32> charts{};
  const char* status = "設定待ち";
  uint32_t revision = 0;
};

class App {
  static constexpr int kChimeControlMinusX=620, kChimeControlPlusX=880;
  static constexpr int kChimeControlWidth=230, kChimeControlHeight=80;
  static constexpr int kChimeControlY[3]={230,320,410};
  enum class OtaAction : uint8_t { None, Check, Install, Rollback };
  resetdiag::Diagnostics resetDiagnostics_;
  uint32_t resetSampleAt_ = 0;
  miruba::DevicePlatform platform_;
  miruba::ConfigStore configStore_;
  SettingsStore settingsStore_;
  RenderResources renderResources_;
  bool diagnosticOpen_ = false;
  int diagnosticPage_ = 0;
  uint32_t frameMicros_ = 0, frameCount_ = 0, fpsFrom_ = 0, fpsCount_ = 0, lastBenchmark_ = 0,
           lastDiagnosticStats_ = 0;
  float measuredFps_ = 0;
  uint32_t benchmarkPosition_ = 0;
  int lastPhase_ = -1;
  bool lastTrusted_ = false;
  uint64_t lastVisualKey_ = 0, pendingTouchMicros_ = 0;
  uint32_t touchResponseMicros_ = 0;
  Settings settings_{}, draft_{};
  miruba::WifiSettings wifiUi_;
  enum class WifiWork { Idle, Scan, ScanReady, ScanFailed, Join, Joined, JoinFailed };
  std::atomic<WifiWork> wifiWork_{WifiWork::Idle};
  miruba::WifiAccessPoint scanned_[miruba::WifiSettings::MaxNetworks]{};
  unsigned scannedCount_ = 0;
  miruba::WifiCredential pendingWifi_{};
  Controller controller_;
  miruba::DeviceConfig config_{};
  SharedData shared_{};
  ambient::DisasterState disaster_{};
  ambient::WeatherAlerts displayedAlerts_{};
  std::shared_ptr<const ambient::TyphoonSnapshot> typhoons_, displayedTyphoons_;
  std::shared_ptr<const ambient::SeismicSnapshot> seismic_, displayedSeismic_;
  std::shared_ptr<const ambient::LiveSeismic> liveQuake_, liveTsunami_, displayedLiveQuake_, displayedLiveTsunami_;
  std::shared_ptr<const ambient::LiveSeismic> recentQuake_,shownRecentQuake_,localQuake_,shownLocalQuake_;
  bool seismicInterrupt_=false; int seismicTab_=0;
  std::atomic<bool> historyArrival_{false};
  std::atomic<uint32_t> localQuakeNoticeUntil_{0};
  DisasterConfig disasterAudio_{};
  bool tsunamiMuted_=false;

  std::atomic<bool> seismicPending_{false};
  struct SeismicMessage {char type[8]{};uint8_t* body=nullptr;size_t size=0;uint32_t generation=0;};
  QueueHandle_t seismicQueue_=nullptr;
  int disasterTab_=0;
  ambient::Region displayedRegion_{};
  std::shared_ptr<const history::Page> historyPage_,shownHistoryPage_;
  std::shared_ptr<const history::Detail> historyDetail_,shownHistoryDetail_;
  std::shared_ptr<const history::TsunamiPage> tsunamiHistory_,shownTsunamiHistory_;
  unsigned tsunamiHistoryOffset_=0,tsunamiAreaOffset_=0,quakeObservationOffset_=0;
  char tsunamiSelectedCode_[8]{};
  struct HistoryRequest {bool detail=false,tsunami=false;int days=1,minimum=1;bool local=false;char cursor[513]{},id[41]{};};
  HistoryRequest historyRequest_{};std::atomic<uint32_t> historyRequestId_{0};
  uint32_t historyShownRevision_=0,historyRevision_=0;
  std::atomic<bool> historyBusy_{false},historyFailed_{false};
  bool historyMap_=false,historyNew_=false;
  int historyDays_=1,historyMinimum_=1,historyOffset_=0;bool historyLocal_=false;
  std::vector<std::string> historyCursors_{};size_t historyCursorIndex_=0;
  history::Entry selectedHistory_{};
  disaster_map::Viewport quakeViewport_{},tsunamiViewport_{};
  bool quakeViewportReady_=false,tsunamiViewportReady_=false,mapGesture_=false;
  bool weatherMap_=false,typhoonMap_=false;
  float pinchDistance_=0;int mapTouchX_=0,mapTouchY_=0;


  bool disasterDetail_ = false, disasterBanner_ = false, disasterFresh_ = false, recentQuakeBanner_=false, localQuakeBanner_=false;
  int disasterPage_ = 0;
  uint32_t disasterRevision_ = 0, displayedDisasterRevision_ = 0, disasterDetailUntil_ = 0;
  std::atomic<bool> weatherAlertsEnabled_{true}, alertNightPolling_{true}, eewEnabled_{false};
  eew::State eewState_{};
  eew::Preferences eewPrefs_{};
  disaster_render::EewNotice eewNotice_{}, displayedEew_{};
  std::atomic<uint32_t> eewGeneration_{0}, audioGeneration_{0};
  std::atomic<bool> eewConnected_{false};
  bool eewDetail_=false, displayedEewConnected_=false;
  const char* renderedView_="boot";
  uint32_t shownEew_=0;
  struct AudioCommand { uint8_t volume=0; d1001::D1001Chime::Tone tone=d1001::D1001Chime::Tone::Warning; uint32_t generation=0, deadline=0; bool preview=false; char event[41]{}; };
  QueueHandle_t alarmQueue_=nullptr;


  AmbientEndpoint ambientEndpoint_{};
  std::shared_ptr<const infra::Snapshot> infraPublished_{};
  std::shared_ptr<const infra::Detail> infraDetailPublished_{};
  std::shared_ptr<const internet_health::WorldSnapshot> internetHealthPublished_{};
  std::shared_ptr<const internet_health::WorldDetail> internetHealthDetail_{};
  std::shared_ptr<const scenedata::Earth> earthPublished_{};
  std::shared_ptr<const scenedata::AirQuality> airQualityPublished_{};
  std::shared_ptr<const scenedata::SpaceWeather> spaceWeatherPublished_{};
  std::shared_ptr<const dailydata::Railway> railwayPublished_{};
  std::shared_ptr<const dailydata::FuelPrices> fuelPricesPublished_{};
  std::shared_ptr<const dailydata::CostOfLiving> costOfLivingPublished_{};
  std::shared_ptr<const dailydata::OutdoorConditions> outdoorPublished_{};
  daily_render::RailUi dailyRailUi_{};
  daily_render::FuelUi dailyFuelUi_{};
  daily_render::CostUi dailyCostUi_{};
  daily_render::OutdoorUi dailyOutdoorUi_{};
  std::atomic<uint32_t> dailyQueryRevision_{1},dailyRailServerPage_{0};
  scenerender::EarthUi earthUi_{};
  scenerender::AirUi airUi_{};
  scenerender::SpaceUi spaceUi_{};
  std::shared_ptr<const uint8_t> earthImage_{};
  size_t earthImageSize_ = 0;
  char earthImageId_[65]{};
  uint32_t monitorSceneRevision_=0;
  AqiPriority smartAqi_{};
  char smartAqiLocation_[97]{};
  std::array<uint32_t,128> smartEarthSeen_{};
  size_t smartEarthCursor_=0;
  int64_t smartEarthSnapshot_=0, smartEarthEventAt_=0;
  uint32_t smartEarthEvidence_=0, smartEvaluatedAt_=0;
  std::array<uint32_t,4> smartDailyEvidence_{};
  std::array<uint32_t,2> smartDailyPendingEvidence_{};
  std::array<int64_t,2> smartDailyPendingAt_{};
  int64_t smartOutdoorObservedAt_=0;
  uint8_t smartOutdoorHighCount_=0,smartOutdoorLowCount_=0;
  bool smartOutdoorExtremeActive_=false;
  std::array<uint32_t,64> smartTransitSeen_{};
  size_t smartTransitSeenCursor_=0;
  bool smartTransitBaselineReady_=false;
  uint32_t smartTransitPendingNationalEvidence_=0;
  int64_t smartTransitPendingNationalAt_=0;
  SmartRotationInput smartCachedInput_{};
  std::atomic<uint32_t> internetHealthDetailRetryAt_{0};
  uint8_t internetHealthDetailFailures_=0;
  char internetHealthCountry_[3]="JP";
  bool internetHealthIpv6_=false;
  size_t internetHealthRoot_=0;
  uint32_t internetHealthRevision_=0,internetHealthDrawn_=0;
  uint64_t internetHealthStaleKey_=0;
  std::atomic<int> internetHealthHttp_{0};
  std::atomic<bool> internetHealthDecoded_{false};
  infra::View infraView_=infra::View::Services;
  infra::View infraPreviousView_=infra::View::Services;
  std::atomic<size_t> infraOffset_{0};
  size_t infraAwsOffset_=0,infraAutoPage_=0,infraWorldOffset_=0;
  uint32_t infraWorldPageAt_=0;
  char infraSelectedId_[192]{},infraCountry_[4]{},infraDetailCursor_[128]{};
  bool infraDetailReady_=false,infraDetailFailed_=false;
  uint32_t infraDetailRequest_=0,infraDetailRetryAt_=0;
  uint32_t infraRevision_=0,infraDrawnRevision_=0,infraFreshnessAt_=0;
  std::atomic<int> infraHttp_{0};
  std::atomic<unsigned> infraGateWaits_{0};
  uint32_t infraLastGood_=0,infraNoticeUntil_=0;char infraNotice_[96]{};bool infraBaseline_=false;
  struct LogoCacheEntry {char hash[65]{};std::shared_ptr<const uint8_t> bytes;size_t size=0;uint32_t retryAt=0;};
  static constexpr size_t kInfraLogoCache=infra::kServices;
  LogoCacheEntry infraLogos_[kInfraLogoCache]{};
  unsigned infraLogoDownloads_=0;
  std::atomic<uint32_t> ambientGeneration_{1}, ambientEnabledMask_{0};
  std::atomic<bool> ambientAuthBlocked_{false}, chimeFailed_{false};
  std::atomic<bool> chimeEnabled_{false};
  std::atomic<uint32_t> customWarningSamples_{0}, customWarningPlays_{0};
  QueueHandle_t chimeQueue_ = nullptr;
  char lastNewsId_[96]{};
  char newsSeen_[10][96]{};
  unsigned newsSeenCount_ = 0;
  SemaphoreHandle_t lock_ = nullptr;
  std::atomic<uint32_t> apiRequestsInFlight_{0};
  std::atomic<bool> otaBusy_{false}, otaCancelRequested_{false};
  std::atomic<bool> otaInstallScreen_{false}, otaScreenReady_{false};
  bool otaScreenDrawn_ = false;
  uint32_t otaScreenAt_ = 0;
  unsigned otaScreenPercent_ = 0;
  ota::Stage otaScreenStage_ = ota::Stage::Checking;
  SemaphoreHandle_t apiMutex_ = nullptr;
  std::atomic<bool> eewApiPriority_{false};
  std::atomic<int> eewTicketStatus_{0}, eewReasonCode_{0};
  std::atomic<miruba::FetchError> eewTicketError_{miruba::FetchError::None};
  std::atomic<OtaAction> otaAction_{OtaAction::None};
  ota::Offer otaOffer_{};
  ota::Progress otaProgress_{};
  ota::Status otaStatus_ = ota::Status::NoUpdate;
  bool otaOfferValid_ = false, otaConfirmOpen_ = false, otaRollbackConfirmOpen_ = false;
  char otaPreviousVersion_[32]{};
  std::atomic<uint32_t> otaRestartAt_{0};
  uint32_t otaBootVerifyAt_ = 0;
  uint16_t otaBootStableTicks_ = 0;
  bool otaBootVerificationPending_ = false, otaBootVerified_ = false, otaRollbackReady_ = false;
  std::atomic<bool> trusted_{false};
  std::atomic<bool> night_{true};
  std::atomic<bool> nightSchedule_{true};
  std::atomic<bool> trafficEnabled_{false};
  std::atomic<int> trafficIncidentsHttp_{0};
  std::atomic<uint32_t> trafficRetryDeadlineMs_{0};
  std::atomic<bool> trafficRateLimited_{false};
  std::atomic<uint32_t> generation_{1};
  std::atomic<uint32_t> networkStackFree_{0};
  std::atomic<int> wifiBars_{0};
  StatusOverlayState deviceStatus_{}, drawnDeviceStatus_{};
  bool deviceStatusDrawn_ = false;
  uint32_t deviceWifiAt_ = 0, deviceBatteryAt_ = 0;
  int64_t deviceClockMinute_ = -1;
  bool ready_ = false, settingsOpen_ = false, touchDown_ = false, dirty_ = true;
  bool touchCancelled_ = false;
  int touchTravel_ = 0;
  bool clockTapCandidate_ = false;
  SceneId clockTapScene_ = SceneId::Clock;
  uint32_t clockTapAt_ = 0;
  int clockTapX_ = 0, clockTapY_ = 0;
  bool clockTapPaused_ = false;
  uint32_t downAt_ = 0, editAt_ = 0, lastFrame_ = 0, lastRevision_ = 0, serialAt_ = 0;
  uint32_t transitionAt_ = 0;
  int64_t lastSolarBucket_ = -1;
  bool transitionActive_ = false;
  int downX_ = 0, downY_ = 0, lastBrightness_ = -1, marketIndex_ = -1, settingsPage_ = 0, lastMinute_ = -1;
  SceneId lastScene_ = SceneId::Night;
  bool available_[kSceneCount]{};
  char serialLine_[2049]{};
  size_t serialSize_ = 0;
  bool overflow_ = false;
  const char* editNotice_ = "";
  inline static App* active_ = nullptr;

  miruba::FetchResult fetchApiGated(const miruba::DeviceConfig& config, const char* path,
                                    esp_http_client_method_t method, uint8_t* buffer, size_t capacity,
                                    int timeoutMs = 5000,
                                    miruba::transport::ContentMode contentMode = miruba::transport::ContentMode::Json,
                                    char* observedAt = nullptr, bool eewPriority = false) {
    if (!apiMutex_ || (!eewPriority && eewApiPriority_.load())) return {};
    if (otaBusy_.load()) return {};
    if (xSemaphoreTake(apiMutex_, pdMS_TO_TICKS(15000)) != pdTRUE) return {};
    if ((!eewPriority && eewApiPriority_.load()) || otaBusy_.load()) { xSemaphoreGive(apiMutex_); return {}; }
    apiRequestsInFlight_.fetch_add(1);
    if (otaBusy_.load()) {
      apiRequestsInFlight_.fetch_sub(1);
      xSemaphoreGive(apiMutex_);
      return {};
    }
    const auto result = miruba::fetchApi(config, path, method, buffer, capacity, timeoutMs, contentMode, observedAt);
    apiRequestsInFlight_.fetch_sub(1);
    xSemaphoreGive(apiMutex_);
    return result;
  }

  static void otaProgressCallback(const ota::Progress& progress, void* context) {
    auto& app = *static_cast<App*>(context);
    if (!app.lock_) return;
    xSemaphoreTake(app.lock_, portMAX_DELAY);
    const auto percent = [](const ota::Progress& value) {
      return value.total ? static_cast<uint32_t>(static_cast<uint64_t>(value.received) * 100 / value.total) : 0u;
    };
    const bool changed = progress.stage != app.otaProgress_.stage ||
                         progress.status != app.otaProgress_.status ||
                         percent(progress) != percent(app.otaProgress_);
    app.otaProgress_ = progress;
    if (changed && !app.otaInstallScreen_.load()) ++app.shared_.revision;
    xSemaphoreGive(app.lock_);
  }

  static const char* otaStatusText(ota::Status status) {
    switch (status) {
      case ota::Status::Available: return "更新があります";
      case ota::Status::NoUpdate: return "最新版です";
      case ota::Status::RebootRequired: return "検証済み。再起動します";
      case ota::Status::BootConfirmed: return "起動確認済み";
      case ota::Status::BootNotReady: return "起動確認が終わっていません";
      case ota::Status::NoPendingVerification: return "起動確認は不要です";
      case ota::Status::RollbackUnavailable: return "戻せる版がありません";
      case ota::Status::NetworkError: return "通信できません";
      case ota::Status::InvalidManifest: return "更新情報を検証できません";
      case ota::Status::UnsupportedTarget: return "この機種は対象外です";
      case ota::Status::InvalidProfile: return "画面構成が一致しません";
      case ota::Status::SizeMismatch: return "配布サイズが一致しません";
      case ota::Status::HashMismatch: return "検証に失敗しました";
      case ota::Status::UpdateError: return "更新できません";
      case ota::Status::Cancelled: return "更新をキャンセルしました";
    }
    return "状態不明";
  }

  static const char* otaStageText(ota::Stage stage) {
    switch (stage) {
      case ota::Stage::Checking: return "更新情報を確認中";
      case ota::Stage::Downloading: return "ダウンロード中";
      case ota::Stage::Verifying: return "イメージを検証中";
      case ota::Stage::Installing: return "インストール中";
      case ota::Stage::Complete: return "完了";
      case ota::Stage::Failed: return "失敗";
      case ota::Stage::Cancelled: return "キャンセル";
    }
    return "待機中";
  }

  bool queueOtaAction(OtaAction action) {
    if (otaBusy_.load() || otaAction_.load() != OtaAction::None || otaRestartAt_.load()) return false;
    if ((action == OtaAction::Check || action == OtaAction::Install) && !ota::updateReady()) return false;
    otaAction_ = action;
    if (lock_) {
      xSemaphoreTake(lock_, portMAX_DELAY);
      ++shared_.revision;
      xSemaphoreGive(lock_);
    }
    return true;
  }

  void otaSetResult(ota::Status status, bool clearOffer = false) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    otaStatus_ = status;
    if (clearOffer) {
      otaOffer_ = ota::Offer{};
      otaOfferValid_ = false;
    }
    ++shared_.revision;
    xSemaphoreGive(lock_);
  }

  void processOtaRequest() {
    const OtaAction action = otaAction_.exchange(OtaAction::None);
    if (action == OtaAction::None) return;
    if ((action == OtaAction::Check || action == OtaAction::Install) && !ota::updateReady()) {
      otaSetResult(ota::Status::UpdateError, true);
      return;
    }

    otaBusy_ = true;
    const uint32_t waitStarted = millis();
    while (apiRequestsInFlight_.load() != 0 && millis() - waitStarted < 30000) {
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (apiRequestsInFlight_.load() != 0) {
      otaBusy_ = false;
      otaSetResult(ota::Status::UpdateError);
      return;
    }
    ota::Status result = ota::Status::UpdateError;
    if (action == OtaAction::Check) {
      ota::Offer offered{};
      result = ota::checkRelease(platform_.colorBits() == 24, offered, otaProgressCallback, this);
      xSemaphoreTake(lock_, portMAX_DELAY);
      otaStatus_ = result;
      otaOfferValid_ = result == ota::Status::Available;
      otaOffer_ = (otaOfferValid_ || result == ota::Status::NoUpdate) ? offered : ota::Offer{};
      otaConfirmOpen_ = false;
      ++shared_.revision;
      xSemaphoreGive(lock_);
    } else if (action == OtaAction::Install) {
      ota::Offer offer{};
      bool available = false;
      xSemaphoreTake(lock_, portMAX_DELAY);
      available = otaOfferValid_;
      if (available) offer = otaOffer_;
      xSemaphoreGive(lock_);
      if (available) {
        otaCancelRequested_ = false;
        xSemaphoreTake(lock_, portMAX_DELAY);
        otaProgress_ = {ota::Stage::Checking, 0, offer.size, ota::Status::Available};
        xSemaphoreGive(lock_);
        otaScreenReady_ = false;
        otaInstallScreen_ = true;
        const uint32_t screenWait = millis();
        while (!otaScreenReady_.load() && millis() - screenWait < 2000) vTaskDelay(pdMS_TO_TICKS(20));
        result = ota::install(offer, platform_.colorBits() == 24, otaProgressCallback, this, &otaCancelRequested_);
        otaSetResult(result);
      } else {
        result = ota::Status::InvalidManifest;
        otaSetResult(result, true);
      }
    } else if (action == OtaAction::Rollback) {
      result = ota::selectPreviousForRollback();
      otaSetResult(result);
    }
    if (result == ota::Status::RebootRequired) otaRestartAt_ = millis() + 1500;
    else { otaInstallScreen_ = false; otaBusy_ = false; }
  }

  static void onTime(struct timeval*) {
    if (active_) active_->trusted_ = true;
  }
  static void task(void* context) {
    static_cast<App*>(context)->network();
    vTaskDelete(nullptr);
  }
  static void ambientTask(void* context) {
    static_cast<App*>(context)->ambientNetwork();
    vTaskDelete(nullptr);
  }
  static void historyTask(void* context){static_cast<App*>(context)->historyNetwork();vTaskDeleteWithCaps(nullptr);}
  static void disasterTask(void* context) {
    static_cast<App*>(context)->disasterNetwork();
    vTaskDelete(nullptr);
  }
  static void eewTask(void* context) {
    static_cast<App*>(context)->eewNetwork();
    vTaskDelete(nullptr);
  }
  bool audioAllowed(const AudioCommand& cmd) {
    if(!trusted_||cmd.generation!=audioGeneration_)return false;
    if(cmd.preview)return true;
    if(!eewEnabled_||!cmd.event[0])return false;
    bool active=false;
    xSemaphoreTake(lock_,portMAX_DELAY);
    if(d1001::D1001Chime::tsunami(cmd.tone)){
      const int minimum=cmd.tone==d1001::D1001Chime::Tone::TsunamiWarning?2:1;
      const bool enabled=minimum==2?disasterAudio_.tsunamiWarningSound:disasterAudio_.tsunamiAdvisorySound;
      if(enabled&&!tsunamiMuted_&&liveTsunami_)for(size_t i=0;i<liveTsunami_->areaCount;++i){
        const auto& area=liveTsunami_->areas[i];
        if(!strcmp(area.id,cmd.event)&&ambient::tsunamiSeverity(area)>=minimum&&(minimum==2||area.local)){active=true;break;}
      }
      xSemaphoreGive(lock_);return active;
    }
    for(const auto& event:eewState_.events)if(event.used&&event.id==cmd.event){
      const bool warning=cmd.tone==d1001::D1001Chime::Tone::Warning;
      const auto& version=warning?event.warning:event.forecast;
      active=version.active&&!version.muted&&(warning||!event.warning.active);break;
    }
    xSemaphoreGive(lock_);
    return active;
  }
  static void chimeTask(void* context) {
    auto& app = *static_cast<App*>(context);
    using Player=d1001::D1001Chime;
    Player player;
    if (player.customWarningAvailable()) app.customWarningSamples_ = player.customWarningSamples();
    std::vector<AudioCommand> pending;
    auto priority=[](const AudioCommand& c){return Player::priority(c.tone,c.preview);};
    auto collect=[&](){
      AudioCommand next{};
      while(app.alarmQueue_&&xQueueReceive(app.alarmQueue_,&next,0)==pdTRUE)pending.push_back(next);
      pending.erase(std::remove_if(pending.begin(),pending.end(),[&](const AudioCommand& c){
        return !c.volume||static_cast<int32_t>(millis()-c.deadline)>=0||!app.audioAllowed(c);
      }),pending.end());
      std::stable_sort(pending.begin(),pending.end(),[&](const AudioCommand& a,const AudioCommand& b){return priority(a)>priority(b);});
      if(pending.size()>6)pending.resize(6);
    };
    for (;;) {
      collect();
      if(!pending.empty()){
        AudioCommand alarm=pending.front();pending.erase(pending.begin());
        const bool played=player.begin()&&player.play(alarm.volume,alarm.tone,[&](){
          if(!app.audioAllowed(alarm))return false;
          collect();
          return pending.empty()||priority(pending.front())<=priority(alarm);
        });
        if(!played)app.chimeFailed_=true;
        if (alarm.tone == Player::Tone::Warning) {
          app.customWarningSamples_ = player.customWarningAvailable() ? player.customWarningSamples() : 0;
          if (played && player.lastWarningWasCustom()) ++app.customWarningPlays_;
        }
        continue;
      }
      uint8_t volume=0;
      if(xQueueReceive(app.chimeQueue_,&volume,pdMS_TO_TICKS(20))!=pdTRUE)continue;
      if(!app.chimeEnabled_||!app.trusted_||app.nightSchedule_||!volume)continue;
      if(!player.begin()||!player.play(volume,Player::Tone::Chime,[&](){collect();return pending.empty();}))app.chimeFailed_=true;
    }
  }
  void refreshSceneSettings() {
    uint32_t mask = 0;
    for (const auto& e : settings_.rotation)
      if (e.enabled) mask |= 1u << static_cast<unsigned>(e.id);
    ambientEnabledMask_ = mask;
    trafficEnabled_ = enabled(SceneId::Traffic);
    chimeEnabled_ = settings_.chime.enabled;
    weatherAlertsEnabled_ = settings_.disaster.weatherAlertsEnabled;
    alertNightPolling_ = settings_.disaster.alertNightPolling;
    eewEnabled_ = settings_.disaster.eewEnabled;
    if (lock_) xSemaphoreTake(lock_, portMAX_DELAY);
    const auto& d = settings_.disaster;
    disasterAudio_=d;
    eewPrefs_.warning=d.warningSound; eewPrefs_.forecast=d.forecastSound;
    eewPrefs_.nightWarning=d.nightWarning; eewPrefs_.nightForecast=d.nightForecast; eewPrefs_.nationwideWarning=d.nationwideWarning;
    eewPrefs_.warningDay=d.warningDay; eewPrefs_.warningNight=d.warningNight; eewPrefs_.forecastDay=d.forecastDay; eewPrefs_.forecastNight=d.forecastNight;
    eewPrefs_.forecastThreshold=d.forecastThreshold;
    if (!eewEnabled_) { eewState_.clear(); eewNotice_={}; ++eewGeneration_; ++audioGeneration_; }
    if (lock_) xSemaphoreGive(lock_);
    if (lock_ && !weatherAlertsEnabled_) {
      xSemaphoreTake(lock_, portMAX_DELAY);
      disaster_.~DisasterState(); new (&disaster_) ambient::DisasterState{};
      typhoons_.reset();
      ++disasterRevision_;
      xSemaphoreGive(lock_);
      disasterDetail_ = false;
    }
  }
  void refreshDeviceStatus(uint32_t now, time_t epoch, SceneId scene, bool ui) {
    if (!deviceWifiAt_ || now - deviceWifiAt_ >= 1000) {
      deviceStatus_.wifiConnected = WiFi.status() == WL_CONNECTED;
      deviceStatus_.wifiBars = deviceStatus_.wifiConnected ? wifiBars_.load() : 0;
      deviceWifiAt_ = now;
    }
    if (!deviceBatteryAt_ || now - deviceBatteryAt_ >= 15000) {
      const auto battery = platform_.battery();
      deviceStatus_.batteryPercent = battery.percent;
      deviceStatus_.charging = battery.charging;
      deviceBatteryAt_ = now;
    }
    deviceStatus_.showTime = ui || (scene != SceneId::Clock && scene != SceneId::Night);
    deviceStatus_.dim = controller_.night();
    if (!deviceStatus_.showTime) deviceStatus_.time.clear();
    else if (!trusted_) {
      deviceStatus_.time = "--:--";
      deviceClockMinute_ = -1;
    } else if (deviceStatus_.time.empty() || deviceClockMinute_ != epoch / 60) {
      deviceStatus_.time = clockText(epoch);
      deviceClockMinute_ = epoch / 60;
    }
  }
  void status(const char* text) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (shared_.status != text) {
      shared_.status = text;
      ++shared_.revision;
    }
    xSemaphoreGive(lock_);
  }
  template <typename T>
  void publish(T SharedData::* target, const T& data, uint32_t gen) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (generation_.load() == gen) {
      shared_.*target = data;
      ++shared_.revision;
    }
    xSemaphoreGive(lock_);
  }
  bool publishBoard(const tab5::Board& candidate, uint32_t generation, time_t now) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    const bool accepted =
        generation_.load() == generation && tab5::acceptsBoard(shared_.board, candidate, now);
    if (accepted) {
      shared_.board = candidate;
      ++shared_.revision;
    }
    xSemaphoreGive(lock_);
    return accepted;
  }
  bool publishWeather(const uint8_t* body, size_t length, uint32_t generation, uint32_t mask) {
    ambient::Weather candidate{};
    if (!ambient::decode(body, length, time(nullptr), candidate)) return false;
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & mask)) {
      shared_.weather = candidate.data;
      shared_.weatherFetchedAt = candidate.meta.available ? candidate.meta.fetchedAt : 0;
      ++shared_.revision;
    }
    xSemaphoreGive(lock_);
    return candidate.meta.available && !candidate.meta.stale;
  }
  bool decodeNearbyTraffic(const uint8_t* body, size_t length, uint32_t generation, uint32_t mask, uint32_t& interval) {
    auto* storage = heap_caps_malloc(sizeof(tab5::TrafficIncidentSnapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!storage) return false;
    auto& data = *new (storage) tab5::TrafficIncidentSnapshot{};
    const auto now = time(nullptr);
    const bool decoded = tab5::decodeTrafficIncidents(reinterpret_cast<const char*>(body), length, data, true) &&
        traffic::displayableNearby(data, now);
    if (decoded) {
      int64_t next = 0;
      if (tab5::detail::timestamp(data.common.nextFetchAt, next) && next > now && next - now < 86400)
        interval = std::max<uint32_t>(interval, static_cast<uint32_t>(next - now) * 1000u);
      xSemaphoreTake(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & mask)) {
        shared_.restrictions = data;
        ++shared_.revision;
      }
      xSemaphoreGive(lock_);
    }
    data.~TrafficIncidentSnapshot();
    heap_caps_free(storage);
    return decoded;
  }
  static uint32_t backoff(const miruba::FetchResult& result, uint32_t& failures, uint32_t normal) {
    return retryDelayMs(result.status == 200 && result.error == miruba::FetchError::None, result.status,
                        result.retryAfter, failures, normal, esp_random());
  }
  void network() {
    auto* response = static_cast<uint8_t*>(heap_caps_malloc(32768, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!response) {
      status("PSRAM不足");
      return;
    }
    auto* boardStorage = heap_caps_malloc(sizeof(tab5::Board), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!boardStorage) {
      heap_caps_free(response);
      status("市場データ用PSRAM不足");
      return;
    }
    auto& boardScratch = *new (boardStorage) tab5::Board{};
    WiFi.mode(WIFI_STA);
    uint32_t gen = 0, boardAt = 0, bf = 0;
    uint32_t favoritesAt = 0, chartAt = 0, ff = 0, cf = 0;
    uint32_t signalAt = 0;
    unsigned chartIndex = 0;
    unsigned wifiIndex = 0;
    uint32_t reconnectAt = 0, reconnectDelay = 5000;
    bool ntpStarted = false, authBlocked = false, liveConfirmed = false;
    uint32_t apiNotBefore = 0;
    miruba::DeviceConfig cfg{};
    for (;;) {
      networkStackFree_ = uxTaskGetStackHighWaterMark(nullptr);
      const uint32_t now = millis();
      const auto current = generation_.load();
      const auto work = wifiWork_.load();
      if (work == WifiWork::Scan) {
        scannedCount_ = 0;
        int result = WiFi.scanNetworks(false, true);
        for (int i = 0; i < result && i <= UINT8_MAX && scannedCount_ < miruba::WifiSettings::MaxNetworks;
             ++i) {
          const String ssid = WiFi.SSID(i);
          if (!ssid.length() || ssid.length() > 32) continue;
          bool duplicate = false;
          for (unsigned j = 0; j < scannedCount_; ++j)
            if (!strcmp(scanned_[j].ssid, ssid.c_str())) duplicate = true;
          if (duplicate) continue;
          auto& entry = scanned_[scannedCount_++];
          entry = {};
          strlcpy(entry.ssid, ssid.c_str(), sizeof entry.ssid);
          entry.rssi = WiFi.RSSI(i);
          auto mode = WiFi.encryptionType(i);
          entry.supported = mode == WIFI_AUTH_WPA2_PSK || mode == WIFI_AUTH_WPA_WPA2_PSK ||
                            mode == WIFI_AUTH_WPA3_PSK || mode == WIFI_AUTH_WPA2_WPA3_PSK;
        }
        WiFi.scanDelete();
        std::sort(scanned_, scanned_ + scannedCount_,
                  [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
        wifiWork_ = result < 0 ? WifiWork::ScanFailed : WifiWork::ScanReady;
        continue;
      }
      if (work == WifiWork::Join) {
        WiFi.disconnect(false, false);
        WiFi.begin(pendingWifi_.ssid, pendingWifi_.password);
        const uint32_t started = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - started < 15000u) vTaskDelay(pdMS_TO_TICKS(100));
        wifiWork_ = WiFi.status() == WL_CONNECTED ? WifiWork::Joined : WifiWork::JoinFailed;
        continue;
      }
      if (work != WifiWork::Idle) {
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      if (gen != current) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        cfg = config_;
        xSemaphoreGive(lock_);
        gen = current;
        WiFi.disconnect(false, false);
        wifiBars_ = 0;
        signalAt = now;
        wifiIndex = 0;
        reconnectAt = now;
        reconnectDelay = 5000;
        boardAt = favoritesAt = chartAt = now;
        chartIndex = 0;
        ff = cf = bf = 0;
        authBlocked = false;
        ntpStarted = false;
        liveConfirmed = false;
        apiNotBefore = now;
      }
      if (!cfg.wifiCount) {
        status("USBでWi-Fiを設定");
        vTaskDelay(pdMS_TO_TICKS(250));
        continue;
      }
      if (WiFi.status() != WL_CONNECTED) {
        wifiBars_ = 0;
        signalAt = now;
        status("Wi-Fi接続中");
        if (static_cast<int32_t>(now - reconnectAt) >= 0) {
          const auto& wifi = cfg.wifi[wifiIndex++ % cfg.wifiCount];
          WiFi.disconnect(false, false);
          WiFi.begin(wifi.ssid, wifi.password);
          reconnectAt = now + 15000u + reconnectDelay;
          reconnectDelay = std::min<uint32_t>(300000, reconnectDelay * 2);
        }
        vTaskDelay(pdMS_TO_TICKS(250));
        continue;
      }
      reconnectDelay = 5000;
      if (static_cast<int32_t>(now - signalAt) >= 0) {
        wifiBars_ = wifiSignalBars(WiFi.RSSI());
        signalAt = now + 15000;
      }
      if (!ntpStarted) {
        configTzTime("JST-9", "pool.ntp.org", "time.google.com");
        ntpStarted = true;
      }
      if (!trusted_) {
        status("時刻同期中");
        vTaskDelay(pdMS_TO_TICKS(250));
        continue;
      }
      if (!cfg.token[0] || !cfg.origin[0]) {
        status("API未登録");
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
      if (authBlocked) {
        status("端末認証を確認");
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
      if (night_ || static_cast<int32_t>(now - apiNotBefore) < 0) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
      auto fetch = [&](const char* path, int timeout = 18000) {
        auto r = fetchApiGated(cfg, path, HTTP_METHOD_GET, response, 32768, timeout);
        if (r.status == 401) authBlocked = true;
        if (r.status == 429) apiNotBefore = millis() + std::max<uint32_t>(30000, r.retryAfter * 1000u);
        return r;
      };
      if (static_cast<int32_t>(now - boardAt) >= 0) {
        auto result = fetch("/v1/board");
        auto& board = boardScratch;
        uint32_t poll = 300000;
        if (result.status == 200 && result.error == miruba::FetchError::None) {
          if (tab5::decodeBoardInto(reinterpret_cast<char*>(response), result.length, board) &&
              board.generatedAt <= time(nullptr)) {
            liveConfirmed = !board.replay;
            if (liveConfirmed) {
              if (!publishBoard(board, gen, time(nullptr))) result.error = miruba::FetchError::Protocol;
              poll = std::max<uint32_t>(300000, board.pollSeconds * 1000u);
            } else {
              xSemaphoreTake(lock_, portMAX_DELAY);
              if (generation_.load() == gen) {
                shared_.board.~Board();
                new (&shared_.board) tab5::Board{};
                shared_.favorites = {};
                shared_.charts.fill(FavoriteChart{});
                ++shared_.revision;
              }
              xSemaphoreGive(lock_);
              result.error = miruba::FetchError::Protocol;
            }
          } else
            result.error = miruba::FetchError::Protocol;
        }
        boardAt = millis() + backoff(result, bf, poll);
        status(bf ? "市場取得失敗" : "オンライン");
      } else if (liveConfirmed && static_cast<int32_t>(now - favoritesAt) >= 0) {
        auto result = fetch("/v1/favorites/summary");
        miruba::FavoriteSummaryData summary{};
        miruba::FavoritesData favorites{};
        if (result.status == 200 && result.error == miruba::FetchError::None) {
          if (miruba::parseFavoriteSummary(reinterpret_cast<char*>(response), result.length, summary,
                                           favorites)) {
            xSemaphoreTake(lock_, portMAX_DELAY);
            if (generation_.load() == gen) {
              for (unsigned i = 0; i < shared_.charts.size(); ++i)
                if (i >= summary.count || strcmp(shared_.charts[i].ticker, summary.items[i].ticker) ||
                    shared_.charts[i].day != summary.items[i].day)
                  shared_.charts[i] = {};
              shared_.favorites = summary;
              ++shared_.revision;
            }
            xSemaphoreGive(lock_);
            chartIndex = 0;
            chartAt = millis() + 15000;
          } else
            result.error = miruba::FetchError::Protocol;
        }
        favoritesAt = millis() + backoff(result, ff, 600000);
      } else if (liveConfirmed && static_cast<int32_t>(now - chartAt) >= 0) {
        char ticker[32]{};
        xSemaphoreTake(lock_, portMAX_DELAY);
        if (chartIndex < shared_.favorites.count)
          strlcpy(ticker, shared_.favorites.items[chartIndex].ticker, sizeof ticker);
        xSemaphoreGive(lock_);
        if (ticker[0]) {
          char path[64];
          snprintf(path, sizeof path, "/v1/favorites/%s", ticker);
          auto result = fetch(path);
          tab5::Quote quote{};
          char name[64]{};
          if (result.status == 200 && result.error == miruba::FetchError::None) {
            if (miruba::parseFavoriteQuote(reinterpret_cast<char*>(response), result.length, ticker, false,
                                           time(nullptr), name, sizeof name, quote)) {
              FavoriteChart chart;
              strlcpy(chart.ticker, ticker, sizeof chart.ticker);
              chart.day = quote.day;
              const unsigned first = quote.seriesCount > 20 ? quote.seriesCount - 20 : 0;
              for (unsigned i = first; i < quote.seriesCount; ++i)
                chart.series[chart.count++] = quote.series[i].close / 10000.f;
              xSemaphoreTake(lock_, portMAX_DELAY);
              if (generation_.load() == gen && chartIndex < shared_.favorites.count &&
                  !strcmp(shared_.favorites.items[chartIndex].ticker, ticker) &&
                  shared_.favorites.items[chartIndex].day == chart.day) {
                shared_.charts[chartIndex] = chart;
                ++shared_.revision;
              }
              xSemaphoreGive(lock_);
            } else
              result.error = miruba::FetchError::Protocol;
          }
          ++chartIndex;
          chartAt = millis() + backoff(result, cf, 15000);
        } else
          chartAt = favoritesAt;
      }
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
  template <typename T>
  bool decodeAmbient(const uint8_t* body, size_t length, T SharedData::* field, uint32_t generation, uint32_t bit) {
    auto* storage = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!storage) return false;
    auto& value = *new (storage) T{};
    const bool decoded = ambient::decode(body, length, time(nullptr), value);
    if (decoded) {
      xSemaphoreTake(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & bit)) {
        shared_.*field = value;
        ++shared_.revision;
      }
      xSemaphoreGive(lock_);
    }
    value.~T();
    heap_caps_free(storage);
    return decoded;
  }
  template <typename T>
  bool decodeScene(const uint8_t* body, size_t length, std::shared_ptr<const T> App::* field,
                   uint32_t generation, uint32_t bit) {
    auto value = disasterStorage<T>();
    const time_t now = time(nullptr);
    if (!value || now <= 0 || !scenedata::decode(body, length, static_cast<int64_t>(now), *value)) return false;
    xSemaphoreTake(lock_, portMAX_DELAY);
    const auto& prior = this->*field;
    const bool preserveGoodData = !value->meta.available && prior && prior->meta.available;
    if (!preserveGoodData && ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & bit) &&
        (!prior || value->meta.fetchedAt >= prior->meta.fetchedAt)) {
      this->*field = value;
      ++monitorSceneRevision_;
      ++shared_.revision;
    }
    xSemaphoreGive(lock_);
    return true;
  }
  template <typename T>
  bool decodeDaily(const uint8_t* body,size_t length,std::shared_ptr<const T> App::* field,uint32_t generation,uint32_t bit,uint32_t queryRevision){
    if(length>30000)return false;
    auto value=disasterStorage<T>();const int64_t now=time(nullptr);
    if(!value||now<=0||!dailydata::decode(body,length,now,*value))return false;
    xSemaphoreTake(lock_,portMAX_DELAY);
    const auto& prior=this->*field;
    const bool wasUsable=prior&&prior->meta.status!=dailydata::Status::Unavailable&&prior->meta.fetchedAt;
    const bool nextUsable=value->meta.status!=dailydata::Status::Unavailable&&value->meta.fetchedAt;
    const bool keepPrior=wasUsable&&!nextUsable;
    if(!keepPrior&&ambientGeneration_.load()==generation&&dailyQueryRevision_.load()==queryRevision&&(ambientEnabledMask_.load()&bit)&&
       (!prior||value->meta.fetchedAt>=prior->meta.fetchedAt)){
      this->*field=value;++monitorSceneRevision_;++shared_.revision;
    }
    xSemaphoreGive(lock_);return true;
  }
  uint32_t refreshEarthImage(const AmbientEndpoint& endpoint, uint32_t generation,
                             const std::shared_ptr<const scenedata::Earth>& snapshot, uint32_t& failures) {
    if (!snapshot || !snapshot->satellite.available || !snapshot->satellite.assetId[0]) {
      failures = 0;
      return 60000;
    }
    const char* id = snapshot->satellite.assetId;
    for (size_t i = 0; i < 64; ++i)
      if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f'))) return 300000;
    if (std::strlen(id) != 64) return 300000;
    xSemaphoreTake(lock_, portMAX_DELAY);
    const bool cached = earthImage_ && !std::strcmp(earthImageId_, id);
    xSemaphoreGive(lock_);
    if (cached) {
      failures = 0;
      return 300000;
    }
    constexpr size_t capacity = miruba::transport::maxJourneyMapBytes;
    auto* png = static_cast<uint8_t*>(heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!png) return 60000;
    char path[112]{};
    snprintf(path, sizeof(path), "/v1/pixovue/earth/assets/%s.png", id);
    auto result = fetchApiGated(endpoint.transportConfig(), path, HTTP_METHOD_GET, png, capacity, 18000,
                                miruba::transport::ContentMode::JourneyMapPng);
    if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
    const bool decoded = result.status == 200 && result.error == miruba::FetchError::None &&
                         miruba::transport::validJourneyMapPng(png, result.length);
    if (decoded) {
      std::shared_ptr<const uint8_t> image(png, [](const uint8_t* buffer) {
        heap_caps_free(const_cast<uint8_t*>(buffer));
      });
      xSemaphoreTake(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && earthPublished_ &&
          !std::strcmp(earthPublished_->satellite.assetId, id)) {
        earthImage_ = image;
        earthImageSize_ = result.length;
        strlcpy(earthImageId_, id, sizeof(earthImageId_));
        ++monitorSceneRevision_;
        ++shared_.revision;
      }
      xSemaphoreGive(lock_);
    } else {
      heap_caps_free(png);
      if (result.error == miruba::FetchError::None) result.error = miruba::FetchError::Protocol;
    }
    return backoff(result, failures, 300000);
  }
  uint32_t refreshJourneyMap(const AmbientEndpoint& endpoint, uint32_t generation, uint32_t& failures) {
    char id[37]{};
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (generation == ambientGeneration_.load() && shared_.journey.meta.available) {
      strlcpy(id, shared_.journey.mapId, sizeof id);
    }
    if (!id[0] || (shared_.journeyMap && !strcmp(id, shared_.journeyMapId))) {
      if (!id[0] && shared_.journeyMap) {
        shared_.journeyMap.reset();
        shared_.journeyMapSize = 0;
        shared_.journeyMapId[0] = 0;
        ++shared_.revision;
      }
      xSemaphoreGive(lock_);
      failures = 0;
      return 30000;
    }
    xSemaphoreGive(lock_);
    constexpr size_t mapCapacity = miruba::transport::maxJourneyMapBytes;
    auto* png = static_cast<uint8_t*>(heap_caps_malloc(mapCapacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!png) return 60000;
    char path[96];
    snprintf(path, sizeof path, "/v1/pixovue/journey/map/%s", id);
    auto result = fetchApiGated(endpoint.transportConfig(), path, HTTP_METHOD_GET, png, mapCapacity, 18000,
                                  miruba::transport::ContentMode::JourneyMapPng);
    if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
    if (result.status == 200 && result.error == miruba::FetchError::None &&
        !miruba::transport::validJourneyMapPng(png, result.length)) result.error = miruba::FetchError::Protocol;
    if (result.status == 200 && result.error == miruba::FetchError::None) {
      std::shared_ptr<const uint8_t> image(png, [](const uint8_t* buffer) { heap_caps_free(const_cast<uint8_t*>(buffer)); });
      xSemaphoreTake(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & (1u << static_cast<unsigned>(SceneId::Journey))) &&
          !strcmp(id, shared_.journey.mapId)) {
        shared_.journeyMap = image;
        shared_.journeyMapSize = result.length;
        strlcpy(shared_.journeyMapId, id, sizeof shared_.journeyMapId);
        ++shared_.revision;
      }
      xSemaphoreGive(lock_);
    } else heap_caps_free(png);
    return backoff(result, failures, 60000);
  }
  bool dailyRequestPath(unsigned dailyIndex,char* output,size_t capacity){
    if(!output||!capacity)return false;
    DailyMonitorSettings daily{};unsigned selectedProduct=0;int selectedCost=-1;std::shared_ptr<const dailydata::CostOfLiving> costSnapshot;
    xSemaphoreTake(lock_,portMAX_DELAY);daily=settings_.daily;selectedProduct=std::min<unsigned>(3,dailyFuelUi_.product);selectedCost=dailyCostUi_.selected;costSnapshot=costOfLivingPublished_;xSemaphoreGive(lock_);
    if(dailyIndex==0){
      std::string path="/v1/pixovue/scenes/transit?";
      if(!daily.transitAutoRegion&&daily.transitFixedRegion[0])path+="region="+std::string(daily.transitFixedRegion)+"&";
      else if(!daily.transitAutoRegion)path+="auto=0&";
      path+="page="+std::to_string(dailyRailServerPage_.load())+"&favoriteRouteIds=";
      for(size_t i=0;i<daily.favoriteRouteCount;++i){if(i)path+=",";path+=daily.favoriteRouteIds[i];}
      if(path.size()>=capacity)return false;
      strlcpy(output,path.c_str(),capacity);return true;
    }
    if(dailyIndex==1){static constexpr const char* product[]={"regular","premium","diesel","kerosene"};
      if(!daily.fuelAutoPrefecture&&daily.fuelFixedPrefecture[0])snprintf(output,capacity,"/v1/pixovue/scenes/fuel_prices?prefecture=%s&product=%s",daily.fuelFixedPrefecture,product[selectedProduct]);
      else snprintf(output,capacity,"/v1/pixovue/scenes/fuel_prices?product=%s",product[selectedProduct]);
      return true;}
    if(dailyIndex==2){char series[97]{};strlcpy(series,daily.costSeriesId,sizeof(series));
      if(!series[0]&&costSnapshot&&selectedCost>=0&&selectedCost<costSnapshot->cardCount)strlcpy(series,costSnapshot->cards[selectedCost].seriesId,sizeof(series));
      if(series[0]){std::string encoded;constexpr char hex[]="0123456789ABCDEF";for(const unsigned char byte:std::string(series)){
          if((byte>='a'&&byte<='z')||(byte>='A'&&byte<='Z')||(byte>='0'&&byte<='9')||byte=='-'||byte=='_'||byte=='.'||byte=='~'||byte==':')encoded.push_back(static_cast<char>(byte));
          else{encoded.push_back('%');encoded.push_back(hex[byte>>4]);encoded.push_back(hex[byte&15]);}}
        snprintf(output,capacity,"/v1/pixovue/scenes/cost_of_living?seriesId=%s",encoded.c_str());}
      else strlcpy(output,"/v1/pixovue/scenes/cost_of_living",capacity);
      return true;}
    strlcpy(output,"/v1/pixovue/scenes/outdoor_conditions",capacity);return true;
  }
  bool persistDailySettings(const DailyMonitorSettings& before){
    Settings snapshot{};xSemaphoreTake(lock_,portMAX_DELAY);snapshot=settings_;xSemaphoreGive(lock_);
    if(settingsStore_.save(snapshot))return true;
    xSemaphoreTake(lock_,portMAX_DELAY);settings_.daily=before;xSemaphoreGive(lock_);return false;
  }
  void ambientNetwork() {
    auto* body = static_cast<uint8_t*>(heap_caps_malloc(32768, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!body) return;
    constexpr uint32_t masks[] = {1u << static_cast<unsigned>(SceneId::Indoor), 1u << static_cast<unsigned>(SceneId::News),
                                  1u << static_cast<unsigned>(SceneId::Journey), 1u << static_cast<unsigned>(SceneId::Astronomy),
                                  1u << static_cast<unsigned>(SceneId::Cost),
                                  (1u << static_cast<unsigned>(SceneId::Weather)) | (1u << static_cast<unsigned>(SceneId::Forecast)),
                                  1u << static_cast<unsigned>(SceneId::Traffic),
                                  1u << static_cast<unsigned>(SceneId::Earth),
                                  1u << static_cast<unsigned>(SceneId::AirQuality),
                                  1u << static_cast<unsigned>(SceneId::SpaceWeather),
                                  1u << static_cast<unsigned>(SceneId::Transit),
                                  1u << static_cast<unsigned>(SceneId::FuelPrices),
                                  1u << static_cast<unsigned>(SceneId::CostOfLiving),
                                  1u << static_cast<unsigned>(SceneId::OutdoorConditions)};
    constexpr const char* paths[] = {"/v1/pixovue/scenes/indoor", "/v1/pixovue/scenes/news",
                                    "/v1/pixovue/scenes/journey", "/v1/pixovue/scenes/astronomy", "/v1/pixovue/scenes/cost",
                                    "/v1/pixovue/scenes/weather", "/v1/pixovue/traffic/nearby",
                                    "/v1/pixovue/scenes/earth", "/v1/pixovue/scenes/air_quality",
                                    "/v1/pixovue/scenes/space_weather", "/v1/pixovue/scenes/transit",
                                    "/v1/pixovue/scenes/fuel_prices", "/v1/pixovue/scenes/cost_of_living",
                                    "/v1/pixovue/scenes/outdoor_conditions"};
    constexpr uint32_t intervals[] = {300000, 900000, 900000, 900000, 300000, 1800000, 1800000,
                                      1800000, 1800000, 3600000, 900000,
                                      600000, 86400000, 86400000, 1800000};
    constexpr unsigned count = sizeof(masks) / sizeof(masks[0]);
    constexpr unsigned trafficIndex = 6;
    uint32_t generation = 0, previousMask = 0, notBefore = 0, next[count]{}, failures[count]{}, mapAt = 0, mapFailures = 0;
    uint32_t lastDailyQueryRevision=0;
    uint32_t earthImageAt = 0, earthImageFailures = 0;
    uint32_t infraNext=0,infraFailures=0,infraReadySince=0,infraLogoAt=0;
    uint32_t internetHealthNext=0,internetHealthFailures=0,internetHealthReadySince=0;
    AmbientEndpoint endpoint{};
    for (;;) {
      const uint32_t now = millis(), mask = ambientEnabledMask_.load();
      processOtaRequest();
      if (ambientGeneration_ != generation) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        endpoint = ambientEndpoint_;
        generation = ambientGeneration_;
        lastDailyQueryRevision=dailyQueryRevision_.load();
        internetHealthPublished_.reset();internetHealthDetail_.reset();internetHealthDetailRetryAt_=0;internetHealthDetailFailures_=0;++internetHealthRevision_;
        xSemaphoreGive(lock_);
        ambientAuthBlocked_ = false;
        notBefore = mapAt = earthImageAt = now;
        mapFailures = earthImageFailures = 0;infraNext=now;infraFailures=0;infraReadySince=0;infraLogoAt=now;
        internetHealthNext=now;internetHealthFailures=0;internetHealthReadySince=0;
        internetHealthHttp_=0;internetHealthDecoded_=false;
        for (unsigned i = 0; i < count; ++i) { next[i] = now + i * 1500; failures[i] = 0; }
      }
      for (unsigned i = 0; i < count; ++i) {
        const uint32_t bit = masks[i];
        if ((mask & bit) && !(previousMask & bit)) next[i] = now;
      }
      const uint32_t queryRevision=dailyQueryRevision_.load();
      if(queryRevision!=lastDailyQueryRevision){for(unsigned i=10;i<14;++i)next[i]=now;lastDailyQueryRevision=queryRevision;}
      const uint32_t healthBit=1u<<static_cast<unsigned>(SceneId::InternetHealth);
      if((mask&healthBit)&&!(previousMask&healthBit)){
        internetHealthNext=now;internetHealthFailures=0;
      }
      previousMask = mask;
      bool acquired=infraPollDetail(endpoint,body);
      if (!acquired && endpoint.configured() && !ambientAuthBlocked_ && trusted_ && !night_ && WiFi.status() == WL_CONNECTED &&
          static_cast<int32_t>(now - notBefore) >= 0) {
        for (unsigned i = 0; i < count; ++i) {
          const uint32_t bit = masks[i];
          if (!(mask & bit) || static_cast<int32_t>(now - next[i]) < 0) continue;
          acquired=true;
          char requestPath[1024]{};const char* path=paths[i];if(i>=10){if(!dailyRequestPath(i-10,requestPath,sizeof(requestPath)))continue;path=requestPath;}
          auto result = fetchApiGated(endpoint.transportConfig(), path, HTTP_METHOD_GET, body, 32768, 35000);
          if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
          if (result.status == 429 && i != trafficIndex) notBefore = millis() + std::max<uint32_t>(30000, result.retryAfter * 1000u);
          if (i == trafficIndex) { trafficIncidentsHttp_ = result.status; trafficRateLimited_ = false; }
          uint32_t interval = intervals[i];
          if (result.status == 200 && result.error == miruba::FetchError::None) {
            bool ok = false;
            switch (i) {
              case 0: ok = decodeAmbient(body, result.length, &SharedData::indoor, generation, bit); break;
              case 1: ok = decodeAmbient(body, result.length, &SharedData::news, generation, bit); break;
              case 2:
                ok = decodeAmbient(body, result.length, &SharedData::journey, generation, bit);
                if (ok) mapAt = millis();
                break;
              case 3: ok = decodeAmbient(body, result.length, &SharedData::astronomy, generation, bit); break;
              case 4: ok = decodeAmbient(body, result.length, &SharedData::cost, generation, bit); break;
              case 5: ok = publishWeather(body, result.length, generation, bit); break;
              case 6: ok = decodeNearbyTraffic(body, result.length, generation, bit, interval); break;
              case 7: ok = decodeScene(body, result.length, &App::earthPublished_, generation, bit); break;
              case 8: ok = decodeScene(body, result.length, &App::airQualityPublished_, generation, bit); break;
              case 9: ok = decodeScene(body, result.length, &App::spaceWeatherPublished_, generation, bit); break;
              case 10: ok = decodeDaily(body,result.length,&App::railwayPublished_,generation,bit,queryRevision); break;
              case 11: ok = decodeDaily(body,result.length,&App::fuelPricesPublished_,generation,bit,queryRevision); break;
              case 12: ok = decodeDaily(body,result.length,&App::costOfLivingPublished_,generation,bit,queryRevision); break;
              case 13: ok = decodeDaily(body,result.length,&App::outdoorPublished_,generation,bit,queryRevision); break;
            }
            if (!ok) result.error = miruba::FetchError::Protocol;
          }
          next[i] = millis() + backoff(result, failures[i], interval);
          if (i == trafficIndex && result.status == 429) {
            trafficRetryDeadlineMs_ = next[i];
            trafficRateLimited_ = true;
          }
          break;
        }
        if ((mask & (1u << static_cast<unsigned>(SceneId::Journey))) && !ambientAuthBlocked_ &&
            static_cast<int32_t>(millis() - mapAt) >= 0) {
          acquired=true;
          const auto delay = refreshJourneyMap(endpoint, generation, mapFailures);
          mapAt = millis() + delay;
        }
        if ((mask & (1u << static_cast<unsigned>(SceneId::Earth))) && !ambientAuthBlocked_ &&
            static_cast<int32_t>(millis() - earthImageAt) >= 0) {
          std::shared_ptr<const scenedata::Earth> earth;
          xSemaphoreTake(lock_, portMAX_DELAY);
          earth = earthPublished_;
          xSemaphoreGive(lock_);
          acquired = true;
          const uint32_t delay = refreshEarthImage(endpoint, generation, earth, earthImageFailures);
          earthImageAt = millis() + delay;
        }
      }
      if(!acquired){
        bool backgroundAcquired=infraPoll(endpoint,body,infraNext,infraFailures,infraReadySince);
        if(!backgroundAcquired)backgroundAcquired=internetHealthPoll(endpoint,body,internetHealthNext,internetHealthFailures,internetHealthReadySince);
        if((mask&((1u<<static_cast<unsigned>(SceneId::Infra))|(1u<<static_cast<unsigned>(SceneId::InfraWorld))))&&!urgentInfraDetail()&&endpoint.configured()&&trusted_&&!night_&&!ambientAuthBlocked_&&WiFi.status()==WL_CONNECTED&&static_cast<int32_t>(millis()-infraLogoAt)>=0){
          if(!backgroundAcquired)downloadInfraLogo(endpoint);
          infraLogoAt=millis()+3000;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
  template<typename T> static std::shared_ptr<T> disasterStorage(){
    auto* raw=heap_caps_malloc(sizeof(T),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!raw)return {};
    return std::shared_ptr<T>(new(raw) T{},[](T* p){p->~T();heap_caps_free(p);});
  }
  void requestHistory(bool detail=false,const char* id=nullptr,const char* cursor=nullptr,bool tsunami=false){
#ifndef PIXOVUE_FIXTURE
    xSemaphoreTake(lock_,portMAX_DELAY);
    historyRequest_={};historyRequest_.detail=detail;historyRequest_.tsunami=tsunami;historyRequest_.days=historyDays_;historyRequest_.local=historyLocal_;historyRequest_.minimum=historyMinimum_;
    if(id)strlcpy(historyRequest_.id,id,sizeof(historyRequest_.id));
    if(cursor)strlcpy(historyRequest_.cursor,cursor,sizeof(historyRequest_.cursor));
    ++historyRequestId_;historyBusy_=true;historyFailed_=false;
    xSemaphoreGive(lock_);
#endif
    dirty_=true;
  }
  void resetHistoryFilter(){historyOffset_=0;historyCursorIndex_=0;historyCursors_.clear();historyCursors_.push_back("");requestHistory();}
  void openHistoryEntry(const history::Entry& entry){quakeObservationOffset_=0;selectedHistory_=entry;historyMap_=true;quakeViewportReady_=false;requestHistory(true,entry.id);}
  void publishInfraSnapshot(const std::shared_ptr<infra::Snapshot>& fresh){xSemaphoreTake(lock_,portMAX_DELAY);infraLastGood_=millis();if(infraBaseline_&&infraNotice_[0]==0){for(size_t i=0;i<(infraPublished_?infraPublished_->serviceCount:0)&&!infraNotice_[0];++i)for(size_t j=0;j<fresh->serviceCount;++j)if(!strcmp(infraPublished_->services[i].id,fresh->services[j].id)&&strcmp(infraPublished_->services[i].severity,fresh->services[j].severity)){const bool bad=!strcmp(fresh->services[j].severity,"major_outage")||!strcmp(fresh->services[j].severity,"partial_outage");const bool oldBad=!strcmp(infraPublished_->services[i].severity,"major_outage")||!strcmp(infraPublished_->services[i].severity,"partial_outage");const bool currentKnown=strcmp(fresh->services[j].observationKind,"fetch_error")&&strcmp(fresh->services[j].observationKind,"stale");const bool recovered=oldBad&&!strcmp(fresh->services[j].severity,"operational");if(currentKnown&&(bad||recovered)){snprintf(infraNotice_,sizeof(infraNotice_),"%s: %s",fresh->services[j].name,bad?"障害状態へ変化":"復旧状態へ変化");infraNoticeUntil_=millis()+(bad?20000:8000);}break;}}infraBaseline_=true;const bool changed=!infraPublished_||strcmp(infraPublished_->revision,fresh->revision)||strcmp(infraPublished_->quality,fresh->quality);infraPublished_=fresh;if(changed)++infraRevision_;xSemaphoreGive(lock_);}
  miruba::FetchResult fetchInfraApi(const miruba::DeviceConfig& config,const char* path,esp_http_client_method_t method,
                                     uint8_t* body,size_t capacity,int timeout,miruba::transport::ContentMode contentMode=miruba::transport::ContentMode::Json){
    // New monitoring requests yield to existing ambient and disaster acquisition.
    const uint32_t started=millis();
    while(miruba::transport::activeApiRequests.load()!=0||heap_caps_get_free_size(MALLOC_CAP_INTERNAL)<96*1024){
      if(millis()-started>8000){++infraGateWaits_;return {};}
      vTaskDelay(pdMS_TO_TICKS(200));
    }
    auto response=fetchApiGated(config,path,method,body,capacity,timeout,contentMode);
    infraHttp_=response.status;return response;
  }
  // Selection and request state are protected by lock_. The request counter
  // prevents late responses from a closed or superseded detail being shown.
  void openInfraDetailLocked(const char* id,infra::View previous){
    strlcpy(infraSelectedId_,id,sizeof(infraSelectedId_));
    infraPreviousView_=previous;infraDetailCursor_[0]=0;
    ++infraDetailRequest_;infraDetailRetryAt_=0;infraDetailFailed_=false;
#ifdef PIXOVUE_FIXTURE
    infraDetailReady_=infraDetailPublished_&&!strcmp(infraDetailPublished_->event.id,id);
    if(!infraDetailReady_&&infraPublished_){
      for(size_t i=0;i<infraPublished_->eventCount;++i){
        if(strcmp(infraPublished_->events[i].id,id))continue;
        auto detail=disasterStorage<infra::Detail>();if(!detail)break;
        detail->event=infraPublished_->events[i];infraDetailPublished_=detail;infraDetailReady_=true;break;
      }
    }
    infraDetailFailed_=!infraDetailReady_;
#else
    infraDetailReady_=false;infraDetailPublished_.reset();
#endif
    infraView_=infra::View::Detail;dirty_=true;
  }
  void closeInfraDetailLocked(){
    ++infraDetailRequest_;infraSelectedId_[0]=0;infraDetailCursor_[0]=0;
    infraDetailReady_=false;infraDetailFailed_=false;infraDetailRetryAt_=0;
  }
  bool urgentInfraDetail(){
    xSemaphoreTake(lock_,portMAX_DELAY);
    const bool pending=infraSelectedId_[0]&&!infraDetailReady_&&
      (!infraDetailRetryAt_||static_cast<int32_t>(millis()-infraDetailRetryAt_)>=0);
    xSemaphoreGive(lock_);return pending;
  }
  bool infraPollDetail(const AmbientEndpoint& endpoint,uint8_t* body){
#ifdef PIXOVUE_FIXTURE
    (void)endpoint;(void)body;return false;
#else
    if(!endpoint.configured()||!trusted_||night_||ambientAuthBlocked_||WiFi.status()!=WL_CONNECTED)return false;
    char selected[192]{},cursor[128]{};uint32_t request=0;
    xSemaphoreTake(lock_,portMAX_DELAY);
    if(infraSelectedId_[0]&&!infraDetailReady_&&(!infraDetailRetryAt_||static_cast<int32_t>(millis()-infraDetailRetryAt_)>=0)){
      strlcpy(selected,infraSelectedId_,sizeof(selected));strlcpy(cursor,infraDetailCursor_,sizeof(cursor));request=infraDetailRequest_;
    }
    xSemaphoreGive(lock_);if(!selected[0])return false;
    char path[384];snprintf(path,sizeof(path),"/v1/pixovue/infra/events/%s%s%s",selected,cursor[0]?"?cursor=":"",cursor);
    auto result=fetchInfraApi(endpoint.transportConfig(),path,HTTP_METHOD_GET,body,32768,20000);
    auto detail=disasterStorage<infra::Detail>();
    const bool decoded=result.status==200&&result.error==miruba::FetchError::None&&detail&&infra::decodeDetail(body,result.length,*detail)&&!strcmp(detail->event.id,selected);
    xSemaphoreTake(lock_,portMAX_DELAY);
    if(infraDetailRequest_==request){
      if(decoded){infraDetailPublished_=detail;infraDetailReady_=true;infraDetailFailed_=false;infraDetailRetryAt_=0;}
      else{infraDetailReady_=false;infraDetailFailed_=true;infraDetailRetryAt_=millis()+(result.status==429?std::max<uint32_t>(15000,result.retryAfter*1000u):result.status==0?5000:15000);}
      ++infraRevision_;
    }
    xSemaphoreGive(lock_);return true;
#endif
  }
  bool infraPoll(const AmbientEndpoint& endpoint,uint8_t* body,uint32_t& next,uint32_t& failures,uint32_t& readySince){
    const uint32_t now=millis();
    const bool connected=trusted_&&WiFi.status()==WL_CONNECTED;
    if(!connected)readySince=0;
    else if(!readySince)readySince=now;
    const bool networkSettled=readySince&&now-readySince>=15000;
    if((ambientEnabledMask_.load()&((1u<<static_cast<unsigned>(SceneId::Infra))|(1u<<static_cast<unsigned>(SceneId::InfraWorld))))&&endpoint.configured()&&networkSettled&&!night_&&!ambientAuthBlocked_&&connected&&static_cast<int32_t>(now-next)>=0){
        auto r=fetchInfraApi(endpoint.transportConfig(),"/v1/pixovue/infra/summary",HTTP_METHOD_GET,body,32768,20000);bool ok=false;
        if(urgentInfraDetail())return true;
        if(r.status==200&&r.error==miruba::FetchError::None){auto fresh=disasterStorage<infra::Snapshot>();ok=fresh&&infra::decodeSummary(body,r.length,*fresh);for(unsigned page=0;ok&&page<5&&fresh->nextCursor[0]&&fresh->serviceCount<infra::kServices;++page){char pagePath[256];snprintf(pagePath,sizeof(pagePath),"/v1/pixovue/infra/summary?cursor=%s",fresh->nextCursor);if(urgentInfraDetail())return true;vTaskDelay(pdMS_TO_TICKS(1200));auto pr=fetchInfraApi(endpoint.transportConfig(),pagePath,HTTP_METHOD_GET,body,32768,20000);if(pr.status!=200||pr.error!=miruba::FetchError::None){ok=false;break;}const auto prior=fresh->serviceCount;ok=infra::decodeSummary(body,pr.length,*fresh);if(fresh->serviceCount==prior)break;}if(ok){if(urgentInfraDetail())return true;vTaskDelay(pdMS_TO_TICKS(1200));auto rr=fetchInfraApi(endpoint.transportConfig(),"/v1/pixovue/infra/regions?service=aws",HTTP_METHOD_GET,body,32768,20000);if(rr.status!=200||rr.error!=miruba::FetchError::None||!infra::decodeRegions(body,rr.length,*fresh))fresh->partial=true;if(urgentInfraDetail())return true;vTaskDelay(pdMS_TO_TICKS(1200));auto wr=fetchInfraApi(endpoint.transportConfig(),"/v1/pixovue/infra/world",HTTP_METHOD_GET,body,32768,20000);if(wr.status!=200||wr.error!=miruba::FetchError::None||!infra::decodeWorld(body,wr.length,*fresh))fresh->partial=true;if(fresh->nextCursor[0])fresh->partial=true;publishInfraSnapshot(fresh);}}
      if(ok){failures=0;next=millis()+60000;}else if(r.status==0){next=millis()+10000;}else {++failures;next=millis()+std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(failures,4));}return true;
    }
    return false;
  }
  bool internetHealthPoll(const AmbientEndpoint& endpoint,uint8_t* body,uint32_t& next,uint32_t& failures,uint32_t& readySince){
    const uint32_t now=millis();const bool connected=trusted_&&WiFi.status()==WL_CONNECTED;
    if(!connected)readySince=0;else if(!readySince)readySince=now;
    if(!(ambientEnabledMask_.load()&(1u<<static_cast<unsigned>(SceneId::InternetHealth)))||!endpoint.configured()||!connected||!readySince||now-readySince<15000||night_||ambientAuthBlocked_)return false;
    char selected[3]{};bool detailNeeded=false;xSemaphoreTake(lock_,portMAX_DELAY);strlcpy(selected,internetHealthCountry_,sizeof(selected));const auto* row=internetHealthPublished_?internet_health::find(*internetHealthPublished_,selected):nullptr;const auto* detail=internetHealthDetail_.get();const bool rowHasData=row&&((row->v4.supported&&row->v4.windowEnd)||(row->v6.supported&&row->v6.windowEnd));detailNeeded=rowHasData&&(!detail||strcmp(detail->code,selected));if(rowHasData&&detail&&!strcmp(detail->code,selected)){const auto matches=[](const internet_health::WorldSummaryFamily& summary,const internet_health::WorldDetailFamily& current){if(summary.supported&&summary.windowEnd==0)return true;return summary.supported==current.supported&&(!summary.supported||summary.windowEnd==current.windowEnd);};detailNeeded=!matches(row->v4,detail->v4)||!matches(row->v6,detail->v6);}xSemaphoreGive(lock_);
    const bool summaryDue=static_cast<int32_t>(now-next)>=0;const uint32_t detailRetryAt=internetHealthDetailRetryAt_.load();const bool detailRetry=detailNeeded&&!summaryDue&&(!detailRetryAt||static_cast<int32_t>(now-detailRetryAt)>=0);if(!summaryDue&&!detailRetry)return false;
    char path[96]{};if(detailRetry)snprintf(path,sizeof(path),"/v1/pixovue/internet-health/world?country=%s",selected);else strlcpy(path,"/v1/pixovue/internet-health/world",sizeof(path));
    auto result=fetchApiGated(endpoint.transportConfig(),path,HTTP_METHOD_GET,body,32768,20000);
    internetHealthHttp_=result.status;
    if(result.status==401||result.status==403)ambientAuthBlocked_=true;
    bool selectionChanged=false;bool ok=false;if(result.status==200&&result.error==miruba::FetchError::None){const time_t epoch=time(nullptr);if(detailRetry){auto fresh=disasterStorage<internet_health::WorldDetail>();ok=fresh&&epoch>0&&internet_health::decodeWorldDetail(body,result.length,static_cast<int64_t>(epoch),*fresh)&&!strcmp(fresh->code,selected);if(ok){xSemaphoreTake(lock_,portMAX_DELAY);if(!strcmp(internetHealthCountry_,selected)){internetHealthDetail_=fresh;++internetHealthRevision_;}else selectionChanged=true;internetHealthDetailRetryAt_=0;internetHealthDetailFailures_=0;xSemaphoreGive(lock_);}}else{auto fresh=disasterStorage<internet_health::WorldSnapshot>();ok=fresh&&epoch>0&&internet_health::decodeWorldSummary(body,result.length,*fresh)&&fresh->fetchedAt<=epoch;if(ok){xSemaphoreTake(lock_,portMAX_DELAY);internetHealthPublished_=fresh;++internetHealthRevision_;xSemaphoreGive(lock_);}}}
    internetHealthDecoded_=ok;
    if(ok){if(!detailRetry){failures=0;next=millis()+300000u;}else{internetHealthDetailFailures_=0;if(selectionChanged)internetHealthDetailRetryAt_=0;else{xSemaphoreTake(lock_,portMAX_DELAY);const auto* current=internetHealthPublished_?internet_health::find(*internetHealthPublished_,selected):nullptr;const auto* fresh=internetHealthDetail_.get();const auto matches=[](const internet_health::WorldSummaryFamily& summary,const internet_health::WorldDetailFamily& value){if(summary.supported&&summary.windowEnd==0)return true;return summary.supported==value.supported&&(!summary.supported||summary.windowEnd==value.windowEnd);};const bool match=current&&fresh&&!strcmp(fresh->code,selected)&&matches(current->v4,fresh->v4)&&matches(current->v6,fresh->v6);xSemaphoreGive(lock_);internetHealthDetailRetryAt_=match?0:millis()+30000u;}}}else{const uint32_t retry=std::min<uint32_t>(result.retryAfter,900u)*1000u;if(detailRetry){xSemaphoreTake(lock_,portMAX_DELAY);const bool changed=strcmp(internetHealthCountry_,selected)!=0;xSemaphoreGive(lock_);if(changed)internetHealthDetailRetryAt_=0;else{internetHealthDetailFailures_=std::min<uint8_t>(internetHealthDetailFailures_+1,6);const uint32_t backoff=std::max(std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(internetHealthDetailFailures_-1,5)),retry);internetHealthDetailRetryAt_=millis()+backoff;}}else{failures=std::min<uint32_t>(failures+1,6);const uint32_t backoff=std::max(std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(failures-1,5)),retry);next=millis()+backoff;}}return true;
  }
  void downloadInfraLogo(const AmbientEndpoint& endpoint){
    char hash[65]{};
    size_t slot=kInfraLogoCache;
    xSemaphoreTake(lock_,portMAX_DELAY);
    if(infraPublished_){
      const uint32_t now=millis();
      const char* missing=infra::nextLogoHash(*infraPublished_,infraOffset_.load(),[&](const char* candidate){
        for(const auto& entry:infraLogos_){
          if(strcmp(entry.hash,candidate))continue;
          return !entry.bytes&&static_cast<int32_t>(now-entry.retryAt)>=0;
        }
        return true;
      });
      if(missing){
        slot=infra::logoCacheSlot(*infraPublished_,infraLogos_,missing);
        if(slot<kInfraLogoCache){
          auto& entry=infraLogos_[slot];
          entry.bytes.reset();
          entry.size=0;
          strlcpy(entry.hash,missing,sizeof(entry.hash));
          strlcpy(hash,missing,sizeof(hash));
          // A missing or malformed logo must not block the remaining services.
          entry.retryAt=now+60000;
        }
      }
    }
    xSemaphoreGive(lock_);
    if(slot==kInfraLogoCache)return;
    auto* data=static_cast<uint8_t*>(heap_caps_malloc(65536,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!data)return;char path[112];snprintf(path,sizeof(path),"/v1/pixovue/infra/logos/%s.png",hash);auto r=fetchInfraApi(endpoint.transportConfig(),path,HTTP_METHOD_GET,data,65536,20000,miruba::transport::ContentMode::InfraLogoPng);if(r.status!=200||r.error!=miruba::FetchError::None||r.length<64||r.length>65536||memcmp(data,"\x89PNG\r\n\x1a\n",8)||data[16]!=0||data[17]!=0||data[18]!=0||data[19]!=64||data[20]!=0||data[21]!=0||data[22]!=0||data[23]!=64){heap_caps_free(data);return;}
    uint8_t digest[32];if(mbedtls_sha256(data,r.length,digest,0)!=0){heap_caps_free(data);return;}char actual[65];for(size_t i=0;i<32;++i)snprintf(actual+i*2,3,"%02x",digest[i]);if(strcmp(actual,hash)){heap_caps_free(data);return;}
    if(auto* compacted=static_cast<uint8_t*>(heap_caps_realloc(data,r.length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)))data=compacted;
    auto image=std::shared_ptr<const uint8_t>(data,[](const uint8_t* p){heap_caps_free(const_cast<uint8_t*>(p));});
    xSemaphoreTake(lock_,portMAX_DELAY);
    if(!strcmp(infraLogos_[slot].hash,hash)){
      infraLogos_[slot].bytes=std::move(image);
      infraLogos_[slot].size=r.length;
      infraLogos_[slot].retryAt=0;
      ++infraLogoDownloads_;
      ++infraRevision_;
    }
    xSemaphoreGive(lock_);
  }
  void drawInfra(DisplayCanvas& c,SceneId scene){
    infra::View view=infraView_;std::shared_ptr<const infra::Snapshot> snap;std::shared_ptr<const infra::Detail> detail;std::shared_ptr<const uint8_t> refs[12]{};size_t sizes[12]{};char country[4]{},notice[96]{};bool stale=false,detailReady=false,detailFailed=false;
    xSemaphoreTake(lock_,portMAX_DELAY);stale=infraLastGood_&&millis()-infraLastGood_>120000;if(infraNotice_[0]&&static_cast<int32_t>(infraNoticeUntil_-millis())<=0)infraNotice_[0]=0;snap=infraPublished_;detail=infraDetailPublished_;detailReady=infra::detailMatchesSelection(detail.get(),infraSelectedId_,infraDetailReady_);detailFailed=infraDetailFailed_;strlcpy(country,infraCountry_,sizeof(country));strlcpy(notice,infraNotice_,sizeof(notice));
    if(snap&&view==infra::View::Services)for(size_t i=0;i<12&&i+infraOffset_<snap->serviceCount;++i)for(auto& entry:infraLogos_)if(entry.bytes&&!strcmp(entry.hash,snap->services[i+infraOffset_].logoHash)){refs[i]=entry.bytes;sizes[i]=entry.size;break;}
    xSemaphoreGive(lock_);if(!snap){c.fill(rgb(0x101923));c.text(60,130,28,"稼働情報を待っています",rgb(0xeaf1f5));return;}
    const uint8_t* logos[12]{};for(size_t i=0;i<12;++i)logos[i]=refs[i].get();
    if(view==infra::View::Services)infra::renderServices(c,*snap,c.width(),c.height(),infraOffset_,logos,sizes,stale);
    else if(view==infra::View::Aws)infra::renderAws(c,*snap,c.width(),c.height(),stale,infraAwsOffset_);
    else if(view==infra::View::Detail){if(detailReady)infra::renderDetail(c,*detail,c.width(),c.height());else infra::renderDetailPending(c,c.width(),c.height(),detailFailed);}
    else infra::renderWorld(c,*snap,c.width(),c.height(),country,stale,infraWorldOffset_);
    if(notice[0]&&view==infra::View::Services)c.text(640,80,18,notice,rgb(0xffcf69));
#ifdef PIXOVUE_FIXTURE
    c.text(640,38,20,"開発用の合成データ",rgb(0xe3c394),false,true);
#endif
  }
  void historyNetwork(){
    auto* body=static_cast<uint8_t*>(heap_caps_malloc(32768,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!body)return;
    uint32_t handled=0;
    constexpr const char* minimum[]={"0","1","2","3","4","5-","5%2B","6-","6%2B","7"};
    for(;;){
      const auto requestId=historyRequestId_.load();
      if(requestId!=handled&&trusted_&&!ambientAuthBlocked_&&WiFi.status()==WL_CONNECTED){
        HistoryRequest request;AmbientEndpoint endpoint;uint32_t generation;
        xSemaphoreTake(lock_,portMAX_DELAY);request=historyRequest_;endpoint=ambientEndpoint_;generation=ambientGeneration_;xSemaphoreGive(lock_);
        if(endpoint.configured()){
          auto regionResult=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/disaster-area",HTTP_METHOD_GET,body,32768,15000);
          ambient::Region region{};bool regionOk=regionResult.status==200&&regionResult.error==miruba::FetchError::None&&ambient::decodeRegion(body,regionResult.length,time(nullptr),region);
          if(regionOk){xSemaphoreTake(lock_,portMAX_DELAY);if(generation==ambientGeneration_){ambient::reduceRegion(disaster_,region);++disasterRevision_;}xSemaphoreGive(lock_);}
          std::string path="/v1/pixovue/seismic-history";
          if(request.detail){path+="/";path+=request.id;if(request.cursor[0])path+="?cursor="+std::string(request.cursor);}
          else if(request.tsunami){path+="?kind=tsunami&days=30&region=all";if(request.cursor[0])path+="&cursor="+std::string(request.cursor);}
          else{path+="?kind=earthquake&days="+std::to_string(request.days)+"&region="+(request.local?"local":"all")+"&minIntensity="+minimum[std::clamp(request.minimum,1,9)];if(request.cursor[0])path+="&cursor="+std::string(request.cursor);}
          auto result=fetchApiGated(endpoint.transportConfig(),path.c_str(),HTTP_METHOD_GET,body,32768,30000);
          bool ok=false;
          if(result.status==200&&result.error==miruba::FetchError::None){
            if(request.detail){
              auto value=disasterStorage<history::Detail>();ok=value&&history::decodeDetail(body,result.length,time(nullptr),*value);
              if(ok&&value->nextCursor[0]){
                auto extra=disasterStorage<history::Detail>();
                for(int page=1;extra&&page<8&&value->nextCursor[0]&&requestId==historyRequestId_;++page){
                  const auto nextPath=std::string("/v1/pixovue/seismic-history/")+request.id+"?cursor="+value->nextCursor;
                  auto next=fetchApiGated(endpoint.transportConfig(),nextPath.c_str(),HTTP_METHOD_GET,body,32768,15000);
                  if(next.status!=200||next.error!=miruba::FetchError::None||!history::decodeDetail(body,next.length,time(nullptr),*extra)||strcmp(value->event.id,extra->event.id))break;
                  for(size_t n=0;n<extra->count&&value->count<800;++n)value->observations[value->count++]=extra->observations[n];
                  strlcpy(value->nextCursor,extra->nextCursor,sizeof(value->nextCursor));
                }
              }
              xSemaphoreTake(lock_,portMAX_DELAY);if(ok&&generation==ambientGeneration_&&requestId==historyRequestId_)historyDetail_=value;xSemaphoreGive(lock_);
            }
            else if(request.tsunami){auto value=disasterStorage<history::TsunamiPage>();ok=value&&history::decodeTsunamiPage(body,result.length,time(nullptr),*value);xSemaphoreTake(lock_,portMAX_DELAY);if(ok&&generation==ambientGeneration_&&requestId==historyRequestId_)tsunamiHistory_=value;xSemaphoreGive(lock_);}
            else{auto value=disasterStorage<history::Page>();ok=value&&history::decodePage(body,result.length,time(nullptr),*value);xSemaphoreTake(lock_,portMAX_DELAY);if(ok&&generation==ambientGeneration_&&requestId==historyRequestId_)historyPage_=value;xSemaphoreGive(lock_);}
          }
          xSemaphoreTake(lock_,portMAX_DELAY);if(requestId==historyRequestId_){historyBusy_=false;historyFailed_=!ok;++historyRevision_;}xSemaphoreGive(lock_);handled=requestId;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
  void mergeTsunami(const ambient::Tsunami* areas,size_t count,const ambient::Region& region,bool allowInterrupt,int64_t now,const char* cancelEvent=nullptr,int64_t cancelAt=0){
    auto ledger=disasterStorage<ambient::LiveSeismic>();if(!ledger)return;
    if(liveTsunami_)*ledger=*liveTsunami_;
    bool newMajor=false;
    int soundSeverity=0;char soundEvent[41]{};
    for(size_t i=0;i<count;++i){
      auto area=areas[i];int before=0;bool previousLocal=false;bool sameEvent=false;
      for(size_t j=0;j<ledger->areaCount;++j)if(!strcmp(ledger->areas[j].code,area.code)){
        before=ambient::tsunamiSeverity(ledger->areas[j]);previousLocal=ledger->areas[j].local;sameEvent=!strcmp(ledger->areas[j].id,area.id);break;
      }
      int64_t validUntil=0;
      area.local=region.meta.available&&ambient::isoEpoch(region.validUntil,validUntil)&&now<validUntil&&ambient::matchesRegion(area.code,region.tsunamiCode,region.tsunamiCount);
      const int severity=ambient::tsunamiSeverity(area);
      const int64_t reported=ambient::tsunamiTime(area);
      const bool fresh=reported>0&&now>=reported&&now-reported<=15;
      const bool change=severity>0&&(!sameEvent||severity>before||(area.local&&!previousLocal));
      if(ambient::mergeTsunamiArea(*ledger,area)&&fresh&&change){
        newMajor=true;
        if((severity>=2||area.local)&&severity>soundSeverity){soundSeverity=severity;strlcpy(soundEvent,area.id,sizeof(soundEvent));}
      }
      ledger->reported=std::max(ledger->reported,reported);
    }
    if(cancelEvent&&*cancelEvent){for(size_t i=0;i<ledger->areaCount;++i){auto& a=ledger->areas[i];if(!strcmp(a.id,cancelEvent)&&ambient::tsunamiTime(a)<cancelAt){a.active=false;a.cancel=true;}}}
    ambient::normalizeTsunamiLedger(*ledger,region,now);liveTsunami_=ledger;++disasterRevision_;
    if(allowInterrupt&&newMajor&&ledger->major){
      tsunamiMuted_=false;seismicInterrupt_=true;seismicTab_=3;
      const auto& d=disasterAudio_;
      uint8_t volume=soundSeverity>=2&&d.tsunamiWarningSound?(nightSchedule_?d.tsunamiWarningNight:d.tsunamiWarningDay):soundSeverity==1&&d.tsunamiAdvisorySound?(nightSchedule_?d.tsunamiAdvisoryNight:d.tsunamiAdvisoryDay):0;
      if(volume&&alarmQueue_){AudioCommand command{volume,soundSeverity>=2?d1001::D1001Chime::Tone::TsunamiWarning:d1001::D1001Chime::Tone::TsunamiAdvisory,audioGeneration_.load(),millis()+1000};strlcpy(command.event,soundEvent,sizeof(command.event));xQueueSend(alarmQueue_,&command,0);}
    }
  }
  static void processSeismic(App& app,const SeismicMessage& message){
      ambient::Region region{};const auto generation=message.generation;
      xSemaphoreTake(app.lock_,portMAX_DELAY);region=app.disaster_.region;xSemaphoreGive(app.lock_);
      auto live=disasterStorage<ambient::LiveSeismic>();if(!live)return;
      const int64_t now=time(nullptr);if(!ambient::parseLiveSeismic(message.body,message.size,message.type,region,now,*live))return;
      xSemaphoreTake(app.lock_,portMAX_DELAY);
      if(app.eewEnabled_&&generation==app.ambientGeneration_){
        if(live->tsunami){
          if(live->forecastAuthoritative)app.mergeTsunami(live->areas.data(),live->areaCount,region,app.trusted_,now,live->canceled?live->quake.id:nullptr,live->reported);
          else if(app.liveTsunami_&&!live->canceled){
            auto updated=disasterStorage<ambient::LiveSeismic>();if(updated){*updated=*app.liveTsunami_;bool changed=false;
              for(size_t i=0;i<live->areaCount;++i)changed|=ambient::mergeTsunamiObservation(*updated,live->areas[i]);
              if(changed){app.liveTsunami_=updated;++app.disasterRevision_;}
            }
          }
        }else{
          auto& old=app.liveQuake_;
          const bool newer=!old||live->reported>old->reported;
          const bool fresh=app.trusted_&&now>=live->reported&&now-live->reported<=15;
          const bool meaningful=!old||strcmp(old->quake.id,live->quake.id)||(!old->major&&live->major);
          if(newer){
            const bool newEvent=!old||strcmp(old->quake.id,live->quake.id);
            old=live;if(live->canceled&&app.recentQuake_&&!strcmp(live->quake.id,app.recentQuake_->quake.id))app.recentQuake_.reset();if(live->canceled&&app.localQuake_&&!strcmp(live->quake.id,app.localQuake_->quake.id)){app.localQuake_.reset();app.localQuakeNoticeUntil_=0;}++app.disasterRevision_;if(newEvent)app.historyArrival_=true;
            if(fresh&&meaningful&&!live->canceled){
              if(live->major){app.recentQuake_=live;if(!app.liveTsunami_||!app.liveTsunami_->major){app.seismicInterrupt_=true;app.seismicTab_=2;}}
              else if(live->quake.localObserved&&eew::intensityRank(live->quake.localIntensity)>=1){app.localQuake_=live;app.localQuakeNoticeUntil_=millis()+8000;}
            }
          }
        }
      }
      xSemaphoreGive(app.lock_);
  }
  static void seismicTask(void* context){
    auto& app=*static_cast<App*>(context);SeismicMessage message{};
    for(;;)if(xQueueReceive(app.seismicQueue_,&message,portMAX_DELAY)==pdTRUE){processSeismic(app,message);heap_caps_free(message.body);}
  }
  static void receiveEew(void* context,const char* type,const char* id,const uint8_t* bytes,size_t size) {
    auto& app=*static_cast<App*>(context);
    if(strcmp(type,"VXSE43")&&strcmp(type,"VXSE45")){
      app.seismicPending_=true;
      if(!app.seismicQueue_||!bytes||!size||size>2*1024*1024)return;
      auto* copy=static_cast<uint8_t*>(heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!copy)return;
      memcpy(copy,bytes,size);SeismicMessage message{};strlcpy(message.type,type,sizeof(message.type));message.body=copy;message.size=size;message.generation=app.ambientGeneration_;
      const auto queued=!strcmp(type,"VTSE41")?xQueueSendToFront(app.seismicQueue_,&message,0):xQueueSend(app.seismicQueue_,&message,0);
      if(queued!=pdTRUE)heap_caps_free(copy);
      return;
    }
    const uint32_t received=millis(); const int64_t now=time(nullptr);
    std::vector<std::string> codes;
    xSemaphoreTake(app.lock_,portMAX_DELAY);
    const auto& r=app.disaster_.region; int64_t until=0;
    const uint32_t generation=app.ambientGeneration_;
    if (app.disaster_.hasRegion && r.meta.available && !strcmp(r.eew,"resolved") && ambient::isoEpoch(r.validUntil,until) && now<until)
      for(size_t i=0;i<r.eewCount;++i)codes.emplace_back(r.eewCode[i]);
    xSemaphoreGive(app.lock_);
    auto parsed=eew::parseTelegram(bytes,size,type,id,codes,now);
    if(!parsed.valid)return;
    auto& update=parsed.update;update.receivedMs=received;update.trusted=app.trusted_;
    xSemaphoreTake(app.lock_,portMAX_DELAY);
    if(app.eewEnabled_ && generation==app.ambientGeneration_){
      auto prefs=app.eewPrefs_;prefs.night=app.nightSchedule_;
      const auto decision=app.eewState_.apply(update,millis(),now,prefs);
      if(decision.accepted){
        const bool warning=update.kind==eew::Kind::Warning;
        if(warning || app.eewNotice_.event[0]==0 || strcmp(app.eewNotice_.event,update.eventId.c_str()) || app.eewNotice_.kind!=eew::Kind::Warning || app.eewNotice_.canceled){
          strlcpy(app.eewNotice_.event,update.eventId.c_str(),sizeof(app.eewNotice_.event));
          strlcpy(app.eewNotice_.hypocenter,parsed.hypocenter.c_str(),sizeof(app.eewNotice_.hypocenter));
          strlcpy(app.eewNotice_.intensity,update.forecastIntensity.c_str(),sizeof(app.eewNotice_.intensity));
          app.eewNotice_.kind=update.kind;app.eewNotice_.target=update.target;app.eewNotice_.canceled=update.cancel;
          app.eewNotice_.reportedAt=update.reportEpoch;app.eewNotice_.received=received;++app.eewGeneration_;
        }
        if(decision.sound!=eew::Sound::None&&app.alarmQueue_){
          AudioCommand command{decision.volume,decision.sound==eew::Sound::Warning?d1001::D1001Chime::Tone::Warning:d1001::D1001Chime::Tone::Forecast,app.audioGeneration_.load(),received+1000};
          strlcpy(command.event,update.eventId.c_str(),sizeof(command.event));
          if(decision.sound==eew::Sound::Warning)xQueueSendToFront(app.alarmQueue_,&command,0);else xQueueSend(app.alarmQueue_,&command,0);
        }
      }
    }
    xSemaphoreGive(app.lock_);
  }
  static void eewConnection(void* context,bool connected,const char* reason) {
    auto& app=*static_cast<App*>(context);app.eewConnected_=connected;
    const char* value=reason?reason:(connected?"receiving":"unknown");
    app.eewReasonCode_=!strcmp(value,"receiving")?1:!strcmp(value,"subscribing")?2:!strcmp(value,"disconnected")?3:!strcmp(value,"server_closed")?15:!strcmp(value,"invalid_json")?4:!strcmp(value,"subscription_incomplete")?5:!strcmp(value,"pong_failed")?6:7;
    if(connected)app.seismicPending_=true;
  }
  void eewNetwork() {
    miruba::DmdataTransport socket(this,receiveEew,eewConnection);
    auto* body=static_cast<uint8_t*>(heap_caps_malloc(32769,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!body)return;
    AmbientEndpoint endpoint{};uint32_t generation=0,next=0,regionAt=0,failures=0,started=0,snapshotAt=0;
    bool connecting=false,eligibleBefore=false;
    for(;;){
      uint32_t now=millis();
      if(generation!=ambientGeneration_){socket.stop();connecting=false;eewApiPriority_=false; xSemaphoreTake(lock_,portMAX_DELAY);endpoint=ambientEndpoint_;generation=ambientGeneration_;disaster_.hasRegion=false;xSemaphoreGive(lock_);next=regionAt=snapshotAt=now;failures=0;}
      bool eligible=eewEnabled_ && trusted_ && endpoint.configured() && !ambientAuthBlocked_ && WiFi.status()==WL_CONNECTED;
      if(!eligible){if(connecting){socket.stop();connecting=false;}eewApiPriority_=false;eewConnected_=false;
        if(!eewEnabled_)eewReasonCode_=10;else if(!trusted_)eewReasonCode_=11;else if(!endpoint.configured())eewReasonCode_=12;else if(ambientAuthBlocked_)eewReasonCode_=13;else eewReasonCode_=14;}
      if(eligible&&!eligibleBefore){next=regionAt=now;}
      eligibleBefore=eligible;
      if(eligible){
        if(connecting&&(socket.failed()||(!socket.subscribed()&&now-started>15000))){socket.stop();connecting=false;eewConnected_=false;eewApiPriority_=false;next=now+std::min<uint32_t>(300000,20000u<<std::min<uint32_t>(failures++,3))+esp_random()%3000;}
        if(!connecting&&static_cast<int32_t>(now-next)>=0){
          eewApiPriority_=true;
          auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/dmdata/socket",HTTP_METHOD_POST,body,32768,15000,miruba::transport::ContentMode::Json,nullptr,true);
          eewTicketStatus_=result.status;eewTicketError_=result.error;
          if(result.status==200&&result.error==miruba::FetchError::None){body[result.length]=0;connecting=socket.start(reinterpret_cast<char*>(body),time(nullptr));memset(body,0,result.length);started=millis();if(!connecting){eewReasonCode_=8;eewApiPriority_=false;}}
          else {eewReasonCode_=9;eewApiPriority_=false;}
          if(!connecting)next=millis()+std::max<uint32_t>(30000, backoff(result,failures,60000));
        }
        if(socket.subscribed()){failures=0;eewApiPriority_=false;}
        if(!eewApiPriority_&&static_cast<int32_t>(now-regionAt)>=0){
          auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/disaster-area",HTTP_METHOD_GET,body,32768,10000);
          ambient::Region region{};const bool ok=result.status==200&&result.error==miruba::FetchError::None&&ambient::decodeRegion(body,result.length,time(nullptr),region);
          xSemaphoreTake(lock_,portMAX_DELAY);
          if(generation==ambientGeneration_ && eewEnabled_){if(ok){if(strcmp(disaster_.region.revision,region.revision)){seismic_.reset();seismicPending_=true;if(liveTsunami_)mergeTsunami(nullptr,0,region,false,time(nullptr));}ambient::reduceRegion(disaster_,region);++disasterRevision_;}else {disaster_.hasRegion=false;seismic_.reset();++disasterRevision_;}}
          xSemaphoreGive(lock_);regionAt=millis()+std::max<uint32_t>(ok?240000:30000,result.retryAfter*1000u);
        }
        if(socket.subscribed() && seismicPending_ && static_cast<int32_t>(now-snapshotAt)>=0){
          seismicPending_=false;
          ambient::Region region{};xSemaphoreTake(lock_,portMAX_DELAY);region=disaster_.region;xSemaphoreGive(lock_);
          auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/seismic-snapshot",HTTP_METHOD_GET,body,32768,35000);
          auto snapshot=disasterStorage<ambient::SeismicSnapshot>();
          bool ok=snapshot&&result.status==200&&result.error==miruba::FetchError::None&&ambient::decodeSeismic(body,result.length,time(nullptr),region,*snapshot);
          xSemaphoreTake(lock_,portMAX_DELAY);
          if(ok&&generation==ambientGeneration_&&eewEnabled_&&!strcmp(region.revision,disaster_.region.revision)){seismic_=snapshot;++disasterRevision_;mergeTsunami(snapshot->current,snapshot->currentCount,region,false,time(nullptr));}
          xSemaphoreGive(lock_);
          if(!ok)seismicPending_=true;
          snapshotAt=millis()+std::max<uint32_t>(60000,result.retryAfter*1000u);
        }
      }
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
  void disasterNetwork() {
    constexpr size_t capacity = 32768;
    auto* body = static_cast<uint8_t*>(heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    auto* value = static_cast<ambient::WeatherAlerts*>(heap_caps_malloc(sizeof(ambient::WeatherAlerts), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!body || !value) { heap_caps_free(body); heap_caps_free(value); return; }
    new (value) ambient::WeatherAlerts{};
    uint32_t generation = 0, due = 0, failures = 0, typhoonAt = 0, typhoonFailures = 0;
    bool eligibleBefore = false, nightBefore = false;
    AmbientEndpoint endpoint{};
    for (;;) {
      const uint32_t now = millis();
      if (generation != ambientGeneration_) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        endpoint = ambientEndpoint_;
        generation = ambientGeneration_;
        xSemaphoreGive(lock_);
        due = typhoonAt = now; failures = typhoonFailures = 0;
      }
      const bool night = night_;
      const bool eligible = endpoint.configured() && trusted_ && !ambientAuthBlocked_ && weatherAlertsEnabled_ &&
                            WiFi.status() == WL_CONNECTED && (!night || alertNightPolling_);
      if (eligible && (!eligibleBefore || (nightBefore && !night))) due = typhoonAt = now;
      eligibleBefore = eligible; nightBefore = night;
      if (eligible && static_cast<int32_t>(now - due) >= 0) {
        auto result = fetchApiGated(endpoint.transportConfig(), "/v1/pixovue/weather-alerts", HTTP_METHOD_GET, body, capacity, 20000);
        if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
        uint32_t interval = night ? 600000 : 300000;
        if (result.status == 200 && result.error == miruba::FetchError::None) {
          if (ambient::decodeWeatherAlerts(body, result.length, time(nullptr), *value)) {
            // The API may return an already-aged cache entry. Schedule the
            // next successful refresh just after its expiry instead of
            // adding a full polling interval after receipt. Keep a small
            // floor to avoid request loops if expiry is already due.
            if (value->meta.available && !value->meta.stale) {
              const int64_t remaining = value->meta.expiresAt - static_cast<int64_t>(time(nullptr));
              if (remaining > 0) interval = std::min(interval, std::max<uint32_t>(10000u, static_cast<uint32_t>(std::min<int64_t>(remaining, 86400) * 1000 + 1000)));
              else interval = 10000u;
            } else if (value->meta.stale && result.retryAfter) {
              interval = std::max<uint32_t>(60000u, std::min<uint32_t>(86400u, result.retryAfter) * 1000u);
            }
            xSemaphoreTake(lock_, portMAX_DELAY);
            if (generation == ambientGeneration_ && weatherAlertsEnabled_) {
              if (!value->meta.available) {
                const bool areaUnknown = !strcmp(value->reason, "location_unavailable") || !strcmp(value->reason, "location_accuracy_unknown") ||
                  !strcmp(value->reason, "ambiguous_area") || !strcmp(value->reason, "unresolved_boundary_or_water") || !strcmp(value->reason, "disabled");
                if (areaUnknown) { disaster_.~DisasterState(); new (&disaster_) ambient::DisasterState{}; disaster_.alerts = *value; }
                else { disaster_.alerts.meta.stale = true; disaster_.interruptPending = false; }
                if (!strcmp(value->reason, "disabled")) interval = 1800000;
              } else ambient::reduceAlerts(disaster_, *value);
              ++disasterRevision_;
            }
            xSemaphoreGive(lock_);
          } else result.error = miruba::FetchError::Protocol;
        }
        if (result.error != miruba::FetchError::None || result.status != 200) {
          xSemaphoreTake(lock_, portMAX_DELAY);
          if (generation == ambientGeneration_ && disaster_.hasAlerts) {
            disaster_.alerts.meta.stale = true; disaster_.interruptPending = false; ++disasterRevision_;
          }
          xSemaphoreGive(lock_);
        }
        due = millis() + backoff(result, failures, interval);
      }
      if(eligible && static_cast<int32_t>(millis()-typhoonAt)>=0){
        auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/typhoons",HTTP_METHOD_GET,body,capacity,25000);
        auto snapshot=disasterStorage<ambient::TyphoonSnapshot>();
        bool ok=snapshot&&result.status==200&&result.error==miruba::FetchError::None&&ambient::decodeTyphoons(body,result.length,time(nullptr),*snapshot);
        if(result.status==401||result.status==403)ambientAuthBlocked_=true;
        if(ok){xSemaphoreTake(lock_,portMAX_DELAY);if(generation==ambientGeneration_&&weatherAlertsEnabled_){typhoons_=snapshot;++disasterRevision_;}xSemaphoreGive(lock_);}
        else result.error=miruba::FetchError::Protocol;
        typhoonAt=millis()+backoff(result,typhoonFailures,900000);
      }
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
  void applyAmbientEndpoint(const AmbientEndpoint& candidate) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    ambientEndpoint_ = candidate;
    shared_.weather = {};
    shared_.weatherFetchedAt = 0;
    shared_.restrictions.~TrafficIncidentSnapshot();
    new (&shared_.restrictions) tab5::TrafficIncidentSnapshot{};
    shared_.traffic.~TrafficSnapshot();
    new (&shared_.traffic) tab5::TrafficSnapshot{};
    trafficIncidentsHttp_ = 0;
    trafficRateLimited_ = false; trafficRetryDeadlineMs_ = 0;
    shared_.indoor = ambient::Indoor{};
    shared_.news.~News();
    new (&shared_.news) ambient::News{};
    lastNewsId_[0] = 0;
    newsSeenCount_ = 0;
    shared_.journey = ambient::Journey{};
    shared_.journeyMap.reset();
    shared_.journeyMapSize = 0;
    shared_.journeyMapId[0] = 0;
    shared_.astronomy = ambient::Astronomy{};
    shared_.cost = ambient::Cost{};
    disaster_.~DisasterState(); new (&disaster_) ambient::DisasterState{};
    eewState_.clear(); eewNotice_={}; ++eewGeneration_; ++audioGeneration_;
    typhoons_.reset(); seismic_.reset();liveQuake_.reset();liveTsunami_.reset();seismicInterrupt_=false;
    ++disasterRevision_;
    ++ambientGeneration_;
    ++shared_.revision;
    xSemaphoreGive(lock_);
    dirty_ = true;
  }
  bool enabled(SceneId id) const {
    for (const auto& e : settings_.rotation)
      if (e.id == id) return e.enabled;
    return false;
  }
  void applyConfig(const miruba::DeviceConfig& candidate) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    config_ = candidate;
    shared_.board.~Board();
    new (&shared_.board) tab5::Board{};
    shared_.favorites = {};
    shared_.charts.fill(FavoriteChart{});
    shared_.status = "設定待ち";
    ++shared_.revision;
    ++generation_;
    ++ambientGeneration_;
    xSemaphoreGive(lock_);
    dirty_ = true;
  }
  const miruba::WifiCredential* savedWifi(const char* ssid) const {
    for (unsigned i = 0; i < config_.wifiCount; ++i)
      if (!strcmp(config_.wifi[i].ssid, ssid)) return &config_.wifi[i];
    return nullptr;
  }
  void openWifi() {
#ifndef PIXOVUE_FIXTURE
    wifiUi_.open();
    wifiUi_.scanning = true;
    wifiWork_ = WifiWork::Scan;
    dirty_ = true;
#else
    editNotice_ = "開発用ビルドではWi-Fi無効";
#endif
  }
  void serviceWifi() {
    const auto work = wifiWork_.load();
    if (work == WifiWork::ScanReady || work == WifiWork::ScanFailed) {
      wifiUi_.scanning = false;
      wifiUi_.count = work == WifiWork::ScanReady ? scannedCount_ : 0;
      for (unsigned i = 0; i < wifiUi_.count; ++i) {
        wifiUi_.networks[i] = scanned_[i];
        wifiUi_.networks[i].saved = savedWifi(scanned_[i].ssid) != nullptr;
      }
      wifiUi_.notice = work == WifiWork::ScanFailed ? "スキャンに失敗しました" : nullptr;
      wifiWork_ = WifiWork::Idle;
      dirty_ = true;
    } else if (work == WifiWork::Joined || work == WifiWork::JoinFailed) {
      bool saved = false;
      if (work == WifiWork::Joined) {
        auto candidate = config_;
        candidate.wifiCount = 1;
        candidate.wifi[0] = pendingWifi_;
        for (unsigned i = 0; i < config_.wifiCount && candidate.wifiCount < 3; ++i)
          if (strcmp(config_.wifi[i].ssid, pendingWifi_.ssid))
            candidate.wifi[candidate.wifiCount++] = config_.wifi[i];
        saved = candidate.token[0] ? configStore_.save(candidate, candidate) == miruba::ConfigStore::Save::OK
                                   : configStore_.saveInitialWifi(pendingWifi_);
        if (saved) applyConfig(candidate);
        volatile auto* bytes = reinterpret_cast<volatile uint8_t*>(&candidate);
        for (size_t i = 0; i < sizeof candidate; ++i) bytes[i] = 0;
      }
      if (saved) {
        wifiUi_.page = miruba::WifiSettings::Page::Closed;
        editAt_ = millis();
      } else {
        wifiUi_.page = miruba::WifiSettings::Page::Password;
        wifiUi_.notice = "接続または保存に失敗しました";
        generation_++;
      }
      volatile auto* bytes = reinterpret_cast<volatile uint8_t*>(&pendingWifi_);
      for (size_t i = 0; i < sizeof pendingWifi_; ++i) bytes[i] = 0;
      wifiWork_ = WifiWork::Idle;
      dirty_ = true;
    }
  }
  void wifiInput(int x, int y) {
    if (wifiWork_.load() != WifiWork::Idle) return;
    const auto input = wifiUi_.tap(x, y);
    using Action = miruba::WifiSettings::Action;
    if (input.action == Action::Back) {
      if (wifiUi_.page == miruba::WifiSettings::Page::Password)
        wifiUi_.showList();
      else
        wifiUi_.page = miruba::WifiSettings::Page::Closed;
    } else if (input.action == Action::Scan) {
      wifiUi_.scanning = true;
      wifiWork_ = WifiWork::Scan;
    } else if (input.action == Action::Select)
      wifiUi_.choose(input.index);
    else if (input.action == Action::Submit || input.action == Action::UseSaved) {
      if (wifiUi_.selected >= wifiUi_.count) return;
      const auto& ap = wifiUi_.networks[wifiUi_.selected];
      strlcpy(pendingWifi_.ssid, ap.ssid, sizeof pendingWifi_.ssid);
      const auto* saved = savedWifi(ap.ssid);
      strlcpy(pendingWifi_.password,
              input.action == Action::UseSaved && saved ? saved->password : wifiUi_.password,
              sizeof pendingWifi_.password);
      if (!miruba::ConfigStore::validWifiCredential(pendingWifi_)) {
        wifiUi_.notice = "パスワードを確認してください";
        dirty_ = true;
        return;
      }
      wifiUi_.clearPassword();
      wifiUi_.page = miruba::WifiSettings::Page::Connecting;
      wifiWork_ = WifiWork::Join;
    }
    dirty_ = true;
  }
#ifdef PIXOVUE_FIXTURE
  static std::string isoFixtureTime(int64_t at){time_t value=at;struct tm t{};gmtime_r(&value,&t);char text[25]{};strftime(text,sizeof(text),"%Y-%m-%dT%H:%M:%SZ",&t);return text;}
  void disasterFixture(const char* mode) {
    const int64_t now=time(nullptr);
    auto& a=disaster_.alerts;
    a.~WeatherAlerts();new(&a)ambient::WeatherAlerts{};
    a.meta.available=true;a.meta.observedAt=a.meta.fetchedAt=now;a.meta.expiresAt=now+300;
    strlcpy(a.areaName,"開発用合成地域",sizeof(a.areaName));strlcpy(a.issuer,"開発用合成データ",sizeof(a.issuer));
    strlcpy(a.revision,"fixture",sizeof(a.revision)); a.fixed=true;disaster_.hasAlerts=true;
    if(!strcmp(mode,"ADVISORY")||!strcmp(mode,"WARNING")||!strcmp(mode,"MULTIPLE")||!strcmp(mode,"STALE")){
      a.count=a.total=!strcmp(mode,"MULTIPLE")?3:1;
      for(size_t i=0;i<a.count;++i){auto& x=a.alerts[i];snprintf(x.key,sizeof(x.key),"fixture-%zu",i);
        strlcpy(x.name,i==0?(!strcmp(mode,"ADVISORY")?"レベル２大雨注意報":"レベル４大雨危険警報"):i==1?"雷注意報":"強風注意報",sizeof(x.name));
        strlcpy(x.target,a.areaName,sizeof(x.target));x.severity=i==0&&strcmp(mode,"ADVISORY")?3:1;x.level=x.severity>=3?4:2;x.issuedAt=now;
      }
      if(!strcmp(mode,"STALE"))a.meta.stale=true;
    } else if(!strcmp(mode,"UNAVAILABLE")){a.meta.available=false;a.meta.partial=true;}
    settings_.disaster.weatherAlertsEnabled=true;weatherMap_=typhoonMap_=false;disasterDetail_=true;disasterTab_=disasterPage_=0;disasterDetailUntil_=0;
    if(!strcmp(mode,"BANNER")){disasterDetail_=false;a.count=a.total=1;a.alerts[0].severity=2;strlcpy(a.alerts[0].name,"レベル３大雨警報",sizeof(a.alerts[0].name));}
    if(!strcmp(mode,"TYPHOON")){auto t=disasterStorage<ambient::TyphoonSnapshot>();if(t){t->meta=a.meta;t->complete=true;t->count=t->activeCount=1;auto& storm=t->storms[0];strlcpy(storm.name,"合成台風",sizeof(storm.name));strlcpy(storm.classification,"強い",sizeof(storm.classification));storm.count=1;auto& point=storm.points[0];strlcpy(point.label,"実況",sizeof(point.label));strlcpy(point.center,"南の海上（合成）",sizeof(point.center));point.pressure=960;point.wind=40;point.coordinates=true;point.latitude=25.2;point.longitude=137.3;point.stormRadius=90;storm.count=2;storm.points[1]=point;strlcpy(storm.points[1].label,"24時間後（合成）",sizeof(storm.points[1].label));storm.points[1].latitude=28.3;storm.points[1].longitude=136.8;storm.points[1].radius=180;storm.points[1].stormRadius=-1;typhoons_=t;}disasterTab_=1;}
    if(!strcmp(mode,"QUAKE")||!strcmp(mode,"TSUNAMI")){
      auto l=disasterStorage<ambient::LiveSeismic>();if(l){l->valid=true;l->reported=now;
        if(!strcmp(mode,"QUAKE")){strlcpy(l->quake.hypocenter,"合成震央",sizeof(l->quake.hypocenter));strlcpy(l->quake.maxIntensity,"5弱",sizeof(l->quake.maxIntensity));strlcpy(l->quake.localName,"合成地域",sizeof(l->quake.localName));strlcpy(l->quake.localIntensity,"4",sizeof(l->quake.localIntensity));l->quake.localObserved=true;liveQuake_=l;disasterTab_=2;}
        else{l->tsunami=true;l->areaCount=1;l->areas[0].active=true;strlcpy(l->areas[0].kindCode,"51",sizeof(l->areas[0].kindCode));strlcpy(l->areas[0].name,"合成沿岸",sizeof(l->areas[0].name));strlcpy(l->areas[0].kind,"津波警報",sizeof(l->areas[0].kind));strlcpy(l->areas[0].wave,"高い（合成）",sizeof(l->areas[0].wave));liveTsunami_=l;disasterTab_=3;}}
    }
    if(!strcmp(mode,"HISTORY")||!strcmp(mode,"QUAKEMAP")){
      auto page=disasterStorage<history::Page>();auto detail=disasterStorage<history::Detail>();
      if(page&&detail){page->meta=a.meta;page->count=5;strlcpy(page->coverage,"partial",sizeof(page->coverage));strlcpy(page->coveredFrom,"2026-12-20T04:00:00Z",sizeof(page->coveredFrom));
        constexpr const char* places[]={"合成震央・東北沖","合成記録・山間部","合成記録・南西沖","合成記録・北部","合成記録・内陸"};constexpr const char* intensity[]={"4","1","2","3","1"};
        for(size_t i=0;i<page->count;++i){auto& e=page->entries[i];snprintf(e.id,sizeof(e.id),"synthetic-%zu",i);strlcpy(e.hypocenter,places[i],sizeof(e.hypocenter));strlcpy(e.intensity,intensity[i],sizeof(e.intensity));auto timestamp=isoFixtureTime(now-i*3600);strlcpy(e.occurred,timestamp.c_str(),sizeof(e.occurred));e.magnitude=3.5f+float(i)/3;e.depth=20+float(i)*5;}
        auto& e=page->entries[0];e.coordinates=true;e.latitude=38.15;e.longitude=141.3;strlcpy(e.local,"合成監視地域",sizeof(e.local));strlcpy(e.localIntensity,"2",sizeof(e.localIntensity));detail->event=e;detail->meta=a.meta;detail->count=5;
        const char* codes[]={"0410100","0420200","0420300","0420600","0420700"};for(size_t i=0;i<detail->count;++i){auto& o=detail->observations[i];strlcpy(o.code,codes[i],sizeof(o.code));strlcpy(o.unit,"municipality",sizeof(o.unit));snprintf(o.name,sizeof(o.name),"合成観測地域 %zu",i+1);strlcpy(o.intensity,intensity[i],sizeof(o.intensity));}
        historyPage_=page;historyDetail_=detail;selectedHistory_=e;++historyRevision_;disasterTab_=2;historyMap_=!strcmp(mode,"QUAKEMAP");historyOffset_=0;quakeViewportReady_=false;
      }
    }
    if(!strcmp(mode,"TSUNAMI")){auto page=disasterStorage<history::TsunamiPage>();if(page){page->meta=a.meta;page->count=1;strlcpy(page->coverage,"partial",sizeof(page->coverage));auto& e=page->entries[0];strlcpy(e.id,"synthetic-tsunami",sizeof(e.id));strlcpy(e.type,"VTSE41",sizeof(e.type));strlcpy(e.kind,"津波警報（合成）",sizeof(e.kind));strlcpy(e.area,"合成沿岸",sizeof(e.area));strlcpy(e.reported,isoFixtureTime(now).c_str(),sizeof(e.reported));e.areas=1;tsunamiHistory_=page;++historyRevision_;}}
    if(!strcmp(mode,"TSUNAMI")&&liveTsunami_){auto example=disasterStorage<ambient::LiveSeismic>();if(example){*example=*liveTsunami_;strlcpy(example->areas[0].code,"310",sizeof(example->areas[0].code));example->areas[0].local=true;example->areas[0].active=true;example->major=true;liveTsunami_=example;}tsunamiViewportReady_=false;}
    // Synthetic region uses an official reference point, never a private coordinate.
    disaster_.region.meta.available=true;strlcpy(disaster_.region.weatherCode,!strcmp(mode,"TSUNAMI")?"1220200":"0410001",sizeof(disaster_.region.weatherCode));strlcpy(disaster_.region.validUntil,"2099-01-01T00:00:00Z",sizeof(disaster_.region.validUntil));
    eewDetail_=false;
    if(!strcmp(mode,"EEW")||!strncmp(mode,"AUDIO",5)){displayedEew_={};displayedEew_.kind=eew::Kind::Warning;displayedEew_.target=eew::Target::In;strlcpy(displayedEew_.hypocenter,"合成震央",sizeof(displayedEew_.hypocenter));displayedEew_.reportedAt=now;displayedEew_.received=millis();eewDetail_=true;disasterDetail_=false;
      if(!strncmp(mode,"AUDIO",5)&&alarmQueue_){
        int volume=8;if(mode[5]==' ')volume=std::clamp(atoi(mode+6),0,40);
        AudioCommand alarm{static_cast<uint8_t>(volume),d1001::D1001Chime::Tone::Warning,audioGeneration_.load(),millis()+1000,true};xQueueSend(alarmQueue_,&alarm,0);
      }
    }
    if(!strcmp(mode,"EXIT")){disasterDetail_=eewDetail_=false;disaster_.hasAlerts=false;a.count=a.total=0;liveQuake_.reset();liveTsunami_.reset();typhoons_.reset();}
    ++disasterRevision_;dirty_=true;
  }
#endif
  // USB is available at first launch or from the settings screen; credentials are never printed.
#ifdef PIXOVUE_FIXTURE
  void infraFixture(){
    auto model=disasterStorage<infra::Snapshot>();auto detail=disasterStorage<infra::Detail>();if(!model||!detail)return;
    model->available=true;strlcpy(model->quality,"fresh",sizeof(model->quality));strlcpy(model->worldQuality,"fresh",sizeof(model->worldQuality));strlcpy(model->lastSuccess,"2026-12-21T06:20:00Z",sizeof(model->lastSuccess));strlcpy(model->worldLastSuccess,"2026-12-21T06:20:00Z",sizeof(model->worldLastSuccess));model->serviceCount=13;
    const char* ids[]={"aws","cloudflare","github","openai","gcp","azure","oci","vercel","anthropic","soracom","iijmio","softbank","docomo"};const char* names[]={"AWS","Cloudflare","GitHub","OpenAI","Google Cloud","Azure","OCI","Vercel","Anthropic","SORACOM","IIJmio","SoftBank","NTT DOCOMO"};
    for(size_t i=0;i<13;++i){auto& s=model->services[i];strlcpy(s.id,ids[i],sizeof(s.id));strlcpy(s.name,names[i],sizeof(s.name));strlcpy(s.severity,i==0?"major_outage":i==1?"degraded":"operational",sizeof(s.severity));strlcpy(s.quality,"fresh",sizeof(s.quality));strlcpy(s.lastSuccess,model->lastSuccess,sizeof(s.lastSuccess));strlcpy(s.scope,i==0?"東京　EC2・RDS":i==1?"Workers・D1":"対象範囲の発表なし",sizeof(s.scope));if(i==0)strlcpy(s.eventId,"training-aws-tokyo-event",sizeof(s.eventId));if(i==1)strlcpy(s.eventId,"training-cloudflare-event",sizeof(s.eventId));}
    const char* regionIds[]={"ap-northeast-1","ap-northeast-3","us-east-1","us-west-2","ap-southeast-1","eu-central-1","global","unknown"};const char* regionNames[]={"東京","大阪","バージニア北部","オレゴン","シンガポール","フランクフルト","グローバル","未特定"};model->regionCount=8;
    for(size_t i=0;i<8;++i){auto& r=model->regions[i];strlcpy(r.id,regionIds[i],sizeof(r.id));strlcpy(r.name,regionNames[i],sizeof(r.name));strlcpy(r.severity,i==0?"major_outage":i==6?"unknown":"operational",sizeof(r.severity));strlcpy(r.quality,"fresh",sizeof(r.quality));strlcpy(r.lastSuccess,model->lastSuccess,sizeof(r.lastSuccess));r.covered=5;if(i==0){r.affected=2;strlcpy(r.eventId,"training-aws-tokyo-event",sizeof(r.eventId));}}
    model->eventCount=2;auto& e=model->events[0];strlcpy(e.id,"training-apac-outage",sizeof(e.id));strlcpy(e.title,"訓練例　アジア太平洋の通信障害",sizeof(e.title));strlcpy(e.kind,"outage",sizeof(e.kind));strlcpy(e.severity,"major_outage",sizeof(e.severity));strlcpy(e.phase,"investigating",sizeof(e.phase));strlcpy(e.startedAt,"2026-12-21T06:00:00Z",sizeof(e.startedAt));strlcpy(e.updatedAt,"2026-12-21T06:15:00Z",sizeof(e.updatedAt));strlcpy(e.countries[0],"JP",4);strlcpy(e.countries[1],"KR",4);e.countryCount=2;strlcpy(e.regions[0],"東京",32);e.regionCount=1;strlcpy(e.services[0],"EC2",32);strlcpy(e.services[1],"RDS",32);e.serviceCount=2;
    auto& anomaly=model->events[1];strlcpy(anomaly.id,"training-us-anomaly",sizeof(anomaly.id));strlcpy(anomaly.title,"訓練例　通信トラフィック異常",sizeof(anomaly.title));strlcpy(anomaly.kind,"anomaly",sizeof(anomaly.kind));strlcpy(anomaly.severity,"degraded",sizeof(anomaly.severity));strlcpy(anomaly.phase,"monitoring",sizeof(anomaly.phase));strlcpy(anomaly.verification,"VERIFIED",sizeof(anomaly.verification));strlcpy(anomaly.countries[0],"US",4);anomaly.countryCount=1;strlcpy(anomaly.updatedAt,"2026-12-21T05:55:00Z",sizeof(anomaly.updatedAt));
    auto& cf=model->events[2];strlcpy(cf.id,"training-cloudflare-event",sizeof(cf.id));strlcpy(cf.title,"訓練例　Workers の一部機能",sizeof(cf.title));strlcpy(cf.kind,"outage",sizeof(cf.kind));strlcpy(cf.severity,"degraded",sizeof(cf.severity));strlcpy(cf.phase,"identified",sizeof(cf.phase));strlcpy(cf.countries[0],"JP",4);cf.countryCount=1;strlcpy(cf.services[0],"Workers",32);cf.serviceCount=1;strlcpy(cf.updatedAt,"2026-12-21T05:50:00Z",sizeof(cf.updatedAt));
    detail->event=e;strlcpy(detail->event.id,"training-aws-tokyo-event",sizeof(detail->event.id));strlcpy(detail->event.title,"訓練例　東京リージョンの障害",sizeof(detail->event.title));strlcpy(detail->event.kind,"incident",sizeof(detail->event.kind));detail->count=3;const char* times[]={"2026-12-21T05:45:00Z","2026-12-21T05:52:00Z","2026-12-21T06:20:00Z"};const char* texts[]={"訓練例です。東京リージョンの一部リソースでエラーを確認。","対象サービスを調査中。大阪リージョンへの影響はありません。","復旧作業を継続中。状態は訓練用データです。"};for(size_t i=0;i<3;++i){strlcpy(detail->updates[i].at,times[i],sizeof(detail->updates[i].at));strlcpy(detail->updates[i].text,texts[i],sizeof(detail->updates[i].text));}
    infraPublished_=model;infraDetailPublished_=detail;infraBaseline_=false;
  }
#endif
  void serviceSerial(uint32_t now) {
    if (serialSize_ && now - serialAt_ > 5000) {
      serialSize_ = 0;
      overflow_ = false;
      memset(serialLine_, 0, sizeof serialLine_);
    }
    for (int count = 0; count < 256 && platform_.serial().available(); ++count) {
      int c = platform_.serial().read();
      if (c < 0) break;
      serialAt_ = now;
      if (c == '\r') continue;
      if (c != '\n') {
        if (serialSize_ < sizeof serialLine_ - 1)
          serialLine_[serialSize_++] = char(c);
        else
          overflow_ = true;
        continue;
      }
      serialLine_[serialSize_] = 0;
      if (!overflow_ && !strcmp(serialLine_, "VERSION")) {
        const esp_app_desc_t* description = esp_app_get_description();
        platform_.serial().printf("PIXOVUE VERSION %s\n", description ? description->version : "unknown");
      } else if (!overflow_ && !strcmp(serialLine_, "OTASTATUS")) {
        const esp_app_desc_t* description = esp_app_get_description();
        ota::Offer offer{};
        xSemaphoreTake(lock_, portMAX_DELAY);
        offer = otaOffer_;
        const auto result = otaStatus_;
        const auto progress = otaProgress_;
        const bool offered = otaOfferValid_;
        xSemaphoreGive(lock_);
        const esp_partition_t* running = esp_ota_get_running_partition();
        const char* slot = running && running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 ? "ota_0" :
                           running && running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1 ? "ota_1" : "unknown";
        char previous[32]{};
        const bool hasPrevious = ota::previousSlotVersion(previous);
        platform_.serial().printf("PIXOVUE OTA current=%s slot=%s latest=%s profile=%s offered=%u busy=%u stage=%u bytes=%lu/%lu ready=%u pending_verify=%u rollback=%s result=%u\n",
          description ? description->version : "unknown", slot, offer.version[0] ? offer.version : "none", offer.version[0] ? offer.profile : (platform_.colorBits() == 24 ? "rgb888" : "rgb565"), unsigned(offered), unsigned(otaBusy_.load()),
          unsigned(progress.stage), static_cast<unsigned long>(progress.received), static_cast<unsigned long>(progress.total),
          unsigned(ota::updateReady()), unsigned(ota::bootPendingVerification()), hasPrevious ? previous : "none", unsigned(result));
      } else if (!overflow_ && !strcmp(serialLine_, "OTACHECK")) {
        const bool queued = queueOtaAction(OtaAction::Check);
        platform_.serial().printf("PIXOVUE OTA check=%s\n", queued ? "queued" : "not-ready-or-busy");
      } else if (!overflow_ && !strcmp(serialLine_, "OTACANCEL")) {
        otaCancelRequested_ = true;
        platform_.serial().println("PIXOVUE OTA cancel=requested");
      } else if (!overflow_ && !strncmp(serialLine_, "OTAINSTALL ", 11)) {
        bool matches = false;
        xSemaphoreTake(lock_, portMAX_DELAY);
        matches = otaOfferValid_ && !strcmp(serialLine_ + 11, otaOffer_.version);
        xSemaphoreGive(lock_);
        const bool queued = matches && queueOtaAction(OtaAction::Install);
        platform_.serial().printf("PIXOVUE OTA install=%s\n", queued ? "confirmed-and-queued" : "version-mismatch-or-not-ready");
      } else if (!overflow_ && !strncmp(serialLine_, "OTAROLLBACK ", 12)) {
        char previous[32]{};
        const bool matches = ota::previousSlotVersion(previous) && !strcmp(serialLine_ + 12, previous);
        const bool queued = matches && queueOtaAction(OtaAction::Rollback);
        platform_.serial().printf("PIXOVUE OTA rollback=%s\n", queued ? "confirmed-and-queued" : "version-mismatch-or-unavailable");
      } else if (!overflow_ && !strcmp(serialLine_, "STATUS")) {
        unsigned sceneMask = 0;
        for (unsigned i = 0; i < sizeof(available_) / sizeof(available_[0]); ++i)
          if (available_[i]) sceneMask |= 1u << i;
        platform_.serial().printf(
            "PIXOVUE wifi=%s scene=%s time=%s heap=%lu psram=%lu largest=%lu net_stack_min=%lu depth=%d "
            "frame_us=%lu transfer_us=%lu bytes=%lu fps_x10=%u diag=%d touch_us=%lu available=0x%x ambient=%s chime=%s\n",
            WiFi.status() == WL_CONNECTED ? "connected" : "offline", sceneName(controller_.scene()),
            trusted_ ? "synced" : "pending", (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
            (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
            (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
            (unsigned long)networkStackFree_.load(), platform_.colorBits(), (unsigned long)frameMicros_,
            (unsigned long)platform_.transferMicros(), (unsigned long)platform_.transferredBytes(),
            unsigned(measuredFps_ * 10), diagnosticOpen_ ? diagnosticPage_ : -1,
            (unsigned long)touchResponseMicros_, sceneMask,
            ambientAuthBlocked_ ? "auth-error" : ambientEndpoint_.configured() ? "configured" : "unconfigured",
            chimeFailed_ ? "unavailable" : chimeEnabled_ ? "enabled" : "off");
      }
      else if (!overflow_ && !strcmp(serialLine_, "SMARTSTATUS")) {
        size_t candidate=0;
        for(size_t i=0;i<kSceneCount;++i)if(available_[i]&&smartCachedInput_.priority[i]>smartCachedInput_.priority[candidate])candidate=i;
        platform_.serial().printf("PIXOVUE SMART enabled=%u scene=%s score=%u evidence=%lu suppressed=%u wait_sec=%lu last_shown_ms=%lu candidate=%s candidate_score=%u\n",
          unsigned(settings_.smartRotation.enabled),sceneName(controller_.scene()),unsigned(controller_.smartPriority()),
          (unsigned long)controller_.smartEvidence(),unsigned(smartCachedInput_.suppressed),
          (unsigned long)controller_.smartStarvationSec(available_),
          (unsigned long)controller_.lastShownAt(controller_.scene()),sceneName(static_cast<SceneId>(candidate)),
          unsigned(smartCachedInput_.priority[candidate]));
      }
      else if (!overflow_ && !strcmp(serialLine_, "RESETSTATUS")) {
        resetDiagnostics_.print(platform_.serial());
      }
#ifdef PIXOVUE_FIXTURE
      else if (!overflow_ && !strncmp(serialLine_,"DISASTER ",9)) {disasterFixture(serialLine_+9);platform_.serial().printf("PIXOVUE SYNTHETIC DISASTER OK selected_eew=%u selected_disaster=%u\n",unsigned(eewDetail_),unsigned(disasterDetail_));}
#endif
      else if (!overflow_ && !strcmp(serialLine_,"INFRASTATUS")) {
        xSemaphoreTake(lock_,portMAX_DELAY);
        unsigned logoTargets=0,logoReady=0,pageTargets=0,pageReady=0;size_t payloadBytes=0;
        const size_t pageStart=infraOffset_.load();
        if(infraPublished_)for(size_t i=0;i<infraPublished_->serviceCount;++i){
          const char* hash=infraPublished_->services[i].logoHash;
          if(!infra::validLogoHash(hash))continue;
          const bool ready=std::any_of(std::begin(infraLogos_),std::end(infraLogos_),[&](const auto& entry){return entry.bytes&&!strcmp(entry.hash,hash);});
          ++logoTargets;logoReady+=ready;
          if(i>=pageStart&&i<pageStart+12){++pageTargets;pageReady+=ready;}
        }
        for(const auto& entry:infraLogos_)if(entry.bytes)payloadBytes+=entry.size;
        platform_.serial().printf("PIXOVUE INFRA view=%u services=%u regions=%u events=%u page=%u http=%d gate_waits=%u mask=%x internal_largest=%lu logos=%u detail_ready=%u detail_failed=%u logo_targets=%u logo_ready=%u page_targets=%u page_ready=%u logo_downloads=%u logo_payload_bytes=%lu\n",unsigned(infraView_),unsigned(infraPublished_?infraPublished_->serviceCount:0),unsigned(infraPublished_?infraPublished_->regionCount:0),unsigned(infraPublished_?infraPublished_->eventCount:0),unsigned(pageStart/12+1),infraHttp_.load(),infraGateWaits_.load(),unsigned(ambientEnabledMask_.load()),(unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),unsigned(std::count_if(std::begin(infraLogos_),std::end(infraLogos_),[](auto const& entry){return bool(entry.bytes);})),unsigned(infraDetailReady_),unsigned(infraDetailFailed_),logoTargets,logoReady,pageTargets,pageReady,infraLogoDownloads_,static_cast<unsigned long>(payloadBytes));
        xSemaphoreGive(lock_);
      }
      else if (!overflow_ && !strcmp(serialLine_,"HEALTHSTATUS")) {
        xSemaphoreTake(lock_,portMAX_DELAY);
        const auto snapshot=internetHealthPublished_;
        const auto detail=internetHealthDetail_;
        const auto* family=detail&&!strcmp(detail->code,internetHealthCountry_)?(internetHealthIpv6_?&detail->v6.region:&detail->v4.region):nullptr;
        const auto windowEnd=detail&&!strcmp(detail->code,internetHealthCountry_)?(internetHealthIpv6_?detail->v6.windowEnd:detail->v4.windowEnd):0;
        const unsigned roots=family?unsigned(std::count_if(std::begin(family->roots),std::end(family->roots),[](const auto& root){return root.measurement!=0;})):0;
        platform_.serial().printf("PIXOVUE HEALTH enabled=%u countries=%u unavailable=%u stale=%u synthetic=%u selected=%s af=%u root=%u roots=%u quality=%u state=%u window_end=%lld fetched_at=%lld http=%d decoded=%u\n",
          unsigned(enabled(SceneId::InternetHealth)),unsigned(snapshot?snapshot->count:0),unsigned(!snapshot||snapshot->unavailable),unsigned(windowEnd&&time(nullptr)-windowEnd>1800),unsigned(snapshot&&snapshot->synthetic),internetHealthCountry_,internetHealthIpv6_?6u:4u,unsigned(internetHealthRoot_),roots,unsigned(family?family->quality:internet_health::Quality::Unknown),unsigned(family?family->state:internet_health::State::Unknown),static_cast<long long>(windowEnd),static_cast<long long>(snapshot?snapshot->fetchedAt:0),internetHealthHttp_.load(),unsigned(internetHealthDecoded_.load()));
        xSemaphoreGive(lock_);
      }
#ifdef PIXOVUE_FIXTURE
      else if(!overflow_&&!strncmp(serialLine_,"INFRA ",6)){
        const char* name=serialLine_+6;
        for(size_t i=0;i<settings_.rotation.size()&&controller_.scene()!=SceneId::Infra;++i)controller_.previous(now,available_);
        if(!controller_.paused())controller_.togglePause(now);
        if(!strcmp(name,"LIST"))infraView_=infra::View::Services;
        else if(!strcmp(name,"WORLD"))infraView_=infra::View::World;
        else if(!strcmp(name,"AWS"))infraView_=infra::View::Aws;
        else if(!strcmp(name,"DETAIL")){xSemaphoreTake(lock_,portMAX_DELAY);if(infraDetailPublished_)openInfraDetailLocked(infraDetailPublished_->event.id,infra::View::Services);xSemaphoreGive(lock_);}
        dirty_=true;platform_.serial().println("PIXOVUE INFRA OK");
      }
#endif
      else if (!overflow_ && !strcmp(serialLine_,"AUDIOSTATUS")) {
        platform_.serial().printf("PIXOVUE AUDIO warning=%s samples=%lu custom_completed=%lu failed=%u\n",
            customWarningSamples_.load() ? "custom" : "synthetic",
            static_cast<unsigned long>(customWarningSamples_.load()),
            static_cast<unsigned long>(customWarningPlays_.load()), unsigned(chimeFailed_.load()));
      }
      else if (!overflow_ && !strcmp(serialLine_,"DISASTERSTATUS")) {
        unsigned landPaths=0, observationCount=0;
        if(disasterDetail_&&disasterTab_==2&&historyMap_&&quakeViewportReady_){
          const auto bounds=disaster_map::effective(quakeViewport_,736,465);
          for(const auto& path:disaster_map::assets::paths)
            if(path.kind==0&&disaster_map::intersects(bounds,path))++landPaths;
          if(shownHistoryDetail_&&!strcmp(shownHistoryDetail_->event.id,selectedHistory_.id))
            observationCount=unsigned(shownHistoryDetail_->count);
        }
        const unsigned reason=eewReasonCode_.load();const char* reasonText=reason==1?"receiving":reason==2?"subscribing":reason==3?"disconnected":reason==4?"invalid-json":reason==5?"subscription-incomplete":reason==6?"pong-failed":reason==7?"transport-error":reason==8?"ticket-rejected":reason==9?"ticket-http-error":reason==10?"disabled":reason==11?"time-untrusted":reason==12?"endpoint-missing":reason==13?"auth-blocked":reason==14?"wifi-offline":reason==15?"server-closed":"starting";
        platform_.serial().printf("PIXOVUE disaster_available=%u active=%u stale=%u detail=%u tab=%d eew=%s eew_reason=%s eew_http=%d eew_error=%u eew_detail=%u rendered=%s history_map=%u last_known=%u region_last_known=%u map_land_paths=%u map_observations=%u partial=%u fetched_at=%lld expires_at=%lld\n",unsigned(displayedAlerts_.meta.available),unsigned(displayedAlerts_.count),unsigned(!disasterFresh_),disasterDetail_,disasterTab_,eewConnected_?"connected":"offline",reasonText,eewTicketStatus_.load(),unsigned(eewTicketError_.load()),unsigned(eewDetail_),renderedView_,unsigned(historyMap_),unsigned(displayedAlerts_.lastKnown),unsigned(displayedRegion_.lastKnown),landPaths,observationCount,unsigned(displayedAlerts_.meta.partial),static_cast<long long>(displayedAlerts_.meta.fetchedAt),static_cast<long long>(displayedAlerts_.meta.expiresAt));
      } else if (!overflow_ && !strcmp(serialLine_, "MAPSTATUS")) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        const bool ready = shared_.journeyMap && !strcmp(shared_.journey.mapId, shared_.journeyMapId);
        const auto bytes = ready ? shared_.journeyMapSize : 0;
        const auto points = shared_.journey.pointCount;
        xSemaphoreGive(lock_);
        platform_.serial().printf("PIXOVUE MAP ready=%d bytes=%lu points=%lu\n", ready,
                                  (unsigned long)bytes, (unsigned long)points);
      } else if (!overflow_ && !strcmp(serialLine_, "SCENESTATUS")) {
        const time_t now = time(nullptr);
        const std::string hour = localDate(now) + "T" + clockText(now);
        const auto date = localDate(now);
        unsigned hourly = 0, daily = 0, markets = 0, charts = 0, history = 0, trafficRoutes = 0;
        xSemaphoreTake(lock_, portMAX_DELAY);
        for (unsigned i = 0; i < shared_.weather.hourlyCount; ++i) hourly += hour <= shared_.weather.hourly[i].time;
        for (unsigned i = 0; i < shared_.weather.dailyCount; ++i) daily += date <= shared_.weather.daily[i].date;
        for (unsigned i = 0; i < shared_.board.quoteCount; ++i) {
          markets += shared_.board.quotes[i].hasPrice;
          charts += shared_.board.quotes[i].seriesCount >= 2;
        }
        for (unsigned i = 0; i < shared_.favorites.count; ++i) {
          markets += shared_.favorites.items[i].hasPrice;
          charts += shared_.charts[i].count >= 2;
        }
        for (unsigned i = 0; i < shared_.indoor.historyCount; ++i)
          history += shared_.indoor.history[i].temperatureValid;
        for (unsigned i = 0; i < shared_.traffic.routeCount; ++i)
          trafficRoutes += shared_.traffic.routes[i].status == tab5::TrafficRouteStatus::Ok;
        const unsigned news = shared_.news.itemCount;
        const bool indoor = shared_.indoor.temperatureValid || shared_.indoor.humidityValid;
        const auto earth=earthPublished_;const auto air=airQualityPublished_;const auto space=spaceWeatherPublished_;
        xSemaphoreGive(lock_);
        platform_.serial().printf("PIXOVUE SCENES hourly=%u daily=%u markets=%u charts=%u indoor=%d history=%u news=%u traffic_enabled=%d routes=%u\n",
                                  hourly, daily, markets, charts, indoor, history, news, trafficEnabled_.load(), trafficRoutes);
        platform_.serial().printf("PIXOVUE MONITORS earth=%d events=%u earth_at=%lld air=%d air_points=%u air_at=%lld space=%d kp=%d xray=%d solar_wind=%d aurora=%d space_at=%lld\n",
          unsigned(earth&&earth->meta.available),unsigned(earth?earth->count:0),static_cast<long long>(earth?earth->meta.fetchedAt:0),
          unsigned(air&&air->meta.available),unsigned(air?air->count:0),static_cast<long long>(air?air->meta.fetchedAt:0),
          unsigned(space&&space->meta.available),unsigned(space&&space->kp.valid),unsigned(space&&space->xrayValid),unsigned(space&&space->solarWindValid),unsigned(space&&space->auroraValid),static_cast<long long>(space?space->meta.fetchedAt:0));
      } else if (!overflow_ && !strcmp(serialLine_, "DAILYSTATUS")) {
        xSemaphoreTake(lock_,portMAX_DELAY);
        const auto rail=railwayPublished_;const auto fuel=fuelPricesPublished_;const auto living=costOfLivingPublished_;const auto outdoor=outdoorPublished_;
        unsigned cpiYoy=0;
        if(living){for(size_t i=0;i<living->cpiSeriesCount;++i)cpiYoy+=living->cpiSeries[i].yearOverYearValid;}
        platform_.serial().printf("PIXOVUE DAILY transit=%u transit_at=%lld coverage=%u national_events=%u region_routes=%u region_page=%u/%u favorites=%u registry=%u fuel=%u fuel_at=%lld products=%u comparison=%u history=%u cost=%u cost_at=%lld cards=%u cpi=%u cpi_history=%u cpi_yoy=%u selected_history=%u outdoor=%u outdoor_at=%lld hours=%u uv_days=%u wbgt=%u alert=%u query_revision=%lu rail_page=%lu\n",
          unsigned(enabled(SceneId::Transit)),static_cast<long long>(rail?rail->meta.fetchedAt:0),unsigned(rail?rail->coverageCount:0),unsigned(rail?rail->nationwideCount:0),unsigned(rail?rail->region.routeCount:0),unsigned(rail?rail->region.page+1:0),unsigned(rail?rail->region.pageCount:0),unsigned(rail?rail->favoriteRouteCount:0),unsigned(rail&&rail->staticRegistry.available),
          unsigned(enabled(SceneId::FuelPrices)),static_cast<long long>(fuel?fuel->meta.fetchedAt:0),unsigned(fuel?fuel->productCount:0),unsigned(fuel?fuel->comparisonCount:0),unsigned(fuel?fuel->historyCount:0),unsigned(enabled(SceneId::CostOfLiving)),static_cast<long long>(living?living->meta.fetchedAt:0),unsigned(living?living->cardCount:0),unsigned(living?living->cpiSeriesCount:0),unsigned(living?living->cpiHistoryCount:0),cpiYoy,unsigned(living?living->selectedSeries.count:0),unsigned(enabled(SceneId::OutdoorConditions)),static_cast<long long>(outdoor?outdoor->meta.fetchedAt:0),unsigned(outdoor?outdoor->weather.hourCount:0),unsigned(outdoor?outdoor->weather.dailyUvMaxCount:0),unsigned(outdoor&&outdoor->wbgtObserved.valueValid),unsigned(outdoor&&outdoor->alert.level[0]),static_cast<unsigned long>(dailyQueryRevision_.load()),static_cast<unsigned long>(dailyRailServerPage_.load()));
        xSemaphoreGive(lock_);
      } else if (!overflow_ && !strcmp(serialLine_, "TRAFFICSTATUS")) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        const bool nearby = !strcmp(shared_.restrictions.common.profileId, "nearby");
        const unsigned nearbyCount = shared_.restrictions.roadCount;
        const bool counts = shared_.restrictions.hasCounts;
        xSemaphoreGive(lock_);
        platform_.serial().printf("PIXOVUE TRAFFIC profiles_http=%d routes_http=%d incidents_http=%d nearby=%d nearby_roads=%u counts=%d\n",
            0, 0, trafficIncidentsHttp_.load(), nearby, nearbyCount, counts);
      } else if (!overflow_ && !strcmp(serialLine_, "COSTSTATUS")) {
        platform_.serial().printf("PIXOVUE COST ready=%d enabled=%d\n",
                                   available_[static_cast<unsigned>(SceneId::Cost)], enabled(SceneId::Cost));
      } else if (!overflow_ && !strcmp(serialLine_, "DEVICESTATUS")) {
        platform_.serial().printf("PIXOVUE DEVICE battery=%d charging=%d wifi=%s bars=%d mini_time=%d\n",
                                  deviceStatus_.batteryPercent, deviceStatus_.charging,
                                  deviceStatus_.wifiConnected ? "connected" : "offline",
                                  deviceStatus_.wifiBars, deviceStatus_.showTime);
      } else if (!overflow_ && !strcmp(serialLine_, "DIAG")) {
        diagnosticOpen_ = true;
        diagnosticPage_ = 0;
        dirty_ = true;
        platform_.serial().println("PIXOVUE DIAG 0");
      } else if (!overflow_ && !strncmp(serialLine_, "DIAG ", 5)) {
        if (!strcmp(serialLine_ + 5, "EXIT")) {
          diagnosticOpen_ = false;
          dirty_ = true;
          platform_.serial().println("PIXOVUE DIAG EXIT");
        } else if (serialSize_ == 6 && serialLine_[5] >= '0' && serialLine_[5] <= '2') {
          diagnosticOpen_ = true;
          diagnosticPage_ = serialLine_[5] - '0';
          dirty_ = true;
          platform_.serial().printf("PIXOVUE DIAG %d\n", diagnosticPage_);
        }
      } else if (!overflow_ && (settingsOpen_ || !config_.token[0]) && !strncmp(serialLine_, "SET ", 4)) {
        miruba::DeviceConfig candidate{};
        auto result =
            configStore_.save(reinterpret_cast<uint8_t*>(serialLine_ + 4), serialSize_ - 4, candidate);
        if (result == miruba::ConfigStore::Save::OK) {
          applyConfig(candidate);
          platform_.serial().println("PIXOVUE OK");
        } else
          platform_.serial().println("PIXOVUE ERR CONFIG");
        volatile auto* sensitive = reinterpret_cast<volatile uint8_t*>(&candidate);
        for (size_t i = 0; i < sizeof candidate; ++i) sensitive[i] = 0;
      } else if (!overflow_ && (settingsOpen_ || !config_.token[0]) &&
                 !strncmp(serialLine_, "ENDPOINT ", 9)) {
        miruba::DeviceConfig candidate{};
        auto result = configStore_.saveEndpoint(reinterpret_cast<uint8_t*>(serialLine_ + 9), serialSize_ - 9,
                                                config_, candidate);
        if (result == miruba::ConfigStore::Save::OK) {
          applyConfig(candidate);
          platform_.serial().println("PIXOVUE OK");
        } else
          platform_.serial().println("PIXOVUE ERR ENDPOINT");
        volatile auto* bytes = reinterpret_cast<volatile uint8_t*>(&candidate);
        for (size_t i = 0; i < sizeof candidate; ++i) bytes[i] = 0;
      } else if (!overflow_ && (settingsOpen_ || !ambientEndpoint_.configured()) && !strncmp(serialLine_, "AMBIENT ", 8)) {
        AmbientEndpoint candidate{};
        const bool saved = !strcmp(serialLine_ + 8, "CLEAR") ? AmbientEndpoint::clear() :
                           AmbientEndpoint::save(serialLine_ + 8, serialSize_ - 8, candidate);
        if (saved) {
          applyAmbientEndpoint(candidate);
          platform_.serial().println("PIXOVUE OK");
        } else platform_.serial().println("PIXOVUE ERR AMBIENT");
      } else if (!overflow_ && settingsOpen_ && !strncmp(serialLine_, "SETTINGS ", 9)) {
        Settings candidate;
        if (decodeSettings(serialLine_ + 9, serialSize_ - 9, candidate) && settingsStore_.save(candidate)) {
          settings_ = candidate;
          draft_ = candidate;
          controller_.apply(settings_);
          refreshSceneSettings();
          dirty_ = true;
          platform_.serial().println("PIXOVUE OK");
        } else
          platform_.serial().println("PIXOVUE ERR SETTINGS");
      } else
        platform_.serial().println("PIXOVUE ERR COMMAND");
      memset(serialLine_, 0, sizeof serialLine_);
      serialSize_ = 0;
      overflow_ = false;
    }
  }
  bool newsItemValid(const ambient::News::Item& item, time_t now) const {
    return item.id[0] && notExpired(item.ingestedAt, now, 86400);
  }
  const ambient::News::Item* currentNews(time_t now) const {
    for (unsigned i = 0; i < shared_.news.itemCount; ++i) {
      const auto& item = shared_.news.items[i];
      if (newsItemValid(item, now) && !strcmp(item.id, lastNewsId_)) return &item;
    }
    return nullptr;
  }
  void selectNewsLocked(time_t now) {
    auto seen = [&](const char* id) {
      for (unsigned i = 0; i < newsSeenCount_; ++i)
        if (!strcmp(id, newsSeen_[i])) return true;
      return false;
    };
    const ambient::News::Item* first = nullptr;
    const ambient::News::Item* selected = nullptr;
    for (unsigned i = 0; i < shared_.news.itemCount; ++i) {
      const auto& item = shared_.news.items[i];
      if (!newsItemValid(item, now)) continue;
      if (!first) first = &item;
      if (!seen(item.id)) { selected = &item; break; }
    }
    if (!selected || newsSeenCount_ >= 10) {
      newsSeenCount_ = 0;
      if (!selected) selected = first;
    }
    if (selected) {
      strlcpy(lastNewsId_, selected->id, sizeof lastNewsId_);
      strlcpy(newsSeen_[newsSeenCount_++], selected->id, sizeof newsSeen_[0]);
    } else lastNewsId_[0] = 0;
  }
  void changeNews(time_t now) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    selectNewsLocked(now);
    xSemaphoreGive(lock_);
  }
  void availability(time_t now) {
    std::fill(std::begin(available_), std::end(available_), false);
    available_[0] = true;
    available_[static_cast<unsigned>(SceneId::InternetHealth)] = enabled(SceneId::InternetHealth);
    available_[static_cast<unsigned>(SceneId::Earth)] = enabled(SceneId::Earth);
    available_[static_cast<unsigned>(SceneId::AirQuality)] = enabled(SceneId::AirQuality);
    available_[static_cast<unsigned>(SceneId::SpaceWeather)] = enabled(SceneId::SpaceWeather);
    available_[static_cast<unsigned>(SceneId::Transit)] = enabled(SceneId::Transit);
    available_[static_cast<unsigned>(SceneId::FuelPrices)] = enabled(SceneId::FuelPrices);
    available_[static_cast<unsigned>(SceneId::CostOfLiving)] = enabled(SceneId::CostOfLiving);
    available_[static_cast<unsigned>(SceneId::OutdoorConditions)] = enabled(SceneId::OutdoorConditions);
#ifdef PIXOVUE_FIXTURE
    std::fill(std::begin(available_), std::end(available_), true);
    controller_.setInfraPageCount(infraPublished_?(infraPublished_->serviceCount+11)/12:1);
    return;
#endif
    if (!trusted_) return;
    xSemaphoreTake(lock_, portMAX_DELAY);
    available_[static_cast<unsigned>(SceneId::Infra)] = bool(infraPublished_);
    available_[static_cast<unsigned>(SceneId::InfraWorld)] = bool(infraPublished_);
    controller_.setInfraPageCount(infraPublished_?(infraPublished_->serviceCount+11)/12:1);
    const auto& weather = shared_.weather;
    const auto& board = shared_.board;
    available_[1] = weather.current.valid && notExpired(shared_.weatherFetchedAt, now, 10800);
    const auto date = localDate(now);
    for (unsigned i = 0; i < weather.dailyCount; ++i)
      if (date <= weather.daily[i].date && notExpired(shared_.weatherFetchedAt, now, 10800))
        available_[2] = true;
    for (unsigned i = 0; i < board.quoteCount; ++i)
      if (board.quotes[i].hasPrice && board.quotes[i].hasFetchedAt && board.quotes[i].fetchedAt <= now)
        available_[3] = true;
    for (unsigned i = 0; i < shared_.favorites.count; ++i)
      if (shared_.favorites.items[i].hasPrice) available_[3] = true;
    const auto& indoor = shared_.indoor;
    available_[4] = indoor.meta.available && notExpired(indoor.meta.observedAt, now, 3600) &&
                    (indoor.temperatureValid || indoor.humidityValid);
    const auto& news = shared_.news;
    if (news.meta.available && notExpired(news.meta.fetchedAt, now, 3600))
      for (unsigned i = 0; i < news.itemCount; ++i)
        available_[5] |= newsItemValid(news.items[i], now);
    const auto& journey = shared_.journey;
    available_[6] = journey.meta.available && notExpired(journey.meta.fetchedAt, now, 3600) && date == journey.date;
    const auto& astro = shared_.astronomy;
    available_[8] = astro.meta.available && notExpired(astro.meta.fetchedAt, now, 86400) && date == astro.date &&
                    (astro.sunriseValid || astro.sunsetValid || astro.moonAgeValid);
    const auto& cost = shared_.cost;
    available_[static_cast<unsigned>(SceneId::Cost)] = cost.meta.available && date == cost.date &&
        notExpired(cost.meta.fetchedAt, now, 3600) && notExpired(cost.meta.observedAt, now, 3600);
    int64_t expires = 0;
    if (shared_.traffic.valid && tab5::detail::timestamp(shared_.traffic.displayUntil, expires) &&
        expires >= now) {
      for (unsigned i = 0; i < shared_.traffic.routeCount; ++i) {
        const auto& r = shared_.traffic.routes[i];
        if (r.status == tab5::TrafficRouteStatus::Ok && (r.hasDelay || r.hasAffected)) available_[7] = true;
      }
    }
    if (traffic::findRestriction(shared_.restrictions, shared_.traffic, now)) available_[7] = true;
    if (traffic::displayableNearby(shared_.restrictions, now)) available_[7] = true;
    available_[static_cast<unsigned>(SceneId::Earth)] |= earthPublished_ && earthPublished_->meta.available &&
        notExpired(earthPublished_->meta.fetchedAt, now, 86400);
    available_[static_cast<unsigned>(SceneId::AirQuality)] |= airQualityPublished_ && airQualityPublished_->meta.available &&
        notExpired(airQualityPublished_->meta.fetchedAt, now, 86400) && airQualityPublished_->count > 0;
    available_[static_cast<unsigned>(SceneId::SpaceWeather)] |= spaceWeatherPublished_ && spaceWeatherPublished_->meta.available &&
        notExpired(spaceWeatherPublished_->meta.fetchedAt, now, 86400) &&
        (spaceWeatherPublished_->kp.valid || spaceWeatherPublished_->xrayValid || spaceWeatherPublished_->solarWindValid ||
         spaceWeatherPublished_->magneticBtValid || spaceWeatherPublished_->magneticBzValid || spaceWeatherPublished_->auroraValid);
    xSemaphoreGive(lock_);
  }
  SmartRotationInput smartRotationInput(time_t now,uint32_t monotonic) {
    SmartRotationInput input{};
    const auto& config = settings_.smartRotation;
    if (!config.enabled) {smartEvaluatedAt_=0;return input;}
    const bool uiSuppressed = settingsOpen_ || diagnosticOpen_ || otaInstallScreen_.load() || otaBusy_.load() ||
                       otaAction_.load() != OtaAction::None || wifiUi_.page != miruba::WifiSettings::Page::Closed ||
                       disasterDetail_ || eewDetail_;
    if(smartEvaluatedAt_ && monotonic-smartEvaluatedAt_<1000) {
      input=smartCachedInput_;input.suppressed|=uiSuppressed;return input;
    }
    smartEvaluatedAt_=monotonic;
    xSemaphoreTake(lock_, portMAX_DELAY);
    input.suppressed = uiSuppressed || seismicInterrupt_;
    const auto revision = [](const char* text) {
      uint32_t hash = 2166136261u;
      for (const unsigned char* at = reinterpret_cast<const unsigned char*>(text); at && *at; ++at)
        hash = (hash ^ *at) * 16777619u;
      return hash ? hash : 1u;
    };
    const size_t weatherId = static_cast<size_t>(enabled(SceneId::Weather)?SceneId::Weather:SceneId::Forecast);
    if (config.precipitation && available_[weatherId] && notExpired(shared_.weatherFetchedAt,now,3600)) {
      unsigned qualifying = 0;
      uint32_t evidence = 0;
      for (unsigned i = 0; i < shared_.weather.hourlyCount; ++i) {
        const auto& hour = shared_.weather.hourly[i];
        int64_t forecastAt = 0;
        char utcAssumed[21]{};
        if(std::strlen(hour.time)!=16)continue;
        snprintf(utcAssumed,sizeof utcAssumed,"%.16s:00Z",hour.time);
        if (hour.precipitationPct >= 70 && ambient::isoEpoch(utcAssumed, forecastAt) &&
            (forecastAt-=9*3600) >= now && forecastAt <= now + 3600) {
          ++qualifying;
          evidence ^= revision(hour.time) ^ hour.precipitationPct;
        }
      }
      if (qualifying >= 1) {
        input.priority[weatherId] = 55;
        input.evidence[weatherId] = evidence ? evidence : 1;
      }
    }
    int64_t infraLastSuccess = 0;
    if (infraPublished_ && ambient::isoEpoch(infraPublished_->lastSuccess, infraLastSuccess) &&
        config.infraAnomaly && infraPublished_->available && notExpired(infraLastSuccess, now, 7200)) {
      bool anomaly = false;
      uint32_t evidence = revision(infraPublished_->revision);
      for (size_t i = 0; i < infraPublished_->eventCount; ++i) {
        const auto& event = infraPublished_->events[i];
        if (event.endedAt[0]) continue;
        int64_t eventUpdated = 0;
        if (event.updatedAt[0] && (!ambient::isoEpoch(event.updatedAt, eventUpdated) ||
                                   !notExpired(eventUpdated, now, 86400))) continue;
        if (!std::strcmp(event.severity, "major_outage") || !std::strcmp(event.severity, "degraded")) {
          anomaly = true;
          evidence ^= revision(event.id);
        }
      }
      if (anomaly) {
        const size_t id = static_cast<size_t>(infraView_ == infra::View::World ? SceneId::InfraWorld : SceneId::Infra);
        input.priority[id] = 80;
        input.evidence[id] = evidence ? evidence : 1;
      }
    }
    if(config.airQuality&&airQualityPublished_) {
      const auto& air=*airQualityPublished_;
      if(air.location[0]&&std::strcmp(smartAqiLocation_,air.location)) {
        strlcpy(smartAqiLocation_,air.location,sizeof smartAqiLocation_);smartAqi_={};
      }
      if(air.location[0]&&air.meta.available&&!air.meta.stale&&notExpired(air.meta.fetchedAt,now,10800)&&
         air.aqiValid&&notExpired(air.validAt,now,3599)) {
        if(smartAqi_.update(air.validAt,air.aqiUs)) {
          const size_t id=static_cast<size_t>(SceneId::AirQuality);
          input.priority[id]=50;input.evidence[id]=static_cast<uint32_t>(smartAqi_.lastBucket+1);
        }
      }
    }
    if(config.earthEvent&&earthPublished_) {
      const auto& earth=*earthPublished_;
      if(earth.meta.available&&!earth.meta.stale&&notExpired(earth.meta.fetchedAt,now,7200)) {
        if(earth.meta.fetchedAt>smartEarthSnapshot_) {
          for(size_t i=0;i<earth.count;++i) {
            const auto& event=earth.events[i];if(!event.id[0])continue;
            const uint32_t id=revision(event.id);
            if(std::find(smartEarthSeen_.begin(),smartEarthSeen_.end(),id)!=smartEarthSeen_.end())continue;
            smartEarthSeen_[smartEarthCursor_++%smartEarthSeen_.size()]=id;
            if(smartEarthSnapshot_&&notExpired(event.observedAt,now,7200)) {
              smartEarthEvidence_=id;smartEarthEventAt_=event.observedAt;
            }
          }
          smartEarthSnapshot_=earth.meta.fetchedAt;
        }
        if(smartEarthEvidence_&&notExpired(smartEarthEventAt_,now,7200)) {
          const size_t id=static_cast<size_t>(SceneId::Earth);
          input.priority[id]=20;input.evidence[id]=smartEarthEvidence_;
        }
      }
    }
    if (config.spaceWeather && spaceWeatherPublished_ && available_[static_cast<size_t>(SceneId::SpaceWeather)]) {
      const auto& space = *spaceWeatherPublished_;
      const bool highKp = space.kp.valid && space.kp.kind != scenedata::KpKind::Forecast &&
                          notExpired(space.kp.time, now, space.kp.kind == scenedata::KpKind::Observed ? 14400 : 5400) &&
                          space.kp.value >= 5;
      const bool flare = space.xrayValid && notExpired(space.xrayAt, now, 3600) && space.xrayFlux >= 1e-5;
      if (highKp || flare) {
        const size_t id = static_cast<size_t>(SceneId::SpaceWeather);
        input.priority[id] = 45;
        input.evidence[id] = static_cast<uint32_t>(highKp ? space.kp.time : space.xrayAt) ^
                             static_cast<uint32_t>((highKp ? space.kp.value : space.xrayFlux) * 1000000);
        if (!input.evidence[id]) input.evidence[id] = 1;
      }
    }
    if(railwayPublished_&&railwayPublished_->meta.status==dailydata::Status::Fresh&&notExpired(railwayPublished_->meta.fetchedAt,now,3600)){
      const auto eventKey=[&](const dailydata::RailEvent& event){uint32_t hash=2166136261u;const char* parts[]={event.canonicalRouteId,event.sourceEventId,event.revision};
        for(const char* part:parts){for(const unsigned char* at=reinterpret_cast<const unsigned char*>(part);*at;++at)hash=(hash^*at)*16777619u;}
        return hash?hash:1u;};
      const auto activeEvent=[&](const dailydata::RailEvent& event){return event.status==dailydata::Status::DisruptionReported&&event.kind!=dailydata::RailKind::Resumed&&event.issuedAtValid&&
        notExpired(event.issuedAt,now,6*3600)&&(!event.validUntilValid||event.validUntil>=now);};
      uint32_t localEvidence=0;uint32_t localKeys[24]{};size_t localCount=0;
      auto addLocal=[&](const dailydata::RailEvent& event){
        if(!activeEvent(event))return;
        const uint32_t key=eventKey(event);for(size_t i=0;i<localCount;++i)if(localKeys[i]==key)return;
        if(localCount<24)localKeys[localCount++]=key;
        localEvidence^=key;};
      for(size_t i=0;i<railwayPublished_->region.routeCount;++i)if(railwayPublished_->region.routes[i].eventValid)addLocal(railwayPublished_->region.routes[i].event);
      for(size_t i=0;i<railwayPublished_->favoriteRouteCount;++i)if(railwayPublished_->favoriteRoutes[i].eventValid)addLocal(railwayPublished_->favoriteRoutes[i].event);
      if(config.transitDisruption&&localEvidence){const size_t id=static_cast<size_t>(SceneId::Transit);input.priority[id]=75;input.evidence[id]=localEvidence;}
      for(size_t i=0;i<localCount;++i)if(std::find(smartTransitSeen_.begin(),smartTransitSeen_.end(),localKeys[i])==smartTransitSeen_.end())smartTransitSeen_[smartTransitSeenCursor_++%smartTransitSeen_.size()]=localKeys[i];
      uint32_t newNationwideEvidence=0;
      for(size_t i=0;i<railwayPublished_->nationwideCount;++i){const auto& event=railwayPublished_->nationwide[i];if(!activeEvent(event))continue;const uint32_t key=eventKey(event);
        bool seen=std::find(smartTransitSeen_.begin(),smartTransitSeen_.end(),key)!=smartTransitSeen_.end();
        if(!seen&&smartTransitBaselineReady_)newNationwideEvidence^=key;
        if(!seen)smartTransitSeen_[smartTransitSeenCursor_++%smartTransitSeen_.size()]=key;
      }
      if(!smartTransitBaselineReady_)smartTransitBaselineReady_=true;
      if(config.nationwideRailDisruption&&settings_.daily.showNationwide&&newNationwideEvidence){smartTransitPendingNationalEvidence_=newNationwideEvidence;smartTransitPendingNationalAt_=now;}
      if(!config.nationwideRailDisruption||!settings_.daily.showNationwide)smartTransitPendingNationalEvidence_=0;
      if(controller_.scene()==SceneId::Transit&&controller_.smartEvidence())smartTransitPendingNationalEvidence_=0;
      if(config.nationwideRailDisruption&&settings_.daily.showNationwide&&smartTransitPendingNationalEvidence_&&now-smartTransitPendingNationalAt_<=24*3600){
        const size_t id=static_cast<size_t>(SceneId::Transit);if(input.priority[id]<55){input.priority[id]=55;input.evidence[id]=smartTransitPendingNationalEvidence_;}}
    }
    auto dailyRevision=[&](const char* text,unsigned slot,SceneId scene,bool enabledRule,const dailydata::PayloadMeta& meta){
      if(!enabledRule||meta.status!=dailydata::Status::Fresh||!meta.fetchedAt||!notExpired(meta.fetchedAt,now,48*3600))return;
      const uint32_t current=revision(text);if(smartDailyEvidence_[slot]&&smartDailyEvidence_[slot]!=current){smartDailyPendingEvidence_[slot]=current;smartDailyPendingAt_[slot]=now;}
      smartDailyEvidence_[slot]=current;
      if(smartDailyPendingEvidence_[slot]&&controller_.scene()==scene&&controller_.smartEvidence()==smartDailyPendingEvidence_[slot])smartDailyPendingEvidence_[slot]=0;
      if(smartDailyPendingEvidence_[slot]&&now-smartDailyPendingAt_[slot]<=48*3600){const size_t id=static_cast<size_t>(scene);
        input.priority[id]=std::max<uint8_t>(input.priority[id],20);input.evidence[id]=smartDailyPendingEvidence_[slot];}
    };
    if(fuelPricesPublished_)dailyRevision(fuelPricesPublished_->meta.revision,0,SceneId::FuelPrices,config.fuelUpdated,fuelPricesPublished_->meta);
    if(costOfLivingPublished_)dailyRevision(costOfLivingPublished_->meta.revision,1,SceneId::CostOfLiving,config.livingPriceUpdated,costOfLivingPublished_->meta);
    bool validOutdoorAlert=false;
    if(outdoorPublished_){const auto& alert=outdoorPublished_->alert;
      validOutdoorAlert=alert.status==dailydata::Status::Fresh&&alert.meta.status==dailydata::Status::Fresh&&alert.level[0]&&alert.issuedAtValid&&
        notExpired(alert.issuedAt,now,24*3600)&&(!alert.validUntilValid||alert.validUntil>=now);
      const auto& wbgt=outdoorPublished_->wbgtObserved;
      const bool validWbgt=wbgt.valueValid&&wbgt.meta.status==dailydata::Status::Fresh&&wbgt.meta.observedAtValid&&notExpired(wbgt.meta.observedAt,now,6*3600);
      if(!validWbgt){smartOutdoorHighCount_=0;smartOutdoorLowCount_=0;smartOutdoorExtremeActive_=false;}
      else if(config.outdoorExtreme&&wbgt.meta.observedAt>smartOutdoorObservedAt_){smartOutdoorObservedAt_=wbgt.meta.observedAt;
        if(wbgt.value>=28){smartOutdoorHighCount_=std::min<uint8_t>(2,smartOutdoorHighCount_+1);smartOutdoorLowCount_=0;if(smartOutdoorHighCount_>=2)smartOutdoorExtremeActive_=true;}
        else if(wbgt.value<27){smartOutdoorLowCount_=std::min<uint8_t>(2,smartOutdoorLowCount_+1);smartOutdoorHighCount_=0;if(smartOutdoorLowCount_>=2)smartOutdoorExtremeActive_=false;}
        else{smartOutdoorHighCount_=0;smartOutdoorLowCount_=0;}
      }
      if(config.outdoorExtreme&&settings_.daily.wbgtEnabled&&(smartOutdoorExtremeActive_||validOutdoorAlert)){const size_t id=static_cast<size_t>(SceneId::OutdoorConditions);input.priority[id]=55;
        input.evidence[id]=validOutdoorAlert?revision(outdoorPublished_->alert.meta.revision):static_cast<uint32_t>(smartOutdoorObservedAt_);if(!input.evidence[id])input.evidence[id]=1;}
    }else{smartOutdoorHighCount_=0;smartOutdoorLowCount_=0;smartOutdoorExtremeActive_=false;}
    if(config.outdoorForecast&&outdoorPublished_&&outdoorPublished_->wbgtMeta.status==dailydata::Status::Fresh&&
       notExpired(outdoorPublished_->wbgtMeta.fetchedAt,now,6*3600)){
      for(size_t i=0;i<outdoorPublished_->wbgtForecastCount;++i){const auto& point=outdoorPublished_->wbgtForecast[i];
        if(point.meta.status!=dailydata::Status::Fresh||!point.valueValid||point.time<now+3600||point.time>now+3*3600||point.value<settings_.smartRotation.outdoorForecastThreshold)continue;
        const size_t id=static_cast<size_t>(SceneId::OutdoorConditions);if(input.priority[id]<40){input.priority[id]=40;
          input.evidence[id]=(static_cast<uint32_t>(point.time)^static_cast<uint32_t>(point.time>>32)^static_cast<uint32_t>(point.value*10));if(!input.evidence[id])input.evidence[id]=1;}break;
      }
    }
    xSemaphoreGive(lock_);
    smartCachedInput_=input;
    return input;
  }
  Data snapshot(time_t now) {
    Data d;
#ifdef PIXOVUE_FIXTURE
    d = fixtureData();
#endif
    if (trusted_) {
      struct tm t{};
      localtime_r(&now, &t);
      const char* days[] = {"日", "月", "火", "水", "木", "金", "土"};
      char text[64];
      snprintf(text, sizeof text, "%d月%d日　%s曜日", t.tm_mon + 1, t.tm_mday, days[t.tm_wday]);
      d.date = text;
      d.time = clockText(now);
      d.minuteOfDay = t.tm_hour * 60 + t.tm_min;
    }
    d.trusted = trusted_;
    d.paused = controller_.paused();
    d.theme = settings_.theme;
    d.night = controller_.night();
#ifdef PIXOVUE_FIXTURE
    return d;
#endif
    xSemaphoreTake(lock_, portMAX_DELAY);
    const auto& w = shared_.weather;
    const auto& b = shared_.board;
    const auto& tr = shared_.traffic;
    d.location = w.location;
    d.weatherValid = available_[1];
    d.temperature = w.current.temperatureC;
    d.weatherCode = w.current.weatherCode;
    d.condition = weatherLabel(d.weatherCode);
    d.observedAt = "Open-Meteo  " + clockText(shared_.weatherFetchedAt) +
        (now - shared_.weatherFetchedAt > 5400 ? " 旧データ" : " 取得");
    const std::string date = localDate(now), hour = clockText(now);
    const bool weatherFresh = notExpired(shared_.weatherFetchedAt, now, 10800);
    unsigned slot = 0;
    for (unsigned i = 0; weatherFresh && i < w.hourlyCount && slot < d.hours.size(); ++i) {
      const auto& h = w.hourly[i];
      std::string local = h.time;
      if (local >= date + "T" + hour) {
        d.hours[slot++] = {local.substr(11, 5), float(h.temperatureC), float(h.precipitationPct), true, h.weatherCode};
      }
    }
    slot = 0;
    for (unsigned i = 0; weatherFresh && i < w.dailyCount && slot < d.forecast.size(); ++i) {
      const auto& day = w.daily[i];
      if (date <= day.date)
        d.forecast[slot++] = {forecastDate(day.date), weatherLabel(day.weatherCode), float(day.maxC),
                              float(day.minC), true, day.weatherCode};
    }
    const unsigned markets = b.quoteCount + shared_.favorites.count;
    const unsigned selected = markets ? std::max(0, marketIndex_) % markets : 0;
    if (available_[3] && selected >= b.quoteCount && selected < markets) {
      const auto index = selected - b.quoteCount;
      const auto& q = shared_.favorites.items[index];
      const auto& chart = shared_.charts[index];
      d.marketName = q.name;
      d.marketValid = q.hasPrice;
      d.marketValue = q.priceE4 / 10000.0;
      d.marketChangePct = q.hasChange ? q.changeBp / 100.0 : 0;
      d.marketChangeValid = q.hasChange;
      d.marketObserved = q.hasAsOf ? marketTimestamp(q.asOf) : marketDate(q.day);
      d.marketStatus = q.quality == 1 ? "遅延" : q.kind == 0 ? "終値" : "遅延値";
      if (!strcmp(chart.ticker, q.ticker) && chart.day == q.day) {
        d.series = chart.series;
        d.seriesCount = chart.count;
      }
    } else if (available_[3] && b.quoteCount) {
      const auto& q = b.quotes[selected];
      const char* names[] = {"日経平均", "TOPIX",     "S&P 500",  "NASDAQ",     "SOX",
                             "VIX",      "USD / JPY", "ダウ平均", "NASDAQ 100", "NYSE FANG+"};
      d.marketName = names[static_cast<unsigned>(q.id)];
      d.marketValid = q.hasPrice;
      d.marketValue = q.price / 10000.0;
      d.change = q.hasPrice && q.hasPrevious ? (q.price - q.previous) / 10000.0 : 0;
      d.marketChangeValid = q.hasChange;
      d.marketAbsoluteChangeValid = q.hasPrevious;
      d.marketChangePct = q.hasChange ? q.changeBp / 100.0 : 0;
      d.marketObserved = q.hasAsOf ? marketTimestamp(q.asOf) : marketDate(q.day);
      d.marketStatus = q.quality == 1 ? "遅延" : q.kind == 0 ? "終値" : "遅延値";
      const unsigned start = q.seriesCount > 20 ? q.seriesCount - 20 : 0;
      for (unsigned i = start; i < q.seriesCount; ++i)
        d.series[d.seriesCount++] = q.series[i].close / 10000.f;
    }
    if (available_[4]) {
      const auto& indoor = shared_.indoor;
      d.indoorValid = indoor.temperatureValid;
      d.humidityValid = indoor.humidityValid;
      d.indoorTemperature = indoor.temperatureC;
      d.humidity = indoor.humidityPct;
      d.indoorObserved = clockText(indoor.meta.observedAt) + (now - indoor.meta.observedAt >= 900 ? " 旧データ" : " 観測");
      d.indoorSeries.fill(NAN);
      const int64_t start = now - 6 * 3600;
      size_t samples = 0;
      for (size_t i = 0; i < indoor.historyCount; ++i) {
        const auto& point = indoor.history[i];
        if (!point.temperatureValid || point.at < start || point.at > now) continue;
        const auto bucket = std::min(d.indoorSeries.size() - 1, static_cast<size_t>((point.at - start) / 900));
        if (!std::isfinite(d.indoorSeries[bucket])) ++samples;
        d.indoorSeries[bucket] = point.temperatureC;
      }
      d.indoorSeriesCount = samples >= 2 ? d.indoorSeries.size() : 0;
    }
    if (available_[5] && controller_.scene() == SceneId::News) {
      if (!currentNews(now)) selectNewsLocked(now);
      if (const auto* item = currentNews(now)) {
        d.headline = item->title;
        d.summary = item->summary;
        d.publisher = std::string(item->publisher) + "　取込 " + clockText(item->ingestedAt);
        if (shared_.news.meta.stale || now > shared_.news.meta.expiresAt) d.publisher += "　旧データ";
      }
    }
    if (available_[6]) {
      const auto& journey = shared_.journey;
      d.journeyDistanceKm = journey.distanceKm;
      d.journeyDistanceValid = true;
      d.journey = journey.locality;
      d.journeyObserved = clockText(journey.meta.fetchedAt) + (now - journey.meta.fetchedAt >= 1800 ? " 最終取得・旧データ" : " 更新");
      d.journeyRouteStatus = journey.routeStatus;
      d.journeyMapId = journey.mapId;
      if (shared_.journeyMap && journey.mapId[0] && !strcmp(journey.mapId, shared_.journeyMapId)) {
        d.journeyMap = shared_.journeyMap;
        d.journeyMapSize = shared_.journeyMapSize;
      }
      for (size_t i = 0; i < journey.pointCount; ++i) {
        const auto& pt = journey.points[i];
        d.journeyPath.push_back(pt.separator ? Point{-1,-1} : Point{pt.x,pt.y});
      }
    }
    if (available_[8]) {
      const auto& astro = shared_.astronomy;
      int64_t sunrise = 0, sunset = 0;
      d.astroValid = true;
      const bool sunriseValid = astro.sunriseValid && ambient::isoEpoch(astro.sunrise, sunrise);
      const bool sunsetValid = astro.sunsetValid && ambient::isoEpoch(astro.sunset, sunset);
      d.sunrise = sunriseValid ? clockText(sunrise) : "—";
      d.sunset = sunsetValid ? clockText(sunset) : "—";
      d.daylightKnown = sunriseValid && sunsetValid && sunrise < sunset;
      d.daylight = d.daylightKnown && sunrise <= now && now < sunset;
      if (astro.moonAgeValid) d.moonAge = number(astro.moonAge, 1);
    }
    if (available_[static_cast<unsigned>(SceneId::Cost)]) {
      const auto& cost = shared_.cost;
      d.costValid = true;
      d.todayUsd = cost.todayUsd;
      d.monthUsd = cost.monthUsd;
      d.todayCalls = cost.todayCalls;
      d.monthCalls = cost.monthCalls;
      d.costDate = cost.date;
      d.costMonth = cost.month;
      d.costObserved = clockText(cost.meta.observedAt) + (cost.meta.stale || now >= cost.meta.expiresAt ? " 旧データ" : " 更新");
    }
    if (available_[7]) {
      d.trafficAttribution = tr.attribution;
      const auto restriction = traffic::findRestriction(shared_.restrictions, tr, now);
      if (restriction) {
        d.traffic = restriction->text + "\n規制情報";
        int64_t fetched = 0;
        if (tab5::detail::timestamp(shared_.restrictions.common.fetchedAt, fetched))
          d.traffic += "\n" + clockText(fetched) + " 確認";
      }
      if (traffic::displayableNearby(shared_.restrictions, now)) {
        const auto& nearby = shared_.restrictions;
        d.trafficAttribution = nearby.common.attribution;
        d.trafficOverviewValid = true;
        d.trafficArea = nearby.areaName[0] ? nearby.areaName : "現在地周辺";
        d.trafficCongestion = nearby.congestion;
        d.trafficAccident = nearby.accident;
        d.trafficRestrictions = nearby.restrictionCount;
        d.trafficRestrictionCountValid = nearby.hasRestrictionCount;
        d.trafficClosures = nearby.roadClosed;
        d.trafficRoadTotal = nearby.roadCount;
        d.trafficRoadsTruncated = nearby.roadsTruncated || nearby.roadCount > 5;
        std::array<unsigned, 20> order{};
        for (unsigned i = 0; i < nearby.roadCount; ++i) order[i] = i;
        std::sort(order.begin(), order.begin() + nearby.roadCount, [&](unsigned a, unsigned b) {
          const auto& x = nearby.roads[a];
          const auto& y = nearby.roads[b];
          return std::make_tuple(x.roadClosed, x.restrictions, x.accident, x.congestion, x.maxDelayS, x.maxAffectedM) >
                 std::make_tuple(y.roadClosed, y.restrictions, y.accident, y.congestion, y.maxDelayS, y.maxAffectedM);
        });
        for (unsigned i = 0; i < std::min<unsigned>(nearby.roadCount, 5); ++i) {
          const auto& road = nearby.roads[order[i]];
          TrafficRoadView row;
          row.name = road.name[0] ? road.name : road.roadNumber;
          row.congestion = road.congestion;
          row.accident = road.accident;
          row.restrictions = road.restrictions;
          row.closures = road.roadClosed;
          row.delayValid = road.hasMaxDelay;
          row.affectedValid = road.hasMaxAffected;
          row.delayMinutes = (road.maxDelayS + 59) / 60;
          row.affectedKm = road.maxAffectedM / 1000.0;
          d.trafficRoads.push_back(std::move(row));
        }
        const tab5::TrafficIncident* selected = nullptr;
        int severity = -1;
        for (unsigned i = 0; i < nearby.count; ++i) {
          const auto& item = nearby.items[i];
          const auto kind = traffic::restrictionKind(item.category);
          const int rank = kind ? traffic::rank(*kind) + 2 :
            item.category == tab5::TrafficIncidentCategory::Accident ? 2 :
            item.category == tab5::TrafficIncidentCategory::Congestion ? 1 : 0;
          if (rank > severity) { severity = rank; selected = &item; }
        }
        d.traffic = "現在地周辺";
        if (selected && severity > 0) {
          const auto kind = traffic::restrictionKind(selected->category);
          const std::string label = kind ? traffic::label(*kind) :
            selected->category == tab5::TrafficIncidentCategory::Accident ? "事故" : "渋滞";
          d.traffic = label + "　" + (selected->roadNumber[0] ? selected->roadNumber : "周辺道路") + " " + selected->direction;
          d.traffic += "\n" + std::string(selected->from[0] ? selected->from : "現在地周辺") +
            (selected->to[0] ? std::string(" → ") + selected->to : "");
          if (selected->hasDelay) d.traffic += "\n遅延 " + std::to_string((selected->delayS + 59) / 60) + "分";
          else d.traffic += "\n" + label;
          if (selected->hasLength) d.traffic += "　" + number(selected->lengthM / 1000.0, 1) + " km";
        } else d.traffic.clear();
        int64_t fetched = 0;
        if (tab5::detail::timestamp(nearby.common.fetchedAt, fetched)) {
          d.trafficObserved = clockText(fetched) + " 確認";
          if (!d.traffic.empty()) d.traffic += "\n" + d.trafficObserved;
        }
      }
      for (unsigned i = 0; !d.trafficOverviewValid && d.traffic.empty() && i < tr.routeCount; ++i) {
        const auto& r = tr.routes[i];
        if (r.status != tab5::TrafficRouteStatus::Ok || (!r.hasDelay && !r.hasAffected)) continue;
        d.traffic = std::string(r.name) + " " + r.direction + "\n" + r.from + " → " + r.to + "\n";
        if (r.hasDelay && r.delayS == 0 && (!r.hasAffected || r.affectedM == 0)) d.traffic += "順調";
        else if (r.hasDelay) d.traffic += "遅延 " + std::to_string((r.delayS + 59) / 60) + "分";
        if (r.hasAffected) d.traffic += "　渋滞 " + number(r.affectedM / 1000.0, 1) + " km";
        int64_t fetched = 0;
        if (tab5::detail::timestamp(r.fetchedAt, fetched)) d.traffic += "\n" + clockText(fetched) + " 確認";
        break;
      }
      if (!d.trafficOverviewValid && d.traffic.empty() && trafficRateLimited_.load()) {
        const int32_t remaining = static_cast<int32_t>(trafficRetryDeadlineMs_.load() - millis());
        if (remaining > 0) d.trafficWait = "共有APIの取得制限中　次回確認 " + clockText(now + (remaining + 999) / 1000);
        else trafficRateLimited_ = false;
      }
    }
    xSemaphoreGive(lock_);
    return d;
  }
  void changeMarket() {
    xSemaphoreTake(lock_, portMAX_DELAY);
    const auto& board = shared_.board;
    const unsigned total = board.quoteCount + shared_.favorites.count;
    if (total) {
      if (marketIndex_ < 0) {
        int usd = board.quoteIndex(tab5::Symbol::USDJPY);
        marketIndex_ = usd > 0 ? usd - 1 : -1;
      }
      for (unsigned i = 0; i < total; ++i) {
        marketIndex_ = (marketIndex_ + 1 + total) % total;
        if (marketIndex_ < board.quoteCount
                ? board.quotes[marketIndex_].hasPrice
                : shared_.favorites.items[marketIndex_ - board.quoteCount].hasPrice)
          break;
      }
    }
    xSemaphoreGive(lock_);
  }
  void drawOtaInstallScreen(uint32_t now) {
    ota::Offer offer{};
    ota::Progress progress{};
    xSemaphoreTake(lock_, portMAX_DELAY);
    offer = otaOffer_;
    progress = otaProgress_;
    xSemaphoreGive(lock_);
    const unsigned percent = progress.total ? std::min<uint64_t>(100, uint64_t(progress.received) * 100 / progress.total) : 0;
    const bool first = !otaScreenDrawn_;
    const bool stageChanged = progress.stage != otaScreenStage_;
    if (!first && !stageChanged && (now - otaScreenAt_ < 1500 || percent == otaScreenPercent_)) return;

    const auto bg = rgb(0x101b32), ink = rgb(0xf2f5f8), sub = rgb(0x9fb6cc), accent = rgb(0x73e2bf);
    DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering,
                         controller_.scene(), false);
    if (first) {
      renderResources_.invalidateClock();
      renderResources_.invalidateStatus();
      deviceStatusDrawn_ = false;
      canvas.fill(bg);
      canvas.text(640, 178, 56, "ファームウェアを更新中", ink, false, true);
      canvas.text(640, 244, 36, std::string("Pixovue v") + offer.version, sub, false, true);
      canvas.text(640, 715, 32, "電源を切らずにお待ちください", ink, false, true);
    }
    canvas.rect(100, 300, 1080, 350, bg);
    canvas.text(640, 368, 36, progress.stage == ota::Stage::Downloading ? "ダウンロード・書き込み中" : otaStageText(progress.stage), sub, false, true);
    canvas.rect(160, 418, 960, 32, rgb(0x394955));
    if (percent) canvas.rect(160, 418, 960 * percent / 100, 32, accent);
    canvas.text(640, 520, 48, std::to_string(percent) + "%", ink, false, true);
    if (progress.stage == ota::Stage::Downloading) {
      canvas.rect(450, 572, 380, 68, rgb(0x394955));
      canvas.text(640, 620, 30, "更新を中止", ink, false, true);
    }
    if (first) platform_.update();
    else platform_.update(100, 300, 1080, 350);
    renderedView_ = "ota";
    otaScreenDrawn_ = true;
    otaScreenReady_ = true;
    otaScreenAt_ = now;
    otaScreenPercent_ = percent;
    otaScreenStage_ = progress.stage;
  }

  void drawSettings(DisplayCanvas& c) {
    const auto bg = rgb(0x101b32), ink = rgb(0xf2f5f8), sub = rgb(0x9fb6cc), accent = rgb(0x73e2bf);
    const auto settingsSceneLabel=[](SceneId id)->const char*{
      static constexpr const char* labels[]={"時計","天気","週間予報","市場","室内","ニュース","移動","道路交通","天文","API費用","夜間表示","サービス稼働","世界稼働","通信実測","地球観測","大気質","宇宙天気","鉄道","燃料価格","生活物価","外出環境"};
      const auto index=static_cast<size_t>(id);return index<std::size(labels)?labels[index]:"不明";
    };
    c.fill(bg);
    const auto pageTitle=[&](){switch(settingsPage_){case 0:return "表示順・時間 1 / 2";case 11:return "表示順・時間 2 / 2";
      case 1:return "画面・夜間・連携";case 2:return "描画品質";case 3:return "チャイム";case 4:return "防災情報";
      case 5:return "緊急地震速報の音";case 6:return "津波の音";case 7:return "ファームウェア更新";
      case 8:return "スマートローテーション";case 9:return "スマート判定ルール";case 10:return "日常モニター設定";default:return "設定メニュー";}};
    c.text(80,92,46,"Pixovue 設定",ink);
    c.text(1200,90,25,pageTitle(),sub,true);
    if(settingsPage_==12){
      static constexpr const char* labels[]={"表示順・時間（1 / 2）","表示順・時間（2 / 2）",
        "画面・夜間・連携","描画品質","スマートローテーション","スマート判定ルール",
        "日常モニター設定","チャイム","防災情報","緊急地震速報の音","津波の音","ファームウェア更新"};
      for(size_t i=0;i<std::size(labels);++i){const int col=i%2,row=i/2,x=56+col*600,y=145+row*92;
        c.rect(x,y,568,72,rgb(0x20324a));c.text(x+24,y+47,27,labels[i],ink);}
    } else if (settingsPage_ == 0) {
      const int rowHeight=settings_navigation::rotationRowHeight(c.height());
      for (int i = 0; i < 10; ++i) {
        auto e = draft_.rotation[i];
        int y = 120 + i * rowHeight;
        c.text(80, y + 40, 30, settingsSceneLabel(e.id), ink);
        c.text(340, y + 40, 30, e.enabled ? "ON" : "OFF", e.enabled ? accent : sub);
        if (e.enabled) {
          const bool ready = available_[static_cast<unsigned>(e.id)];
          c.text(412, y + 40, 20, ready ? "取得済" : "未取得", ready ? accent : sub);
        }
        c.text(570, y + 40, 28, std::to_string(e.seconds) + " 秒", ink);
        c.text(780, y + 40, 30, "−     ＋", ink);
        c.text(1050, y + 40, 30, "↑    ↓", sub);
      }
    } else if(settingsPage_==11){
      const int rowHeight=settings_navigation::rotationRowHeight(c.height());
      for(int local=0;local<10;++local){const int i=local+10;const auto e=draft_.rotation[i];const int y=120+local*rowHeight;c.text(80,y+40,30,settingsSceneLabel(e.id),ink);c.text(340,y+40,30,e.enabled?"ON":"OFF",e.enabled?accent:sub);if(e.enabled){const bool ready=available_[static_cast<unsigned>(e.id)];c.text(412,y+40,20,ready?"取得済":"未取得",ready?accent:sub);}c.text(570,y+40,28,std::to_string(e.seconds)+" 秒",ink);c.text(780,y+40,30,"−     ＋",ink);c.text(1050,y+40,30,"↑    ↓",sub);}
    } else if (settingsPage_ == 1) {
      c.text(80, 180, 32, "明るさ　" + std::to_string(draft_.brightnessPct) + "%　 − ＋", ink);
      c.text(640, 180, 32,
             "テーマ　" + std::string(draft_.theme == Theme::Auto    ? "auto"
                                      : draft_.theme == Theme::Light ? "light"
                                                                     : "dark"),
             ink);
      c.text(80, 260, 32, std::string("夜間　") + (draft_.nightEnabled ? "ON" : "OFF"), ink);
      c.text(640, 260, 32, "夜間輝度　" + std::to_string(draft_.nightBrightnessPct) + "%", ink);
      c.text(80, 340, 32, "開始　" + minuteText(draft_.nightFromMinute), ink);
      c.text(640, 340, 32, "終了　" + minuteText(draft_.nightUntilMinute), ink);
      c.text(80, 420, 32, std::string("動き　") + (draft_.motion == Motion::Gentle ? "gentle" : "off"), ink);
      c.text(640, 420, 32, chimeFailed_ ? "チャイム　利用不可" : std::string("チャイム　") + (draft_.chime.enabled ? "ON" : "OFF"), ink);
      c.text(80, 500, 28, "Wi-Fi 設定を開く", ink);
      c.text(640, 500, 28, ambientAuthBlocked_ ? "Pixovue API　認証要確認" :
             ambientEndpoint_.configured() ? "Pixovue API　設定済み" : "Pixovue API　未接続", sub);
      c.text(80, 580, 28, "詳細診断　USB STATUS", sub);
      c.text(640, 580, 28, "位置情報秘匿　ON", sub);
      c.text(80, 660, 28, "初期設定に戻す", ink);
      xSemaphoreTake(lock_, portMAX_DELAY);
      const char* statusText = shared_.status;
      xSemaphoreGive(lock_);
      c.text(640, 660, 28, statusText, sub);
    } else if (settingsPage_ == 2) {
      c.text(80, 180, 42, "描画品質　" + std::string(qualityName(draft_.renderQuality)), ink);
      c.text(80, 270, 38, std::string("ディザリング　") + (draft_.dithering ? "ON" : "OFF"), ink);
      c.text(80, 360, 35, "LCD出力　" + std::to_string(platform_.colorBits()) + "bit", sub);
      c.text(80, 460, 42, "描画品質診断を開く", accent);
      c.text(80, 550, 28, "保存後の描画設定を診断へ反映", sub);
    } else if (settingsPage_ == 3) {
      c.text(80, 180, 42, std::string("毎時チャイム　") + (draft_.chime.enabled ? "ON" : "OFF"), ink);
      c.text(80, 270, 38, "音量　" + std::to_string(draft_.chime.volumePct) + "%", ink);
      c.text(80, 360, 38, "開始　" + minuteText(draft_.chime.fromMinute), ink);
      c.text(80, 450, 38, "終了　" + minuteText(draft_.chime.untilMinute), ink);
      for(int i=0;i<3;++i){
        const int y=kChimeControlY[i];
        c.rect(kChimeControlMinusX,y,kChimeControlWidth,kChimeControlHeight,rgb(0x394955));
        c.text(kChimeControlMinusX+kChimeControlWidth/2,y+54,40,"−",ink,false,true);
        c.rect(kChimeControlPlusX,y,kChimeControlWidth,kChimeControlHeight,rgb(0x394955));
        c.text(kChimeControlPlusX+kChimeControlWidth/2,y+54,40,"＋",ink,false,true);
      }
      c.text(80, 550, 28, chimeFailed_ ? "音声出力エラー" : "夜間・時刻未同期では鳴りません", sub);
    }
    else if (settingsPage_ == 4) {
      c.text(80, 180, 38, std::string("気象警報　") + (draft_.disaster.weatherAlertsEnabled ? "ON" : "OFF"), ink);
      c.text(80, 270, 36, std::string("重大警報の割り込み　") + (draft_.disaster.alertInterruptEnabled ? "ON" : "OFF"), ink);
      c.text(80, 360, 36, std::string("夜間の警報取得　") + (draft_.disaster.alertNightPolling ? "ON" : "OFF"), ink);
      c.text(80, 450, 34, std::string("緊急地震速報　") + (draft_.disaster.eewEnabled ? "ON" : "OFF"), ink);
      c.text(640, 450, 28, !draft_.disaster.eewEnabled ? "停止中" : !eewEnabled_ ? "保存後に接続" : eewConnected_ ? "受信中" : "未接続", sub);
      c.text(80, 510, 26, "気象庁の公式情報を確認してください", sub);
    }
    else if(settingsPage_==5){
      const auto& d=draft_.disaster;
      c.text(80,164,32,std::string("警報音　")+(d.warningSound?"ON":"OFF"),ink);
      c.text(640,164,32,std::string("予報音　")+(d.forecastSound?"ON":"OFF"),ink);
      c.text(80,252,32,"警報昼　"+std::to_string(d.warningDay)+"%",ink);
      c.text(640,252,32,"予報昼　"+std::to_string(d.forecastDay)+"%",ink);
      c.text(80,333,32,"警報夜　"+std::to_string(d.warningNight)+"%",ink);
      c.text(640,333,32,"予報夜　"+std::to_string(d.forecastNight)+"%",ink);
      for(int row=0;row<2;++row)for(int col=0;col<2;++col){
        const auto minus=audio_controls::button(false,col,row),plus=audio_controls::button(true,col,row);
        c.rect(minus.x,minus.y,minus.width,minus.height,rgb(0x394955));
        c.text(minus.x+minus.width/2,minus.y+46,38,"−",ink,false,true);
        c.rect(plus.x,plus.y,plus.width,plus.height,rgb(0x394955));
        c.text(plus.x+plus.width/2,plus.y+46,38,"＋",ink,false,true);
      }
      c.text(80,408,32,std::string("夜間警報音　")+(d.nightWarning?"ON":"OFF"),ink);
      c.text(640,408,32,std::string("夜間予報音　")+(d.nightForecast?"ON":"OFF"),ink);
      constexpr const char* intensity[]={"0","1","2","3","4","5弱","5強","6弱","6強","7"};
      c.text(80,490,32,"予報の通知震度　"+std::string(intensity[d.forecastThreshold]),ink);
      c.text(640,490,30,std::string("全国警報音　")+(d.nationwideWarning?"ON":"OFF"),ink);
      c.rect(80,528,510,68,rgb(0x394955));c.text(110,574,32,"警報音を試聴（テスト）",accent);
      c.rect(640,528,530,68,rgb(0x394955));c.text(670,574,32,"予報音を試聴（テスト）",accent);
      c.text(80,654,25,chimeFailed_?"音声出力不可":customWarningSamples_.load()?"登録した警報音を使用・試聴はテスト音です。":"試聴はテスト音です。実際の警報ではありません。",sub);
    }
    else if(settingsPage_==6){
      const auto& d=draft_.disaster;
      c.text(80,164,32,std::string("津波警報音　")+(d.tsunamiWarningSound?"ON":"OFF"),ink);
      c.text(640,164,32,std::string("津波注意報音　")+(d.tsunamiAdvisorySound?"ON":"OFF"),ink);
      c.text(80,252,32,"警報昼　"+std::to_string(d.tsunamiWarningDay)+"%",ink);
      c.text(640,252,32,"注意報昼　"+std::to_string(d.tsunamiAdvisoryDay)+"%",ink);
      c.text(80,333,32,"警報夜　"+std::to_string(d.tsunamiWarningNight)+"%",ink);
      c.text(640,333,32,"注意報夜　"+std::to_string(d.tsunamiAdvisoryNight)+"%",ink);
      for(int row=0;row<2;++row)for(int col=0;col<2;++col){
        const auto minus=audio_controls::button(false,col,row),plus=audio_controls::button(true,col,row);
        c.rect(minus.x,minus.y,minus.width,minus.height,rgb(0x394955));
        c.text(minus.x+minus.width/2,minus.y+46,38,"−",ink,false,true);
        c.rect(plus.x,plus.y,plus.width,plus.height,rgb(0x394955));
        c.text(plus.x+plus.width/2,plus.y+46,38,"＋",ink,false,true);
      }
      c.rect(80,528,510,68,rgb(0x394955));c.text(110,574,32,"津波警報音を試聴",accent);
      c.rect(640,528,530,68,rgb(0x394955));c.text(670,574,32,"津波注意報音を試聴",accent);
      c.text(80,654,25,chimeFailed_?"音声出力不可":"試聴はテスト音です。実際の警報ではありません。",sub);
    }
    else if (settingsPage_ == 7) {
      ota::Offer offered{};
      ota::Progress progress{};
      ota::Status status{};
      bool offerValid = false;
      xSemaphoreTake(lock_, portMAX_DELAY);
      offered = otaOffer_;
      progress = otaProgress_;
      status = otaStatus_;
      offerValid = otaOfferValid_;
      xSemaphoreGive(lock_);
      const esp_app_desc_t* running = esp_app_get_description();
      c.text(80, 174, 34, std::string("現在の版　") + (running ? running->version : "unknown") +
                            "　" + (platform_.colorBits() == 24 ? "RGB888" : "RGB565"), ink);
      if (offered.version[0]) {
        c.text(80, 238, 34, std::string("確認済みの最新版　") + offered.version + "　" + offered.profile, accent);
        c.text(80, 298, 26, "サイズ　" + std::to_string(offered.size) + " bytes", sub);
      } else {
        c.text(80, 238, 30, "更新情報は手動で確認してください", sub);
      }
      const bool active = otaBusy_.load() || otaAction_.load() != OtaAction::None;
      c.rect(80, 352, 320, 70, active ? rgb(0x343d49) : rgb(0x254c5c));
      c.text(112, 399, 30, "最新版を確認", active ? sub : accent);
      c.rect(430, 352, 360, 70, (!offerValid || active) ? rgb(0x343d49) : rgb(0x254c5c));
      c.text(462, 399, 30, "確認済みの版を更新", (!offerValid || active) ? sub : accent);
      c.text(80, 482, 28, otaStageText(progress.stage), ink);
      if (progress.total) {
        const unsigned pct = std::min<uint64_t>(100, uint64_t(progress.received) * 100 / progress.total);
        c.text(360, 482, 28, std::to_string(pct) + "%  " + std::to_string(progress.received) +
                               "/" + std::to_string(progress.total) + " bytes", sub);
      }
      c.text(80, 538, 28, otaStatusText(status), sub);
      if (otaBusy_.load() && progress.stage == ota::Stage::Downloading) {
        c.rect(80, 568, 340, 64, rgb(0x394955)); c.text(108, 612, 28, "ダウンロードを中止", ink);
      }
      if (ota::previousSlotVersion(otaPreviousVersion_)) {
        c.text(820, 238, 28, std::string("戻せる版　") + otaPreviousVersion_, sub);
        c.rect(820, 352, 360, 70, active ? rgb(0x343d49) : rgb(0x594132));
        c.text(850, 399, 28, "前の版へ戻す…", active ? sub : ink);
      } else {
        otaPreviousVersion_[0] = '\0';
        c.text(820, 238, 28, "戻せる版はありません", sub);
      }
      if (otaConfirmOpen_ || otaRollbackConfirmOpen_) {
        c.rect(360, 252, 620, 250, rgb(0x25344a));
        c.text(400, 310, 30, otaRollbackConfirmOpen_ ? "前の版へ戻しますか？" : "この版をインストールしますか？", ink);
        c.text(400, 360, 26, otaRollbackConfirmOpen_ ? std::string("戻す版　") + otaPreviousVersion_ : std::string("更新先　") + otaOffer_.version + "　" + otaOffer_.profile, sub);
        c.rect(400, 400, 220, 62, rgb(0x315b4f)); c.text(432, 443, 28, "実行する", accent);
        c.rect(660, 400, 220, 62, rgb(0x414957)); c.text(692, 443, 28, "キャンセル", ink);
      }
    }
    else if (settingsPage_ == 8) {
      const auto& smart = draft_.smartRotation;
      c.text(80,174,34,"切替方式",ink);
      for(size_t i=0;i<2;++i){
        const auto& b=smart_controls::mode[i].box;
        const bool selected=smart.enabled==(i==1);
        c.rect(b.x,b.y,b.w,b.h,selected?accent:rgb(0x24384a));
        c.text(b.x+b.w/2,b.y+47,30,i==1?"Smart 有効":"固定順",selected?rgb(0x10222e):ink,false,true);
      }
      auto row=[&](size_t index,const char* label,const std::string& value,bool enabled){
        const auto& b=smart_controls::rules[index].box;
        c.rect(b.x,b.y,b.w,b.h,rgb(0x24384a));
        c.text(b.x+22,b.y+40,27,label,ink);
        c.rect(b.x+b.w-154,b.y+8,142,b.h-16,enabled?rgb(0x315b4f):rgb(0x394955));
        c.text(b.x+b.w-83,b.y+40,25,value,enabled?accent:sub,false,true);
      };
      row(0,"夜間の優先抑制",smart.quietAtNight?"ON":"OFF",smart.quietAtNight);
      row(1,"切替理由を表示",smart.showReason?"ON":"OFF",smart.showReason);
      row(2,"降水予報",smart.precipitation?"ON":"OFF",smart.precipitation);
      row(3,"通信障害",smart.infraAnomaly?"ON":"OFF",smart.infraAnomaly);
      row(4,"大気質",smart.airQuality?"ON":"OFF",smart.airQuality);
      row(5,"宇宙天気",smart.spaceWeather?"ON":"OFF",smart.spaceWeather);
      row(6,"自然現象新着",smart.earthEvent?"ON":"OFF",smart.earthEvent);
      row(7,"連続優先上限",std::to_string(smart.maxPriorityConsecutive),true);
      row(8,"待ち判定",std::to_string(smart.maxStarvationSec)+"秒",true);
      c.text(640,470,23,"市場・移動は判定材料不足",sub);
      c.text(80,632,24,"実効待ち判定 "+std::to_string(Controller(draft_).smartStarvationSec(available_))+" 秒",sub);
      c.text(80,668,23,"保存すると切替方式を適用します",sub);
    } else if(settingsPage_==9){
      const auto& smart=draft_.smartRotation;const bool values[]={smart.transitDisruption,smart.nationwideRailDisruption,smart.fuelUpdated,smart.livingPriceUpdated,smart.outdoorExtreme,smart.outdoorForecast};
      const char* labels[]={"移動の運行障害 (75)","全国の鉄道障害 (55)","燃料統計の更新 (20)","生活物価の更新 (20)","暑さ指数・公式警報 (55)","外出予報 (40)"};
      for(int i=0;i<6;++i){const int x=80+(i%2)*560,y=150+(i/2)*78;c.rect(x,y,520,62,rgb(0x24384a));c.text(x+18,y+40,25,labels[i],ink);c.text(x+500,y+40,25,values[i]?"ON":"OFF",values[i]?accent:sub,true);}
      c.text(80,430,23,"市場・移動は根拠不足のため対象外。外出予報は初期OFFです。",sub);
      c.text(80,500,25,"外出予報のWBGT閾値　"+std::to_string(smart.outdoorForecastThreshold)+"　（タップで変更）",ink);
    } else if(settingsPage_==10){
      const auto& d=draft_.daily;constexpr const char* fuelNames[]={"レギュラー","ハイオク","軽油","灯油"};
      constexpr const char* prefectures[]={"北海道","青森県","岩手県","宮城県","秋田県","山形県","福島県","茨城県","栃木県","群馬県","埼玉県","千葉県","東京都","神奈川県","新潟県","富山県","石川県","福井県","山梨県","長野県","岐阜県","静岡県","愛知県","三重県","滋賀県","京都府","大阪府","兵庫県","奈良県","和歌山県","鳥取県","島根県","岡山県","広島県","山口県","徳島県","香川県","愛媛県","高知県","福岡県","佐賀県","長崎県","熊本県","大分県","宮崎県","鹿児島県","沖縄県"};
      auto prefectureName=[&](const char code[3]){if(!code[0])return std::string("未指定");const int i=(code[0]-'0')*10+(code[1]-'0')-1;return i>=0&&i<47?std::string(prefectures[i]):std::string("未指定");};
      c.text(80,180,30,std::string("鉄道 全国表示　")+(d.showNationwide?"ON":"OFF"),ink);
      c.text(80,260,29,std::string("鉄道地域 ")+(d.transitAutoRegion?"自動":"固定")+"　"+prefectureName(d.transitFixedRegion),ink);
      c.rect(760,232,130,48,d.transitAutoRegion?rgb(0x315b4f):rgb(0x24384a));c.text(825,264,23,"自動",d.transitAutoRegion?accent:ink,false,true);
      c.rect(920,232,110,48,rgb(0x24384a));c.text(975,264,23,"地域 −",ink,false,true);c.rect(1040,232,110,48,rgb(0x24384a));c.text(1095,264,23,"地域 ＋",ink,false,true);
      c.text(80,340,29,std::string("燃料地域 ")+(d.fuelAutoPrefecture?"自動":"固定")+"　"+prefectureName(d.fuelFixedPrefecture),ink);
      c.rect(760,312,130,48,d.fuelAutoPrefecture?rgb(0x315b4f):rgb(0x24384a));c.text(825,344,23,"自動",d.fuelAutoPrefecture?accent:ink,false,true);
      c.rect(920,312,110,48,rgb(0x24384a));c.text(975,344,23,"地域 −",ink,false,true);c.rect(1040,312,110,48,rgb(0x24384a));c.text(1095,344,23,"地域 ＋",ink,false,true);
      c.text(80,420,30,std::string("燃料品目　")+fuelNames[d.fuelProduct],ink);
      c.text(80,500,30,"生活物価　全国CPI・野菜卸売価格",ink);
      c.text(80,580,30,std::string("暑さ指数　")+(d.wbgtEnabled?"ON":"OFF"),ink);
      c.text(80,650,22,"自動／地域−／地域＋ボタンで切替。お気に入りは鉄道画面から追加。",sub);
    }
    const int footerTop=platform_.display().height()-settings_navigation::kFooterTopOffset,footerY=platform_.display().height()-34;
    const int index=settingsPage_==settings_navigation::kMenuPage?-1:[&](){for(size_t i=0;i<settings_navigation::kPageOrder.size();++i)if(settings_navigation::kPageOrder[i]==settingsPage_)return int(i);return -1;}();
    const Color disabled=rgb(0x1b2838);
    const Color prevColor=index>0?rgb(0x24384a):disabled,nextColor=index>=0&&index<int(settings_navigation::kPageOrder.size())-1?rgb(0x24384a):disabled;
    static constexpr const char* footerLabels[]={"保存","破棄","メニュー","前へ","次へ"};
    auto footerButton=[&](int x,int width,const char* label,Color color,Color textColor){c.rect(x,footerTop,width,settings_navigation::kFooterHeight,color);c.text(x+width/2,footerY,23,label,textColor,false,true);};
    for(size_t i=0;i<settings_navigation::kFooterX.size();++i){
      const Color color=i==0?rgb(0x315b4f):i==2&&settingsPage_==settings_navigation::kMenuPage?rgb(0x315b4f):i==3?prevColor:i==4?nextColor:rgb(0x24384a);
      const Color textColor=(i==3&&index<=0)||(i==4&&(index<0||index>=int(settings_navigation::kPageOrder.size())-1))?sub:ink;
      footerButton(settings_navigation::kFooterX[i],settings_navigation::kFooterWidth,footerLabels[i],color,textColor);
    }
    c.text(1245,116,18,editNotice_,sub,true);
  }
  void changeSettings(int x, int y, uint32_t now) {
    editAt_ = now;
    dirty_ = true;
    editNotice_ = "";
    const int footerAction=settings_navigation::footerActionAt(x,y,platform_.display().height());
    if (footerAction>=0) {
      if (footerAction==0) {
        if (settingsStore_.save(draft_)) {
          xSemaphoreTake(lock_,portMAX_DELAY);settings_ = draft_;dailyFuelUi_.product=settings_.daily.fuelProduct;xSemaphoreGive(lock_);++dailyQueryRevision_;
          controller_.apply(settings_);
          refreshSceneSettings();
          settingsOpen_ = false;
        } else
          editNotice_ = "保存できません";
      } else if (footerAction==1) {
        settingsOpen_ = false;
      } else if(footerAction==2)settingsPage_=settings_navigation::kMenuPage;
      else if(footerAction==3&&settingsPage_!=settings_navigation::kMenuPage)settingsPage_=settings_navigation::adjacent(settingsPage_,-1);
      else if(footerAction==4&&settingsPage_!=settings_navigation::kMenuPage)settingsPage_=settings_navigation::adjacent(settingsPage_,1);
      return;
    }
    if(settingsPage_==settings_navigation::kMenuPage){
      const int item=settings_navigation::menuItemAt(x,y);
      if(item>=0)settingsPage_=settings_navigation::menuPageAt(static_cast<size_t>(item));
      return;
    }
    if(settingsPage_==0||settingsPage_==11){
      const int index=settings_navigation::rotationRowAt(y,platform_.display().height(),settingsPage_==11);
      if(index<0)return;
      auto& row=draft_.rotation[index];
      if(x<530){row.enabled=!row.enabled;if(row.id==SceneId::News)draft_.allowHeadlines=row.enabled;}
      else if(x>=700&&x<950)row.seconds=std::clamp<int>(row.seconds+(x<820?-5:5),10,600);
      else if(x>=950){int target=index+(x<1090?-1:1);if(target>=0&&target<20&&((index<10)==(target<10)))std::swap(row,draft_.rotation[target]);}
      return;
    }
    if (settingsPage_ == 7) {
      if (otaConfirmOpen_ || otaRollbackConfirmOpen_) {
        const bool rollback = otaRollbackConfirmOpen_;
        otaConfirmOpen_ = otaRollbackConfirmOpen_ = false;
        if (y >= 390 && y < 480 && x >= 390 && x < 640) {
          if (rollback) queueOtaAction(OtaAction::Rollback);
          else queueOtaAction(OtaAction::Install);
        }
        return;
      }
      if (otaBusy_.load()) {
        if (y >= 550 && y < 640 && x < 460 && otaProgress_.stage == ota::Stage::Downloading)
          otaCancelRequested_ = true;
        return;
      }
      if (y >= 330 && y < 440) {
        if (x < 410) queueOtaAction(OtaAction::Check);
        else if (x < 810) {
          xSemaphoreTake(lock_, portMAX_DELAY);
          const bool offerValid = otaOfferValid_;
          xSemaphoreGive(lock_);
          if (offerValid) otaConfirmOpen_ = true;
        }
        else if (x >= 810 && otaPreviousVersion_[0]) otaRollbackConfirmOpen_ = true;
      }
      return;
    }
    if (settingsPage_ == 8) {
      auto& smart=draft_.smartRotation;
      using Action=smart_controls::Action;
      switch(smart_controls::at(x,y)){
        case Action::Fixed:smart.enabled=false;break;
        case Action::Smart:smart.enabled=true;break;
        case Action::Quiet:smart.quietAtNight=!smart.quietAtNight;break;
        case Action::Reason:smart.showReason=!smart.showReason;break;
        case Action::Rain:smart.precipitation=!smart.precipitation;break;
        case Action::Infra:smart.infraAnomaly=!smart.infraAnomaly;break;
        case Action::Air:smart.airQuality=!smart.airQuality;break;
        case Action::Space:smart.spaceWeather=!smart.spaceWeather;break;
        case Action::Earth:smart.earthEvent=!smart.earthEvent;break;
        case Action::Streak:smart.maxPriorityConsecutive=smart.maxPriorityConsecutive%4+1;break;
        case Action::Wait:smart.maxStarvationSec=smart.maxStarvationSec>=1800?300:smart.maxStarvationSec+300;break;
        case Action::None:break;
      }
      return;
    }
    if(settingsPage_==9){auto& s=draft_.smartRotation;if(y>=470&&y<535&&x>=80&&x<600){s.outdoorForecastThreshold=s.outdoorForecastThreshold>=31?25:s.outdoorForecastThreshold==25?28:31;return;}if(y<150||y>=384||x<80||x>=1200)return;const int index=((y-150)/78)*2+(x<640?0:1);switch(index){case 0:s.transitDisruption=!s.transitDisruption;break;case 1:s.nationwideRailDisruption=!s.nationwideRailDisruption;break;case 2:s.fuelUpdated=!s.fuelUpdated;break;case 3:s.livingPriceUpdated=!s.livingPriceUpdated;break;case 4:s.outdoorExtreme=!s.outdoorExtreme;break;case 5:s.outdoorForecast=!s.outdoorForecast;break;}return;}
    if(settingsPage_==10){auto& d=draft_.daily;if(y<145)return;
      auto changeCode=[&](char code[3],bool& automatic,int delta){int value=code[0]&&code[1]?((code[0]-'0')*10+code[1]-'0'):1;value+=delta;if(value<1)value=47;if(value>47)value=1;snprintf(code,3,"%02d",value);automatic=false;};
      if(y<225)d.showNationwide=!d.showNationwide;
      else if(y<305){if(x>=760&&x<900)d.transitAutoRegion=!d.transitAutoRegion;else if(x>=920&&x<1030)changeCode(d.transitFixedRegion,d.transitAutoRegion,-1);else if(x>=1040&&x<1150)changeCode(d.transitFixedRegion,d.transitAutoRegion,1);}
      else if(y<385){if(x>=760&&x<900)d.fuelAutoPrefecture=!d.fuelAutoPrefecture;else if(x>=920&&x<1030)changeCode(d.fuelFixedPrefecture,d.fuelAutoPrefecture,-1);else if(x>=1040&&x<1150)changeCode(d.fuelFixedPrefecture,d.fuelAutoPrefecture,1);}
      else if(y<465)d.fuelProduct=(d.fuelProduct+1)%4;
      else if(y<545)editNotice_="全国生活物価データは未提供です";
      else if(y<625)d.wbgtEnabled=!d.wbgtEnabled;
      return;}
    if (settingsPage_ == 2) {
      if (y < 220)
        draft_.renderQuality =
            static_cast<quality::RenderQuality>((static_cast<unsigned>(draft_.renderQuality) + 1) % 4);
      else if (y < 310)
        draft_.dithering = !draft_.dithering;
      else if (y >= 390 && y < 510) {
        diagnosticOpen_ = true;
        diagnosticPage_ = 0;
        settingsOpen_ = false;
      }
      return;
    }
    if(settingsPage_==6){
      auto& d=draft_.disaster;
      if(y<200){if(x<600)d.tsunamiWarningSound=!d.tsunamiWarningSound;else d.tsunamiAdvisorySound=!d.tsunamiAdvisorySound;}
      else if(y<365){const auto hit=audio_controls::hitAt(x,y);if(hit){auto& v=hit.row==0?(hit.column==0?d.tsunamiWarningDay:d.tsunamiAdvisoryDay):(hit.column==0?d.tsunamiWarningNight:d.tsunamiAdvisoryNight);v=audio_controls::adjustPercent(v,hit.delta);}}
      else if(y>=528&&y<610&&alarmQueue_&&!eewDetail_){
        AudioCommand test{x<600?d.tsunamiWarningDay:d.tsunamiAdvisoryDay,x<600?d1001::D1001Chime::Tone::TsunamiWarning:d1001::D1001Chime::Tone::TsunamiAdvisory,audioGeneration_.load(),millis()+1000,true};
        xQueueSend(alarmQueue_,&test,0);editNotice_="テスト音を再生中";
      }
      return;
    }
    if (settingsPage_ == 5) {
      auto& d = draft_.disaster;
      if (y < 200) { if(x<600)d.warningSound=!d.warningSound;else d.forecastSound=!d.forecastSound; }
      else if (y < 365) {const auto hit=audio_controls::hitAt(x,y);if(hit){auto& v=hit.row==0?(hit.column==0?d.warningDay:d.forecastDay):(hit.column==0?d.warningNight:d.forecastNight);v=audio_controls::adjustPercent(v,hit.delta);}}
      else if (y < 445) { if(x<600)d.nightWarning=!d.nightWarning;else d.nightForecast=!d.nightForecast; }
      else if (y < 525) { if(x<600)d.forecastThreshold=3+(d.forecastThreshold-3+1)%7;else d.nationwideWarning=!d.nationwideWarning; }
      else if (y < 610 && alarmQueue_ && !eewDetail_) {
        AudioCommand test{x<600?d.warningDay:d.forecastDay,x<600?d1001::D1001Chime::Tone::Warning:d1001::D1001Chime::Tone::Forecast,audioGeneration_.load(),millis()+1000,true};
        xQueueSend(alarmQueue_,&test,0);editNotice_="テスト音を再生中";
      }
      return;
    }
    if (settingsPage_ == 4) {
      if (y < 220) draft_.disaster.weatherAlertsEnabled = !draft_.disaster.weatherAlertsEnabled;
      else if (y < 310) draft_.disaster.alertInterruptEnabled = !draft_.disaster.alertInterruptEnabled;
      else if (y < 400) draft_.disaster.alertNightPolling = !draft_.disaster.alertNightPolling;
      else if (y < 490) draft_.disaster.eewEnabled = !draft_.disaster.eewEnabled;
      return;
    }
    if (settingsPage_ == 3) {
      if(y<220){if(!chimeFailed_)draft_.chime.enabled=!draft_.chime.enabled;return;}
      for(int i=0;i<3;++i){
        if(y<kChimeControlY[i]||y>=kChimeControlY[i]+kChimeControlHeight)continue;
        int delta=0;
        if(x>=kChimeControlMinusX&&x<kChimeControlMinusX+kChimeControlWidth)delta=-1;
        else if(x>=kChimeControlPlusX&&x<kChimeControlPlusX+kChimeControlWidth)delta=1;
        else return;
        if(i==0)draft_.chime.volumePct=std::clamp<int>(draft_.chime.volumePct+delta*5,0,100);
        else if(i==1)draft_.chime.fromMinute=(draft_.chime.fromMinute+(delta<0?1410:30))%1440;
        else draft_.chime.untilMinute=(draft_.chime.untilMinute+(delta<0?1410:30))%1440;
        return;
      }
      return;
    }
    if (y < 200) {
      if (x < 600)
        draft_.brightnessPct = std::clamp<int>(draft_.brightnessPct + (x < 380 ? -5 : 5), 1, 100);
      else
        draft_.theme = static_cast<Theme>((static_cast<int>(draft_.theme) + 1) % 3);
    } else if (y < 280) {
      if (x < 600)
        draft_.nightEnabled = !draft_.nightEnabled;
      else
        draft_.nightBrightnessPct = std::clamp<int>(draft_.nightBrightnessPct + (x < 950 ? -1 : 1), 1, 100);
    } else if (y < 360) {
      auto& t = x < 600 ? draft_.nightFromMinute : draft_.nightUntilMinute;
      t = (t + (x % 600 < 300 ? 1410 : 30)) % 1440;
    } else if (y < 440 && x < 600)
      draft_.motion = draft_.motion == Motion::Gentle ? Motion::Off : Motion::Gentle;
    else if (y < 440 && x >= 600 && !chimeFailed_)
      draft_.chime.enabled = !draft_.chime.enabled;
    else if (y < 520 && x < 600)
      openWifi();
    else if (y >= 600 && y < 700 && x < 600) {
      draft_ = Settings{};
      editNotice_ = "保存すると初期値を適用";
    }
  }

  void refreshDisaster(uint32_t now, time_t epoch, SceneId) {
    bool interrupt = false; int seismicTab=0;
    const bool eewConnected = eewConnected_.load();
    if (displayedEewConnected_ != eewConnected) {
      displayedEewConnected_ = eewConnected;
      dirty_ = true;
    }
    xSemaphoreTake(lock_, portMAX_DELAY);
    if (displayedDisasterRevision_ != disasterRevision_) {
      displayedAlerts_ = disaster_.alerts;
      displayedRegion_=disaster_.region;
      displayedTyphoons_=typhoons_; displayedSeismic_=seismic_;displayedLiveQuake_=liveQuake_;displayedLiveTsunami_=liveTsunami_;shownRecentQuake_=recentQuake_;shownLocalQuake_=localQuake_;
      displayedDisasterRevision_ = disasterRevision_;
      dirty_ = true;
    }
#ifndef PIXOVUE_FIXTURE
    if(shownEew_!=eewGeneration_){displayedEew_=eewNotice_;shownEew_=eewGeneration_;eewDetail_=displayedEew_.event[0]&&eewEnabled_;dirty_=true;}
    if(eewDetail_ && static_cast<int32_t>(now-displayedEew_.received)>30000){eewDetail_=false;if(displayedLiveTsunami_&&displayedLiveTsunami_->major){disasterDetail_=true;disasterTab_=3;disasterPage_=0;disasterDetailUntil_=0;}dirty_=true;}
#endif
    if(historyArrival_.exchange(false)&&disasterDetail_&&disasterTab_==2)historyNew_=true;
    if(historyShownRevision_!=historyRevision_){
      const bool quakeDetailChanged=shownHistoryDetail_!=historyDetail_;
      shownHistoryPage_=historyPage_;shownHistoryDetail_=historyDetail_;shownTsunamiHistory_=tsunamiHistory_;historyShownRevision_=historyRevision_;
      if(quakeDetailChanged&&historyMap_&&disasterTab_==2&&disaster_map::shouldRefitOnDetailChange(quakeViewport_))quakeViewportReady_=false;
      dirty_=true;
    }
    bool ui = settingsOpen_ || diagnosticOpen_ || wifiUi_.page != miruba::WifiSettings::Page::Closed || touchDown_;
    if (!ui && disaster_.interruptPending) { interrupt = true; disaster_.interruptPending = false; }
    if(!ui&&seismicInterrupt_){seismicInterrupt_=false;if(disasterDetail_&&disasterTab_==2&&historyMap_&&seismicTab_==2)historyNew_=true;else seismicTab=seismicTab_;}
    xSemaphoreGive(lock_);
    const bool fresh = trusted_ && displayedAlerts_.meta.available && !displayedAlerts_.meta.stale &&
                       epoch <= displayedAlerts_.meta.expiresAt && epoch >= displayedAlerts_.meta.fetchedAt;
    const bool liveTsunami=displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled&&eewEnabled_;
    const bool recentQuake=shownRecentQuake_&&epoch>=shownRecentQuake_->reported&&epoch-shownRecentQuake_->reported<=1800;
    const bool localNotice=localQuakeNoticeUntil_&&static_cast<int32_t>(localQuakeNoticeUntil_.load()-now)>0;
    const bool banner = liveTsunami || recentQuake || localNotice || (settings_.disaster.weatherAlertsEnabled || eewEnabled_);
    if (banner != disasterBanner_ || fresh != disasterFresh_ || recentQuake!=recentQuakeBanner_ || localNotice!=localQuakeBanner_) dirty_ = true;
    recentQuakeBanner_=recentQuake;localQuakeBanner_=localNotice;
    disasterBanner_ = banner; disasterFresh_ = fresh;
    if (interrupt && !liveTsunami && fresh && settings_.disaster.alertInterruptEnabled && settings_.disaster.weatherAlertsEnabled) {
      disasterDetail_ = true; disasterPage_ = disasterTab_ = 0; disasterDetailUntil_ = now + 20000; dirty_ = true;
    }
    if(seismicTab&&eewEnabled_&&(!liveTsunami||seismicTab==3)){disasterDetail_=true;disasterTab_=seismicTab;historyMap_=false;tsunamiViewportReady_=false;if(seismicTab==2)requestHistory();disasterPage_=0;disasterDetailUntil_=seismicTab==3?0:now+20000;dirty_=true;}
    if (disasterDetail_ && ((!settings_.disaster.weatherAlertsEnabled&&!eewEnabled_) ||
        (disasterDetailUntil_ && static_cast<int32_t>(now - disasterDetailUntil_) >= 0))) {
      disasterDetail_ = false; dirty_ = true;
    }
  }
  std::string disasterSummary() const {
    const auto& a = displayedAlerts_;
    if(eewEnabled_&&displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled)return "津波情報　気象庁発表　現在の状況は公式情報を確認";
    if(shownLocalQuake_&&localQuakeNoticeUntil_&&static_cast<int32_t>(localQuakeNoticeUntil_.load()-millis())>0)return std::string(displayedRegion_.lastKnown?"地震情報　最終測位地域の観測震度 ":"地震情報　当地観測震度 ")+shownLocalQuake_->quake.localIntensity;
    if(shownRecentQuake_&&time(nullptr)>=shownRecentQuake_->reported&&time(nullptr)-shownRecentQuake_->reported<=1800)return "地震情報　"+std::string(shownRecentQuake_->quake.hypocenter)+"　全国最大震度 "+shownRecentQuake_->quake.maxIntensity;
    if (a.count) return std::string(disasterFresh_ ? "" : "旧情報　") + a.alerts[0].name + "　" + a.areaName + "　" + std::to_string(a.total) + "件";
    if (!disasterFresh_ || !a.meta.available) return "防災情報　未確認";
    if (a.meta.partial) return "気象警報　確認範囲は発表なし・一部未確認　" + std::string(a.areaName);
    if (a.lastKnown) return "気象警報　発表なし　" + std::string(a.areaName);
    return "気象警報　発表なし（対応範囲）";
  }
  void drawDisasterBanner(DisplayCanvas& c) {
    const int y = c.height() - 45;
    const auto& a = displayedAlerts_;
    const auto color = eewEnabled_&&displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled ? rgb(0xb64c40) : a.count && disasterFresh_ ? (a.alerts[0].severity >= 2 ? rgb(0xb64c40) : rgb(0xb4a25b)) : rgb(0x657c8b);
    c.rect(0, y, c.width(), 45, rgb(0x101a26));
    c.rect(0, y, 6, 45, color);
    c.text(24, y + 32, 25, disasterSummary(), rgb(0xe6edf4));

  }
  void drawEewDetail(DisplayCanvas& c) {
    disaster_render::renderEewDetail(c, c.height(), displayedEew_, eewConnected_,
        displayedLiveTsunami_ && displayedLiveTsunami_->major, marketTimestamp(displayedEew_.reportedAt));
  }
  void disasterNavigation(DisplayCanvas& c) {
    disaster_render::navigation(c, disasterTab_);
  }
  void drawDisasterDetail(DisplayCanvas& c) {
    if(disasterTab_==0&&weatherMap_){drawWeatherMap(c);return;}
    if(disasterTab_!=0){c.fill(rgb(0x101a28));drawDisasterOther(c);return;}
    disaster_render::renderWeatherAlert(c, c.height(), displayedAlerts_, disasterFresh_, disasterPage_, marketTimestamp);
  }
  std::string historyTime(const char* value) const {int64_t epoch=0;return value&&*value&&eew::detail::epoch(value,epoch)?marketTimestamp(epoch):"時刻未確認";}
  void intensityBadge(DisplayCanvas& c,int x,int y,const char* value,int radius=22){int rank=eew::intensityRank(value);c.circle({x,y},radius,rank<0?rgb(0x526575):disaster_map::intensityColor(rank));const int size=rank>=5?19:28;c.text(x,y+size/2,size,rank<0?"?":disaster_map::intensityLabel(rank),rgb(0x10222e),false,true);}
  bool mapRepresentative(disaster_map::GeoPoint& p) const {int64_t until=0;return displayedRegion_.meta.available&&ambient::isoEpoch(displayedRegion_.validUntil,until)&&time(nullptr)<until&&disaster_map::representative(displayedRegion_.weatherCode,0,p);}
  void drawHistoryList(DisplayCanvas& c){
    auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9),accent=rgb(0x64ddce),panel=rgb(0x172a3b);
    c.text(42,90,42,"地震情報",ink);
    if(historyNew_)disaster_render::actionButton(c,920,56,320,48,"新着あり　更新",accent,rgb(0x263546),25);
    const auto page=shownHistoryPage_;
    if(page&&page->count){const auto& e=page->entries[0];c.rect(30,112,1220,118,panel);c.text(55,149,23,"最新の地震　"+historyTime(e.occurred[0]?e.occurred:e.reported),accent);c.text(55,198,38,e.hypocenter[0]?e.hypocenter:"震央未確認",ink);c.text(760,190,27,(e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明")+std::string("　深さ ")+(e.depth>=0?number(e.depth,0)+" km":"不明"),sub,true);intensityBadge(c,960,172,e.intensity,23);disaster_render::actionButton(c,1010,150,225,48,"地図を見る",accent,rgb(0x263546),25);}
    constexpr int days[]={1,7,30};constexpr const char* labels[]={"24時間","7日間","30日間"};
    for(int i=0;i<3;++i){int x=30+i*145;c.rect(x,248,136,52,historyDays_==days[i]?rgb(0x55cfc2):panel);c.text(x+68,283,26,labels[i],historyDays_==days[i]?rgb(0x10222e):ink,false,true);}
    c.rect(800,248,150,52,panel);c.text(875,283,26,historyLocal_?"監視地域 ▼":"全国 ▼",ink,false,true);
    c.rect(967,248,283,52,panel);c.text(1108,283,26,std::string("震度")+disaster_map::intensityLabel(historyMinimum_)+"以上 ▼",ink,false,true);
    c.text(52,342,23,"最大震度",sub);c.text(225,342,23,"発生時刻",sub);c.text(460,342,23,"震央地名",sub);c.text(885,342,23,"規模",sub);c.text(1050,342,23,"当地の観測",sub);
    if(!page||!page->meta.available){c.text(60,410,34,historyBusy_?"地震履歴を取得中":historyFailed_?"地震履歴の取得に失敗しました":"地震履歴は未取得です",sub);}
    else{
      for(size_t i=0;i<5&&size_t(historyOffset_)+i<page->count;++i){const auto& e=page->entries[historyOffset_+i];int y=360+int(i)*59;c.rect(30,y,1220,54,i%2==0?panel:rgb(0x132333));intensityBadge(c,99,y+27,e.intensity,20);c.text(209,y+36,23,historyTime(e.occurred[0]?e.occurred:e.reported),ink);c.text(460,y+36,29,e.hypocenter[0]?e.hypocenter:"震央未確認",ink);c.text(885,y+36,23,e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明",ink);c.text(1050,y+36,23,e.localIntensity[0]?std::string("震度 ")+e.localIntensity:"観測未確認",sub);disaster_render::actionButton(c,1168,y+5,70,44,"詳細",accent,rgb(0x263546),19);}
      if(!page->count)c.text(60,410,32,strcmp(page->coverage,"complete")?"収集済み範囲に該当データなし":"対象期間の地震なし",sub);
      c.text(45,690,20,std::string("取得済み　")+(page->coveredFrom[0]?historyTime(page->coveredFrom):"未確認")+(strcmp(page->coverage,"complete")?"　部分取得":"　確認済み"),sub);
      if(historyOffset_>0||historyCursorIndex_>0)disaster_render::actionButton(c,824,660,168,48,"前へ",accent,rgb(0x263546),25);
      if(size_t(historyOffset_+5)<page->count||page->nextCursor[0])disaster_render::actionButton(c,1004,660,236,48,"次へ",accent,rgb(0x263546),25);
    }
    disasterNavigation(c);
  }
  void drawQuakeMap(DisplayCanvas& c){
    auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9),accent=rgb(0x64ddce),panel=rgb(0x172a3b);
    const auto detail=shownHistoryDetail_;const bool matching=detail&&!strcmp(detail->event.id,selectedHistory_.id);
    const auto& e=matching?detail->event:selectedHistory_;
    c.text(42,87,38,"地震情報　震度地図",ink);c.rect(30,107,1220,74,panel);
    c.text(53,156,36,(e.canceled||(displayedLiveQuake_&&displayedLiveQuake_->canceled&&!strcmp(e.id,displayedLiveQuake_->quake.id)))?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認",ink);
    c.text(785,150,26,(e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明")+std::string("　深さ ")+(e.depth>=0?number(e.depth,0)+" km":"不明"),ink,true);
    c.text(1224,150,24,historyTime(e.occurred[0]?e.occurred:e.reported),sub,true);
    std::vector<disaster_map::MapPoint> points;std::vector<disaster_map::GeoPoint> nearby;
    if(matching)for(size_t i=0;i<detail->count;++i){const auto& o=detail->observations[i];disaster_map::GeoPoint p;
      const bool located=!strcmp(o.unit,"region")?disaster_map::representative(o.code,2,p):!strcmp(o.unit,"municipality")?disaster_map::municipalityRepresentative(o.code,p):false;
      if(located){int rank=eew::intensityRank(o.intensity);if(rank>=0){points.push_back({p,rank,1,disaster_map::intensityColor(rank)});nearby.push_back(p);}}}
    disaster_map::GeoPoint local,epicenter{e.latitude,e.longitude};const bool localValid=mapRepresentative(local);
    if(!quakeViewportReady_){disaster_map::automatic(quakeViewport_,localValid?&local:nullptr,e.coordinates?&epicenter:nullptr,nearby,736./465.);quakeViewportReady_=true;}
    const disaster_map::Rect map{30,194,736,465};disaster_map::renderBase(c,quakeViewport_,map);
    disaster_map::renderPoints(c,quakeViewport_,points,map.x,map.y,map.w,map.h);
    if(e.coordinates)disaster_map::renderMarker(c,quakeViewport_,map,epicenter,true);
    if(localValid)disaster_map::renderMarker(c,quakeViewport_,map,local,false);
    c.rect(784,194,466,465,panel);c.text(807,236,27,"全国最大震度",sub);intensityBadge(c,1171,256,e.intensity,28);
    c.text(807,320,26,displayedRegion_.lastKnown?(e.local[0]?std::string("最終測位：")+e.local:"最終測位地域の観測"):e.local[0]?e.local:"監視地域の観測",sub);c.text(807,373,41,e.localIntensity[0]?std::string("震度 ")+e.localIntensity:"未確認",accent);
    c.line({805,396},{1225,396},rgb(0x33495a),1);
    c.text(807,435,24,"津波に関する情報",sub);c.text(807,482,35,displayedLiveTsunami_&&displayedLiveTsunami_->major?"発表情報あり":"確認中",ink);
    c.text(807,541,25,"観測地域・観測点",accent);if(matching&&detail->count>2)disaster_render::actionButton(c,1100,520,140,40,"次へ",accent,rgb(0x263546),22);
    if(matching){for(size_t i=0;i<2&&quakeObservationOffset_+i<detail->count;++i){const auto& obs=detail->observations[quakeObservationOffset_+i];int y=580+int(i)*37;c.text(807,y,23,obs.name,sub);c.text(1222,y,23,std::string("震度 ")+obs.intensity,ink,true);}}
    else c.text(807,580,23,"観測値取得中",sub);
    const char* controls[]={"自動",displayedRegion_.lastKnown?"最終測位":displayedRegion_.fixed?"設定地域":"現在地","全国"};for(int i=0;i<3;++i){int x=30+i*153;c.rect(x,667,145,43,panel);c.text(x+72,697,25,controls[i],accent,false,true);}c.text(750,696,19,"青丸＝地域代表点　×＝震央",sub,true);
    c.rect(1000,667,250,43,panel);c.text(1125,697,27,"一覧に戻る",ink,false,true);disasterNavigation(c);
  }
  void drawTsunamiMap(DisplayCanvas& c){
    auto ledger=displayedLiveTsunami_;std::vector<disaster_map::Coast> coasts;const ambient::Tsunami* selected=nullptr;unsigned counts[4]{};
    if(ledger)for(size_t i=0;i<ledger->areaCount;++i){const auto& a=ledger->areas[i];if(!a.active||a.cancel)continue;int severity=!strcmp(a.kindCode,"52")||!strcmp(a.kindCode,"53")?3:!strcmp(a.kindCode,"51")?2:1;counts[severity]++;coasts.push_back({static_cast<uint32_t>(strtoul(a.code,nullptr,10)),severity});if(!selected||(!selected->local&&a.local))selected=&a;if(tsunamiSelectedCode_[0]&&!strcmp(tsunamiSelectedCode_,a.code))selected=&a;}
    if(ledger&&tsunamiSelectedCode_[0])for(size_t i=0;i<ledger->areaCount;++i)if(ledger->areas[i].active&&!ledger->areas[i].cancel&&!strcmp(tsunamiSelectedCode_,ledger->areas[i].code)){selected=&ledger->areas[i];break;}
    if(!tsunamiViewportReady_){tsunamiViewport_.bounds={20,122,46,154};tsunamiViewport_.zoom=1;tsunamiViewport_.panX=tsunamiViewport_.panY=0;tsunamiViewport_.mode=disaster_map::Mode::Automatic;
      if(selected&&(selected->local||tsunamiSelectedCode_[0])){std::vector<disaster_map::GeoPoint> bounds;uint32_t code=strtoul(selected->code,nullptr,10);for(const auto& path:disaster_map::assets::paths)if(path.kind==2&&path.code==code){bounds.push_back({path.south/10000.,path.west/10000.});bounds.push_back({path.north/10000.,path.east/10000.});}if(!bounds.empty())tsunamiViewport_.bounds=disaster_map::boundsOf(bounds,.3);}
      tsunamiViewportReady_=true;
    }
    int64_t validUntil=0;const bool resolved=displayedRegion_.meta.available&&ambient::isoEpoch(displayedRegion_.validUntil,validUntil)&&time(nullptr)<validUntil&&displayedRegion_.tsunamiCount;
    disaster_map::GeoPoint local;
    const bool localValid=mapRepresentative(local);
    disaster_render::renderTsunamiMap(c, selected, counts, coasts, tsunamiViewport_,
        localValid?&local:nullptr, resolved, eewConnected_, selected&&ambient::tsunamiSeverity(*selected)>=2,
        [this](const char* value){return historyTime(value);});
  }
  void drawTsunamiHistory(DisplayCanvas& c){
    const auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9),accent=rgb(0x64ddce);
    c.text(42,90,42,"津波情報　発表履歴",ink);
    c.text(42,140,24,"直近30日間　全国の発表・観測",sub);
    auto page=shownTsunamiHistory_;
    if(page&&page->meta.available){
      for(size_t i=0;i<5&&tsunamiHistoryOffset_+i<page->count;++i){
        const auto& e=page->entries[tsunamiHistoryOffset_+i];const int y=180+int(i)*90;
        c.rect(30,y,1220,80,rgb(0x172a3b));
        c.text(50,y+35,28,historyTime(e.reported),ink);
        c.text(470,y+35,30,e.canceled?"発表取消":!strcmp(e.type,"VTSE41")?(e.kind[0]?e.kind:"津波予報更新"):"観測更新",accent);
        c.text(1220,y+35,24,std::to_string(e.areas)+" 予報区",sub,true);
        c.text(50,y+66,24,e.area,sub);c.text(1220,y+66,24,e.wave,sub,true);
      }
      if(!page->count)c.text(50,260,32,strcmp(page->coverage,"complete")?"収集済み範囲に発表なし":"対象期間に発表なし",sub);
      c.text(45,659,21,std::string("取得済み　")+(page->coveredFrom[0]?historyTime(page->coveredFrom):"未確認")+(strcmp(page->coverage,"complete")?"　部分取得":"　確認済み"),sub);
      if(tsunamiHistoryOffset_+5<page->count||page->nextCursor[0])disaster_render::actionButton(c,805,667,250,45,"次へ",accent,rgb(0x263546),25);
    }else c.text(50,260,32,historyBusy_?"取得中":historyFailed_?"履歴取得に失敗":"履歴未取得",sub);
    c.rect(1085,679,165,31,rgb(0x172a3b));c.text(1167,703,22,"地図に戻る",ink,false,true);disasterNavigation(c);
  }
  void drawWeatherMap(DisplayCanvas& c){
    c.fill(rgb(0x101a28));const auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9);
    c.text(42,90,42,"気象警報　区域地図",ink);
    disaster_map::GeoPoint local;disaster_map::Viewport viewport;
    const bool known=mapRepresentative(local);if(known)viewport.bounds=disaster_map::centered(local,100,1.58);
    disaster_map::Rect map{30,135,736,525};
    const auto& a=displayedAlerts_;int severity=a.count?a.alerts[0].severity:0;
    uint32_t code=known&&disasterFresh_&&severity?strtoul(displayedRegion_.weatherCode,nullptr,10):0;
    disaster_map::renderBase(c,viewport,map,{},code,severity>=3?3:severity);
    if(known)disaster_map::renderMarker(c,viewport,map,local,false);
    c.text(800,180,27,displayedRegion_.areaName[0]?displayedRegion_.areaName:"監視地域未確認",ink);
    for(size_t i=0;i<std::min<size_t>(a.count,5);++i)c.text(800,240+int(i)*67,28,a.alerts[i].name,disaster_map::coastColor(a.alerts[i].severity));
    c.text(800,615,24,disasterFresh_?"区域単位の発表情報":"最新状況未確認",sub);
    c.rect(1010,675,230,35,rgb(0x354354));c.text(1125,700,24,"警報本文",ink,false,true);disasterNavigation(c);
  }
  void drawTyphoonMap(DisplayCanvas& c,const ambient::TyphoonStorm& storm){
    disaster_render::renderTyphoonMap(c, storm, [this](const char* value){return historyTime(value);});
  }
  void drawTsunamiAreas(DisplayCanvas& c){
    const auto ink=rgb(0xe5eef8),sub=rgb(0x9fb7c9),accent=rgb(0x64ddce);c.text(42,90,42,"津波情報　全国の発表区",ink);
    auto ledger=displayedLiveTsunami_;unsigned active=0,shown=0;
    if(ledger)for(size_t i=0;i<ledger->areaCount;++i){auto& a=ledger->areas[i];if(!a.active||a.cancel)continue;
      if(active++<tsunamiAreaOffset_||shown>=5)continue;
      int y=150+int(shown++)*96;c.rect(30,y,1220,87,rgb(0x172a3b));
      c.text(50,y+39,30,a.name,ink);c.text(620,y+39,28,a.kind,disaster_map::coastColor(ambient::tsunamiSeverity(a)));
      c.text(1220,y+39,25,a.wave,sub,true);c.text(50,y+72,22,a.local?"監視地域の関連沿岸":a.arrival,sub);disaster_render::actionButton(c,1130,y+45,108,37,"地図",accent,rgb(0x263546),22);
    }
    if(!active)c.text(50,260,32,"発表区は未確認です",sub);
    if(tsunamiAreaOffset_>0)disaster_render::actionButton(c,40,666,220,46,"前へ",accent,rgb(0x263546),25);
    if(tsunamiAreaOffset_+5<active)disaster_render::actionButton(c,805,666,250,46,"次へ",accent,rgb(0x263546),25);
    c.rect(1085,679,165,31,rgb(0x172a3b));c.text(1167,703,22,"地図に戻る",ink,false,true);disasterNavigation(c);
  }
  void drawDisasterOther(DisplayCanvas& c){
    const auto ink=rgb(0xe9f0f7), sub=rgb(0x9eb3c5), accent=rgb(0xe3bc7c);
    const int64_t now=time(nullptr);
    if(disasterTab_==2){if(historyMap_)drawQuakeMap(c);else drawHistoryList(c);return;}
    if(disasterTab_==3&&disasterPage_==0){drawTsunamiMap(c);return;}
    if(disasterTab_==3&&disasterPage_==1){drawTsunamiHistory(c);return;}
    if(disasterTab_==3&&disasterPage_==2){drawTsunamiAreas(c);return;}
    if(disasterTab_==1){
      c.text(70,100,48,"気象庁　台風情報",ink);
      const auto& data=displayedTyphoons_;
      const bool fresh=data&&data->meta.available&&!data->meta.stale&&trusted_&&now<=data->meta.expiresAt;
      if(!fresh)c.text(70,175,32,"最新状況未確認",accent);
      if(data&&data->count){
        const auto& storm=data->storms[std::min<size_t>(disasterPage_,data->count-1)];
        if(typhoonMap_){drawTyphoonMap(c,storm);return;}
        c.text(70,225,40,std::string(storm.number)+"　"+storm.name+"　"+storm.classification,ink);
        c.text(70,280,32,std::string(storm.size)+"　"+storm.strength+"　"+storm.reportedAt,sub);
        for(size_t i=0;i<std::min<size_t>(storm.count,5);++i){const auto& p=storm.points[i];int y=350+int(i)*66;
          c.text(70,y,24,std::string(p.label)+"　"+p.at,sub);
          c.text(70,y+30,23,p.center,ink);
          c.text(1190,y,25,(p.pressure>=0?std::to_string(p.pressure)+" hPa　":"")+(p.wind>=0?std::to_string(p.wind)+" m/s　":"")+p.direction,ink,true);
        }
        if(data->count>1){disaster_render::actionButton(c,1040,620,200,44,"次の台風",ink,rgb(0x354354),24);}
        c.rect(1010,675,230,35,rgb(0x354354));c.text(1125,700,24,"予報地図",ink,false,true);
      }else if(fresh&&data->complete&&!data->activeCount)c.text(70,300,42,"発生中の台風なし（確認範囲）",ink);
      else c.text(70,300,36,"台風情報未取得",sub);
    }else{
      c.text(70,100,48,"津波情報　DMDATA.JP",ink);
      const auto& data=displayedSeismic_;
      c.text(70,166,32,"津波現況は未確認　公式情報を確認してください",accent);
      if(displayedLiveTsunami_&&displayedLiveTsunami_->valid){const auto& ledger=*displayedLiveTsunami_;
        size_t displayed=0,skipped=0,total=0;
        for(size_t i=0;i<ledger.areaCount;++i){const auto& area=ledger.areas[i];if(area.active&&!area.cancel)++total;}
        for(size_t i=0;i<ledger.areaCount&&displayed<4;++i){const auto& t=ledger.areas[i];if(!t.active||t.cancel)continue;if(skipped++<size_t(disasterPage_*4))continue;
          int y=245+int(displayed++)*100;
          c.text(70,y,31,std::string(t.name)+"　"+t.kind,rgb(0xffb3a4));
          c.text(70,y+35,24,std::string(t.reportedAt)+"　"+t.wave+"　"+t.arrival,sub);
          c.text(70,y+64,23,t.local?"監視地域の関連沿岸":"全国発表・当地との対応未判定",sub);
        }
        if(total==0)c.text(70,280,34,"現在の警報を確認できません",sub);
        if(total>4)disaster_render::actionButton(c,1010,652,230,48,std::to_string(disasterPage_+1)+" / "+std::to_string((total+3)/4)+"　次へ",ink,rgb(0x354354),24);
      }else if(data&&data->tsunamiRegionResolved){
        for(size_t i=0;i<std::min<size_t>(data->tsunamiCount,4);++i){const auto& t=data->tsunami[i];int y=245+int(i)*106;
          c.text(70,y,30,std::string(t.name)+"　"+(t.cancel?"取消":t.kind),ink);
          c.text(70,y+35,24,std::string(t.reportedAt)+"　"+t.wave+"　"+t.arrival,sub);
          c.text(70,y+67,22,std::string(t.station)+"　"+t.stationWave,sub);
        }
      }else c.text(70,245,29,data&&data->tsunamiNotApplicable?"監視地域は津波予報区に該当しません":"津波予報区を確認できません",sub);
    }
    c.text(70,710,22,"補助表示　気象庁の公式情報を確認してください",sub);
    disasterNavigation(c);
  }
  int themePhase(int minute) const {
    return minute < 360 || minute >= 1200 ? 3 : minute < 600 ? 0 : minute < 1020 ? 1 : 2;
  }
  uint64_t fingerprint(SceneId scene, const Data& d, uint32_t monitorRevision, int64_t monitorBucket) const {
    uint64_t h = 1469598103934665603ULL;
    auto byte = [&](uint8_t v) { h = (h ^ v) * 1099511628211ULL; };
    auto str = [&](const std::string& t) {
      for (auto c : t) byte(c);
      byte(0);
    };
    auto numeric = [&](double n) {
      uint64_t bits;
      memcpy(&bits, &n, sizeof bits);
      for (unsigned i = 0; i < 8; ++i) byte(bits >> (i * 8));
    };
    byte(static_cast<unsigned>(scene));
    byte(static_cast<unsigned>(d.theme));
    byte(themePhase(d.minuteOfDay));
    switch (scene) {
      case SceneId::Clock:
        str(d.date);
        str(d.location);
        str(d.condition);
        numeric(d.weatherCode);
        byte(d.daylightKnown);
        byte(d.daylight);
        numeric(d.temperature);
        byte(d.weatherValid);
        byte(d.trusted);
        break;
      case SceneId::Night:
        break;
      case SceneId::Weather:
        str(d.location);
        str(d.condition);
        numeric(d.weatherCode);
        byte(d.daylightKnown);
        byte(d.daylight);
        str(d.observedAt);
        numeric(d.temperature);
        byte(d.weatherValid);
        for (auto& hour : d.hours) {
          str(hour.label);
          numeric(hour.temp);
          numeric(hour.rainPct);
          numeric(hour.weatherCode);
          byte(hour.valid);
        }
        break;
      case SceneId::Forecast:
        str(d.location);
        for (auto& day : d.forecast) {
          str(day.day);
          str(day.condition);
          numeric(day.weatherCode);
          numeric(day.high);
          numeric(day.low);
          byte(day.valid);
        }
        break;
      case SceneId::Markets:
        str(d.marketName);
        str(d.marketObserved);
        str(d.marketStatus);
        numeric(d.marketValue);
        numeric(d.change);
        numeric(d.marketChangePct);
        byte(d.marketValid);
        byte(d.marketChangeValid);
        for (size_t i = 0; i < d.seriesCount; ++i) numeric(d.series[i]);
        break;
      case SceneId::Indoor:
        numeric(d.indoorTemperature);
        numeric(d.humidity);
        str(d.indoorObserved);
        for (size_t i = 0; i < d.indoorSeriesCount; ++i) numeric(d.indoorSeries[i]);
        byte(d.indoorValid);
        byte(d.humidityValid);
        break;
      case SceneId::News:
        str(d.headline);
        str(d.summary);
        str(d.publisher);
        break;
      case SceneId::Journey:
        str(d.journey);
        str(d.journeyObserved);
        str(d.journeyRouteStatus);
        str(d.journeyMapId);
        byte(d.journeyMapSize != 0);
        numeric(d.journeyDistanceKm);
        byte(d.journeyDistanceValid);
        for (auto point : d.journeyPath) {
          numeric(point.x);
          numeric(point.y);
        }
        break;
      case SceneId::Traffic:
        str(d.traffic);
        str(d.trafficAttribution);
        byte(d.trafficOverviewValid);
        str(d.trafficArea);
        str(d.trafficObserved);
        numeric(d.trafficCongestion);
        numeric(d.trafficAccident);
        numeric(d.trafficRestrictions);
        numeric(d.trafficClosures);
        byte(d.trafficRestrictionCountValid);
        byte(d.trafficRoadsTruncated);
        numeric(d.trafficRoadTotal);
        for (const auto& road : d.trafficRoads) {
          str(road.name);
          numeric(road.congestion);
          numeric(road.accident);
          numeric(road.restrictions);
          numeric(road.closures);
          byte(road.delayValid);
          byte(road.affectedValid);
          numeric(road.delayMinutes);
          numeric(road.affectedKm);
        }
        break;
      case SceneId::Astronomy:
        str(d.sunrise);
        str(d.sunset);
        str(d.moonAge);
        byte(d.astroValid);
        break;
      case SceneId::Cost:
        byte(d.costValid);
        numeric(d.todayUsd);
        numeric(d.monthUsd);
        numeric(d.todayCalls);
        numeric(d.monthCalls);
        str(d.costDate);
        str(d.costMonth);
        str(d.costObserved);
        break;
      case SceneId::Infra:
      case SceneId::InfraWorld:
      case SceneId::InternetHealth:
        str(d.trafficObserved);
        break;
      case SceneId::Earth:
      case SceneId::AirQuality:
      case SceneId::SpaceWeather:
      case SceneId::Transit:
      case SceneId::FuelPrices:
      case SceneId::CostOfLiving:
      case SceneId::OutdoorConditions:
        numeric(monitorRevision);
        numeric(monitorBucket);
        break;
    }
    return h;
  }
  DiagnosticInfo diagnosticInfo() const {
    DiagnosticInfo info;
    info.colorBits = platform_.colorBits();
    info.framebufferBytes = platform_.framebufferBytes();
    info.internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    info.psramFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    info.largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    info.frameMicros = frameMicros_;
    info.transferMicros = platform_.transferMicros();
    info.lastTransferBytes = platform_.transferredBytes();
    info.frameCount = frameCount_;
    info.fps = measuredFps_;
    info.mode = qualityName(settings_.renderQuality);
    const esp_app_desc_t* description = esp_app_get_description();
    info.version = description ? description->version : "unknown";
    info.dithering = settings_.dithering;
    return info;
  }
  void recordFrame(uint64_t start, uint32_t now) {
    const auto ended = esp_timer_get_time();
    frameMicros_ = ended - start;
    if (pendingTouchMicros_) {
      touchResponseMicros_ = ended - pendingTouchMicros_;
      pendingTouchMicros_ = 0;
    }
    ++frameCount_;
    if (!fpsFrom_) {
      fpsFrom_ = now;
      fpsCount_ = 0;
    }
    ++fpsCount_;
    if (now - fpsFrom_ >= 1000) {
      measuredFps_ = fpsCount_ * 1000.f / (now - fpsFrom_);
      fpsFrom_ = now;
      fpsCount_ = 0;
    }
  }
  void drawDiagnosticFrame(uint32_t now) {
    if (dirty_) {
      const auto start = esp_timer_get_time();
      DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering);
      renderDiagnostic(canvas, diagnosticPage_, canvas.width(), canvas.height(), diagnosticInfo());
      platform_.update();
      recordFrame(start, now);
      dirty_ = false;
      lastBenchmark_ = now;
      lastDiagnosticStats_ = now;
      fpsFrom_ = now;
      fpsCount_ = 0;
      return;
    }
    if (diagnosticPage_ == 2 && now - lastBenchmark_ >= 33) {
      const auto start = esp_timer_get_time();
      lastBenchmark_ = now - lastBenchmark_ > 66 ? now : lastBenchmark_ + 33;
      DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering);
      const int old = benchmarkPosition_;
      benchmarkPosition_ = (benchmarkPosition_ + 8) % 1120;
      int left = 40 + std::min<int>(old, benchmarkPosition_),
          right = 40 + std::max<int>(old, benchmarkPosition_) + 70;
      canvas.rect(left, 520, right - left, 112, rgb(0x1a2736));
      canvas.circle({75 + int(benchmarkPosition_), 575}, 32, rgb(0x73e2bf));
      if (now - lastDiagnosticStats_ >= 1000) {
        lastDiagnosticStats_ = now;
        canvas.rect(650, 228, 590, 190, rgb(0x101418));
        canvas.text(660, 266, 30, "描画 " + std::to_string(frameMicros_) + " µs", rgb(0xeaf5fe));
        canvas.text(660, 314, 30, "転送 " + std::to_string(platform_.transferMicros()) + " µs",
                    rgb(0xeaf5fe));
        canvas.text(660, 362, 30, "更新 " + std::to_string(platform_.transferredBytes()) + " B",
                    rgb(0xeaf5fe));
        canvas.text(660, 410, 30,
                    "FPS " + number(measuredFps_, 1) + " / frames " + std::to_string(frameCount_),
                    rgb(0x73e2bf));
        platform_.update(std::min(left, 650), 228, std::max(right, 1240) - std::min(left, 650), 404);
      } else
        platform_.update(left, 520, right - left, 112);
      recordFrame(start, now);
    }
  }

 public:
  void begin() {
    ready_ = platform_.begin();
    if (!ready_) return;
    resetDiagnostics_.begin(platform_.serial());
    platform_.setBrightness(13);
    settings_ = settingsStore_.load();
    dailyFuelUi_.product=settings_.daily.fuelProduct;
    controller_.apply(settings_);
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 1);
#ifdef PIXOVUE_FIXTURE
    Settings training=settings_;
    for(auto& entry:training.rotation)if(entry.id==SceneId::Infra||entry.id==SceneId::InfraWorld)entry.enabled=true;
    controller_.apply(training);
#endif
    refreshSceneSettings();
    ambientEndpoint_ = AmbientEndpoint::load();
    if (configStore_.load(config_) == miruba::ConfigStore::Load::Missing &&
        configStore_.loadInitialWifi(config_.wifi[0]))
      config_.wifiCount = 1;
    lock_ = xSemaphoreCreateMutex();
    if (!lock_) {
      ready_ = false;
      return;
    }
    apiMutex_ = xSemaphoreCreateMutex();
    if (!apiMutex_) { ready_ = false; return; }
#ifdef PIXOVUE_FIXTURE
    infraFixture();
#endif
    chimeQueue_ = xQueueCreate(1, sizeof(uint8_t));
    alarmQueue_ = xQueueCreate(6, sizeof(AudioCommand));
    if (!chimeQueue_ || xTaskCreatePinnedToCore(chimeTask, "pixovue-chime", 32768, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      chimeFailed_ = true;
    active_ = this;
    sntp_set_time_sync_notification_cb(onTime);
    platform_.beginWireless();
    wifiUi_.setScreen(tab5::d1001Screen, false);
#ifdef PIXOVUE_FIXTURE
    trusted_ = true;
    setenv("TZ", "JST-9", 1);
    tzset();
    struct timeval t{1797834000, 0};
    settimeofday(&t, nullptr);
#else
    if (xTaskCreatePinnedToCoreWithCaps(historyTask,"pixovue-history",24576,this,1,nullptr,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS)status("履歴データ取得タスク起動失敗");
    seismicQueue_=xQueueCreate(4,sizeof(SeismicMessage));
    if(!seismicQueue_||xTaskCreatePinnedToCoreWithCaps(seismicTask,"pixovue-seismic",24576,this,2,nullptr,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS){if(seismicQueue_)vQueueDelete(seismicQueue_);seismicQueue_=nullptr;status("地震・津波解析タスク起動失敗");}
    if (xTaskCreatePinnedToCore(eewTask, "pixovue-eew", 32768, this, 2, nullptr, tskNO_AFFINITY) != pdPASS)
      status("緊急地震速報タスク起動失敗");
    if (xTaskCreatePinnedToCore(disasterTask, "pixovue-alerts", 49152, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("防災情報取得タスク起動失敗");
    if (xTaskCreatePinnedToCore(ambientTask, "pixovue-ambient", 32768, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("追加データ取得タスク起動失敗");
    if (xTaskCreatePinnedToCore(task, "pixovue-net", 65536, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("通信タスクの確保に失敗");
#endif
#ifndef PIXOVUE_FIXTURE
    if (!config_.wifiCount) {
      settingsOpen_ = true;
      draft_ = settings_;
      settingsPage_ = 12;
      editAt_ = millis();
      openWifi();
    }
#endif
    otaRollbackReady_ = ota::updateReady();
    otaBootVerificationPending_ = ota::bootPendingVerification();
    otaBootVerified_ = !otaBootVerificationPending_;
    otaBootVerifyAt_ = millis() + 60000;
    otaBootStableTicks_ = 0;
    platform_.serial().println("PIXOVUE READY 2");
  }
  void tick(uint32_t now) {
    if (!ready_) return;
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 2);
    if (now - resetSampleAt_ >= 1000) {
      resetSampleAt_ = now;
      resetDiagnostics_.sampleHeap();
    }
    serviceSerial(now);
    const uint32_t restartAt = otaRestartAt_.load();
    if (restartAt && static_cast<int32_t>(now - restartAt) >= 0) {
      ESP.restart();
    }
    serviceWifi();
    const time_t epoch = time(nullptr);
    struct tm t{};
    localtime_r(&epoch, &t);
    int minute = t.tm_hour * 60 + t.tm_min;
    availability(epoch);
    const SmartRotationInput smartInput = smartRotationInput(epoch,now);
    controller_.tick(now, minute, trusted_, !chimeFailed_, available_, epoch / 60,
                     settings_.smartRotation.enabled ? &smartInput : nullptr);
    if (otaBootVerificationPending_ && !otaBootVerified_) {
      if (otaBootStableTicks_ < UINT16_MAX) ++otaBootStableTicks_;
      if (static_cast<int32_t>(now - otaBootVerifyAt_) >= 0 && otaBootStableTicks_ >= 30) {
        const ota::Status result = ota::confirmBoot();
        if (result == ota::Status::BootConfirmed || result == ota::Status::NoPendingVerification) {
          otaBootVerified_ = true;
          otaRollbackReady_ = ota::updateReady();
          otaSetResult(result);
        }
      }
    }
#ifdef PIXOVUE_FIXTURE
    static bool infraTrainingStarted=false;
    if(!infraTrainingStarted){
      infraTrainingStarted=true;
      for(size_t i=0;i<settings_.rotation.size()&&controller_.scene()!=SceneId::Infra;++i)controller_.previous(now,available_);
      if(!controller_.paused())controller_.togglePause(now);
      dirty_=true;
    }
#endif
    night_ = controller_.night();
    nightSchedule_ = controller_.scheduledNight();
    if (controller_.chimeDue() && !chimeFailed_ && chimeQueue_) {
      const uint8_t volume = settings_.chime.volumePct;
      xQueueOverwrite(chimeQueue_, &volume);
    }
    if (otaInstallScreen_.load()) {
      refreshDisaster(now, epoch, controller_.scene());
      if (!eewDetail_) {
        const auto sample = platform_.touch();
        if (otaScreenDrawn_ && sample.released && sample.x >= 450 && sample.x < 830 &&
            sample.y >= 572 && sample.y < 640 && otaScreenStage_ == ota::Stage::Downloading) {
          otaCancelRequested_ = true;
        }
        touchDown_ = false;
        clockTapCandidate_ = false;
        drawOtaInstallScreen(now);
        return;
      }
    }
    if (otaScreenDrawn_) {
      otaScreenDrawn_ = false;
      dirty_ = true;
    }
    const auto touch = platform_.touch();
    const bool mapOpen=disasterDetail_&&((disasterTab_==2&&historyMap_)||(disasterTab_==3&&disasterPage_==0))&&!eewDetail_;
    if(mapOpen&&touch.pressed&&touch.x<765&&touch.y>=190&&touch.y<650){
      auto& viewport=disasterTab_==3?tsunamiViewport_:quakeViewport_;
      if(touch.count>=2&&touch.x2>=0){float distance=std::hypot(float(touch.x-touch.x2),float(touch.y-touch.y2));if(pinchDistance_>8&&distance>8){disaster_map::zoom(viewport,distance/pinchDistance_);dirty_=true;}pinchDistance_=distance;mapGesture_=true;}
      else if(touch.count==1&&mapGesture_&&pinchDistance_==0){disaster_map::pan(viewport,touch.x-mapTouchX_,touch.y-mapTouchY_);dirty_=true;}
      else if(touch.count==1&&!mapGesture_){mapGesture_=true;}
      mapTouchX_=touch.x;mapTouchY_=touch.y;pinchDistance_=touch.count>=2?pinchDistance_:0;
    }
    if(mapGesture_&&touch.released){mapGesture_=false;pinchDistance_=0;touchDown_=false;clockTapCandidate_=false;return;}

    if (touch.pressed && !touchDown_ && touch.count == 1) {
      touchDown_ = true;
      downX_ = touch.x;
      downY_ = touch.y;
      downAt_ = now;
      touchCancelled_ = false;
      touchTravel_ = 0;
    }
    if (touchDown_ && touch.pressed) {
      touchCancelled_ |= touch.count != 1;
      touchTravel_ = std::max(touchTravel_, std::max(std::abs(touch.x - downX_), std::abs(touch.y - downY_)));
    }
    if (touch.released && touchDown_) {
      touchDown_ = false;
      if (touchCancelled_) { clockTapCandidate_ = false; return; }
      pendingTouchMicros_ = esp_timer_get_time();
      const SceneId touchScene = controller_.scene();
      const bool clockShortcutScene = touchScene != SceneId::Clock;
      const bool shortStationaryTap = touchTravel_ < 24 && now - downAt_ < 800;
      const Gesture releaseGesture = controller_.touch(downAt_, now, touch.x - downX_, touch.y - downY_);
      if (!shortStationaryTap) {
        clockTapCandidate_ = false;
      } else if (clockShortcutScene && !settingsOpen_ && !diagnosticOpen_ &&
                 wifiUi_.page == miruba::WifiSettings::Page::Closed &&
                 !disasterDetail_ && !eewDetail_ && !otaInstallScreen_.load()) {
        constexpr uint32_t kClockDoubleTapMs = 350;
        constexpr int kClockDoubleTapDistance = 80;
        const bool secondTap = clockTapCandidate_ && clockTapScene_ == touchScene &&
            now - clockTapAt_ <= kClockDoubleTapMs &&
            std::abs(touch.x - clockTapX_) <= kClockDoubleTapDistance &&
            std::abs(touch.y - clockTapY_) <= kClockDoubleTapDistance;
        if (secondTap) {
          clockTapCandidate_ = false;
          if (touchScene == SceneId::Night) controller_.beginDayOverride(now);
          else controller_.returnToClock(now, clockTapPaused_);
          dirty_ = true;
          return;
        }
        clockTapCandidate_ = true;
        clockTapAt_ = now;
        clockTapX_ = touch.x;
        clockTapY_ = touch.y;
        clockTapPaused_ = controller_.paused();
        clockTapScene_ = touchScene;
      } else {
        clockTapCandidate_ = false;
      }
      if(eewDetail_){
        if(touch.y>platform_.display().height()-140 && touch.x<platform_.display().width()/2){
          xSemaphoreTake(lock_,portMAX_DELAY);eewState_.mute(displayedEew_.event);if(!displayedEew_.event[0])++audioGeneration_;xSemaphoreGive(lock_);
        }else if(touch.y>platform_.display().height()-140){eewDetail_=false;if(displayedLiveTsunami_&&displayedLiveTsunami_->major){disasterDetail_=true;disasterTab_=3;disasterPage_=0;disasterDetailUntil_=0;}}
        dirty_=true;
      } else if(!settingsOpen_&&!diagnosticOpen_&&!disasterDetail_&&
                !(touchTravel_<24&&now-downAt_>=800)&&
                (controller_.scene()==SceneId::Infra||controller_.scene()==SceneId::InfraWorld)&&
                touchTravel_<=50&&releaseGesture!=Gesture::Next&&releaseGesture!=Gesture::Previous){
        controller_.holdCurrent(now);
        if(infraView_==infra::View::World){
          const int worldCard=infra::worldCardAt(touch.x,touch.y);
          if(worldCard>=0){
            const size_t index=infraWorldOffset_+size_t(worldCard);
            xSemaphoreTake(lock_,portMAX_DELAY);infra::WorldRow rows[infra::kEvents]{};
            const size_t count=infraPublished_?infra::worldRows(*infraPublished_,infraCountry_,rows,infra::kEvents):0;
            if(index<count)openInfraDetailLocked(rows[index].event->id,infra::View::World);
            xSemaphoreGive(lock_);
          }else if(touch.y<platform_.display().height()-100){
            const char* code=infra_world::countryAt(touch.x,touch.y,32,96,824,platform_.display().height()-192);
            if(code){if(!strcmp(infraCountry_,code))infraCountry_[0]=0;else strlcpy(infraCountry_,code,sizeof(infraCountry_));infraWorldOffset_=0;infraWorldPageAt_=now;}
          }else if(touch.y>=760&&touch.x>1000){infraCountry_[0]=0;infraWorldOffset_=0;infraView_=infra::View::Services;}
          dirty_=true;
        }
        else if(infraView_==infra::View::Services){if(touch.y>=720&&touch.y<760){xSemaphoreTake(lock_,portMAX_DELAY);size_t count=infraPublished_?infraPublished_->serviceCount:0;xSemaphoreGive(lock_);infraOffset_=infraOffset_+12<count?infraOffset_+12:0;}else if(touch.y>=760){if(touch.x>1150){infraView_=infra::View::World;infraWorldOffset_=0;infraWorldPageAt_=now;}else if(touch.x>1000){infraAwsOffset_=0;infraView_=infra::View::Aws;}}else if(const int card=infra::serviceCardAt(touch.x,touch.y);card>=0){const size_t i=infraOffset_+size_t(card);xSemaphoreTake(lock_,portMAX_DELAY);if(infraPublished_&&i<infraPublished_->serviceCount){if(!strcmp(infraPublished_->services[i].id,"aws")){infraAwsOffset_=0;infraView_=infra::View::Aws;}else if(infraPublished_->services[i].eventId[0]){openInfraDetailLocked(infraPublished_->services[i].eventId,infra::View::Services);}}xSemaphoreGive(lock_);}dirty_=true;}
        else if(infraView_==infra::View::Aws){
          xSemaphoreTake(lock_,portMAX_DELAY);
          const size_t count=infraPublished_?infraPublished_->regionCount:0;
          if(infraAwsOffset_>=count)infraAwsOffset_=0;
          size_t selected=count;
          if(touch.y>=760){infraView_=infra::View::Services;}
          else if(touch.y>=704){
            if(touch.x>=600)infraAwsOffset_=infra::nextAwsPage(infraAwsOffset_,count);
            else selected=touch.x<360?6:7;
          } else if(const int card=infra::awsCardAt(touch.x,touch.y);card>=0){
            selected=infraAwsOffset_+size_t(card);
          }
          if(selected<count&&infraPublished_->regions[selected].eventId[0]){
            openInfraDetailLocked(infraPublished_->regions[selected].eventId,infra::View::Aws);
          }
          xSemaphoreGive(lock_);dirty_=true;
        }
        else {
          xSemaphoreTake(lock_,portMAX_DELAY);
          if(touch.y>=760||(touch.x<612&&touch.y<170)){
            infraView_=infraPreviousView_;infraWorldPageAt_=now;closeInfraDetailLocked();dirty_=true;
          }else if(touch.y>=704&&touch.x>=1000&&infra::detailMatchesSelection(infraDetailPublished_.get(),infraSelectedId_,infraDetailReady_)&&infraDetailPublished_->nextCursor[0]){
            strlcpy(infraDetailCursor_,infraDetailPublished_->nextCursor,sizeof(infraDetailCursor_));
            ++infraDetailRequest_;infraDetailReady_=false;infraDetailFailed_=false;infraDetailRetryAt_=0;dirty_=true;
          }
          xSemaphoreGive(lock_);
        }
      } else if (!settingsOpen_ && !diagnosticOpen_ && !disasterDetail_ && !eewDetail_ &&
                 touchTravel_ < 24 && now - downAt_ < 800 &&
                 !(disasterBanner_ && touch.y >= platform_.display().height() - 45) &&
                 (controller_.scene()==SceneId::Transit||controller_.scene()==SceneId::FuelPrices||
                  controller_.scene()==SceneId::CostOfLiving||controller_.scene()==SceneId::OutdoorConditions)){
        const SceneId scene=controller_.scene();bool handled=false;
        if(scene==SceneId::Transit){
          std::shared_ptr<const dailydata::Railway> snapshot;xSemaphoreTake(lock_,portMAX_DELAY);snapshot=railwayPublished_;xSemaphoreGive(lock_);
          static const dailydata::Railway empty{};const int oldView=dailyRailUi_.view,oldPage=dailyRailUi_.page;
          xSemaphoreTake(lock_,portMAX_DELAY);handled=daily_render::touchRailway(snapshot?*snapshot:empty,dailyRailUi_,touch.x,touch.y);xSemaphoreGive(lock_);
          if(handled){
            if(oldView!=dailyRailUi_.view&&dailyRailUi_.view==1)dailyRailUi_.page=0;
            if(dailyRailUi_.view==1&&(dailyRailUi_.page!=oldPage||oldView!=1)){dailyRailServerPage_=static_cast<uint32_t>(dailyRailUi_.page);++dailyQueryRevision_;}
            if(dailyRailUi_.favoriteToggle){dailyRailUi_.favoriteToggle=false;DailyMonitorSettings before{};xSemaphoreTake(lock_,portMAX_DELAY);before=settings_.daily;auto& d=settings_.daily;
              const dailydata::RailRoute* route=nullptr;if(dailyRailUi_.view==1&&snapshot&&dailyRailUi_.selected>=0&&dailyRailUi_.selected<snapshot->region.routeCount)route=&snapshot->region.routes[dailyRailUi_.selected];
              else if(dailyRailUi_.view==2&&snapshot&&dailyRailUi_.selected>=0&&dailyRailUi_.selected<snapshot->favoriteRouteCount)route=&snapshot->favoriteRoutes[dailyRailUi_.selected];
              if(route){size_t found=d.favoriteRouteCount;for(size_t i=0;i<d.favoriteRouteCount;++i)if(!strcmp(d.favoriteRouteIds[i],route->canonicalRouteId)){found=i;break;}
                if(found<d.favoriteRouteCount){for(size_t i=found+1;i<d.favoriteRouteCount;++i)strlcpy(d.favoriteRouteIds[i-1],d.favoriteRouteIds[i],sizeof(d.favoriteRouteIds[0]));d.favoriteRouteIds[--d.favoriteRouteCount][0]=0;}
                else if(d.favoriteRouteCount<8)strlcpy(d.favoriteRouteIds[d.favoriteRouteCount++],route->canonicalRouteId,sizeof(d.favoriteRouteIds[0]));}
              xSemaphoreGive(lock_);if(route){if(persistDailySettings(before))++dailyQueryRevision_;else editNotice_="お気に入りを保存できません";}
            }
          }
        }else if(scene==SceneId::FuelPrices){
          std::shared_ptr<const dailydata::FuelPrices> snapshot;xSemaphoreTake(lock_,portMAX_DELAY);snapshot=fuelPricesPublished_;xSemaphoreGive(lock_);
          xSemaphoreTake(lock_,portMAX_DELAY);const int before=dailyFuelUi_.product;handled=daily_render::touchFuel(dailyFuelUi_,touch.x,touch.y,snapshot?snapshot->comparisonCount:47);xSemaphoreGive(lock_);
          if(handled&&before!=dailyFuelUi_.product){DailyMonitorSettings beforeSettings{};xSemaphoreTake(lock_,portMAX_DELAY);beforeSettings=settings_.daily;settings_.daily.fuelProduct=static_cast<uint8_t>(dailyFuelUi_.product);xSemaphoreGive(lock_);if(persistDailySettings(beforeSettings))++dailyQueryRevision_;}
        }else if(scene==SceneId::CostOfLiving){
          std::shared_ptr<const dailydata::CostOfLiving> snapshot;xSemaphoreTake(lock_,portMAX_DELAY);snapshot=costOfLivingPublished_;xSemaphoreGive(lock_);
          static const dailydata::CostOfLiving empty{};
          int previousView=0;
          xSemaphoreTake(lock_,portMAX_DELAY);previousView=dailyCostUi_.view;handled=daily_render::touchCost(snapshot?*snapshot:empty,dailyCostUi_,touch.x,touch.y);xSemaphoreGive(lock_);
          if(handled&&daily_render::costCpiNeedsRefresh(previousView,dailyCostUi_.view,snapshot?snapshot->cpiSeriesCount:0))++dailyQueryRevision_;
          if(handled&&snapshot&&dailyCostUi_.view!=0){const auto* rows=dailyCostUi_.view==2?snapshot->cpiSeries:snapshot->cards;const size_t count=dailyCostUi_.view==2?snapshot->cpiSeriesCount:snapshot->cardCount;
            if(dailyCostUi_.selected>=0&&size_t(dailyCostUi_.selected)<count){const char* selected=rows[dailyCostUi_.selected].seriesId;DailyMonitorSettings beforeSettings{};bool changed=false;
              xSemaphoreTake(lock_,portMAX_DELAY);beforeSettings=settings_.daily;changed=strcmp(settings_.daily.costSeriesId,selected)!=0;if(changed)strlcpy(settings_.daily.costSeriesId,selected,sizeof(settings_.daily.costSeriesId));xSemaphoreGive(lock_);
              if(changed&&persistDailySettings(beforeSettings))++dailyQueryRevision_;}}
        }else{xSemaphoreTake(lock_,portMAX_DELAY);handled=daily_render::touchOutdoor(dailyOutdoorUi_,touch.x,touch.y);xSemaphoreGive(lock_);}
        if(handled)controller_.holdCurrent(now);
        dirty_=true;
      } else if (!settingsOpen_ && !diagnosticOpen_ && !disasterDetail_ && !eewDetail_ &&
                 touchTravel_ < 24 && now - downAt_ < 800 &&
                 !(disasterBanner_ && touch.y >= platform_.display().height() - 45) &&
                 (controller_.scene() == SceneId::Earth || controller_.scene() == SceneId::AirQuality ||
                  controller_.scene() == SceneId::SpaceWeather)) {
        bool handled = false;
        if (controller_.scene() == SceneId::Earth) { static const scenedata::Earth empty{}; xSemaphoreTake(lock_,portMAX_DELAY);auto earth=earthPublished_;xSemaphoreGive(lock_);handled=scenerender::touchEarth(earth?*earth:empty,earthUi_,touch.x,touch.y); }
        else if (controller_.scene() == SceneId::AirQuality) handled = scenerender::touchAir(airUi_, touch.x, touch.y);
        else handled = scenerender::touchSpace(spaceUi_, touch.x, touch.y);
        if (handled) controller_.holdCurrent(now);
        else if (releaseGesture == Gesture::TogglePause) controller_.togglePause(now);
        dirty_ = true;
      } else if(const auto control=internet_health::mapControlAt(touch.x,touch.y);
                !settingsOpen_&&!diagnosticOpen_&&!disasterDetail_&&controller_.scene()==SceneId::InternetHealth&&
                touchTravel_<24&&now-downAt_<800&&
                (control.family||control.root>=0||
                 (touch.x>=internet_health::kMapRect.x&&touch.x<internet_health::kMapRect.x+internet_health::kMapRect.w&&
                  touch.y>=internet_health::kMapRect.y&&touch.y<internet_health::kMapRect.y+internet_health::kMapRect.h))){
        if(control.family){controller_.holdCurrent(now);internetHealthIpv6_=!internetHealthIpv6_;}
        else if(control.root>=0){controller_.holdCurrent(now);internetHealthRoot_=static_cast<size_t>(control.root);}
        else {
          xSemaphoreTake(lock_,portMAX_DELAY);
          const auto snapshot=internetHealthPublished_;
          xSemaphoreGive(lock_);
          static const internet_health::WorldSnapshot empty{};
          constexpr auto map=internet_health::kMapRect;
          const char* code=internet_health::mapCountryAt(snapshot?*snapshot:empty,touch.x,touch.y,map.x,map.y,map.w,map.h);
          if(code){controller_.holdCurrent(now);xSemaphoreTake(lock_,portMAX_DELAY);if(strcmp(internetHealthCountry_,code)){strlcpy(internetHealthCountry_,code,sizeof(internetHealthCountry_));internetHealthDetailRetryAt_.store(0);++internetHealthRevision_;}xSemaphoreGive(lock_);}else controller_.togglePause(now);
        }
        dirty_=true;
      } else if (disasterDetail_ && !settingsOpen_ && !diagnosticOpen_) {
        if((disasterTab_==0||disasterTab_==1)&&touch.x>=1010&&touch.x<1240&&touch.y>=675&&touch.y<710){if(disasterTab_==0)weatherMap_=!weatherMap_;else typhoonMap_=!typhoonMap_;disasterDetailUntil_=0;dirty_=true;}
        else if(disasterTab_==2&&touch.y<719){
          if(historyMap_){
            if(touch.y>=660&&touch.x<490){if(touch.x<180)quakeViewportReady_=false;else if(touch.x<334){disaster_map::GeoPoint point;if(mapRepresentative(point)){quakeViewport_.bounds=disaster_map::centered(point,100,1.58);quakeViewport_.zoom=1;quakeViewport_.panX=quakeViewport_.panY=0;quakeViewport_.mode=disaster_map::Mode::Current;}}else{quakeViewport_.bounds={20,122,46,154};quakeViewport_.zoom=1;quakeViewport_.panX=quakeViewport_.panY=0;quakeViewport_.mode=disaster_map::Mode::National;}}
            else if(touch.y>=660&&touch.x>=1000)historyMap_=false;
            else if(touch.y>=520&&touch.y<560&&touch.x>=1100&&touch.x<1240&&shownHistoryDetail_&&shownHistoryDetail_->count>2)quakeObservationOffset_=(quakeObservationOffset_+2)%shownHistoryDetail_->count;
          }else if(touch.y<110&&touch.x>=900&&historyNew_){historyNew_=false;resetHistoryFilter();}
          else if(touch.y>=241&&touch.y<=307){
            if(touch.x<465){int i=std::clamp((touch.x-30)/145,0,2);constexpr int days[]={1,7,30};historyDays_=days[i];}
            else if(touch.x>=800&&touch.x<950)historyLocal_=!historyLocal_;
            else if(touch.x>=960)historyMinimum_=historyMinimum_%9+1;
            resetHistoryFilter();
          }else if(shownHistoryPage_){
            if(touch.y>=112&&touch.y<230&&shownHistoryPage_->count){openHistoryEntry(shownHistoryPage_->entries[0]);}
            else if(touch.y>=352&&touch.y<655){int index=historyOffset_+std::max(0,(touch.y-360)/59);if(index<int(shownHistoryPage_->count))openHistoryEntry(shownHistoryPage_->entries[index]);}
            else if(touch.y>=655&&touch.x>=820){
              if(touch.x>=1000){if(size_t(historyOffset_+5)<shownHistoryPage_->count)historyOffset_+=5;else if(shownHistoryPage_->nextCursor[0]){if(historyCursors_.size()>historyCursorIndex_+1)historyCursors_.resize(historyCursorIndex_+1);historyCursors_.push_back(shownHistoryPage_->nextCursor);++historyCursorIndex_;historyOffset_=0;requestHistory(false,nullptr,historyCursors_.back().c_str());}}
              else if(historyOffset_>=5)historyOffset_-=5;else if(historyCursorIndex_>0){--historyCursorIndex_;historyOffset_=0;requestHistory(false,nullptr,historyCursors_[historyCursorIndex_].c_str());}
            }
          }
          dirty_=true;
        }else if(disasterTab_==3&&disasterPage_==2&&touch.y>=150&&touch.y<630&&displayedLiveTsunami_){
          unsigned index=tsunamiAreaOffset_+unsigned((touch.y-150)/96),seen=0;
          for(size_t i=0;i<displayedLiveTsunami_->areaCount;++i){const auto& a=displayedLiveTsunami_->areas[i];if(!a.active||a.cancel)continue;if(seen++==index){strlcpy(tsunamiSelectedCode_,a.code,sizeof(tsunamiSelectedCode_));tsunamiViewportReady_=false;disasterPage_=0;break;}}
          dirty_=true;
        }else if(disasterTab_==3&&disasterPage_==0&&touch.x>=784&&touch.y>=545&&touch.y<675){disasterPage_=2;tsunamiAreaOffset_=0;dirty_=true;}
        else if(disasterTab_==3&&disasterPage_==2&&touch.y>=660&&touch.y<719){
          if(touch.x>=1085)disasterPage_=0;else if(touch.x>=785)tsunamiAreaOffset_+=5;else if(touch.x<300&&tsunamiAreaOffset_>=5)tsunamiAreaOffset_-=5;dirty_=true;
        }else if(disasterTab_==3&&touch.y>=660&&touch.y<719){if(touch.x<180){tsunamiSelectedCode_[0]=0;tsunamiViewport_.bounds={20,122,46,154};tsunamiViewport_.zoom=1;tsunamiViewport_.panX=tsunamiViewport_.panY=0;tsunamiViewportReady_=true;disasterPage_=0;}else if(touch.x>=1085){if(disasterPage_==1)disasterPage_=0;else{disasterPage_=1;tsunamiHistoryOffset_=0;requestHistory(false,nullptr,nullptr,true);}}
          else if(disasterPage_==1&&touch.x>=785&&shownTsunamiHistory_){if(tsunamiHistoryOffset_+5<shownTsunamiHistory_->count)tsunamiHistoryOffset_+=5;else if(shownTsunamiHistory_->nextCursor[0]){tsunamiHistoryOffset_=0;requestHistory(false,nullptr,shownTsunamiHistory_->nextCursor,true);}}
          else if(touch.x>=935){disasterDetail_=false;disasterDetailUntil_=0;}
          else if(touch.x>=785){xSemaphoreTake(lock_,portMAX_DELAY);tsunamiMuted_=true;xSemaphoreGive(lock_);}
          dirty_=true;}
        else if(const int navTab=disaster_render::navigationTabAt(touch.x,touch.y);navTab>=0){disasterTab_=navTab;weatherMap_=typhoonMap_=false;historyMap_=false;tsunamiViewportReady_=false;disasterPage_=0;disasterDetailUntil_=0;if(disasterTab_==2&&(!shownHistoryPage_||historyNew_)){historyNew_=false;resetHistoryFilter();}}
        else if(disaster_render::navigationCloseAt(touch.x,touch.y))disasterDetail_=false;
        else if(touch.y>=625&&touch.y<669&&touch.x>=1060&&touch.x<1240){
          if(disasterTab_==0&&displayedAlerts_.count>4)disasterPage_=(disasterPage_+1)%int((displayedAlerts_.count-1+2)/3);
          else if(disasterTab_==1&&displayedTyphoons_&&displayedTyphoons_->count)disasterPage_=(disasterPage_+1)%int(displayedTyphoons_->count);
          else if(disasterTab_==3&&displayedLiveTsunami_){size_t count=0;for(size_t i=0;i<displayedLiveTsunami_->areaCount;++i)if(displayedLiveTsunami_->areas[i].active&&!displayedLiveTsunami_->areas[i].cancel)++count;if(count>4)disasterPage_=(disasterPage_+1)%int((count+3)/4);}
          disasterDetailUntil_=0;
        }else if(disasterDetailUntil_)disasterDetail_=false;
        dirty_ = true;
      } else if (diagnosticOpen_) {
        if (now - downAt_ >= 800) {
          diagnosticOpen_ = false;
          dirty_ = true;
        } else {
          diagnosticPage_ = (diagnosticPage_ + 1) % 3;
          dirty_ = true;
        }
      } else if (wifiUi_.page != miruba::WifiSettings::Page::Closed) {
        wifiInput(touch.x, touch.y);
        editAt_ = now;
      } else if (settingsOpen_)
        changeSettings(touch.x, touch.y, now);
      else if (disasterBanner_ && touchTravel_ < 24 && now - downAt_ < 800 && touch.y >= platform_.display().height() - 45) {
        disasterDetail_ = true; disasterDetailUntil_ = 0; disasterPage_ = 0; disasterTab_ = displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled?3:(shownRecentQuake_&&epoch-shownRecentQuake_->reported<=1800)||(shownLocalQuake_&&static_cast<int32_t>(localQuakeNoticeUntil_.load()-now)>0)?2:0;if(disasterTab_==2)resetHistoryFilter(); dirty_ = true;
      } else {
        switch (releaseGesture) {
          case Gesture::Next:
            controller_.next(now, available_);
            break;
          case Gesture::Previous:
            controller_.previous(now, available_);
            break;
          case Gesture::TogglePause:
            controller_.togglePause(now);
            break;
          case Gesture::OpenSettings:
            if (touchTravel_ >= 24) break;
            settingsOpen_ = true;
            draft_ = settings_;
            editAt_ = now;
            settingsPage_ = 12;
            break;
          default:
            break;
        }
        dirty_ = true;
      }
    }
    if (settingsOpen_ && wifiUi_.page == miruba::WifiSettings::Page::Closed && now - editAt_ >= 60000) {
      settingsOpen_ = false;
      dirty_ = true;
    }
    const auto scene = controller_.scene();
    if(scene!=lastScene_&&infraView_==infra::View::Detail){xSemaphoreTake(lock_,portMAX_DELAY);closeInfraDetailLocked();xSemaphoreGive(lock_);infraView_=infra::View::Services;}
    refreshDisaster(now, epoch, scene);
    if(scene==SceneId::Infra||scene==SceneId::InfraWorld){
      if(scene!=lastScene_){infraView_=scene==SceneId::Infra?infra::View::Services:infra::View::World;infraAutoPage_=controller_.infraPage();infraWorldOffset_=0;infraWorldPageAt_=now;if(scene==SceneId::Infra)infraOffset_=infraAutoPage_*12;}
      else if(scene==SceneId::Infra&&infraAutoPage_!=controller_.infraPage()){infraAutoPage_=controller_.infraPage();infraOffset_=infraAutoPage_*12;infraView_=infra::View::Services;dirty_=true;}
      xSemaphoreTake(lock_,portMAX_DELAY);
      if(infraView_==infra::View::World&&infraPublished_){
        infra::WorldRow rows[infra::kEvents]{};const size_t count=infra::worldRows(*infraPublished_,infraCountry_,rows,infra::kEvents);
        if(infraWorldOffset_&&infraWorldOffset_>=count){infraWorldOffset_=0;infraWorldPageAt_=now;dirty_=true;}
        const size_t pages=(count+4)/5;
        if(pages>1&&!touchDown_){
          uint32_t interval=6000;for(const auto& entry:settings_.rotation)if(entry.id==SceneId::InfraWorld){interval=std::min<uint32_t>(6000,std::max<uint32_t>(2000,entry.seconds*1000u/pages));break;}
          if(now-infraWorldPageAt_>=interval){infraWorldOffset_=(infraWorldOffset_+5<count)?infraWorldOffset_+5:0;infraWorldPageAt_=now;dirty_=true;}
        }
      }
      if(infraDrawnRevision_!=infraRevision_||now-infraFreshnessAt_>=10000){dirty_=true;infraDrawnRevision_=infraRevision_;infraFreshnessAt_=now;}xSemaphoreGive(lock_);}
    if(scene==SceneId::InternetHealth){
      xSemaphoreTake(lock_,portMAX_DELAY);
      const uint64_t staleKey=internetHealthPublished_?internet_health::worldStaleKey(*internetHealthPublished_,epoch):0;
      if(internetHealthRevision_!=internetHealthDrawn_||internetHealthStaleKey_!=staleKey){
        dirty_=true;internetHealthDrawn_=internetHealthRevision_;internetHealthStaleKey_=staleKey;
      }
      xSemaphoreGive(lock_);
    }
    if (scene != lastScene_ && scene == SceneId::Markets) changeMarket();
    if (scene != lastScene_ && scene == SceneId::News) changeNews(epoch);
    uint32_t revision, monitorRevision;
    xSemaphoreTake(lock_, portMAX_DELAY);
    revision = shared_.revision + internetHealthRevision_;
    monitorRevision=monitorSceneRevision_;
    xSemaphoreGive(lock_);
    if (scene != lastScene_ && scene != SceneId::Night && lastScene_ != SceneId::Night && !settingsOpen_ &&
        trusted_ && settings_.motion == Motion::Gentle && settings_.transitionMs) {
      transitionAt_ = now;
      transitionActive_ = true;
    }
    if (controller_.night() || settingsOpen_ || settings_.motion == Motion::Off ||
        now - transitionAt_ >= settings_.transitionMs)
      transitionActive_ = false;
    int brightness = controller_.brightness() * 255 / 100;
    if (transitionActive_)
      brightness = brightness * (30 + 70 * (now - transitionAt_) / settings_.transitionMs) / 100;
    if (brightness != lastBrightness_) {
      platform_.setBrightness(brightness);
      lastBrightness_ = brightness;
    }
    const bool ui = settingsOpen_ || wifiUi_.page != miruba::WifiSettings::Page::Closed || disasterDetail_ || eewDetail_;
    refreshDeviceStatus(now, epoch, scene, ui);
    if (diagnosticOpen_ && !eewDetail_) {
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 7);
      deviceStatusDrawn_ = false;
      renderResources_.invalidateStatus();
      drawDiagnosticFrame(now);
      return;
    }
    const bool timed = scene == SceneId::Clock || scene == SceneId::Night;
    const bool phaseChanged = themePhase(minute) != lastPhase_;
    const bool monitorScene = scene==SceneId::Earth||scene==SceneId::AirQuality||scene==SceneId::SpaceWeather;
    const bool earthSolarDue = monitorScene && epoch > 0 && epoch / 300 != lastSolarBucket_;
    const bool request = dirty_ || scene != lastScene_ || (timed && minute != lastMinute_) || phaseChanged ||
                         revision != lastRevision_ || lastTrusted_ != trusted_ || earthSolarDue;
    if (request) {
      auto data = snapshot(epoch);
      const auto key = fingerprint(scene, data, monitorRevision, epoch/300);
      const bool unchanged =
          !dirty_ && !ui && scene == lastScene_ && key == lastVisualKey_ && lastTrusted_ == trusted_;
      const auto start = esp_timer_get_time();
      if (unchanged && timed && minute != lastMinute_ && minute >= lastMinute_ &&
          renderResources_.clockValid && !disasterDetail_ && !eewDetail_) {
        DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene,
                             true);
        if (canvas.restoreClock()) {
          const bool dark =
              data.theme == Theme::Dark || (data.theme == Theme::Auto && (minute < 360 || minute >= 1200));
          if (scene == SceneId::Night)
            canvas.text(canvas.width() / 2, canvas.height() / 2 + 100, 220, data.time, rgb(0xb48066), false,
                        true);
          else
            canvas.text(80, canvas.height() * 62 / 100, 268, data.time, ambientForeground(dark));
          resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 5);
          platform_.update(renderResources_.patchX, renderResources_.patchY, renderResources_.patchW,
                           renderResources_.patchH);
          recordFrame(start, now);
        }
      } else if (!unchanged || (timed && minute != lastMinute_) || earthSolarDue) {
        renderResources_.invalidateClock();
        auto& display = platform_.display();
        DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene,
                             !ui && !disasterDetail_ && !eewDetail_);
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene),
                                   (scene == SceneId::Infra || scene == SceneId::InfraWorld) &&
                                           infraView_ == infra::View::World
                                       ? 3
                                       : 2);
        if (eewDetail_) { drawEewDetail(canvas); renderedView_="eew"; }
        else if (wifiUi_.page != miruba::WifiSettings::Page::Closed)
          wifiUi_.draw(display);
        else if (settingsOpen_)
          drawSettings(canvas);
        else if (disasterDetail_) { drawDisasterDetail(canvas); renderedView_="disaster"; }
        else if(scene==SceneId::Infra||scene==SceneId::InfraWorld){drawInfra(canvas,scene);renderedView_=sceneName(scene);}
        else if(scene==SceneId::InternetHealth){
          std::shared_ptr<const internet_health::WorldSnapshot> health;xSemaphoreTake(lock_,portMAX_DELAY);health=internetHealthPublished_;xSemaphoreGive(lock_);
          static const internet_health::WorldSnapshot empty{};
          std::shared_ptr<const internet_health::WorldDetail> detail;xSemaphoreTake(lock_,portMAX_DELAY);detail=internetHealthDetail_;xSemaphoreGive(lock_);
          internet_health::renderWorld(canvas,health?*health:empty,detail.get(),internetHealthCountry_,internetHealthIpv6_,internetHealthRoot_,trusted_,static_cast<int64_t>(epoch),display.width(),display.height());
          renderedView_=sceneName(scene);
          if(controller_.paused()&&!controller_.night())canvas.text(statusOverlayRect(canvas.width(),canvas.height()).x-16,36,22,"Ⅱ",rgb(0x8693a2),true);
        }
        else if(scene==SceneId::Earth||scene==SceneId::AirQuality||scene==SceneId::SpaceWeather){
          std::shared_ptr<const scenedata::Earth> earth;std::shared_ptr<const scenedata::AirQuality> air;std::shared_ptr<const scenedata::SpaceWeather> space;
          std::shared_ptr<const uint8_t> image;size_t imageSize=0;char imageId[65]{};
          xSemaphoreTake(lock_,portMAX_DELAY);earth=earthPublished_;air=airQualityPublished_;space=spaceWeatherPublished_;image=earthImage_;imageSize=earthImageSize_;strlcpy(imageId,earthImageId_,sizeof(imageId));xSemaphoreGive(lock_);
          const bool dark=data.theme==Theme::Dark||(data.theme==Theme::Auto&&(minute<360||minute>=1200));
          if(scene==SceneId::Earth){static const scenedata::Earth empty{};const bool matching=image&&earth&&earth->satellite.assetId[0]&&!std::strcmp(earth->satellite.assetId,imageId);scenerender::earth(canvas,earth?*earth:empty,earthUi_,epoch,dark,matching?image.get():nullptr,matching?imageSize:0);}
          else if(scene==SceneId::AirQuality){static const scenedata::AirQuality empty{};scenerender::air(canvas,air?*air:empty,airUi_,epoch,dark);}
          else {static const scenedata::SpaceWeather empty{};scenerender::space(canvas,space?*space:empty,spaceUi_,epoch,dark);}
          lastSolarBucket_=epoch/300;
          renderedView_=sceneName(scene);
          if(disasterBanner_)drawDisasterBanner(canvas);
          if(controller_.paused()&&!controller_.night())canvas.text(statusOverlayRect(canvas.width(),canvas.height()).x-16,36,22,"Ⅱ",rgb(0x8693a2),true);
#ifdef PIXOVUE_FIXTURE
          canvas.text(80,display.height()-84,22,"開発用の合成データ",rgb(0x9a8890));
#endif
        }
        else if(scene==SceneId::Transit||scene==SceneId::FuelPrices||scene==SceneId::CostOfLiving||scene==SceneId::OutdoorConditions){
          std::shared_ptr<const dailydata::Railway> rail;std::shared_ptr<const dailydata::FuelPrices> fuel;
          std::shared_ptr<const dailydata::CostOfLiving> living;std::shared_ptr<const dailydata::OutdoorConditions> outdoor;
          xSemaphoreTake(lock_,portMAX_DELAY);rail=railwayPublished_;fuel=fuelPricesPublished_;living=costOfLivingPublished_;outdoor=outdoorPublished_;
          if(scene==SceneId::Transit&&!settings_.daily.showNationwide&&dailyRailUi_.view==0){dailyRailUi_.view=1;dailyRailUi_.page=0;dailyRailUi_.selected=-1;dailyRailServerPage_=0;++dailyQueryRevision_;}
          if(scene==SceneId::Transit&&dailyRailUi_.view==1&&rail&&rail->region.pageCount){
            if(dailyRailUi_.page>=static_cast<int>(rail->region.pageCount)){dailyRailUi_.page=static_cast<int>(rail->region.pageCount-1);dailyRailServerPage_=static_cast<uint32_t>(dailyRailUi_.page);++dailyQueryRevision_;}
            else if(rail->region.page==dailyRailServerPage_.load()&&dailyRailUi_.page!=static_cast<int>(rail->region.page)){dailyRailUi_.page=static_cast<int>(rail->region.page);}
          }
          xSemaphoreGive(lock_);
          const bool dark=data.theme==Theme::Dark||(data.theme==Theme::Auto&&(minute<360||minute>=1200));
          if(scene==SceneId::Transit){static const dailydata::Railway empty{};daily_render::railway(canvas,rail?*rail:empty,dailyRailUi_,epoch,dark);}
          else if(scene==SceneId::FuelPrices){static const dailydata::FuelPrices empty{};daily_render::fuelPrices(canvas,fuel?*fuel:empty,dailyFuelUi_,epoch,dark);}
          else if(scene==SceneId::CostOfLiving){static const dailydata::CostOfLiving empty{};daily_render::cost(canvas,living?*living:empty,dailyCostUi_,epoch,dark);}
          else {static const dailydata::OutdoorConditions empty{};daily_render::outdoor(canvas,outdoor?*outdoor:empty,dailyOutdoorUi_,epoch,dark);}
          renderedView_=sceneName(scene);if(disasterBanner_)drawDisasterBanner(canvas);
          if(controller_.paused()&&!controller_.night())canvas.text(statusOverlayRect(canvas.width(),canvas.height()).x-16,36,22,"Ⅱ",rgb(0x8693a2),true);
#ifdef PIXOVUE_FIXTURE
          canvas.text(80,display.height()-84,22,"開発用の合成データ",rgb(0x9a8890));
#endif
        }
        else {
          render(canvas, scene, data, display.width(), display.height());
          renderedView_=sceneName(scene);
          if (disasterBanner_) drawDisasterBanner(canvas);
          if (!trusted_) canvas.text(80, display.height() - 64, 28, "時刻を確認中", rgb(0x9fb6cc));
          if (controller_.paused() && !controller_.night())
            canvas.text(statusOverlayRect(canvas.width(), canvas.height()).x - 16, 36, 22, "Ⅱ", rgb(0x8693a2), true);
#ifdef PIXOVUE_FIXTURE
          canvas.text(display.width() - 70, display.height() - 20, 24, "開発用の合成データ", rgb(0x9a8890),
                      true);
#endif
        }
#ifdef PIXOVUE_FIXTURE
        if(disasterDetail_||eewDetail_)canvas.text(70,38,25,"開発用の合成データ・訓練表示",rgb(0xefd09b));
#endif
        if(!ui&&!controller_.night()&&settings_.smartRotation.enabled&&settings_.smartRotation.showReason&&controller_.smartPriority()) {
          const char* reason=controller_.smartPriority()==80?"通信障害":controller_.smartPriority()==55?"降水予報":
              controller_.smartPriority()==50?"AQI上昇":controller_.smartPriority()==45?"宇宙天気":"自然現象新着";
          canvas.rect(690,8,190,38,rgb(0x263546));canvas.text(785,36,20,reason,rgb(0x73e2bf),false,true);
        }
        canvas.captureStatusBackdrop();
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 6);
        drawStatusOverlay(canvas, deviceStatus_, canvas.width(), canvas.height());
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 4);
        platform_.update();
        drawnDeviceStatus_ = deviceStatus_;
        deviceStatusDrawn_ = true;
        recordFrame(start, now);
      }
      dirty_ = false;
      lastScene_ = scene;
      lastMinute_ = minute;
      lastRevision_ = revision;
      lastFrame_ = now;
      lastVisualKey_ = key;
      lastPhase_ = themePhase(minute);
      lastTrusted_ = trusted_;
    }
    // Restore the native scene pixels and redraw the transparent status corner.
    // The underlying gradient and the clock patch remain independent.
    if (!deviceStatusDrawn_ || deviceStatus_ != drawnDeviceStatus_) {
      const auto start = esp_timer_get_time();
      DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene, false);
      if (!canvas.restoreStatusBackdrop()) {
        dirty_ = true; // If the backdrop could not be captured, redraw the scene instead of leaving ghost text.
        return;
      }
      drawStatusOverlay(canvas, deviceStatus_, canvas.width(), canvas.height());
      const auto rect = statusOverlayRect(canvas.width(), canvas.height());
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 4);
      platform_.update(rect.x, rect.y, rect.w, rect.h);
      drawnDeviceStatus_ = deviceStatus_;
      deviceStatusDrawn_ = true;
      recordFrame(start, now);
    }
  }
};
}  // namespace pixovue
