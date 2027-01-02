#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_jpeg_dec.h>
#include <esp_app_desc.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <freertos/idf_additions.h>
#include <mbedtls/sha256.h>
#include <nvs.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <new>
#include <memory>
#include <tuple>

#include "D1001Progress.hpp"
#include "AmbientData.hpp"
#include "NewsReader.hpp"
#include "AmbientEndpoint.hpp"
#include "HomeApi.hpp"
#include "HomeSnapshot.hpp"
#include "BatteryIndicator.hpp"
#include "BoardTransport.hpp"
#if defined(PIXOVUE_DIAGNOSTIC_UPLOAD)
#include "D1001CrashUpload.hpp"
#endif
#include "Chime.hpp"
#include "DevicePlatform.hpp"
#include "Diagnostic.hpp"
#include "DisasterData.hpp"
#include "DisasterRender.hpp"
#include "DmdataTransport.hpp"
#include "DisasterTelegram.hpp"
#include "EewLedger.hpp"
#include "SpaceAlertData.hpp"
#include "SpaceAlertAudio.hpp"
#include "EewNotification.hpp"
#include "DisasterSnapshot.hpp"
#include "LiveSeismic.hpp"
#include "DisasterHistory.hpp"
#include "DisasterMap.hpp"
#include "InfraMonitor.hpp"
#include "InfraRender.hpp"
#include "InfraWorldData.hpp"
#include "HomeLayout.hpp"
#include "ClassicHome.hpp"
#include "GalleryRender.hpp"
#include "GalleryLibrary.hpp"
#include "SettingsStyle.hpp"
#include "HomeServicesRender.hpp"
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
#include "CellularRuntime.hpp"
#include "CellularControls.hpp"
#include "PortraitSettings.hpp"
#include "ObservatoryUpdate.hpp"
#include "PortraitDisaster.hpp"
#include "PortraitScenes.hpp"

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
  ambient::Meta weatherMeta{};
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
  enum class OtaAction : uint8_t { None, Check, Install, Rollback };
  resetdiag::Diagnostics resetDiagnostics_;
  uint32_t resetSampleAt_ = 0;
  miruba::DevicePlatform platform_;
  miruba::ConfigStore configStore_;
  SettingsStore settingsStore_;
  OrientationFilter orientationFilter_;
  display_orientation_controls::Preview orientationPreview_;
  uint8_t previewRemaining_ = 0;
  DisplayOrientation restoreOrientation_ = DisplayOrientation::Auto;
  DisplayOrientation priorOrientation_ = DisplayOrientation::Auto;
  bool orientationSensorAvailable_ = false, previewAuto_ = false;
  bool samplingOrientation_ = false;
  uint32_t orientationSampleStart_ = 0;
  bool portraitDisplay() const { return isPortrait(platform_.orientation()); }

  void invalidateGesture() {
    touchDown_ = mapGesture_ = clockTapCandidate_ = false;
    touchCancelled_ = true;
    pinchDistance_ = 0;
    touchTravel_ = 0;
    targetsAtDown_.fill(-1);
  }
  void revertOrientation() {
    if (!orientationPreview_.revert(draft_.displayOrientation, settings_.displayOrientation)) return;
    previewAuto_ = false;
    restoreOrientation_ = orientationPreview_.previousEffective();
    orientationFilter_.resetCandidate();
    dirty_ = true;
  }

  // UI task only. Never advance scene timers, reconfigure links or synthesize
  // a user interaction when the device moves.
  void serviceOrientation(uint32_t now) {
    namespace controls = display_orientation_controls;
    const bool previewPage = settingsOpen_ && settingsPage_ == controls::kPage;
    if (orientationPreview_.active() && (!previewPage || !orientationPreview_.secondsLeft(now))) {
      revertOrientation();
      if (previewPage) editNotice_ = "向きを元に戻しました";
    }
    const uint8_t remaining=previewPage && orientationPreview_.active() ? orientationPreview_.secondsLeft(now) : 0;
    if(remaining!=previewRemaining_){
      if(portraitDisplay())dirty_=true;
      previewRemaining_=remaining;
    }
    const auto mode = orientationPreview_.active() ? draft_.displayOrientation : settings_.displayOrientation;
    const bool automatic = mode == DisplayOrientation::Auto;
    if (samplingOrientation_ && now - orientationSampleStart_ >= 5000) samplingOrientation_ = false;
    platform_.setOrientationMonitoring(automatic || previewPage || samplingOrientation_);
    const auto sample = platform_.orientationSample();
    if (previewPage && orientationSensorAvailable_ != sample.available) dirty_ = true;
    orientationSensorAvailable_ = sample.available;
    const bool busy = touchDown_ || platform_.touchActive() || mapGesture_ || eewDetail_ ||
        otaBusy_.load() || otaInstallScreen_.load();
    const bool hold = busy || (settingsOpen_ && (!previewPage || !previewAuto_)) ||
        wifiUi_.page != miruba::WifiSettings::Page::Closed ||
        (disasterDetail_ && disasterTab_==3 && displayedLiveTsunami_ &&
         displayedLiveTsunami_->major && !displayedLiveTsunami_->canceled);
    orientationFilter_.sample(sample,platform_.orientation(),!automatic || hold);
    const bool restoring = isFixedOrientation(restoreOrientation_);
    const auto target = restoring ? restoreOrientation_ : automatic ? orientationFilter_.pending() : mode;
    if (!isFixedOrientation(target) || (busy && !restoring)) return;
    if (target == platform_.orientation()) {
      restoreOrientation_ = DisplayOrientation::Auto;
      return;
    }
    if (!canDraw(now)) return;
    const auto previous = platform_.orientation();
    if (!platform_.setOrientation(target)) {
      revertOrientation();
      editNotice_ = "画面の向きを変更できません";
      return;
    }
    if (!restoring) priorOrientation_ = previous;
    restoreOrientation_ = DisplayOrientation::Auto;
    orientationFilter_.commit(now);
    invalidateGesture();
    benchmarkPosition_ = 0;
    wifiUi_.setScreen({int16_t(platform_.width()),int16_t(platform_.height())},false);
    renderResources_.invalidateClock();
    renderResources_.invalidateStatus();
    renderResources_.gradientKey = 0;
    renderResources_.mapValid = deviceStatusDrawn_ = spaceHomeCanPatch_ = false;
    dirty_ = true;
  }
  cellular::Runtime links_;
  bool showLocalFix_=false;
  uint32_t linkUiAt_=0;
  void configureLinks([[maybe_unused]] bool authChanged=false) {
#if PIXOVUE_CELLULAR
    links_.configure(settings_.cellular,config_.wifiCount!=0,config_.origin,ambientEndpoint_.origin,authChanged);
#endif
  }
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
  home::DetailState homeDetail_{};
  v2::Ui serviceUi_{};
  uint32_t drawnServiceRevision_=0;
  char selectedServiceId_[65]{};
  bool profileOpen_=false;
  uint8_t profileHours_=1;
  MotionEvidence profileMotion_{};
  std::atomic<bool> journeyExtras_{false}, elevationEnabled_{false}, elevationRequested_{false};
  std::atomic<uint32_t> serviceRevision_{0};
  std::shared_ptr<const home_services::JourneyV2> journeyPublished_;
  std::shared_ptr<const home_services::CostV2> costPublished_;
  std::shared_ptr<const home_services::ElevationProfile> elevationPublished_;
  std::shared_ptr<const home_services::MyInfraV2> myInfraPublished_;
  miruba::DeviceConfig config_{};
  SharedData shared_{};
  std::shared_ptr<const GalleryData> galleryPublished_;
  std::shared_ptr<const GalleryData> galleryExhibitionCatalog_;
  std::shared_ptr<const GalleryData> galleryPendingData_;
  size_t galleryPendingIndex_ = 0;
  bool galleryHasPendingSelection_ = false;
  GalleryTransientImageFailures galleryFailedImages_{};
  gallery::Image galleryImage_{}, galleryNextImage_{};
  gallery::Compressed galleryNextJpeg_{};
  GalleryLibraryStore galleryLibraryStore_;
  GalleryLibraryState galleryLibrary_{};
  uint32_t galleryLibraryRevision_=0,galleryLibraryRetryAt_=0;
  bool galleryLibraryDirty_=false;
  size_t galleryIndex_ = 0;
  gallery::ReadingPosition galleryReading_{};
  gallery::BrowseMode galleryBrowseMode_=gallery::BrowseMode::None;
  size_t galleryListIndex_=0;
  bool galleryReadingOpen_=false;
  size_t galleryDescriptionPage_=0,galleryDescriptionPages_=1; // UI task only
  bool galleryDetailOpen_=false,galleryDetailLoaded_=false,galleryBrowsingHistory_=false;
  bool galleryBrowseEmpty_=false;
  // Also preempts optional map, satellite and service-logo downloads.
  std::atomic<bool> galleryRequestCancel_{false};
  char galleryDetailRequestId_[97]{},galleryBrowseArtworkId_[97]{};
  std::shared_ptr<const GalleryData> galleryDetailData_;
  uint32_t galleryRevision_ = 0;
  std::atomic<uint32_t> gallerySettingsRevision_{0};
  std::atomic<uint32_t> galleryArtworkNextAt_{0};
  std::atomic<bool> galleryVisible_{false};
#if PIXOVUE_CELLULAR
  // The empty/loading view also needs permission to fetch its first image.
  std::atomic<bool> galleryForeground_{false};
  cellular::GalleryLteRetry galleryLteRetry_{}; // ambient task only
#endif
  char galleryDisplayedArtworkId_[97]{};
  home::ApiRoute galleryV2Route_{},galleryDetailV2Route_{};
  std::atomic<uint32_t> galleryFetches_{0}, galleryImageDecodes_{0}, galleryNextCacheHits_{0}, galleryFailures_{0};
  std::atomic<int> galleryCatalogHttp_{0},galleryImageHttp_{0};
  std::atomic<miruba::FetchError> galleryCatalogError_{miruba::FetchError::None},galleryImageError_{miruba::FetchError::None};
  std::atomic<bool> galleryCatalogDecoded_{false};
  ambient::DisasterState disaster_{};
  ambient::WeatherAlerts displayedAlerts_{};
  std::shared_ptr<const ambient::TyphoonSnapshot> typhoons_, displayedTyphoons_;
  std::shared_ptr<const ambient::SeismicSnapshot> seismic_, displayedSeismic_;
  disaster_render::BulletinCoverage tsunamiCoverage_ = disaster_render::BulletinCoverage::Unavailable;
  std::shared_ptr<const ambient::LiveSeismic> liveQuake_, liveTsunami_, displayedLiveQuake_, displayedLiveTsunami_;
  std::shared_ptr<const ambient::LiveSeismic> recentQuake_,shownRecentQuake_,localQuake_,shownLocalQuake_;
  bool seismicInterrupt_=false; int seismicTab_=0;
  std::atomic<bool> historyArrival_{false};
  std::atomic<uint32_t> localQuakeNoticeUntil_{0};
  DisasterConfig disasterAudio_{};
  bool tsunamiMuted_=false;

  std::atomic<uint32_t> seismicRequested_{1},seismicApplied_{0};
  std::atomic<uint32_t> seismicRequiredEpoch_{0};
  std::atomic<bool> seismicGap_{true},eewGap_{false};
  std::atomic<uint32_t> seismicInput_[8]{},seismicQueued_[8]{},seismicProcessed_[8]{},seismicDropped_[8]{};
  std::atomic<uint32_t> seismicAllocFailed_{0},seismicOldGeneration_{0},seismicRecoveryFailed_{0};
  std::atomic<uint32_t> seismicUnknownAreas_{0},seismicParserOverflow_{0},seismicParserConflict_{0},seismicParserDuplicate_{0};
  std::atomic<uint32_t> seismicAppliedAt_{0};
  std::atomic<size_t> seismicBytes_{0},criticalBytes_{0},seismicHighWater_{0},criticalHighWater_{0};
  static constexpr size_t seismicByteLimit=2*1024*1024,criticalByteLimit=4*1024*1024;
  static int seismicType(const char* type){
    const char* types[]={"VXSE51","VXSE52","VXSE53","VXSE61","VTSE41","VTSE51","VTSE52"};
    for(int i=0;i<7;++i)if(!strcmp(type,types[i]))return i;
    return 7;
  }
  void requestSeismicRecovery(){
    if(trusted_){
      const auto now=static_cast<uint32_t>(time(nullptr));
      auto prior=seismicRequiredEpoch_.load();
      while(now>prior&&!seismicRequiredEpoch_.compare_exchange_weak(prior,now)){}
    }
    ++seismicRequested_;
  }
  static bool reserveBytes(std::atomic<size_t>& bytes,std::atomic<size_t>& high,size_t count,size_t limit){
    size_t previous=bytes.load();
    do{if(count>limit-previous)return false;}while(!bytes.compare_exchange_weak(previous,previous+count));
    size_t watermark=high.load();while(watermark<previous+count&&!high.compare_exchange_weak(watermark,previous+count)){}
    return true;
  }
  struct SeismicMessage {char type[8]{};uint8_t* body=nullptr;size_t size=0;uint32_t generation=0,socketGeneration=0,receivedMs=0;};
  QueueHandle_t seismicQueue_=nullptr,criticalSeismicQueue_=nullptr;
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
  std::atomic<uint32_t> eewAccepted_{0},eewDuplicate_{0},eewStale_{0},eewInvalid_{0},eewCancel_{0},eewConflict_{0};
  std::atomic<uint32_t> socketGeneration_{0},socketAttempt_{0},socketRetryMs_{0},socketLastPong_{0},socketLastData_{0};
  std::atomic<bool> socketHeartbeatIndependent_{false};
  std::atomic<const char*> socketFirstFailure_{"none"},socketLatestFailure_{"none"};
  bool eewDetail_=false, displayedEewConnected_=false,displayedEewGap_=false,displayedSeismicGap_=true,manualEewSelection_=false;
  const char* renderedView_="boot";
  uint32_t shownEew_=0,eewUiSelectAt_=0;
  struct AudioCommand { uint8_t volume=0; d1001::D1001Chime::Tone tone=d1001::D1001Chime::Tone::Warning; uint32_t generation=0, deadline=0; bool preview=false; char event[41]{}; uint64_t notification=0, serial=0,logicalId=0; int64_t reportEpoch=0; eew::Target target=eew::Target::Unknown; int rank=0; uint32_t sequence=0; };
  QueueHandle_t alarmQueue_=nullptr,previewQueue_=nullptr;
  uint32_t audioSequence_=0;
  eew::NotificationState notificationState_{};
  eew::LedgerImage notificationLedger_{};
  std::atomic<uint32_t> ledgerVersion_{0},ledgerSaved_{0},ledgerWrites_{0},ledgerFailures_{0},ledgerUnknown_{0};
  std::atomic<bool> ledgerLoaded_{false},ledgerCorrupt_{false},ledgerFull_{false};
  uint32_t ledgerRetryAt_=0,ledgerRetryDelay_=1000;
  std::atomic<uint32_t> audioRequested_{0},audioQueued_{0},audioQueueFailed_{0},audioStarted_{0},audioCompleted_{0},audioInterrupted_{0},audioExpired_{0},audioFailed_{0},audioInitAttempts_{0},audioSuppressed_{0},audioLateStart_{0};
  std::atomic<uint32_t> audioLastId_{0};
  std::array<AudioCommand,16> retryAlarms_{};
  size_t retryAlarmCount_=0;
  struct SpaceCueJob {
    spaceaudio::Ticket ticket{};
    uint32_t generation = 0;
  };
  std::array<SpaceCueJob, 4> spaceCues_{};
  size_t spaceCueCount_ = 0;
  std::atomic<bool> spaceCueWaiting_{false};
  std::atomic<uint32_t> spaceCueGeneration_{0}, spaceCueRequested_{0}, spaceCueQueued_{0};
  std::atomic<uint32_t> spaceCueStarted_{0}, spaceCueCompleted_{0}, spaceCueInterrupted_{0};
  std::atomic<uint32_t> spaceCueFailed_{0}, spaceCueSuppressed_{0}, spaceCueExpired_{0};



  AmbientEndpoint ambientEndpoint_{};
  std::shared_ptr<const infra::Snapshot> infraPublished_{};
  std::shared_ptr<const infra::Detail> infraDetailPublished_{};
  std::shared_ptr<const internet_health::WorldSnapshot> internetHealthPublished_{};
  std::shared_ptr<const internet_health::WorldDetail> internetHealthDetail_{};
  std::shared_ptr<const scenedata::Earth> earthPublished_{};
  std::shared_ptr<const scenedata::AirQuality> airQualityPublished_{};
  std::shared_ptr<const scenedata::SpaceWeather> spaceWeatherPublished_{};
  std::shared_ptr<const spacealert::Snapshot> spaceAlertsPublished_{};
  std::atomic<uint32_t> spaceAlertsHttp_{0},spaceAlertsDecoded_{0},spaceAlertsLastFetchAt_{0},spaceAlertsFailures_{0};
  std::atomic<uint32_t> spaceAlertsActive_{0},spaceAlertsRevision_{0},spaceAlertConfigRevision_{0};
  spacealert::Event spaceAlertsVisualEvent_{};uint32_t spaceAlertsVisualExpiresAt_=0,spaceAlertsVisualShownAt_=0;bool spaceAlertsVisualPending_=false,spaceAlertsVisualShown_=false;
  std::atomic<bool> spaceAlertHigherPriority_{false};
  std::shared_ptr<const dailydata::Railway> railwayPublished_{};
  std::shared_ptr<const dailydata::FuelPrices> fuelPricesPublished_{};
  std::shared_ptr<const dailydata::CostOfLiving> costOfLivingPublished_{};
  std::shared_ptr<const dailydata::OutdoorConditions> outdoorPublished_{};
  daily_render::RailUi dailyRailUi_{};
  daily_render::FuelUi dailyFuelUi_{};
  daily_render::CostUi dailyCostUi_{};
  // The API returns one history per response. Browsing other series is transient.
  static constexpr const char* overallCpi = "estat:cpi:2025:overall";
  char costHistoryId_[97]="estat:cpi:2025:overall";
  void selectCostHistory(const dailydata::CostOfLiving* data){
    const char* id=overallCpi;
    if(data && dailyCostUi_.view!=0){
      const bool cpi=dailyCostUi_.view==2;
      const int index=dailyCostUi_.selected;
      if(index>=0 && index<(cpi?data->cpiSeriesCount:data->cardCount))
        id=(cpi?data->cpiSeries:data->cards)[index].seriesId;
    }
    takeMutex(lock_,portMAX_DELAY);
    if(strcmp(id,costHistoryId_)!=0){
      strlcpy(costHistoryId_,id,sizeof(costHistoryId_));
      ++dailyQueryRevision_;
    }
    giveMutex(lock_);
  }
  daily_render::OutdoorUi dailyOutdoorUi_{};
  // The displayed frame owns its tap destinations. A newer network snapshot
  // cannot turn a visible humidity column into a WBGT button mid-gesture.
  std::array<int,4> drawnHomeTargets_{{-1,-1,-1,-1}};
  SceneId drawnHomeScene_ = SceneId::Night;
  int64_t homeCheckedAt_ = 0;
  uint64_t homeTimeKey_ = 0;
  observatory::ClockKeys drawnClockKeys_{};
  std::array<int,4> targetsAtDown_{{-1,-1,-1,-1}};
  // Main task only. Copy under the publisher lock and format after release.
  miruba::WeatherData weatherFrame_{};
  ambient::Indoor indoorFrame_{};
  std::atomic<uint32_t> dailyQueryRevision_{1},dailyRailServerPage_{0};
  scenerender::EarthUi earthUi_{};
  bool fullSatellite_=false,satelliteFrameShown_=false;
  scenerender::AirUi airUi_{};
  scenerender::SpaceUi spaceUi_{};
  spacehome::Focus spaceHomeFocus_{};
  spacehome::Model spaceHomeModel_{};
  spacehome::Family spaceHomeDrawnFamily_=spacehome::Family::Geomagnetic;
  uint64_t spaceHomeDrawnKey_=0;
  int64_t spaceHomeReviewEpoch_=-1;
  uint32_t spaceHomeReviewedSceneRevision_=0,spaceHomeReviewedAlertsRevision_=0,spaceDetailDrawnAlertsRevision_=0;
  bool lastNightWake_=false;
  bool spaceHomeCanPatch_=false,spaceHomeDrawnPrimary_=false,spaceHomeDrawnProton_=false;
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
  size_t infraAwsOffset_=0,infraAutoPage_=0,infraWorldOffset_=0,infraDetailUpdateOffset_=0;
  uint32_t infraWorldPageAt_=0;
  char displayedIncidentService_[32]{},displayedIncidentEvent_[192]{};
  char infraSelectedId_[192]{},infraCountry_[4]{},infraDetailCursor_[128]{};
  bool infraDetailReady_=false,infraDetailFailed_=false,infraDetailRateLimited_=false;
  uint32_t infraDetailRequest_=0,infraDetailRetryAt_=0;
  uint32_t infraRevision_=0,infraDrawnRevision_=0,infraFreshnessAt_=0;
  std::atomic<int> infraHttp_{0};
  std::atomic<unsigned> infraNoResponse_{0};
  uint32_t infraLastGood_=0,infraNoticeUntil_=0;char infraNotice_[96]{};bool infraBaseline_=false;
  struct LogoCacheEntry {char hash[65]{};std::shared_ptr<const uint8_t> bytes;size_t size=0;uint32_t retryAt=0;};
  static constexpr size_t kInfraLogoCache=infra::kServices;
  LogoCacheEntry infraLogos_[kInfraLogoCache]{};
  unsigned infraLogoDownloads_=0;
  std::atomic<uint32_t> ambientGeneration_{1}, ambientEnabledMask_{0};
  std::atomic<uint32_t> homePermissionGeneration_{1};
  bool saveSiteBinding_=false;
  std::string legacySiteLocality_{};
  std::atomic<bool> ambientAuthBlocked_{false}, chimeFailed_{false};
  std::atomic<bool> chimeEnabled_{false};
  std::atomic<uint32_t> customWarningSamples_{0}, customWarningPlays_{0};
  QueueHandle_t chimeQueue_ = nullptr;
  news_reader::Reader newsReader_{};
  uint32_t newsWaitAt_=0;
  size_t newsOffset_=0;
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
  BatteryIndicator batteryIndicator_;
  bool deviceStatusDrawn_ = false;
  uint32_t deviceWifiAt_ = 0, deviceBatteryAt_ = 0;
  int64_t deviceClockMinute_ = -1;
  bool ready_ = false, settingsOpen_ = false, touchDown_ = false, dirty_ = true;
  bool discardSettingsOpen_ = false;
  bool touchCancelled_ = false;
  SceneId touchSceneAtDown_ = SceneId::Clock;
  uint32_t touchDisasterRevisionAtDown_ = 0, touchEewGenerationAtDown_ = 0;
  bool touchBannerAtDown_ = false, touchEewDetailAtDown_ = false, touchDisasterDetailAtDown_ = false;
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

  static BaseType_t takeMutex(SemaphoreHandle_t sem, TickType_t ticks) {
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    if (active_) return wdt::take(sem,ticks,sem==active_->lock_?0:sem==active_->apiMutex_?1:2);
#endif
    return xSemaphoreTake(sem,ticks);
  }
  static BaseType_t giveMutex(SemaphoreHandle_t sem) {
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    if (active_) return wdt::give(sem,sem==active_->lock_?0:sem==active_->apiMutex_?1:2);
#endif
    return xSemaphoreGive(sem);
  }
  struct ApiLease {
    App& app;
    explicit ApiLease(App& a):app(a){ ++app.apiRequestsInFlight_; }
    ~ApiLease(){ --app.apiRequestsInFlight_; giveMutex(app.apiMutex_); }
    ApiLease(const ApiLease&)=delete;
    ApiLease& operator=(const ApiLease&)=delete;
  };

  bool galleryNetworkAllowed(bool prefetch=false) const {
#if PIXOVUE_CELLULAR
    const auto route=cellular::binding();
    return cellular::valid(route.epoch) &&
           cellular::galleryRequestAllowed(route.link,galleryForeground_.load(),prefetch) &&
           (route.link.route!=cellular::Route::Lte || galleryLteRetry_.ready(millis()));
#else
    (void)prefetch;
    return cellular::wifiOnly();
#endif
  }

#if PIXOVUE_CELLULAR
  // Bounded, interface-specific DNS outside apiMutex_: a stalled LTE resolver
  // must not prevent EEW from obtaining a new socket ticket.
  miruba::FetchError resolveGallery(const char* origin,uint32_t epoch,bool prefetch,uint32_t& address) const {
    const auto route=cellular::binding();
    const auto allowed=[&]{
      return route.epoch==epoch && cellular::valid(epoch) && galleryNetworkAllowed(prefetch) &&
             !galleryRequestCancel_.load() && !night_ && !ambientAuthBlocked_;
    };
    if(!allowed())return miruba::FetchError::Deferred;
    if(route.link.route!=cellular::Route::Lte)return miruba::FetchError::None;
    cellular::ProbeJob job{};
    if(!cellular::makeProbeTarget(origin,job.targets[0]))return miruba::FetchError::Protocol;
    job.iface=route.iface;
    bool bound=false;
    if(!route.dns)return miruba::FetchError::Network;
    auto result=cellular::probe::resolveOn(job,job.targets[0],bound,route.dns);
    if(!allowed())return miruba::FetchError::Deferred;
    if(bound && result.status==cellular::dns::Status::Invalid && route.backupDns && route.backupDns!=route.dns) {
      result=cellular::probe::resolveOn(job,job.targets[0],bound,route.backupDns);
      if(!allowed())return miruba::FetchError::Deferred;
    }
    if(!bound || result.status!=cellular::dns::Status::Address)return miruba::FetchError::Network;
    address=result.address;
    return miruba::FetchError::None;
  }
#endif

  miruba::FetchResult fetchApiGated(const miruba::DeviceConfig& config, const char* path,
                                    esp_http_client_method_t method, uint8_t* buffer, size_t capacity,
                                    int timeoutMs = 5000,
                                    miruba::transport::ContentMode contentMode = miruba::transport::ContentMode::Json,
                                    char* observedAt = nullptr, bool eewPriority = false,
                                    const std::atomic<bool>* cancelled = nullptr,
                                    miruba::ConditionalFetch conditional = {},
                                    uint32_t homeGeneration = 0, uint32_t requiredMask = 0,
                                    uint32_t permissionGeneration = 0, bool galleryPrefetch = false) {
    const auto request=cellular::classifyRequest(path?path:"");
    const auto epoch=cellular::generation();
    if (!cellular::can(request) || (cancelled && cancelled->load())) return {miruba::FetchError::Deferred};
    uint32_t galleryAddress=0;
#if PIXOVUE_CELLULAR
    if (request==cellular::RequestClass::Gallery) {
      const auto resolved=resolveGallery(config.origin,epoch,galleryPrefetch,galleryAddress);
      if (resolved!=miruba::FetchError::None)return {resolved};
    }
#endif
    if (!apiMutex_ || (!eewPriority && eewApiPriority_.load())) return {};
    if (otaBusy_.load()) return {};
    if (takeMutex(apiMutex_, pdMS_TO_TICKS(15000)) != pdTRUE) return {};
    ApiLease lease(*this);
    if (!cellular::valid(epoch) || !cellular::can(request)) return {miruba::FetchError::Deferred};
    // The display or route can change while waiting for the shared HTTP lease.
    if (request==cellular::RequestClass::Gallery && (!galleryNetworkAllowed(galleryPrefetch) ||
        night_ || ambientAuthBlocked_ || galleryRequestCancel_.load())) return {miruba::FetchError::Deferred};
    if ((!eewPriority && eewApiPriority_.load()) || otaBusy_.load()) return {};
    if (requiredMask && (homeGeneration!=ambientGeneration_.load() || ambientAuthBlocked_.load() ||
        permissionGeneration!=homePermissionGeneration_.load() || !(requiredMask & ambientEnabledMask_.load()))) {
      return {};
    }
    PX_TIME(Http);
    PX_DIAG(wdt::httpClass=eewPriority?100:unsigned(contentMode);
            wdt::httpPhase=1; wdt::stage(wdt::caller(),40,wdt::httpClass.load()));
    const auto result = miruba::fetchApi(config,path,method,buffer,capacity,timeoutMs,contentMode,observedAt,cancelled,conditional,galleryAddress);
    PX_DIAG(wdt::httpStatus=result.status; wdt::httpPhase=0; wdt::stage(wdt::caller(),41));
    if(!result.status&&cancelled&&cancelled->load())return {miruba::FetchError::Deferred};
#if PIXOVUE_CELLULAR
    if (!cellular::valid(epoch) || !cellular::can(request)) return {miruba::FetchError::Deferred};
#if PIXOVUE_EC21J_TEST_ONLY
    if (result.status>=200 && result.status<300 && result.error==miruba::FetchError::None && config.token[0])
      links_.noteApi();
#endif
    if (result.status>0 && result.error==miruba::FetchError::None) cellular::successEpoch=epoch;
    else if (cellular::reportsLinkFailure(request) && !result.status &&
             (result.error==miruba::FetchError::Network || result.error==miruba::FetchError::Timeout)
             && !(cancelled && cancelled->load())) cellular::failureEpoch=epoch;
#endif
    return result;
  }

  static void otaProgressCallback(const ota::Progress& progress, void* context) {
    auto& app = *static_cast<App*>(context);
    if (!app.lock_) return;
    takeMutex(app.lock_, portMAX_DELAY);
    const auto percent = [](const ota::Progress& value) {
      return value.total ? static_cast<uint32_t>(static_cast<uint64_t>(value.received) * 100 / value.total) : 0u;
    };
    const bool changed = progress.stage != app.otaProgress_.stage ||
                         progress.status != app.otaProgress_.status ||
                         percent(progress) != percent(app.otaProgress_);
    app.otaProgress_ = progress;
    if (changed && !app.otaInstallScreen_.load()) ++app.shared_.revision;
    giveMutex(app.lock_);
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
    if ((action == OtaAction::Check || action == OtaAction::Install) && (!ota::updateReady() || !cellular::wifiOnly())) return false;
    otaAction_ = action;
    refreshGalleryRequestCancel();
    if (lock_) {
      takeMutex(lock_, portMAX_DELAY);
      ++shared_.revision;
      giveMutex(lock_);
    }
    return true;
  }

  void refreshGalleryRequestCancel() {
    galleryRequestCancel_.store(eewApiPriority_.load()||otaBusy_.load()||otaAction_.load()!=OtaAction::None);
  }

  void otaSetResult(ota::Status status, bool clearOffer = false) {
    takeMutex(lock_, portMAX_DELAY);
    otaStatus_ = status;
    if (clearOffer) {
      otaOffer_ = ota::Offer{};
      otaOfferValid_ = false;
    }
    ++shared_.revision;
    giveMutex(lock_);
  }

  void processOtaRequest() {
    const OtaAction action = otaAction_.exchange(OtaAction::None);
    if (action == OtaAction::None) return;
    PX_TIME(Ota);
    PX_DIAG(wdt::stage(resetdiag::TaskId::ota,50,unsigned(action)));
    if ((action == OtaAction::Check || action == OtaAction::Install) && (!ota::updateReady() || !cellular::wifiOnly())) {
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
      refreshGalleryRequestCancel();
      otaSetResult(ota::Status::UpdateError);
      return;
    }
    ota::Status result = ota::Status::UpdateError;
    if (action == OtaAction::Check) {
      ota::Offer offered{};
      result = ota::checkRelease(platform_.colorBits() == 24, offered, otaProgressCallback, this);
      takeMutex(lock_, portMAX_DELAY);
      otaStatus_ = result;
      otaOfferValid_ = result == ota::Status::Available;
      otaOffer_ = (otaOfferValid_ || result == ota::Status::NoUpdate) ? offered : ota::Offer{};
      otaConfirmOpen_ = false;
      ++shared_.revision;
      giveMutex(lock_);
    } else if (action == OtaAction::Install) {
      ota::Offer offer{};
      bool available = false;
      takeMutex(lock_, portMAX_DELAY);
      available = otaOfferValid_;
      if (available) offer = otaOffer_;
      giveMutex(lock_);
      if (available) {
        otaCancelRequested_ = false;
        takeMutex(lock_, portMAX_DELAY);
        otaProgress_ = {ota::Stage::Checking, 0, offer.size, ota::Status::Available};
        giveMutex(lock_);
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
    else { otaInstallScreen_ = false; otaBusy_ = false; refreshGalleryRequestCancel(); }
  }

  static void onTime(struct timeval*) {
    if (active_) active_->trusted_ = true;
#if PIXOVUE_EC21J_TEST_ONLY
    if (active_) active_->links_.noteNtp();
#endif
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
    vTaskDeleteWithCaps(nullptr);
  }
  static uint8_t ledgerKind(d1001::D1001Chime::Tone tone){
    using Tone=d1001::D1001Chime::Tone;
    return tone==Tone::Warning?0:tone==Tone::Forecast?1:tone==Tone::TsunamiWarning?2:3;
  }
  static uint64_t audioKey(const char* event,uint8_t kind,uint64_t serial){
    uint64_t h=1469598103934665603ULL;
    for(const char* p=event;*p;++p){h^=static_cast<unsigned char>(*p);h*=1099511628211ULL;}
    h^=kind;h*=1099511628211ULL;h^=serial;return h?h:1;
  }
  void loadNotificationLedger(){
    nvs_handle_t handle{};
    const esp_err_t open=nvs_open("pxseismic",NVS_READWRITE,&handle);
    if(open!=ESP_OK){++ledgerFailures_;eew::sealLedger(notificationLedger_);return;}
    size_t length=sizeof(notificationLedger_);
    const esp_err_t result=nvs_get_blob(handle,"notices",&notificationLedger_,&length);
    if(result==ESP_ERR_NVS_NOT_FOUND){eew::sealLedger(notificationLedger_);ledgerLoaded_=true;}
    else if(result==ESP_OK&&length==sizeof(notificationLedger_)&&eew::validLedger(notificationLedger_)){
      ledgerLoaded_=true;
      for(size_t i=0;i<notificationLedger_.count;++i){
        const auto delivery=static_cast<eew::Delivery>(notificationLedger_.records[i].delivery);
        if(delivery==eew::Delivery::Requested||delivery==eew::Delivery::Queued||delivery==eew::Delivery::Starting||delivery==eew::Delivery::Started)++ledgerUnknown_;
      }
    }else{ledgerCorrupt_=true;notificationLedger_={};eew::sealLedger(notificationLedger_);}
    nvs_close(handle);
  }
  // Callers hold lock_. NVS I/O is exclusively performed by the audio task.
  void recordNoticeLocked(const AudioCommand& cmd,eew::Delivery delivery,bool canceled=false){
    if(cmd.preview||!cmd.event[0]||!trusted_)return;
    eew::LedgerRecord record{};
    strlcpy(record.eventId,cmd.event,sizeof(record.eventId));record.kind=ledgerKind(cmd.tone);
    record.serial=cmd.serial;record.reportEpoch=cmd.reportEpoch;
    record.expiresEpoch=cmd.reportEpoch+(record.kind>=2?7*86400:1800);
    record.delivery=static_cast<uint8_t>(delivery);record.canceled=canceled;record.target=static_cast<uint8_t>(cmd.target);record.intensityRank=std::max(0,cmd.rank);
    const auto now=time(nullptr);
    bool existing=false;for(size_t i=0;i<notificationLedger_.count;++i){const auto& old=notificationLedger_.records[i];if(old.kind==record.kind&&!strcmp(old.eventId,record.eventId)&&old.expiresEpoch>=now){existing=true;break;}}
    if(eew::upsertLedger(notificationLedger_,record,now))++ledgerVersion_;
    else if(!existing&&notificationLedger_.count>=eew::LedgerCapacity){ledgerFull_=true;++ledgerFailures_;}
  }
  bool suppressNoticeLocked(const AudioCommand& cmd)const{
    if(cmd.preview||!trusted_)return false;
    return eew::suppressesReplay(notificationLedger_,cmd.event,static_cast<eew::Kind>(ledgerKind(cmd.tone)),cmd.serial,time(nullptr),cmd.target,cmd.rank,cmd.reportEpoch);
  }
  bool durableCanceledLocked(const char* event,uint8_t kind,int64_t reported)const{
    if(!trusted_||!eew::validLedger(notificationLedger_))return false;
    for(size_t i=0;i<notificationLedger_.count;++i){
      const auto& record=notificationLedger_.records[i];
      if(record.canceled&&record.kind==kind&&!strcmp(record.eventId,event)&&record.reportEpoch>=reported&&record.expiresEpoch>=time(nullptr))return true;
    }
    return false;
  }
  void cancelNoticeLocked(const char* event,uint8_t kind,uint64_t serial,int64_t reported){
    AudioCommand command{};
    command.tone=kind==0?d1001::D1001Chime::Tone::Warning:kind==1?d1001::D1001Chime::Tone::Forecast:kind==2?d1001::D1001Chime::Tone::TsunamiWarning:d1001::D1001Chime::Tone::TsunamiAdvisory;
    strlcpy(command.event,event,sizeof(command.event));command.serial=serial;command.reportEpoch=reported;
    recordNoticeLocked(command,eew::Delivery::Canceled,true);
  }
  void flushNotificationLedger(){
    if(!trusted_||ledgerVersion_==ledgerSaved_)return;
    if(ledgerRetryAt_&&static_cast<int32_t>(millis()-ledgerRetryAt_)<0)return;
    eew::LedgerImage copy;uint32_t revision;
    takeMutex(lock_,portMAX_DELAY);copy=notificationLedger_;revision=ledgerVersion_;giveMutex(lock_);
    nvs_handle_t handle{};
    PX_TIME(Nvs);
    PX_DIAG(wdt::stage(resetdiag::TaskId::nvs,51));
    esp_err_t result=nvs_open("pxseismic",NVS_READWRITE,&handle);
    if(result==ESP_OK){
      result=nvs_set_blob(handle,"notices",&copy,sizeof(copy));
      if(result==ESP_OK)result=nvs_commit(handle);
      nvs_close(handle);
    }
    if(result==ESP_OK){ledgerSaved_=revision;++ledgerWrites_;ledgerLoaded_=true;ledgerRetryAt_=0;ledgerRetryDelay_=1000;}
    else{++ledgerFailures_;if(result==ESP_ERR_NVS_NOT_ENOUGH_SPACE)ledgerFull_=true;ledgerRetryAt_=millis()+ledgerRetryDelay_;ledgerRetryDelay_=std::min<uint32_t>(60000,ledgerRetryDelay_*2);}
  }
  bool enqueueAlarmLocked(AudioCommand command){
    ++audioRequested_;
    const auto queue=command.preview?previewQueue_:alarmQueue_;
    if(!command.volume||!queue){++audioQueueFailed_;return false;}
    command.sequence=++audioSequence_;
    if(static_cast<int32_t>(millis()-command.deadline)>=0){++audioExpired_;return false;}
    if(!command.preview){
      if(suppressNoticeLocked(command)){++audioSuppressed_;return false;}
      if(!command.notification)command.notification=audioKey(command.event,ledgerKind(command.tone),command.serial);
      command.logicalId=command.notification;
      command.notification^=uint64_t(command.generation)*0x9e3779b97f4a7c15ULL;
      if(!command.notification)command.notification=1;
      if(!notificationState_.request(command.notification,command.serial,command.deadline-1000,d1001::D1001Chime::priority(command.tone))){++audioQueueFailed_;return false;}
      if(!d1001::D1001Chime::tsunami(command.tone))eewState_.markRequested(command.event,static_cast<eew::Kind>(ledgerKind(command.tone)),command.serial,command.logicalId);
    }
    if(xQueueSend(queue,&command,0)!=pdTRUE){
      ++audioQueueFailed_;if(command.notification)notificationState_.failed(command.notification);
      if(command.notification&&retryAlarmCount_<retryAlarms_.size())retryAlarms_[retryAlarmCount_++]=command;
      else clearAudioPendingLocked(command);
      return false;
    }
    ++audioQueued_;if(command.notification)notificationState_.queued(command.notification,millis());
    return true;
  }
  bool enqueuePreview(AudioCommand command){
    takeMutex(lock_,portMAX_DELAY);const bool ok=enqueueAlarmLocked(command);giveMutex(lock_);return ok;
  }
  void clearAudioPendingLocked(const AudioCommand& cmd){
    if(cmd.notification&&cmd.generation==audioGeneration_&&!d1001::D1001Chime::tsunami(cmd.tone))eewState_.clearPending(cmd.event,static_cast<eew::Kind>(ledgerKind(cmd.tone)),cmd.serial,cmd.logicalId);
  }
  bool audioAllowed(const AudioCommand& cmd) {
    if(!trusted_||cmd.generation!=audioGeneration_)return false;
    if(cmd.preview)return true;
    if(!eewEnabled_||!cmd.event[0])return false;
    bool active=false;
    takeMutex(lock_,portMAX_DELAY);
    if(d1001::D1001Chime::tsunami(cmd.tone)){
      const int minimum=cmd.tone==d1001::D1001Chime::Tone::TsunamiWarning?2:1;
      const bool enabled=minimum==2?disasterAudio_.tsunamiWarningSound:disasterAudio_.tsunamiAdvisorySound;
      if(enabled&&!tsunamiMuted_&&liveTsunami_)for(size_t i=0;i<liveTsunami_->areaCount;++i){
        const auto& area=liveTsunami_->areas[i];
        if(!strcmp(area.id,cmd.event)&&ambient::tsunamiSeverity(area)>=minimum&&(minimum==2||area.local)){active=true;break;}
      }
      giveMutex(lock_);return active;
    }
    for(const auto& event:eewState_.events)if(event.used&&event.id==cmd.event){
      const bool warning=cmd.tone==d1001::D1001Chime::Tone::Warning;
      const auto& version=warning?event.warning:event.forecast;
      const bool permitted=warning?(eewPrefs_.warning&&(!nightSchedule_||eewPrefs_.nightWarning)&&
          (version.target==eew::Target::In||(version.target==eew::Target::Unknown&&eewPrefs_.unknownWarning)||(version.target==eew::Target::Out&&eewPrefs_.nationwideWarning))):
          (eewPrefs_.forecast&&(!nightSchedule_||eewPrefs_.nightForecast)&&version.target==eew::Target::In&&version.reliable&&eew::intensityRank(version.forecastIntensity)>=eewPrefs_.forecastThreshold);
      active=permitted&&version.active&&!version.muted&&(warning||!event.warning.active)&&
          ((version.pending&&version.pendingSerial==cmd.serial&&version.pendingNotificationId==cmd.logicalId)||(version.notified&&version.notifiedSerial==cmd.serial&&version.notifiedNotificationId==cmd.logicalId));break;
    }
    giveMutex(lock_);
    return active;
  }
  void queueSpaceAlertCue(std::string_view family, std::string_view episode,
                          uint8_t level, uint32_t expiresAt, uint8_t volume) {
    const auto now = static_cast<uint32_t>(time(nullptr));
    const spaceaudio::Ticket ticket{spaceaudio::key(family, episode, level), expiresAt, volume};
    ++spaceCueRequested_;
    if (!trusted_ || otaBusy_ || eewApiPriority_ || spaceAlertHigherPriority_ || level < 3 || !spaceaudio::eligible(ticket, now)) {
      ++spaceCueSuppressed_;
      return;
    }
    takeMutex(lock_, portMAX_DELAY);
    const auto end = spaceCues_.begin() + spaceCueCount_;
    const bool queued = end != spaceCues_.end() && std::none_of(spaceCues_.begin(), end,
        [&](const SpaceCueJob& job) { return job.ticket.key == ticket.key; });
    if (queued) {
      spaceCues_[spaceCueCount_++] = {ticket, spaceCueGeneration_.load()};
      spaceCueWaiting_ = true;
      ++spaceCueQueued_;
    } else {
      ++spaceCueSuppressed_;
    }
    giveMutex(lock_);
  }

  void cancelSpaceAlertCues() {
    ++spaceCueGeneration_;
    if (!spaceCueWaiting_) return;
    takeMutex(lock_, portMAX_DELAY);
    spaceCueInterrupted_ += spaceCueCount_;
    spaceCueCount_ = 0;
    spaceCueWaiting_ = false;
    giveMutex(lock_);
  }

  void printSpaceAlertAudioStatus() {
    platform_.serial().printf("PIXOVUE SPACEWEATHER_AUDIO requested=%u queued=%u started=%u completed=%u interrupted=%u failed=%u suppressed=%u expired=%u\n",
        spaceCueRequested_.load(), spaceCueQueued_.load(), spaceCueStarted_.load(),
        spaceCueCompleted_.load(), spaceCueInterrupted_.load(), spaceCueFailed_.load(),
        spaceCueSuppressed_.load(), spaceCueExpired_.load());
  }

  SpaceCueJob takeSpaceCue() {
    SpaceCueJob next{};
    takeMutex(lock_, portMAX_DELAY);
    if (spaceCueCount_) {
      next = spaceCues_.front();
      std::move(spaceCues_.begin() + 1, spaceCues_.begin() + spaceCueCount_, spaceCues_.begin());
      --spaceCueCount_;
    }
    spaceCueWaiting_ = spaceCueCount_ != 0;
    giveMutex(lock_);
    return next;
  }

  static bool loadSpaceCueLedger(spaceaudio::Ledger& ledger) {
    Preferences prefs;
    if (!prefs.begin("px-space-audio", false)) return false;
    const auto length = prefs.getBytesLength("delivery");
    const bool ok = !length || (length == sizeof(ledger) &&
        prefs.getBytes("delivery", &ledger, sizeof(ledger)) == sizeof(ledger) && spaceaudio::valid(ledger));
    prefs.end();
    return ok;
  }

  static bool saveSpaceCueLedger(const spaceaudio::Ledger& ledger) {
    Preferences prefs;
    if (!prefs.begin("px-space-audio", false)) return false;
    const bool saved = prefs.putBytes("delivery", &ledger, sizeof(ledger)) == sizeof(ledger);
    prefs.end();
    return saved;
  }

  static void chimeTask(void* context) {
    PX_DIAG(wdt::attach(resetdiag::TaskId::chime));
    auto& app = *static_cast<App*>(context);
    using Player=d1001::D1001Chime;
    Player player;
    if (player.customWarningAvailable()) app.customWarningSamples_ = player.customWarningSamples();
    std::array<AudioCommand,65> pending{};
    size_t pendingCount=0;
    auto priority=[](const AudioCommand& c){return Player::priority(c.tone,c.preview);};
    auto collect=[&](){
      AudioCommand next{};
      while(pendingCount<pending.size()&&app.alarmQueue_&&xQueueReceive(app.alarmQueue_,&next,0)==pdTRUE)pending[pendingCount++]=next;
      takeMutex(app.lock_,portMAX_DELAY);
      for(size_t i=0;i<app.retryAlarmCount_;){
        const auto command=app.retryAlarms_[i];
        if(static_cast<int32_t>(millis()-command.deadline)>=0){
          ++app.audioExpired_;app.notificationState_.expire(command.notification,millis());app.clearAudioPendingLocked(command);
        }else if(pendingCount<pending.size()&&app.notificationState_.retry(command.notification,millis())){
          app.notificationState_.queued(command.notification,millis());++app.audioQueued_;pending[pendingCount++]=command;
        }else{++i;continue;}
        app.retryAlarms_[i]=app.retryAlarms_[--app.retryAlarmCount_];
      }
      giveMutex(app.lock_);
      if(!pendingCount&&app.previewQueue_&&xQueueReceive(app.previewQueue_,&next,0)==pdTRUE)pending[pendingCount++]=next;
      const auto end=std::remove_if(pending.begin(),pending.begin()+pendingCount,[&](const AudioCommand& c){
        const bool expired=static_cast<int32_t>(millis()-c.deadline)>=0;
        const bool invalid=!c.volume||!app.audioAllowed(c);
        if(!expired&&!invalid)return false;
        takeMutex(app.lock_,portMAX_DELAY);
        if(expired){++app.audioExpired_;if(c.notification)app.notificationState_.expire(c.notification,millis());}
        else {++app.audioInterrupted_;if(c.notification)app.notificationState_.canceled(c.notification);}
        app.clearAudioPendingLocked(c);giveMutex(app.lock_);return true;
      });
      pendingCount=end-pending.begin();
      std::sort(pending.begin(),pending.begin()+pendingCount,[&](const AudioCommand& a,const AudioCommand& b){
        return priority(a)!=priority(b)?priority(a)>priority(b):static_cast<int32_t>(a.sequence-b.sequence)<0;
      });
    };
    spaceaudio::Ledger spaceLedger{};
    bool spaceLedgerLoaded = false, spaceLedgerUsable = false, spaceLedgerDirty = false;
    uint32_t flushAt=0;
    for (;;) {
      PX_DIAG(wdt::stage(resetdiag::TaskId::chime,20));
      collect();
      if(pendingCount){
        AudioCommand alarm=pending.front();
        std::move(pending.begin()+1,pending.begin()+pendingCount,pending.begin());--pendingCount;
        if(alarm.notification){
          takeMutex(app.lock_,portMAX_DELAY);const bool canStart=app.notificationState_.starting(alarm.notification,millis());
          if(!canStart){++app.audioExpired_;app.clearAudioPendingLocked(alarm);}
          giveMutex(app.lock_);if(!canStart)continue;
        }
        bool started=false;
        ++app.audioInitAttempts_;
        const bool initialized=player.begin();
        if(initialized&&alarm.notification){
          takeMutex(app.lock_,portMAX_DELAY);app.recordNoticeLocked(alarm,eew::Delivery::Starting);giveMutex(app.lock_);
          app.flushNotificationLedger();
        }
        auto result=initialized?player.playTracked(alarm.volume,alarm.tone,[&](){
          if(!started&&static_cast<int32_t>(millis()-alarm.deadline)>=0)return false;
          if(!app.audioAllowed(alarm))return false;
          collect();
          return !pendingCount||priority(pending.front())<=priority(alarm);
        },[&](){
          started=true;++app.audioStarted_;app.audioLastId_=static_cast<uint32_t>(alarm.notification);
          if(static_cast<int32_t>(millis()-alarm.deadline)>=0)++app.audioLateStart_;
          if(alarm.notification){
            takeMutex(app.lock_,portMAX_DELAY);
            app.notificationState_.started(alarm.notification,millis());
            if(alarm.generation==app.audioGeneration_&&!Player::tsunami(alarm.tone))app.eewState_.markStarted(alarm.event,alarm.tone==Player::Tone::Warning?eew::Kind::Warning:eew::Kind::Forecast,alarm.serial,alarm.logicalId);
            app.recordNoticeLocked(alarm,eew::Delivery::Started);
            giveMutex(app.lock_);
          }
        }):Player::Result::Failed;
        const bool canRetryBeforeStart=!started&&result==Player::Result::Interrupted&&
          static_cast<int32_t>(millis()-alarm.deadline)<0&&app.audioAllowed(alarm)&&pendingCount&&priority(pending.front())>priority(alarm);
        takeMutex(app.lock_,portMAX_DELAY);
        if(result==Player::Result::Completed){++app.audioCompleted_;if(alarm.notification){app.notificationState_.completed(alarm.notification);app.recordNoticeLocked(alarm,eew::Delivery::Completed);}}
        else if(result==Player::Result::Failed){
          ++app.audioFailed_;app.chimeFailed_=true;
          if(alarm.notification){app.notificationState_.failed(alarm.notification);
            if(!started&&static_cast<int32_t>(millis()-alarm.deadline)<0&&app.retryAlarmCount_<app.retryAlarms_.size())app.retryAlarms_[app.retryAlarmCount_++]=alarm;
            else {app.recordNoticeLocked(alarm,started?eew::Delivery::Unknown:eew::Delivery::Failed);app.clearAudioPendingLocked(alarm);}}
        }else if(!started&&static_cast<int32_t>(millis()-alarm.deadline)>=0){
          ++app.audioExpired_;if(alarm.notification){app.notificationState_.expire(alarm.notification,millis());app.clearAudioPendingLocked(alarm);}
        }else if(canRetryBeforeStart&&alarm.notification&&app.retryAlarmCount_<app.retryAlarms_.size()){
          ++app.audioInterrupted_;app.notificationState_.failed(alarm.notification);app.retryAlarms_[app.retryAlarmCount_++]=alarm;
        }else{
          ++app.audioInterrupted_;if(alarm.notification){app.notificationState_.interrupted(alarm.notification);if(started)app.recordNoticeLocked(alarm,eew::Delivery::Interrupted);app.clearAudioPendingLocked(alarm);}
        }
        giveMutex(app.lock_);
        if(started&&result!=Player::Result::Failed)app.chimeFailed_=false;
        if (alarm.tone == Player::Tone::Warning) {
          app.customWarningSamples_ = player.customWarningAvailable() ? player.customWarningSamples() : 0;
          if (result==Player::Result::Completed && player.lastWarningWasCustom()) ++app.customWarningPlays_;
        }
        if(result==Player::Result::Failed){player.recover();vTaskDelay(pdMS_TO_TICKS(20));}
        continue;
      }
      if (app.spaceCueWaiting_) {
        const SpaceCueJob job = app.takeSpaceCue();
        const auto canPlay = [&] {
          return app.trusted_ && !app.otaBusy_ && !app.eewApiPriority_ && !app.spaceAlertHigherPriority_ &&
              job.generation == app.spaceCueGeneration_ &&
              spaceaudio::eligible(job.ticket, static_cast<uint32_t>(time(nullptr)));
        };
        if (!canPlay()) {
          if (job.ticket.expiresAt <= static_cast<uint32_t>(time(nullptr))) ++app.spaceCueExpired_;
          else ++app.spaceCueInterrupted_;
          continue;
        }
        if (!spaceLedgerLoaded) {
          spaceLedgerUsable = loadSpaceCueLedger(spaceLedger);
          spaceLedgerLoaded = true;
        }
        collect();
        if (pendingCount || !canPlay()) {
          ++app.spaceCueInterrupted_;
          continue;
        }
        if (!spaceLedgerUsable) {
          ++app.spaceCueFailed_;
          continue;
        }
        if (!spaceaudio::reserve(spaceLedger, job.ticket.key, static_cast<uint32_t>(time(nullptr)))) {
          ++app.spaceCueSuppressed_;
          continue;
        }
        if (!saveSpaceCueLedger(spaceLedger)) {
          ++app.spaceCueFailed_;
          spaceLedgerUsable = false;
          continue;
        }
        const auto keepPlaying = [&] {
          collect();
          return !pendingCount && canPlay();
        };
        Player::Result outcome = Player::Result::Interrupted;
        if (keepPlaying()) {
          outcome = player.begin() ? player.playTracked(job.ticket.volume, Player::Tone::SpaceWeather,
              keepPlaying, [&] {
                ++app.spaceCueStarted_;
                spaceaudio::update(spaceLedger, job.ticket.key, spaceaudio::Delivery::Started);
              }) : Player::Result::Failed;
        }
        if (outcome == Player::Result::Completed) {
          ++app.spaceCueCompleted_;
          spaceaudio::update(spaceLedger, job.ticket.key, spaceaudio::Delivery::Completed);
        } else if (outcome == Player::Result::Interrupted) {
          ++app.spaceCueInterrupted_;
          spaceaudio::update(spaceLedger, job.ticket.key, spaceaudio::Delivery::Interrupted);
        } else {
          ++app.spaceCueFailed_;
          spaceaudio::update(spaceLedger, job.ticket.key, spaceaudio::Delivery::Failed);
          player.recover();
        }
        spaceLedgerDirty = true;
        continue;
      }
      if (spaceLedgerDirty && !app.otaBusy_ && !app.eewApiPriority_) {
        if (!saveSpaceCueLedger(spaceLedger)) {
          ++app.spaceCueFailed_;
          spaceLedgerUsable = false;
        }
        spaceLedgerDirty = false;
      }
      if(static_cast<int32_t>(millis()-flushAt)>=0){app.flushNotificationLedger();flushAt=millis()+1000;}
      uint8_t volume=0;
      if(xQueueReceive(app.chimeQueue_,&volume,pdMS_TO_TICKS(20))!=pdTRUE)continue;
      if(!app.chimeEnabled_||!app.trusted_||app.nightSchedule_||!volume)continue;
      if(!player.begin()||!player.play(volume,Player::Tone::Chime,[&](){collect();return !pendingCount&&!app.spaceCueWaiting_;})){app.chimeFailed_=true;player.recover();}
    }
  }
  void refreshSceneSettings() {
    cancelSpaceAlertCues();
    ++spaceAlertConfigRevision_;
    uint32_t mask = 0;
    for (const auto& e : settings_.rotation)
      if (e.enabled && static_cast<unsigned>(e.id)<kSceneCount && (e.id!=SceneId::Gallery||settings_.gallery.enabled)) mask |= 1u << static_cast<unsigned>(e.id);
    if (!settings_.daily.indoorWeatherSameSite) legacySiteLocality_.clear();
    const uint32_t priorMask = ambientEnabledMask_.exchange(mask);
    constexpr uint32_t locationMask = home::weatherMask | (1u<<static_cast<unsigned>(SceneId::OutdoorConditions)) |
        (1u<<static_cast<unsigned>(SceneId::Traffic)) | (1u<<static_cast<unsigned>(SceneId::AirQuality)) |
        (1u<<static_cast<unsigned>(SceneId::Indoor));
    constexpr uint32_t journeyBit=1u<<static_cast<unsigned>(SceneId::Journey);
    constexpr uint32_t costBit=1u<<static_cast<unsigned>(SceneId::Cost);
    constexpr uint32_t ownBit=1u<<static_cast<unsigned>(SceneId::MyInfra);
    const bool extrasChanged=journeyExtras_.exchange(settings_.journeyExtras)!=settings_.journeyExtras;
    const bool elevationChanged=elevationEnabled_.exchange(settings_.journeyElevation)!=settings_.journeyElevation;
    if (((priorMask ^ mask) & (locationMask|journeyBit|costBit|ownBit)) || extrasChanged || elevationChanged)
      ++homePermissionGeneration_;
    trafficEnabled_ = enabled(SceneId::Traffic);
    chimeEnabled_ = settings_.chime.enabled;
    weatherAlertsEnabled_ = settings_.disaster.weatherAlertsEnabled;
    alertNightPolling_ = settings_.disaster.alertNightPolling;
    eewEnabled_ = settings_.disaster.eewEnabled;
    if (lock_) takeMutex(lock_, portMAX_DELAY);
    if (!(mask&journeyBit)||extrasChanged) {
      journeyPublished_.reset();
      profileMotion_={};
      if (!(mask&journeyBit)) clearJourneyLocked();
    }
    if (!(mask&journeyBit)||elevationChanged) { elevationPublished_.reset(); elevationRequested_=false; }
    if (!(mask&costBit)) { costPublished_.reset(); shared_.cost={}; }
    if (!(mask&ownBit)) myInfraPublished_.reset();
    ++serviceRevision_;
    smartEvaluatedAt_=0;
    if ((priorMask & ~mask) & (1u<<static_cast<unsigned>(SceneId::Traffic))) clearNearbyLocked();
    if ((priorMask & ~mask) & (1u<<static_cast<unsigned>(SceneId::Indoor))) shared_.indoor = ambient::Indoor{};
    if ((priorMask & home::weatherMask) && !(mask & home::weatherMask)) {
      shared_.weatherMeta = {};
      shared_.weather.~WeatherData();
      new (&shared_.weather) miruba::WeatherData{};
      ++shared_.revision;
    }
    if (!(mask & (1u << static_cast<unsigned>(SceneId::AirQuality)))) airQualityPublished_.reset();
    if (!(mask & (1u << static_cast<unsigned>(SceneId::OutdoorConditions)))) outdoorPublished_.reset();
    spaceAlertsVisualPending_=false;spaceAlertsVisualShown_=false;
    if (!(mask & (1u << static_cast<unsigned>(SceneId::Gallery)))) {
      galleryImage_ = {};
      galleryNextImage_ = {};
      galleryNextJpeg_ = {};
    }
    const auto& d = settings_.disaster;
    disasterAudio_=d;
    eewPrefs_.warning=d.warningSound; eewPrefs_.forecast=d.forecastSound;
    eewPrefs_.nightWarning=d.nightWarning; eewPrefs_.nightForecast=d.nightForecast; eewPrefs_.nationwideWarning=d.nationwideWarning;
    eewPrefs_.warningDay=d.warningDay; eewPrefs_.warningNight=d.warningNight; eewPrefs_.forecastDay=d.forecastDay; eewPrefs_.forecastNight=d.forecastNight;
    eewPrefs_.forecastThreshold=d.forecastThreshold;
    if (!eewEnabled_) { eewState_.clear(); eewNotice_={}; ++eewGeneration_; ++audioGeneration_; }
    if (lock_) giveMutex(lock_);
    if (lock_ && !weatherAlertsEnabled_) {
      takeMutex(lock_, portMAX_DELAY);
      disaster_.~DisasterState(); new (&disaster_) ambient::DisasterState{};
      typhoons_.reset();
      ++disasterRevision_;
      giveMutex(lock_);
      disasterDetail_ = false;
    }
  }
  void refreshDeviceStatus(uint32_t now, time_t epoch, SceneId scene, bool ui) {
    PX_TIME(Status);
    if (!deviceWifiAt_ || now - deviceWifiAt_ >= 1000) {
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), resetdiag::kDeviceWifiStatusStage);
      deviceStatus_.wifiConnected = WiFi.status() == WL_CONNECTED;
#if PIXOVUE_CELLULAR
      const auto activeLink=cellular::binding().link;
      deviceStatus_.lte=activeLink.route==cellular::Route::Lte;
      deviceStatus_.dataWarning=activeLink.usage==cellular::UsageTier::Warning;
      deviceStatus_.limited=activeLink.usage==cellular::UsageTier::EssentialOnly;
      deviceStatus_.cappedOffline=activeLink.route==cellular::Route::None && activeLink.usage==cellular::UsageTier::Stopped;
      // Wi-Fi association and the selected IP route can differ during recovery.
      // Never draw from lastDiagnostic(): it survives modem power-off.
      const auto modem = links_.modem();
      deviceStatus_.cellularSignalVisible = modem.powered && modem.atReady &&
          cellular_usb::inService(modem.registration) &&
          (modem.pppOnline || modem.signal >= 0 || modem.operatorName[0]);
      deviceStatus_.cellularSignalBars = deviceStatus_.cellularSignalVisible
          ? cellularSignalBarsForCsq(modem.signal) : -1;
      deviceStatus_.cellularCarrier = deviceStatus_.cellularSignalVisible ? modem.operatorName : "";
#endif
      deviceStatus_.wifiBars = deviceStatus_.wifiConnected ? wifiBars_.load() : 0;
      deviceWifiAt_ = now;
    }
    if (!deviceBatteryAt_ || now - deviceBatteryAt_ >= BatteryIndicator::sampleIntervalMs) {
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), resetdiag::kDeviceBatteryStatusStage);
      const auto battery = platform_.battery();
      deviceStatus_.batteryPercent = batteryIndicator_.update(
          battery.percent, battery.externalPower, battery.charging, now);
      deviceStatus_.charging = battery.charging;
      deviceBatteryAt_ = now;
    }
    resetDiagnostics_.setStage(static_cast<uint32_t>(scene), resetdiag::kDeviceTimeStatusStage);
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
    resetDiagnostics_.setStage(static_cast<uint32_t>(scene), resetdiag::kPostDeviceStatusStage);
  }
  void status(const char* text) {
    takeMutex(lock_, portMAX_DELAY);
    if (shared_.status != text) {
      shared_.status = text;
      ++shared_.revision;
    }
    giveMutex(lock_);
  }
  template <typename T>
  void publish(T SharedData::* target, const T& data, uint32_t gen) {
    takeMutex(lock_, portMAX_DELAY);
    if (generation_.load() == gen) {
      shared_.*target = data;
      ++shared_.revision;
    }
    giveMutex(lock_);
  }
  bool publishBoard(const tab5::Board& candidate, uint32_t generation, time_t now) {
    takeMutex(lock_, portMAX_DELAY);
    const bool accepted =
        generation_.load() == generation && tab5::acceptsBoard(shared_.board, candidate, now);
    if (accepted) {
      shared_.board = candidate;
      ++shared_.revision;
    }
    giveMutex(lock_);
    return accepted;
  }
  bool publishWeather(const uint8_t* body, size_t length, uint32_t generation, uint32_t mask,
                      unsigned version, uint32_t permission, bool& publishedUnavailable) {
    ambient::Weather candidate{};
    if (!ambient::decodeWeather(body, length, time(nullptr), candidate, version)) return false;
    takeMutex(lock_, portMAX_DELAY);
    if (ambientGeneration_.load() == generation && permission == homePermissionGeneration_.load() && (ambientEnabledMask_.load() & mask)) {
      shared_.weather = candidate.data;
      shared_.weatherMeta = candidate.meta;
      publishedUnavailable = !candidate.meta.available;
      ++shared_.revision;
    }
    giveMutex(lock_);
    // An unavailable envelope clears prior data and is a successful response.
    return true;
  }
  bool decodeNearbyTraffic(const uint8_t* body, size_t length, uint32_t generation, uint32_t mask, uint32_t& interval, unsigned version, uint32_t permission) {
    auto* storage = heap_caps_malloc(sizeof(tab5::TrafficIncidentSnapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!storage) return false;
    auto& data = *new (storage) tab5::TrafficIncidentSnapshot{};
    const auto now = time(nullptr);
    const bool decoded = tab5::decodeTrafficIncidents(reinterpret_cast<const char*>(body), length, data, true, version);
    if (decoded) {
      int64_t next = 0;
      if (tab5::detail::timestamp(data.common.nextFetchAt, next) && next > now && next - now < 86400)
        interval = std::max<uint32_t>(interval, static_cast<uint32_t>(next - now) * 1000u);
      takeMutex(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && permission == homePermissionGeneration_.load() && (ambientEnabledMask_.load() & mask)) {
        shared_.restrictions = data;
        ++shared_.revision;
      }
      giveMutex(lock_);
    }
    data.~TrafficIncidentSnapshot();
    heap_caps_free(storage);
    return decoded;
  }
  static uint32_t backoff(const miruba::FetchResult& result, uint32_t& failures, uint32_t normal) {
    if(result.error==miruba::FetchError::Deferred)return 5000;
    return retryDelayMs(result.status == 200 && result.error == miruba::FetchError::None, result.status,
                        result.retryAfter, failures, normal, esp_random());
  }
  void network() {
    PX_DIAG(wdt::attach(resetdiag::TaskId::net));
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
#if PIXOVUE_CELLULAR
#if PIXOVUE_EC21J_TEST_ONLY
    bool stationHeld=false,previousAutoReconnect=false;
#endif
    const bool linkWorker=links_.begin(trusted_,night_,otaBusy_,otaCancelRequested_,apiRequestsInFlight_);
    if (!linkWorker) status("通信タスクの確保に失敗");
#endif
    uint32_t gen = 0, boardAt = 0, bf = 0;
    uint32_t favoritesAt = 0, chartAt = 0, ff = 0, cf = 0;
    uint32_t signalAt = 0;
    unsigned chartIndex = 0;
    unsigned wifiIndex = 0;
    [[maybe_unused]] uint32_t reconnectAt = 0;
    uint32_t reconnectDelay = 5000;
    bool ntpStarted = false, authBlocked = false, liveConfirmed = false;
    uint32_t activeGeneration=0,manualStarted=0;
    bool joining=false;
    uint32_t apiNotBefore = 0;
    miruba::DeviceConfig cfg{};
    for (;;) {
      PX_DIAG(wdt::stage(resetdiag::TaskId::net,20));
      networkStackFree_ = uxTaskGetStackHighWaterMark(nullptr);
      const uint32_t now = millis();
      const auto current = generation_.load();
      const auto work = wifiWork_.load();
#if PIXOVUE_CELLULAR
      links_.manualWifi=work!=WifiWork::Idle;
#if PIXOVUE_EC21J_TEST_ONLY
      // Exercise a real station disconnect on this device only. Never erase credentials.
      if (!stationHeld && links_.holdWifi() && work==WifiWork::Idle) {
        previousAutoReconnect=WiFi.getAutoReconnect();
        stationHeld=true;
        if (!WiFi.setAutoReconnect(false) || !WiFi.disconnect(false,false))
          links_.request(cellular::Action::Pause);
      }
      if (stationHeld && (!links_.holdWifi() || work!=WifiWork::Idle)) {
        if (work!=WifiWork::Idle) links_.request(cellular::Action::Pause);
        WiFi.setAutoReconnect(previousAutoReconnect);
        stationHeld=false;
        // Retry the last saved entry first after the controlled interruption.
        if (wifiIndex) --wifiIndex;
        cellular::wifiJoin=true;
      }
#endif
#endif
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
          entry.openNetwork=mode==WIFI_AUTH_OPEN;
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
        if (!joining) {
          joining=true;manualStarted=now;
          WiFi.disconnect(false,false);
          WiFi.begin(pendingWifi_.ssid,pendingWifi_.password);
        } else if (WiFi.status()==WL_CONNECTED || now-manualStarted>=15000) {
          joining=false;
          wifiWork_=WiFi.status()==WL_CONNECTED?WifiWork::Joined:WifiWork::JoinFailed;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      if (work != WifiWork::Idle) {
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      if (gen != current) {
        takeMutex(lock_, portMAX_DELAY);
        cfg = config_;
        giveMutex(lock_);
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
#if PIXOVUE_CELLULAR
      const bool fallback=!linkWorker && links_.fallbackWifi();
#endif
      const auto routeGeneration=cellular::generation();
      if (activeGeneration!=routeGeneration) {activeGeneration=routeGeneration;ntpStarted=false;}
      if (WiFi.status()!=WL_CONNECTED) {
        wifiBars_=0;signalAt=now;
#if PIXOVUE_CELLULAR
        const bool tryJoin=!links_.holdWifi() &&
            (cellular::wifiJoin.exchange(false) || (fallback && int32_t(now-reconnectAt)>=0));
#else
        const bool tryJoin=int32_t(now-reconnectAt)>=0;
#endif
        if (cfg.wifiCount && tryJoin) {
          const auto& wifi=cfg.wifi[wifiIndex++ % cfg.wifiCount];
          WiFi.disconnect(false,false);
          WiFi.begin(wifi.ssid,wifi.password);
          reconnectAt=now+15000u+reconnectDelay;
          reconnectDelay=std::min<uint32_t>(300000,reconnectDelay*2);
        }
      } else {
        reconnectDelay=5000;
        if (int32_t(now-signalAt)>=0) {wifiBars_=wifiSignalBars(WiFi.RSSI());signalAt=now+15000;}
      }
      if (!cellular::can(cellular::RequestClass::TimeAndConnectivity)) {
        status(cfg.wifiCount?"接続待ち":"通信設定を確認");vTaskDelay(pdMS_TO_TICKS(250));continue;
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
      if (!cellular::light()) {vTaskDelay(pdMS_TO_TICKS(250));continue;}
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
              takeMutex(lock_, portMAX_DELAY);
              if (generation_.load() == gen) {
                shared_.board.~Board();
                new (&shared_.board) tab5::Board{};
                shared_.favorites = {};
                shared_.charts.fill(FavoriteChart{});
                ++shared_.revision;
              }
              giveMutex(lock_);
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
            takeMutex(lock_, portMAX_DELAY);
            if (generation_.load() == gen) {
              for (unsigned i = 0; i < shared_.charts.size(); ++i)
                if (i >= summary.count || strcmp(shared_.charts[i].ticker, summary.items[i].ticker) ||
                    shared_.charts[i].day != summary.items[i].day)
                  shared_.charts[i] = {};
              shared_.favorites = summary;
              ++shared_.revision;
            }
            giveMutex(lock_);
            chartIndex = 0;
            chartAt = millis() + 15000;
          } else
            result.error = miruba::FetchError::Protocol;
        }
        favoritesAt = millis() + backoff(result, ff, 600000);
      } else if (liveConfirmed && static_cast<int32_t>(now - chartAt) >= 0) {
        char ticker[32]{};
        takeMutex(lock_, portMAX_DELAY);
        if (chartIndex < shared_.favorites.count)
          strlcpy(ticker, shared_.favorites.items[chartIndex].ticker, sizeof ticker);
        giveMutex(lock_);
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
              takeMutex(lock_, portMAX_DELAY);
              if (generation_.load() == gen && chartIndex < shared_.favorites.count &&
                  !strcmp(shared_.favorites.items[chartIndex].ticker, ticker) &&
                  shared_.favorites.items[chartIndex].day == chart.day) {
                shared_.charts[chartIndex] = chart;
                ++shared_.revision;
              }
              giveMutex(lock_);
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
  // Decode large documents outside the render lock. The destination is private
  // until both credential and consent generations have been checked again.
  template<typename T>
  bool decodeService(const uint8_t* bytes,size_t length,uint32_t generation,uint32_t permission,
                     uint32_t mask,std::shared_ptr<const T> App::*slot,
                     bool (*decode)(const uint8_t*,size_t,int64_t,T&)) {
    auto value=disasterStorage<T>();
    if(!value||!decode(bytes,length,time(nullptr),*value))return false;
    takeMutex(lock_,portMAX_DELAY);
    const bool allowed=ambientGeneration_==generation && homePermissionGeneration_==permission &&
        (ambientEnabledMask_.load()&mask) && !ambientAuthBlocked_ &&
        (!std::is_same_v<T,home_services::ElevationProfile> || (elevationEnabled_&&elevationRequested_));
    if(allowed){
      if constexpr(std::is_same_v<T,home_services::JourneyV2>){
        if(!value->base.meta.available||value->locationConsent!=home_services::Consent::Granted)
          clearJourneyLocked();
        shared_.journey=value->base;
      }
      if constexpr(std::is_same_v<T,home_services::CostV2>) shared_.cost=value->base;
      this->*slot=value;
      ++serviceRevision_;
      ++shared_.revision;
    }
    giveMutex(lock_);
    return true;
  }
  template <typename T>
  bool decodeAmbient(const uint8_t* body, size_t length, T SharedData::* field, uint32_t generation, uint32_t bit, uint32_t permission=0) {
    auto* storage = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!storage) return false;
    auto& value = *new (storage) T{};
    const bool decoded = ambient::decode(body, length, time(nullptr), value);
    if constexpr(std::is_same_v<T,ambient::News>) {
      for(size_t i=0;i<value.itemCount;++i)if(value.items[i].part){
        value.~T();heap_caps_free(storage);return false;
      }
    }
    if (decoded) {
      takeMutex(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & bit) &&
          (!permission || permission==homePermissionGeneration_.load())) {
        if constexpr (std::is_same_v<T,ambient::Journey>) { journeyPublished_.reset(); ++serviceRevision_; }
        if constexpr (std::is_same_v<T,ambient::Cost>) { costPublished_.reset(); ++serviceRevision_; }
        if constexpr (std::is_same_v<T,ambient::Indoor>) {
          // Publish a continuous six-hour history even if the provider sends
          // only the latest observation. A permission reset clears shared_.indoor.
          home::mergeIndoorHistory(shared_.indoor,value,time(nullptr));
        } else shared_.*field = std::move(value);
        ++shared_.revision;
      }
      giveMutex(lock_);
    }
    value.~T();
    heap_caps_free(storage);
    return decoded;
  }
  template <typename T>
  bool decodeScene(const uint8_t* body, size_t length, std::shared_ptr<const T> App::* field,
                   uint32_t generation, uint32_t bit, uint32_t permission=0) {
    auto value = disasterStorage<T>();
    const time_t now = time(nullptr);
    if (!value || now <= 0 || !scenedata::decode(body, length, static_cast<int64_t>(now), *value)) return false;
    takeMutex(lock_, portMAX_DELAY);
    const auto& prior = this->*field;
    // A valid unavailable response can mean location use was revoked.
    constexpr bool scoped = std::is_same_v<T,scenedata::AirQuality>;
    const bool preserveGoodData = !scoped && !value->meta.available && prior && prior->meta.available;
    if ((!scoped || permission==homePermissionGeneration_.load()) &&
        !preserveGoodData && ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & bit) &&
        (scoped || !prior || value->meta.fetchedAt >= prior->meta.fetchedAt)) {
      this->*field = value;
      ++monitorSceneRevision_;
      ++shared_.revision;
    }
    giveMutex(lock_);
    return true;
  }
  template <typename T>
  bool decodeDaily(const uint8_t* body,size_t length,std::shared_ptr<const T> App::* field,uint32_t generation,uint32_t bit,uint32_t queryRevision,unsigned version=1,uint32_t permission=0,
                   bool* publishedUnavailable=nullptr){
    if(length>30000)return false;
    auto value=disasterStorage<T>();const int64_t now=time(nullptr);
    if(!value||now<=0||!dailydata::decode(body,length,now,*value))return false;
    if constexpr (std::is_same_v<T,dailydata::OutdoorConditions>) {
      if (value->meta.version && value->meta.version != version) return false;
    }
    takeMutex(lock_,portMAX_DELAY);
    const auto& prior=this->*field;
    const bool wasUsable=prior&&prior->meta.status!=dailydata::Status::Unavailable&&prior->meta.fetchedAt;
    const bool nextUsable=value->meta.status!=dailydata::Status::Unavailable&&value->meta.fetchedAt;
    constexpr bool scoped = std::is_same_v<T,dailydata::OutdoorConditions>;
    const bool keepPrior=!scoped&&wasUsable&&!nextUsable;
    if((!scoped || permission==homePermissionGeneration_.load()) &&
       !keepPrior&&ambientGeneration_.load()==generation&&dailyQueryRevision_.load()==queryRevision&&(ambientEnabledMask_.load()&bit)&&
       (scoped||!prior||value->meta.fetchedAt>=prior->meta.fetchedAt)){
      this->*field=value;++monitorSceneRevision_;++shared_.revision;
      if constexpr (scoped) {
        if (publishedUnavailable)
          *publishedUnavailable = std::strcmp(value->meta.envelopeStatus, "unavailable") == 0;
      }
    }
    giveMutex(lock_);return true;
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
    takeMutex(lock_, portMAX_DELAY);
    const bool cached = earthImage_ && !std::strcmp(earthImageId_, id);
    giveMutex(lock_);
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
                                miruba::transport::ContentMode::JourneyMapPng,nullptr,false,&galleryRequestCancel_);
    if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
    const bool decoded = result.status == 200 && result.error == miruba::FetchError::None &&
                         miruba::transport::validJourneyMapPng(png, result.length);
    if (decoded) {
      std::shared_ptr<const uint8_t> image(png, [](const uint8_t* buffer) {
        heap_caps_free(const_cast<uint8_t*>(buffer));
      });
      takeMutex(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && earthPublished_ &&
          !std::strcmp(earthPublished_->satellite.assetId, id)) {
        earthImage_ = image;
        earthImageSize_ = result.length;
        strlcpy(earthImageId_, id, sizeof(earthImageId_));
        ++monitorSceneRevision_;
        ++shared_.revision;
      }
      giveMutex(lock_);
    } else {
      heap_caps_free(png);
      if (result.error == miruba::FetchError::None) result.error = miruba::FetchError::Protocol;
    }
    return backoff(result, failures, 300000);
  }
  uint32_t refreshJourneyMap(const AmbientEndpoint& endpoint, uint32_t generation, uint32_t& failures) {
    char id[37]{};
    const auto permission=homePermissionGeneration_.load();
    takeMutex(lock_, portMAX_DELAY);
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
      giveMutex(lock_);
      failures = 0;
      return 30000;
    }
    giveMutex(lock_);
    constexpr size_t mapCapacity = miruba::transport::maxJourneyMapBytes;
    auto* png = static_cast<uint8_t*>(heap_caps_malloc(mapCapacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!png) return 60000;
    char path[96];
    snprintf(path, sizeof path, "/v1/pixovue/journey/map/%s", id);
    auto result = fetchApiGated(endpoint.transportConfig(), path, HTTP_METHOD_GET, png, mapCapacity, 18000,
                                  miruba::transport::ContentMode::JourneyMapPng,nullptr,false,&galleryRequestCancel_,{},generation,
                                  1u<<static_cast<unsigned>(SceneId::Journey),permission);
    if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
    if (result.status == 200 && result.error == miruba::FetchError::None &&
        !miruba::transport::validJourneyMapPng(png, result.length)) result.error = miruba::FetchError::Protocol;
    if (result.status == 200 && result.error == miruba::FetchError::None) {
      std::shared_ptr<const uint8_t> image(png, [](const uint8_t* buffer) { heap_caps_free(const_cast<uint8_t*>(buffer)); });
      takeMutex(lock_, portMAX_DELAY);
      if (ambientGeneration_.load() == generation && (ambientEnabledMask_.load() & (1u << static_cast<unsigned>(SceneId::Journey))) &&
          permission==homePermissionGeneration_ && !strcmp(id, shared_.journey.mapId)) {
        shared_.journeyMap = image;
        shared_.journeyMapSize = result.length;
        strlcpy(shared_.journeyMapId, id, sizeof shared_.journeyMapId);
        ++shared_.revision;
      }
      giveMutex(lock_);
    } else heap_caps_free(png);
    return backoff(result, failures, 60000);
  }
  bool decodeGalleryImage(const uint8_t* jpeg,size_t jpegBytes,const GalleryArtwork& artwork,gallery::Image& image,
                          bool prefetch,bool& deferred) {
    deferred=false;
    if(galleryRequestCancel_.load())return false;
    if(!miruba::transport::validGalleryJpeg(jpeg,jpegBytes)||artwork.imageWidth>1280||artwork.imageHeight>800||
       size_t(artwork.imageWidth)*artwork.imageHeight>1024000)return false;
    uint8_t digest[32]{};
    { PX_TIME(GallerySha); PX_DIAG(wdt::stage(resetdiag::TaskId::ambient,43));
      if(mbedtls_sha256(jpeg,jpegBytes,digest,0)!=0)return false; }
    char actualId[65]{};for(size_t i=0;i<32;++i)snprintf(actualId+i*2,3,"%02x",digest[i]);
    if(std::strcmp(actualId,artwork.imageId))return false;
    jpeg_dec_config_t config=DEFAULT_JPEG_DEC_CONFIG();
    config.output_type=JPEG_PIXEL_FORMAT_RGB565_LE;
    jpeg_dec_handle_t decoder=nullptr;
    if(jpeg_dec_open(&config,&decoder)!=JPEG_ERR_OK||!decoder)return false;
    jpeg_dec_io_t io{};io.inbuf=const_cast<uint8_t*>(jpeg);io.inbuf_len=static_cast<int>(jpegBytes);
    jpeg_dec_header_info_t header{};
    bool ok=jpeg_dec_parse_header(decoder,&io,&header)==JPEG_ERR_OK&&header.width==artwork.imageWidth&&
            header.height==artwork.imageHeight&&header.width<=1280&&header.height<=800&&
            size_t(header.width)*header.height<=1024000;
    int outputBytes=0;
    if(ok)ok=jpeg_dec_get_outbuf_len(decoder,&outputBytes)==JPEG_ERR_OK&&outputBytes>0&&
             size_t(outputBytes)<=2048000&&size_t(outputBytes)>=size_t(header.width)*header.height*2;
    constexpr uint32_t imageCaps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
    constexpr size_t prefetchReserveBytes=4u*1024u*1024u;
    if(ok&&prefetch&&(heap_caps_get_free_size(imageCaps)<size_t(outputBytes)+prefetchReserveBytes||
                     heap_caps_get_largest_free_block(imageCaps)<size_t(outputBytes))){
      deferred=true;
      jpeg_dec_close(decoder);
      return false;
    }
    if(galleryRequestCancel_.load()){jpeg_dec_close(decoder);return false;}
    auto* pixels=ok?static_cast<uint8_t*>(heap_caps_aligned_alloc(16,size_t(outputBytes),imageCaps)):nullptr;
    if(ok&&!pixels)deferred=true;
    if(ok&&!pixels)ok=false;
    if(ok){io.outbuf=pixels;
      PX_TIME(GalleryJpeg); PX_DIAG(wdt::stage(resetdiag::TaskId::ambient,44));
      ok=jpeg_dec_process(decoder,&io)==JPEG_ERR_OK&&io.out_size>=int(size_t(header.width)*header.height*2);}
    jpeg_dec_close(decoder);
    if(!ok){if(pixels)heap_caps_free(pixels);return false;}
    image.pixels=std::shared_ptr<const uint8_t>(pixels,[](const uint8_t* value){heap_caps_free(const_cast<uint8_t*>(value));});
    image.bytes=size_t(header.width)*header.height*2;image.width=header.width;image.height=header.height;
    strlcpy(image.id,artwork.imageId,sizeof(image.id));return true;
  }
  void closeGalleryDetailLocked() {
    galleryBrowseMode_=gallery::BrowseMode::None;
    galleryReadingOpen_=false;
    galleryDetailOpen_=false;
    galleryDetailLoaded_=false;
    galleryDetailRequestId_[0]='\0';
    galleryDetailData_.reset();
  }
  gallery::BrowseList galleryBrowseListLocked(time_t now) {
    gallery::BrowseList list{galleryBrowseMode_,{},galleryListIndex_};
    const auto findArtwork=[&](const char* id)->const GalleryArtwork* {
      for(const auto* data:{galleryPublished_.get(),galleryExhibitionCatalog_.get(),galleryDetailData_.get()}) {
        if(!data)continue;
        for(size_t i=0;i<data->count;++i)if(!strcmp(data->artworks[i].id,id))return &data->artworks[i];
      }
      return nullptr;
    };
    const auto addWork=[&](const char* id,std::string value) {
      const auto* work=findArtwork(id);
      list.rows.push_back({work?(work->titleJa[0]?work->titleJa:work->title):id,
        work?std::string(work->creatorJa[0]?work->creatorJa:work->creator)+"　"+work->creationDate:
             "作品情報未取得",std::move(value),id});
    };
    const char* exhibition=galleryRequestExhibition(settings_.gallery.theme,galleryLibrary_.exhibitionId);
    switch(galleryBrowseMode_) {
      case gallery::BrowseMode::Favorites:
        for(size_t i=0;i<galleryLibrary_.favoriteCount;++i) {
          const auto* id=galleryLibrary_.favoriteArtworkIds[i];
          if(!galleryIsHidden(galleryLibrary_,id))addWork(id,"お気に入り");
        }
        if(galleryLibrary_.favoritesOnly)list.rows.push_back({"すべての作品","","解除",""});
        break;
      case gallery::BrowseMode::History:
        for(size_t i=0;i<galleryLibrary_.historyCount;++i) {
          const auto& item=galleryLibrary_.history[i];
          if(!galleryIsHidden(galleryLibrary_,item.artworkId))
            addWork(item.artworkId,item.shownAt?
              (localDate(item.shownAt)==localDate(now)?clockText(item.shownAt):localDate(item.shownAt)+" "+clockText(item.shownAt)):"—");
        }
        if(galleryBrowsingHistory_)list.rows.push_back({"すべての作品","","解除",""});
        break;
      case gallery::BrowseMode::Hidden:
        for(size_t i=0;i<galleryLibrary_.hiddenCount;++i)addWork(galleryLibrary_.hiddenArtworkIds[i],"非表示");
        break;
      case gallery::BrowseMode::Exhibition:
        list.rows.push_back({"すべて","","", ""});
        if(!exhibition[0])list.rows.front().value="選択中";
        if(const auto& catalog=galleryExhibitionCatalog_)
          for(size_t i=0;i<catalog->exhibitionCount;++i) {
            const auto& entry=catalog->exhibitions[i];
            list.rows.push_back({entry.title,"",!strcmp(entry.id,exhibition)?"選択中":"展示",entry.id});
          }
        if(std::none_of(list.rows.begin(),list.rows.end(),[](const gallery::BrowseRow& row) {
          return row.id==kGalleryMasterpiecesExhibition;
        }))list.rows.push_back({"Masterpieces","",!strcmp(kGalleryMasterpiecesExhibition,exhibition)?"選択中":"名画",
          kGalleryMasterpiecesExhibition});
        break;
      case gallery::BrowseMode::Masterpieces: {
        const auto* work=!strcmp(exhibition,kGalleryMasterpiecesExhibition)?
            gallery::selected(galleryPublished_.get(),galleryIndex_):nullptr;
        list.rows.push_back({"名画","",!strcmp(exhibition,kGalleryMasterpiecesExhibition)?"選択中":"テーマ",kGalleryMasterpiecesExhibition});
        list.rows.push_back({"所蔵・提供","",work?(work->institution[0]?work->institution:work->provider):"作品情報未取得",kGalleryMasterpiecesExhibition});
        list.rows.push_back({"利用条件","",work&&work->rightsIdentifier[0]?work->rightsIdentifier:"作品ごとの権利情報を表示",kGalleryMasterpiecesExhibition});
        break;
      }
      default:break;
    }
    if(!list.rows.empty())list.selected=std::min(list.selected,list.rows.size()-1);
    return list;
  }

  bool galleryUiTap(bool portrait,int x,int y,time_t epoch) {
    const auto stripHit=[&](int column){return gallery::stripButton(portrait,column).contains(x,y);};
    const auto open=[&](gallery::BrowseMode mode){
      galleryBrowseMode_=mode;galleryListIndex_=0;dirty_=true;
    };
    if(!galleryDetailOpen_) {
      if(!stripHit(1)&&!stripHit(2))return false;
      takeMutex(lock_,portMAX_DELAY);
      const auto* work=gallery::selected(galleryPublished_.get(),galleryIndex_);
      const bool favorites=galleryLibrary_.favoritesOnly,history=galleryBrowsingHistory_;
      const bool filtered=galleryBrowseEmpty_||(favorites&&!galleryLibrary_.favoriteCount);
      const bool showing=work&&galleryImage_.pixels&&!strcmp(work->imageId,galleryImage_.id)&&!filtered;
      if(!showing&&stripHit(2)&&filtered)galleryDetailOpen_=true;
      giveMutex(lock_);
      if(showing)return false;
      if(stripHit(1))controller_.previous(millis(),available_);
      else if(filtered)open(favorites?gallery::BrowseMode::Favorites:history?gallery::BrowseMode::History:
                           gallery::BrowseMode::Exhibition);
      else ++gallerySettingsRevision_;
      dirty_=true;
      return true;
    }
    if(galleryReadingOpen_) {
      if(stripHit(1))galleryReadingOpen_=false;
      else if(stripHit(0)&&galleryDescriptionPage_>0){--galleryDescriptionPage_;galleryReading_={};}
      else if(stripHit(2)&&galleryDescriptionPage_+1<galleryDescriptionPages_){++galleryDescriptionPage_;galleryReading_={};}
      else return true;
      dirty_=true;
      return true;
    }
    if(galleryBrowseMode_!=gallery::BrowseMode::None) {
      takeMutex(lock_,portMAX_DELAY);
      const auto list=galleryBrowseListLocked(epoch);
      if(stripHit(1))open(galleryBrowseMode_==gallery::BrowseMode::Masterpieces?
                          gallery::BrowseMode::Exhibition:gallery::BrowseMode::None);
      else if(stripHit(0)&&!list.rows.empty())
        galleryListIndex_=(list.selected+list.rows.size()-1)%list.rows.size();
      else if(stripHit(2)&&!list.rows.empty()) {
        const auto& row=list.rows[list.selected];
        if(galleryBrowseMode_==gallery::BrowseMode::Exhibition&&row.id==kGalleryMasterpiecesExhibition)
          open(gallery::BrowseMode::Masterpieces);
        else {
          if(galleryBrowseMode_==gallery::BrowseMode::Hidden) {
            galleryUnhideArtwork(galleryLibrary_,row.id.c_str());
            galleryListIndex_=0;
            markGalleryLibraryDirtyLocked();
            ++gallerySettingsRevision_;
          }else{
            if(galleryBrowseMode_==gallery::BrowseMode::Exhibition||
               galleryBrowseMode_==gallery::BrowseMode::Masterpieces){
              gallerySetExhibition(galleryLibrary_,row.id.c_str());
              galleryUnpinArtwork(galleryLibrary_);
            }
            gallerySetFavoritesOnly(galleryLibrary_,galleryBrowseMode_==gallery::BrowseMode::Favorites&&!row.id.empty());
            galleryBrowsingHistory_=galleryBrowseMode_==gallery::BrowseMode::History&&!row.id.empty();
            strlcpy(galleryBrowseArtworkId_,(galleryLibrary_.favoritesOnly||galleryBrowsingHistory_)?
                    row.id.c_str():"",sizeof(galleryBrowseArtworkId_));
            galleryBrowseEmpty_=false;
            galleryPendingData_.reset();galleryHasPendingSelection_=false;
            markGalleryLibraryDirtyLocked();closeGalleryDetailLocked();++gallerySettingsRevision_;
          }
        }
      }else{
        const size_t first=list.selected/gallery::browsePageSize*gallery::browsePageSize;
        for(size_t i=first;i<list.rows.size()&&i<first+gallery::browsePageSize;++i)
          if(gallery::browseRowBox(portrait,int(i-first)).contains(x,y)){galleryListIndex_=i;break;}
      }
      giveMutex(lock_);
      dirty_=true;
      return true;
    }
    takeMutex(lock_,portMAX_DELAY);
    const bool empty=galleryBrowseEmpty_||!gallery::selected(galleryPublished_.get(),galleryIndex_);
    const bool favorites=galleryLibrary_.favoritesOnly,history=galleryBrowsingHistory_;
    giveMutex(lock_);
    if(empty) {
      if(stripHit(1)) {
        takeMutex(lock_,portMAX_DELAY);closeGalleryDetailLocked();giveMutex(lock_);dirty_=true;
      } else if(stripHit(2)) {
        open(favorites?gallery::BrowseMode::Favorites:history?gallery::BrowseMode::History:gallery::BrowseMode::Exhibition);
        ++gallerySettingsRevision_;
      }
      return true;
    }
    constexpr gallery::BrowseMode filterModes[]={gallery::BrowseMode::Exhibition,gallery::BrowseMode::Favorites,
      gallery::BrowseMode::History,gallery::BrowseMode::Hidden};
    for(int i=0;i<4;++i)if(gallery::filterBox(portrait,i).contains(x,y)){open(filterModes[i]);return true;}
    if(gallery::detailActionAt(portrait,x,y)==0){
      galleryReadingOpen_=true;galleryReading_={};galleryDescriptionPage_=0;
      galleryDescriptionPages_=1;dirty_=true;return true;
    }
    return false;
  }

  const GalleryArtwork* galleryNextArtworkLocked(const GalleryData& data,size_t index) const {
    if(galleryLibrary_.pinnedArtworkId[0]||galleryLibrary_.favoritesOnly||galleryBrowsingHistory_)return nullptr;
    const size_t next=galleryAdjacentArtworkIndex(data,galleryLibrary_,index,1,static_cast<uint32_t>(time(nullptr)),&galleryFailedImages_);
    const auto* artwork=next==index?nullptr:gallery::selected(&data,next);
    return artwork&&strcmp(data.artworks[index].imageId,artwork->imageId)?artwork:nullptr;
  }
  void publishGallerySelectionLocked(const std::shared_ptr<const GalleryData>& data,size_t index) {
    galleryPublished_=data;
    galleryIndex_=index;
    galleryPendingData_.reset();
    galleryHasPendingSelection_=false;
    ++galleryRevision_;
    ++shared_.revision;
  }
  // A selection may be warmed or swapped while another scene is visible. It
  // only becomes history after Gallery actually rendered its verified image.
  void recordGalleryDisplayedLocked(const GalleryArtwork* rendered,const gallery::Image& renderedImage) {
    const auto* current=gallery::selected(galleryPublished_.get(),galleryIndex_);
    if(!rendered||!renderedImage.pixels||!current||current!=rendered||
       !galleryImage_.pixels||strcmp(renderedImage.id,current->imageId)||strcmp(galleryImage_.id,current->imageId))return;
    galleryVisible_=true;
    if(!strcmp(galleryDisplayedArtworkId_,rendered->id))return;
    galleryArtworkNextAt_=millis()+settings_.gallery.artworkIntervalSeconds*1000u;
    galleryRememberArtwork(galleryLibrary_,rendered->id,static_cast<uint32_t>(time(nullptr)));
    strlcpy(galleryDisplayedArtworkId_,rendered->id,sizeof(galleryDisplayedArtworkId_));
    markGalleryLibraryDirtyLocked();
  }
  void selectGalleryArtworkLocked(size_t index) {
    const auto* artwork=gallery::selected(galleryPublished_.get(),index);
    if(!artwork)return;
    if(galleryNextImage_.pixels&&!strcmp(galleryNextImage_.id,artwork->imageId)){
      std::swap(galleryImage_,galleryNextImage_);
      ++galleryNextCacheHits_;
    }
    if(galleryImage_.pixels&&!strcmp(galleryImage_.id,artwork->imageId)){
      publishGallerySelectionLocked(galleryPublished_,index);
    }else{
      galleryPendingData_.reset();
      galleryPendingIndex_=index;
      galleryHasPendingSelection_=true;
    }
  }
  bool refreshGallery(const AmbientEndpoint& endpoint,uint32_t generation,uint8_t* body,uint32_t& failures,bool metadataDue,bool localOnly,
                      uint32_t& detailRetryAt,uint32_t& detailFailures,uint32_t& imageRetryAt,uint32_t& imageFailures,
                      bool prioritizeUnseen,bool& emptyCatalog,bool& metadataAttempted) {
    PX_TIME(GalleryRefresh);
    const uint32_t bit=1u<<static_cast<unsigned>(SceneId::Gallery);
    if(!(ambientEnabledMask_.load()&bit))return false;
    const uint32_t settingsRevision=gallerySettingsRevision_.load();
    GallerySettings config{};std::shared_ptr<const GalleryData> current;size_t selectedIndex=0;
    char detailId[97]{},browseId[97]{},pinnedId[97]{},exhibitionId[41]{};bool favoritesOnly=false,browseEmpty=false,browsingHistory=false;uint8_t favoriteCount=0;
    takeMutex(lock_,portMAX_DELAY);config=settings_.gallery;current=galleryPendingData_?galleryPendingData_:galleryPublished_;
    selectedIndex=galleryHasPendingSelection_?galleryPendingIndex_:galleryIndex_;
    strlcpy(detailId,galleryDetailRequestId_,sizeof(detailId));strlcpy(browseId,galleryBrowseArtworkId_,sizeof(browseId));
    if(galleryLibrary_.favoritesOnly&&!galleryBrowseArtworkId_[0]){bool found=false;for(size_t i=0;i<galleryLibrary_.favoriteCount;++i)if(!galleryIsHidden(galleryLibrary_,galleryLibrary_.favoriteArtworkIds[i])){strlcpy(galleryBrowseArtworkId_,galleryLibrary_.favoriteArtworkIds[i],sizeof(galleryBrowseArtworkId_));found=true;break;}galleryBrowseEmpty_=!found;}
    strlcpy(browseId,galleryBrowseArtworkId_,sizeof(browseId));
    strlcpy(pinnedId,galleryLibrary_.pinnedArtworkId,sizeof(pinnedId));strlcpy(exhibitionId,galleryLibrary_.exhibitionId,sizeof(exhibitionId));favoritesOnly=galleryLibrary_.favoritesOnly;browsingHistory=galleryBrowsingHistory_;favoriteCount=galleryLibrary_.favoriteCount;browseEmpty=galleryBrowseEmpty_;giveMutex(lock_);
    if(!config.enabled)return false;
    if(browseEmpty||(favoritesOnly&&!favoriteCount))return false;
    const char* requestExhibition=galleryRequestExhibition(config.theme,exhibitionId);
    const bool masterpiecesSelected=!strcmp(requestExhibition,kGalleryMasterpiecesExhibition);
    const uint8_t requestProviders=masterpiecesSelected?uint8_t{0xff}:config.providerMask;
    const auto galleryGet=[&](const char* path,uint8_t* output,size_t capacity,
                              miruba::transport::ContentMode mode,bool prefetch=false) {
      return fetchApiGated(endpoint.transportConfig(),path,HTTP_METHOD_GET,output,capacity,20000,
                           mode,nullptr,false,&galleryRequestCancel_,{},0,0,0,prefetch);
    };
    const auto waitAfterFailure=[&](uint32_t retryAfter){
#if PIXOVUE_CELLULAR
      if(cellular::isLte())galleryLteRetry_.failed(millis(),retryAfter);
#else
      (void)retryAfter;
#endif
    };
    if(detailId[0]&&!localOnly){
      if(static_cast<int32_t>(millis()-detailRetryAt)<0)return false;
      const bool detailV2=masterpiecesSelected||galleryDetailV2Route_.useV2(millis());
      char detailPath[384]{},providers[96]{};
      snprintf(detailPath,sizeof(detailPath),"/v%u/pixovue/scenes/gallery?artwork=%s&detail=1&translate=%u&ai=%u",
               detailV2?2u:1u,detailId,unsigned(config.translateJapanese),unsigned(config.aiDescription));
      const bool detailWikimedia=detailV2&&galleryWikimediaAllowed(requestProviders,false,true);
      if(detailV2){
        strlcat(detailPath,"&caps=masterpieces-v1",sizeof(detailPath));
        if(detailWikimedia){
          galleryProviderQuery(requestProviders,providers,sizeof(providers));
          strlcat(detailPath,"&providers=",sizeof(detailPath));strlcat(detailPath,providers,sizeof(detailPath));
          strlcat(detailPath,"&wikimedia=1",sizeof(detailPath));
        }
      }
      auto detailResult=galleryGet(detailPath,body,32768,
          detailV2?miruba::transport::ContentMode::HomeJson:miruba::transport::ContentMode::Json);
      if(detailResult.error==miruba::FetchError::Deferred)return false;
      ++galleryFetches_;
      bool detailLegacyFallback=false;
      const std::string_view detailError(reinterpret_cast<const char*>(body),std::min<size_t>(detailResult.length,32768));
      const bool detailUnsupported=detailResult.error==miruba::FetchError::None&&detailResult.length<=32768&&
          ((detailResult.status==400&&detailError==R"({"error":"bad_query"})")||
           (detailResult.status==404&&detailError==R"({"error":"not_found"})"));
      if(detailV2&&!masterpiecesSelected&&detailUnsupported){
        if(detailResult.status==404)galleryDetailV2Route_.observe(detailResult.status,true,detailError,millis());
        else{galleryDetailV2Route_.legacy=true;galleryDetailV2Route_.since=millis();}
        snprintf(detailPath,sizeof(detailPath),"/v1/pixovue/scenes/gallery?artwork=%s&detail=1&translate=%u&ai=%u",
                 detailId,unsigned(config.translateJapanese),unsigned(config.aiDescription));
        detailResult=galleryGet(detailPath,body,32768,miruba::transport::ContentMode::Json);
        if(detailResult.error==miruba::FetchError::Deferred)return true;
        ++galleryFetches_;detailLegacyFallback=true;
      }
      if(detailResult.status==401||detailResult.status==403)ambientAuthBlocked_=true;
      if(detailV2&&!masterpiecesSelected&&detailResult.length<=32768&&galleryDetailV2Route_.observe(detailResult.status,
          detailResult.error==miruba::FetchError::None&&!galleryRequestCancel_.load(),
          std::string_view(reinterpret_cast<const char*>(body),detailResult.length),millis())){
        detailRetryAt=millis();
        return true;
      }
      auto detailCandidate=disasterStorage<GalleryData>();
      if(detailResult.status==200&&detailResult.error==miruba::FetchError::None&&detailCandidate&&decodeGallery(body,detailResult.length,*detailCandidate,detailWikimedia&&!detailLegacyFallback)&&
         detailCandidate->count==1&&!strcmp(detailCandidate->artworks[0].id,detailId)){
        takeMutex(lock_,portMAX_DELAY);const auto* visible=gallery::selected(galleryPublished_.get(),galleryIndex_);
        if(!strcmp(galleryDetailRequestId_,detailId)&&visible&&!strcmp(visible->id,detailId)){galleryDetailData_=detailCandidate;galleryDetailLoaded_=true;galleryDetailRequestId_[0]='\0';++galleryRevision_;++shared_.revision;}
        giveMutex(lock_);failures=0;detailFailures=0;detailRetryAt=0;
      }else if(galleryRequestCancel_.load()){detailRetryAt=millis()+1000;}
      else{waitAfterFailure(detailResult.retryAfter);++galleryFailures_;detailFailures=std::min<uint32_t>(detailFailures+1,8);detailRetryAt=millis()+std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(detailFailures,4));}
      return true;
    }
    bool metadataFetched=false;
    if(metadataDue){
      constexpr size_t apiPathCapacity=257; // API transport accepts 256 path bytes plus the terminator.
      char providers[96]{},path[512]{},legacyPath[apiPathCapacity]{},skip[153]{};
      galleryProviderQuery(requestProviders,providers,sizeof(providers));
      if(!providers[0])return false;
      const bool artworkRequested=browseId[0]||pinnedId[0];
      const bool masterpiecesActive=masterpiecesSelected&&!artworkRequested;
      char legacyBase[257]{};
      if(browseId[0])snprintf(legacyBase,sizeof(legacyBase),"/v1/pixovue/scenes/gallery?artwork=%s&translate=%u&ai=%u",browseId,unsigned(config.translateJapanese),unsigned(config.aiDescription));
      else if(pinnedId[0])snprintf(legacyBase,sizeof(legacyBase),"/v1/pixovue/scenes/gallery?artwork=%s&translate=%u&ai=%u",
          pinnedId,unsigned(config.translateJapanese),unsigned(config.aiDescription));
      else snprintf(legacyBase,sizeof(legacyBase),"/v1/pixovue/scenes/gallery?theme=%s&providers=%s&translate=%u&ai=%u",
          galleryThemeQuery(masterpiecesActive?GalleryTheme::FineArt:config.theme),providers,
          unsigned(config.translateJapanese),unsigned(config.aiDescription));
      if(!artworkRequested&&requestExhibition[0]&&std::strlen(legacyBase)+std::strlen(requestExhibition)+13<sizeof(legacyBase)){
        strlcat(legacyBase,"&exhibition=",sizeof(legacyBase));strlcat(legacyBase,requestExhibition,sizeof(legacyBase));
      }
      strlcpy(legacyPath,legacyBase,sizeof(legacyPath));
      const bool requestedV2=masterpiecesSelected||galleryV2Route_.useV2(millis());
      if(requestedV2){
        strlcpy(path,legacyBase,sizeof(path));path[2]='2';
        strlcat(path,"&caps=masterpieces-v1",sizeof(path));
        if(galleryWikimediaAllowed(requestProviders,masterpiecesActive,artworkRequested)){
          if(artworkRequested){strlcat(path,"&providers=",sizeof(path));strlcat(path,providers,sizeof(path));}
          strlcat(path,"&wikimedia=1",sizeof(path));
        }
      }else strlcpy(path,legacyBase,sizeof(path));
      const bool requestWikimedia=requestedV2&&std::strstr(path,"&wikimedia=1")!=nullptr;
      if(!browseId[0]&&!pinnedId[0]&&requestedV2){
        const size_t skipCapacity=std::min(sizeof(skip),gallerySkipCapacity(std::strlen(path),apiPathCapacity));
        takeMutex(lock_,portMAX_DELAY);
        galleryBuildSkip(skip,skipCapacity,galleryLibrary_,prioritizeUnseen?galleryPublished_.get():nullptr,uint32_t(time(nullptr)));
        giveMutex(lock_);
        if(skip[0]){
          strlcat(path,"&skip=",sizeof(path));strlcat(path,skip,sizeof(path));
        }
      }
      const auto catalogGet=[&](const char* requestPath,miruba::transport::ContentMode mode){
        const auto response=galleryGet(requestPath,body,32768,mode);
        if(response.error!=miruba::FetchError::Deferred){
          galleryCatalogDecoded_=false;
          galleryCatalogHttp_=response.status;
          galleryCatalogError_=response.error;
        }
        return response;
      };
      auto result=catalogGet(path,
          requestedV2?miruba::transport::ContentMode::HomeJson:miruba::transport::ContentMode::Json);
      if(result.error==miruba::FetchError::Deferred)return false;
      ++galleryFetches_;
      bool legacyFallback=false;
      if(requestedV2&&!masterpiecesSelected&&result.status==404&&result.error==miruba::FetchError::None&&result.length<=32768&&
         std::string_view(reinterpret_cast<const char*>(body),result.length)==R"({"error":"not_found"})"&&
         galleryV2Route_.observe(result.status,true,std::string_view(reinterpret_cast<const char*>(body),result.length),millis())){
        result=catalogGet(legacyPath,miruba::transport::ContentMode::Json);
        if(result.error==miruba::FetchError::Deferred)return true;
        ++galleryFetches_;
        legacyFallback=true;
        // Legacy v1 never receives the negotiated Commons extension.
      }else if(requestedV2&&!masterpiecesSelected&&result.status==400&&result.error==miruba::FetchError::None&&result.length<=32768&&
          std::string_view(reinterpret_cast<const char*>(body),result.length)==R"({"error":"bad_query"})"){
        galleryV2Route_.legacy=true;galleryV2Route_.since=millis();
        result=catalogGet(legacyPath,miruba::transport::ContentMode::Json);
        if(result.error==miruba::FetchError::Deferred)return true;
        ++galleryFetches_;
        legacyFallback=true;
      }
      if(result.status==401||result.status==403)ambientAuthBlocked_=true;
      if(galleryRequestCancel_.load())return true;
      metadataAttempted=true;
      auto candidate=disasterStorage<GalleryData>();
      const bool allowWikimedia=requestedV2&&!legacyFallback&&result.status==200&&result.error==miruba::FetchError::None&&requestWikimedia;
      if(result.status!=200||result.error!=miruba::FetchError::None||!candidate||!decodeGallery(body,result.length,*candidate,allowWikimedia)){
        waitAfterFailure(result.retryAfter);
        ++galleryFailures_;failures=std::min<uint32_t>(failures+1,8);return true;
      }
      galleryCatalogDecoded_=true;
      takeMutex(lock_,portMAX_DELAY);
      if(ambientGeneration_.load()!=generation||gallerySettingsRevision_.load()!=settingsRevision||
         !(ambientEnabledMask_.load()&bit)){
        giveMutex(lock_);return true;
      }
      // The exhibition menu only needs verified metadata. The artwork batch is published with its image.
      galleryExhibitionCatalog_=candidate;
      ++galleryRevision_;
      ++shared_.revision;
      giveMutex(lock_);
      if(!candidate->count){
        emptyCatalog=true;
        return true;
      }
      char priorId[97]{};const auto* old=gallery::selected(current.get(),selectedIndex);if(old)strlcpy(priorId,old->id,sizeof(priorId));
      size_t nextIndex=0;bool selectedValid=false;const uint32_t nowSeconds=static_cast<uint32_t>(time(nullptr));
      takeMutex(lock_,portMAX_DELAY);
      const char* requestedId=browseId[0]?browseId:pinnedId;
      const auto candidateAvailable=[&](const GalleryArtwork& item) {
        return !galleryIsHidden(galleryLibrary_,item.id)&&
            !galleryTransientImageUnavailable(galleryFailedImages_,item.imageId,nowSeconds);
      };
      if(requestedId[0])for(size_t i=0;i<candidate->count;++i)if(!strcmp(candidate->artworks[i].id,requestedId)&&!galleryIsHidden(galleryLibrary_,requestedId)){nextIndex=i;selectedValid=true;break;}
      size_t unseenIndex=candidate->count;
      if(!selectedValid)for(size_t i=0;i<candidate->count;++i)if(candidateAvailable(candidate->artworks[i])&&!galleryWasRecentlyShown(galleryLibrary_,candidate->artworks[i].id,nowSeconds)){unseenIndex=i;break;}
      if(!selectedValid&&priorId[0]&&(!prioritizeUnseen||unseenIndex==candidate->count)){
        for(size_t i=0;i<candidate->count;++i)if(candidateAvailable(candidate->artworks[i])&&!strcmp(candidate->artworks[i].id,priorId)){nextIndex=i;selectedValid=true;break;}
      }
      if(!selectedValid&&unseenIndex<candidate->count){nextIndex=unseenIndex;selectedValid=true;}
      if(!selectedValid)for(size_t i=0;i<candidate->count;++i)if(candidateAvailable(candidate->artworks[i])){nextIndex=i;selectedValid=true;break;}
      giveMutex(lock_);
      if(!selectedValid){emptyCatalog=true;return true;}
      takeMutex(lock_,portMAX_DELAY);
      if(ambientGeneration_.load()!=generation||gallerySettingsRevision_.load()!=settingsRevision||
         !(ambientEnabledMask_.load()&bit)){
        giveMutex(lock_);return true;
      }
      const auto& selected=candidate->artworks[nextIndex];
      if(!prioritizeUnseen||strcmp(priorId,selected.id))galleryArtworkNextAt_=millis()+config.artworkIntervalSeconds*1000u;
      if(galleryNextImage_.pixels&&!strcmp(galleryNextImage_.id,selected.imageId))std::swap(galleryImage_,galleryNextImage_);
      if(galleryImage_.pixels&&!strcmp(galleryImage_.id,selected.imageId)){
        publishGallerySelectionLocked(candidate,nextIndex);
      }else{
        galleryPendingData_=candidate;galleryPendingIndex_=nextIndex;galleryHasPendingSelection_=true;
      }
      giveMutex(lock_);failures=0;
      current=candidate;selectedIndex=nextIndex;
      metadataFetched=true;
    }
    const auto* artwork=gallery::selected(current.get(),selectedIndex);
    if(!artwork||(imageRetryAt&&static_cast<int32_t>(millis()-imageRetryAt)<0))return metadataFetched;
    if(galleryRequestCancel_.load())return metadataFetched;
    const auto stillEnabledLocked=[&]() {
      return ambientGeneration_.load()==generation&&gallerySettingsRevision_.load()==settingsRevision&&
          (ambientEnabledMask_.load()&bit);
    };
    const auto selectionStillCurrentLocked=[&]() {
      return stillEnabledLocked()&&(galleryPendingData_?galleryPendingData_:galleryPublished_)==current&&
          (galleryHasPendingSelection_?galleryPendingIndex_:galleryIndex_)==selectedIndex;
    };
    const auto imageFailed=[&](const char* imageId,uint32_t retryAfter=0) {
      if(galleryRequestCancel_.load()||ambientAuthBlocked_)return true;
      if(!localOnly)waitAfterFailure(retryAfter);
      ++galleryFailures_;
      bool skip=false;
      if(!pinnedId[0]&&!browseId[0]&&!favoritesOnly&&!browsingHistory){
        takeMutex(lock_,portMAX_DELAY);
        if(selectionStillCurrentLocked()){
          skip=galleryRecordTransientImageFailure(galleryFailedImages_,imageId,static_cast<uint32_t>(time(nullptr)));
          if(skip){
            const bool awaitingImage=galleryHasPendingSelection_||!galleryImage_.pixels;
            if(galleryHasPendingSelection_){
              galleryPendingData_.reset();
              galleryHasPendingSelection_=false;
              if(!galleryPublished_){galleryPublished_=current;galleryIndex_=selectedIndex;++galleryRevision_;++shared_.revision;}
            }
            if(awaitingImage)galleryArtworkNextAt_=millis()+2000u;
          }
        }
        giveMutex(lock_);
      }
      if(skip){imageRetryAt=0;imageFailures=0;}
      else{
        imageFailures=std::min<uint32_t>(imageFailures+1,6);
        imageRetryAt=millis()+std::min<uint32_t>(300000,5000u<<imageFailures);
      }
      return true;
    };
    gallery::Compressed jpeg{};
    const GalleryArtwork* target=artwork;
    bool prefetch=false;
    takeMutex(lock_,portMAX_DELAY);
    if(!selectionStillCurrentLocked()){
      giveMutex(lock_);return metadataFetched;
    }
    if(galleryImage_.pixels&&!strcmp(galleryImage_.id,artwork->imageId)){
      if(galleryHasPendingSelection_)publishGallerySelectionLocked(current,selectedIndex);
      target=localOnly||!galleryNetworkAllowed(true)?nullptr:galleryNextArtworkLocked(*current,selectedIndex);
      prefetch=true;
    }
    if(!target||(prefetch&&((galleryNextImage_.pixels&&!strcmp(galleryNextImage_.id,target->imageId))||
                           (galleryNextJpeg_.bytes&&!strcmp(galleryNextJpeg_.id,target->imageId))))){
      giveMutex(lock_);return metadataFetched;
    }
    if(galleryNextJpeg_.bytes&&!strcmp(galleryNextJpeg_.id,target->imageId))jpeg=galleryNextJpeg_;
    if(!jpeg.bytes&&(localOnly||!galleryNetworkAllowed(prefetch))){giveMutex(lock_);return metadataFetched;}
    // Release an unrelated spare before allocating a replacement. The visible frame stays available.
    galleryNextImage_={};
    galleryNextJpeg_={};
    giveMutex(lock_);
    if(!jpeg.bytes){
      auto* buffer=static_cast<uint8_t*>(heap_caps_aligned_alloc(16,miruba::transport::maxGalleryImageBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
      if(!buffer)return imageFailed(target->imageId);
      char path[112]{};
      snprintf(path,sizeof(path),"/v1/pixovue/gallery/assets/%s.jpg",target->imageId);
      const auto fetched=galleryGet(path,buffer,miruba::transport::maxGalleryImageBytes,
                                    miruba::transport::ContentMode::GalleryJpeg,prefetch);
      if(fetched.error==miruba::FetchError::Deferred){heap_caps_free(buffer);return metadataFetched;}
      galleryImageHttp_=fetched.status;
      galleryImageError_=fetched.error;
      ++galleryFetches_;
      if(fetched.status==401||fetched.status==403)ambientAuthBlocked_=true;
      if(fetched.status!=200||fetched.error!=miruba::FetchError::None){heap_caps_free(buffer);return imageFailed(target->imageId,fetched.retryAfter);}
      jpeg.bytes=std::shared_ptr<const uint8_t>(buffer,[](const uint8_t* value){heap_caps_free(const_cast<uint8_t*>(value));});
      jpeg.size=fetched.length;
      strlcpy(jpeg.id,target->imageId,sizeof(jpeg.id));
    }
    gallery::Image decoded{};
    bool deferred=false;
    const bool decodedOk=decodeGalleryImage(jpeg.bytes.get(),jpeg.size,*target,decoded,prefetch,deferred);
    const bool cancelled=galleryRequestCancel_.load();
    if(!decodedOk&&!deferred&&!cancelled)return imageFailed(target->imageId);
    if(decodedOk)++galleryImageDecodes_;
    takeMutex(lock_,portMAX_DELAY);
    const auto* pending=prefetch&&stillEnabledLocked()&&!galleryPendingData_&&galleryHasPendingSelection_&&
        galleryPublished_==current&&galleryIndex_==selectedIndex?gallery::selected(current.get(),galleryPendingIndex_):nullptr;
    const bool selectedWhileWarming=pending&&!strcmp(pending->imageId,target->imageId);
    if(selectionStillCurrentLocked()||selectedWhileWarming){
      if(cancelled||deferred){
        galleryNextJpeg_=std::move(jpeg);
      }else if(prefetch&&!selectedWhileWarming){
        galleryNextImage_=std::move(decoded);
      }else{
        galleryImage_=std::move(decoded);
        publishGallerySelectionLocked(current,selectedWhileWarming?galleryPendingIndex_:selectedIndex);
      }
    }
    if(decodedOk)galleryClearTransientImageFailure(galleryFailedImages_,target->imageId);
    giveMutex(lock_);
    if(cancelled)return true;
    if(deferred&&!prefetch)return imageFailed(target->imageId);
    imageRetryAt=0;imageFailures=0;return true;
  }
  bool dailyRequestPath(unsigned dailyIndex,char* output,size_t capacity){
    if(!output||!capacity)return false;
    DailyMonitorSettings daily{};unsigned selectedProduct=0;char series[97]{};
    takeMutex(lock_,portMAX_DELAY);
    daily=settings_.daily;
    selectedProduct=std::min<unsigned>(3,dailyFuelUi_.product);
    strlcpy(series,costHistoryId_,sizeof(series));
    giveMutex(lock_);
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
    if(dailyIndex==2){
      if(series[0]){std::string encoded;constexpr char hex[]="0123456789ABCDEF";for(const unsigned char byte:std::string(series)){
          if((byte>='a'&&byte<='z')||(byte>='A'&&byte<='Z')||(byte>='0'&&byte<='9')||byte=='-'||byte=='_'||byte=='.'||byte=='~'||byte==':')encoded.push_back(static_cast<char>(byte));
          else{encoded.push_back('%');encoded.push_back(hex[byte>>4]);encoded.push_back(hex[byte&15]);}}
        snprintf(output,capacity,"/v1/pixovue/scenes/cost_of_living?seriesId=%s",encoded.c_str());}
      else strlcpy(output,"/v1/pixovue/scenes/cost_of_living",capacity);
      return true;}
    strlcpy(output,"/v1/pixovue/scenes/outdoor_conditions",capacity);return true;
  }
  bool persistDailySettings(const DailyMonitorSettings& before){
    Settings snapshot{};takeMutex(lock_,portMAX_DELAY);snapshot=settings_;giveMutex(lock_);
    if(settingsStore_.save(snapshot))return true;
    takeMutex(lock_,portMAX_DELAY);settings_.daily=before;giveMutex(lock_);return false;
  }
  void markGalleryLibraryDirtyLocked(){++galleryLibraryRevision_;galleryLibraryDirty_=true;galleryLibraryRetryAt_=millis();}
  bool flushGalleryLibrary(){
    const uint32_t now=millis();
    takeMutex(lock_,portMAX_DELAY);
    const bool due=galleryLibraryDirty_&&static_cast<int32_t>(now-galleryLibraryRetryAt_)>=0;
    const uint32_t revision=galleryLibraryRevision_;
    giveMutex(lock_);
    if(!due)return false;
    auto* snapshot=static_cast<GalleryLibraryState*>(heap_caps_malloc(sizeof(GalleryLibraryState),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!snapshot)return false;
    takeMutex(lock_,portMAX_DELAY);
    if(!galleryLibraryDirty_||galleryLibraryRevision_!=revision){giveMutex(lock_);heap_caps_free(snapshot);return false;}
    *snapshot=galleryLibrary_;giveMutex(lock_);
    const bool saved=galleryLibraryStore_.save(*snapshot);heap_caps_free(snapshot);
    takeMutex(lock_,portMAX_DELAY);
    if(saved&&galleryLibraryRevision_==revision)galleryLibraryDirty_=false;
    else if(!saved)galleryLibraryRetryAt_=millis()+30000;
    else galleryLibraryRetryAt_=millis();
    giveMutex(lock_);return saved;
  }
  bool pollSpaceWeatherAlerts(const AmbientEndpoint& endpoint,uint8_t* body,uint32_t& next,
                              uint32_t& failures,bool& baseline,bool& recovering,uint32_t notBefore,
                              uint32_t generation,uint32_t configRevision,miruba::EntityTag& etag){
    const uint32_t tick=millis();
    SpaceWeatherAlertSettings config{};
    takeMutex(lock_,portMAX_DELAY);config=settings_.spaceWeatherAlerts;giveMutex(lock_);
    if(!config.pollingEnabled||!endpoint.configured())return false;
    if(static_cast<int32_t>(tick-next)<0||static_cast<int32_t>(tick-notBefore)<0)return false;
    if(!trusted_||(!config.nightPolling&&night_)||!cellular::disaster()||ambientAuthBlocked_||otaBusy_||eewApiPriority_)return false;
    miruba::EntityTag received{};
    const auto response=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/space-weather/alerts",HTTP_METHOD_GET,body,
                                spacealert::kMaxResponseBytes,12000,miruba::transport::ContentMode::Json,nullptr,false,
                                &galleryRequestCancel_,{&etag,&received});
    if(response.error==miruba::FetchError::Deferred || ambientGeneration_!=generation||spaceAlertConfigRevision_!=configRevision)return true;
    spaceAlertsHttp_=response.status;spaceAlertsLastFetchAt_=static_cast<uint32_t>(time(nullptr));
    if(response.status==401||response.status==403)ambientAuthBlocked_=true;
    if(response.status==304&&response.error==miruba::FetchError::None){
      next=millis()+30000;
      return true;
    }
    const auto fresh=response.status==200&&response.error==miruba::FetchError::None?disasterStorage<spacealert::Snapshot>():nullptr;
    const int64_t epoch=static_cast<int64_t>(time(nullptr));
    std::shared_ptr<const spacealert::Snapshot> previous;
    takeMutex(lock_,portMAX_DELAY);previous=spaceAlertsPublished_;giveMutex(lock_);
    const bool decoded=fresh&&epoch>0&&spacealert::decodeSpaceAlerts(body,response.length,epoch,*fresh)&&fresh->snapshotAt<=epoch+60;
    const bool rolledBack=decoded&&previous&&fresh->coverage!=spacealert::Coverage::Disabled&&
        fresh->revision<previous->revision;
    const bool ok=decoded&&!rolledBack;
    spaceAlertsDecoded_=ok;
    if(ok){
      const bool sequential=previous&&fresh->revision>previous->revision&&fresh->revision-previous->revision==1;
      const bool silent=!baseline||recovering||!sequential||!trusted_||spaceAlertHigherPriority_;
      if(previous&&std::any_of(fresh->recent,fresh->recent+fresh->recentCount,[&](const auto& event){
        if(event.lifecycle!=spacealert::Lifecycle::Canceled&&event.lifecycle!=spacealert::Lifecycle::Ended&&
           event.lifecycle!=spacealert::Lifecycle::Expired)return false;
        return std::any_of(previous->active,previous->active+previous->activeCount,[&](const auto& active){
          return !strcmp(active.id,event.id)||(active.correlationId[0]&&!strcmp(active.correlationId,event.correlationId));
        });
      }))cancelSpaceAlertCues();
      baseline=true;recovering=false;
      auto newEvent=[&](const spacealert::Event& event){
        if(!spacealert::notificationEligible(*fresh,event,epoch))return int64_t{0};
        const int64_t reference=event.origin==spacealert::Origin::Official?event.issuedAt:event.evidenceAt;
        if(reference<=0||epoch<reference||epoch-reference>=120)return int64_t{0};
        for(size_t i=0;i<previous->activeCount;++i){
          const auto& old=previous->active[i];
          if(!strcmp(old.id,event.id)&&old.notificationEligibleUntil>0&&event.level<=old.level&&
             event.lifecycle==old.lifecycle&&event.kind==old.kind)return int64_t{0};
        }
        return std::min<int64_t>(event.notificationEligibleUntil,reference+120);
      };
      if(!silent&&config.visualInterruptEnabled){
        for(size_t i=0;i<fresh->activeCount;++i){const auto& event=fresh->active[i];
          const auto expiry=newEvent(event);
          if(expiry<=epoch)continue;
          takeMutex(lock_,portMAX_DELAY);spaceAlertsVisualEvent_=event;spaceAlertsVisualExpiresAt_=static_cast<uint32_t>(expiry);spaceAlertsVisualPending_=true;spaceAlertsVisualShown_=false;spaceAlertsVisualShownAt_=0;giveMutex(lock_);break;
        }
      }
      if(!silent&&config.soundEnabled){
        const uint8_t volume=night_?config.nightVolumePct:config.soundVolumePct;
        if(volume){for(size_t i=0;i<fresh->activeCount;++i){const auto& event=fresh->active[i];
          if(event.level<3)continue;
          const auto expiry=newEvent(event);
          if(expiry<=epoch)continue;
          const char* family=(!strcmp(event.family,"radio")||!strcmp(event.family,"flare"))?"flare":event.family;
          const char* episode=event.correlationId[0]?event.correlationId:event.id;
          queueSpaceAlertCue(family,episode,event.level,static_cast<uint32_t>(expiry),volume);
        }}
      }
      takeMutex(lock_,portMAX_DELAY);
      if(spaceAlertsVisualPending_&&!std::any_of(fresh->active,fresh->active+fresh->activeCount,[&](const auto& event){
        return !strcmp(spaceAlertsVisualEvent_.id,event.id)&&event.level>=spaceAlertsVisualEvent_.level&&
            spacealert::notificationEligible(*fresh,event,epoch);
      }))spaceAlertsVisualPending_=spaceAlertsVisualShown_=false;
      spaceAlertsPublished_=fresh;++spaceAlertsRevision_;
      giveMutex(lock_);
      etag=received;failures=0;recovering=false;next=millis()+30000;spaceAlertsFailures_=0;
    }else{
      etag.fill('\0');cancelSpaceAlertCues();recovering=true;failures=std::min<uint32_t>(failures+1,4);spaceAlertsFailures_=failures;
      takeMutex(lock_,portMAX_DELAY);
      spaceAlertsVisualPending_=spaceAlertsVisualShown_=false;
      ++spaceAlertsRevision_;
      giveMutex(lock_);
      next=millis()+std::min<uint32_t>(300000,30000u<<std::min<uint32_t>(failures-1,3));
    }
    return true;
  }
#if defined(PIXOVUE_DIAGNOSTIC_UPLOAD)
  // Only the ambient task writes retry state. No new TLS task or credential.
  uint32_t uploadGeneration_=0, nextUpload_=0, onlineSince_=0;
  uint8_t uploadFailures_=0;
  bool uploadBlocked_=false;
  bool uploadDeferred() const {
    return galleryRequestCancel_.load() || otaBusy_ || otaAction_.load()!=OtaAction::None ||
        eewApiPriority_ || spaceAlertHigherPriority_ || criticalBytes_.load() ||
        (eewEnabled_ && (!eewConnected_ || seismicGap_ || eewGap_));
  }
  void serviceCrashUpload(const AmbientEndpoint& endpoint,uint32_t generation) {
    using namespace ::d1001::crash_upload;
    const auto now=millis();
    if (generation!=uploadGeneration_) {
      uploadGeneration_=generation;
      uploadBlocked_=false;
      onlineSince_=nextUpload_=uploadFailures_=0;
    }
    if (uploadBlocked_ || (nextUpload_ && !due(now,nextUpload_))) return;
    if (!trusted_ || ambientAuthBlocked_ || uploadDeferred() || !cellular::wifiOnly()) {
      onlineSince_=0;
      return;
    }
    if (!onlineSince_) onlineSince_=now;
    if (esp_timer_get_time()<120000000 || now-onlineSince_<30000) return;
    nextUpload_=now+30000;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<24576 ||
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<49152 ||
        heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<4194304 || !endpoint.configured()) return;
    std::unique_ptr<char,decltype(&heap_caps_free)> json(static_cast<char*>(
        heap_caps_malloc(maxRequestBytes+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)),heap_caps_free);
    char id[48]{};
    const size_t bytes=json?resetDiagnostics_.peekJson(json.get(),maxRequestBytes+1,id,sizeof id):0;
    if (!bytes || !apiMutex_ || takeMutex(apiMutex_,0)!=pdTRUE) return;
    Attempt attempt;
    {
      ApiLease lease(*this);
      if (uploadDeferred() || generation!=ambientGeneration_) return;
      attempt=post(endpoint.transportConfig(),json.get(),bytes,id,&galleryRequestCancel_,5000);
    }
    if (generation!=ambientGeneration_ || uploadDeferred()) return;
    if (attempt.result==Result::Acked && resetDiagnostics_.ack(id)) {
      uploadFailures_=0;
    } else if (attempt.result==Result::AuthBlocked || attempt.result==Result::Disabled) {
      uploadBlocked_=true;
    } else {
      const auto seconds=retryDelaySeconds(uploadFailures_,attempt.retryAfterSeconds,esp_random());
      nextUpload_=millis()+std::min<uint32_t>(seconds,2147483u)*1000u;
      if (uploadFailures_<10) ++uploadFailures_;
    }
  }
#endif
  bool pollNewsPart(const AmbientEndpoint& endpoint,uint8_t* body,uint32_t generation,
                    uint32_t& notBefore) {
    constexpr uint32_t bit=1u<<static_cast<unsigned>(SceneId::News);
    if(!(ambientEnabledMask_.load()&bit)||!cellular::can(cellular::RequestClass::News))return false;
    news_reader::Request request;
    const uint32_t permission=homePermissionGeneration_.load();
    takeMutex(lock_,portMAX_DELAY);
    const bool pending=newsReader_.request(request);
    giveMutex(lock_);
    if(!pending)return false;
    auto result=fetchApiGated(endpoint.transportConfig(),request.path,HTTP_METHOD_GET,body,32768,20000,
        miruba::transport::ContentMode::Json,nullptr,false,nullptr,{},generation,bit,permission);
    if(result.status==429)notBefore=millis()+std::max<uint32_t>(30000,result.retryAfter*1000u);
    std::unique_ptr<ambient::News> reply;
    if(result.status==200&&result.error==miruba::FetchError::None){
      reply.reset(new(std::nothrow) ambient::News{});
      if(reply&&(!ambient::decode(body,result.length,time(nullptr),*reply)||reply->itemCount!=1))reply.reset();
    }
    takeMutex(lock_,portMAX_DELAY);
    if(generation==ambientGeneration_.load()&&permission==homePermissionGeneration_.load()&&
       (ambientEnabledMask_.load()&bit)){
      if(result.status==401||result.status==403){
        ambientAuthBlocked_=true;
        clearHomeSourcesLocked();
        newsReader_.clear();
        ++shared_.revision;
      }else if(!ambientAuthBlocked_&&newsReader_.receive(request,reply?&reply->items[0]:nullptr,
                    result.status==404||result.status==410)){
        ++shared_.revision;
      }
    }
    giveMutex(lock_);
    return true;
  }
  void ambientNetwork() {
    PX_DIAG(wdt::attach(resetdiag::TaskId::ambient));
    auto* body = static_cast<uint8_t*>(heap_caps_malloc(32768, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!body) return;
    constexpr uint32_t masks[] = {1u << static_cast<unsigned>(SceneId::Indoor), 1u << static_cast<unsigned>(SceneId::News),
                                  1u << static_cast<unsigned>(SceneId::Journey), 1u << static_cast<unsigned>(SceneId::Astronomy),
                                  1u << static_cast<unsigned>(SceneId::Cost),
                                  home::weatherMask,
                                  1u << static_cast<unsigned>(SceneId::Traffic),
                                  (1u << static_cast<unsigned>(SceneId::Earth)) | (1u << static_cast<unsigned>(SceneId::Satellite)),
                                  1u << static_cast<unsigned>(SceneId::AirQuality),
                                  1u << static_cast<unsigned>(SceneId::SpaceWeather),
                                  1u << static_cast<unsigned>(SceneId::Transit),
                                  1u << static_cast<unsigned>(SceneId::FuelPrices),
                                  1u << static_cast<unsigned>(SceneId::CostOfLiving),
                                  1u << static_cast<unsigned>(SceneId::OutdoorConditions),
                                  1u << static_cast<unsigned>(SceneId::MyInfra),
                                  1u << static_cast<unsigned>(SceneId::Journey)};
    constexpr const char* paths[] = {"/v1/pixovue/scenes/indoor", news_reader::feedPath,
                                    "/v1/pixovue/scenes/journey", "/v1/pixovue/scenes/astronomy", "/v1/pixovue/scenes/cost",
                                    "/v1/pixovue/scenes/weather", "/v1/pixovue/traffic/nearby",
                                    "/v1/pixovue/scenes/earth", "/v1/pixovue/scenes/air_quality",
                                    "/v1/pixovue/scenes/space_weather", "/v1/pixovue/scenes/transit",
                                    "/v1/pixovue/scenes/fuel_prices", "/v1/pixovue/scenes/cost_of_living",
                                    "/v1/pixovue/scenes/outdoor_conditions",
                                    "/v2/pixovue/scenes/my_infra", "/v2/pixovue/scenes/journey_elevation"};
    constexpr uint32_t intervals[] = {300000, 900000, 300000, 900000, 300000, 1800000, 1800000,
                                      1800000, 1800000, 300000, 900000,
                                      600000, 86400000, 1800000, 300000, 300000};
    constexpr unsigned count = sizeof(masks) / sizeof(masks[0]);
    constexpr unsigned weatherIndex = 5, trafficIndex = 6, outdoorIndex = 13;
    static_assert(std::size(paths)==count && std::size(intervals)==count);
    static_assert(intervals[outdoorIndex]==intervals[weatherIndex] && intervals[trafficIndex]==1800000);
    std::array<home::ApiRoute,5> homeRoutes{};
    home::UnavailableRetry weatherRetry{}, outdoorRetry{};
    constexpr unsigned journeyIndex=2,costIndex=4,ownIndex=14,elevationIndex=15;
    bool lastExtras=false;
    uint32_t generation = 0, previousMask = 0, notBefore = 0, next[count]{}, failures[count]{}, mapAt = 0, mapFailures = 0;
    uint32_t lastDailyQueryRevision=0;
    uint32_t earthImageAt = 0, earthImageFailures = 0;
    uint32_t infraNext=0,infraFailures=0,infraReadySince=0,infraLogoAt=0;
    uint32_t internetHealthNext=0,internetHealthFailures=0,internetHealthReadySince=0;
    uint32_t galleryMetadataNext=0,galleryMetadataLastAttempt=0,galleryFailures=0,lastGallerySettingsRevision=0,galleryDetailRetryAt=0,galleryDetailFailures=0;
    bool galleryMetadataAttempted=false,galleryRefillRequested=false;
    uint32_t galleryRefillRequestedAt=0;
    constexpr uint32_t galleryRefillQueueMillis=2000;
    uint32_t galleryImageRetryAt=0,galleryImageFailures=0;
    uint32_t spaceAlertNext=0,spaceAlertFailures=0,lastSpaceAlertConfig=spaceAlertConfigRevision_;
    miruba::EntityTag spaceAlertTag{};
    bool spaceAlertBaseline=false,spaceAlertRecovering=false,spaceAlertWasConnected=false;
    AmbientEndpoint endpoint{};
    for (;;) {
      PX_DIAG(wdt::stage(resetdiag::TaskId::ambient,20));
      const uint32_t now = millis(), mask = ambientEnabledMask_.load();
      processOtaRequest();
      if (ambientGeneration_ != generation) {
        takeMutex(lock_, portMAX_DELAY);
        endpoint = ambientEndpoint_;
        generation = ambientGeneration_;
        lastDailyQueryRevision=dailyQueryRevision_.load();
        homeRoutes = {};
        weatherRetry = {};
        outdoorRetry = {};
        galleryV2Route_ = {};
        galleryDetailV2Route_ = {};
        galleryCatalogHttp_=0;galleryImageHttp_=0;
        galleryCatalogError_=miruba::FetchError::None;galleryImageError_=miruba::FetchError::None;
        galleryCatalogDecoded_=false;
        internetHealthPublished_.reset();internetHealthDetail_.reset();internetHealthDetailRetryAt_=0;internetHealthDetailFailures_=0;++internetHealthRevision_;
        spaceAlertsPublished_.reset();++spaceAlertsRevision_;
        giveMutex(lock_);
        ambientAuthBlocked_ = false;
        notBefore = mapAt = earthImageAt = now;
        mapFailures = earthImageFailures = 0;infraNext=now;infraFailures=0;infraReadySince=0;infraLogoAt=now;
        internetHealthNext=now;internetHealthFailures=0;internetHealthReadySince=0;
        galleryMetadataNext=now;galleryRefillRequested=false;galleryRefillRequestedAt=0;galleryFailures=0;galleryImageRetryAt=0;galleryImageFailures=0;
        lastGallerySettingsRevision=gallerySettingsRevision_.load();galleryArtworkNextAt_=now;
        spaceAlertNext=now;spaceAlertRecovering=true;spaceAlertTag.fill('\0');cancelSpaceAlertCues();
        internetHealthHttp_=0;internetHealthDecoded_=false;
        for (unsigned i = 0; i < count; ++i) { next[i] = now + i * 1500; failures[i] = 0; }
      }
      for (unsigned i = 0; i < count; ++i) {
        const uint32_t bit = masks[i];
        if ((mask & bit) && !(previousMask & bit)) next[i] = now;
      }
      if(lastExtras!=journeyExtras_.load()){lastExtras=journeyExtras_;next[journeyIndex]=now;}
      const uint32_t queryRevision=dailyQueryRevision_.load();
      if(queryRevision!=lastDailyQueryRevision){for(unsigned i=10;i<14;++i)next[i]=now;lastDailyQueryRevision=queryRevision;}
      const uint32_t healthBit=1u<<static_cast<unsigned>(SceneId::InternetHealth);
      if((mask&healthBit)&&!(previousMask&healthBit)){
        internetHealthNext=now;internetHealthFailures=0;
      }
      const uint32_t satelliteBit=1u<<static_cast<unsigned>(SceneId::Satellite);
      if((mask&satelliteBit)&&!(previousMask&satelliteBit)){
        earthImageAt=next[7]=now;
        earthImageFailures=0;
      }
      previousMask = mask;
      const uint32_t gallerySettingsRevision=gallerySettingsRevision_.load();
      if(gallerySettingsRevision!=lastGallerySettingsRevision){galleryMetadataNext=now;galleryRefillRequested=false;galleryRefillRequestedAt=0;galleryFailures=0;galleryDetailRetryAt=now;galleryDetailFailures=0;galleryImageRetryAt=0;galleryImageFailures=0;galleryArtworkNextAt_=now;lastGallerySettingsRevision=gallerySettingsRevision;}
      if(galleryVisible_.load()&&(mask&(1u<<static_cast<unsigned>(SceneId::Gallery)))&&static_cast<int32_t>(now-galleryArtworkNextAt_.load())>=0){
        takeMutex(lock_,portMAX_DELAY);
        const auto* shown=gallery::selected(galleryPublished_.get(),galleryIndex_);
        if(shown&&!strcmp(shown->id,galleryDisplayedArtworkId_)&&galleryVisible_&&
           !night_&&settings_.gallery.enabled&&!galleryDetailOpen_&&!galleryLibrary_.favoritesOnly&&!galleryBrowsingHistory_&&galleryPublished_&&galleryPublished_->count&&!galleryLibrary_.pinnedArtworkId[0]&&!galleryHasPendingSelection_){
          const uint32_t nowSeconds=static_cast<uint32_t>(time(nullptr));
          const bool refillDue=galleryCatalogRefillDue(*galleryPublished_,galleryLibrary_,nowSeconds,now,
              galleryMetadataLastAttempt,galleryMetadataAttempted,60000u,&galleryFailedImages_);
          const bool canRefill=refillDue&&endpoint.configured()&&trusted_&&!ambientAuthBlocked_&&
              !galleryRequestCancel_.load()&&galleryNetworkAllowed();
          if(canRefill&&!galleryRefillRequested){
            galleryMetadataNext=now;
            galleryRefillRequested=true;
            galleryRefillRequestedAt=now;
          }
          if(canRefill&&now-galleryRefillRequestedAt<galleryRefillQueueMillis){
            galleryArtworkNextAt_=now+500;
          }else if(galleryPublished_->count>1){
            const size_t next=galleryAdjacentArtworkIndex(*galleryPublished_,galleryLibrary_,galleryIndex_,1,nowSeconds,&galleryFailedImages_);
            if(next!=galleryIndex_){selectGalleryArtworkLocked(next);galleryArtworkNextAt_=now+settings_.gallery.artworkIntervalSeconds*1000u;}
            else galleryArtworkNextAt_=now+30000u;
          }else galleryArtworkNextAt_=now+30000;
        }else{galleryArtworkNextAt_=now+30000;galleryRefillRequested=false;galleryRefillRequestedAt=0;}
        giveMutex(lock_);
      }
      const bool spaceAlertConnected=cellular::disaster();
      const uint32_t spaceAlertConfig=spaceAlertConfigRevision_;
      if(spaceAlertConfig!=lastSpaceAlertConfig||spaceAlertWasConnected!=spaceAlertConnected){
        lastSpaceAlertConfig=spaceAlertConfig;spaceAlertNext=now;spaceAlertRecovering=true;spaceAlertTag.fill('\0');
        cancelSpaceAlertCues();
      }
      spaceAlertWasConnected=spaceAlertConnected;
      bool acquired=infraPollDetail(endpoint,body);
      if(!acquired)acquired=pollSpaceWeatherAlerts(endpoint,body,spaceAlertNext,spaceAlertFailures,spaceAlertBaseline,
          spaceAlertRecovering,notBefore,generation,spaceAlertConfig,spaceAlertTag);
      const bool nightWeather=night_&&cellular::can(cellular::RequestClass::Weather)&&(mask&home::weatherMask);
      if (!acquired && endpoint.configured() && !ambientAuthBlocked_ && trusted_ &&
          (!night_||nightWeather) && cellular::light() && static_cast<int32_t>(now - notBefore) >= 0) {
        if(!night_)acquired=pollNewsPart(endpoint,body,generation,notBefore);
        for (unsigned i = 0; !acquired && i < count; ++i) {
          if(night_&&i!=weatherIndex)continue;
          const uint32_t bit = masks[i];
          if (!(mask & bit) || static_cast<int32_t>(now - next[i]) < 0) continue;
          const auto permission = homePermissionGeneration_.load();
          if(i==elevationIndex&&(!elevationEnabled_||!elevationRequested_))continue;
          acquired=true;
          char requestPath[1024]{};
          const char* path=paths[i];
          if(i>=10&&i<=outdoorIndex){
            if(!dailyRequestPath(i-10,requestPath,sizeof(requestPath)))continue;
            path=requestPath;
          }
          auto* route = i==weatherIndex ? &homeRoutes[0] : i==trafficIndex ? &homeRoutes[1] :
                        i==outdoorIndex ? &homeRoutes[2] : i==journeyIndex ? &homeRoutes[3] :
                        i==costIndex ? &homeRoutes[4] : nullptr;
          const bool useV2 = route && route->useV2(now);
          if(useV2){
            if(i==weatherIndex)path="/v2/pixovue/scenes/weather";
            if(i==trafficIndex)path="/v2/pixovue/traffic/nearby";
            if(i==outdoorIndex)path="/v2/pixovue/scenes/outdoor_conditions";
            if(i==journeyIndex)path=journeyExtras_?"/v2/pixovue/scenes/journey?extras=1":"/v2/pixovue/scenes/journey";
            if(i==costIndex)path="/v2/pixovue/scenes/cost";
          }
          if (!cellular::can(cellular::classifyRequest(path))) {acquired=false;continue;}
          const bool homeSource = route || i==0 || i==8 || i==ownIndex || i==elevationIndex;
          if(generation!=ambientGeneration_.load() || !(ambientEnabledMask_.load()&bit)) break;
          auto result = fetchApiGated(endpoint.transportConfig(), path, HTTP_METHOD_GET, body, 32768, 35000,
              (route||i>=ownIndex) ? miruba::transport::ContentMode::HomeJson : miruba::transport::ContentMode::Json,
              nullptr,false,nullptr,{},generation,homeSource ? bit : 0,permission);
          if(generation!=ambientGeneration_.load() || !(ambientEnabledMask_.load()&bit) ||
             (homeSource && permission!=homePermissionGeneration_.load())) break;
          if (i==trafficIndex && home::locationUnavailable(result.status,
              {reinterpret_cast<const char*>(body),result.length})) {
            takeMutex(lock_,portMAX_DELAY);
            if (generation==ambientGeneration_ && permission==homePermissionGeneration_) clearNearbyLocked();
            giveMutex(lock_);
          }
          if(useV2 && route->observe(result.status,result.error==miruba::FetchError::None,
                                     {reinterpret_cast<const char*>(body),result.length},now)) {
            // Yield to the emergency queues before making the one legacy request.
            next[i] = millis();
            break;
          }
          if (result.status == 401 || result.status == 403) {
            ambientAuthBlocked_ = true;
            takeMutex(lock_,portMAX_DELAY);
            if (generation==ambientGeneration_) clearHomeSourcesLocked();
            giveMutex(lock_);
          }
          if (result.status == 429 && i != trafficIndex) notBefore = millis() + std::max<uint32_t>(30000, result.retryAfter * 1000u);
          if (i == trafficIndex) { trafficIncidentsHttp_ = result.status; trafficRateLimited_ = false; }
          uint32_t interval = intervals[i];
          bool publishedUnavailable = false;
          if (result.status == 200 && result.error == miruba::FetchError::None) {
            bool ok = false;
            switch (i) {
              case 0: ok = decodeAmbient(body, result.length, &SharedData::indoor, generation, bit, permission); break;
              case 1: ok = decodeAmbient(body, result.length, &SharedData::news, generation, bit); break;
              case 2:
                ok = useV2 ? decodeService(body,result.length,generation,permission,bit,&App::journeyPublished_,home_services::decodeJourneyV2)
                           : decodeAmbient(body, result.length, &SharedData::journey, generation, bit, permission);
                if (ok) {
                  mapAt = millis();
                  takeMutex(lock_, portMAX_DELAY);
                  const auto journeyMeta = shared_.journey.meta;
                  giveMutex(lock_);
                  const int64_t epoch = time(nullptr);
                  if (journeyMeta.available && epoch > 0 && journeyMeta.expiresAt > epoch) {
                    const int64_t untilExpiry = journeyMeta.expiresAt - epoch;
                    interval = static_cast<uint32_t>(std::clamp<int64_t>(
                        untilExpiry * 1000 + 2000, 5000, interval));
                  }
                }
                break;
              case 3: ok = decodeAmbient(body, result.length, &SharedData::astronomy, generation, bit); break;
              case 4:
                ok = useV2 ? decodeService(body,result.length,generation,permission,bit,&App::costPublished_,home_services::decodeCostV2)
                           : decodeAmbient(body, result.length, &SharedData::cost, generation, bit, permission);
                if(ok&&useV2){
                  std::shared_ptr<const home_services::CostV2> snapshot;
                  takeMutex(lock_,portMAX_DELAY);snapshot=costPublished_;giveMutex(lock_);
                  const int64_t epoch=time(nullptr);
                  if(snapshot&&snapshot->base.meta.available&&epoch>0){
                    const int64_t secondsUntilExpiry=snapshot->base.meta.expiresAt-epoch;
                    interval=secondsUntilExpiry>0
                      ?static_cast<uint32_t>(std::min<int64_t>(300000,secondsUntilExpiry*1000+2000))
                      :5000u;
                  }
                }
                break;
              case ownIndex:
                ok=decodeService(body,result.length,generation,permission,bit,&App::myInfraPublished_,home_services::decodeMyInfraV2);
                break;
              case elevationIndex:
                ok=decodeService(body,result.length,generation,permission,bit,&App::elevationPublished_,home_services::decodeElevationV2);
                break;
              case weatherIndex: ok = publishWeather(body, result.length, generation, bit, useV2 ? 2 : 1,permission,publishedUnavailable); break;
              case 6: ok = decodeNearbyTraffic(body, result.length, generation, bit, interval, useV2 ? 2 : 1,permission); break;
              case 7: ok = decodeScene(body, result.length, &App::earthPublished_, generation, bit); if(ok)earthImageAt=millis(); break;
              case 8: ok = decodeScene(body, result.length, &App::airQualityPublished_, generation, bit, permission); break;
              case 9: ok = decodeScene(body, result.length, &App::spaceWeatherPublished_, generation, bit); break;
              case 10: ok = decodeDaily(body,result.length,&App::railwayPublished_,generation,bit,queryRevision); break;
              case 11: ok = decodeDaily(body,result.length,&App::fuelPricesPublished_,generation,bit,queryRevision); break;
              case 12: ok = decodeDaily(body,result.length,&App::costOfLivingPublished_,generation,bit,queryRevision); break;
              case outdoorIndex: ok = decodeDaily(body,result.length,&App::outdoorPublished_,generation,bit,queryRevision,useV2 ? 2 : 1,permission,&publishedUnavailable); break;
            }
            if (!ok) result.error = miruba::FetchError::Protocol;
          }
          if (result.status == 200 && (i == weatherIndex || i == outdoorIndex)) {
            if (result.error != miruba::FetchError::None) {
              // A malformed response cannot set a location retry or delay error recovery.
              result.retryAfter = 0;
            } else {
              auto& retry = i == weatherIndex ? weatherRetry : outdoorRetry;
              const bool hintAllowed = useV2 && publishedUnavailable &&
                  generation == ambientGeneration_.load() && permission == homePermissionGeneration_.load() &&
                  (ambientEnabledMask_.load() & bit) &&
                  (i != outdoorIndex || queryRevision == dailyQueryRevision_.load());
              interval = retry.interval(interval, result.retryAfter, hintAllowed);
            }
          }
          if(i==elevationIndex&&!elevationRequested_&&result.status==200){
            // A reply abandoned on close must not lock out the next detail
            // view for a full update interval. The Worker caches valid data.
            next[i]=millis()+5000;
            break;
          }
          const bool unsupported=i>=ownIndex&&result.status==404&&result.error==miruba::FetchError::None&&
              std::string_view(reinterpret_cast<const char*>(body),result.length)==R"({"error":"not_found"})";
          next[i] = millis() + (unsupported?home::ApiRoute::probeInterval:backoff(result, failures[i], interval));
          if (i == trafficIndex && result.status == 429) {
            trafficRetryDeadlineMs_ = next[i];
            trafficRateLimited_ = true;
          }
          break;
        }
        if (!acquired && !night_ && cellular::light() && (mask & (1u << static_cast<unsigned>(SceneId::Journey))) && !ambientAuthBlocked_ &&
            static_cast<int32_t>(millis() - mapAt) >= 0) {
          acquired=true;
          const auto delay = refreshJourneyMap(endpoint, generation, mapFailures);
          mapAt = millis() + delay;
        }
        if (!acquired && !night_ && cellular::light() && (mask & (1u << static_cast<unsigned>(SceneId::Satellite))) && !ambientAuthBlocked_ &&
            static_cast<int32_t>(millis() - earthImageAt) >= 0) {
          std::shared_ptr<const scenedata::Earth> earth;
          takeMutex(lock_, portMAX_DELAY);
          earth = earthPublished_;
          giveMutex(lock_);
          acquired = true;
          const uint32_t delay = refreshEarthImage(endpoint, generation, earth, earthImageFailures);
          earthImageAt = millis() + delay;
        }
      }
      if(!acquired){
        bool backgroundAcquired=infraPoll(endpoint,body,infraNext,infraFailures,infraReadySince);
        if(!backgroundAcquired)backgroundAcquired=internetHealthPoll(endpoint,body,internetHealthNext,internetHealthFailures,internetHealthReadySince);
        if((mask&((1u<<static_cast<unsigned>(SceneId::Infra))|(1u<<static_cast<unsigned>(SceneId::InfraWorld))))&&!urgentInfraDetail()&&endpoint.configured()&&trusted_&&!night_&&!ambientAuthBlocked_&&cellular::light()&&static_cast<int32_t>(millis()-infraLogoAt)>=0){
          if(!backgroundAcquired)downloadInfraLogo(endpoint);
          infraLogoAt=millis()+3000;
        }
        const uint32_t galleryBit=1u<<static_cast<unsigned>(SceneId::Gallery);
        bool needsImage=false,needsNext=false,detailPending=false,localImage=false;
        if(mask&galleryBit){takeMutex(lock_,portMAX_DELAY);detailPending=galleryDetailRequestId_[0]!=0;
          const auto source=galleryPendingData_?galleryPendingData_:galleryPublished_;
          const size_t sourceIndex=galleryHasPendingSelection_?galleryPendingIndex_:galleryIndex_;
          const auto* selected=gallery::selected(source.get(),sourceIndex);
          const bool imageMissing=selected&&(!galleryImage_.pixels||strcmp(galleryImage_.id,selected->imageId));
          const bool catalogMode=!galleryLibrary_.pinnedArtworkId[0]&&!galleryLibrary_.favoritesOnly&&!galleryBrowsingHistory_;
          needsImage=imageMissing&&(!catalogMode||
              !galleryTransientImageUnavailable(galleryFailedImages_,selected->imageId,static_cast<uint32_t>(time(nullptr))));
          localImage=needsImage&&galleryNextJpeg_.bytes&&!strcmp(galleryNextJpeg_.id,selected->imageId);
          if(selected&&!imageMissing&&galleryNetworkAllowed(true)){
            const auto* next=galleryNextArtworkLocked(*source,sourceIndex);
            needsNext=next&&(!galleryNextImage_.pixels||strcmp(galleryNextImage_.id,next->imageId))&&
                (!galleryNextJpeg_.bytes||strcmp(galleryNextJpeg_.id,next->imageId));
          }
          giveMutex(lock_);}
        const uint32_t galleryNow=millis();
        const bool metadataDue=static_cast<int32_t>(galleryNow-galleryMetadataNext)>=0;
        const bool imageDue=(needsImage||needsNext)&&(!galleryImageRetryAt||static_cast<int32_t>(galleryNow-galleryImageRetryAt)>=0);
        const bool networkReady=endpoint.configured()&&trusted_&&!night_&&!ambientAuthBlocked_&&galleryNetworkAllowed();
        if(!backgroundAcquired&&(mask&galleryBit)&&!galleryRequestCancel_.load()&&
           ((networkReady&&(metadataDue||imageDue||detailPending))||(localImage&&imageDue&&!night_))){
          bool emptyCatalog=false,metadataAttempted=false;
          const bool localOnly=localImage&&imageDue;
          const bool prioritizeUnseen=galleryRefillRequested&&!detailPending&&
              galleryNow-galleryRefillRequestedAt<galleryRefillQueueMillis;
          backgroundAcquired=refreshGallery(endpoint,generation,body,galleryFailures,networkReady&&metadataDue&&!localOnly,localOnly,galleryDetailRetryAt,
              galleryDetailFailures,galleryImageRetryAt,galleryImageFailures,prioritizeUnseen,emptyCatalog,metadataAttempted);
          if(metadataAttempted){galleryMetadataLastAttempt=millis();galleryMetadataAttempted=true;galleryRefillRequested=false;galleryRefillRequestedAt=0;galleryMetadataNext=millis()+(emptyCatalog?900000u:(galleryFailures?std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(galleryFailures,4)):21600000u));}
          else if(detailPending){galleryRefillRequested=false;galleryRefillRequestedAt=0;}
        }
      }
      if(!acquired)flushGalleryLibrary();
#if defined(PIXOVUE_DIAGNOSTIC_UPLOAD)
      if(!acquired)serviceCrashUpload(endpoint,generation);
#endif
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
    takeMutex(lock_,portMAX_DELAY);
    historyRequest_={};historyRequest_.detail=detail;historyRequest_.tsunami=tsunami;historyRequest_.days=historyDays_;historyRequest_.local=historyLocal_;historyRequest_.minimum=historyMinimum_;
    if(id)strlcpy(historyRequest_.id,id,sizeof(historyRequest_.id));
    if(cursor)strlcpy(historyRequest_.cursor,cursor,sizeof(historyRequest_.cursor));
    ++historyRequestId_;historyBusy_=true;historyFailed_=false;
    giveMutex(lock_);
#endif
    dirty_=true;
  }
  void resetHistoryFilter(){historyOffset_=0;historyCursorIndex_=0;historyCursors_.clear();historyCursors_.push_back("");requestHistory();}
  void openHistoryEntry(const history::Entry& entry){quakeObservationOffset_=0;selectedHistory_=entry;historyMap_=true;quakeViewportReady_=false;requestHistory(true,entry.id);}
  void publishInfraSnapshot(const std::shared_ptr<infra::Snapshot>& fresh){takeMutex(lock_,portMAX_DELAY);infraLastGood_=millis();if(infraBaseline_&&infraNotice_[0]==0){for(size_t i=0;i<(infraPublished_?infraPublished_->serviceCount:0)&&!infraNotice_[0];++i)for(size_t j=0;j<fresh->serviceCount;++j)if(!strcmp(infraPublished_->services[i].id,fresh->services[j].id)&&strcmp(infraPublished_->services[i].severity,fresh->services[j].severity)){const bool bad=!strcmp(fresh->services[j].severity,"major_outage")||!strcmp(fresh->services[j].severity,"partial_outage");const bool oldBad=!strcmp(infraPublished_->services[i].severity,"major_outage")||!strcmp(infraPublished_->services[i].severity,"partial_outage");const bool currentKnown=strcmp(fresh->services[j].observationKind,"fetch_error")&&strcmp(fresh->services[j].observationKind,"stale");const bool recovered=oldBad&&!strcmp(fresh->services[j].severity,"operational");if(currentKnown&&(bad||recovered)){snprintf(infraNotice_,sizeof(infraNotice_),"%s: %s",fresh->services[j].name,bad?"障害状態へ変化":"復旧状態へ変化");infraNoticeUntil_=millis()+(bad?20000:8000);}break;}}infraBaseline_=true;const bool changed=!infraPublished_||strcmp(infraPublished_->revision,fresh->revision)||strcmp(infraPublished_->quality,fresh->quality)||infra::worldChanged(infraPublished_.get(),*fresh);infraPublished_=fresh;if(changed)++infraRevision_;giveMutex(lock_);}
  miruba::FetchResult fetchInfraApi(const miruba::DeviceConfig& config,const char* path,esp_http_client_method_t method,
                                     uint8_t* body,size_t capacity,int timeout,miruba::transport::ContentMode contentMode=miruba::transport::ContentMode::Json){
    // Reuse the shared API mutex, OTA guard and EEW priority check. The
    // response buffer is already in PSRAM, like other ambient requests.
    const auto* cancel=contentMode==miruba::transport::ContentMode::InfraLogoPng?&galleryRequestCancel_:nullptr;
    auto response=fetchApiGated(config,path,method,body,capacity,timeout,contentMode,nullptr,false,cancel);
    if(response.error==miruba::FetchError::Deferred)return response;
    if(!response.status)++infraNoResponse_;
    infraHttp_=response.status;return response;
  }
  // Selection and request state are protected by lock_. The request counter
  // prevents late responses from a closed or superseded detail being shown.
  bool canRetryInfraDetailLocked(uint32_t now) const {
#ifdef PIXOVUE_FIXTURE
    (void)now;
    return false;
#else
    return infraSelectedId_[0] && infraDetailFailed_ && !infraDetailReady_ &&
      (!infraDetailRateLimited_ || !infraDetailRetryAt_ || static_cast<int32_t>(now-infraDetailRetryAt_)>=0);
#endif
  }
  void openInfraDetailLocked(const char* id,infra::View previous){
    strlcpy(infraSelectedId_,id,sizeof(infraSelectedId_));
    infraPreviousView_=previous;infraDetailCursor_[0]=0;infraDetailUpdateOffset_=0;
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
    takeMutex(lock_,portMAX_DELAY);
    const bool pending=infraSelectedId_[0]&&!infraDetailReady_&&
      (!infraDetailRetryAt_||static_cast<int32_t>(millis()-infraDetailRetryAt_)>=0);
    giveMutex(lock_);return pending;
  }
  bool infraPollDetail(const AmbientEndpoint& endpoint,uint8_t* body){
#ifdef PIXOVUE_FIXTURE
    (void)endpoint;(void)body;return false;
#else
    if(!endpoint.configured()||!trusted_||night_||ambientAuthBlocked_||!cellular::light())return false;
    char selected[192]{},cursor[128]{};uint32_t request=0;
    takeMutex(lock_,portMAX_DELAY);
    if(infraSelectedId_[0]&&!infraDetailReady_&&(!infraDetailRetryAt_||static_cast<int32_t>(millis()-infraDetailRetryAt_)>=0)){
      strlcpy(selected,infraSelectedId_,sizeof(selected));strlcpy(cursor,infraDetailCursor_,sizeof(cursor));request=infraDetailRequest_;
    }
    giveMutex(lock_);if(!selected[0])return false;
    char path[384];snprintf(path,sizeof(path),"/v1/pixovue/infra/events/%s%s%s",selected,cursor[0]?"?cursor=":"",cursor);
    auto result=fetchInfraApi(endpoint.transportConfig(),path,HTTP_METHOD_GET,body,32768,20000);
    if(result.error==miruba::FetchError::Deferred)return false;
    auto detail=disasterStorage<infra::Detail>();
    const bool decoded=result.status==200&&result.error==miruba::FetchError::None&&detail&&infra::decodeDetail(body,result.length,*detail)&&!strcmp(detail->event.id,selected);
    takeMutex(lock_,portMAX_DELAY);
    if(infraDetailRequest_==request){
      infraDetailRateLimited_=result.status==429;
      if(decoded){infraDetailPublished_=detail;infraDetailReady_=true;infraDetailFailed_=false;infraDetailRetryAt_=0;}
      else{infraDetailReady_=false;infraDetailFailed_=true;infraDetailRetryAt_=millis()+(result.status==429?std::max<uint32_t>(15000,result.retryAfter*1000u):result.status==0?5000:15000);}
      ++infraRevision_;
    }
    giveMutex(lock_);return true;
#endif
  }
  bool infraPoll(const AmbientEndpoint& endpoint,uint8_t* body,uint32_t& next,uint32_t& failures,uint32_t& readySince){
    const uint32_t now=millis();
    const bool connected=trusted_&&cellular::light();
    if(!connected)readySince=0;
    else if(!readySince)readySince=now;
    const bool networkSettled=readySince&&now-readySince>=15000;
    if((ambientEnabledMask_.load()&((1u<<static_cast<unsigned>(SceneId::Infra))|(1u<<static_cast<unsigned>(SceneId::InfraWorld))))&&endpoint.configured()&&networkSettled&&!night_&&!ambientAuthBlocked_&&connected&&static_cast<int32_t>(now-next)>=0){
        auto r=fetchInfraApi(endpoint.transportConfig(),"/v1/pixovue/infra/summary",HTTP_METHOD_GET,body,32768,20000);bool ok=false;
        if(urgentInfraDetail())return true;
        if(r.status==200&&r.error==miruba::FetchError::None){auto fresh=disasterStorage<infra::Snapshot>();ok=fresh&&infra::decodeSummary(body,r.length,*fresh);for(unsigned page=0;ok&&page<5&&fresh->nextCursor[0]&&fresh->serviceCount<infra::kServices;++page){char pagePath[256];snprintf(pagePath,sizeof(pagePath),"/v1/pixovue/infra/summary?cursor=%s",fresh->nextCursor);if(urgentInfraDetail())return true;vTaskDelay(pdMS_TO_TICKS(1200));auto pr=fetchInfraApi(endpoint.transportConfig(),pagePath,HTTP_METHOD_GET,body,32768,20000);if(pr.status!=200||pr.error!=miruba::FetchError::None){ok=false;break;}const auto prior=fresh->serviceCount;ok=infra::decodeSummary(body,pr.length,*fresh);if(fresh->serviceCount==prior)break;}if(ok){if(urgentInfraDetail())return true;vTaskDelay(pdMS_TO_TICKS(1200));auto rr=fetchInfraApi(endpoint.transportConfig(),"/v1/pixovue/infra/regions?service=aws",HTTP_METHOD_GET,body,32768,20000);if(rr.status!=200||rr.error!=miruba::FetchError::None||!infra::decodeRegions(body,rr.length,*fresh))fresh->partial=true;if(urgentInfraDetail())return true;vTaskDelay(pdMS_TO_TICKS(1200));auto wr=fetchInfraApi(endpoint.transportConfig(),"/v1/pixovue/infra/world",HTTP_METHOD_GET,body,32768,20000);const bool worldOk=wr.status==200&&wr.error==miruba::FetchError::None&&infra::decodeWorld(body,wr.length,*fresh)&&fresh->worldLastSuccess[0];if(!worldOk){std::shared_ptr<const infra::Snapshot> previous;takeMutex(lock_,portMAX_DELAY);previous=infraPublished_;giveMutex(lock_);infra::preserveWorldAfterFetchFailure(*fresh,previous.get());}if(fresh->nextCursor[0])fresh->partial=true;publishInfraSnapshot(fresh);}}
      if(ok){failures=0;next=millis()+60000;}else if(r.status==0){next=millis()+10000;}else {++failures;next=millis()+std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(failures,4));}return true;
    }
    return false;
  }
  bool internetHealthPoll(const AmbientEndpoint& endpoint,uint8_t* body,uint32_t& next,uint32_t& failures,uint32_t& readySince){
    const uint32_t now=millis();const bool connected=trusted_&&cellular::light();
    if(!connected)readySince=0;else if(!readySince)readySince=now;
    if(!(ambientEnabledMask_.load()&(1u<<static_cast<unsigned>(SceneId::InternetHealth)))||!endpoint.configured()||!connected||!readySince||now-readySince<15000||night_||ambientAuthBlocked_)return false;
    char selected[3]{};bool detailNeeded=false;takeMutex(lock_,portMAX_DELAY);strlcpy(selected,internetHealthCountry_,sizeof(selected));const auto* row=internetHealthPublished_?internet_health::find(*internetHealthPublished_,selected):nullptr;const auto* detail=internetHealthDetail_.get();const bool rowHasData=row&&((row->v4.supported&&row->v4.windowEnd)||(row->v6.supported&&row->v6.windowEnd));detailNeeded=rowHasData&&(!detail||strcmp(detail->code,selected));if(rowHasData&&detail&&!strcmp(detail->code,selected)){const auto matches=[](const internet_health::WorldSummaryFamily& summary,const internet_health::WorldDetailFamily& current){if(summary.supported&&summary.windowEnd==0)return true;return summary.supported==current.supported&&(!summary.supported||summary.windowEnd==current.windowEnd);};detailNeeded=!matches(row->v4,detail->v4)||!matches(row->v6,detail->v6);}giveMutex(lock_);
    const bool summaryDue=static_cast<int32_t>(now-next)>=0;const uint32_t detailRetryAt=internetHealthDetailRetryAt_.load();const bool detailRetry=detailNeeded&&!summaryDue&&(!detailRetryAt||static_cast<int32_t>(now-detailRetryAt)>=0);if(!summaryDue&&!detailRetry)return false;
    char path[96]{};if(detailRetry)snprintf(path,sizeof(path),"/v1/pixovue/internet-health/world?country=%s",selected);else strlcpy(path,"/v1/pixovue/internet-health/world",sizeof(path));
    auto result=fetchApiGated(endpoint.transportConfig(),path,HTTP_METHOD_GET,body,32768,20000);
    if(result.error==miruba::FetchError::Deferred)return false;
    internetHealthHttp_=result.status;
    if(result.status==401||result.status==403)ambientAuthBlocked_=true;
    bool selectionChanged=false;bool ok=false;if(result.status==200&&result.error==miruba::FetchError::None){const time_t epoch=time(nullptr);if(detailRetry){auto fresh=disasterStorage<internet_health::WorldDetail>();ok=fresh&&epoch>0&&internet_health::decodeWorldDetail(body,result.length,static_cast<int64_t>(epoch),*fresh)&&!strcmp(fresh->code,selected);if(ok){takeMutex(lock_,portMAX_DELAY);if(!strcmp(internetHealthCountry_,selected)){internetHealthDetail_=fresh;++internetHealthRevision_;}else selectionChanged=true;internetHealthDetailRetryAt_=0;internetHealthDetailFailures_=0;giveMutex(lock_);}}else{auto fresh=disasterStorage<internet_health::WorldSnapshot>();ok=fresh&&epoch>0&&internet_health::decodeWorldSummary(body,result.length,*fresh)&&fresh->fetchedAt<=epoch;if(ok){takeMutex(lock_,portMAX_DELAY);internetHealthPublished_=fresh;++internetHealthRevision_;giveMutex(lock_);}}}
    internetHealthDecoded_=ok;
    if(ok){if(!detailRetry){failures=0;next=millis()+300000u;}else{internetHealthDetailFailures_=0;if(selectionChanged)internetHealthDetailRetryAt_=0;else{takeMutex(lock_,portMAX_DELAY);const auto* current=internetHealthPublished_?internet_health::find(*internetHealthPublished_,selected):nullptr;const auto* fresh=internetHealthDetail_.get();const auto matches=[](const internet_health::WorldSummaryFamily& summary,const internet_health::WorldDetailFamily& value){if(summary.supported&&summary.windowEnd==0)return true;return summary.supported==value.supported&&(!summary.supported||summary.windowEnd==value.windowEnd);};const bool match=current&&fresh&&!strcmp(fresh->code,selected)&&matches(current->v4,fresh->v4)&&matches(current->v6,fresh->v6);giveMutex(lock_);internetHealthDetailRetryAt_=match?0:millis()+30000u;}}}else{const uint32_t retry=std::min<uint32_t>(result.retryAfter,900u)*1000u;if(detailRetry){takeMutex(lock_,portMAX_DELAY);const bool changed=strcmp(internetHealthCountry_,selected)!=0;giveMutex(lock_);if(changed)internetHealthDetailRetryAt_=0;else{internetHealthDetailFailures_=std::min<uint8_t>(internetHealthDetailFailures_+1,6);const uint32_t backoff=std::max(std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(internetHealthDetailFailures_-1,5)),retry);internetHealthDetailRetryAt_=millis()+backoff;}}else{failures=std::min<uint32_t>(failures+1,6);const uint32_t backoff=std::max(std::min<uint32_t>(900000,30000u<<std::min<uint32_t>(failures-1,5)),retry);next=millis()+backoff;}}return true;
  }
  void downloadInfraLogo(const AmbientEndpoint& endpoint){
    char hash[65]{};
    size_t slot=kInfraLogoCache;
    takeMutex(lock_,portMAX_DELAY);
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
    giveMutex(lock_);
    if(slot==kInfraLogoCache)return;
    auto* data=static_cast<uint8_t*>(heap_caps_malloc(65536,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!data)return;char path[112];snprintf(path,sizeof(path),"/v1/pixovue/infra/logos/%s.png",hash);auto r=fetchInfraApi(endpoint.transportConfig(),path,HTTP_METHOD_GET,data,65536,20000,miruba::transport::ContentMode::InfraLogoPng);if(r.status!=200||r.error!=miruba::FetchError::None||r.length<64||r.length>65536||memcmp(data,"\x89PNG\r\n\x1a\n",8)||data[16]!=0||data[17]!=0||data[18]!=0||data[19]!=64||data[20]!=0||data[21]!=0||data[22]!=0||data[23]!=64){heap_caps_free(data);return;}
    uint8_t digest[32];if(mbedtls_sha256(data,r.length,digest,0)!=0){heap_caps_free(data);return;}char actual[65];for(size_t i=0;i<32;++i)snprintf(actual+i*2,3,"%02x",digest[i]);if(strcmp(actual,hash)){heap_caps_free(data);return;}
    if(auto* compacted=static_cast<uint8_t*>(heap_caps_realloc(data,r.length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)))data=compacted;
    auto image=std::shared_ptr<const uint8_t>(data,[](const uint8_t* p){heap_caps_free(const_cast<uint8_t*>(p));});
    takeMutex(lock_,portMAX_DELAY);
    if(!strcmp(infraLogos_[slot].hash,hash)){
      infraLogos_[slot].bytes=std::move(image);
      infraLogos_[slot].size=r.length;
      infraLogos_[slot].retryAt=0;
      ++infraLogoDownloads_;
      ++infraRevision_;
    }
    giveMutex(lock_);
  }
  void drawInfra(DisplayCanvas& c,SceneId scene){
    infra::View view=infraView_;std::shared_ptr<const infra::Snapshot> snap;std::shared_ptr<const infra::Detail> detail;std::shared_ptr<const uint8_t> refs[12]{};size_t sizes[12]{};char country[4]{},notice[96]{};bool stale=false,detailReady=false,detailFailed=false;
    takeMutex(lock_,portMAX_DELAY);stale=infraLastGood_&&millis()-infraLastGood_>120000;if(infraNotice_[0]&&static_cast<int32_t>(infraNoticeUntil_-millis())<=0)infraNotice_[0]=0;snap=infraPublished_;detail=infraDetailPublished_;detailReady=infra::detailMatchesSelection(detail.get(),infraSelectedId_,infraDetailReady_);detailFailed=infraDetailFailed_;
    const bool retryAvailable=canRetryInfraDetailLocked(millis());
    strlcpy(country,infraCountry_,sizeof(country));strlcpy(notice,infraNotice_,sizeof(notice));
    const size_t requestedOffset=infraOffset_.load();
    const bool vertical=portraitDisplay();
    const size_t serviceOffset=vertical&&snap?
      portrait::infraListOffset(requestedOffset,snap->serviceCount,portrait::infraServiceRows):requestedOffset;
    const size_t serviceRows=vertical?portrait::infraServiceRows:infra::kServicesPerPage;
    if(snap&&view==infra::View::Services)
      for(size_t i=0;i<serviceRows&&i+serviceOffset<snap->serviceCount;++i)
        for(auto& entry:infraLogos_)
          if(entry.bytes&&!strcmp(entry.hash,snap->services[i+serviceOffset].logoHash)){
            refs[i]=entry.bytes;sizes[i]=entry.size;break;
          }
    giveMutex(lock_);if(!snap){
      home::background(c,home::Tone::Blue);
      if(portraitDisplay())portrait::title(c,"稼働情報を待っています",{},true);
      else home::label(c,184,64,650,"稼働情報を待っています",32,home::ink);
      return;
    }
    const uint8_t* logos[12]{};for(size_t i=0;i<12;++i)logos[i]=refs[i].get();
    if(portraitDisplay()){
      if(view==infra::View::Services)portrait::renderInfraServices(c,*snap,serviceOffset,logos,sizes,stale);
      else if(view==infra::View::Aws)portrait::renderInfraAws(c,*snap,stale,infraAwsOffset_);
      else if(view==infra::View::Detail){
        if(detailReady)portrait::renderInfraDetail(c,*detail,0,infraDetailUpdateOffset_);
        else portrait::renderInfraDetailPending(c,detailFailed,retryAvailable);
      }else portrait::renderInfraWorld(c,*snap,country,stale,infraWorldOffset_);
      if(notice[0]&&view==infra::View::Services)home::label(c,36,1053,728,notice,20,home::caution);
      return;
    }
    if(view==infra::View::Services)infra::renderServices(c,*snap,c.width(),c.height(),infraOffset_,logos,sizes,stale);
    else if(view==infra::View::Aws)infra::renderAws(c,*snap,c.width(),c.height(),stale,infraAwsOffset_);
    else if(view==infra::View::Detail){if(detailReady)infra::renderDetail(c,*detail,c.width(),c.height(),infraDetailUpdateOffset_);
      else infra::renderDetailPending(c,c.width(),c.height(),detailFailed,retryAvailable);}
    else infra::renderWorld(c,*snap,c.width(),c.height(),country,stale,infraWorldOffset_);
    if(notice[0]&&view==infra::View::Services)c.text(640,80,18,notice,rgb(0xffcf69));
  }
  void historyNetwork(){
    PX_DIAG(wdt::attach(resetdiag::TaskId::history));
    auto* body=static_cast<uint8_t*>(heap_caps_malloc(32768,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!body)return;
    uint32_t handled=0;
    constexpr const char* minimum[]={"0","1","2","3","4","5-","5%2B","6-","6%2B","7"};
    for(;;){
      PX_DIAG(wdt::stage(resetdiag::TaskId::history,20));
      const auto requestId=historyRequestId_.load();
      if(requestId!=handled&&trusted_&&!ambientAuthBlocked_&&cellular::can(cellular::classifyRequest("/v1/pixovue/seismic-history"))){
        HistoryRequest request;AmbientEndpoint endpoint;uint32_t generation;
        takeMutex(lock_,portMAX_DELAY);request=historyRequest_;endpoint=ambientEndpoint_;generation=ambientGeneration_;giveMutex(lock_);
        if(endpoint.configured()){
          auto regionResult=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/disaster-area",HTTP_METHOD_GET,body,32768,15000);
          if(regionResult.error==miruba::FetchError::Deferred){
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
          }
          ambient::Region region{};bool regionOk=regionResult.status==200&&regionResult.error==miruba::FetchError::None&&ambient::decodeRegion(body,regionResult.length,time(nullptr),region);
          if(regionOk){takeMutex(lock_,portMAX_DELAY);if(generation==ambientGeneration_){
            if(strcmp(disaster_.region.revision,region.revision)){seismic_.reset();seismicGap_=true;requestSeismicRecovery();if(liveTsunami_)mergeTsunami(nullptr,0,region,false,time(nullptr));}
            ambient::reduceRegion(disaster_,region);++disasterRevision_;
          }giveMutex(lock_);}
          std::string path="/v1/pixovue/seismic-history";
          if(request.detail){path+="/";path+=request.id;if(request.cursor[0])path+="?cursor="+std::string(request.cursor);}
          else if(request.tsunami){path+="?kind=tsunami&days=30&region=all";if(request.cursor[0])path+="&cursor="+std::string(request.cursor);}
          else{path+="?kind=earthquake&days="+std::to_string(request.days)+"&region="+(request.local?"local":"all")+"&minIntensity="+minimum[std::clamp(request.minimum,1,9)];if(request.cursor[0])path+="&cursor="+std::string(request.cursor);}
          auto result=fetchApiGated(endpoint.transportConfig(),path.c_str(),HTTP_METHOD_GET,body,32768,30000);
          if(result.error==miruba::FetchError::Deferred){
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
          }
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
              takeMutex(lock_,portMAX_DELAY);if(ok&&generation==ambientGeneration_&&requestId==historyRequestId_)historyDetail_=value;giveMutex(lock_);
            }
            else if(request.tsunami){auto value=disasterStorage<history::TsunamiPage>();ok=value&&history::decodeTsunamiPage(body,result.length,time(nullptr),*value);takeMutex(lock_,portMAX_DELAY);if(ok&&generation==ambientGeneration_&&requestId==historyRequestId_)tsunamiHistory_=value;giveMutex(lock_);}
            else{auto value=disasterStorage<history::Page>();ok=value&&history::decodePage(body,result.length,time(nullptr),*value);takeMutex(lock_,portMAX_DELAY);if(ok&&generation==ambientGeneration_&&requestId==historyRequestId_)historyPage_=value;giveMutex(lock_);}
          }
          takeMutex(lock_,portMAX_DELAY);if(requestId==historyRequestId_){historyBusy_=false;historyFailed_=!ok;++historyRevision_;}giveMutex(lock_);handled=requestId;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
  bool mergeTsunami(const ambient::Tsunami* areas,size_t count,const ambient::Region& region,bool allowInterrupt,int64_t now,const char* cancelEvent=nullptr,const char* cancelAt=nullptr,const ambient::SeismicSnapshot* snapshot=nullptr,uint32_t receivedMs=0){
    auto ledger=disasterStorage<ambient::LiveSeismic>();if(!ledger){++seismicAllocFailed_;seismicGap_=true;requestSeismicRecovery();return false;}
    if(liveTsunami_)*ledger=*liveTsunami_;
    if(trusted_)ambient::compactTsunamiLedger(*ledger,now);
    const bool confirmedRecovery=snapshot&&snapshot->schemaVersion==2&&snapshot->tsunamiComplete&&!snapshot->meta.stale;
    if(snapshot){
      if(confirmedRecovery){ledger->coveragePartial=false;ledger->tombstoneOverflow=false;}
      else ledger->coveragePartial=true;
      for(size_t i=0;i<snapshot->tombstoneCount;++i){
        const auto& tomb=snapshot->tombstones[i];const auto at=ambient::tsunamiTime(tomb.reportedAt);
        ambient::mergeTsunamiTombstone(*ledger,tomb.id,tomb.reportedAt,tomb.reportType,confirmedRecovery);ledger->reported=std::max(ledger->reported,at);
        if(at>0&&now>=at&&now-at<=1800&&!durableCanceledLocked(tomb.id,2,at))cancelNoticeLocked(tomb.id,2,at,at);
      }
    }
    if(cancelEvent&&*cancelEvent){
      const bool changed=ambient::mergeTsunamiTombstone(*ledger,cancelEvent,cancelAt);
      ledger->reported=std::max(ledger->reported,ambient::tsunamiTime(cancelAt));
      const int64_t at=ambient::tsunamiTime(cancelAt);
      if(at>0&&(changed||!durableCanceledLocked(cancelEvent,2,at)))cancelNoticeLocked(cancelEvent,2,at,at);
    }
    bool newMajor=false;
    int soundSeverity=0;char soundEvent[41]{};int64_t soundReported=0;
    for(size_t i=0;i<count;++i){
      auto area=areas[i];int before=0;bool previousLocal=false;bool sameEvent=false;
      bool previouslyLive=false;
      for(size_t j=0;j<ledger->areaCount;++j)if(!strcmp(ledger->areas[j].code,area.code)&&!strcmp(ledger->areas[j].id,area.id)){
        before=ambient::tsunamiSeverity(ledger->areas[j]);previousLocal=ledger->areas[j].local;sameEvent=!strcmp(ledger->areas[j].id,area.id);break;
      }
      int64_t validUntil=0;
      area.local=ambient::knownTsunamiAreaCode(area.code)&&region.meta.available&&ambient::isoEpoch(region.validUntil,validUntil)&&now<validUntil&&ambient::matchesRegion(area.code,region.tsunamiCode,region.tsunamiCount);
      const int severity=ambient::tsunamiSeverity(area);
      const int64_t reported=ambient::tsunamiTime(area);
      if(allowInterrupt&&trusted_&&reported<now-7*86400)continue;
      if(durableCanceledLocked(area.id,2,reported)||durableCanceledLocked(area.id,3,reported))continue;
      const bool fresh=reported>0&&now>=reported&&now-reported<=15;
      for(size_t j=0;j<ledger->areaCount;++j)if(!strcmp(ledger->areas[j].code,area.code)&&!strcmp(ledger->areas[j].id,area.id))previouslyLive=ledger->areas[j].liveReceived;
      const bool change=severity>0&&(!sameEvent||!previouslyLive||severity>before||(area.local&&!previousLocal));
      const bool merged=allowInterrupt?ambient::mergeTsunamiLiveArea(*ledger,area):ambient::mergeTsunamiArea(*ledger,area,confirmedRecovery);
      if(merged&&fresh&&change){
        newMajor=true;
        if((severity>=2||area.local)&&severity>soundSeverity){soundSeverity=severity;soundReported=reported;strlcpy(soundEvent,area.id,sizeof(soundEvent));}
      }
      ledger->reported=std::max(ledger->reported,reported);
    }
    if(snapshot)ledger->recoveryWatermark=std::max(ledger->recoveryWatermark,snapshot->recoveryWatermark);
    for(size_t i=0;i<ledger->areaCount;++i)if(ledger->areas[i].conflict)ledger->coveragePartial=true;
    if(ledger->tombstoneOverflow)ledger->coveragePartial=true;
    ambient::normalizeTsunamiLedger(*ledger,region,now);liveTsunami_=ledger;++disasterRevision_;
    if(allowInterrupt&&newMajor&&ledger->major){
      tsunamiMuted_=false;seismicInterrupt_=true;seismicTab_=3;
      const auto& d=disasterAudio_;
      uint8_t volume=soundSeverity>=2&&d.tsunamiWarningSound?(nightSchedule_?d.tsunamiWarningNight:d.tsunamiWarningDay):soundSeverity==1&&d.tsunamiAdvisorySound?(nightSchedule_?d.tsunamiAdvisoryNight:d.tsunamiAdvisoryDay):0;
      if(volume&&alarmQueue_){AudioCommand command{volume,soundSeverity>=2?d1001::D1001Chime::Tone::TsunamiWarning:d1001::D1001Chime::Tone::TsunamiAdvisory,audioGeneration_.load(),receivedMs+1000};strlcpy(command.event,soundEvent,sizeof(command.event));command.serial=soundReported;command.reportEpoch=soundReported;command.rank=soundSeverity;enqueueAlarmLocked(command);}
    }
    if(ledger->coveragePartial){seismicGap_=true;return false;}
    return true;
  }
  static void processSeismic(App& app,const SeismicMessage& message){
      ambient::Region region{};const auto generation=message.generation;
      takeMutex(app.lock_,portMAX_DELAY);region=app.disaster_.region;giveMutex(app.lock_);
      auto live=disasterStorage<ambient::LiveSeismic>();if(!live){++app.seismicAllocFailed_;app.seismicGap_=true;app.requestSeismicRecovery();return;}
      const int64_t now=time(nullptr);if(!ambient::parseLiveSeismic(message.body,message.size,message.type,region,now,*live)){app.seismicGap_=true;app.requestSeismicRecovery();return;}
      if(live->tsunami){
        app.seismicUnknownAreas_.fetch_add(live->unknownAreas);app.seismicParserOverflow_.fetch_add(live->overflowAreas);
        app.seismicParserConflict_.fetch_add(live->conflicts);app.seismicParserDuplicate_.fetch_add(live->duplicateAreas);
      }
      takeMutex(app.lock_,portMAX_DELAY);
      if(app.eewEnabled_&&generation==app.ambientGeneration_&&message.socketGeneration==app.socketGeneration_){
        if(strcmp(region.revision,app.disaster_.region.revision))live->quake.localObserved=false;
        region=app.disaster_.region;
        if(live->coveragePartial){app.seismicGap_=true;app.requestSeismicRecovery();}
        if(live->tsunami){
          if(live->forecastAuthoritative)app.mergeTsunami(live->areas.data(),live->areaCount,region,app.trusted_,now,live->canceled?live->quake.id:nullptr,live->quake.reportedAt,nullptr,message.receivedMs);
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
      giveMutex(app.lock_);
  }
  static void seismicTask(void* context){
    PX_DIAG(wdt::attach(resetdiag::TaskId::seismic));
    auto& app=*static_cast<App*>(context);SeismicMessage message{};
    for(;;){
      PX_DIAG(wdt::stage(resetdiag::TaskId::seismic,20));
      const bool critical=xQueueReceive(app.criticalSeismicQueue_,&message,0)==pdTRUE;
      if(!critical&&xQueueReceive(app.seismicQueue_,&message,pdMS_TO_TICKS(20))!=pdTRUE)continue;
      if(message.generation==app.ambientGeneration_&&message.socketGeneration==app.socketGeneration_){processSeismic(app,message);++app.seismicProcessed_[seismicType(message.type)];}
      else {++app.seismicOldGeneration_;app.seismicGap_=true;app.requestSeismicRecovery();}
      heap_caps_free(message.body);
      (critical?app.criticalBytes_:app.seismicBytes_).fetch_sub(message.size);
    }
  }
  static void receiveEew(void* context,const char* type,const char* id,const uint8_t* bytes,size_t size) {
    auto& app=*static_cast<App*>(context);
    PX_TIME(WsParse);
    PX_DIAG(app.resetDiagnostics_.sampleTaskRuntime(resetdiag::TaskId::ws); wdt::stage(resetdiag::TaskId::ws,42));
    const uint32_t received=millis(),socketGeneration=app.socketGeneration_.load();
#if PIXOVUE_CELLULAR
    cellular::recordRecovery(cellular::Recovery::FirstData,received);
#endif
    if(strcmp(type,"VXSE43")&&strcmp(type,"VXSE45")){
      app.requestSeismicRecovery();
      const int index=seismicType(type);++app.seismicInput_[index];
      const bool critical=!strcmp(type,"VTSE41");
      auto queue=critical?app.criticalSeismicQueue_:app.seismicQueue_;
      auto& used=critical?app.criticalBytes_:app.seismicBytes_;
      auto& high=critical?app.criticalHighWater_:app.seismicHighWater_;
      auto drop=[&](){++app.seismicDropped_[index];app.seismicGap_=true;};
      if(!queue||!bytes||!size||size>miruba::DmdataTransport::maxXml||!reserveBytes(used,high,size,critical?criticalByteLimit:seismicByteLimit)){drop();return;}
      auto* copy=static_cast<uint8_t*>(heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
      if(!copy){++app.seismicAllocFailed_;used.fetch_sub(size);drop();return;}
      memcpy(copy,bytes,size);SeismicMessage message{};strlcpy(message.type,type,sizeof(message.type));message.body=copy;message.size=size;message.generation=app.ambientGeneration_;message.socketGeneration=socketGeneration;message.receivedMs=received;
      if(xQueueSend(queue,&message,0)!=pdTRUE){heap_caps_free(copy);used.fetch_sub(size);drop();}
      else ++app.seismicQueued_[index];
      return;
    }
    const int64_t now=time(nullptr);
    std::vector<std::string> codes;
    char regionRevision[160]{};
    takeMutex(app.lock_,portMAX_DELAY);
    const auto& r=app.disaster_.region; int64_t until=0;
    strlcpy(regionRevision,r.revision,sizeof(regionRevision));
    const uint32_t generation=app.ambientGeneration_;
    if (app.disaster_.hasRegion && r.meta.available && !strcmp(r.eew,"resolved") && ambient::isoEpoch(r.validUntil,until) && now<until)
      for(size_t i=0;i<r.eewCount;++i)codes.emplace_back(r.eewCode[i]);
    giveMutex(app.lock_);
    auto parsed=eew::parseTelegram(bytes,size,type,id,codes,now);
    if(!parsed.valid){++app.eewInvalid_;return;}
    auto& update=parsed.update;update.receivedMs=received;update.trusted=app.trusted_;update.hypocenter=parsed.hypocenter;
    takeMutex(app.lock_,portMAX_DELAY);
    if(app.eewEnabled_ && generation==app.ambientGeneration_&&socketGeneration==app.socketGeneration_){
      if(strcmp(regionRevision,app.disaster_.region.revision))update.target=eew::Target::Unknown;
      auto prefs=app.eewPrefs_;prefs.night=app.nightSchedule_;
      if(!update.cancel&&update.trusted&&eew::olderPersistedVersion(app.notificationLedger_,update.eventId.c_str(),update.kind,update.serial,update.reportEpoch,now)){
        ++app.eewStale_;giveMutex(app.lock_);return;
      }
      const auto decision=app.eewState_.apply(update,millis(),now,prefs);
      if(decision.code==eew::ApplyCode::Duplicate)++app.eewDuplicate_;
      else if(decision.code==eew::ApplyCode::Stale)++app.eewStale_;
      else if(decision.code==eew::ApplyCode::Conflict){++app.eewConflict_;app.eewGap_=true;}
      else if(decision.code==eew::ApplyCode::Capacity)app.eewGap_=true;
      else if(decision.code==eew::ApplyCode::Rejected)++app.eewInvalid_;
      if(decision.accepted){
        ++app.eewAccepted_;
        if(update.cancel){++app.eewCancel_;app.cancelNoticeLocked(update.eventId.c_str(),static_cast<uint8_t>(update.kind),update.serial,update.reportEpoch);}
        else if(update.kind==eew::Kind::Warning&&update.trusted&&now>=update.reportEpoch&&now-update.reportEpoch<=15)app.manualEewSelection_=false;
        app.selectEewLocked(now,millis());
        if(decision.sound!=eew::Sound::None&&app.alarmQueue_){
          AudioCommand command{decision.volume,decision.sound==eew::Sound::Warning?d1001::D1001Chime::Tone::Warning:d1001::D1001Chime::Tone::Forecast,app.audioGeneration_.load(),received+1000};
          strlcpy(command.event,update.eventId.c_str(),sizeof(command.event));
          command.notification=decision.notificationId;command.serial=update.serial;command.reportEpoch=update.reportEpoch;
          command.target=update.target;command.rank=eew::intensityRank(update.forecastIntensity);
          app.enqueueAlarmLocked(command);
        }
      }
    }
    giveMutex(app.lock_);
  }
  void selectEewLocked(int64_t now,uint32_t mono,bool next=false){
    if(next)manualEewSelection_=true;
    auto selected=trusted_&&eewEnabled_?(next?eewState_.selectNext(now,mono,eewNotice_.event,eewNotice_.kind):eewState_.select(now,mono,eewNotice_.event,eewNotice_.kind,manualEewSelection_)):eew::Selection{};
    if(!selected.valid){
      manualEewSelection_=false;
      if(eewNotice_.event[0]){eewNotice_={};++eewGeneration_;}
      return;
    }
    if(selected.eventId==eewNotice_.event&&selected.kind==eewNotice_.kind&&selected.receivedMs==eewNotice_.received&&selected.activeCount==eewNotice_.activeCount)return;
    strlcpy(eewNotice_.event,selected.eventId.c_str(),sizeof(eewNotice_.event));
    strlcpy(eewNotice_.hypocenter,selected.hypocenter.c_str(),sizeof(eewNotice_.hypocenter));
    strlcpy(eewNotice_.intensity,selected.intensity.c_str(),sizeof(eewNotice_.intensity));
    eewNotice_.kind=selected.kind;eewNotice_.target=selected.target;eewNotice_.canceled=false;
    for(const auto& event:eewState_.events)if(event.used&&event.id==selected.eventId){
      const auto& version=selected.kind==eew::Kind::Warning?event.warning:event.forecast;
      eewNotice_.muted=version.muted;
      eewNotice_.serial=version.serial;
      break;
    }
    // The receiver records a monotonic timestamp. Convert the age against
    // the same trusted wall-clock snapshot used when selecting this bulletin.
    const auto elapsed=uint32_t(mono-selected.receivedMs);
    eewNotice_.receivedTime[0]=0;
    if(elapsed<=eew::State::EventTtlMs&&now>0)
      strlcpy(eewNotice_.receivedTime,clockText(now-elapsed/1000).c_str(),sizeof(eewNotice_.receivedTime));
    eewNotice_.reportedAt=selected.reportEpoch;eewNotice_.received=selected.receivedMs;eewNotice_.activeCount=selected.activeCount;++eewGeneration_;
  }
  static void eewConnection(void* context,bool connected,const char* reason) {
    auto& app=*static_cast<App*>(context);app.eewConnected_=connected;
    const char* value=reason?reason:(connected?"receiving":"unknown");
    app.eewReasonCode_=!strcmp(value,"receiving")?1:!strcmp(value,"subscribing")?2:!strcmp(value,"disconnected")?3:!strcmp(value,"server_closed")?15:!strcmp(value,"invalid_json")?4:!strcmp(value,"subscription_incomplete")?5:!strcmp(value,"pong_failed")?6:!strcmp(value,"app_pong_timeout")?16:7;
#if PIXOVUE_CELLULAR
    if (connected) {
      cellular::recordRecovery(cellular::Recovery::Subscribed,millis());
      // A successful subscription is delivered by the SDK WebSocket task.
      // Error callbacks may run on the heartbeat task and are not stack samples.
      PX_DIAG(app.resetDiagnostics_.sampleTaskRuntime(resetdiag::TaskId::ws); wdt::stage(resetdiag::TaskId::ws,42));
    }
#endif
    if(connected)app.requestSeismicRecovery();
    else if(strcmp(value,"subscribing")){app.eewGap_=true;app.seismicGap_=true;app.requestSeismicRecovery();}
  }
  struct SocketHeartbeat { miruba::DmdataTransport* socket;SemaphoreHandle_t control;bool enabled=false; };
  static void socketHeartbeatTask(void* context){
    PX_DIAG(wdt::attach(resetdiag::TaskId::heartbeat));
    auto& heartbeat=*static_cast<SocketHeartbeat*>(context);
    for(;;){
      PX_DIAG(wdt::stage(resetdiag::TaskId::heartbeat,20));
      if(takeMutex(heartbeat.control,pdMS_TO_TICKS(50))==pdTRUE){
        if(heartbeat.enabled) { PX_TIME(WsPoll); heartbeat.socket->poll(millis()); }
        giveMutex(heartbeat.control);
      }
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
  void eewNetwork() {
    PX_DIAG(wdt::attach(resetdiag::TaskId::eew));
    miruba::DmdataTransport socket(this,receiveEew,eewConnection);
    auto* body=static_cast<uint8_t*>(heap_caps_malloc(32769,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!body)return;
    SocketHeartbeat heartbeat{&socket,xSemaphoreCreateMutex()};
    // Keep internal RAM available for the ESP WebSocket client's task stack.
    const bool heartbeatTask=heartbeat.control&&xTaskCreatePinnedToCoreWithCaps(socketHeartbeatTask,"pixovue-ws-beat",6144,&heartbeat,2,nullptr,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
    socketHeartbeatIndependent_=heartbeatTask;
    if(!heartbeatTask&&heartbeat.control){vSemaphoreDelete(heartbeat.control);heartbeat.control=nullptr;}
    auto setPolling=[&](bool enabled) {
      if (!heartbeatTask) return;
      takeMutex(heartbeat.control,portMAX_DELAY);
      heartbeat.enabled=enabled;
      giveMutex(heartbeat.control);
    };
    uint32_t socketRoute=cellular::generation();
    auto stopSocket=[&](){
      setPolling(false);
      { PX_TIME(WsStop);socket.stop(); }
#if PIXOVUE_CELLULAR
      cellular::socketActive=false;
#endif
    };
    auto startSocket=[&](const char* ticket){
#if PIXOVUE_CELLULAR
      cellular::socketActive=true;
      if (!cellular::valid(socketRoute)) {cellular::socketActive=false;return false;}
#endif
      bool ok;
      { PX_TIME(WsStart);ok=socket.start(ticket,time(nullptr)); }
      if (!ok || !cellular::valid(socketRoute)) {stopSocket();return false;}
      setPolling(true);
      return true;
    };
    AmbientEndpoint endpoint{};uint32_t generation=0,next=0,regionAt=0,failures=0,started=0,snapshotAt=0,snapshotQuietAt=0,regionFailures=0,snapshotFailures=0;
    bool connecting=false,eligibleBefore=false;
    for(;;){
      PX_DIAG(wdt::stage(resetdiag::TaskId::eew,20));
      uint32_t now=millis();
      if (socketRoute!=cellular::generation()) {
        stopSocket();
        socketRoute=cellular::generation();
        if (eewEnabled_) {
          // The first usable route has no EEW stream to interrupt.
          if (connecting) eewGap_=true;
          seismicGap_=true;
          requestSeismicRecovery();
        }
        connecting=eligibleBefore=false;
        eewConnected_=false;eewApiPriority_=false;refreshGalleryRequestCancel();
        // A route change does not shorten auth or Retry-After backoff.
        if (!failures) next=now;
        if (!regionFailures) regionAt=now;
        if (!snapshotFailures) snapshotAt=now;
      }
      if(generation!=ambientGeneration_){
        // Initial configuration has no subscription to interrupt.
        if(connecting)eewGap_=true;
        stopSocket();connecting=false;eewConnected_=false;seismicGap_=true;requestSeismicRecovery();eewApiPriority_=false;refreshGalleryRequestCancel();
        takeMutex(lock_,portMAX_DELAY);endpoint=ambientEndpoint_;generation=ambientGeneration_;disaster_.hasRegion=false;giveMutex(lock_);
        next=regionAt=snapshotAt=now;failures=0;
      }
      bool eligible=eewEnabled_ && trusted_ && endpoint.configured() && !ambientAuthBlocked_ && cellular::disaster();
      if(!eligible){if(connecting){stopSocket();connecting=false;eewGap_=true;seismicGap_=true;requestSeismicRecovery();}eewApiPriority_=false;refreshGalleryRequestCancel();eewConnected_=false;
        if(!eewEnabled_)eewReasonCode_=10;else if(!trusted_)eewReasonCode_=11;else if(!endpoint.configured())eewReasonCode_=12;else if(ambientAuthBlocked_)eewReasonCode_=13;else eewReasonCode_=14;}
      if(eligible&&!eligibleBefore){if(!failures)next=now;if(!regionFailures)regionAt=now;}
      eligibleBefore=eligible;
      if(eligible){
        if(!heartbeatTask)socket.poll(now);
        socketLastPong_=socket.lastAppPong();socketLastData_=socket.lastData();
        if(connecting&&(socket.failed()||(!socket.subscribed()&&now-started>15000))){
          socketFirstFailure_=socket.failed()?socket.firstFailure():"start_timeout";socketLatestFailure_=socket.failed()?socket.latestFailure():"start_timeout";
          stopSocket();socketLatestFailure_=socket.latestFailure();connecting=false;eewConnected_=false;eewApiPriority_=false;refreshGalleryRequestCancel();eewGap_=true;seismicGap_=true;requestSeismicRecovery();
          next=now+std::min<uint32_t>(300000,20000u<<std::min<uint32_t>(failures++,3))+esp_random()%3000;
        }
        socketRetryMs_=static_cast<int32_t>(next-now)>0?next-now:0;
        if(!connecting&&static_cast<int32_t>(now-next)>=0){
          ++socketAttempt_;
          eewApiPriority_=true;refreshGalleryRequestCancel();
          auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/dmdata/socket",HTTP_METHOD_POST,body,32768,15000,miruba::transport::ContentMode::Json,nullptr,true);
          if (!cellular::valid(socketRoute) || result.error==miruba::FetchError::Deferred) {
            eewApiPriority_=false;refreshGalleryRequestCancel();vTaskDelay(pdMS_TO_TICKS(100));continue;
          }
          eewTicketStatus_=result.status;eewTicketError_=result.error;
          if(result.status==200&&result.error==miruba::FetchError::None){body[result.length]=0;++socketGeneration_;connecting=startSocket(reinterpret_cast<char*>(body));memset(body,0,result.length);started=millis();if(!connecting){socketFirstFailure_=socket.firstFailure();socketLatestFailure_=socket.latestFailure();eewReasonCode_=8;eewApiPriority_=false;refreshGalleryRequestCancel();}}
          else {eewReasonCode_=result.status==401||result.status==403?13:9;eewApiPriority_=false;refreshGalleryRequestCancel();}
          if(!connecting)next=millis()+std::max<uint32_t>({30000u,backoff(result,failures,60000),result.retryAfter*1000u});
        }
        if(socket.subscribed()){failures=0;eewApiPriority_=false;refreshGalleryRequestCancel();}
        if(!eewApiPriority_&&static_cast<int32_t>(now-regionAt)>=0){
          auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/disaster-area",HTTP_METHOD_GET,body,32768,10000);
          if (!cellular::valid(socketRoute) || result.error==miruba::FetchError::Deferred) {
            vTaskDelay(pdMS_TO_TICKS(100));continue;
          }
          ambient::Region region{};const bool ok=result.status==200&&result.error==miruba::FetchError::None&&ambient::decodeRegion(body,result.length,time(nullptr),region);
          takeMutex(lock_,portMAX_DELAY);
          if(generation==ambientGeneration_ && eewEnabled_){if(ok){if(strcmp(disaster_.region.revision,region.revision)){seismic_.reset();requestSeismicRecovery();seismicGap_=true;if(liveTsunami_)mergeTsunami(nullptr,0,region,false,time(nullptr));}ambient::reduceRegion(disaster_,region);++disasterRevision_;}else {disaster_.hasRegion=false;seismic_.reset();requestSeismicRecovery();seismicGap_=true;++disasterRevision_;}}
          giveMutex(lock_);
          if(!ok&&result.status==200)result.error=miruba::FetchError::Protocol;
          regionAt=millis()+std::max<uint32_t>({ok?240000u:30000u,backoff(result,regionFailures,240000),result.retryAfter*1000u});
        }
        if(!eewApiPriority_ && (seismicRequested_!=seismicApplied_||static_cast<int32_t>(now-snapshotQuietAt)>=0) && static_cast<int32_t>(now-snapshotAt)>=0){
          const uint32_t request=seismicRequested_.load();
          const uint32_t requiredEpoch=seismicRequiredEpoch_.load();
          ambient::Region region{};takeMutex(lock_,portMAX_DELAY);region=disaster_.region;giveMutex(lock_);
          auto result=fetchApiGated(endpoint.transportConfig(),"/v2/pixovue/seismic-snapshot",HTTP_METHOD_GET,body,32768,35000);
          if(!heartbeatTask)socket.poll(millis());
          const bool legacy=result.status==404;
          if(legacy)result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/seismic-snapshot",HTTP_METHOD_GET,body,32768,35000);
          if (!cellular::valid(socketRoute) || result.error==miruba::FetchError::Deferred) {
            vTaskDelay(pdMS_TO_TICKS(100));continue;
          }
          auto snapshot=disasterStorage<ambient::SeismicSnapshot>();
          bool ok=snapshot&&result.status==200&&result.error==miruba::FetchError::None&&ambient::decodeSeismic(body,result.length,time(nullptr),region,*snapshot);
          takeMutex(lock_,portMAX_DELAY);
          if(ok&&snapshot->meta.available&&generation==ambientGeneration_&&eewEnabled_&&!strcmp(region.revision,disaster_.region.revision)){
            seismic_=snapshot;++disasterRevision_;const bool merged=mergeTsunami(snapshot->current,snapshot->currentCount,region,false,time(nullptr),nullptr,nullptr,snapshot.get());
            if(merged&&!legacy&&snapshot->schemaVersion==2&&snapshot->tsunamiComplete&&!snapshot->tsunamiOverflow&&!snapshot->meta.stale&&snapshot->tsunamiLastSuccessfulAt>=requiredEpoch&&snapshot->tsunamiLastSuccessfulAt>0){
              seismicApplied_=request;seismicAppliedAt_=millis();seismicGap_=seismicRequested_!=request;
#if PIXOVUE_CELLULAR
              if (!seismicGap_ && cellular::valid(socketRoute))
                cellular::recordRecovery(cellular::Recovery::Reconciled,millis());
#endif
            }else seismicGap_=true;
          }else {++seismicRecoveryFailed_;seismicGap_=true;}
          giveMutex(lock_);
          if(!ok&&result.status==200)result.error=miruba::FetchError::Protocol;
          snapshotAt=millis()+std::max<uint32_t>({legacy?300000u:60000u,backoff(result,snapshotFailures,60000),result.retryAfter*1000u});
          snapshotQuietAt=millis()+300000;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
  void disasterNetwork() {
    PX_DIAG(wdt::attach(resetdiag::TaskId::alerts));
    constexpr size_t capacity = 32768;
    auto* body = static_cast<uint8_t*>(heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    auto* value = static_cast<ambient::WeatherAlerts*>(heap_caps_malloc(sizeof(ambient::WeatherAlerts), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!body || !value) { heap_caps_free(body); heap_caps_free(value); return; }
    new (value) ambient::WeatherAlerts{};
    uint32_t generation = 0, due = 0, failures = 0, typhoonAt = 0, typhoonFailures = 0;
    bool eligibleBefore = false, nightBefore = false;
    AmbientEndpoint endpoint{};
    for (;;) {
      PX_DIAG(wdt::stage(resetdiag::TaskId::alerts,20));
      const uint32_t now = millis();
      if (generation != ambientGeneration_) {
        takeMutex(lock_, portMAX_DELAY);
        endpoint = ambientEndpoint_;
        generation = ambientGeneration_;
        giveMutex(lock_);
        due = typhoonAt = now; failures = typhoonFailures = 0;
      }
      const bool night = night_;
      const bool eligible = endpoint.configured() && trusted_ && !ambientAuthBlocked_ && weatherAlertsEnabled_ &&
                            cellular::disaster() && (!night || alertNightPolling_);
      if (eligible && (!eligibleBefore || (nightBefore && !night))) due = typhoonAt = now;
      eligibleBefore = eligible; nightBefore = night;
      if (eligible && static_cast<int32_t>(now - due) >= 0) {
        auto result = fetchApiGated(endpoint.transportConfig(), "/v1/pixovue/weather-alerts", HTTP_METHOD_GET, body, capacity, 20000);
        if (result.error==miruba::FetchError::Deferred) {due=millis()+5000;vTaskDelay(pdMS_TO_TICKS(200));continue;}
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
            takeMutex(lock_, portMAX_DELAY);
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
            giveMutex(lock_);
          } else result.error = miruba::FetchError::Protocol;
        }
        if (result.error != miruba::FetchError::None || result.status != 200) {
          takeMutex(lock_, portMAX_DELAY);
          if (generation == ambientGeneration_ && disaster_.hasAlerts) {
            disaster_.alerts.meta.stale = true; disaster_.interruptPending = false; ++disasterRevision_;
          }
          giveMutex(lock_);
        }
        due = millis() + backoff(result, failures, interval);
      }
      if(eligible && static_cast<int32_t>(millis()-typhoonAt)>=0){
        auto result=fetchApiGated(endpoint.transportConfig(),"/v1/pixovue/typhoons",HTTP_METHOD_GET,body,capacity,25000);
        auto snapshot=disasterStorage<ambient::TyphoonSnapshot>();
        bool ok=snapshot&&result.status==200&&result.error==miruba::FetchError::None&&ambient::decodeTyphoons(body,result.length,time(nullptr),*snapshot);
        if(result.status==401||result.status==403)ambientAuthBlocked_=true;
        if(ok){takeMutex(lock_,portMAX_DELAY);if(generation==ambientGeneration_&&weatherAlertsEnabled_){typhoons_=snapshot;++disasterRevision_;}giveMutex(lock_);}
        else result.error=miruba::FetchError::Protocol;
        typhoonAt=millis()+backoff(result,typhoonFailures,900000);
      }
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
  void clearNearbyLocked() {
    shared_.restrictions.~TrafficIncidentSnapshot();
    new (&shared_.restrictions) tab5::TrafficIncidentSnapshot{};
    ++shared_.revision;
  }
  void clearJourneyLocked() {
    journeyPublished_.reset();
    elevationPublished_.reset();
    profileMotion_={};
    shared_.journey={};
    shared_.journeyMap.reset();
    shared_.journeyMapSize=0;
    shared_.journeyMapId[0]=0;
  }
  void clearHomeSourcesLocked() {
    clearJourneyLocked();
    costPublished_.reset();
    myInfraPublished_.reset();
    shared_.cost={};
    ++serviceRevision_;
    shared_.weather.~WeatherData();
    new (&shared_.weather) miruba::WeatherData{};
    shared_.weatherMeta = {};
    airQualityPublished_.reset();
    outdoorPublished_.reset();
    ++monitorSceneRevision_;
    clearNearbyLocked();
    shared_.traffic.~TrafficSnapshot();
    new (&shared_.traffic) tab5::TrafficSnapshot{};
    trafficIncidentsHttp_ = 0;
    trafficRateLimited_ = false; trafficRetryDeadlineMs_ = 0;
    shared_.indoor = ambient::Indoor{};
  }
  void applyAmbientEndpoint(const AmbientEndpoint& candidate) {
    takeMutex(lock_, portMAX_DELAY);
    const bool changed = ambientEndpoint_.configured() &&
        (std::strcmp(ambientEndpoint_.origin,candidate.origin) || std::strcmp(ambientEndpoint_.token,candidate.token));
    if (changed) {
      legacySiteLocality_.clear();
      settings_.daily.indoorWeatherSameSite = draft_.daily.indoorWeatherSameSite = false;
      settings_.daily.indoorSiteId[0] = draft_.daily.indoorSiteId[0] = 0;
      saveSiteBinding_ = true;
    }
    ambientEndpoint_ = candidate;
    clearHomeSourcesLocked();
    shared_.news.~News();
    new (&shared_.news) ambient::News{};
    newsReader_.clear();
    newsOffset_=0;
    newsSeenCount_ = 0;
    shared_.astronomy = ambient::Astronomy{};
    disaster_.~DisasterState(); new (&disaster_) ambient::DisasterState{};
    eewState_.clear(); eewNotice_={}; ++eewGeneration_; ++audioGeneration_;
    typhoons_.reset(); seismic_.reset();liveQuake_.reset();liveTsunami_.reset();seismicInterrupt_=false;
    ++disasterRevision_;
    ++ambientGeneration_;
    ++shared_.revision;
    giveMutex(lock_);
    configureLinks();
    dirty_ = true;
  }
  bool enabled(SceneId id) const {
    for (const auto& e : settings_.rotation)
      if (e.id == id) return e.enabled;
    return false;
  }
  void applyConfig(const miruba::DeviceConfig& candidate) {
    takeMutex(lock_, portMAX_DELAY);
    config_ = candidate;
    shared_.board.~Board();
    new (&shared_.board) tab5::Board{};
    shared_.favorites = {};
    shared_.charts.fill(FavoriteChart{});
    shared_.status = "設定待ち";
    ++shared_.revision;
    ++generation_;
    ++ambientGeneration_;
    giveMutex(lock_);
    configureLinks();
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
    PX_TIME(Wifi);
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
    if(!strcmp(mode,"EEW")||!strncmp(mode,"AUDIO",5)){displayedEew_={};displayedEew_.training=true;displayedEew_.kind=eew::Kind::Warning;displayedEew_.target=eew::Target::In;strlcpy(displayedEew_.hypocenter,"合成震央",sizeof(displayedEew_.hypocenter));displayedEew_.reportedAt=now;displayedEew_.received=millis();eewDetail_=true;disasterDetail_=false;
      if(!strncmp(mode,"AUDIO",5)&&alarmQueue_){
        int volume=8;if(mode[5]==' ')volume=std::clamp(atoi(mode+6),0,40);
        AudioCommand alarm{static_cast<uint8_t>(volume),d1001::D1001Chime::Tone::Warning,audioGeneration_.load(),millis()+1000,true};enqueuePreview(alarm);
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
#if PIXOVUE_CELLULAR
  void printLinkConfig() {
    cellular::Config stored;
    const bool valid=settingsStore_.readActiveCellular(stored);
    const auto view=links_.view();
    const auto& cfg=settings_.cellular;
    platform_.serial().printf("PIXOVUE LINKCONFIG stored=%s selected=%s effective=%s reviewed=%u trial=%u configured=%u preset=%s roaming=%u paused=%u fit=%u limit=%llu gnss=%s\n",
      valid?kCellularModes[unsigned(stored.mode)]:"unknown",kCellularModes[unsigned(cfg.mode)],
      kCellularModes[unsigned(view.mode)],unsigned(cellular::reviewedProfile()),unsigned(cellular::manualTrial()),
      unsigned(view.lteConfigured),kApnPresets[unsigned(cfg.preset)],unsigned(cfg.roamingAllowed),
      unsigned(view.paused),unsigned(cfg.fitLimit),static_cast<unsigned long long>(cfg.monthlyLimitBytes),
      kGnssModes[unsigned(cfg.gnssMode)]);
  }
#if PIXOVUE_EC21J_SETUP_BOOT && PIXOVUE_EC21J_DIAL_APPROVED && !PIXOVUE_EC21J_TEST_ONLY
  bool autoSetupUsed_=false;
  bool saveAutomaticLink() {
    if (autoSetupUsed_ || resetDiagnostics_.bootSequence()!=PIXOVUE_EC21J_SETUP_BOOT ||
        settingsOpen_ || otaBusy_.load() || !ota::updateReady() || ota::bootPendingVerification() ||
        !trusted_.load() || links_.manualWifi.load() || !config_.wifiCount) return false;
    takeMutex(lock_,portMAX_DELAY);
    const bool unavailable=eewNotice_.activeCount || !eewConnected_.load() || eewGap_.load() ||
        seismicGap_ || (liveTsunami_ && liveTsunami_->areaCount);
    giveMutex(lock_);
    if (unavailable) return false;
    cellular::Config stored;
    const auto& cfg=settings_.cellular;
    if (!settingsStore_.readActiveCellular(stored) ||
        stored.mode!=cfg.mode || stored.preset!=cfg.preset || stored.gnssMode!=cfg.gnssMode ||
        stored.roamingAllowed!=cfg.roamingAllowed || stored.ltePaused!=cfg.ltePaused ||
        stored.fitLimit!=cfg.fitLimit || stored.monthlyLimitBytes!=cfg.monthlyLimitBytes ||
        std::strcmp(stored.customApn,cfg.customApn) ||
        !cellular::canEnableAutomatic(cfg,links_.view(),links_.modem(),links_.lastDiagnostic())) return false;

    // Never replace a settings group with defaults or overwrite an open draft.
    draft_=settings_;
    draft_.cellular.mode=cellular::LinkMode::Automatic;
    if (!settingsStore_.save(draft_)) {
      draft_.cellular.mode=cfg.mode;
      return false;
    }
    autoSetupUsed_=true;
    takeMutex(lock_,portMAX_DELAY);
    settings_.cellular.mode=draft_.cellular.mode;
    giveMutex(lock_);
    configureLinks();
    dirty_=true;
    return true;
  }
#endif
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
      bool authChanged=false;
#if PIXOVUE_EC21J_TEST_ONLY
      if (!overflow_ && !strcmp(serialLine_,"LTE SWITCH CONFIRM")) {
        takeMutex(lock_,portMAX_DELAY);
        const bool unavailable=eewNotice_.activeCount || !eewConnected_.load() || eewGap_.load() ||
            seismicGap_ || (liveTsunami_ && liveTsunami_->areaCount);
        giveMutex(lock_);
        if (unavailable) {
          platform_.serial().println("PIXOVUE ERR LTE GATE");
          cellular::wipe(serialLine_,sizeof serialLine_);
          serialSize_=0;
          continue;
        }
      }
#endif
      if (!overflow_ && std::strlen(serialLine_)==serialSize_ &&
          cellular::serial(links_,platform_.serial(),serialLine_,settingsOpen_,settingsStore_,draft_.cellular,settings_.cellular,&authChanged)) {
        if (authChanged) configureLinks(true);
        dirty_=true;
#if PIXOVUE_CELLULAR
      } else if (!overflow_ && std::string_view(serialLine_,serialSize_)=="LTE CONFIG") {
        printLinkConfig();
#if PIXOVUE_EC21J_SETUP_BOOT && PIXOVUE_EC21J_DIAL_APPROVED && !PIXOVUE_EC21J_TEST_ONLY
      } else if (!overflow_ && std::string_view(serialLine_,serialSize_)=="LTE AUTO CONFIRM") {
        platform_.serial().println(saveAutomaticLink()?"PIXOVUE OK LTE AUTO":"PIXOVUE ERR LTE AUTO");
#endif
#endif
      } else if (!overflow_ && !strcmp(serialLine_, "VERSION")) {
        const esp_app_desc_t* description = esp_app_get_description();
        platform_.serial().printf("PIXOVUE VERSION %s\n", description ? description->version : "unknown");
      } else if (!overflow_ && std::string_view(serialLine_, serialSize_) == "IMUSAMPLE") {
        // Observe the board without changing the saved mode or rotating a fixed screen.
        orientationSampleStart_ = now;
        samplingOrientation_ = true;
        platform_.serial().println("PIXOVUE IMU window_ms=5000");
      } else if (!overflow_ && std::string_view(serialLine_, serialSize_) == "ORIENTATIONSTATUS") {
        const auto sample = platform_.orientationSample();
        const auto g = sample.available ? sample.gravity : pixovue::GravityVector{};
        platform_.serial().printf("PIXOVUE ORIENTATION saved=%s effective=%s width=%d height=%d sampling=%u available=%u at_ms=%lu x_mg=%d y_mg=%d z_mg=%d\n",
            displayOrientationName(settings_.displayOrientation), displayOrientationName(platform_.orientation()),
            int(platform_.width()), int(platform_.height()), unsigned(samplingOrientation_), unsigned(sample.available),
            static_cast<unsigned long>(sample.atMs), int(g.x * 1000), int(g.y * 1000), int(g.z * 1000));
      } else if (!overflow_ && !strcmp(serialLine_, "OTASTATUS")) {
        const esp_app_desc_t* description = esp_app_get_description();
        ota::Offer offer{};
        takeMutex(lock_, portMAX_DELAY);
        offer = otaOffer_;
        const auto result = otaStatus_;
        const auto progress = otaProgress_;
        const bool offered = otaOfferValid_;
        giveMutex(lock_);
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
        takeMutex(lock_, portMAX_DELAY);
        matches = otaOfferValid_ && !strcmp(serialLine_ + 11, otaOffer_.version);
        giveMutex(lock_);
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
            cellular::disaster() ? "connected" : "offline", sceneName(controller_.scene()),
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
      else if (!overflow_ && !strcmp(serialLine_, "DAYPREVIEW")) {
        // Same five-minute wake window as a night-clock double tap.
        const bool awake=!settingsOpen_&&!diagnosticOpen_&&!otaBusy_.load()&&
          wifiUi_.page==miruba::WifiSettings::Page::Closed&&!eewDetail_&&!disasterDetail_&&
          !displayedAlerts_.count&&!recentQuakeBanner_&&!localQuakeBanner_&&
          !(displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled)&&
          controller_.beginDayOverride(millis());
        if(awake)dirty_=true;
        platform_.serial().printf("PIXOVUE DAYPREVIEW started=%u\n",unsigned(awake));
      }
      else if (!overflow_ && !strcmp(serialLine_, "SMARTSTATUS")) {
        size_t candidate=0;
        for(size_t i=0;i<kSceneCount;++i)if(available_[i]&&smartCachedInput_.priority[i]>smartCachedInput_.priority[candidate])candidate=i;
        platform_.serial().printf("PIXOVUE SMART enabled=%u scene=%s score=%u evidence=%lu suppressed=%u wait_sec=%lu last_shown_ms=%lu candidate=%s candidate_score=%u night_blocked=%u manual=%u paused=%u detail=%u\n",
          unsigned(settings_.smartRotation.enabled),sceneName(controller_.scene()),unsigned(controller_.smartPriority()),
          (unsigned long)controller_.smartEvidence(),unsigned(smartCachedInput_.suppressed),
          (unsigned long)controller_.smartStarvationSec(available_),
          (unsigned long)controller_.lastShownAt(controller_.scene()),sceneName(static_cast<SceneId>(candidate)),
          unsigned(smartCachedInput_.priority[candidate]),unsigned(controller_.smartNightBlocked()),unsigned(controller_.manual()),unsigned(controller_.paused()),unsigned(homeDetail_.active));
      }
      else if (!overflow_ && !strcmp(serialLine_, "RESETSTATUS")) {
        resetDiagnostics_.print(platform_.serial());
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
      } else if (!overflow_ && !strcmp(serialLine_,"TASKSTATUS")) {
        resetDiagnostics_.printTasks(platform_.serial());
      } else if (!overflow_ && !strcmp(serialLine_,"MEMSTATUS")) {
        resetDiagnostics_.printMemory(platform_.serial());
        wdt::printMemory(platform_.serial());
      } else if (!overflow_ && !strcmp(serialLine_,"CRASHQUEUE")) {
        resetDiagnostics_.printQueue(platform_.serial());
      } else if (!overflow_ && !strcmp(serialLine_,"CRASHLAST")) {
        resetDiagnostics_.printLastCrash(platform_.serial());
      } else if (!overflow_ && !strcmp(serialLine_,"CRASHID")) {
        resetDiagnostics_.deviceId(platform_.serial());
      } else if (!overflow_ && (!strcmp(serialLine_,"CRASHEXPORT") || !strcmp(serialLine_,"CRASHEXPORT LATEST"))) {
        const bool newest = !strcmp(serialLine_,"CRASHEXPORT LATEST");
        auto* json=static_cast<char*>(heap_caps_malloc(4097,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        char id[48]{};
        const size_t bytes=json?resetDiagnostics_.peekJson(json,4097,id,sizeof(id),newest):0;
        for(size_t i=0;i<bytes;i+=512)
          platform_.serial().printf("PIXOVUE EXPORT %u %.*s\n",unsigned(i),int(std::min<size_t>(512,bytes-i)),json+i);
        platform_.serial().printf("PIXOVUE EXPORT bytes=%u\n",unsigned(bytes));
        if(json)heap_caps_free(json);
      } else if (!overflow_ && (!strcmp(serialLine_,"WDTSTATUS") || !strcmp(serialLine_,"LCDSTATUS"))) {
        wdt::print(platform_.serial(),frameCount_);
        platform_.serial().printf("PIXOVUE LCDSTATUS submits=%u completed=%u timeout=%u stale=%u result=%u\n",
          unsigned(platform_.lcdSubmitCount()),unsigned(platform_.lcdCompleteCount()),
          unsigned(platform_.lcdTimeoutCount()),unsigned(platform_.lcdStaleCompletionCount()),unsigned(lcdResult_));
      } else if (!overflow_ && !strncmp(serialLine_,"WDTMETRICS ",11) &&
                 serialLine_[11]>='0' && serialLine_[11]<='7' && !serialLine_[12]) {
        wdt::printMetrics(platform_.serial(),serialLine_[11]-'0');
#endif
      } else if (!overflow_ && !strcmp(serialLine_, "CRASHSTATUS")) {
        resetDiagnostics_.printCrash(platform_.serial());
      }
#ifdef PIXOVUE_FIXTURE
      else if (!overflow_ && !strncmp(serialLine_,"DISASTER ",9)) {disasterFixture(serialLine_+9);platform_.serial().printf("PIXOVUE SYNTHETIC DISASTER OK selected_eew=%u selected_disaster=%u\n",unsigned(eewDetail_),unsigned(disasterDetail_));}
#endif
      else if (!overflow_ && !strcmp(serialLine_,"INFRASTATUS")) {
        takeMutex(lock_,portMAX_DELAY);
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
        platform_.serial().printf("PIXOVUE INFRA view=%u services=%u regions=%u events=%u page=%u http=%d no_response=%u mask=%x internal_largest=%lu logos=%u detail_ready=%u detail_failed=%u logo_targets=%u logo_ready=%u page_targets=%u page_ready=%u logo_downloads=%u logo_payload_bytes=%lu\n",unsigned(infraView_),unsigned(infraPublished_?infraPublished_->serviceCount:0),unsigned(infraPublished_?infraPublished_->regionCount:0),unsigned(infraPublished_?infraPublished_->eventCount:0),unsigned(pageStart/12+1),infraHttp_.load(),infraNoResponse_.load(),unsigned(ambientEnabledMask_.load()),(unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),unsigned(std::count_if(std::begin(infraLogos_),std::end(infraLogos_),[](auto const& entry){return bool(entry.bytes);})),unsigned(infraDetailReady_),unsigned(infraDetailFailed_),logoTargets,logoReady,pageTargets,pageReady,infraLogoDownloads_,static_cast<unsigned long>(payloadBytes));
        giveMutex(lock_);
      }
      else if (!overflow_ && !strcmp(serialLine_,"HEALTHSTATUS")) {
        takeMutex(lock_,portMAX_DELAY);
        const auto snapshot=internetHealthPublished_;
        const auto detail=internetHealthDetail_;
        const auto* family=detail&&!strcmp(detail->code,internetHealthCountry_)?(internetHealthIpv6_?&detail->v6.region:&detail->v4.region):nullptr;
        const auto windowEnd=detail&&!strcmp(detail->code,internetHealthCountry_)?(internetHealthIpv6_?detail->v6.windowEnd:detail->v4.windowEnd):0;
        const unsigned roots=family?unsigned(std::count_if(std::begin(family->roots),std::end(family->roots),[](const auto& root){return root.measurement!=0;})):0;
        platform_.serial().printf("PIXOVUE HEALTH enabled=%u countries=%u unavailable=%u stale=%u synthetic=%u selected=%s af=%u root=%u roots=%u quality=%u state=%u window_end=%lld fetched_at=%lld http=%d decoded=%u\n",
          unsigned(enabled(SceneId::InternetHealth)),unsigned(snapshot?snapshot->count:0),unsigned(!snapshot||snapshot->unavailable),unsigned(windowEnd&&time(nullptr)-windowEnd>1800),unsigned(snapshot&&snapshot->synthetic),internetHealthCountry_,internetHealthIpv6_?6u:4u,unsigned(internetHealthRoot_),roots,unsigned(family?family->quality:internet_health::Quality::Unknown),unsigned(family?family->state:internet_health::State::Unknown),static_cast<long long>(windowEnd),static_cast<long long>(snapshot?snapshot->fetchedAt:0),internetHealthHttp_.load(),unsigned(internetHealthDecoded_.load()));
        giveMutex(lock_);
      }
      else if(!overflow_&&!strcmp(serialLine_,"SPACEWEATHERSTATUS")){
        takeMutex(lock_,portMAX_DELAY);const auto snapshot=spaceAlertsPublished_;const auto settings=settings_.spaceWeatherAlerts;giveMutex(lock_);
        platform_.serial().printf("PIXOVUE SPACEWEATHER enabled=%u visual=%u sound=%u night_poll=%u http=%u decoded=%u revision=%lu coverage=%u synthetic=%u sources=%u active=%u recent=%u truncated=%u fetched=%lu failures=%lu\n",
          unsigned(settings.pollingEnabled),unsigned(settings.visualInterruptEnabled),unsigned(settings.soundEnabled),unsigned(settings.nightPolling),
          unsigned(spaceAlertsHttp_.load()),unsigned(spaceAlertsDecoded_.load()),static_cast<unsigned long>(snapshot?snapshot->revision:0),
          unsigned(snapshot?snapshot->coverage:spacealert::Coverage::Unknown),unsigned(snapshot&&snapshot->synthetic),unsigned(snapshot?snapshot->sourceCount:0),
          unsigned(snapshot?snapshot->activeCount:0),unsigned(snapshot?snapshot->recentCount:0),unsigned(snapshot&&snapshot->truncated),
          static_cast<unsigned long>(spaceAlertsLastFetchAt_.load()),static_cast<unsigned long>(spaceAlertsFailures_.load()));
        printSpaceAlertAudioStatus();
      }
#ifdef PIXOVUE_FIXTURE
      else if(!overflow_&&!strncmp(serialLine_,"INFRA ",6)){
        const char* name=serialLine_+6;
        const SceneId target=!strcmp(name,"WORLD")?SceneId::InfraWorld:SceneId::Infra;
        for(size_t i=0;i<settings_.rotation.size()&&controller_.scene()!=target;++i)controller_.previous(now,available_);
        if(!controller_.paused())controller_.togglePause(now);
        if(!strcmp(name,"LIST"))infraView_=infra::View::Services;
        else if(!strcmp(name,"WORLD"))infraView_=infra::View::World;
        else if(!strcmp(name,"AWS"))infraView_=infra::View::Aws;
        else if(!strcmp(name,"DETAIL")){takeMutex(lock_,portMAX_DELAY);if(infraDetailPublished_)openInfraDetailLocked(infraDetailPublished_->event.id,infra::View::Services);giveMutex(lock_);}
        dirty_=true;platform_.serial().println("PIXOVUE INFRA OK");
      }
#endif
      else if (!overflow_ && !strcmp(serialLine_,"AUDIOSTATUS")) {
        platform_.serial().printf("PIXOVUE AUDIO warning=%s samples=%lu custom_completed=%lu failed=%u\n",
            customWarningSamples_.load() ? "custom" : "synthetic",
            static_cast<unsigned long>(customWarningSamples_.load()),
            static_cast<unsigned long>(customWarningPlays_.load()), unsigned(chimeFailed_.load()));
      }
      else if (!overflow_ && !strcmp(serialLine_,"SEISMICSTATUS")) {
        takeMutex(lock_,portMAX_DELAY);
        const auto snapshot=seismic_;const auto live=liveTsunami_;
        const size_t active=eewNotice_.activeCount;
        const auto tombs=std::count_if(eewState_.tombstones.begin(),eewState_.tombstones.end(),[](const auto& t){return t.used;});
        const unsigned overflow=eewState_.overflowCount;
        const uint32_t selected=eewNotice_.event[0]?static_cast<uint32_t>(audioKey(eewNotice_.event,static_cast<uint8_t>(eewNotice_.kind),0)):0;
        const int64_t report=eewNotice_.reportedAt;const uint32_t receive=eewNotice_.received;
        const unsigned ledgerRecords=notificationLedger_.count;
        const auto deliveryCounts=notificationState_.counts;
        giveMutex(lock_);
        unsigned activeAreas=0;if(live)for(size_t i=0;i<live->areaCount;++i)if(ambient::tsunamiSeverity(live->areas[i]))++activeAreas;
        platform_.serial().printf("PIXOVUE SEISMIC clock=%u subscribed=%u generation=%u attempt=%u retry_ms=%u first=%s latest=%s pong_ms=%u data_ms=%u ticket_http=%d eew_gap=%u heartbeat_task=%u\n",unsigned(trusted_.load()),unsigned(eewConnected_.load()),socketGeneration_.load(),socketAttempt_.load(),socketRetryMs_.load(),socketFirstFailure_.load(),socketLatestFailure_.load(),socketLastPong_.load(),socketLastData_.load(),eewTicketStatus_.load(),unsigned(eewGap_.load()),unsigned(socketHeartbeatIndependent_.load()));
        platform_.serial().printf("PIXOVUE EEW accepted=%u duplicate=%u stale=%u invalid=%u cancel=%u conflict=%u active=%u tombstones=%u overflow=%u selected=%08x report=%lld receive_ms=%u\n",eewAccepted_.load(),eewDuplicate_.load(),eewStale_.load(),eewInvalid_.load(),eewCancel_.load(),eewConflict_.load(),unsigned(active),unsigned(tombs),overflow,selected,static_cast<long long>(report),receive);
        const bool confirmed=snapshot&&snapshot->tsunamiComplete&&!snapshot->meta.stale&&time(nullptr)<=snapshot->meta.expiresAt&&!seismicGap_&&(!live||!live->coveragePartial);
        platform_.serial().printf("PIXOVUE TSUNAMI active=%u held=%u expected=%u decoded=%u unknown=%u omitted=%u tombstones=%u conflict=%u coverage=%s request=%u applied=%u recovery_failed=%u gap=%u checked_at=%lld\n",activeAreas,unsigned(live?live->areaCount:0),unsigned(snapshot?snapshot->expectedAreas:0),unsigned(snapshot?snapshot->decodedAreas:0),unsigned(snapshot?snapshot->unknownAreas:0),unsigned(snapshot?snapshot->overflowAreas:0),unsigned(live?live->tombstoneCount:0),unsigned(live?live->conflicts:0),confirmed?"complete":snapshot?"partial":"unknown",seismicRequested_.load(),seismicApplied_.load(),seismicRecoveryFailed_.load(),unsigned(seismicGap_.load()),static_cast<long long>(snapshot?snapshot->tsunamiLastSuccessfulAt:0));
        platform_.serial().printf("PIXOVUE TSUNAMI_LIVE unknown=%u overflow=%u duplicate=%u conflict=%u report=%lld applied_ms=%u\n",seismicUnknownAreas_.load(),seismicParserOverflow_.load(),seismicParserDuplicate_.load(),seismicParserConflict_.load(),static_cast<long long>(live?live->reported:0),seismicAppliedAt_.load());
        for(int i=0;i<8;++i)platform_.serial().printf("PIXOVUE SEISMIC_QUEUE type=%d input=%u queued=%u processed=%u drop=%u\n",i,seismicInput_[i].load(),seismicQueued_[i].load(),seismicProcessed_[i].load(),seismicDropped_[i].load());
        platform_.serial().printf("PIXOVUE QUEUE bytes=%u critical_bytes=%u high=%u critical_high=%u alloc_fail=%u discarded_generation=%u\n",unsigned(seismicBytes_.load()),unsigned(criticalBytes_.load()),unsigned(seismicHighWater_.load()),unsigned(criticalHighWater_.load()),seismicAllocFailed_.load(),seismicOldGeneration_.load());
        platform_.serial().printf("PIXOVUE NOTIFICATION requested=%u queued=%u enqueue_fail=%u started=%u completed=%u interrupted=%u expired=%u failed=%u init_attempts=%u last=%08x\n",audioRequested_.load(),audioQueued_.load(),audioQueueFailed_.load(),audioStarted_.load(),audioCompleted_.load(),audioInterrupted_.load(),audioExpired_.load(),audioFailed_.load(),audioInitAttempts_.load(),audioLastId_.load());
        platform_.serial().printf("PIXOVUE NOTIFICATION_EXTRA suppressed=%u late_start=%u\n",audioSuppressed_.load(),audioLateStart_.load());
        platform_.serial().printf("PIXOVUE NOTIFICATION_LOGICAL requested=%u queued=%u starting=%u started=%u completed=%u interrupted=%u expired=%u failed=%u canceled=%u unknown=%u coalesced=%u\n",deliveryCounts.requested,deliveryCounts.queued,deliveryCounts.starting,deliveryCounts.started,deliveryCounts.completed,deliveryCounts.interrupted,deliveryCounts.expired,deliveryCounts.failed,deliveryCounts.canceled,deliveryCounts.unknown,deliveryCounts.coalesced);
        nvs_stats_t stats{};const bool statsOk=nvs_get_stats(nullptr,&stats)==ESP_OK;
        platform_.serial().printf("PIXOVUE LEDGER version=%u loaded=%u corrupt=%u full=%u writes=%u fail=%u unknown=%u bytes=%u records=%u pending=%u free_entries=%d boot_valid=%u uptime_ms=%u\n",eew::LedgerVersion,unsigned(ledgerLoaded_.load()),unsigned(ledgerCorrupt_.load()),unsigned(ledgerFull_.load()),ledgerWrites_.load(),ledgerFailures_.load(),ledgerUnknown_.load(),unsigned(sizeof(notificationLedger_)),ledgerRecords,unsigned(ledgerVersion_!=ledgerSaved_),statsOk?int(stats.free_entries):-1,unsigned(!ota::bootPendingVerification()),millis());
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
        const unsigned reason=eewReasonCode_.load();const char* reasonText=reason==1?"receiving":reason==2?"subscribing":reason==3?"disconnected":reason==4?"invalid-json":reason==5?"subscription-incomplete":reason==6?"pong-failed":reason==7?"transport-error":reason==8?"ticket-rejected":reason==9?"ticket-http-error":reason==10?"disabled":reason==11?"time-untrusted":reason==12?"endpoint-missing":reason==13?"auth-blocked":reason==14?"wifi-offline":reason==15?"server-closed":reason==16?"app-pong-timeout":"starting";
        platform_.serial().printf("PIXOVUE disaster_available=%u active=%u stale=%u detail=%u tab=%d eew=%s eew_reason=%s eew_http=%d eew_error=%u eew_detail=%u rendered=%s history_map=%u last_known=%u region_last_known=%u map_land_paths=%u map_observations=%u partial=%u fetched_at=%lld expires_at=%lld\n",unsigned(displayedAlerts_.meta.available),unsigned(displayedAlerts_.count),unsigned(!disasterFresh_),disasterDetail_,disasterTab_,eewConnected_?"connected":"offline",reasonText,eewTicketStatus_.load(),unsigned(eewTicketError_.load()),unsigned(eewDetail_),renderedView_,unsigned(historyMap_),unsigned(displayedAlerts_.lastKnown),unsigned(displayedRegion_.lastKnown),landPaths,observationCount,unsigned(displayedAlerts_.meta.partial),static_cast<long long>(displayedAlerts_.meta.fetchedAt),static_cast<long long>(displayedAlerts_.meta.expiresAt));
      } else if (!overflow_ && !strcmp(serialLine_, "MAPSTATUS")) {
        takeMutex(lock_, portMAX_DELAY);
        const bool ready = shared_.journeyMap && !strcmp(shared_.journey.mapId, shared_.journeyMapId);
        const auto bytes = ready ? shared_.journeyMapSize : 0;
        const auto points = shared_.journey.pointCount;
        const auto meta = shared_.journey.meta;
        giveMutex(lock_);
        platform_.serial().printf("PIXOVUE MAP ready=%d bytes=%lu points=%lu fetched_at=%lld expires_at=%lld\n", ready,
                                  (unsigned long)bytes, (unsigned long)points,
                                  (long long)meta.fetchedAt, (long long)meta.expiresAt);
      } else if (!overflow_ && !strcmp(serialLine_, "SCENESTATUS")) {
        const time_t now = time(nullptr);
        const std::string hour = localDate(now) + "T" + clockText(now);
        const auto date = localDate(now);
        unsigned hourly = 0, daily = 0, markets = 0, charts = 0, history = 0, trafficRoutes = 0;
        takeMutex(lock_, portMAX_DELAY);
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
        const auto gallery=galleryPublished_;
        const bool galleryDetailOpen=galleryDetailOpen_;
        const bool galleryImageReady=gallery&&galleryIndex_<gallery->count&&galleryImage_.id[0]&&
            !strcmp(galleryImage_.id,gallery->artworks[galleryIndex_].imageId);
        const unsigned galleryCount=gallery?gallery->count:0;
        const unsigned galleryExhibitionCount=galleryExhibitionCatalog_?galleryExhibitionCatalog_->exhibitionCount:0;
        const size_t galleryBytes=galleryImageReady?galleryImage_.bytes:0;
        const size_t galleryNextImageBytes=galleryNextImage_.pixels?galleryNextImage_.bytes:0;
        const size_t galleryNextJpegBytes=galleryNextJpeg_.bytes?galleryNextJpeg_.size:0;
        const bool matching=earth&&earthImage_&&earth->satellite.assetId[0]&&!strcmp(earth->satellite.assetId,earthImageId_);
        const size_t imageBytes=matching?earthImageSize_:0;
        giveMutex(lock_);
        platform_.serial().printf("PIXOVUE EARTH satellite=%u day_night=%u image_bytes=%u\n",
          unsigned(enabled(SceneId::Satellite)),unsigned(enabled(SceneId::DayNight)),unsigned(imageBytes));
        platform_.serial().printf("PIXOVUE SCENES hourly=%u daily=%u markets=%u charts=%u indoor=%d history=%u news=%u traffic_enabled=%d routes=%u\n",
                                  hourly, daily, markets, charts, indoor, history, news, trafficEnabled_.load(), trafficRoutes);
        platform_.serial().printf("PIXOVUE MONITORS earth=%d events=%u earth_at=%lld air=%d air_points=%u air_at=%lld space=%d kp=%d xray=%d solar_wind=%d aurora=%d space_at=%lld proton_valid=%u proton_pfu=%.6g proton_observed_at=%lld proton_history=%u nict_stations=%u\n",
          unsigned(earth&&earth->meta.available),unsigned(earth?earth->count:0),static_cast<long long>(earth?earth->meta.fetchedAt:0),
          unsigned(air&&air->meta.available),unsigned(air?air->count:0),static_cast<long long>(air?air->meta.fetchedAt:0),
          unsigned(space&&space->meta.available),unsigned(space&&space->kp.valid),unsigned(space&&space->xrayValid),unsigned(space&&space->solarWindValid),unsigned(space&&space->auroraValid),static_cast<long long>(space?space->meta.fetchedAt:0),
          unsigned(space&&space->protonValid),double(space&&space->protonValid?space->protonPfu:0),static_cast<long long>(space?space->protonObservedAt:0),unsigned(space?space->protonHistoryCount:0),unsigned(space&&space->nict.valid?space->nict.stationCount:0));
        platform_.serial().printf("PIXOVUE GALLERY enabled=%u available=%u works=%u selected=%u detail=%u image=%u image_bytes=%u next_pixels_bytes=%u next_jpeg_bytes=%u fetches=%u decodes=%u cache_hits=%u failures=%u exhibitions=%u catalog_http=%d catalog_error=%u catalog_decoded=%u image_http=%d image_error=%u\n",
          unsigned(settings_.gallery.enabled),unsigned(available_[static_cast<size_t>(SceneId::Gallery)]),galleryCount,
          unsigned(galleryIndex_),unsigned(galleryDetailOpen),unsigned(galleryImageReady),static_cast<unsigned>(galleryBytes),
          static_cast<unsigned>(galleryNextImageBytes),static_cast<unsigned>(galleryNextJpegBytes),galleryFetches_.load(),
          galleryImageDecodes_.load(),galleryNextCacheHits_.load(),galleryFailures_.load(),galleryExhibitionCount,
          galleryCatalogHttp_.load(),unsigned(galleryCatalogError_.load()),unsigned(galleryCatalogDecoded_.load()),
          galleryImageHttp_.load(),unsigned(galleryImageError_.load()));
      } else if (!overflow_ && !strcmp(serialLine_, "DAILYSTATUS")) {
        takeMutex(lock_,portMAX_DELAY);
        const auto rail=railwayPublished_;const auto fuel=fuelPricesPublished_;const auto living=costOfLivingPublished_;const auto outdoor=outdoorPublished_;
        unsigned cpiYoy=0;
        if(living){for(size_t i=0;i<living->cpiSeriesCount;++i)cpiYoy+=living->cpiSeries[i].yearOverYearValid;}
        platform_.serial().printf("PIXOVUE DAILY transit=%u transit_at=%lld coverage=%u national_events=%u region_routes=%u region_page=%u/%u favorites=%u registry=%u fuel=%u fuel_at=%lld products=%u comparison=%u history=%u cost=%u cost_at=%lld cards=%u cpi=%u cpi_history=%u cpi_yoy=%u selected_history=%u outdoor=%u outdoor_at=%lld hours=%u uv_days=%u wbgt=%u alert=%u query_revision=%lu rail_page=%lu\n",
          unsigned(enabled(SceneId::Transit)),static_cast<long long>(rail?rail->meta.fetchedAt:0),unsigned(rail?rail->coverageCount:0),unsigned(rail?rail->nationwideCount:0),unsigned(rail?rail->region.routeCount:0),unsigned(rail?rail->region.page+1:0),unsigned(rail?rail->region.pageCount:0),unsigned(rail?rail->favoriteRouteCount:0),unsigned(rail&&rail->staticRegistry.available),
          unsigned(enabled(SceneId::FuelPrices)),static_cast<long long>(fuel?fuel->meta.fetchedAt:0),unsigned(fuel?fuel->productCount:0),unsigned(fuel?fuel->comparisonCount:0),unsigned(fuel?fuel->historyCount:0),unsigned(enabled(SceneId::CostOfLiving)),static_cast<long long>(living?living->meta.fetchedAt:0),unsigned(living?living->cardCount:0),unsigned(living?living->cpiSeriesCount:0),unsigned(living?living->cpiHistoryCount:0),cpiYoy,unsigned(living?living->selectedSeries.count:0),unsigned(enabled(SceneId::OutdoorConditions)),static_cast<long long>(outdoor?outdoor->meta.fetchedAt:0),unsigned(outdoor?outdoor->weather.hourCount:0),unsigned(outdoor?outdoor->weather.dailyUvMaxCount:0),unsigned(outdoor&&outdoor->wbgtObserved.valueValid),unsigned(outdoor&&outdoor->alert.level[0]),static_cast<unsigned long>(dailyQueryRevision_.load()),static_cast<unsigned long>(dailyRailServerPage_.load()));
        giveMutex(lock_);
      } else if (!overflow_ && !strcmp(serialLine_, "TRAFFICSTATUS")) {
        takeMutex(lock_, portMAX_DELAY);
        const bool nearby = !strcmp(shared_.restrictions.common.profileId, "nearby");
        const unsigned nearbyCount = shared_.restrictions.roadCount;
        const bool counts = shared_.restrictions.hasCounts;
        giveMutex(lock_);
        platform_.serial().printf("PIXOVUE TRAFFIC profiles_http=%d routes_http=%d incidents_http=%d nearby=%d nearby_roads=%u counts=%d\n",
            0, 0, trafficIncidentsHttp_.load(), nearby, nearbyCount, counts);
      } else if (!overflow_ && !strcmp(serialLine_, "COSTSTATUS")) {
        platform_.serial().printf("PIXOVUE COST ready=%d enabled=%d\n",
                                   available_[static_cast<unsigned>(SceneId::Cost)], enabled(SceneId::Cost));
      } else if (!overflow_ && !strcmp(serialLine_, "SETTINGSRESAVE")) {
        const bool saved=settingsStore_.save(settings_);
        platform_.serial().printf("PIXOVUE SETTINGS resave=%u stage=%s attempt=%u\n",unsigned(saved),settingsStore_.lastSaveStage(),unsigned(settingsStore_.lastSaveAttempt()));
      } else if (!overflow_ && !strcmp(serialLine_, "SETTINGSSTATUS")) {
        nvs_stats_t stats{};
        const bool statsOk=nvs_get_stats(nullptr,&stats)==ESP_OK;
        Preferences storage;
        uint8_t active=0;
        size_t baseA=0,baseB=0,extensionA=0,extensionB=0;
        if(storage.begin("pixovue",true)){
          active=storage.getUChar("active",0);
          baseA=storage.getBytesLength("a");
          baseB=storage.getBytesLength("b");
          extensionA=storage.getBytesLength("xa");
          extensionB=storage.getBytesLength("xb");
          storage.end();
        }
        platform_.serial().printf("PIXOVUE SETTINGS stage=%s attempt=%u legacy_bytes=%u extension_bytes=%u active=%u base_a=%u base_b=%u extension_a=%u extension_b=%u nvs_available=%d nvs_used=%d stack_free=%u\n",
          settingsStore_.lastSaveStage(),unsigned(settingsStore_.lastSaveAttempt()),unsigned(settingsStore_.lastLegacyBytes()),unsigned(settingsStore_.lastExtensionBytes()),
          unsigned(active),unsigned(baseA),unsigned(baseB),unsigned(extensionA),unsigned(extensionB),
          statsOk?int(stats.available_entries):-1,statsOk?int(stats.used_entries):-1,
          unsigned(uxTaskGetStackHighWaterMark(nullptr)));
      } else if (!overflow_ && !strcmp(serialLine_, "DEVICESTATUS")) {
        const auto battery = platform_.battery();
        platform_.serial().printf("PIXOVUE DEVICE battery=%d charging=%d wifi=%s bars=%d mini_time=%d battery_raw=%d battery_mv=%d usb_mv=%d external_power=%d\n",
                                  deviceStatus_.batteryPercent, deviceStatus_.charging,
                                  deviceStatus_.wifiConnected ? "connected" : "offline",
                                  deviceStatus_.wifiBars, deviceStatus_.showTime,
                                  battery.percent, battery.millivolts, battery.usbMillivolts, battery.externalPower);
#if PIXOVUE_CELLULAR && PIXOVUE_EC21J_TEST_ONLY
        // Report the submitted overlay only. Do not echo an arbitrary modem string.
        const auto& name = drawnDeviceStatus_.cellularCarrier;
        const char* carrier = name == "docomo" || name == "au" || name == "SoftBank" || name == "Rakuten"
            ? name.c_str() : name.empty() ? "none" : "other";
        const bool visible = deviceStatusDrawn_ && drawnDeviceStatus_.cellularSignalVisible;
        platform_.serial().printf("PIXOVUE RADIO visible=%d bars=%d carrier=%s lte=%d\n",
            visible, visible ? drawnDeviceStatus_.cellularSignalBars : -1, visible ? carrier : "none",
            deviceStatusDrawn_ && drawnDeviceStatus_.lte);
#endif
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
          orientationPreview_.confirm();
          restoreOrientation_ = DisplayOrientation::Auto;
          orientationFilter_.resetCandidate();
          configureLinks();
          controller_.apply(settings_);
          refreshSceneSettings();
          dirty_ = true;
          platform_.serial().println("PIXOVUE OK");
        } else
          platform_.serial().println("PIXOVUE ERR SETTINGS");
      } else
        platform_.serial().println("PIXOVUE ERR COMMAND");
      cellular::wipe(serialLine_,sizeof serialLine_);
      serialSize_ = 0;
      overflow_ = false;
    }
  }
  bool newsItemValid(const ambient::News::Item& item, time_t now) const {
    return item.id[0] && notExpired(item.ingestedAt, now, 86400);
  }
  const ambient::News::Item* currentNews(time_t now) const {
    const auto& selected=newsReader_.current();
    return newsItemValid(selected,now)?&selected:nullptr;
  }
  void selectNewsLocked(time_t now) {
    newsOffset_=0;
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
      newsReader_.open(*selected);
      strlcpy(newsSeen_[newsSeenCount_++], selected->id, sizeof newsSeen_[0]);
    } else newsReader_.clear();
  }
  bool turnNewsPage(bool portrait,int x,int y,bool automatic=false) {
    if(!automatic&&!news_layout::pageButton(portrait,false).contains(x,y)&&
       !news_layout::pageButton(portrait,true).contains(x,y))return false;
    takeMutex(lock_,portMAX_DELAY);
    const auto* item=currentNews(time(nullptr));
    const std::string title=item?item->title:"",summary=item?item->summary:"";
    const auto offset=newsOffset_;
    giveMutex(lock_);
    if(summary.empty())return false;
    const auto page=news_layout::paginate(title,summary,offset,portrait);
    takeMutex(lock_,portMAX_DELAY);
    const auto* current=currentNews(time(nullptr));
    bool changed=false;
    if(current&&summary==current->summary&&title==current->title&&offset==newsOffset_){
      changed=automatic?news_layout::advance(page,newsOffset_):
                        news_layout::turn(page,portrait,x,y,newsOffset_);
      if(changed)newsReader_.cancelWait();
      else {
        const bool forward=automatic||news_layout::pageButton(portrait,true).contains(x,y);
        changed=newsReader_.seek(forward,automatic,newsOffset_);
        if(changed&&newsReader_.waiting())newsWaitAt_=millis();
      }
    }
    giveMutex(lock_);
    return changed;
  }
  void changeNews(time_t now) {
    takeMutex(lock_, portMAX_DELAY);
    selectNewsLocked(now);
    giveMutex(lock_);
  }
  void availability(time_t now) {
    std::fill(std::begin(available_), std::end(available_), false);
    available_[0] = true;
    available_[static_cast<unsigned>(SceneId::InternetHealth)] = enabled(SceneId::InternetHealth);
    available_[static_cast<unsigned>(SceneId::Earth)] = enabled(SceneId::Earth);
    available_[static_cast<unsigned>(SceneId::Satellite)] = enabled(SceneId::Satellite);
    available_[static_cast<unsigned>(SceneId::DayNight)] = enabled(SceneId::DayNight)&&trusted_;
    available_[static_cast<unsigned>(SceneId::AirQuality)] = enabled(SceneId::AirQuality);
    available_[static_cast<unsigned>(SceneId::SpaceWeather)] = enabled(SceneId::SpaceWeather);
    available_[static_cast<unsigned>(SceneId::Transit)] = enabled(SceneId::Transit);
    available_[static_cast<unsigned>(SceneId::FuelPrices)] = enabled(SceneId::FuelPrices);
    available_[static_cast<unsigned>(SceneId::CostOfLiving)] = enabled(SceneId::CostOfLiving);
    available_[static_cast<unsigned>(SceneId::OutdoorConditions)] = enabled(SceneId::OutdoorConditions);
    available_[static_cast<unsigned>(SceneId::Gallery)] = enabled(SceneId::Gallery) && settings_.gallery.enabled;
#ifdef PIXOVUE_FIXTURE
    std::fill(std::begin(available_), std::end(available_), true);
    controller_.setInfraPageCount(1+(infraPublished_?infra::incidentCount(*infraPublished_):0));
    return;
#endif
    if (!trusted_) return;
    takeMutex(lock_, portMAX_DELAY);
    available_[static_cast<unsigned>(SceneId::Infra)] = enabled(SceneId::Infra);
    available_[static_cast<unsigned>(SceneId::InfraWorld)] = bool(infraPublished_);
    const bool expired=infraLastGood_&&millis()-infraLastGood_>120000;
    controller_.setInfraPageCount(1+(infraPublished_&&!expired?infra::incidentCount(*infraPublished_):0));
    const auto& weather = shared_.weather;
    const auto& board = shared_.board;
    const bool weatherUsable=home::usableWeather(weather,shared_.weatherMeta,now);
    available_[1] = weatherUsable && (weather.current.valid || weather.hourlyCount || weather.current.hasHumidity);
    const auto date = localDate(now);
    for (unsigned i = 0; i < weather.dailyCount; ++i)
      if (date <= weather.daily[i].date && weatherUsable && !shared_.weatherMeta.stale && now<=shared_.weatherMeta.expiresAt)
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
    available_[5]=!ambientAuthBlocked_&&currentNews(now)!=nullptr;
    if (!ambientAuthBlocked_&&news.meta.available && notExpired(news.meta.fetchedAt, now, 3600))
      for (unsigned i = 0; i < news.itemCount; ++i)
        available_[5] |= newsItemValid(news.items[i], now);
    const auto& journey = shared_.journey;
    available_[6] = !ambientAuthBlocked_ && journey.meta.available && notExpired(journey.meta.fetchedAt, now, 3600) && date == journey.date;
    available_[static_cast<unsigned>(SceneId::MyInfra)] = enabled(SceneId::MyInfra) && !ambientAuthBlocked_ &&
        myInfraPublished_ && myInfraPublished_->meta.available;
    const auto& astro = shared_.astronomy;
    available_[8] = astro.meta.available && notExpired(astro.meta.fetchedAt, now, 86400) && date == astro.date &&
                    (astro.sunriseValid || astro.sunsetValid || astro.moonAgeValid || astro.moonriseAt || astro.moonsetAt);
    const auto& cost = shared_.cost;
    available_[static_cast<unsigned>(SceneId::Cost)] = !ambientAuthBlocked_ && cost.meta.available && date == cost.date &&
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
    giveMutex(lock_);
  }
  SmartRotationInput smartRotationInput(time_t now,uint32_t monotonic) {
    PX_TIME(Smart);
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
    takeMutex(lock_, portMAX_DELAY);
    input.suppressed = uiSuppressed || seismicInterrupt_;
    const auto revision = [](const char* text) {
      uint32_t hash = 2166136261u;
      for (const unsigned char* at = reinterpret_cast<const unsigned char*>(text); at && *at; ++at)
        hash = (hash ^ *at) * 16777619u;
      return hash ? hash : 1u;
    };
    const size_t weatherId = static_cast<size_t>(enabled(SceneId::Weather)?SceneId::Weather:SceneId::Forecast);
    if (config.precipitation && available_[weatherId] && !shared_.weatherMeta.stale &&
        now<=shared_.weatherMeta.expiresAt && notExpired(shared_.weatherMeta.fetchedAt,now,3600)) {
      unsigned qualifying = 0;
      uint32_t evidence = 0;
      for (unsigned i = 0; i < shared_.weather.hourlyCount; ++i) {
        const auto& hour = shared_.weather.hourly[i];
        if (hour.hasPrecipitation && hour.precipitationPct >= 70 && hour.at >= now && hour.at <= now + 3600) {
          ++qualifying;
          evidence ^= revision(hour.time) ^ hour.precipitationPct;
        }
      }
      if (qualifying >= 1) {
        input.priority[weatherId] = 55;
        input.evidence[weatherId] = evidence ? evidence : 1;
        input.reason[weatherId] = SmartReason::Precipitation;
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
        input.reason[id] = SmartReason::ServiceOutage;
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
          input.priority[id]=50;input.evidence[id]=static_cast<uint32_t>(smartAqi_.lastBucket+1);input.reason[id]=SmartReason::AirQuality;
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
          input.priority[id]=20;input.evidence[id]=smartEarthEvidence_;input.reason[id]=SmartReason::EarthEvent;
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
        input.reason[id] = SmartReason::SpaceWeather;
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
      if(config.transitDisruption&&localEvidence){const size_t id=static_cast<size_t>(SceneId::Transit);input.priority[id]=75;input.evidence[id]=localEvidence;input.reason[id]=SmartReason::RegionalRailDisruption;}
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
        const size_t id=static_cast<size_t>(SceneId::Transit);if(input.priority[id]<55){input.priority[id]=55;input.evidence[id]=smartTransitPendingNationalEvidence_;input.reason[id]=SmartReason::NationwideRailUpdate;}}
    }
    auto dailyRevision=[&](const char* text,unsigned slot,SceneId scene,bool enabledRule,const dailydata::PayloadMeta& meta){
      if(!enabledRule||meta.status!=dailydata::Status::Fresh||!meta.fetchedAt||!notExpired(meta.fetchedAt,now,48*3600))return;
      const uint32_t current=revision(text);if(smartDailyEvidence_[slot]&&smartDailyEvidence_[slot]!=current){smartDailyPendingEvidence_[slot]=current;smartDailyPendingAt_[slot]=now;}
      smartDailyEvidence_[slot]=current;
      if(smartDailyPendingEvidence_[slot]&&controller_.scene()==scene&&controller_.smartEvidence()==smartDailyPendingEvidence_[slot])smartDailyPendingEvidence_[slot]=0;
      if(smartDailyPendingEvidence_[slot]&&now-smartDailyPendingAt_[slot]<=48*3600){const size_t id=static_cast<size_t>(scene);
        input.priority[id]=std::max<uint8_t>(input.priority[id],20);input.evidence[id]=smartDailyPendingEvidence_[slot];input.reason[id]=slot==0?SmartReason::FuelPriceUpdate:SmartReason::CostUpdate;}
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
        input.evidence[id]=validOutdoorAlert?revision(outdoorPublished_->alert.meta.revision):static_cast<uint32_t>(smartOutdoorObservedAt_);if(!input.evidence[id])input.evidence[id]=1;input.reason[id]=validOutdoorAlert?SmartReason::OutdoorAlert:SmartReason::ExtremeHeat;}
    }else{smartOutdoorHighCount_=0;smartOutdoorLowCount_=0;smartOutdoorExtremeActive_=false;}
    if(config.outdoorForecast&&outdoorPublished_&&outdoorPublished_->wbgtMeta.status==dailydata::Status::Fresh&&
       notExpired(outdoorPublished_->wbgtMeta.fetchedAt,now,6*3600)){
      for(size_t i=0;i<outdoorPublished_->wbgtForecastCount;++i){const auto& point=outdoorPublished_->wbgtForecast[i];
        if(point.meta.status!=dailydata::Status::Fresh||!point.valueValid||point.time<now+3600||point.time>now+3*3600||point.value<settings_.smartRotation.outdoorForecastThreshold)continue;
        const size_t id=static_cast<size_t>(SceneId::OutdoorConditions);if(input.priority[id]<40){input.priority[id]=40;
          input.evidence[id]=(static_cast<uint32_t>(point.time)^static_cast<uint32_t>(point.time>>32)^static_cast<uint32_t>(point.value*10));if(!input.evidence[id])input.evidence[id]=1;input.reason[id]=SmartReason::OutdoorForecast;}break;
      }
    }
    const auto stamp=trusted_&&now>0?uint32_t(now):0;
    if(config.profilesEnabled && config.journey && available_[6] && journeyPublished_ && stamp &&
       journeyPublished_->extrasValid && journeyPublished_->extras.acceptedSegments.valid &&
       !journeyPublished_->base.meta.stale && now<journeyPublished_->base.meta.expiresAt){
      const auto observed=journeyPublished_->base.meta.observedAt;
      profileMotion_.update(uint32_t(observed),(stamp+32400u)/86400u,
          uint32_t(journeyPublished_->extras.acceptedSegments.value),observed>0&&observed<=now&&now-observed<=1800);
    }else profileMotion_={};
    if(config.profilesEnabled && config.infraAnomaly && available_[static_cast<size_t>(SceneId::MyInfra)] && stamp &&
       myInfraPublished_ && !myInfraPublished_->meta.stale && now<myInfraPublished_->meta.expiresAt){
      for(size_t i=0;i<myInfraPublished_->serviceCount;++i){
        const auto& row=myInfraPublished_->services[i];
        int64_t expiry=0;
        if(!home_services::attention(row.state)||!ambient::isoEpoch(row.expiresAt,expiry)||now>=expiry)continue;
        const auto id=static_cast<size_t>(SceneId::MyInfra);
        input.reason[id]=SmartReason::OwnService;
        input.priority[id]=60;
        input.evidence[id]=(revision(row.id)^revision(row.reasonCode)^uint32_t(row.state))|1u;
        break;
      }
    }
    if(config.profilesEnabled && stamp && available_[static_cast<size_t>(SceneId::Cost)] &&
       costPublished_ && v2::current(costPublished_->base.meta,now)){
      const auto& cost=*costPublished_;
      for(size_t i=0;i<cost.alertCount;++i){
        const auto& alert=cost.criticalAlerts[i];
        if(alert.state!=home_services::CostV2::AlertState::Active||!alert.startedAtValid||alert.endedAtValid)continue;
        const auto id=static_cast<size_t>(SceneId::Cost);
        input.reason[id]=SmartReason::UsageAlert;
        input.priority[id]=60;
        input.evidence[id]=(revision(alert.id)^revision(alert.startedAt))|1u;
        break;
      }
    }
    weightProfile(input,activeProfile(config,stamp,profileMotion_.moving,controller_.scheduledNight()),stamp,config);
    giveMutex(lock_);
    smartCachedInput_=input;
    return input;
  }
  Data snapshot(time_t now) {
    PX_TIME(Snapshot);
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
    d.nightWake = controller_.wakeBoost();
#ifdef PIXOVUE_FIXTURE
    return d;
#endif
    takeMutex(lock_, portMAX_DELAY);
    const auto& b = shared_.board;
    const auto& tr = shared_.traffic;
    const auto scene = controller_.scene();
    const bool weatherFrame = home::usesWeatherData(scene);
    const bool weatherAllowed = !ambientAuthBlocked_ && (ambientEnabledMask_.load() & home::weatherMask);
    const auto weatherMeta = shared_.weatherMeta;
    if (weatherFrame) weatherFrame_ = shared_.weather;
    if (scene == SceneId::Indoor) indoorFrame_ = shared_.indoor;
    static constexpr const char* marketNames[] = {"日経平均", "TOPIX",     "S&P 500",  "NASDAQ",     "SOX",
                             "VIX",      "USD / JPY", "ダウ平均", "NASDAQ 100", "NYSE FANG+"};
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
      d.marketName = marketNames[static_cast<unsigned>(q.id)];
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
    if (scene==SceneId::Markets && available_[3]) {
      size_t used=0;
      for (unsigned i=0; i<b.quoteCount && used<d.relatedQuotes.size(); ++i) {
        const auto& q=b.quotes[i];
        if (i==selected || !q.hasPrice || unsigned(q.id)>=std::size(marketNames)) continue;
        d.relatedQuotes[used++]={marketNames[unsigned(q.id)],
          q.hasAsOf?marketTimestamp(q.asOf):marketDate(q.day),q.price/10000.0,q.changeBp/100.0,q.hasChange};
      }
    }
    if (available_[5] && controller_.scene() == SceneId::News) {
      if (!currentNews(now)) selectNewsLocked(now);
      if (const auto* item = currentNews(now)) {
        d.newsOffset = newsOffset_;
        d.newsExcerpt = item->excerpt;
        d.newsPart=item->part;
        d.newsParts=item->parts;
        d.newsNotice=newsReader_.notice();
        d.headline = item->title;
        d.summary = item->summary;
        d.publisher = std::string(item->publisher) + "　取込 " + clockText(item->ingestedAt);
        if (isPortrait(platform_.orientation()) && item->publishedAt>0)
          d.publisher=std::string(item->publisher)+"　発表 "+clockText(item->publishedAt);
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
      if (astro.moonriseAt) d.moonrise = clockText(*astro.moonriseAt);
      if (astro.moonsetAt) d.moonset = clockText(*astro.moonsetAt);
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
    if (available_[7] && !ambientAuthBlocked_) {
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
        d.trafficLocation = home::locationFreshness(trusted_ ? now : 0, nearby.locationAt);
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
    giveMutex(lock_);
    const auto epoch = trusted_ ? now : 0;
    if (weatherFrame) home::populateWeather(d,weatherFrame_,weatherMeta,epoch,weatherAllowed);
    if (scene == SceneId::Indoor && available_[4]) {
      home::populateIndoor(d,indoorFrame_,epoch,weatherFrame_.observedAtEpoch,
                           home::confirmedSite(settings_.daily,weatherFrame_,legacySiteLocality_),weatherAllowed,
                           settings_.daily.indoorWeatherSameSite);
      if (std::isfinite(d.indoorOutdoorDelta) && weatherFrame_.version==1 && legacySiteLocality_.empty())
        legacySiteLocality_=weatherFrame_.location;
      if (std::isfinite(d.indoorOutdoorDelta) && weatherFrame_.siteId[0] &&
          !settings_.daily.indoorSiteId[0] && !settingsOpen_) {
        takeMutex(lock_,portMAX_DELAY);
        std::memcpy(settings_.daily.indoorSiteId,weatherFrame_.siteId,sizeof(weatherFrame_.siteId));
        giveMutex(lock_);
        legacySiteLocality_.clear();
        saveSiteBinding_=true;
      }
    }
    return d;
  }
  void changeMarket() {
    takeMutex(lock_, portMAX_DELAY);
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
    giveMutex(lock_);
  }
  // A timed-out DPI transaction still owns its source. Keep networking,
  // alerts, serial diagnostics and OTA servicing alive while scanout is isolated.
  uint8_t lcdResult_ = 0;
  uint32_t lcdRetryAt_ = 0;
  bool canDraw(uint32_t now) {
    if ((lcdRetryAt_ && int32_t(now-lcdRetryAt_)<0) || !platform_.canRender()) return false;
    lcdRetryAt_ = 0;
    return true;
  }
  bool submitFrame() { return submitFrame(0,0,platform_.width(),platform_.height()); }
  bool submitFrame(int x,int y,int width,int height) {
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    const bool full = !x && !y && width == platform_.width() && height == platform_.height();
    wdt::stage(resetdiag::TaskId::lcd,52,full?1:2);
    const auto start=wdt::now();
#endif
    lcdResult_=uint8_t(platform_.update(x,y,width,height));
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    wdt::finish(full?wdt::Full:wdt::Partial,start);
    wdt::submits=platform_.lcdSubmitCount(); wdt::completed=platform_.lcdCompleteCount();
    wdt::stage(resetdiag::TaskId::lcd,53,lcdResult_);
#endif
    if (!platform_.lastUpdateOk()) {
      // A rejected/timed-out first scanout must not leave the input transform
      // on an unseen orientation. Restore only after canRender releases DMA.
      if (isFixedOrientation(priorOrientation_)) {
        revertOrientation();
        restoreOrientation_=priorOrientation_;
        priorOrientation_=DisplayOrientation::Auto;
        editNotice_="画面転送に失敗しました。元の向きに戻します";
      }
      dirty_=true;
      galleryVisible_=false;
      deviceStatusDrawn_=false;
      spaceHomeCanPatch_=false;
      renderResources_.invalidateClock();
      renderResources_.invalidateStatus();
      renderResources_.mapValid=false;
      lcdRetryAt_=millis()+500;
      return false;
    }
    priorOrientation_=DisplayOrientation::Auto;
    return true;
  }
  home::Rect otaCancelButton() const {
    return portraitDisplay() ? portrait_settings::kOtaStop : observatory::kOtaStop;
  }
  void drawOtaInstallScreen(uint32_t now) {
    if (!canDraw(now)) return;
    ota::Offer offer{};
    ota::Progress progress{};
    takeMutex(lock_, portMAX_DELAY);
    offer = otaOffer_;
    progress = otaProgress_;
    giveMutex(lock_);
    const unsigned percent = progress.total ? std::min<uint64_t>(100, uint64_t(progress.received) * 100 / progress.total) : 0;
    const bool first = !otaScreenDrawn_;
    const bool stageChanged = progress.stage != otaScreenStage_;
    if (!first && !stageChanged && (now - otaScreenAt_ < 1500 || percent == otaScreenPercent_)) return;

    DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering,
                         controller_.scene(), false);
    if(first){
      renderResources_.invalidateClock();
      renderResources_.invalidateStatus();
      deviceStatusDrawn_=false;
    }
    const bool vertical=portraitDisplay();
    const bool downloading=progress.stage==ota::Stage::Downloading;
    const char* stage=downloading?"ダウンロード・書き込み中":otaStageText(progress.stage);
    const bool meterOnly=!first&&!stageChanged;
    const auto b=meterOnly?observatory::otaMeterRegion(vertical):
                           vertical?portrait_settings::kOtaProgress:observatory::kOtaProgress;
    if(meterOnly)observatory::updateMeter(canvas,stage,percent,vertical);
    else observatory::updateProgress(canvas,offer.version,stage,percent,downloading,first,vertical);
    if(!(first?submitFrame():submitFrame(b.x,b.y,b.w,b.h)))return;
    renderedView_ = "ota";
    otaScreenDrawn_ = true;
    otaScreenReady_ = true;
    otaScreenAt_ = now;
    otaScreenPercent_ = percent;
    otaScreenStage_ = progress.stage;
  }

  void drawProfile(DisplayCanvas& c) {
    const auto& cfg=draft_.smartRotation;
    const auto stamp=trusted_?uint32_t(time(nullptr)):0;
    v2::RotationView view;
    view.enabled=cfg.enabled&&cfg.profilesEnabled;
    view.automatic=cfg.automatic;
    takeMutex(lock_,portMAX_DELAY);
    const bool moving=profileMotion_.moving;
    giveMutex(lock_);
    const bool manual=stamp&&cfg.untilEpoch>stamp&&cfg.profile!=SmartProfile::Automatic;
    view.profile=manual?cfg.profile:activeProfile(cfg,stamp,moving,controller_.scheduledNight());
    if(manual)view.until=clockText(cfg.untilEpoch);
    view.reason=!stamp?"時刻未確認":!cfg.automatic?"従来の順序":moving?"移動区間を連続確認":"曜日と時刻で選択";
    SmartRotationInput preview{};
    weightProfile(preview,view.profile,stamp,cfg);
    for(const auto& e:draft_.rotation){
      const auto id=static_cast<size_t>(e.id);
      if(id<kSceneCount&&e.enabled&&available_[id]&&preview.priority[id]&&view.candidateCount<view.candidates.size())
        view.candidates[view.candidateCount++]=settings_style::settingsSceneLabel(e.id);
    }
    const bool dark=draft_.theme==Theme::Dark||(draft_.theme==Theme::Auto&&controller_.scheduledNight());
    home::background(c,home::Tone::Green,dark);
    if (portraitDisplay()) portrait_settings::profile(c,view);
    else portrait_settings::profileLandscape(c,view);
  }
  void editProfile(int x,int y){
    auto& cfg=draft_.smartRotation;
    const auto stamp=trusted_?uint32_t(time(nullptr)):0;
    switch(v2::rotationTap(x,y)){
      case v2::TapAction::Close:profileOpen_=false;return;
      case v2::TapAction::SelectProfile:
        if(!cfg.enabled||!cfg.profilesEnabled){
          cfg.enabled=cfg.profilesEnabled=cfg.automatic=true;
          cfg.profile=SmartProfile::Automatic;
        }else if(cfg.profile==SmartProfile::Evening||!stamp){
          cfg.profilesEnabled=false;
          cfg.profile=SmartProfile::Automatic;
        }else {
          cfg.profile=static_cast<SmartProfile>(static_cast<unsigned>(cfg.profile)+1);
        }
        break;
      case v2::TapAction::SelectDuration:
        if(!stamp||!cfg.profilesEnabled||cfg.profile==SmartProfile::Automatic)return;
        profileHours_=profileHours_==1?3:profileHours_==3?6:1;
        break;
      case v2::TapAction::ToggleAutomatic:cfg.automatic=!cfg.automatic;return;
      default:return;
    }
    cfg.untilEpoch=cfg.profile==SmartProfile::Automatic?0:stamp+3600u*profileHours_;
  }
  void drawSettings(DisplayCanvas& c) {
    if(discardSettingsOpen_){settings_style::discardDialog(c,portraitDisplay());return;}
    if(settingsPage_==8&&profileOpen_){drawProfile(c);return;}
    const bool portrait = portraitDisplay();
    if (settingsPage_ == display_orientation_controls::kPage) {
      display_orientation_controls::draw(c,portrait,draft_.displayOrientation,platform_.orientation(),
          orientationSensorAvailable_,orientationPreview_,millis(),editNotice_);
      return;
    }
    if(portrait)portrait_settings::header(c,settingsPage_);
    else settings_style::header(c,settingsPage_);
    if (settingsPage_==settings_navigation::kCommunicationPage || settingsPage_==settings_navigation::kLocationPage) {
      cellular::drawLink(links_,c,settingsPage_,draft_.cellular,settings_.cellular,showLocalFix_,portrait);
    } else if (settingsPage_ == 7) {
      ota::Offer offered{};
      ota::Progress progress{};
      ota::Status status{};
      bool offerValid = false;
      takeMutex(lock_, portMAX_DELAY);
      offered = otaOffer_;
      progress = otaProgress_;
      status = otaStatus_;
      offerValid = otaOfferValid_;
      giveMutex(lock_);
      const esp_app_desc_t* running = esp_app_get_description();
      if(!ota::previousSlotVersion(otaPreviousVersion_))otaPreviousVersion_[0]=0;
      (portrait ? portrait_settings::updatePage : settings_style::updatePage)(c,{running?running->version:"unknown",int(platform_.colorBits()),
        {offered.version,offered.profile,offered.size},otaBusy_.load()||otaAction_.load()!=OtaAction::None,
        offerValid,otaStageText(progress.stage),otaStatusText(status),progress.received,progress.total,
        otaBusy_.load()&&progress.stage==ota::Stage::Downloading,otaPreviousVersion_,otaConfirmOpen_,otaRollbackConfirmOpen_});
    }
    else {
      takeMutex(lock_,portMAX_DELAY);
      const std::string status=shared_.status;
      giveMutex(lock_);
      (portrait ? portrait_settings::content : settings_style::content)(c,settingsPage_,draft_,available_,{
        chimeFailed_,bool(customWarningSamples_.load()),bool(eewEnabled_),bool(eewConnected_),
        int(platform_.colorBits()),ambientAuthBlocked_?"認証要確認":ambientEndpoint_.configured()?"設定済み":"未接続",status.c_str(),controller_.scheduledNight(),bool(eewGap_.load()),eewReasonCode_==2});
    }
    if (settingsPage_ == 1) display_orientation_controls::drawEntry(c,portrait,draft_.displayOrientation);
    if(settingsPage_==7&&(otaConfirmOpen_||otaRollbackConfirmOpen_))return;
    if(portrait)portrait_settings::footer(c,settingsPage_,editNotice_);
    else settings_style::footer(c,settingsPage_,editNotice_);
  }
  void changeSettings(int x, int y, uint32_t now) {
    editAt_ = now;
    dirty_ = true;
    editNotice_ = "";
    namespace controls = display_orientation_controls;
    const bool portrait = portraitDisplay();
    if(discardSettingsOpen_){
      if(settings_style::discardChoice(portrait,false).contains(x,y))discardSettingsOpen_=false;
      else if(settings_style::discardChoice(portrait,true).contains(x,y)){
        discardSettingsOpen_=false;
        settingsOpen_=false;
      }
      return;
    }
    if (settingsPage_ == 1 && controls::entryRect(portrait).contains(x,y)) {
      previewAuto_ = false;
      settingsPage_ = controls::kPage;
      return;
    }
    if (settingsPage_ == controls::kPage) {
      if (orientationPreview_.active() && !orientationPreview_.secondsLeft(now)) {
        revertOrientation();
        editNotice_ = "向きを元に戻しました";
        return;
      }
      using Action = controls::Action;
      const auto action = controls::actionAt(portrait,x,y);
      if (action == Action::None) return;
      if (action == Action::Revert || action == Action::Back) {
        revertOrientation();
        if (action == Action::Back) settingsPage_ = 1;
      } else if (action == Action::Save) {
        // Persist only this preview. Keep other unsaved edits in the draft.
        takeMutex(lock_,portMAX_DELAY);
        auto saved = settings_;
        giveMutex(lock_);
        saved.displayOrientation = draft_.displayOrientation;
        if (settingsStore_.save(saved)) {
          takeMutex(lock_,portMAX_DELAY);
          settings_.displayOrientation = saved.displayOrientation;
          giveMutex(lock_);
          orientationPreview_.confirm();
          editNotice_ = "画面の向きを保存しました";
        } else editNotice_ = "保存できません";
      } else {
        const auto requested=controls::selection(action,platform_.orientation());
        previewAuto_ = requested == DisplayOrientation::Auto;
        if (orientationPreview_.select(draft_.displayOrientation,settings_.displayOrientation,
                                       requested,platform_.orientation(),now)) {
          restoreOrientation_ = previewAuto_ && !orientationPreview_.active() ?
              orientationPreview_.previousEffective() : DisplayOrientation::Auto;
          orientationFilter_.resetCandidate();
        }
      }
      return;
    }
    if(settingsPage_==8&&profileOpen_){
      const auto point=portrait_settings::profileTouch(portrait,x,y);
      if(point.x>=0)editProfile(point.x,point.y);
      return;
    }
    if(settings_style::adjustSmartAt(draft_,settingsPage_,portrait,x,y))return;
    if (portrait) {
      const auto point=portrait_settings::mapTouch(settingsPage_,x,y,draft_,otaConfirmOpen_||otaRollbackConfirmOpen_);
      if(point.x<0)return;
      x=point.x;y=point.y;
    }
    // Consume the entire modal layer, including touches over the settings footer.
    if (settingsPage_==7 && (otaConfirmOpen_ || otaRollbackConfirmOpen_)) {
      const auto confirm=portrait?home::update::confirm:settings_style::updateDecision(false,false);
      const auto cancel=portrait?home::update::cancel:settings_style::updateDecision(false,true);
      const bool execute=confirm.contains(x,y);
      if(!execute&&!cancel.contains(x,y))return;
      const bool rollback=otaRollbackConfirmOpen_;
      otaConfirmOpen_=otaRollbackConfirmOpen_=false;
      if(execute)queueOtaAction(rollback?OtaAction::Rollback:OtaAction::Install);
      return;
    }
    if(!portrait){
      const auto mapped=settings_style::landscapeNavigation(settingsPage_,x,y);
      if(mapped.x<0)return;
      x=mapped.x;y=mapped.y;
    }
    const int footerAction=settings_navigation::footerActionAt(x,y,800);
    if (footerAction>=0) {
      showLocalFix_=false;
      if (footerAction==0) {
        if (settingsStore_.save(draft_)) {
          takeMutex(lock_,portMAX_DELAY);
          const bool galleryChanged=memcmp(&settings_.gallery,&draft_.gallery,sizeof(settings_.gallery))!=0;
          const bool wasMasterpieces=settings_.gallery.theme==GalleryTheme::Masterpieces;
          const bool wantsMasterpieces=draft_.gallery.theme==GalleryTheme::Masterpieces;
          if(wasMasterpieces!=wantsMasterpieces){
            gallerySetExhibition(galleryLibrary_,wantsMasterpieces?kGalleryMasterpiecesExhibition:"");
            galleryUnpinArtwork(galleryLibrary_);
            galleryLibrary_.favoritesOnly=false;
            galleryBrowsingHistory_=false;galleryBrowseEmpty_=false;galleryBrowseArtworkId_[0]='\0';
            galleryPendingData_.reset();galleryHasPendingSelection_=false;closeGalleryDetailLocked();
            markGalleryLibraryDirtyLocked();
            ++galleryRevision_;
          }
          settings_=draft_;dailyFuelUi_.product=settings_.daily.fuelProduct;
          if(galleryChanged)++gallerySettingsRevision_;
          giveMutex(lock_);++dailyQueryRevision_;
          configureLinks();
          controller_.apply(settings_);
          refreshSceneSettings();
          settingsOpen_ = false;
        } else
          editNotice_ = "保存できません";
      } else if (footerAction==1) {
        discardSettingsOpen_=true;
      } else if(footerAction==2)settingsPage_=settings_navigation::kMenuPage;
      else if(footerAction==3&&settingsPage_!=settings_navigation::kMenuPage)settingsPage_=settings_navigation::adjacent(settingsPage_,-1);
      else if(footerAction==4&&settingsPage_!=settings_navigation::kMenuPage)settingsPage_=settings_navigation::adjacent(settingsPage_,1);
      return;
    }
    if(!portrait&&settings_style::reflowedPage(settingsPage_)){
      const auto mapped=settings_style::landscapeTouch(settingsPage_,x,y);
      if(mapped.x<0)return;
      x=mapped.x;
      y=mapped.y;
    }
    if(y<110||y>=720||x<56||x>=1224)return;
    if(settingsPage_==settings_navigation::kMenuPage){
      const int item=settings_navigation::menuItemAt(x,y);
      if(item>=0)settingsPage_=settings_navigation::menuPageAt(static_cast<size_t>(item));
      return;
    }
    if(settingsPage_==settings_navigation::kCommunicationPage || settingsPage_==settings_navigation::kLocationPage) {
      editNotice_=cellular::editLink(links_,settingsPage_,x,y,draft_.cellular,settings_.cellular,showLocalFix_,false);
      return;
    }
    if(settingsPage_==0||settingsPage_==11){
      const auto hit=portrait?settings_navigation::rotationActionAt(x,y,800,settingsPage_==11):
                              settings_style::rotationTouch(x,y,settingsPage_==11);
      if(hit.row<0||hit.action==settings_navigation::RotationAction::None)return;
      auto& row=draft_.rotation[hit.row];
      if(hit.action==settings_navigation::RotationAction::Toggle){row.enabled=!row.enabled;if(row.id==SceneId::News)draft_.allowHeadlines=row.enabled;}
      else if(hit.action==settings_navigation::RotationAction::Decrease)row.seconds=std::max<int>(10,row.seconds-5);
      else if(hit.action==settings_navigation::RotationAction::Increase)row.seconds=std::min<int>(600,row.seconds+5);
      else {const int target=hit.row+(hit.action==settings_navigation::RotationAction::MoveUp?-1:1);if(target>=0&&target<int(kRotationCount)){
        std::swap(row,draft_.rotation[target]);
        settingsPage_=target<settings_navigation::kRowsPerPage?0:11;
      }}
      return;
    }
    if (settingsPage_ == 7) {
      if (otaBusy_.load()) {
        if (home::update::stop.contains(x,y) && otaProgress_.stage == ota::Stage::Downloading)
          otaCancelRequested_ = true;
        return;
      }
      if (otaAction_.load()==OtaAction::None) {
        if (home::update::check.contains(x,y)) queueOtaAction(OtaAction::Check);
        else if (home::update::install.contains(x,y)) {
          takeMutex(lock_, portMAX_DELAY);
          const bool offerValid = otaOfferValid_;
          giveMutex(lock_);
          if (offerValid) otaConfirmOpen_ = true;
        }
        else if (home::update::rollback.contains(x,y) && otaPreviousVersion_[0]) otaRollbackConfirmOpen_ = true;
      }
      return;
    }
    if (settingsPage_ == 8) {
      auto& smart=draft_.smartRotation;
      using Action=smart_controls::Action;
      switch(smart_controls::at(x,y)){
        case Action::Profile:
          if(smart.untilEpoch<=uint32_t(time(nullptr))) {smart.profile=SmartProfile::Automatic;smart.untilEpoch=0;}
          profileHours_=1;profileOpen_=true;break;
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
    if(settingsPage_==9){
      if(smart_controls::journeyExtras.contains(x,y)){draft_.journeyExtras=!draft_.journeyExtras;return;}
      if(smart_controls::journeyElevation.contains(x,y)){draft_.journeyElevation=!draft_.journeyElevation;return;}
      if(smart_controls::costBudget.contains(x,y)){
        constexpr uint16_t amounts[]={5,10,20,50,100,200,500,1000};
        for(auto amount:amounts)if(draft_.costBudgetUsd<amount){draft_.costBudgetUsd=amount;return;}
        draft_.costBudgetUsd=0;return;
      }
      auto& s=draft_.smartRotation;if(y>=470&&y<535&&x>=80&&x<600){s.outdoorForecastThreshold=s.outdoorForecastThreshold>=31?25:s.outdoorForecastThreshold==25?28:31;return;}if(y<150||y>=384||x<80||x>=1200)return;const int index=((y-150)/78)*2+(x<640?0:1);switch(index){case 0:s.transitDisruption=!s.transitDisruption;break;case 1:s.nationwideRailDisruption=!s.nationwideRailDisruption;break;case 2:s.fuelUpdated=!s.fuelUpdated;break;case 3:s.livingPriceUpdated=!s.livingPriceUpdated;break;case 4:s.outdoorExtreme=!s.outdoorExtreme;break;case 5:s.outdoorForecast=!s.outdoorForecast;break;}return;}
    if(settingsPage_==10){auto& d=draft_.daily;if(y<145)return;
      auto changeCode=[&](char code[3],bool& automatic,int delta){int value=code[0]&&code[1]?((code[0]-'0')*10+code[1]-'0'):1;value+=delta;if(value<1)value=47;if(value>47)value=1;snprintf(code,3,"%02d",value);automatic=false;};
      if(y<225)d.showNationwide=!d.showNationwide;
      else if(y<305){if(x>=760&&x<900)d.transitAutoRegion=!d.transitAutoRegion;else if(x>=920&&x<1030)changeCode(d.transitFixedRegion,d.transitAutoRegion,-1);else if(x>=1040&&x<1150)changeCode(d.transitFixedRegion,d.transitAutoRegion,1);}
      else if(y<385){if(x>=760&&x<900)d.fuelAutoPrefecture=!d.fuelAutoPrefecture;else if(x>=920&&x<1030)changeCode(d.fuelFixedPrefecture,d.fuelAutoPrefecture,-1);else if(x>=1040&&x<1150)changeCode(d.fuelFixedPrefecture,d.fuelAutoPrefecture,1);}
      else if(y<465)d.fuelProduct=(d.fuelProduct+1)%4;
      else if(y<545)editNotice_="全国生活物価データは未提供です";
      else if(y<625)d.wbgtEnabled=!d.wbgtEnabled;
      else if(y<690&&x>=80&&x<1200) {
        d.indoorWeatherSameSite=!d.indoorWeatherSameSite;
        d.indoorSiteId[0]=0;
      }
      return;}
    if(settingsPage_==13){
      const auto action=settings_navigation::gallerySettingActionAt(x,y);
      applyGallerySettingAction(draft_,action);
      return;
    }
    if(settingsPage_==14){
      auto& a=draft_.spaceWeatherAlerts;
      if(x<80||x>=1200||y<135)return;
      if(y<205)a.pollingEnabled=!a.pollingEnabled;
      else if(y<280)a.visualInterruptEnabled=!a.visualInterruptEnabled;
      else if(y<355)a.nightPolling=!a.nightPolling;
      else if(y<430)a.soundEnabled=!a.soundEnabled;
      else {
        using namespace settings_style;
        for(int i=0;i<2;++i){
          const auto top=kSpaceVolumeControlY[i];
          if(y<top||y>=top+kSpaceVolumeControlHeight)continue;
          auto& volume=i==0?a.soundVolumePct:a.nightVolumePct;
          if(x>=kChimeControlMinusX&&x<kChimeControlMinusX+kChimeControlWidth)
            volume=static_cast<uint8_t>(std::max(0,int(volume)-5));
          else if(x>=kChimeControlPlusX&&x<kChimeControlPlusX+kChimeControlWidth)
            volume=static_cast<uint8_t>(std::min(100,int(volume)+5));
          break;
        }
      }
      return;
    }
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
      else if(y>=528&&y<596&&((x>=80&&x<590)||(x>=640&&x<1170))&&alarmQueue_&&!eewDetail_){
        AudioCommand test{x<600?d.tsunamiWarningDay:d.tsunamiAdvisoryDay,x<600?d1001::D1001Chime::Tone::TsunamiWarning:d1001::D1001Chime::Tone::TsunamiAdvisory,audioGeneration_.load(),millis()+1000,true};
        editNotice_=enqueuePreview(test)?"テスト音を再生中":"音声キューが満杯です";
      }
      return;
    }
    if (settingsPage_ == 5) {
      auto& d = draft_.disaster;
      if (y < 200) { if(x<600)d.warningSound=!d.warningSound;else d.forecastSound=!d.forecastSound; }
      else if (y < 365) {const auto hit=audio_controls::hitAt(x,y);if(hit){auto& v=hit.row==0?(hit.column==0?d.warningDay:d.forecastDay):(hit.column==0?d.warningNight:d.forecastNight);v=audio_controls::adjustPercent(v,hit.delta);}}
      else if (y < 445) { if(x<600)d.nightWarning=!d.nightWarning;else d.nightForecast=!d.nightForecast; }
      else if (y < 525) { if(x<600)d.forecastThreshold=3+(d.forecastThreshold-3+1)%7;else d.nationwideWarning=!d.nationwideWarning; }
      else if (y>=528 && y<596 && ((x>=80&&x<590)||(x>=640&&x<1170)) && alarmQueue_ && !eewDetail_) {
        AudioCommand test{x<600?d.warningDay:d.forecastDay,x<600?d1001::D1001Chime::Tone::Warning:d1001::D1001Chime::Tone::Forecast,audioGeneration_.load(),millis()+1000,true};
        editNotice_=enqueuePreview(test)?"テスト音を再生中":"音声キューが満杯です";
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
        if(y<settings_style::kChimeControlY[i]||y>=settings_style::kChimeControlY[i]+settings_style::kChimeControlHeight)continue;
        int delta=0;
        if(x>=settings_style::kChimeControlMinusX&&x<settings_style::kChimeControlMinusX+settings_style::kChimeControlWidth)delta=-1;
        else if(x>=settings_style::kChimeControlPlusX&&x<settings_style::kChimeControlPlusX+settings_style::kChimeControlWidth)delta=1;
        else return;
        if(i==0)draft_.chime.volumePct=std::clamp<int>(draft_.chime.volumePct+delta*5,0,100);
        else if(i==1)draft_.chime.fromMinute=(draft_.chime.fromMinute+(delta<0?1410:30))%1440;
        else draft_.chime.untilMinute=(draft_.chime.untilMinute+(delta<0?1410:30))%1440;
        return;
      }
      return;
    }
    if(settingsPage_!=1)return;
    for(size_t i=0;i<std::size(settings_style::adjustments);++i){
      const auto& b=settings_style::adjustments[i];
      if(!b.contains(x,y))continue;
      if(i<2)draft_.brightnessPct=std::clamp<int>(draft_.brightnessPct+5*b.delta,1,100);
      else if(i<4)draft_.nightBrightnessPct=std::clamp<int>(draft_.nightBrightnessPct+b.delta,1,100);
      else {
        auto& t=i<6?draft_.nightFromMinute:draft_.nightUntilMinute;
        t=(t+1440+30*b.delta)%1440;
      }
      return;
    }
    if (y < 200) {
      if(x>=640)draft_.theme=static_cast<Theme>((static_cast<int>(draft_.theme)+1)%3);
    } else if (y < 280) {
      if(x<600)draft_.nightEnabled=!draft_.nightEnabled;
    } else if (y < 360) {
      return;
    } else if (y < 440 && x < 600)
      draft_.motion = draft_.motion == Motion::Gentle ? Motion::Off : Motion::Gentle;
    else if (y < 440 && x >= 600 && !chimeFailed_)
      draft_.chime.enabled = !draft_.chime.enabled;
    else if (y >=454 && y<516 && x>=80 && x<580)
      openWifi();
    else if (y>=616 && y<678 && x>=80 && x<580) {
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
    if(displayedEewGap_!=eewGap_||displayedSeismicGap_!=seismicGap_){displayedEewGap_=eewGap_;displayedSeismicGap_=seismicGap_;dirty_=true;}
    takeMutex(lock_, portMAX_DELAY);
    if (displayedDisasterRevision_ != disasterRevision_) {
      displayedAlerts_ = disaster_.alerts;
      displayedRegion_=disaster_.region;
      displayedTyphoons_=typhoons_; displayedSeismic_=seismic_;displayedLiveQuake_=liveQuake_;displayedLiveTsunami_=liveTsunami_;shownRecentQuake_=recentQuake_;shownLocalQuake_=localQuake_;
      displayedDisasterRevision_ = disasterRevision_;
      dirty_ = true;
    }
#ifndef PIXOVUE_FIXTURE
    if(now-eewUiSelectAt_>=250){selectEewLocked(epoch,now);eewUiSelectAt_=now;}
    if(shownEew_!=eewGeneration_){
      const bool wasOpen=eewDetail_;
      // Only replace a currently open alert. No new interrupt, timer reset,
      // sound or postponement of a pending warning or major tsunami.
      const bool canceled=wasOpen&&trusted_&&eewEnabled_&&!eewNotice_.event[0]&&
        !(displayedLiveTsunami_&&displayedLiveTsunami_->major)&&
        eewState_.wasCanceled(displayedEew_.event,displayedEew_.kind,displayedEew_.reportedAt);
      if(canceled){
        displayedEew_.canceled=true;
        displayedEew_.activeCount=0;
      }else displayedEew_=eewNotice_;
      shownEew_=eewGeneration_;eewDetail_=displayedEew_.event[0]&&eewEnabled_;dirty_=true;
      if(wasOpen&&!eewDetail_&&displayedLiveTsunami_&&displayedLiveTsunami_->major){disasterDetail_=true;disasterTab_=3;disasterPage_=0;disasterDetailUntil_=0;}
    }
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
    giveMutex(lock_);
    const bool fresh = trusted_ && displayedAlerts_.meta.available && !displayedAlerts_.meta.stale &&
                       epoch <= displayedAlerts_.meta.expiresAt && epoch >= displayedAlerts_.meta.fetchedAt;
    const auto& snapshot = displayedSeismic_;
    const auto& tsunami = displayedLiveTsunami_;
    const bool freshSnapshot = trusted_ && snapshot && snapshot->meta.available && !snapshot->meta.stale &&
        epoch >= snapshot->meta.fetchedAt && epoch <= snapshot->meta.expiresAt;
    const bool completeTsunami = freshSnapshot && snapshot->schemaVersion == 2 && snapshot->tsunamiComplete &&
        !seismicGap_ && tsunami && tsunami->valid && !tsunami->coveragePartial;
    using Coverage = disaster_render::BulletinCoverage;
    const auto coverage = completeTsunami ? Coverage::Complete : freshSnapshot ? Coverage::Partial : Coverage::Unavailable;
    if (tsunamiCoverage_ != coverage) {
      tsunamiCoverage_ = coverage;
      dirty_ = true;
    }
    const bool liveTsunami=displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled&&eewEnabled_;
    const bool higherPriority=eewApiPriority_.load()||liveTsunami||interrupt||seismicTab||(fresh&&displayedAlerts_.count>0);
    if(higherPriority&&!spaceAlertHigherPriority_.load())cancelSpaceAlertCues();
    spaceAlertHigherPriority_=higherPriority;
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
    using disaster_render::Reception;
    const auto& a = displayedAlerts_;
    const auto color = eewEnabled_&&displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled ? rgb(0xb64c40) : a.count && disasterFresh_ ? (a.alerts[0].severity >= 2 ? rgb(0xb64c40) : rgb(0xb4a25b)) : rgb(0x657c8b);
    const auto reception = !eewEnabled_ ? Reception::Disabled : eewConnected_ ? Reception::Receiving :
                           eewReasonCode_ == 2 ? Reception::Subscribing : Reception::Disconnected;
    disaster_render::drawBanner(c, color, disasterSummary(), reception);
  }
  void drawHomeDetailClose(DisplayCanvas& c) {
    if (!homeDetail_.activeFor(controller_.scene())) return;
    if (portraitDisplay()) disaster_render::portrait::drawBack(c);
    else home::drawClose(c);
  }
  void drawEewDetail(DisplayCanvas& c) {
    if(portraitDisplay())return disaster_render::portrait::eewDetail(c,displayedEew_,eewConnected_,
        displayedLiveTsunami_&&displayedLiveTsunami_->major,marketTimestamp(displayedEew_.reportedAt),eewGap_);
    disaster_render::renderEewDetail(c, c.height(), displayedEew_, eewConnected_,
        displayedLiveTsunami_ && displayedLiveTsunami_->major, marketTimestamp(displayedEew_.reportedAt),eewGap_);
  }
  void disasterNavigation(DisplayCanvas& c) {
    disaster_render::navigation(c, disasterTab_);
  }
  void drawDisasterDetail(DisplayCanvas& c) {
    if(disasterTab_==0&&weatherMap_){drawWeatherMap(c);return;}
    if(disasterTab_!=0){c.fill(rgb(0x0b1112));drawDisasterOther(c);return;}
    if(portraitDisplay())return disaster_render::portrait::warnings(c,displayedAlerts_,disasterFresh_,disasterPage_,marketTimestamp);
    disaster_render::renderWeatherAlert(c, c.height(), displayedAlerts_, disasterFresh_, disasterPage_, marketTimestamp);
  }
  std::string historyTime(const char* value) const {int64_t epoch=0;return value&&*value&&eew::detail::epoch(value,epoch)?marketTimestamp(epoch):"時刻未確認";}
  bool mapRepresentative(disaster_map::GeoPoint& p) const {int64_t until=0;return displayedRegion_.meta.available&&ambient::isoEpoch(displayedRegion_.validUntil,until)&&time(nullptr)<until&&disaster_map::representative(displayedRegion_.weatherCode,0,p);}
  void drawHistoryList(DisplayCanvas& c){
    if(portraitDisplay())return disaster_render::portrait::historyList(c,shownHistoryPage_.get(),
        [this](const char* value){return historyTime(value);},historyOffset_,historyOffset_||historyCursorIndex_,
        historyNew_,historyDays_,historyLocal_,historyMinimum_,historyBusy_,historyFailed_);
    auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1),accent=rgb(0xd4b887),panel=rgb(0x20302b);
    observatory::header(c,observatory::palette(true),false,"防災","地震情報　履歴");
    if(historyNew_)disaster_render::actionButton(c,920,56,320,48,"新着あり　更新",accent,rgb(0x20302b),25);
    const auto page=shownHistoryPage_;
    if(page&&page->count){const auto& e=page->entries[0];c.rect(48,232,1184,1,rgb(0x344540));c.text(55,161,23,"最新の地震　"+historyTime(e.occurred[0]?e.occurred:e.reported),accent);observatory::label(c,55,209,620,e.canceled?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認",39,ink);c.text(760,190,27,(e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明")+std::string("　深さ ")+(e.depth>=0?number(e.depth,0)+" km":"不明"),sub,true);disaster_render::intensityBadge(c,960,172,e.intensity,23);disaster_render::actionButton(c,1010,150,225,48,"地図を見る",accent,rgb(0x20302b),25);}
    constexpr int days[]={1,7,30};constexpr const char* labels[]={"24時間","7日間","30日間"};
    for(int i=0;i<3;++i){int x=30+i*145;const bool selected=historyDays_==days[i];disaster_render::actionButton(c,x,248,136,52,labels[i],selected?accent:sub,selected?panel:rgb(0x0b1112),25);}
    disaster_render::actionButton(c,800,248,150,52,historyLocal_?"監視地域":"全国",ink,panel,24);
    disaster_render::actionButton(c,967,248,283,52,std::string("震度")+disaster_map::intensityLabel(historyMinimum_)+"以上",ink,panel,24);
    c.text(52,342,23,"発生時刻・震央",sub);c.text(712,342,23,"最大震度",sub);
    c.text(885,342,23,"規模",sub);c.text(1032,342,23,"当地の観測",sub);
    if(!page||!page->meta.available){c.text(60,410,34,historyBusy_?"地震履歴を取得中":historyFailed_?"地震履歴の取得に失敗しました":"地震履歴は未取得です",sub);}
    else{
      for(size_t i=0;i<5&&size_t(historyOffset_)+i<page->count;++i){
        const auto& e=page->entries[historyOffset_+i];
        const int y=360+int(i)*59;
        c.rect(48,y,1184,1,rgb(0x344540));
        const char* place=e.canceled?"発表取消":e.hypocenter[0]?e.hypocenter:"震央未確認";
        home::label(c,52,y+37,637,historyTime(e.occurred[0]?e.occurred:e.reported)+"　"+place,25,ink);
        const int rank=eew::intensityRank(e.intensity);
        c.text(760,y+38,25,rank>=0?disaster_map::intensityLabel(rank):"未確認",
               rank>=0?disaster_map::intensityColor(rank):sub,false,true);
        c.text(885,y+37,23,e.magnitude>=0?"M "+number(e.magnitude,1):"M 不明",ink);
        home::label(c,1032,y+37,122,e.localIntensity[0]?std::string("震度 ")+e.localIntensity:"観測未確認",22,sub);
        disaster_render::actionButton(c,1168,y+5,70,44,"詳細",accent,rgb(0x20302b),19);
      }
      if(!page->count)c.text(60,410,32,strcmp(page->coverage,"complete")?"収集済み範囲に該当データなし":"対象期間の地震なし",sub);
      c.text(45,690,20,std::string("取得済み　")+(page->coveredFrom[0]?historyTime(page->coveredFrom):"未確認")+(strcmp(page->coverage,"complete")?"　部分取得":"　確認済み"),sub);
      if(historyOffset_>0||historyCursorIndex_>0)disaster_render::actionButton(c,824,660,168,48,"前へ",accent,rgb(0x20302b),25);
      if(size_t(historyOffset_+5)<page->count||page->nextCursor[0])disaster_render::actionButton(c,1004,660,236,48,"次へ",accent,rgb(0x20302b),25);
    }
    disasterNavigation(c);
  }
  void drawQuakeMap(DisplayCanvas& c){
    const auto detail=shownHistoryDetail_;const bool matching=detail&&!strcmp(detail->event.id,selectedHistory_.id);
    const auto& e=matching?detail->event:selectedHistory_;
    std::vector<disaster_map::MapPoint> points;std::vector<disaster_map::GeoPoint> nearby;
    if(matching)for(size_t i=0;i<detail->count;++i){const auto& o=detail->observations[i];disaster_map::GeoPoint p;
      const bool located=!strcmp(o.unit,"region")?disaster_map::representative(o.code,2,p):!strcmp(o.unit,"municipality")?disaster_map::municipalityRepresentative(o.code,p):false;
      if(located){int rank=eew::intensityRank(o.intensity);if(rank>=0){points.push_back({p,rank,1,disaster_map::intensityColor(rank)});nearby.push_back(p);}}}
    disaster_map::GeoPoint local,epicenter{e.latitude,e.longitude};const bool localValid=mapRepresentative(local);
    if(!quakeViewportReady_){disaster_map::automatic(quakeViewport_,localValid?&local:nullptr,e.coordinates?&epicenter:nullptr,nearby,736./465.);quakeViewportReady_=true;}
    const bool canceled=e.canceled||(displayedLiveQuake_&&displayedLiveQuake_->canceled&&!strcmp(e.id,displayedLiveQuake_->quake.id));
    (portraitDisplay() ? disaster_render::portrait::quake : disaster_render::renderQuakeMap)(c,e,matching?detail.get():nullptr,quakeViewport_,points,
        localValid?&local:nullptr,quakeObservationOffset_,displayedRegion_.lastKnown,displayedRegion_.fixed,
        canceled,displayedLiveTsunami_&&displayedLiveTsunami_->major,historyTime(e.occurred[0]?e.occurred:e.reported));
  }
  void drawTsunamiMap(DisplayCanvas& c){
    auto ledger=displayedLiveTsunami_;std::vector<disaster_map::Coast> coasts;const ambient::Tsunami* selected=nullptr;unsigned counts[4]{};
    if(ledger)for(size_t i=0;i<ledger->areaCount;++i){
      const auto& a=ledger->areas[i];const int severity=ambient::tsunamiSeverity(a);if(!severity)continue;
      const auto code=static_cast<uint32_t>(strtoul(a.code,nullptr,10));
      auto existing=std::find_if(coasts.begin(),coasts.end(),[&](const auto& coast){return coast.code==code;});
      if(existing==coasts.end())coasts.push_back({code,severity});else existing->severity=std::max(existing->severity,severity);
      if(!selected||(!selected->local&&a.local))selected=&a;
    }
    for(const auto& coast:coasts)++counts[coast.severity];
    if(ledger&&tsunamiSelectedCode_[0])for(size_t i=0;i<ledger->areaCount;++i)if(ambient::tsunamiSeverity(ledger->areas[i])&&!strcmp(tsunamiSelectedCode_,ledger->areas[i].code)){selected=&ledger->areas[i];break;}
    if(!tsunamiViewportReady_){tsunamiViewport_.bounds={20,122,46,154};tsunamiViewport_.zoom=1;tsunamiViewport_.panX=tsunamiViewport_.panY=0;tsunamiViewport_.mode=disaster_map::Mode::Automatic;
      if(selected&&(selected->local||tsunamiSelectedCode_[0])){std::vector<disaster_map::GeoPoint> bounds;uint32_t code=strtoul(selected->code,nullptr,10);for(const auto& path:disaster_map::assets::paths)if(path.kind==2&&path.code==code){bounds.push_back({path.south/10000.,path.west/10000.});bounds.push_back({path.north/10000.,path.east/10000.});}if(!bounds.empty())tsunamiViewport_.bounds=disaster_map::boundsOf(bounds,.3);}
      tsunamiViewportReady_=true;
    }
    int64_t validUntil=0;const bool resolved=displayedRegion_.meta.available&&ambient::isoEpoch(displayedRegion_.validUntil,validUntil)&&time(nullptr)<validUntil&&displayedRegion_.tsunamiCount;
    disaster_map::GeoPoint local;
    const bool localValid=mapRepresentative(local);
    if(portraitDisplay())return disaster_render::portrait::tsunami(c,selected,counts,coasts,tsunamiViewport_,
        localValid?&local:nullptr,resolved,eewConnected_,selected&&ambient::tsunamiSeverity(*selected)>=2,
        [this](const char* value){return historyTime(value);},tsunamiCoverage_);
    disaster_render::renderTsunamiMap(c, selected, counts, coasts, tsunamiViewport_,
        localValid?&local:nullptr, resolved, eewConnected_, selected&&ambient::tsunamiSeverity(*selected)>=2,
        [this](const char* value){return historyTime(value);},tsunamiCoverage_);
  }
  void drawTsunamiHistory(DisplayCanvas& c){
    if(portraitDisplay())return disaster_render::portrait::tsunamiHistory(c,shownTsunamiHistory_.get(),
        [this](const char* value){return historyTime(value);},tsunamiHistoryOffset_,historyBusy_,historyFailed_);
    const auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1),accent=rgb(0xd4b887);
    observatory::header(c,observatory::palette(true),false,"防災","直近30日間　全国の発表・観測");
    c.text(48,218,40,"津波情報の履歴",ink);
    auto page=shownTsunamiHistory_;
    if(page&&page->meta.available){
      for(size_t i=0;i<5&&tsunamiHistoryOffset_+i<page->count;++i){
        const auto& e=page->entries[tsunamiHistoryOffset_+i];const int y=258+int(i)*77;
        c.rect(48,y,1184,1,rgb(0x344540));
        c.text(48,y+31,26,historyTime(e.reported),ink);
        home::label(c,48,y+61,595,e.area,23,sub);
        const auto kind=e.canceled?"発表取消":!strcmp(e.type,"VTSE41")?
          (e.kind[0]?e.kind:"津波予報更新"):"観測更新";
        const auto tone=e.canceled?sub:strstr(kind,"警報")?rgb(0xffaa9a):accent;
        observatory::label(c,659,y+32,573,kind,30,tone,false,true);
        const std::string details=std::to_string(e.areas)+" 予報区"+(e.wave[0]?std::string("　")+e.wave:"");
        observatory::label(c,659,y+62,573,details,21,sub,false,true);
      }
      if(!page->count)c.text(48,316,32,strcmp(page->coverage,"complete")?"収集済み範囲に発表なし":"対象期間に発表なし",sub);
      c.text(45,659,21,std::string("取得済み　")+(page->coveredFrom[0]?historyTime(page->coveredFrom):"未確認")+(strcmp(page->coverage,"complete")?"　部分取得":"　確認済み"),sub);
      if(tsunamiHistoryOffset_+5<page->count||page->nextCursor[0])disaster_render::actionButton(c,805,667,250,45,"次へ",accent,rgb(0x20302b),25);
    }else c.text(50,260,32,historyBusy_?"取得中":historyFailed_?"履歴取得に失敗":"履歴未取得",sub);
    disaster_render::action(c,disaster_render::kTsunamiReturnMapButton,"地図に戻る",ink,22);disasterNavigation(c);
  }
  void drawWeatherMap(DisplayCanvas& c){
    const auto palette=observatory::palette(true);
    disaster_map::GeoPoint local;disaster_map::Viewport viewport;
    const bool known=mapRepresentative(local);if(known)viewport.bounds=disaster_map::centered(local,100,1.58);
    constexpr auto map=disaster_render::weatherMap;
    const auto& a=displayedAlerts_;int severity=a.count?a.alerts[0].severity:0;
    uint32_t code=known&&disasterFresh_&&severity?strtoul(displayedRegion_.weatherCode,nullptr,10):0;
    if(portraitDisplay())return disaster_render::portrait::weatherArea(c,a,disasterFresh_,
        displayedRegion_.areaName,viewport,known?&local:nullptr,code,severity);
    const auto status=disaster_render::weatherStatusText(disasterFresh_,a.meta.partial,a.count,severity>=2);
    observatory::header(c,palette,false,"防災",status,!disasterFresh_||a.meta.partial);
    observatory::label(c,48,230,1184,"気象警報　発表区域",42,palette.ink);
    disaster_map::renderBase(c,viewport,map,{},code,severity>=3?3:severity);
    if(known)disaster_map::renderMarker(c,viewport,map,local,false);
    const char* monitoredArea=displayedRegion_.areaName[0]?displayedRegion_.areaName:"監視地域未確認";
    for(size_t i=0;i<std::min<size_t>(a.count,5);++i){
      const int y=263+int(i)*61;
      c.rect(817,y,415,1,palette.rule);
      observatory::label(c,817,y+38,190,monitoredArea,22,palette.muted);
      observatory::label(c,1018,y+38,214,a.alerts[i].name,26,
        a.alerts[i].severity>=2?palette.alert:palette.warn,false,true);
    }
    const auto time=a.meta.fetchedAt?"最終確認　"+marketTimestamp(a.meta.fetchedAt):"最終確認　未取得";
    observatory::label(c,817,615,415,time,22,palette.muted);
    if(a.count>5)observatory::label(c,817,646,415,"全件は警報本文で確認",21,palette.muted);
    disaster_render::action(c,disaster_render::mapToggle,"警報本文",palette.accent);disasterNavigation(c);
  }
  void drawTyphoonMap(DisplayCanvas& c,const ambient::TyphoonStorm& storm){
    disaster_render::renderTyphoonMap(c, storm, [this](const char* value){return historyTime(value);});
  }
  void drawTsunamiAreas(DisplayCanvas& c){
    if(portraitDisplay()){
      const auto ledger=displayedLiveTsunami_;
      return disaster_render::portrait::tsunamiAreas(c,ledger?&ledger->areas[0]:nullptr,
          ledger?ledger->areaCount:0,tsunamiAreaOffset_,tsunamiCoverage_);
    }
    const auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1),accent=rgb(0xd4b887);
    home::sectionTitle(c,"津波情報　予報区");
    const auto ledger=displayedLiveTsunami_;
    unsigned active=0,shown=0,severities[4]{};
    if(ledger)for(size_t i=0;i<ledger->areaCount;++i){
      const auto& a=ledger->areas[i];
      if(!a.active||a.cancel)continue;
      const int severity=ambient::tsunamiSeverity(a);
      ++severities[severity];
      if(active++<tsunamiAreaOffset_||shown>=5)continue;
      const int y=150+int(shown++)*96;
      const auto tone=severity?disaster_map::coastColor(severity):sub;
      c.rect(48,y,1184,1,rgb(0x344540));
      c.rect(48,y+12,4,72,tone);
      home::label(c,63,y+39,514,a.name,30,ink);
      home::label(c,588,y+39,522,a.kind,28,tone);
      home::label(c,588,y+73,514,std::string("予想最大波高　")+(a.wave[0]?a.wave:"未確認"),24,sub);
      home::label(c,63,y+73,514,a.local?"監視地域の関連沿岸":a.arrival,22,sub);
      disaster_render::actionButton(c,1130,y+45,108,37,"地図",accent,rgb(0x20302b),22);
    }
    c.text(48,active?135:260,active?24:32,disaster_render::tsunamiStatusText(tsunamiCoverage_,active>0),sub);
    if(active)c.text(48,646,21,"大津波 "+std::to_string(severities[3])+"区　警報 "+std::to_string(severities[2])+
        "区　注意報 "+std::to_string(severities[1])+"区",sub);
    if(tsunamiCoverage_==disaster_render::BulletinCoverage::Partial)
      c.text(1224,646,21,"部分取得　未確認区域は解除を意味しません",rgb(0xe8c18d),true);
    if(tsunamiAreaOffset_>0)disaster_render::actionButton(c,40,666,220,46,"前へ",accent,rgb(0x20302b),25);
    if(tsunamiAreaOffset_+5<active)disaster_render::actionButton(c,805,666,250,46,"次へ",accent,rgb(0x20302b),25);
    disaster_render::action(c,disaster_render::kTsunamiReturnMapButton,"地図に戻る",ink,22);disasterNavigation(c);
  }
  void drawDisasterOther(DisplayCanvas& c){
    const auto ink=rgb(0xf1f0e9), sub=rgb(0xbcc7c1), accent=rgb(0xe8c18d);
    const int64_t now=time(nullptr);
    if(disasterTab_==2){if(historyMap_)drawQuakeMap(c);else drawHistoryList(c);return;}
    if(disasterTab_==3){
      if(disasterPage_==1)drawTsunamiHistory(c);
      else if(disasterPage_==2)drawTsunamiAreas(c);
      else drawTsunamiMap(c);
      return;
    }
    if(disasterTab_==1){
      if(!typhoonMap_||!displayedTyphoons_||!displayedTyphoons_->count)home::sectionTitle(c,"気象庁　台風情報");
      const auto& data=displayedTyphoons_;
      const bool fresh=data&&data->meta.available&&!data->meta.stale&&trusted_&&now<=data->meta.expiresAt;
      if(portraitDisplay())return disaster_render::portrait::typhoon(c,
          data&&data->count?&data->storms[std::min<size_t>(disasterPage_,data->count-1)]:nullptr,
          [this](const char* value){return historyTime(value);},typhoonMap_,fresh,
          fresh&&data->complete&&!data->activeCount,data&&data->count>1);
      if(!fresh)c.text(1232,174,24,"最新状況未確認",accent,true);
      if(data&&data->count){
        const auto& storm=data->storms[std::min<size_t>(disasterPage_,data->count-1)];
        if(typhoonMap_){
          drawTyphoonMap(c,storm);
          if(!fresh)c.text(1232,174,24,"最新状況未確認",accent,true);
          return;
        }
        observatory::label(c,48,225,1184,std::string(storm.number)+"　"+storm.name+"　"+storm.classification,42,ink);
        const auto title=std::string(storm.size)+"　"+storm.strength;
        observatory::label(c,48,271,590,title,24,sub);
        observatory::label(c,655,271,577,"発表　"+historyTime(storm.reportedAt),25,sub,false,true);
        for(size_t i=0;i<std::min<size_t>(storm.count,5);++i){
          const auto& point=storm.points[i];
          const int y=297+int(i)*62;
          c.rect(48,y,1184,1,rgb(0x344540));
          observatory::label(c,48,y+39,118,point.label,26,i==0?accent:sub);
          observatory::label(c,176,y+39,190,historyTime(point.at),23,sub);
          observatory::label(c,381,y+39,243,point.center,24,ink);
          const auto metrics=disaster_render::typhoonMapMetrics(point);
          const auto motion=disaster_render::typhoonMotion(point);
          observatory::label(c,637,y+39,595,metrics+(metrics.empty()||motion.empty()?"":"　")+motion,22,ink,false,true);
        }
        if(data->count>1)disaster_render::action(c,{1040,620,200,44},"次の台風",ink);
        disaster_render::action(c,disaster_render::mapToggle,"予報地図",accent);
      }else if(fresh&&data->complete&&!data->activeCount)c.text(48,300,42,"発生中の台風なし（確認範囲）",ink);
      else c.text(48,300,36,"台風情報未取得",sub);
    }
    c.text(70,710,22,"補助表示　気象庁の公式情報を確認してください",sub);
    disasterNavigation(c);
  }
  int themePhase(int minute) const {
    return minute < 360 || minute >= 1200 ? 3 : minute < 600 ? 0 : minute < 1020 ? 1 : 2;
  }
  bool handleServiceTap(SceneId scene,int x,int y,uint32_t now){
    takeMutex(lock_,portMAX_DELAY);
    const auto own=myInfraPublished_;
    const auto elevation=elevationPublished_;
    const bool sameRows=drawnServiceRevision_==serviceRevision_.load();
    giveMutex(lock_);
    // Resolve a tap against the same row order and expiry cutoffs that were
    // rendered. A publication between touch-down and release requires a repaint.
    if(!sameRows&&scene==SceneId::MyInfra)return true;
    const auto hit=(portraitDisplay()?portrait::serviceTap:v2::serviceTap)(scene,serviceUi_,x,y,own.get(),trusted_?serviceUi_.nowEpoch:0,elevation.get());
    if(hit.page==v2::Page::MyInfraService && own && hit.index<own->serviceCount)
      strlcpy(selectedServiceId_,own->services[hit.index].id,sizeof(selectedServiceId_));
    if(hit.action==v2::TapAction::None)return false;
    if(hit.action==v2::TapAction::Close){
      homeDetail_.close();
      controller_.restartSceneTimer(now);
    }else if(hit.page==v2::Page::Home){
      serviceUi_.offset=hit.index;
    }else if(homeDetail_.enter(scene,now)){
      serviceUi_.page=hit.page;
      if(hit.page==v2::Page::MyInfraService||hit.page==v2::Page::JourneyAltitude)serviceUi_.selected=hit.index;
      else serviceUi_.offset=hit.index;
    }
    return true;
  }
  void drawService(DisplayCanvas& c,SceneId scene,const Data& data,int64_t stamp){
    takeMutex(lock_,portMAX_DELAY);
    const auto journey=journeyPublished_;
    const auto cost=costPublished_;
    const auto own=myInfraPublished_;
    const auto altitude=elevationPublished_;
    drawnServiceRevision_=serviceRevision_;
    giveMutex(lock_);
    const bool dark=data.theme==Theme::Dark||(data.theme==Theme::Auto&&
        (data.daylightKnown?!data.daylight:data.minuteOfDay<360||data.minuteOfDay>=1200));
    home::background(c,scene==SceneId::Journey?home::Tone::Green:home::Tone::Blue,dark);
    serviceUi_.costBudgetUsd=settings_.costBudgetUsd;
    serviceUi_.elevationEnabled=settings_.journeyElevation;
    serviceUi_.nowEpoch=stamp;
    const bool allowed=stamp>0&&!ambientAuthBlocked_&&available_[static_cast<size_t>(scene)];
    if(scene==SceneId::MyInfra){
      if(serviceUi_.page==v2::Page::MyInfraService&&own){
        serviceUi_.selected=own->serviceCount;
        for(uint8_t i=0;i<own->serviceCount;++i){
          if(!strcmp(own->services[i].id,selectedServiceId_)){serviceUi_.selected=i;break;}
        }
      }
      if(portraitDisplay())portrait::myInfra(c,allowed?own.get():nullptr,stamp,serviceUi_,disasterBanner_,dark);
      else v2::myInfra(c,allowed?own.get():nullptr,stamp,serviceUi_,disasterBanner_,dark);
    }
    else if(scene==SceneId::Cost){
      if(portraitDisplay())portrait::cost(c,data,allowed?cost.get():nullptr,serviceUi_,disasterBanner_,dark);
      else v2::cost(c,data,allowed?cost.get():nullptr,serviceUi_,disasterBanner_);
    }else if(serviceUi_.page==v2::Page::JourneyAltitude){
      if(portraitDisplay())portrait::journeyAltitude(c,allowed&&elevationEnabled_?altitude.get():nullptr,serviceUi_,disasterBanner_,dark);
      else v2::journeyAltitude(c,allowed&&elevationEnabled_?altitude.get():nullptr,serviceUi_,disasterBanner_,dark);
    }else if(portraitDisplay())portrait::journey(c,data,allowed?journey.get():nullptr,serviceUi_,disasterBanner_,dark);
    else v2::journey(c,data,allowed?journey.get():nullptr,serviceUi_,disasterBanner_);
  }
  uint64_t homeRenderTime(SceneId scene, int64_t now) {
    // Check exact expiry boundaries without allocating a display snapshot each second.
    std::shared_ptr<const scenedata::AirQuality> air;
    std::shared_ptr<const dailydata::OutdoorConditions> outdoor;
    takeMutex(lock_,portMAX_DELAY);
    uint64_t key=0;
    std::shared_ptr<const home_services::MyInfraV2> own;
    if(home::usesServiceLayout(scene)){
      const auto& meta=scene==SceneId::Journey?shared_.journey.meta:shared_.cost.meta;
      key=uint64_t((now+32400)/86400)<<40;
      if(scene==SceneId::MyInfra)own=myInfraPublished_;
      else key|=unsigned(now>=meta.expiresAt)|(unsigned(now-meta.fetchedAt>=1800)<<1)|
        (unsigned(now-meta.fetchedAt>3600)<<2)|(unsigned(now-meta.observedAt>3600)<<3)|
        (unsigned(elevationPublished_&&now>=elevationPublished_->meta.expiresAt)<<4);
    }
    else if (scene==SceneId::AirQuality) air=airQualityPublished_;
    else if (scene==SceneId::OutdoorConditions) outdoor=outdoorPublished_;
    else if (scene==SceneId::Traffic) {
      key=(home::locationKey(now,shared_.restrictions.locationAt)<<1) |
          unsigned(traffic::displayableNearby(shared_.restrictions,now));
    } else {
      const auto& meta=shared_.weatherMeta;
      const auto& indoor=shared_.indoor.meta;
      const int64_t location=shared_.weather.observedAtEpoch;
      key=(uint64_t(now/3600)<<16)|(home::locationKey(now,location)<<8)|
          (unsigned(home::usableWeather(shared_.weather,meta,now))<<7)|
          (unsigned(now>meta.expiresAt)<<6)|(unsigned(now-meta.observedAt>3600)<<5)|
          (unsigned(now< meta.observedAt)<<4)|(unsigned(now-indoor.observedAt>=900)<<3)|
          (unsigned(now>indoor.expiresAt)<<2)|(unsigned(now-indoor.observedAt>3600)<<1)|
           unsigned(now<indoor.observedAt);
      // The six-hour chart follows the rolling sample buckets.
      if (scene==SceneId::Indoor) key|=uint64_t((now/60)%60)<<48;
    }
    giveMutex(lock_);
    if(own){
      if(now>=own->meta.expiresAt)key|=1ULL<<32;
      for(size_t i=0;i<own->serviceCount;++i){
        int64_t expiry=0;
        if(ambient::isoEpoch(own->services[i].expiresAt,expiry)&&now>=expiry)key|=1ULL<<i;
      }
    }
    if (air) key=(scenerender::airRenderState(*air,now)<<8)|home::locationKey(now,air->locationAt);
    if (outdoor) key=(daily_render::outdoorRenderState(*outdoor,now,settings_.daily.wbgtEnabled)<<8)|
                      home::locationKey(now,outdoor->locationAt);
    return key ^ (uint64_t(ambientAuthBlocked_.load())<<63);
  }
  uint64_t fingerprint(SceneId scene, const Data& d, uint32_t monitorRevision, int64_t monitorBucket,
                       observatory::ClockKeys& clockKeys) const {
    PX_TIME(Fingerprint);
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
    if(home::usesServiceLayout(scene))numeric(serviceRevision_.load());
    const bool normalClock=scene==SceneId::Clock;
    if(normalClock){byte(observatory::nightSky(d));byte(observatory::clockSynced(d));}
    else if(scene!=SceneId::Night)byte(themePhase(d.minuteOfDay));
    if (scene==SceneId::Clock || scene==SceneId::Weather || scene==SceneId::Forecast) {
      const auto base=h;
      str(d.weatherLocation.status);
      byte(d.weatherLocation.warning);
      byte(d.weatherLocation.lastKnown);
      if(normalClock) {clockKeys.caption=h;h=base;}
      byte(d.weatherLocation.expired);
      byte(d.weatherStale);
      numeric(d.weatherModelAt);
      numeric(d.weatherFetchedAt);
      const auto weatherKey=h;
      numeric(d.nowEpoch/3600);
      byte(d.weatherForecastDays);
      if (scene!=SceneId::Forecast) {
        const auto slots=classic::hourWindow(d);
        const bool clock = normalClock;
        const size_t count = clock ? d.hours.size() : d.weatherHours.size();
        for (size_t i=0; i<count; ++i) {
          if(!slots[i]){byte(0);continue;}
          const auto& hour=*slots[i];
          numeric(hour.validAt);
          numeric(hour.temp);
          numeric(hour.rainPct);
          numeric(hour.weatherCode);
          byte(hour.valid);
          byte(hour.daylightKnown);
          byte(hour.daylight);
        }
      }
      if(normalClock) {clockKeys.forecast=h;h=weatherKey;}
    }
    switch (scene) {
      case SceneId::Clock: {
        const auto base=h;
        str(d.date);
        str(d.time);
        numeric(d.minuteOfDay);
        clockKeys.time=h;
        h=base;
      }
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
        byte(d.trusted);
        byte(d.nightWake);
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
        numeric(d.weatherHumidity);
        byte(d.weatherHumidityValid);
        numeric(d.weatherFeelsLike);
        numeric(d.weatherPressure);
        numeric(d.weatherWindDirection);
        numeric(d.weatherWindSpeed);
        byte(d.forecast.front().valid);
        numeric(d.forecast.front().high);
        numeric(d.forecast.front().low);
        break;
      case SceneId::Forecast:
        str(d.location);
        for (auto& day : d.forecast) {
          str(day.day);
          str(day.date);
          numeric(day.precipitationPct);
          numeric(day.windSpeed);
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
        for(const auto& quote:d.relatedQuotes) {
          str(quote.name);str(quote.asOf);numeric(quote.price);numeric(quote.changePct);byte(quote.changeValid);
        }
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
        numeric(d.indoorOutdoorDelta);
        byte(static_cast<uint8_t>(d.indoorComparison));
        numeric(d.temperature);
        byte(d.indoorStale);
        byte(d.weatherValid);
        byte(d.weatherStale);
        byte(d.weatherLocation.expired);
        numeric(d.nowEpoch/60);
        for (size_t i = 0; i < d.indoorSeriesCount; ++i) {
          numeric(d.indoorSeries[i]);
          numeric(d.indoorTimes[i]);
        }
        byte(d.indoorValid);
        byte(d.humidityValid);
        break;
      case SceneId::News:
        numeric(d.newsOffset);
        byte(d.newsExcerpt);
        numeric(d.newsPart);
        numeric(d.newsParts);
        str(d.newsNotice);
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
        str(d.trafficLocation.status);
        byte(d.trafficLocation.warning);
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
        str(d.moonrise);
        str(d.moonset);
        byte(d.astroValid);
        break;
      case SceneId::MyInfra: break;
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
      case SceneId::Satellite:
      case SceneId::DayNight:
        if(scene==SceneId::DayNight) {
          byte(d.astroValid);str(d.sunrise);str(d.sunset);
          numeric(d.minuteOfDay);
        }
        [[fallthrough]];
      case SceneId::AirQuality:
      case SceneId::SpaceWeather:
      case SceneId::Transit:
      case SceneId::FuelPrices:
      case SceneId::CostOfLiving:
      case SceneId::OutdoorConditions:
      case SceneId::Gallery:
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
    info.orientation=display_orientation_controls::label(platform_.orientation());
    return info;
  }
  void recordFrame(uint64_t start, uint32_t now) {
    const auto ended = esp_timer_get_time();
    frameMicros_ = ended - start;
    PX_DIAG(wdt::finish(wdt::Frame,uint32_t(start)));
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
      if (!submitFrame()) return;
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
      if(portraitDisplay()){
        benchmarkPosition_=(benchmarkPosition_+8)%kPortraitTravel;
        portraitBenchmark(canvas,benchmarkPosition_);
        const bool stats=now-lastDiagnosticStats_>=1000;
        if(stats){
          lastDiagnosticStats_=now;
          portraitStats(canvas,diagnosticInfo());
        }
        const auto box=portraitBenchmarkRegion(stats);
        if(!submitFrame(box.x,box.y,box.w,box.h))return;
        recordFrame(start,now);
        return;
      }
      benchmarkPosition_ = (benchmarkPosition_ + 8) % 1120;
      int left = 40 + std::min<int>(old, benchmarkPosition_),
          right = 40 + std::max<int>(old, benchmarkPosition_) + 70;
      landscapeBenchmark(canvas,benchmarkPosition_,left,right);
      if (now - lastDiagnosticStats_ >= 1000) {
        lastDiagnosticStats_ = now;
        landscapeDiagnosticStats(canvas,diagnosticInfo());
        const auto box=landscapeDiagnosticStatsRegion();
        if(!submitFrame(std::min(left,box.x),box.y,std::max(right,box.x+box.w)-std::min(left,box.x),632-box.y))return;
      } else if (!submitFrame(left,520,right-left,112)) return;
      recordFrame(start, now);
    }
  }

 public:
  void begin() {
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    wdt::begin(resetDiagnostics_);
    active_=this;
#endif
    ready_ = platform_.begin();
    if (!ready_) return;
#if !defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    resetDiagnostics_.begin(platform_.serial());
#endif
    platform_.setBrightness(13);
    const auto configState = configStore_.load(config_);
    settings_ = settingsStore_.load(configState != miruba::ConfigStore::Load::Missing);
    if (isFixedOrientation(settings_.displayOrientation) &&
        settings_.displayOrientation!=platform_.orientation() && platform_.setOrientation(settings_.displayOrientation))
      priorOrientation_=DisplayOrientation::Landscape0;
    platform_.setOrientationMonitoring(settings_.displayOrientation == DisplayOrientation::Auto);
    galleryLibraryStore_.load(galleryLibrary_);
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
    if (configState == miruba::ConfigStore::Load::Missing &&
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
#if PIXOVUE_CELLULAR
    configureLinks();
#endif
    chimeQueue_ = xQueueCreate(1, sizeof(uint8_t));
    loadNotificationLedger();
    alarmQueue_ = xQueueCreate(64, sizeof(AudioCommand));
    previewQueue_ = xQueueCreate(4, sizeof(AudioCommand));
    if (!chimeQueue_ || !alarmQueue_ || !previewQueue_ || xTaskCreatePinnedToCore(chimeTask, "pixovue-chime", 32768, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      chimeFailed_ = true;
    if (!active_) active_ = this;
    sntp_set_time_sync_notification_cb(onTime);
    platform_.beginWireless();
#ifndef PIXOVUE_FIXTURE
    // Match the Wi-Fi setup flow, including a provisioned cellular-only device.
    const bool setupRequired=!config_.wifiCount
#if PIXOVUE_CELLULAR
        && !(cellular::reviewedProfile() && settings_.cellular.mode!=cellular::LinkMode::WifiOnly &&
             !settings_.cellular.ltePaused && settings_.cellular.configured())
#endif
        ;
    if(platform_.canRender()){
      DisplayCanvas boot(platform_,renderResources_,settings_.renderQuality,settings_.dithering);
      const auto wifi=WiFi.status();
      const bool failed=config_.wifiCount&&(wifi==WL_NO_SSID_AVAIL||wifi==WL_CONNECT_FAILED||wifi==WL_CONNECTION_LOST);
      portrait::startup(boot,setupRequired?portrait::Startup::Initial:
          wifi==WL_CONNECTED?portrait::Startup::WaitingForTime:
          failed?portrait::Startup::Offline:portrait::Startup::Connecting,portraitDisplay());
      submitFrame();
    }
#endif
    wifiUi_.setScreen({int16_t(platform_.width()),int16_t(platform_.height())},false);
#ifdef PIXOVUE_FIXTURE
    trusted_ = true;
    setenv("TZ", "JST-9", 1);
    tzset();
    struct timeval t{1797834000, 0};
    settimeofday(&t, nullptr);
#else
    if (xTaskCreatePinnedToCoreWithCaps(historyTask,"pixovue-history",24576,this,1,nullptr,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS)status("履歴データ取得タスク起動失敗");
    seismicQueue_=xQueueCreate(4,sizeof(SeismicMessage));
    criticalSeismicQueue_=xQueueCreate(8,sizeof(SeismicMessage));
    if(!seismicQueue_||!criticalSeismicQueue_||xTaskCreatePinnedToCoreWithCaps(seismicTask,"pixovue-seismic",24576,this,2,nullptr,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS){
      if(seismicQueue_)vQueueDelete(seismicQueue_);
      if(criticalSeismicQueue_)vQueueDelete(criticalSeismicQueue_);
      seismicQueue_=criticalSeismicQueue_=nullptr;status("地震・津波解析タスク起動失敗");
    }
    // The subscription supervisor uses PSRAM like the history network task.
    // The WebSocket SDK still needs its own contiguous internal stack.
    if (xTaskCreatePinnedToCoreWithCaps(eewTask, "pixovue-eew", 32768, this, 2, nullptr, tskNO_AFFINITY,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
      status("緊急地震速報タスク起動失敗");
    if (xTaskCreatePinnedToCore(disasterTask, "pixovue-alerts", 49152, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("防災情報取得タスク起動失敗");
    if (xTaskCreatePinnedToCore(ambientTask, "pixovue-ambient", 32768, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("追加データ取得タスク起動失敗");
    if (xTaskCreatePinnedToCore(task, "pixovue-net", 65536, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("通信タスクの確保に失敗");
#endif
#ifndef PIXOVUE_FIXTURE
    if (setupRequired) {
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
  void reviewSpaceHome(int64_t epoch,uint32_t now) {
    takeMutex(lock_,portMAX_DELAY);
    const auto observations=spaceWeatherPublished_;
    const auto alerts=spaceAlertsPublished_;
    const bool enabled=settings_.spaceWeatherAlerts.pollingEnabled;
    const bool decoded=spaceAlertsDecoded_;
    giveMutex(lock_);
    static const scenedata::SpaceWeather empty{};
    const auto coverage=!enabled?spacealert::Coverage::Disabled:
        (decoded&&alerts)?alerts->coverage:spacealert::Coverage::Unknown;
#ifdef PIXOVUE_FIXTURE
    constexpr bool synthetic=true;
#else
    constexpr bool synthetic=false;
#endif
    spacehome::select(spaceHomeModel_,observations?*observations:empty,enabled?alerts.get():nullptr,
                      coverage,epoch,now,spaceHomeFocus_,synthetic);
  }

  bool drawSpaceHomePatch(uint64_t started,uint32_t now,int minute) {
    DisplayCanvas canvas(platform_,renderResources_,settings_.renderQuality,settings_.dithering,SceneId::SpaceWeather);
    constexpr auto region=spacehome::bodyRegion;
    const bool dark=settings_.theme==Theme::Dark||(settings_.theme==Theme::Auto&&(minute<360||minute>=1200));
    canvas.rect(region.x,region.y,region.w,region.h,observatory::palette(dark).bg);
    spacehome::renderContent(canvas,spaceHomeModel_,dark,false);
    resetDiagnostics_.setStage(static_cast<uint32_t>(SceneId::SpaceWeather),16);
    // The large body band would require a second packed DMA buffer on D1001.
    // Redraw only the body, then scan out from the existing framebuffer.
    if (!submitFrame()) return true; // attempted; caller checks result before committing
    spaceHomeDrawnKey_=spaceHomeModel_.visualKey;
    spaceHomeDrawnFamily_=spaceHomeModel_.primary.family;
    spaceHomeDrawnPrimary_=spaceHomeModel_.primary.state!=spacehome::ValueState::Unknown;
    spaceHomeDrawnProton_=spaceHomeModel_.auxiliary[2].state!=spacehome::ValueState::Unknown;
    recordFrame(started,now);
    return true;
  }

  void tick(uint32_t now) {
    if (!ready_) return;
    PX_DIAG(resetDiagnostics_.sampleTaskRuntime(resetdiag::TaskId::loop));
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 8);
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    if (!wdt::sampling && now - resetSampleAt_ >= 1000) {
#else
    if (now - resetSampleAt_ >= 1000) {
#endif
      resetSampleAt_ = now;
      resetDiagnostics_.sampleHeap();
    }
    serviceSerial(now);
    const uint32_t restartAt = otaRestartAt_.load();
    if (restartAt && static_cast<int32_t>(now - restartAt) >= 0) {
      // The audio task owns the flash checkpoint. Wait for a consistent image
      // before a planned reboot, including changes made while downloading OTA.
      if(ledgerVersion_==ledgerSaved_){ PX_DIAG(resetDiagnostics_.markPlannedRestart(1)); ESP.restart(); }
      else if(now-restartAt>5000){otaRestartAt_=0;otaInstallScreen_=false;otaBusy_=false;otaSetResult(ota::Status::UpdateError);status("防災通知台帳の保存に失敗");}
    }
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 9);
    serviceWifi();
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 10);
    const time_t epoch = time(nullptr);
    PX_DIAG(wdt::utc=trusted_?uint32_t(epoch):0);
    struct tm t{};
    localtime_r(&epoch, &t);
    int minute = t.tm_hour * 60 + t.tm_min;
    availability(epoch);
    const SmartRotationInput smartInput = smartRotationInput(epoch,now);
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 11);
    const bool galleryDetailVisible=controller_.scene()==SceneId::Gallery&&galleryDetailOpen_;
    bool pendingNews=false;
    if(controller_.scene()==SceneId::News){
      takeMutex(lock_,portMAX_DELAY);
      const bool resumed=newsReader_.resume(newsOffset_);
      const bool timedOut=newsReader_.waiting()&&now-newsWaitAt_>=30000u;
      if(timedOut)newsReader_.timeout();
      pendingNews=newsReader_.waiting();
      giveMutex(lock_);
      if(resumed||timedOut){controller_.restartSceneTimer(now);dirty_=true;}
    }
    const bool readingNews=controller_.scene()==SceneId::News&&
        (pendingNews||touchDown_||settingsOpen_||diagnosticOpen_||disasterDetail_||eewDetail_||otaInstallScreen_.load()||
         wifiUi_.page!=miruba::WifiSettings::Page::Closed);
    { PX_TIME(Controller);
    controller_.tick(now, minute, trusted_, !chimeFailed_, available_, epoch / 60,
                     settings_.smartRotation.enabled ? &smartInput : nullptr,
                     homeDetail_.active||galleryDetailVisible||readingNews,[this]{
                       if(!turnNewsPage(portraitDisplay(),0,0,true))return false;
                       dirty_=true;
                       return true;
                     }); }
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
    const bool wasNight=night_.load();
    night_ = controller_.night();
    if(!wasNight&&night_)cancelSpaceAlertCues();
    nightSchedule_ = controller_.scheduledNight();
    if (controller_.chimeDue() && !chimeFailed_ && chimeQueue_) {
      const uint8_t volume = settings_.chime.volumePct;
      xQueueOverwrite(chimeQueue_, &volume);
    }
    if (otaInstallScreen_.load()) {
      orientationFilter_.resetCandidate();
      resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 18);
      refreshDisaster(now, epoch, controller_.scene());
      if (!eewDetail_) {
        resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 17);
        const auto sample = platform_.touch();
        if (otaScreenDrawn_ && sample.released && otaCancelButton().contains(sample.x,sample.y) &&
            otaScreenStage_ == ota::Stage::Downloading) {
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
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), 17);
    auto touch = [&] { PX_TIME(Touch); return platform_.touch(); }();
    if (platform_.touchCancelled()) invalidateGesture();
    const bool portrait = portraitDisplay();
    PX_DIAG(wdt::stage(wdt::TaskId::loop,54));  // BSP returned, input dispatch follows.
    const bool transitFavoriteEdit=homeDetail_.activeFor(SceneId::Transit)&&dailyRailUi_.view==2;
    const bool detailTimeoutSuppressed = settingsOpen_ || diagnosticOpen_ ||
        wifiUi_.page != miruba::WifiSettings::Page::Closed || disasterDetail_ || eewDetail_ ||
        disasterBanner_ || otaInstallScreen_.load() || otaBusy_.load() || transitFavoriteEdit;
    if(detailTimeoutSuppressed)homeDetail_.touch(now);
    if(homeDetail_.expired(now,uint32_t(settings_.resumeAfterSec)*1000u)&&!detailTimeoutSuppressed&&!touchDown_){
      homeDetail_.close();controller_.restartSceneTimer(now);dirty_=true;
    }
    const bool mapOpen=disasterDetail_&&((disasterTab_==2&&historyMap_)||(disasterTab_==3&&disasterPage_==0))&&!eewDetail_;
    const auto mapArea=portrait?disaster_render::portrait::seismic:disaster_render::seismicMap;
    if(mapOpen&&touch.pressed&&touch.x>=mapArea.x&&touch.x<mapArea.x+mapArea.w&&
       touch.y>=mapArea.y&&touch.y<mapArea.y+mapArea.h){
      auto& viewport=disasterTab_==3?tsunamiViewport_:quakeViewport_;
      if(touch.count>=2&&touch.x2>=0){float distance=std::hypot(float(touch.x-touch.x2),float(touch.y-touch.y2));if(pinchDistance_>8&&distance>8){disaster_map::zoom(viewport,distance/pinchDistance_);dirty_=true;}pinchDistance_=distance;mapGesture_=true;}
      else if(touch.count==1&&mapGesture_&&pinchDistance_==0){disaster_map::pan(viewport,touch.x-mapTouchX_,touch.y-mapTouchY_);dirty_=true;}
      else if(touch.count==1&&!mapGesture_){mapGesture_=true;}
      mapTouchX_=touch.x;mapTouchY_=touch.y;pinchDistance_=touch.count>=2?pinchDistance_:0;
    }
    if(mapGesture_&&touch.released){mapGesture_=false;pinchDistance_=0;touchDown_=false;clockTapCandidate_=false;return;}

    if (touch.pressed && !touchDown_ && touch.count == 1) {
      touchDown_ = true;
      touchSceneAtDown_=controller_.scene();
      targetsAtDown_ = drawnHomeTargets_;
      touchDisasterRevisionAtDown_=displayedDisasterRevision_;
      touchEewGenerationAtDown_=eewGeneration_.load();
      touchBannerAtDown_=disasterBanner_;
      touchEewDetailAtDown_=eewDetail_;
      touchDisasterDetailAtDown_=disasterDetail_;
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
      homeDetail_.touch(now);
      const bool contextChanged=touchSceneAtDown_!=controller_.scene()||touchDisasterRevisionAtDown_!=displayedDisasterRevision_||
          touchEewGenerationAtDown_!=eewGeneration_.load()||touchBannerAtDown_!=disasterBanner_||
          touchEewDetailAtDown_!=eewDetail_||touchDisasterDetailAtDown_!=disasterDetail_;
      if (touchCancelled_||contextChanged) { clockTapCandidate_ = false; return; }
      bool spaceVisualShown=false;takeMutex(lock_,portMAX_DELAY);spaceVisualShown=spaceAlertsVisualPending_&&spaceAlertsVisualShown_;giveMutex(lock_);
      if(spaceVisualShown){const bool closeTap=touchTravel_<24&&now-downAt_<800&&(portrait?
          spacealert::render::portraitClose.contains(touch.x,touch.y):
          spacealert::render::landscapeClose.contains(touch.x,touch.y));if(closeTap){takeMutex(lock_,portMAX_DELAY);spaceAlertsVisualPending_=false;spaceAlertsVisualShown_=false;giveMutex(lock_);dirty_=true;}clockTapCandidate_=false;return;}
      pendingTouchMicros_ = esp_timer_get_time();
      const SceneId touchScene = controller_.scene();
      const auto internetMap=portrait?internet_health::kPortraitMapRect:internet_health::kMapRect;
      const bool clockShortcutScene = touchScene != SceneId::Clock;
      const bool shortStationaryTap = touchTravel_ < 24 && now - downAt_ < 800;
      const bool galleryTap=gallery::ownsTap(touchScene,shortStationaryTap)&&
          !settingsOpen_&&!diagnosticOpen_&&!disasterDetail_&&!eewDetail_&&
          wifiUi_.page==miruba::WifiSettings::Page::Closed;
      const Gesture releaseGesture = controller_.touch(downAt_, now, touch.x - downX_, touch.y - downY_);
      // Consecutive page turns must not become a double-tap clock shortcut.
      if (touchScene==SceneId::News && shortStationaryTap && releaseGesture==Gesture::TogglePause &&
          !settingsOpen_ && !diagnosticOpen_ && !disasterDetail_ && !eewDetail_ &&
          wifiUi_.page==miruba::WifiSettings::Page::Closed && !otaInstallScreen_.load() &&
          (news_layout::pageButton(portrait,false).contains(touch.x,touch.y)||
           news_layout::pageButton(portrait,true).contains(touch.x,touch.y))) {
        clockTapCandidate_=false;
        if(turnNewsPage(portrait,touch.x,touch.y)){
          controller_.restartSceneTimer(now);
          dirty_=true;
        }
        return;
      }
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
      if(portrait && (eewDetail_ || disasterDetail_)){
        const auto hit=disaster_render::portrait::action(touch.x,touch.y,eewDetail_,disasterTab_,
            disasterPage_,historyMap_,weatherMap_,typhoonMap_);
        if(hit.x<0)return;
        touch.x=hit.x; touch.y=hit.y;
      }else if(galleryTap&&!(disasterBanner_&&touch.y>=disaster_render::bannerTop(portrait))){
        if(galleryUiTap(portrait,touch.x,touch.y,epoch))return;
        if(portrait&&galleryDetailOpen_) {
          const int action=gallery::detailActionAt(true,touch.x,touch.y);
          gallery::ButtonBounds box{};
          if(action>=1&&action<=3)box=gallery::actionBounds[action-1];
          else if(action==4)box=gallery::closeDetailButton;
          else if(gallery::stripButton(true,0,3,1138).contains(touch.x,touch.y))box=gallery::previousButton;
          else if(gallery::stripButton(true,2,3,1138).contains(touch.x,touch.y))box=gallery::nextButton;
          else return;
          touch.x=box.x+box.w/2;touch.y=box.y+box.h/2;
        }
      }
      if(eewDetail_){
        if(!displayedEew_.canceled&&disaster_render::contains(disaster_render::eewMute,touch.x,touch.y)){
          takeMutex(lock_,portMAX_DELAY);eewState_.mute(displayedEew_.event);
          displayedEew_.muted=true;
          if(!strcmp(displayedEew_.event,eewNotice_.event))eewNotice_.muted=true;
          if(!displayedEew_.event[0])++audioGeneration_;
          giveMutex(lock_);
        }else if(disaster_render::contains(disaster_render::eewNext,touch.x,touch.y)&&displayedEew_.activeCount>1){
          takeMutex(lock_,portMAX_DELAY);selectEewLocked(time(nullptr),now,true);giveMutex(lock_);
        }else if(disaster_render::contains(disaster_render::eewClose,touch.x,touch.y)){eewDetail_=false;if(displayedLiveTsunami_&&displayedLiveTsunami_->major){disasterDetail_=true;disasterTab_=3;disasterPage_=0;disasterDetailUntil_=0;}}
        dirty_=true;
      } else if (homeDetail_.activeFor(touchScene) && touchTravel_ < 24 && now - downAt_ < 800 &&
                 ((portrait ? disaster_render::portrait::detailBack.contains(touch.x,touch.y) : home::closeRegion.contains(touch.x,touch.y)) ||
                  ((touchScene==SceneId::Earth||touchScene==SceneId::FuelPrices||
                    (touchScene==SceneId::CostOfLiving&&dailyCostUi_.view!=0)||
                    (touchScene==SceneId::Transit&&!dailyRailUi_.expanded))&&observatory::detailAction(portrait,1).contains(touch.x,touch.y))) && !settingsOpen_ && !diagnosticOpen_ &&
                 wifiUi_.page == miruba::WifiSettings::Page::Closed && !disasterDetail_) {
        homeDetail_.close();
        controller_.restartSceneTimer(now);
        dirty_ = true;
      } else if (home::usesServiceLayout(touchScene) && !settingsOpen_ && !diagnosticOpen_ &&
                 wifiUi_.page == miruba::WifiSettings::Page::Closed && !disasterDetail_ &&
                 touchTravel_<24 && now-downAt_<800 && releaseGesture==Gesture::TogglePause &&
                 !(disasterBanner_ && touch.y>=disaster_render::bannerTop(portrait)) &&
                 handleServiceTap(touchScene,touch.x,touch.y,now)) {
        dirty_=true;
      } else if (touchScene==SceneId::Satellite&&satelliteFrameShown_&&!settingsOpen_&&!diagnosticOpen_&&
                 wifiUi_.page==miruba::WifiSettings::Page::Closed&&!disasterDetail_&&!eewDetail_&&
                 touchTravel_<24&&now-downAt_<800&&releaseGesture==Gesture::TogglePause&&
                 scenerender::satelliteFrame(portrait,fullSatellite_).contains(touch.x,touch.y)) {
        fullSatellite_=!fullSatellite_;dirty_=true;
      } else if (!galleryTap && !homeDetail_.activeFor(touchScene) && !settingsOpen_ && !diagnosticOpen_ &&
                 wifiUi_.page == miruba::WifiSettings::Page::Closed && !disasterDetail_ && !eewDetail_ &&
                 touchTravel_ < 24 && now - downAt_ < 800 && releaseGesture == Gesture::TogglePause &&
                 !(disasterBanner_ && touch.y >= disaster_render::bannerTop(portrait))) {
        const auto spaceTarget=touchScene==SceneId::SpaceWeather
            ?(portrait?portrait::spaceDetailAt(spaceHomeDrawnFamily_,spaceHomeDrawnPrimary_,spaceHomeDrawnProton_,touch.x,touch.y):
                        spacehome::detailAt(spaceHomeModel_,touch.x,touch.y)):spacehome::DetailTarget::None;
        const int infraAction=touchScene==SceneId::Infra?infra::homeActionAt(touch.x,touch.y,portrait):-1;
        const int protocol=touchScene==SceneId::InternetHealth?internet_health::homeProtocolAt(touch.x,touch.y,portrait):-1;
        const bool worldList=touchScene==SceneId::InfraWorld&&infra::navigation(1,portrait).contains(touch.x,touch.y);
        const int homeRegion=infraAction>=0||protocol>=0||worldList?0:touchScene==SceneId::InternetHealth
            ?(internet_health::homeEvidenceAt(touch.x,touch.y,portrait)?0:-1):touchScene==SceneId::SpaceWeather
            ?(spaceTarget==spacehome::DetailTarget::None?-1:0)
            :touchScene==SceneId::Earth&&!portrait?scenerender::earthHomeActionAt(touch.x,touch.y)
            :(portrait?portrait::homeRegionAt:home::detailRegionAt)(touchScene,touch.x,touch.y);
        bool homeTargetValid=true;
        if(infraAction>0){
          takeMutex(lock_,portMAX_DELAY);
          homeTargetValid=infraPublished_&&(infraAction==1?infraPublished_->regionCount>0:
            infra::homeIncidentTarget(*infraPublished_,displayedIncidentService_,displayedIncidentEvent_,
                                      infraLastGood_&&now-infraLastGood_>120000)!=nullptr);
          giveMutex(lock_);
        }
        if(homeRegion>0&&touchScene==SceneId::FuelPrices){
          std::shared_ptr<const dailydata::FuelPrices> snapshot;takeMutex(lock_,portMAX_DELAY);snapshot=fuelPricesPublished_;giveMutex(lock_);
          const int product=daily_render::fuelHomeProductAt(dailyFuelUi_,homeRegion-1);const auto* item=snapshot&&product>=0?(homeRegion==1?daily_render::fuelProduct(snapshot->national,snapshot->nationalCount,product):daily_render::fuelProduct(snapshot->products,snapshot->productCount,product)):nullptr;
          homeTargetValid=item&&item->valueValid;if(homeTargetValid){
            takeMutex(lock_,portMAX_DELAY);
            dailyFuelUi_.product=product;
            giveMutex(lock_);
          }
        }else if(homeRegion>0&&touchScene==SceneId::Transit){
          std::shared_ptr<const dailydata::Railway> snapshot;takeMutex(lock_,portMAX_DELAY);snapshot=railwayPublished_;giveMutex(lock_);
          const int selected=snapshot?daily_render::railHomeRouteAt(*snapshot,dailyRailUi_,homeRegion-1):-1;homeTargetValid=selected>=0;if(homeTargetValid){
            takeMutex(lock_,portMAX_DELAY);
            dailyRailUi_.expanded=false;dailyRailUi_.selected=selected;
            giveMutex(lock_);
          }
        }else if(homeRegion>=0&&touchScene==SceneId::CostOfLiving){
          std::shared_ptr<const dailydata::CostOfLiving> snapshot;
          takeMutex(lock_,portMAX_DELAY);snapshot=costOfLivingPublished_;giveMutex(lock_);
          const int selected=!snapshot?-1:homeRegion==0?daily_render::costHomeCpiSeriesIndex(*snapshot):
            daily_render::costHomeSeriesAt(dailyCostUi_,homeRegion-1,snapshot->cardCount);
          homeTargetValid=homeRegion==0||selected>=0;
          if(homeTargetValid){
            dailyCostUi_={};
            dailyCostUi_.view=homeRegion==0?2:1;
            dailyCostUi_.selected=std::max(0,selected);
            selectCostHistory(selected<0?nullptr:snapshot.get());
          }
        }else if(homeRegion>=0 && (touchScene==SceneId::OutdoorConditions || touchScene==SceneId::AirQuality)){
          const int metric = home::tapMetric(touchScene,drawnHomeScene_,homeRegion,targetsAtDown_,drawnHomeTargets_);
          homeTargetValid = metric >= 0;
          if (homeTargetValid) {
            if (touchScene==SceneId::OutdoorConditions) dailyOutdoorUi_.metric=metric;
            else airUi_.metric=metric;
          }
        }
        else if(homeRegion>=0&&touchScene==SceneId::SpaceWeather){homeTargetValid=scenerender::setSpaceDetail(spaceUi_,spaceTarget);}
        else if(homeRegion>0&&touchScene==SceneId::Earth){std::shared_ptr<const scenedata::Earth> snapshot;takeMutex(lock_,portMAX_DELAY);snapshot=earthPublished_;giveMutex(lock_);const int category=snapshot?scenerender::earthHomeCategoryAt(*snapshot,homeRegion-1):-1;homeTargetValid=category>=0;if(homeTargetValid){earthUi_.view=0;earthUi_.category=category;earthUi_.page=0;earthUi_.selected=-1;}}
        if (homeRegion >= 0 && homeTargetValid && homeDetail_.enter(touchScene,now)) {
          if(protocol==0||protocol==1)internetHealthIpv6_=protocol==1;
          if(touchScene==SceneId::Infra||touchScene==SceneId::InfraWorld){
            takeMutex(lock_,portMAX_DELAY);
            infraView_=touchScene==SceneId::Infra?infra::View::Services:infra::View::World;
            if(touchScene==SceneId::InfraWorld){
              infraCountry_[0]=0;
              infraWorldOffset_=0;
              infraWorldPageAt_=now;
            }else infraOffset_=0;
            if(infraAction==1){
              infraView_=infra::View::Aws;infraAwsOffset_=0;
            }else if(infraAction==2||(infraAction<0&&touchScene==SceneId::Infra&&displayedIncidentService_[0])){
              const auto* incident=infraPublished_?
                infra::homeIncidentTarget(*infraPublished_,displayedIncidentService_,displayedIncidentEvent_,
                                          infraLastGood_&&now-infraLastGood_>120000):nullptr;
              if(incident){
                const size_t rows=portrait?portrait::infraServiceRows:infra::kServicesPerPage;
                infraOffset_=size_t(incident-infraPublished_->services)/rows*rows;
                if(incident->eventId[0])openInfraDetailLocked(incident->eventId,infra::View::Services);
                else if(infraAction<0&&!strcmp(incident->id,"aws")){infraView_=infra::View::Aws;infraAwsOffset_=0;}
              }else if(infraAction==2)homeDetail_.close();
            }
            giveMutex(lock_);
          }
          dirty_ = true;
        } else if(homeRegion>=0 && touchScene!=SceneId::OutdoorConditions && touchScene!=SceneId::AirQuality) {
          dirty_=true;
        } else {
          controller_.togglePause(now);
          dirty_ = true;
        }
      } else if(homeDetail_.activeFor(touchScene)&&!settingsOpen_&&!diagnosticOpen_&&!disasterDetail_&&
                !(disasterBanner_&&touch.y>=disaster_render::bannerTop(portrait))&&
                !(touchTravel_<24&&now-downAt_>=800)&&
                (controller_.scene()==SceneId::Infra||controller_.scene()==SceneId::InfraWorld)&&
                touchTravel_<=50&&releaseGesture!=Gesture::Next&&releaseGesture!=Gesture::Previous){
        homeDetail_.touch(now);
        if(infraView_==infra::View::World){
          const int worldCard=(portrait?portrait::infraWorldCardAt:infra::worldCardAt)(touch.x,touch.y);
          const int page=infra::worldPageAt(touch.x,touch.y,portrait);
          if(page==0){
            homeDetail_.close();controller_.restartSceneTimer(now);
          }else if(page>0){
            const size_t step=portrait?portrait::infraWorldRows:infra::kWorldRows;
            takeMutex(lock_,portMAX_DELAY);
            infra::WorldRow rows[infra::kEvents]{};
            const size_t count=infraPublished_?infra::worldRows(*infraPublished_,infraCountry_,rows,infra::kEvents):0;
            if(page==1&&infraWorldOffset_>=step)infraWorldOffset_-=step;
            if(page==2&&infraWorldOffset_+step<count)infraWorldOffset_+=step;
            infraWorldPageAt_=now;
            giveMutex(lock_);
          }else if(worldCard>=0){
            const size_t index=infraWorldOffset_+size_t(worldCard);
            takeMutex(lock_,portMAX_DELAY);infra::WorldRow rows[infra::kEvents]{};
            const size_t count=infraPublished_?infra::worldRows(*infraPublished_,infraCountry_,rows,infra::kEvents):0;
            if(index<count)openInfraDetailLocked(rows[index].event->id,infra::View::World);
            giveMutex(lock_);
          }else if(touch.y<platform_.display().height()-100){
            const auto map=portrait::infraWorldMap;
            const char* code=portrait?infra_world::countryAt(touch.x,touch.y,map.x,map.y,map.w,map.h):
                infra_world::countryAt(touch.x,touch.y,infra::detailMap.x,infra::detailMap.y,infra::detailMap.w,infra::detailMap.h);
            if(code){if(!strcmp(infraCountry_,code))infraCountry_[0]=0;else strlcpy(infraCountry_,code,sizeof(infraCountry_));infraWorldOffset_=0;infraWorldPageAt_=now;}
          }
          dirty_=true;
        }
        else if(infraView_==infra::View::Services){
          const bool forward=portrait?portrait::pageNext.contains(touch.x,touch.y):infra::serviceNext.contains(touch.x,touch.y);
          if(forward||(portrait&&portrait::pageBack.contains(touch.x,touch.y))){
            takeMutex(lock_,portMAX_DELAY);
            const size_t count=infraPublished_?infraPublished_->serviceCount:0;
            giveMutex(lock_);
            if(portrait)infraOffset_=portrait::infraListStep(infraOffset_,count,portrait::infraServiceRows,forward);
            else infraOffset_=infraOffset_+infra::kServicesPerPage<count?infraOffset_+infra::kServicesPerPage:0;
          }else if((portrait?portrait::infraAwsLink.contains(touch.x,touch.y):infra::awsLink.contains(touch.x,touch.y))){
            infraAwsOffset_=0;
            infraView_=infra::View::Aws;
          }else if(const int card=(portrait?portrait::infraServiceCardAt:infra::serviceCardAt)(touch.x,touch.y);card>=0){
            takeMutex(lock_,portMAX_DELAY);
            const size_t offset=portrait&&infraPublished_?
              portrait::infraListOffset(infraOffset_,infraPublished_->serviceCount,portrait::infraServiceRows):infraOffset_.load();
            const size_t i=offset+size_t(card);
            if(infraPublished_&&i<infraPublished_->serviceCount){
              const auto& service=infraPublished_->services[i];
              if(!strcmp(service.id,"aws")){
                infraAwsOffset_=0;
                infraView_=infra::View::Aws;
              }else if(service.eventId[0])openInfraDetailLocked(service.eventId,infra::View::Services);
            }
            giveMutex(lock_);
          }
          dirty_=true;
        }
        else if(infraView_==infra::View::Aws){
          takeMutex(lock_,portMAX_DELAY);
          const size_t count=infraPublished_?infraPublished_->regionCount:0;
          if(infraAwsOffset_>=count)infraAwsOffset_=0;
          size_t selected=count;
          if(infra::returnAt(touch.x,touch.y,portrait)){infraView_=infra::View::Services;}
          else if(portrait&&(infra::navigation(0,true).contains(touch.x,touch.y)||infra::navigation(2,true).contains(touch.x,touch.y))){
            const bool forward=infra::navigation(2,true).contains(touch.x,touch.y);
            if(forward&&infraAwsOffset_+portrait::infraAwsRows<count)infraAwsOffset_+=portrait::infraAwsRows;
            if(!forward&&infraAwsOffset_>=portrait::infraAwsRows)infraAwsOffset_-=portrait::infraAwsRows;
          } else if(!portrait&&infra::awsBack.contains(touch.x,touch.y)){
            infraAwsOffset_=infra::previousAwsPage(infraAwsOffset_,count);
          } else if(!portrait&&infra::awsNext.contains(touch.x,touch.y)){
            infraAwsOffset_=infra::nextAwsPage(infraAwsOffset_,count);
          } else if(!portrait&&infra::awsGlobal.contains(touch.x,touch.y)){
            selected=6;
          } else if(!portrait&&infra::awsUnknown.contains(touch.x,touch.y)){
            selected=7;
          } else if(const int card=(portrait?portrait::infraAwsCardAt:infra::awsCardAt)(touch.x,touch.y);card>=0){
            const size_t offset=portrait?portrait::infraListOffset(infraAwsOffset_,count,portrait::infraAwsRows):infraAwsOffset_;
            if(portrait||size_t(card)<infra::awsPageRows(offset,count))selected=offset+size_t(card);
          }
          if(selected<count&&infraPublished_->regions[selected].eventId[0]){
            openInfraDetailLocked(infraPublished_->regions[selected].eventId,infra::View::Aws);
          }
          giveMutex(lock_);dirty_=true;
        }
        else {
          takeMutex(lock_,portMAX_DELAY);
          if(infra::returnAt(touch.x,touch.y,portrait)){
            infraView_=infraPreviousView_;infraWorldPageAt_=now;closeInfraDetailLocked();dirty_=true;
          }else if(infra::retryDetailAt(touch.x,touch.y,portrait)&&canRetryInfraDetailLocked(now)){
            // Keep the current selection/cursor. Only the existing poller may issue HTTP requests.
            infraDetailRetryAt_=0;infraDetailFailed_=false;dirty_=true;
          }else if(infra::detailMatchesSelection(infraDetailPublished_.get(),infraSelectedId_,infraDetailReady_)){
            const size_t step=portrait?portrait::infraUpdateRows:infra::kDetailRows;
            const bool back=portrait?portrait::infraDetailBack.contains(touch.x,touch.y):infra::detailBack.contains(touch.x,touch.y);
            if(back&&infraDetailUpdateOffset_>=step){
              infraDetailUpdateOffset_-=step;dirty_=true;
            }else if(portrait?portrait::infraDetailNext.contains(touch.x,touch.y):infra::detailNext.contains(touch.x,touch.y)){
              if(infraDetailUpdateOffset_+step<infraDetailPublished_->count){
                infraDetailUpdateOffset_+=step;dirty_=true;
              }else if(infraDetailPublished_->nextCursor[0]){
                strlcpy(infraDetailCursor_,infraDetailPublished_->nextCursor,sizeof(infraDetailCursor_));
                infraDetailUpdateOffset_=0;
                ++infraDetailRequest_;infraDetailReady_=false;infraDetailFailed_=false;infraDetailRetryAt_=0;dirty_=true;
              }
            }
          }
          giveMutex(lock_);
        }
      } else if (homeDetail_.activeFor(touchScene) && !settingsOpen_ && !diagnosticOpen_ && !disasterDetail_ && !eewDetail_ &&
                 touchTravel_ < 24 && now - downAt_ < 800 &&
                 !(disasterBanner_ && touch.y >= disaster_render::bannerTop(portrait)) &&
                 (controller_.scene()==SceneId::Transit||controller_.scene()==SceneId::FuelPrices||
                  controller_.scene()==SceneId::CostOfLiving||controller_.scene()==SceneId::OutdoorConditions)){
        const SceneId scene=controller_.scene();bool handled=false;
        if(scene==SceneId::Transit){
          std::shared_ptr<const dailydata::Railway> snapshot;takeMutex(lock_,portMAX_DELAY);snapshot=railwayPublished_;giveMutex(lock_);
          static const dailydata::Railway empty{};const int oldView=dailyRailUi_.view,oldPage=dailyRailUi_.page;
          takeMutex(lock_,portMAX_DELAY);handled=(portrait?portrait::touchRailway:daily_render::touchRailway)(snapshot?*snapshot:empty,dailyRailUi_,touch.x,touch.y);giveMutex(lock_);
          if(handled){
            if(oldView!=dailyRailUi_.view&&dailyRailUi_.view==1)dailyRailUi_.page=0;
            if(dailyRailUi_.view==1&&(dailyRailUi_.page!=oldPage||oldView!=1)){dailyRailServerPage_=static_cast<uint32_t>(dailyRailUi_.page);++dailyQueryRevision_;}
            if(dailyRailUi_.favoriteToggle){dailyRailUi_.favoriteToggle=false;DailyMonitorSettings before{};takeMutex(lock_,portMAX_DELAY);before=settings_.daily;auto& d=settings_.daily;
              const dailydata::RailRoute* route=nullptr;if(dailyRailUi_.view==1&&snapshot&&dailyRailUi_.selected>=0&&dailyRailUi_.selected<snapshot->region.routeCount)route=&snapshot->region.routes[dailyRailUi_.selected];
              else if(dailyRailUi_.view==2&&snapshot&&dailyRailUi_.selected>=0&&dailyRailUi_.selected<snapshot->favoriteRouteCount)route=&snapshot->favoriteRoutes[dailyRailUi_.selected];
              if(route){size_t found=d.favoriteRouteCount;for(size_t i=0;i<d.favoriteRouteCount;++i)if(!strcmp(d.favoriteRouteIds[i],route->canonicalRouteId)){found=i;break;}
                if(found<d.favoriteRouteCount){for(size_t i=found+1;i<d.favoriteRouteCount;++i)strlcpy(d.favoriteRouteIds[i-1],d.favoriteRouteIds[i],sizeof(d.favoriteRouteIds[0]));d.favoriteRouteIds[--d.favoriteRouteCount][0]=0;}
                else if(d.favoriteRouteCount<8)strlcpy(d.favoriteRouteIds[d.favoriteRouteCount++],route->canonicalRouteId,sizeof(d.favoriteRouteIds[0]));}
              giveMutex(lock_);if(route){if(persistDailySettings(before))++dailyQueryRevision_;else editNotice_="お気に入りを保存できません";}
            }
          }
        }else if(scene==SceneId::FuelPrices){
          std::shared_ptr<const dailydata::FuelPrices> snapshot;takeMutex(lock_,portMAX_DELAY);snapshot=fuelPricesPublished_;giveMutex(lock_);
          takeMutex(lock_,portMAX_DELAY);const int before=dailyFuelUi_.product;handled=(portrait?portrait::touchFuel:daily_render::touchFuel)(dailyFuelUi_,touch.x,touch.y,snapshot&&int(snapshot->comparisonProduct)==dailyFuelUi_.product?snapshot->comparisonCount:0);giveMutex(lock_);
          if(handled&&before!=dailyFuelUi_.product){DailyMonitorSettings beforeSettings{};takeMutex(lock_,portMAX_DELAY);beforeSettings=settings_.daily;settings_.daily.fuelProduct=static_cast<uint8_t>(dailyFuelUi_.product);giveMutex(lock_);if(persistDailySettings(beforeSettings))++dailyQueryRevision_;}
        }else if(scene==SceneId::CostOfLiving){
          std::shared_ptr<const dailydata::CostOfLiving> snapshot;takeMutex(lock_,portMAX_DELAY);snapshot=costOfLivingPublished_;giveMutex(lock_);
          static const dailydata::CostOfLiving empty{};
          int previousView=0;
          takeMutex(lock_,portMAX_DELAY);previousView=dailyCostUi_.view;handled=(portrait?portrait::touchCost:daily_render::touchCost)(snapshot?*snapshot:empty,dailyCostUi_,touch.x,touch.y);giveMutex(lock_);
          if(handled&&daily_render::costCpiNeedsRefresh(previousView,dailyCostUi_.view,snapshot?snapshot->cpiSeriesCount:0))++dailyQueryRevision_;
          if(handled&&dailyCostUi_.view!=0)selectCostHistory(snapshot.get());
        }else{takeMutex(lock_,portMAX_DELAY);handled=(portrait?portrait::touchOutdoor:daily_render::touchOutdoor)(dailyOutdoorUi_,touch.x,touch.y);giveMutex(lock_);}
        if(handled)homeDetail_.touch(now);
        dirty_=true;
      } else if (homeDetail_.activeFor(touchScene) && !settingsOpen_ && !diagnosticOpen_ && !disasterDetail_ && !eewDetail_ &&
                 touchTravel_ < 24 && now - downAt_ < 800 &&
                 !(disasterBanner_ && touch.y >= disaster_render::bannerTop(portrait)) &&
                 (controller_.scene() == SceneId::Earth || controller_.scene() == SceneId::AirQuality ||
                  controller_.scene() == SceneId::SpaceWeather)) {
        bool handled = false;
        if (controller_.scene() == SceneId::Earth) { static const scenedata::Earth empty{}; takeMutex(lock_,portMAX_DELAY);auto earth=earthPublished_;giveMutex(lock_);handled=(portrait?portrait::touchEarth:scenerender::touchEarth)(earth?*earth:empty,earthUi_,touch.x,touch.y); }
        else if (controller_.scene() == SceneId::AirQuality) handled = (portrait?portrait::touchAir:scenerender::touchAir)(airUi_, touch.x, touch.y);
        else handled = (portrait?portrait::touchSpace:scenerender::touchSpace)(spaceUi_, touch.x, touch.y);
        if (handled) homeDetail_.touch(now);
        else if (releaseGesture == Gesture::TogglePause) controller_.togglePause(now);
        dirty_ = true;
      } else if(const auto control=(portrait?portrait::internetMapControlAt:internet_health::mapControlAt)(touch.x,touch.y);
                homeDetail_.activeFor(touchScene)&&!settingsOpen_&&!diagnosticOpen_&&!disasterDetail_&&controller_.scene()==SceneId::InternetHealth&&
                touchTravel_<24&&now-downAt_<800&&
                (control.family||control.root>=0||
                 (touch.x>=internetMap.x&&touch.x<internetMap.x+internetMap.w&&
                  touch.y>=internetMap.y&&touch.y<internetMap.y+internetMap.h))){
        if(control.family){homeDetail_.touch(now);internetHealthIpv6_=!internetHealthIpv6_;}
        else if(control.root>=0){homeDetail_.touch(now);internetHealthRoot_=static_cast<size_t>(control.root);}
        else {
          takeMutex(lock_,portMAX_DELAY);
          const auto snapshot=internetHealthPublished_;
          giveMutex(lock_);
          static const internet_health::WorldSnapshot empty{};
          const auto map=internetMap;
          const char* code=internet_health::mapCountryAt(snapshot?*snapshot:empty,touch.x,touch.y,map.x,map.y,map.w,map.h);
          if(code){homeDetail_.touch(now);takeMutex(lock_,portMAX_DELAY);if(strcmp(internetHealthCountry_,code)){strlcpy(internetHealthCountry_,code,sizeof(internetHealthCountry_));internetHealthDetailRetryAt_.store(0);++internetHealthRevision_;}giveMutex(lock_);}else controller_.togglePause(now);
        }
        dirty_=true;
      } else if (disasterDetail_ && !settingsOpen_ && !diagnosticOpen_) {
        if((disasterTab_==0||disasterTab_==1)&&disaster_render::contains(disaster_render::mapToggle,touch.x,touch.y)){if(disasterTab_==0)weatherMap_=!weatherMap_;else typhoonMap_=!typhoonMap_;disasterDetailUntil_=0;dirty_=true;}
        else if(disasterTab_==2&&touch.y<719){
          if(historyMap_){
            if(touch.y>=660&&touch.x>=514&&touch.x<973){if(touch.x<667)quakeViewportReady_=false;else if(touch.x<820){disaster_map::GeoPoint point;if(mapRepresentative(point)){quakeViewport_.bounds=disaster_map::centered(point,100,1.58);quakeViewport_.zoom=1;quakeViewport_.panX=quakeViewport_.panY=0;quakeViewport_.mode=disaster_map::Mode::Current;}}else{quakeViewport_.bounds={20,122,46,154};quakeViewport_.zoom=1;quakeViewport_.panX=quakeViewport_.panY=0;quakeViewport_.mode=disaster_map::Mode::National;}}
            else if(touch.y>=660&&touch.x>=30&&touch.x<280)historyMap_=false;
            else if(disaster_render::contains(disaster_render::quakeNext,touch.x,touch.y)&&shownHistoryDetail_&&shownHistoryDetail_->count>2)quakeObservationOffset_=(quakeObservationOffset_+2)%shownHistoryDetail_->count;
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
        }else if(disasterTab_==3&&disasterPage_==0&&disaster_render::tsunamiMapActionAt(touch.x,touch.y)!=disaster_render::TsunamiMapAction::None){
          switch(disaster_render::tsunamiMapActionAt(touch.x,touch.y)){
            case disaster_render::TsunamiMapAction::ShowAreas:disasterPage_=2;tsunamiAreaOffset_=0;dirty_=true;break;
            case disaster_render::TsunamiMapAction::Mute:takeMutex(lock_,portMAX_DELAY);tsunamiMuted_=true;giveMutex(lock_);dirty_=true;break;
            case disaster_render::TsunamiMapAction::Acknowledge:disasterDetail_=false;disasterDetailUntil_=0;dirty_=true;break;
            case disaster_render::TsunamiMapAction::ShowHistory:disasterPage_=1;tsunamiHistoryOffset_=0;requestHistory(false,nullptr,nullptr,true);dirty_=true;break;
            case disaster_render::TsunamiMapAction::NationalView:tsunamiSelectedCode_[0]=0;tsunamiViewport_.bounds={20,122,46,154};tsunamiViewport_.zoom=1;tsunamiViewport_.panX=tsunamiViewport_.panY=0;tsunamiViewport_.mode=disaster_map::Mode::National;tsunamiViewportReady_=true;dirty_=true;break;
            case disaster_render::TsunamiMapAction::None:break;
          }
        }else if(disasterTab_==3&&disasterPage_==2&&
                 (disaster_render::contains(disaster_render::kTsunamiAreasPreviousButton,touch.x,touch.y)||
                  disaster_render::contains(disaster_render::kTsunamiAreasNextButton,touch.x,touch.y)||
                  disaster_render::contains(disaster_render::kTsunamiReturnMapButton,touch.x,touch.y))){
          if(disaster_render::contains(disaster_render::kTsunamiReturnMapButton,touch.x,touch.y))disasterPage_=0;
          else if(disaster_render::contains(disaster_render::kTsunamiAreasNextButton,touch.x,touch.y)){
            unsigned active=0;
            if(displayedLiveTsunami_)for(size_t i=0;i<displayedLiveTsunami_->areaCount;++i){
              const auto& a=displayedLiveTsunami_->areas[i];
              if(a.active&&!a.cancel)++active;
            }
            if(tsunamiAreaOffset_+5<active)tsunamiAreaOffset_+=5;
          }
          else if(tsunamiAreaOffset_>=5)tsunamiAreaOffset_-=5;
          dirty_=true;
        }else if(disasterTab_==3&&disasterPage_==1&&
                 (disaster_render::contains(disaster_render::kTsunamiHistoryNextButton,touch.x,touch.y)||
                  disaster_render::contains(disaster_render::kTsunamiReturnMapButton,touch.x,touch.y))){
          if(disaster_render::contains(disaster_render::kTsunamiHistoryNextButton,touch.x,touch.y)&&shownTsunamiHistory_){if(tsunamiHistoryOffset_+5<shownTsunamiHistory_->count)tsunamiHistoryOffset_+=5;else if(shownTsunamiHistory_->nextCursor[0]){tsunamiHistoryOffset_=0;requestHistory(false,nullptr,shownTsunamiHistory_->nextCursor,true);}dirty_=true;}
          else if(disaster_render::contains(disaster_render::kTsunamiReturnMapButton,touch.x,touch.y)){disasterPage_=0;dirty_=true;}
        }
        else if(const int navTab=disaster_render::navigationTabAt(touch.x,touch.y);navTab>=0){disasterTab_=navTab;weatherMap_=typhoonMap_=false;historyMap_=false;tsunamiViewportReady_=false;disasterPage_=0;disasterDetailUntil_=0;if(disasterTab_==2&&(!shownHistoryPage_||historyNew_)){historyNew_=false;resetHistoryFilter();}}
        else if(disaster_render::navigationCloseAt(touch.x,touch.y))disasterDetail_=false;
        else if(disaster_render::contains(disaster_render::weatherNext,touch.x,touch.y)){
          if(disasterTab_==0&&displayedAlerts_.count>4)disasterPage_=(disasterPage_+1)%int((displayedAlerts_.count-1+2)/3);
          else if(disasterTab_==1&&displayedTyphoons_&&displayedTyphoons_->count)disasterPage_=(disasterPage_+1)%int(displayedTyphoons_->count);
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
      else if (disasterBanner_ && touchTravel_ < 24 && now - downAt_ < 800 && touch.y >= disaster_render::bannerTop(portrait)) {
        disasterDetail_ = true; disasterDetailUntil_ = 0; disasterPage_ = 0; disasterTab_ = displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled?3:(shownRecentQuake_&&epoch-shownRecentQuake_->reported<=1800)||(shownLocalQuake_&&static_cast<int32_t>(localQuakeNoticeUntil_.load()-now)>0)?2:0;if(disasterTab_==2)resetHistoryFilter(); dirty_ = true;
      } else if(galleryTap&&!galleryDetailOpen_){
        takeMutex(lock_,portMAX_DELAY);const auto* current=gallery::selected(galleryPublished_.get(),galleryIndex_);
        galleryReading_={};galleryDescriptionPage_=0;galleryDescriptionPages_=1;
        galleryDetailOpen_=true;galleryDetailLoaded_=false;galleryDetailData_.reset();galleryDetailRequestId_[0]='\0';
        if(current&&!galleryBrowseEmpty_)strlcpy(galleryDetailRequestId_,current->id,sizeof(galleryDetailRequestId_));
        ++galleryRevision_;++shared_.revision;
        giveMutex(lock_);dirty_=true;
      } else if(const int action=gallery::workActionAt(touch.x,touch.y);
                galleryTap&&galleryDetailOpen_&&action>=0&&action<3){
        char id[97]{};bool actionOk=false;
        takeMutex(lock_,portMAX_DELAY);const auto* current=gallery::selected(galleryPublished_.get(),galleryIndex_);
        if(current&&!galleryBrowseEmpty_){strlcpy(id,current->id,sizeof(id));
          if(action==0){actionOk=galleryToggleFavorite(galleryLibrary_,id);
            if(actionOk&&galleryLibrary_.favoritesOnly){bool found=false;if(galleryIsFavorite(galleryLibrary_,id)){strlcpy(galleryBrowseArtworkId_,id,sizeof(galleryBrowseArtworkId_));found=true;}
              else for(size_t i=0;i<galleryLibrary_.favoriteCount;++i)if(!galleryIsHidden(galleryLibrary_,galleryLibrary_.favoriteArtworkIds[i])){strlcpy(galleryBrowseArtworkId_,galleryLibrary_.favoriteArtworkIds[i],sizeof(galleryBrowseArtworkId_));found=true;break;}
              galleryBrowseEmpty_=!found;++gallerySettingsRevision_;}}
          else if(action==1){if(galleryLibrary_.pinnedArtworkId[0]&&!strcmp(galleryLibrary_.pinnedArtworkId,id))galleryUnpinArtwork(galleryLibrary_);else galleryPinArtwork(galleryLibrary_,id);actionOk=true;}
          else if(galleryIsHidden(galleryLibrary_,id)){galleryUnhideArtwork(galleryLibrary_,id);actionOk=true;}
          else if((actionOk=galleryHideArtwork(galleryLibrary_,id))){
            if(!strcmp(galleryLibrary_.pinnedArtworkId,id))galleryUnpinArtwork(galleryLibrary_);
            galleryBrowseArtworkId_[0]='\0';galleryBrowseEmpty_=false;galleryBrowsingHistory_=false;
            galleryPendingData_.reset();galleryHasPendingSelection_=false;closeGalleryDetailLocked();
          }}
        if(id[0]&&actionOk){markGalleryLibraryDirtyLocked();++galleryRevision_;++shared_.revision;}
        giveMutex(lock_);
        if(id[0]&&action!=0&&actionOk)++gallerySettingsRevision_;

        if(id[0])editNotice_=actionOk?"Gallery変更を保存しています":"登録上限です";
        dirty_=true;
      } else if(galleryTap&&galleryDetailOpen_&&gallery::closeDetailButton.contains(touch.x,touch.y)){
        takeMutex(lock_,portMAX_DELAY);closeGalleryDetailLocked();giveMutex(lock_);dirty_=true;
      } else if(galleryTap&&galleryDetailOpen_&&
                (gallery::previousButton.contains(touch.x,touch.y)||gallery::nextButton.contains(touch.x,touch.y))){
        const bool previous=gallery::previousButton.contains(touch.x,touch.y);
        takeMutex(lock_,portMAX_DELAY);
        if(galleryBrowsingHistory_&&galleryLibrary_.historyCount){size_t current=galleryLibrary_.historyCount;
          for(size_t i=0;i<galleryLibrary_.historyCount;++i)if(!strcmp(galleryLibrary_.history[i].artworkId,galleryBrowseArtworkId_)){current=i;break;}
          if(current==galleryLibrary_.historyCount){current=0;}
          const size_t n=galleryLibrary_.historyCount;size_t target=current;bool found=false;
          for(size_t step=1;step<=n;++step){const size_t candidate=previous?(current+n-(step%n))%n:(current+step)%n;
            if(!galleryIsHidden(galleryLibrary_,galleryLibrary_.history[candidate].artworkId)){target=candidate;found=true;break;}}
          galleryBrowseEmpty_=!found;if(found)strlcpy(galleryBrowseArtworkId_,galleryLibrary_.history[target].artworkId,sizeof(galleryBrowseArtworkId_));else galleryBrowseArtworkId_[0]='\0';
          galleryPendingData_.reset();galleryHasPendingSelection_=false;closeGalleryDetailLocked();++gallerySettingsRevision_;
        }else if(galleryLibrary_.favoritesOnly&&galleryLibrary_.favoriteCount){size_t current=galleryLibrary_.favoriteCount;
          for(size_t i=0;i<galleryLibrary_.favoriteCount;++i)if(!strcmp(galleryLibrary_.favoriteArtworkIds[i],galleryBrowseArtworkId_)){current=i;break;}
          if(current==galleryLibrary_.favoriteCount){current=0;}
          const size_t n=galleryLibrary_.favoriteCount;size_t target=current;bool found=false;
          for(size_t step=1;step<=n;++step){const size_t candidate=previous?(current+n-(step%n))%n:(current+step)%n;
            if(!galleryIsHidden(galleryLibrary_,galleryLibrary_.favoriteArtworkIds[candidate])){target=candidate;found=true;break;}}
          galleryBrowseEmpty_=!found;if(found)strlcpy(galleryBrowseArtworkId_,galleryLibrary_.favoriteArtworkIds[target],sizeof(galleryBrowseArtworkId_));else galleryBrowseArtworkId_[0]='\0';
          galleryPendingData_.reset();galleryHasPendingSelection_=false;closeGalleryDetailLocked();++gallerySettingsRevision_;
        }else if(galleryPublished_&&galleryPublished_->count>1&&!galleryLibrary_.pinnedArtworkId[0]){
          const size_t base=galleryHasPendingSelection_&&!galleryPendingData_?galleryPendingIndex_:galleryIndex_;
          const size_t target=galleryAdjacentArtworkIndex(*galleryPublished_,galleryLibrary_,base,previous?-1:1,static_cast<uint32_t>(time(nullptr)),&galleryFailedImages_);
          closeGalleryDetailLocked();
          if(!previous&&!galleryHasUnseenArtwork(*galleryPublished_,galleryLibrary_,uint32_t(time(nullptr)),&galleryFailedImages_)){
            // Wake the same bounded refill path used by automatic rotation.
            galleryArtworkNextAt_=now;
          }else{
            selectGalleryArtworkLocked(target);
            galleryArtworkNextAt_=now+settings_.gallery.artworkIntervalSeconds*1000u;
          }
        }
        giveMutex(lock_);dirty_=true;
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
      if(galleryTap&&controller_.scene()==SceneId::Gallery)controller_.restartSceneTimer(now);
    }
    if(!settingsOpen_ || settingsPage_!=settings_navigation::kLocationPage)showLocalFix_=false;
    if(settingsOpen_ && (settingsPage_==settings_navigation::kLocationPage || settingsPage_==settings_navigation::kCommunicationPage)
       && now-linkUiAt_>=1000) {linkUiAt_=now;dirty_=true;}
    if (settingsOpen_ && wifiUi_.page == miruba::WifiSettings::Page::Closed && !otaConfirmOpen_ && !otaRollbackConfirmOpen_ && now - editAt_ >= 60000) {
      settingsOpen_ = false;
      dirty_ = true;
    }
    const auto scene = controller_.scene();
    if(scene!=SceneId::Gallery&&galleryDetailOpen_){
      takeMutex(lock_,portMAX_DELAY);
      closeGalleryDetailLocked();
      giveMutex(lock_);
    }
    homeDetail_.sceneChanged(scene);
    if(!settingsOpen_){profileOpen_=false;discardSettingsOpen_=false;}
    if(!homeDetail_.activeFor(scene)){
      selectedServiceId_[0]=0;
      if(serviceUi_.page!=v2::Page::Home||scene!=SceneId::MyInfra)serviceUi_={};
    }
    elevationRequested_=scene==SceneId::Journey&&serviceUi_.page==v2::Page::JourneyAltitude&&
        elevationEnabled_&&!settingsOpen_&&!diagnosticOpen_&&!disasterDetail_&&!eewDetail_;
    if(!homeDetail_.activeFor(SceneId::CostOfLiving)&&strcmp(costHistoryId_,overallCpi)!=0)
      selectCostHistory(nullptr);
    if(!homeDetail_.active && infraView_==infra::View::Detail){
      takeMutex(lock_,portMAX_DELAY);
      closeInfraDetailLocked();
      giveMutex(lock_);
      infraView_=infraPreviousView_;
    }
    if(scene!=lastScene_&&infraView_==infra::View::Detail){takeMutex(lock_,portMAX_DELAY);closeInfraDetailLocked();giveMutex(lock_);infraView_=infra::View::Services;}
    resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 18);
    refreshDisaster(now, epoch, scene);
    serviceOrientation(now);
    if(scene==SceneId::Infra||scene==SceneId::InfraWorld){
      if(scene!=lastScene_){infraView_=scene==SceneId::Infra?infra::View::Services:infra::View::World;infraAutoPage_=controller_.infraPage();infraWorldOffset_=0;infraWorldPageAt_=now;if(scene==SceneId::Infra)infraOffset_=0;}
      else if(scene==SceneId::Infra&&!homeDetail_.activeFor(scene)&&infraAutoPage_!=controller_.infraPage()){infraAutoPage_=controller_.infraPage();infraOffset_=0;infraView_=infra::View::Services;dirty_=true;}
      takeMutex(lock_,portMAX_DELAY);
      if(infraView_==infra::View::World&&infraPublished_){
        infra::WorldRow rows[infra::kEvents]{};const size_t count=infra::worldRows(*infraPublished_,infraCountry_,rows,infra::kEvents);
        if(infraWorldOffset_&&infraWorldOffset_>=count){infraWorldOffset_=0;infraWorldPageAt_=now;dirty_=true;}
        const size_t rowsPerPage=portraitDisplay()?portrait::infraWorldRows:infra::kWorldRows;
        const size_t pages=(count+rowsPerPage-1)/rowsPerPage;
        if(pages>1&&!touchDown_&&homeDetail_.activeFor(scene)&&!controller_.paused()){
          uint32_t interval=6000;for(const auto& entry:settings_.rotation)if(entry.id==SceneId::InfraWorld){interval=std::min<uint32_t>(6000,std::max<uint32_t>(2000,entry.seconds*1000u/pages));break;}
          if(now-infraWorldPageAt_>=interval){infraWorldOffset_=(infraWorldOffset_+rowsPerPage<count)?infraWorldOffset_+rowsPerPage:0;infraWorldPageAt_=now;dirty_=true;}
        }
      }
      if(infraDrawnRevision_!=infraRevision_||now-infraFreshnessAt_>=10000){dirty_=true;infraDrawnRevision_=infraRevision_;infraFreshnessAt_=now;}giveMutex(lock_);}
    if(scene==SceneId::InternetHealth){
      takeMutex(lock_,portMAX_DELAY);
      const uint64_t staleKey=internetHealthPublished_?internet_health::worldStaleKey(*internetHealthPublished_,epoch):0;
      if(internetHealthRevision_!=internetHealthDrawn_||internetHealthStaleKey_!=staleKey){
        dirty_=true;internetHealthDrawn_=internetHealthRevision_;internetHealthStaleKey_=staleKey;
      }
      giveMutex(lock_);
    }
    if (scene != lastScene_ && scene == SceneId::Markets) changeMarket();
    if(scene!=lastScene_&&lastScene_==SceneId::News){
      takeMutex(lock_,portMAX_DELAY);
      newsReader_.clear();
      giveMutex(lock_);
    }
    if (scene != lastScene_ && scene == SceneId::News) changeNews(epoch);
    uint32_t revision, monitorRevision,spaceViewRevision;
    takeMutex(lock_, portMAX_DELAY);
    spaceViewRevision=spaceAlertsRevision_.load();
    revision = shared_.revision + internetHealthRevision_ + spaceViewRevision;
    // Image and detail fetches finish independently of environmental sensors.
    // Use the same generation as the data published under this lock.
    monitorRevision=scene==SceneId::Gallery?galleryRevision_:monitorSceneRevision_;
    giveMutex(lock_);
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
      PX_TIME(Brightness);
      platform_.setBrightness(brightness);
      lastBrightness_ = brightness;
    }
    const bool ui = settingsOpen_ || diagnosticOpen_ || wifiUi_.page != miruba::WifiSettings::Page::Closed || disasterDetail_ || eewDetail_;
    const bool galleryView = !ui && scene == SceneId::Gallery;
    // Portrait art leaves a separate top margin. Landscape art fills the screen.
    const bool showDeviceStatus = !galleryView || portraitDisplay();
    deviceStatus_.settingsHeader = portraitDisplay() && !eewDetail_ &&
        (settingsOpen_ || wifiUi_.page != miruba::WifiSettings::Page::Closed);
#if PIXOVUE_CELLULAR
    galleryForeground_=galleryView;
#endif
    if(!galleryView)galleryVisible_=false;
    const bool homeView = !ui && scene != SceneId::Night && !homeDetail_.activeFor(scene);
    resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 12);
    refreshDeviceStatus(now, epoch, scene, ui);
    if (galleryView) deviceStatus_.showTime = false;  // Gallery controls its own clock.
    if (!canDraw(now)) { dirty_=true; return; }
    if (diagnosticOpen_ && !eewDetail_) {
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 7);
      deviceStatusDrawn_ = false;
      renderResources_.invalidateStatus();
      drawDiagnosticFrame(now);
      return;
    }
    const bool timed = scene == SceneId::Clock || scene == SceneId::Night;
    const bool galleryClockDue = galleryView && settings_.gallery.showClock && minute != lastMinute_;
    const bool phaseChanged = themePhase(minute) != lastPhase_;
    const bool spaceHomeView=homeView&&scene==SceneId::SpaceWeather;
    const bool spaceDetailView=homeDetail_.activeFor(SceneId::SpaceWeather)&&!ui;
    const auto spaceEpoch=trusted_?static_cast<int64_t>(epoch):0;
    if(spaceHomeView&&(dirty_||scene!=lastScene_||spaceHomeReviewEpoch_!=spaceEpoch||
       spaceHomeReviewedSceneRevision_!=monitorRevision||spaceHomeReviewedAlertsRevision_!=spaceViewRevision)){
      reviewSpaceHome(spaceEpoch,now);
      spaceHomeReviewEpoch_=spaceEpoch;
      spaceHomeReviewedSceneRevision_=monitorRevision;
      spaceHomeReviewedAlertsRevision_=spaceViewRevision;
    }
    const bool spaceHomeChanged=spaceHomeView&&spaceHomeModel_.visualKey!=spaceHomeDrawnKey_;
    const bool spaceDetailChanged=spaceDetailView&&spaceDetailDrawnAlertsRevision_!=spaceViewRevision;
    const bool monitorScene = scene==SceneId::Earth||scene==SceneId::Satellite||scene==SceneId::DayNight||scene==SceneId::AirQuality||spaceDetailView;
    const bool earthSolarDue = monitorScene && epoch > 0 && epoch / 300 != lastSolarBucket_;
    bool spaceVisualExpired=false,spaceVisualPending=false;
    takeMutex(lock_,portMAX_DELAY);
    if(spaceAlertsVisualPending_&&((trusted_&&epoch>=spaceAlertsVisualExpiresAt_)||(spaceAlertsVisualShown_&&now-spaceAlertsVisualShownAt_>=8000))){spaceAlertsVisualPending_=false;spaceAlertsVisualShown_=false;spaceVisualExpired=true;}
    spaceVisualPending=spaceAlertsVisualPending_;
    giveMutex(lock_);
    if(spaceVisualExpired)dirty_=true;
    const bool patchSpaceHome=spaceHomeChanged&&spaceHomeCanPatch_&&scene==lastScene_&&!dirty_&&!phaseChanged&&
        lastTrusted_==trusted_&&!spaceVisualPending&&!disasterBanner_&&!otaBusy_&&!otaInstallScreen_&&!eewApiPriority_;
    const bool spaceVisualNeedsFrame=spaceHomeView&&spaceVisualPending&&revision!=lastRevision_;
    const bool checkHome = !ui && (home::usesServiceLayout(scene) || home::usesWeatherData(scene) || scene==SceneId::Traffic ||
        scene==SceneId::AirQuality || scene==SceneId::OutdoorConditions);
    bool timeChanged=false;
    if (checkHome && (homeCheckedAt_!=spaceEpoch || scene!=lastScene_ || revision!=lastRevision_ || dirty_)) {
      const auto timeKey=homeRenderTime(scene,spaceEpoch);
      timeChanged=homeTimeKey_!=timeKey;
      homeCheckedAt_=spaceEpoch;
      homeTimeKey_=timeKey;
    }
    const bool wakeChanged=scene==SceneId::Night&&lastNightWake_!=controller_.wakeBoost();
    const bool request = wakeChanged || timeChanged || dirty_ || scene != lastScene_ || (timed && minute != lastMinute_) || phaseChanged ||
                         revision != lastRevision_ || lastTrusted_ != trusted_ || earthSolarDue || galleryClockDue ||
                         spaceHomeChanged || spaceDetailChanged;
    if (request) {
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 13);
      auto data = snapshot(epoch);
      lastNightWake_=data.nightWake;
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 14);
      const bool dynamicMonitor = home::usesServiceLayout(scene) || scene==SceneId::AirQuality || scene==SceneId::OutdoorConditions;
      observatory::ClockKeys clockKeys;
      const auto key = uint64_t(platform_.orientationGeneration()) ^ fingerprint(scene, data, monitorRevision, epoch/300,clockKeys) ^ (dynamicMonitor ? homeTimeKey_ : 0);
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), resetdiag::kFingerprintDoneStage);
      const bool unchanged =
          !dirty_ && !ui && scene == lastScene_ && key == lastVisualKey_ && lastTrusted_ == trusted_;
      const auto start = esp_timer_get_time();
      const bool tick=timed && minute!=lastMinute_;
      const bool clockPatch=scene==SceneId::Clock && observatory::clockSynced(data) && drawnClockKeys_!=clockKeys;
      const bool nightPatch=scene==SceneId::Night && tick;
      if (unchanged && (clockPatch||nightPatch) && renderResources_.clockValid &&
          !disasterDetail_ && !eewDetail_) {
        DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene,
                             true);
        home::Rect box{renderResources_.patchX,renderResources_.patchY,
                       renderResources_.patchW,renderResources_.patchH};
        if(clockPatch) {
          box=observatory::clockPatch(canvas,data,portraitDisplay(),drawnClockKeys_,clockKeys);
        }else{
          canvas.rect(box.x,box.y,box.w,box.h,rgb(0x080c0d));
          drawNightTime(canvas,data,portraitDisplay());
        }
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 16);
        if (!submitFrame(box.x,box.y,box.w,box.h))return;
        recordFrame(start,now);
      } else if ((!unchanged || clockPatch || (tick && scene==SceneId::Night) || earthSolarDue || galleryClockDue ||
                  spaceHomeChanged || spaceDetailChanged || spaceVisualNeedsFrame) &&
                 !(patchSpaceHome&&drawSpaceHomePatch(start,now,minute))) {
        const auto priorView=renderedView_;
        const auto priorTargets=drawnHomeTargets_;
        const auto priorHomeScene=drawnHomeScene_;
        const auto priorServiceRevision=drawnServiceRevision_;
        const auto priorSpaceKey=spaceHomeDrawnKey_;
        const auto priorSpaceFamily=spaceHomeDrawnFamily_;
        const bool priorSpacePrimary=spaceHomeDrawnPrimary_, priorSpaceProton=spaceHomeDrawnProton_;
        const auto priorSpaceDetail=spaceDetailDrawnAlertsRevision_;
        std::shared_ptr<const GalleryData> renderedGallery;
        const GalleryArtwork* renderedArtwork=nullptr;
        gallery::Image renderedImage;
        spaceHomeCanPatch_=false;
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 15);
        renderResources_.invalidateClock();
        auto& display = platform_.display();
        DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene,
                             !ui && !disasterDetail_ && !eewDetail_);
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene),
                                   (scene == SceneId::Infra || scene == SceneId::InfraWorld) &&
                                           infraView_ == infra::View::World
                                       ? 3
                                       : 15);
        if (eewDetail_) { drawEewDetail(canvas); renderedView_="eew"; }
        else if (wifiUi_.page != miruba::WifiSettings::Page::Closed)
          wifiUi_.draw(display,canvas);
        else if (settingsOpen_)
          drawSettings(canvas);
        else if (disasterDetail_) { drawDisasterDetail(canvas); renderedView_="disaster"; }
        else if(scene==SceneId::Infra||scene==SceneId::InfraWorld){
          if(homeDetail_.activeFor(scene))drawInfra(canvas,scene);
          else {
            takeMutex(lock_,portMAX_DELAY);
            auto snapshot=infraPublished_;
            const bool expired=infraLastGood_&&millis()-infraLastGood_>120000;
            const auto* item=scene==SceneId::Infra&&snapshot&&infraAutoPage_&&!expired?
              infra::incidentAt(*snapshot,infraAutoPage_-1):nullptr;
            strlcpy(displayedIncidentService_,item?item->id:"",sizeof(displayedIncidentService_));
            strlcpy(displayedIncidentEvent_,item?item->eventId:"",sizeof(displayedIncidentEvent_));
            std::shared_ptr<const uint8_t> logo;
            size_t logoBytes=0;
            if(item&&item->logoHash[0])for(const auto& entry:infraLogos_){
              if(entry.bytes&&!strcmp(item->logoHash,entry.hash)){logo=entry.bytes;logoBytes=entry.size;break;}
            }
            giveMutex(lock_);
            static const infra::Snapshot emptyInfra{};
            const auto homeView=scene==SceneId::Infra?infra::View::Services:infra::View::World;
            if(portraitDisplay())portrait::renderInfraHome(canvas,snapshot?*snapshot:emptyInfra,homeView,
                disasterBanner_,infraAutoPage_,expired,logo.get(),logoBytes);
            else infra::renderHome(canvas,snapshot?*snapshot:emptyInfra,homeView,disasterBanner_,infraAutoPage_,expired,logo.get(),logoBytes);
          }

          renderedView_=sceneName(scene);
        }
        else if(scene==SceneId::InternetHealth){
          std::shared_ptr<const internet_health::WorldSnapshot> health;takeMutex(lock_,portMAX_DELAY);health=internetHealthPublished_;giveMutex(lock_);
          static const internet_health::WorldSnapshot empty{};
          std::shared_ptr<const internet_health::WorldDetail> detail;takeMutex(lock_,portMAX_DELAY);detail=internetHealthDetail_;giveMutex(lock_);
          if(portraitDisplay())portrait::internetHealth(canvas,health?*health:empty,detail.get(),
              internetHealthCountry_,internetHealthIpv6_,internetHealthRoot_,trusted_,epoch,homeDetail_.activeFor(scene),disasterBanner_);
          else if(homeDetail_.activeFor(scene))internet_health::renderWorld(canvas,health?*health:empty,detail.get(),internetHealthCountry_,internetHealthIpv6_,internetHealthRoot_,trusted_,static_cast<int64_t>(epoch),display.width(),display.height());
          else internet_health::renderHome(canvas,health?*health:empty,detail.get(),internetHealthCountry_,internetHealthIpv6_,internetHealthRoot_,trusted_,static_cast<int64_t>(epoch),disasterBanner_);

          renderedView_=sceneName(scene);
        }
        else if(scene==SceneId::Earth||scene==SceneId::Satellite||scene==SceneId::DayNight||scene==SceneId::AirQuality||scene==SceneId::SpaceWeather){
          std::shared_ptr<const scenedata::Earth> earth;std::shared_ptr<const scenedata::AirQuality> air;std::shared_ptr<const scenedata::SpaceWeather> space;
          std::shared_ptr<const spacealert::Snapshot> alerts;SpaceWeatherAlertSettings alertSettings{};
          std::shared_ptr<const uint8_t> image;size_t imageSize=0;char imageId[65]{};
          takeMutex(lock_,portMAX_DELAY);earth=earthPublished_;air=airQualityPublished_;space=spaceWeatherPublished_;alerts=spaceAlertsPublished_;alertSettings=settings_.spaceWeatherAlerts;image=earthImage_;imageSize=earthImageSize_;strlcpy(imageId,earthImageId_,sizeof(imageId));giveMutex(lock_);
          const bool dark=data.theme==Theme::Dark||(data.theme==Theme::Auto&&(minute<360||minute>=1200));
          if(scene==SceneId::Earth||scene==SceneId::Satellite||scene==SceneId::DayNight){
            static const scenedata::Earth empty{};
            const auto& dataEarth=earth?*earth:empty;
            if(scene==SceneId::Earth&&homeDetail_.activeFor(scene)){
              if(portraitDisplay())portrait::earth(canvas,dataEarth,earthUi_,epoch,dark,true);
              else scenerender::earth(canvas,dataEarth,earthUi_,epoch,dark);
            }else{
              auto view=scene==SceneId::Earth?earthUi_:scenerender::EarthUi{};
              view.view=scene==SceneId::Satellite?1:scene==SceneId::DayNight?2:0;
              const bool matching=scene==SceneId::Satellite&&image&&dataEarth.satellite.assetId[0]&&!std::strcmp(dataEarth.satellite.assetId,imageId);
              satelliteFrameShown_=matching&&scenerender::satelliteMetadataValid(dataEarth.satellite,epoch);
              view.fullSatellite=fullSatellite_;
              if(portraitDisplay())portrait::earth(canvas,dataEarth,view,epoch,dark,false,
                  matching?image.get():nullptr,matching?imageSize:0,disasterBanner_,&data);
              else scenerender::earthHome(canvas,dataEarth,view,epoch,dark,matching?image.get():nullptr,matching?imageSize:0,disasterBanner_,&data);
            }
          }
          else if(scene==SceneId::AirQuality) {
            static const scenedata::AirQuality empty{};
            const auto& view = air && !ambientAuthBlocked_ ? *air : empty;
            if(portraitDisplay())portrait::air(canvas,view,airUi_,spaceEpoch,dark,homeDetail_.activeFor(scene),disasterBanner_);
            else if(homeDetail_.activeFor(scene))scenerender::air(canvas,view,airUi_,spaceEpoch,dark);
            else scenerender::airHome(canvas,view,airUi_,spaceEpoch,dark,disasterBanner_);
            if(!homeDetail_.activeFor(scene)){
              drawnHomeScene_ = scene;
              for (size_t i=0; i<drawnHomeTargets_.size(); ++i)
                drawnHomeTargets_[i]=scenerender::airHomeMetric(view,spaceEpoch,i);
            }
          }
          else {
            static const scenedata::SpaceWeather emptySpace{};
            static const spacealert::Snapshot emptyAlerts{};
            const auto& dataSpace=space?*space:emptySpace;
            const auto* alertView=alertSettings.pollingEnabled&&alerts?alerts.get():&emptyAlerts;
            // The immutable snapshot lives in PSRAM. Carry only presentation state on the UI stack.
            auto coverage=alertView->coverage;
            if(!alertSettings.pollingEnabled)coverage=spacealert::Coverage::Disabled;
            else if(!spaceAlertsDecoded_)coverage=spacealert::Coverage::Unknown;
            if(homeDetail_.activeFor(scene)){
              if(portraitDisplay())portrait::space(canvas,dataSpace,spaceUi_,spaceHomeModel_,spaceEpoch,dark,true,alertView,coverage);
              else scenerender::space(canvas,dataSpace,spaceUi_,spaceEpoch,dark,alertView,coverage);
              spaceDetailDrawnAlertsRevision_=spaceViewRevision;
            }else{
              if(portraitDisplay())portrait::space(canvas,dataSpace,spaceUi_,spaceHomeModel_,spaceEpoch,dark,false,alertView,coverage,disasterBanner_);
              else spacehome::render(canvas,spaceHomeModel_,dark,disasterBanner_);
              spaceHomeDrawnKey_=spaceHomeModel_.visualKey;
              spaceHomeDrawnFamily_=spaceHomeModel_.primary.family;
              spaceHomeDrawnPrimary_=spaceHomeModel_.primary.state!=spacehome::ValueState::Unknown;
              spaceHomeDrawnProton_=spaceHomeModel_.auxiliary[2].state!=spacehome::ValueState::Unknown;
              spaceHomeCanPatch_=!portraitDisplay()&&!disasterBanner_&&!spaceVisualPending;
            }
          }
          lastSolarBucket_=epoch/300;
          renderedView_=sceneName(scene);

        }
        else if(scene==SceneId::Transit||scene==SceneId::FuelPrices||scene==SceneId::CostOfLiving||scene==SceneId::OutdoorConditions){
          std::shared_ptr<const dailydata::Railway> rail;std::shared_ptr<const dailydata::FuelPrices> fuel;
          std::shared_ptr<const dailydata::CostOfLiving> living;std::shared_ptr<const dailydata::OutdoorConditions> outdoor;
          takeMutex(lock_,portMAX_DELAY);rail=railwayPublished_;fuel=fuelPricesPublished_;living=costOfLivingPublished_;outdoor=outdoorPublished_;
          if(scene==SceneId::Transit&&!settings_.daily.showNationwide&&dailyRailUi_.view==0){dailyRailUi_.view=1;dailyRailUi_.page=0;dailyRailUi_.selected=-1;dailyRailServerPage_=0;++dailyQueryRevision_;}
          if(scene==SceneId::Transit&&dailyRailUi_.view==1&&rail&&rail->region.pageCount){
            if(dailyRailUi_.page>=static_cast<int>(rail->region.pageCount)){dailyRailUi_.page=static_cast<int>(rail->region.pageCount-1);dailyRailServerPage_=static_cast<uint32_t>(dailyRailUi_.page);++dailyQueryRevision_;}
            else if(rail->region.page==dailyRailServerPage_.load()&&dailyRailUi_.page!=static_cast<int>(rail->region.page)){dailyRailUi_.page=static_cast<int>(rail->region.page);}
          }
          giveMutex(lock_);
          const bool dark=data.theme==Theme::Dark||(data.theme==Theme::Auto&&(minute<360||minute>=1200));
          const bool ambientHome=!homeDetail_.activeFor(scene);
          if(scene==SceneId::Transit){static const dailydata::Railway empty{};
            if(portraitDisplay())portrait::railway(canvas,rail?*rail:empty,dailyRailUi_,epoch,dark,!ambientHome,disasterBanner_);
            else if(ambientHome)daily_render::railwayHome(canvas,rail?*rail:empty,dailyRailUi_,epoch,dark,disasterBanner_);else daily_render::railway(canvas,rail?*rail:empty,dailyRailUi_,epoch,dark);}
          else if(scene==SceneId::FuelPrices){static const dailydata::FuelPrices empty{};
            if(portraitDisplay())portrait::fuelPrices(canvas,fuel?*fuel:empty,dailyFuelUi_,epoch,dark,!ambientHome,disasterBanner_);
            else if(ambientHome)daily_render::fuelHome(canvas,fuel?*fuel:empty,dailyFuelUi_,epoch,dark,disasterBanner_);else daily_render::fuelPrices(canvas,fuel?*fuel:empty,dailyFuelUi_,epoch,dark);}
          else if(scene==SceneId::CostOfLiving){static const dailydata::CostOfLiving empty{};
            if(portraitDisplay())portrait::costOfLiving(canvas,living?*living:empty,dailyCostUi_,epoch,dark,!ambientHome,disasterBanner_);
            else if(ambientHome)daily_render::costHome(canvas,living?*living:empty,dailyCostUi_,epoch,dark,disasterBanner_);else daily_render::cost(canvas,living?*living:empty,dailyCostUi_,epoch,dark);}
          else {
            static const dailydata::OutdoorConditions empty{};
            const auto& view = outdoor && !ambientAuthBlocked_ ? *outdoor : empty;
            const bool wbgt = settings_.daily.wbgtEnabled;
            if(portraitDisplay())portrait::outdoor(canvas,view,dailyOutdoorUi_,spaceEpoch,dark,!ambientHome,disasterBanner_,wbgt);
            else if(ambientHome)daily_render::outdoorHome(canvas,view,dailyOutdoorUi_,spaceEpoch,dark,disasterBanner_,wbgt);
            else daily_render::outdoor(canvas,view,dailyOutdoorUi_,spaceEpoch,dark,wbgt);
            if (ambientHome) {
              drawnHomeScene_ = scene;
              for (size_t i=0; i<drawnHomeTargets_.size(); ++i)
                drawnHomeTargets_[i]=daily_render::outdoorHomeMetric(view,spaceEpoch,i,wbgt);
            }
          }
          renderedView_=sceneName(scene);
        }
        else if(home::usesServiceLayout(scene)){
          drawService(canvas,scene,data,spaceEpoch);
          renderedView_=sceneName(scene);
        }
        else if(scene==SceneId::Gallery){
          std::shared_ptr<const GalleryData> works,detailWorks;gallery::Image image;size_t selected=0;
          GalleryViewMode mode=GalleryViewMode::Museum;bool showClock=true,detail=false,favorite=false,pinned=false,hidden=false,favoritesOnly=false,historyMode=false,emptyFiltered=false;
          char exhibitionTitle[129]{};
          gallery::BrowseList galleryList;
          takeMutex(lock_,portMAX_DELAY);works=galleryPublished_;detailWorks=galleryDetailData_;image=galleryImage_;selected=galleryIndex_;
          mode=settings_.gallery.viewMode;showClock=settings_.gallery.showClock;detail=galleryDetailOpen_;
          const auto* current=gallery::selected(works.get(),selected);
          favorite=current&&galleryIsFavorite(galleryLibrary_,current->id);
          pinned=current&&galleryLibrary_.pinnedArtworkId[0]&&!strcmp(galleryLibrary_.pinnedArtworkId,current->id);
          hidden=current&&galleryIsHidden(galleryLibrary_,current->id);favoritesOnly=galleryLibrary_.favoritesOnly;historyMode=galleryBrowsingHistory_;emptyFiltered=galleryBrowseEmpty_||(favoritesOnly&&galleryLibrary_.favoriteCount==0);
          const char* exhibitionId=galleryRequestExhibition(settings_.gallery.theme,galleryLibrary_.exhibitionId);
          if(galleryExhibitionCatalog_&&exhibitionId[0])for(size_t i=0;i<galleryExhibitionCatalog_->exhibitionCount;++i)
            if(!strcmp(galleryExhibitionCatalog_->exhibitions[i].id,exhibitionId)){
              strlcpy(exhibitionTitle,galleryExhibitionCatalog_->exhibitions[i].title,sizeof(exhibitionTitle));break;
            }
          if(galleryBrowseMode_!=gallery::BrowseMode::None)galleryList=galleryBrowseListLocked(spaceEpoch);
          if(!works&&galleryExhibitionCatalog_&&!galleryExhibitionCatalog_->count)works=galleryExhibitionCatalog_;
          giveMutex(lock_);
          if(emptyFiltered)works.reset();
          const auto* detailArtwork=detail?gallery::selected(detailWorks.get(),0):nullptr;
          if(!detailArtwork||!works||!current||strcmp(current->id,detailArtwork->id)){
            detailArtwork=nullptr;
            detailWorks.reset();
          }
          PX_TIME(GalleryDraw);
          gallery::render(canvas,works.get(),selected,&image,mode,showClock,deviceStatus_.time,
                          favorite,pinned,disasterBanner_,detail,hidden,favoritesOnly,historyMode,
                          exhibitionTitle,emptyFiltered,detailArtwork,detailWorks.get(),
                          galleryDescriptionPage_,&galleryDescriptionPages_,&galleryReading_,galleryReadingOpen_,&galleryList);
          galleryDescriptionPage_=galleryReading_.page;
          if (works && !emptyFiltered) {
            renderedGallery=std::move(works);
            renderedArtwork=current;
            renderedImage=std::move(image);
          }
          renderedView_="gallery";
        }
        else if (portraitDisplay()) {
          portrait::classic(canvas,scene,data,homeDetail_.activeFor(scene),disasterBanner_);
          renderedView_=sceneName(scene);
        }
        else if (scene==SceneId::Traffic&&homeDetail_.activeFor(scene)) {
          observatory::traffic(canvas,data,false,disasterBanner_,true);
          renderedView_=sceneName(scene);
        }
        else if (scene!=SceneId::Night && !homeDetail_.activeFor(scene) && renderHome(canvas, scene, data, disasterBanner_)) {
          renderedView_=sceneName(scene);

        }
        else {
          render(canvas, scene, data, display.width(), display.height(), disasterBanner_);
          renderedView_=sceneName(scene);

        }
        if(!ui) {
          spacealert::Event visualEvent{};bool visualPending=false,visualShown=false;uint32_t visualShownAt=0;
          takeMutex(lock_,portMAX_DELAY);
          visualPending=spaceAlertsVisualPending_&&settings_.spaceWeatherAlerts.visualInterruptEnabled;
          visualEvent=spaceAlertsVisualEvent_;visualShown=spaceAlertsVisualShown_;visualShownAt=spaceAlertsVisualShownAt_;
          giveMutex(lock_);
          const bool visualSafe=visualPending&&trusted_&&!controller_.night()&&!controller_.manual()&&!controller_.paused()&&
              !homeDetail_.active&&!displayedAlerts_.count&&!disasterDetail_&&!eewDetail_&&
              !(displayedLiveTsunami_&&displayedLiveTsunami_->major&&!displayedLiveTsunami_->canceled)&&
              !otaBusy_.load()&&!otaInstallScreen_.load()&&!settingsOpen_&&!diagnosticOpen_&&!touchDown_&&now-downAt_>=30000&&
              (!visualShown||now-visualShownAt<8000);
          if(visualSafe){spaceHomeCanPatch_=false;spacealert::render::interrupt(canvas,visualEvent);if(!visualShown){takeMutex(lock_,portMAX_DELAY);spaceAlertsVisualShown_=true;spaceAlertsVisualShownAt_=now;giveMutex(lock_);}}
          if(disasterBanner_)drawDisasterBanner(canvas);

          if(portraitDisplay()&&!galleryView&&!controller_.night()&&!disasterBanner_){
            if(controller_.paused())for(int x:{36,48})canvas.rect(x,1220,6,23,home::muted);
            if(!trusted_)canvas.text(80,1245,22,"時刻を確認中",home::muted);
            else if(settings_.smartRotation.enabled&&settings_.smartRotation.showReason&&controller_.smartPriority())
              home::label(canvas,80,1245,290,smartReasonLabel(controller_.smartReason()),21,home::normal);
          }else if(!portraitDisplay()&&!galleryView&&!controller_.night()) {
            if(controller_.paused()) {
              for(int x:{848,859})canvas.rect(x,17,6,22,home::muted);
            }
            if(!trusted_)canvas.text(804,36,20,"時刻を確認中",home::muted,true);
            else if(settings_.smartRotation.enabled && settings_.smartRotation.showReason && controller_.smartPriority()){
              const char* reason=smartReasonLabel(controller_.smartReason());
              if(reason[0])home::label(canvas,kSmartReasonRect.x,36,kSmartReasonRect.width,reason,20,home::normal);
            }
          }
        }
#ifdef PIXOVUE_FIXTURE
        if(portraitDisplay()){
          if(!settingsOpen_&&!disasterBanner_&&wifiUi_.page==miruba::WifiSettings::Page::Closed)
            canvas.text(764,1245,18,"合成データ・訓練表示",home::caution,true);
        }else if(disasterDetail_||eewDetail_)canvas.text(460,32,19,"開発用の合成データ・訓練表示",rgb(0xefd09b));
        else if(homeView && scene!=SceneId::InternetHealth && scene!=SceneId::SpaceWeather)
          canvas.text(1216,disasterBanner_?739:757,20,"合成データ",home::caution,true);
        else if(!ui && !homeView && !controller_.night() && scene!=SceneId::InternetHealth)
          canvas.text(840,72,18,"合成データ",home::caution,true);
#endif
        deviceStatus_.home = homeView;
        deviceStatus_.detail = !ui && homeDetail_.activeFor(scene);
        if(!ui)drawHomeDetailClose(canvas);
        if(!showDeviceStatus){
          renderResources_.invalidateStatus();
        }else{
          canvas.captureStatusBackdrop(deviceStatus_.home,deviceStatus_.settingsHeader);
          resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 6);
          drawStatusOverlay(canvas, deviceStatus_, canvas.width(), canvas.height());
        }
        resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 16);
        if (!submitFrame()) {
          renderedView_=priorView;
          drawnHomeTargets_=priorTargets;
          drawnHomeScene_=priorHomeScene;
          drawnServiceRevision_=priorServiceRevision;
          spaceHomeDrawnKey_=priorSpaceKey;
          spaceHomeDrawnFamily_=priorSpaceFamily;
          spaceHomeDrawnPrimary_=priorSpacePrimary;
          spaceHomeDrawnProton_=priorSpaceProton;
          spaceDetailDrawnAlertsRevision_=priorSpaceDetail;
          return;
        }
        if (renderedGallery) {
          takeMutex(lock_,portMAX_DELAY);
          recordGalleryDisplayedLocked(renderedArtwork,renderedImage);
          giveMutex(lock_);
        }
        drawnDeviceStatus_ = deviceStatus_;
        deviceStatusDrawn_ = showDeviceStatus;
        recordFrame(start, now);
      }
      if (lcdRetryAt_) return;
      dirty_ = false;
      lastScene_ = scene;
      lastMinute_ = minute;
      lastRevision_ = revision;
      lastFrame_ = now;
      lastVisualKey_ = key;
      if(scene==SceneId::Clock)drawnClockKeys_=clockKeys;
      lastPhase_ = themePhase(minute);
      lastTrusted_ = trusted_;
    }
    // One NVS update after first matching observation, outside the render and API locks.
    if (saveSiteBinding_ && !eewApiPriority_ && !otaBusy_ && !disasterBanner_ && !settingsOpen_) {
      saveSiteBinding_=false;
      if (!settingsStore_.save(settings_)) platform_.serial().println("PIXOVUE home site save failed");
    }
    // Restore the native scene pixels and redraw the transparent status corner.
    // The underlying gradient and the clock patch remain independent.
    if (showDeviceStatus && (!deviceStatusDrawn_ || deviceStatus_ != drawnDeviceStatus_)) {
      const auto start = esp_timer_get_time();
      DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene, false);
      if (!canvas.restoreStatusBackdrop(deviceStatus_.home,deviceStatus_.settingsHeader)) {
        dirty_ = true; // If the backdrop could not be captured, redraw the scene instead of leaving ghost text.
        return;
      }
      drawStatusOverlay(canvas, deviceStatus_, canvas.width(), canvas.height());
      const auto rect = statusOverlayRect(canvas.width(), canvas.height(), deviceStatus_.home, deviceStatus_.settingsHeader);
      resetDiagnostics_.setStage(static_cast<uint32_t>(scene), 16);
      if (!submitFrame(rect.x, rect.y, rect.w, rect.h)) return;
      drawnDeviceStatus_ = deviceStatus_;
      deviceStatusDrawn_ = true;
      recordFrame(start, now);
    }
  }

  void markLoopDelay() {
    resetDiagnostics_.setStage(static_cast<uint32_t>(controller_.scene()), resetdiag::kLoopDelayStage);
  }
};
}  // namespace pixovue
