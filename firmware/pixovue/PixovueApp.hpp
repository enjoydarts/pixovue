#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_sntp.h>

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
#include "DisplayCanvas.hpp"
#include "SettingsStore.hpp"
#include "StatusOverlay.hpp"
#include "TrafficRestrictions.hpp"
#include "Weather.hpp"
#include "WifiSettings.hpp"
#include "generated/Traffic.hpp"
#include "render.hpp"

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
  AmbientEndpoint ambientEndpoint_{};
  std::atomic<uint32_t> ambientGeneration_{1}, ambientEnabledMask_{0};
  std::atomic<bool> ambientAuthBlocked_{false}, chimeFailed_{false};
  std::atomic<bool> chimeEnabled_{false};
  QueueHandle_t chimeQueue_ = nullptr;
  char lastNewsId_[96]{};
  char newsSeen_[10][96]{};
  unsigned newsSeenCount_ = 0;
  SemaphoreHandle_t lock_ = nullptr;
  std::atomic<bool> trusted_{false};
  std::atomic<bool> night_{true};
  std::atomic<bool> trafficEnabled_{false};
  std::atomic<int> trafficProfilesHttp_{0}, trafficRoutesHttp_{0}, trafficIncidentsHttp_{0};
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
  uint32_t downAt_ = 0, editAt_ = 0, lastFrame_ = 0, lastRevision_ = 0, serialAt_ = 0;
  uint32_t transitionAt_ = 0;
  bool transitionActive_ = false;
  int downX_ = 0, downY_ = 0, lastBrightness_ = -1, marketIndex_ = -1, settingsPage_ = 0, lastMinute_ = -1;
  SceneId lastScene_ = SceneId::Night;
  bool available_[kRotationCount]{};
  char serialLine_[2049]{};
  size_t serialSize_ = 0;
  bool overflow_ = false;
  const char* editNotice_ = "";
  inline static App* active_ = nullptr;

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
  static void chimeTask(void* context) {
    auto& app = *static_cast<App*>(context);
    d1001::D1001Chime player;
    uint8_t volume = 0;
    while (xQueueReceive(app.chimeQueue_, &volume, portMAX_DELAY) == pdTRUE) {
      if (!app.chimeEnabled_ || !app.trusted_ || app.night_ || !volume) continue;
      if (!player.begin() || !player.play(volume)) app.chimeFailed_ = true;
    }
    vTaskDelete(nullptr);
  }
  void refreshSceneSettings() {
    uint32_t mask = 0;
    for (const auto& e : settings_.rotation)
      if (e.enabled) mask |= 1u << static_cast<unsigned>(e.id);
    ambientEnabledMask_ = mask;
    trafficEnabled_ = enabled(SceneId::Traffic);
    chimeEnabled_ = settings_.chime.enabled;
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
  bool publishWeather(const miruba::WeatherData& candidate, uint32_t generation, time_t now) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    // Miruba's location.observed_at describes the Vistink position, not the
    // weather observation. The response has no separate observation time;
    // its bounded server cache is represented by our actual fetch timestamp.
    const bool hasWeather = candidate.current.valid || candidate.dailyCount || candidate.hourlyCount;
    const bool accepted = generation_.load() == generation && hasWeather && candidate.observedAtEpoch <= now;
    if (accepted) {
      shared_.weather = candidate;
      shared_.weatherFetchedAt = now;
      ++shared_.revision;
    }
    xSemaphoreGive(lock_);
    return accepted;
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
    uint32_t gen = 0, weatherAt = 0, boardAt = 0, trafficAt = 0, wf = 0, bf = 0, tf = 0;
    uint32_t favoritesAt = 0, chartAt = 0, ff = 0, cf = 0, restrictionAt = 0, rf = 0;
    uint32_t profilesAt = 0, pf = 0, signalAt = 0;
    bool nearbyProfile = false;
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
        weatherAt = boardAt = trafficAt = favoritesAt = chartAt = restrictionAt = profilesAt = now;
        nearbyProfile = false;
        chartIndex = 0;
        ff = cf = rf = 0;
        wf = bf = tf = pf = 0;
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
        auto r = miruba::fetchApi(cfg, path, HTTP_METHOD_GET, response, 32768, timeout);
        if (r.status == 401) authBlocked = true;
        if (r.status == 429) apiNotBefore = millis() + std::max<uint32_t>(30000, r.retryAfter * 1000u);
        return r;
      };
      if (liveConfirmed && static_cast<int32_t>(now - weatherAt) >= 0) {
        auto result = fetch("/v1/weather");
        miruba::WeatherData weather{};
        if (result.status == 200 && result.error == miruba::FetchError::None) {
          if (!miruba::parseWeather(reinterpret_cast<char*>(response), result.length, weather) ||
              !publishWeather(weather, gen, time(nullptr)))
            result.error = miruba::FetchError::Protocol;
        }
        weatherAt = millis() + backoff(result, wf, 1800000);
        status(wf ? "天気取得失敗" : "オンライン");
      } else if (static_cast<int32_t>(now - boardAt) >= 0) {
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
                shared_.weather = {};
                shared_.weatherFetchedAt = 0;
                shared_.board.~Board();
                new (&shared_.board) tab5::Board{};
                shared_.traffic.~TrafficSnapshot();
                new (&shared_.traffic) tab5::TrafficSnapshot{};
                shared_.restrictions.~TrafficIncidentSnapshot();
                new (&shared_.restrictions) tab5::TrafficIncidentSnapshot{};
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
      } else if (liveConfirmed && trafficEnabled_ && static_cast<int32_t>(now - profilesAt) >= 0) {
        auto result = fetch("/v1/traffic/profiles");
        trafficProfilesHttp_ = result.status;
        tab5::TrafficProfiles profiles{};
        if (result.status == 200 && result.error == miruba::FetchError::None) {
          if (tab5::decodeTrafficProfiles(reinterpret_cast<char*>(response), result.length, profiles) &&
              profiles.mode == tab5::TrafficMode::Live) nearbyProfile = !strcmp(profiles.defaultId, "nearby");
          else result.error = miruba::FetchError::Protocol;
        }
        profilesAt = millis() + backoff(result, pf, 900000);
      } else if (liveConfirmed && trafficEnabled_ && static_cast<int32_t>(now - trafficAt) >= 0) {
        auto result = fetch("/v1/traffic", 35000);
        trafficRoutesHttp_ = result.status;
        uint32_t poll = 900000;
        tab5::TrafficSnapshot traffic{};
        if (result.status == 200 && result.error == miruba::FetchError::None) {
          if (tab5::decodeTraffic(reinterpret_cast<char*>(response), result.length, traffic) &&
              traffic.mode == tab5::TrafficMode::Live) {
            publish(&SharedData::traffic, traffic, gen);
            int64_t next = 0;
            const auto utc = time(nullptr);
            if (tab5::detail::timestamp(traffic.nextFetchAt, next) && next > utc && next - utc < 86400)
              poll = std::max<uint32_t>(poll, (next - utc) * 1000u);
          } else
            result.error = miruba::FetchError::Protocol;
        }
        trafficAt = millis() + backoff(result, tf, poll);
        status(tf ? "交通取得失敗" : "オンライン");
      } else if (liveConfirmed && trafficEnabled_ && static_cast<int32_t>(now - restrictionAt) >= 0) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        const bool nearby = nearbyProfile || (shared_.traffic.valid && !strcmp(shared_.traffic.profileId, "nearby"));
        xSemaphoreGive(lock_);
        auto result = fetch(nearby ? "/v1/traffic/nearby" : "/v1/traffic/incidents", 35000);
        trafficIncidentsHttp_ = result.status;
        uint32_t poll = 900000;
        auto* storage = heap_caps_malloc(sizeof(tab5::TrafficIncidentSnapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (storage) {
          auto& restrictions = *new (storage) tab5::TrafficIncidentSnapshot{};
          if (result.status == 200 && result.error == miruba::FetchError::None) {
            if (tab5::decodeTrafficIncidents(reinterpret_cast<char*>(response), result.length, restrictions, nearby) &&
                restrictions.common.mode == tab5::TrafficMode::Live) {
              publish(&SharedData::restrictions, restrictions, gen);
              int64_t next = 0;
              const auto utc = time(nullptr);
              if (tab5::detail::timestamp(restrictions.common.nextFetchAt, next) && next > utc && next - utc < 86400)
                poll = std::max<uint32_t>(poll, (next - utc) * 1000u);
            } else result.error = miruba::FetchError::Protocol;
          }
          restrictions.~TrafficIncidentSnapshot();
          heap_caps_free(storage);
        } else result.error = miruba::FetchError::Protocol;
        restrictionAt = millis() + backoff(result, rf, poll);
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
    auto result = miruba::fetchApi(endpoint.transportConfig(), path, HTTP_METHOD_GET, png, mapCapacity, 18000,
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
  void ambientNetwork() {
    auto* body = static_cast<uint8_t*>(heap_caps_malloc(32768, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!body) return;
    constexpr SceneId ids[] = {SceneId::Indoor, SceneId::News, SceneId::Journey, SceneId::Astronomy, SceneId::Cost};
    constexpr const char* paths[] = {"/v1/pixovue/scenes/indoor", "/v1/pixovue/scenes/news",
                                    "/v1/pixovue/scenes/journey", "/v1/pixovue/scenes/astronomy", "/v1/pixovue/scenes/cost"};
    constexpr uint32_t intervals[] = {300000, 900000, 900000, 900000, 300000};
    constexpr unsigned count = sizeof(ids) / sizeof(ids[0]);
    uint32_t generation = 0, previousMask = 0, notBefore = 0, next[count]{}, failures[count]{}, mapAt = 0, mapFailures = 0;
    AmbientEndpoint endpoint{};
    for (;;) {
      const uint32_t now = millis(), mask = ambientEnabledMask_.load();
      if (ambientGeneration_ != generation) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        endpoint = ambientEndpoint_;
        generation = ambientGeneration_;
        xSemaphoreGive(lock_);
        ambientAuthBlocked_ = false;
        notBefore = mapAt = now;
        mapFailures = 0;
        for (unsigned i = 0; i < count; ++i) { next[i] = now + i * 1500; failures[i] = 0; }
      }
      for (unsigned i = 0; i < count; ++i) {
        const uint32_t bit = 1u << static_cast<unsigned>(ids[i]);
        if ((mask & bit) && !(previousMask & bit)) next[i] = now;
      }
      previousMask = mask;
      if (endpoint.configured() && !ambientAuthBlocked_ && trusted_ && !night_ && WiFi.status() == WL_CONNECTED &&
          static_cast<int32_t>(now - notBefore) >= 0) {
        for (unsigned i = 0; i < count; ++i) {
          const uint32_t bit = 1u << static_cast<unsigned>(ids[i]);
          if (!(mask & bit) || static_cast<int32_t>(now - next[i]) < 0) continue;
          auto result = miruba::fetchApi(endpoint.transportConfig(), paths[i], HTTP_METHOD_GET, body, 32768, 35000);
          if (result.status == 401 || result.status == 403) ambientAuthBlocked_ = true;
          if (result.status == 429) notBefore = millis() + std::max<uint32_t>(30000, result.retryAfter * 1000u);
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
            }
            if (!ok) result.error = miruba::FetchError::Protocol;
          }
          next[i] = millis() + backoff(result, failures[i], intervals[i]);
          break;
        }
        if ((mask & (1u << static_cast<unsigned>(SceneId::Journey))) && !ambientAuthBlocked_ &&
            static_cast<int32_t>(millis() - mapAt) >= 0) {
          const auto delay = refreshJourneyMap(endpoint, generation, mapFailures);
          mapAt = millis() + delay;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
  void applyAmbientEndpoint(const AmbientEndpoint& candidate) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    ambientEndpoint_ = candidate;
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
    lastNewsId_[0] = 0;
    newsSeenCount_ = 0;
    shared_.~SharedData();
    new (&shared_) SharedData{};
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
  // USB is available at first launch or from the settings screen; credentials are never printed.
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
      if (!overflow_ && !strcmp(serialLine_, "STATUS")) {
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
        xSemaphoreGive(lock_);
        platform_.serial().printf("PIXOVUE SCENES hourly=%u daily=%u markets=%u charts=%u indoor=%d history=%u news=%u traffic_enabled=%d routes=%u\n",
                                  hourly, daily, markets, charts, indoor, history, news, trafficEnabled_.load(), trafficRoutes);
      } else if (!overflow_ && !strcmp(serialLine_, "TRAFFICSTATUS")) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        const bool nearby = !strcmp(shared_.restrictions.common.profileId, "nearby");
        const unsigned nearbyCount = shared_.restrictions.roadCount;
        const bool counts = shared_.restrictions.hasCounts;
        xSemaphoreGive(lock_);
        platform_.serial().printf("PIXOVUE TRAFFIC profiles_http=%d routes_http=%d incidents_http=%d nearby=%d nearby_roads=%u counts=%d\n",
            trafficProfilesHttp_.load(), trafficRoutesHttp_.load(), trafficIncidentsHttp_.load(), nearby, nearbyCount, counts);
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
    return item.id[0] && notExpired(item.publishedAt, now, 86400);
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
#ifdef PIXOVUE_FIXTURE
    std::fill(std::begin(available_), std::end(available_), true);
    return;
#endif
    if (!trusted_) return;
    xSemaphoreTake(lock_, portMAX_DELAY);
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
    xSemaphoreGive(lock_);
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
    d.observedAt =
        clockText(shared_.weatherFetchedAt) + (now - shared_.weatherFetchedAt > 5400 ? " 旧データ" : " 取得");
    const std::string date = localDate(now), hour = clockText(now);
    unsigned slot = 0;
    for (unsigned i = 0; i < w.hourlyCount && slot < d.hours.size(); ++i) {
      const auto& h = w.hourly[i];
      std::string local = h.time;
      if (local >= date + "T" + hour) {
        d.hours[slot++] = {local.substr(11, 5), float(h.temperatureC), float(h.precipitationPct), true, h.weatherCode};
      }
    }
    slot = 0;
    for (unsigned i = 0; i < w.dailyCount && slot < d.forecast.size(); ++i) {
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
        d.publisher = std::string(item->publisher) + "　" + clockText(item->publishedAt);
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
  void drawSettings(DisplayCanvas& c) {
    const auto bg = rgb(0x101b32), ink = rgb(0xf2f5f8), sub = rgb(0x9fb6cc), accent = rgb(0x73e2bf);
    c.fill(bg);
    c.text(80, settingsPage_ == 0 ? 60 : 104, settingsPage_ == 0 ? 42 : 52, "Pixovue 設定", ink);
    c.text(settingsPage_ == 0 ? statusOverlayRect(c.width(), c.height()).x - 16 : 1200,
           settingsPage_ == 0 ? 60 : 100, 28,
           settingsPage_ == 0   ? "表示順と時間"
           : settingsPage_ == 1 ? "表示・夜間・連携"
                                : settingsPage_ == 2 ? "描画品質" : "チャイム",
           sub, true);
    if (settingsPage_ == 0) {
      const int rowHeight = std::min<int>(64, (c.height() - 160) / int(draft_.rotation.size()));
      for (int i = 0; i < int(draft_.rotation.size()); ++i) {
        auto e = draft_.rotation[i];
        int y = 70 + i * rowHeight;
        c.text(80, y + 40, 30, sceneName(e.id), ink);
        c.text(340, y + 40, 30, e.enabled ? "ON" : "OFF", e.enabled ? accent : sub);
        if (e.enabled) {
          const bool ready = available_[static_cast<unsigned>(e.id)];
          c.text(412, y + 40, 20, ready ? "取得済" : "未取得", ready ? accent : sub);
        }
        c.text(570, y + 40, 28, std::to_string(e.seconds) + " 秒", ink);
        c.text(780, y + 40, 30, "−     ＋", ink);
        c.text(1050, y + 40, 30, "↑    ↓", sub);
      }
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
    } else {
      c.text(80, 180, 42, std::string("毎時チャイム　") + (draft_.chime.enabled ? "ON" : "OFF"), ink);
      c.text(80, 270, 38, "音量　" + std::to_string(draft_.chime.volumePct) + "%　 − ＋", ink);
      c.text(80, 360, 38, "開始　" + minuteText(draft_.chime.fromMinute) + "　− ＋", ink);
      c.text(80, 450, 38, "終了　" + minuteText(draft_.chime.untilMinute) + "　− ＋", ink);
      c.text(80, 550, 28, chimeFailed_ ? "音声出力エラー" : "夜間・時刻未同期では鳴りません", sub);
    }
    const int footer = platform_.display().height() - 34;
    c.text(80, footer, 32, "保存", accent);
    c.text(325, footer, 32, "破棄", ink);
    c.text(600, footer, 32, "次の設定", ink);
    c.text(1200, footer, 24, editNotice_, sub, true);
  }
  void changeSettings(int x, int y, uint32_t now) {
    editAt_ = now;
    dirty_ = true;
    editNotice_ = "";
    if (y >= platform_.display().height() - 90) {
      if (x < 230) {
        if (settingsStore_.save(draft_)) {
          settings_ = draft_;
          controller_.apply(settings_);
          refreshSceneSettings();
          settingsOpen_ = false;
        } else
          editNotice_ = "保存できません";
      } else if (x < 500) {
        settingsOpen_ = false;
      } else if (x < 930)
        settingsPage_ = (settingsPage_ + 1) % 4;
      return;
    }
    if (settingsPage_ == 0) {
      const int rowHeight = std::min<int>(64, (platform_.display().height() - 160) / int(draft_.rotation.size()));
      const int i = (y - 70) / rowHeight;
      if (y < 70 || i >= int(draft_.rotation.size())) return;
      auto& row = draft_.rotation[i];
      if (x < 530) {
        row.enabled = !row.enabled;
        if (row.id == SceneId::News) draft_.allowHeadlines = row.enabled;
      } else if (x >= 700 && x < 950)
        row.seconds = std::clamp<int>(row.seconds + (x < 820 ? -5 : 5), 10, 600);
      else if (x >= 950) {
        int j = i + (x < 1090 ? -1 : 1);
        if (j >= 0 && j < int(draft_.rotation.size())) std::swap(row, draft_.rotation[j]);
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
    if (settingsPage_ == 3) {
      if (y < 220 && !chimeFailed_) draft_.chime.enabled = !draft_.chime.enabled;
      else if (y < 310) draft_.chime.volumePct = std::clamp<int>(draft_.chime.volumePct + (x < 380 ? -5 : 5), 0, 100);
      else if (y < 400) draft_.chime.fromMinute = (draft_.chime.fromMinute + (x < 380 ? 1410 : 30)) % 1440;
      else if (y < 490) draft_.chime.untilMinute = (draft_.chime.untilMinute + (x < 380 ? 1410 : 30)) % 1440;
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

  int themePhase(int minute) const {
    return minute < 360 || minute >= 1200 ? 3 : minute < 600 ? 0 : minute < 1020 ? 1 : 2;
  }
  uint64_t fingerprint(SceneId scene, const Data& d) const {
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
    platform_.setBrightness(13);
    settings_ = settingsStore_.load();
    controller_.apply(settings_);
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
    chimeQueue_ = xQueueCreate(1, sizeof(uint8_t));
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
    struct timeval t{1797747840, 0};
    settimeofday(&t, nullptr);
#else
    if (xTaskCreatePinnedToCore(ambientTask, "pixovue-ambient", 32768, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("追加データ取得タスク起動失敗");
    if (xTaskCreatePinnedToCore(task, "pixovue-net", 65536, this, 1, nullptr, tskNO_AFFINITY) != pdPASS)
      status("通信タスクの確保に失敗");
#endif
#ifndef PIXOVUE_FIXTURE
    if (!config_.wifiCount) {
      settingsOpen_ = true;
      draft_ = settings_;
      settingsPage_ = 1;
      editAt_ = millis();
      openWifi();
    }
#endif
    platform_.serial().println("PIXOVUE READY 2");
  }
  void tick(uint32_t now) {
    if (!ready_) return;
    serviceSerial(now);
    serviceWifi();
    const time_t epoch = time(nullptr);
    struct tm t{};
    localtime_r(&epoch, &t);
    int minute = t.tm_hour * 60 + t.tm_min;
    availability(epoch);
    controller_.tick(now, minute, trusted_, !chimeFailed_, available_, epoch / 60);
    night_ = controller_.night();
    if (controller_.chimeDue() && !chimeFailed_ && chimeQueue_) {
      const uint8_t volume = settings_.chime.volumePct;
      xQueueOverwrite(chimeQueue_, &volume);
    }
    const auto touch = platform_.touch();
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
      if (touchCancelled_) return;
      pendingTouchMicros_ = esp_timer_get_time();
      if (diagnosticOpen_) {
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
      else {
        switch (controller_.touch(downAt_, now, touch.x - downX_, touch.y - downY_)) {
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
            settingsPage_ = 0;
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
    if (scene != lastScene_ && scene == SceneId::Markets) changeMarket();
    if (scene != lastScene_ && scene == SceneId::News) changeNews(epoch);
    uint32_t revision;
    xSemaphoreTake(lock_, portMAX_DELAY);
    revision = shared_.revision;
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
    const bool ui = settingsOpen_ || wifiUi_.page != miruba::WifiSettings::Page::Closed;
    refreshDeviceStatus(now, epoch, scene, ui);
    if (diagnosticOpen_) {
      deviceStatusDrawn_ = false;
      renderResources_.invalidateStatus();
      drawDiagnosticFrame(now);
      return;
    }
    const bool timed = scene == SceneId::Clock || scene == SceneId::Night;
    const bool phaseChanged = themePhase(minute) != lastPhase_;
    const bool request = dirty_ || scene != lastScene_ || (timed && minute != lastMinute_) || phaseChanged ||
                         revision != lastRevision_ || lastTrusted_ != trusted_;
    if (request) {
      auto data = snapshot(epoch);
      const auto key = fingerprint(scene, data);
      const bool unchanged =
          !dirty_ && !ui && scene == lastScene_ && key == lastVisualKey_ && lastTrusted_ == trusted_;
      const auto start = esp_timer_get_time();
      if (unchanged && timed && minute != lastMinute_ && minute >= lastMinute_ &&
          renderResources_.clockValid) {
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
          platform_.update(renderResources_.patchX, renderResources_.patchY, renderResources_.patchW,
                           renderResources_.patchH);
          recordFrame(start, now);
        }
      } else if (!unchanged || (timed && minute != lastMinute_)) {
        renderResources_.invalidateClock();
        auto& display = platform_.display();
        DisplayCanvas canvas(platform_, renderResources_, settings_.renderQuality, settings_.dithering, scene,
                             !ui);
        if (wifiUi_.page != miruba::WifiSettings::Page::Closed)
          wifiUi_.draw(display);
        else if (settingsOpen_)
          drawSettings(canvas);
        else {
          render(canvas, scene, data, display.width(), display.height());
          if (!trusted_) canvas.text(80, display.height() - 64, 28, "時刻を確認中", rgb(0x9fb6cc));
          if (controller_.paused() && !controller_.night())
            canvas.text(statusOverlayRect(canvas.width(), canvas.height()).x - 16, 36, 22, "Ⅱ", rgb(0x8693a2), true);
#ifdef PIXOVUE_FIXTURE
          canvas.text(display.width() - 70, display.height() - 20, 24, "開発用の合成データ", rgb(0x9a8890),
                      true);
#endif
        }
        canvas.captureStatusBackdrop();
        drawStatusOverlay(canvas, deviceStatus_, canvas.width(), canvas.height());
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
      platform_.update(rect.x, rect.y, rect.w, rect.h);
      drawnDeviceStatus_ = deviceStatus_;
      deviceStatusDrawn_ = true;
      recordFrame(start, now);
    }
  }
};
}  // namespace pixovue
