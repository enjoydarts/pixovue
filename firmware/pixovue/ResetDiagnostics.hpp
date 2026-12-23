#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_attr.h>

#include <algorithm>
#include <cstdint>

namespace pixovue::resetdiag {

constexpr uint32_t kHistoryMagic = 0x50585248;  // PXRH
constexpr uint32_t kMarkerMagic = 0x50585354;   // PXST
constexpr size_t kHistorySize = 8;

struct Entry {
  int32_t reason = 0;
  uint32_t sequence = 0;
  uint32_t priorScene = 0;
  uint32_t priorStage = 0;
};
struct History {
  uint32_t magic = kHistoryMagic;
  uint32_t sequence = 0;
  uint8_t count = 0;
  uint8_t next = 0;
  uint16_t reserved = 0;
  Entry entries[kHistorySize]{};
};
struct Marker {
  uint32_t magic;
  uint32_t scene;
  uint32_t stage;
};

// RTC no-init RAM is intentionally used for breadcrumbs only; it survives a
// warm reset but is validated before use because power-on contents are random.
RTC_NOINIT_ATTR inline volatile Marker retainedMarker;

inline const char* reasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt-wdt";
    case ESP_RST_TASK_WDT: return "task-wdt";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    default: return "other";
  }
}

inline const char* stageName(uint32_t stage) {
  switch (stage) {
    case 1: return "boot";
    case 2: return "loop";
    case 3: return "map-draw";
    case 4: return "lcd-transfer";
    case 5: return "clock-patch";
    case 6: return "status-overlay";
    case 7: return "diagnostic-draw";
    default: return "unknown";
  }
}
inline const char* sceneName(uint32_t scene) {
  constexpr const char* names[] = {"clock", "weather", "forecast", "markets", "indoor", "news", "journey",
                                   "traffic", "astronomy", "cost", "night", "infra", "infra-world", "internet-health",
                                   "earth", "air_quality", "space_weather", "transit", "fuel_prices", "cost_of_living",
                                   "outdoor_conditions", "satellite", "day_night"};
  return scene < sizeof(names) / sizeof(names[0]) ? names[scene] : "unknown";
}
inline bool validMarker(const Marker& marker) {
  return marker.magic == kMarkerMagic && marker.scene <= 22 && marker.stage <= 7;
}

class Diagnostics {
 public:
  template <typename Console>
  void begin(Console& out) {
    Marker previous{};
    previous.magic = retainedMarker.magic;
    previous.scene = retainedMarker.scene;
    previous.stage = retainedMarker.stage;
    const bool previousValid = validMarker(previous);

    Preferences prefs;
    if (prefs.begin("px-reset", false)) {
      History history{};
      if (prefs.getBytesLength("history") == sizeof(history) &&
          prefs.getBytes("history", &history, sizeof(history)) == sizeof(history) &&
          history.magic == kHistoryMagic && history.count <= kHistorySize && history.next < kHistorySize) {
        // Valid history loaded.
      } else {
        history = History{};
      }
      Entry& entry = history.entries[history.next];
      entry = Entry{};
      entry.reason = static_cast<int32_t>(esp_reset_reason());
      entry.sequence = ++history.sequence;
      if (previousValid) {
        entry.priorScene = previous.scene;
        entry.priorStage = previous.stage;
      }
      history.next = static_cast<uint8_t>((history.next + 1) % kHistorySize);
      history.count = static_cast<uint8_t>(std::min<size_t>(kHistorySize, history.count + 1));
      prefs.putBytes("history", &history, sizeof(history));  // One NVS write per boot.
      prefs.end();
    }
    setStage(0, 1);
    const auto reason = esp_reset_reason();
    out.printf("PIXOVUE RESET boot=%s code=%d prior=%s/%s\n", reasonName(reason), int(reason),
               previousValid ? resetdiag::sceneName(previous.scene) : "unknown",
               previousValid ? stageName(previous.stage) : "unknown");
    sampleHeap();
  }

  void setStage(uint32_t scene, uint32_t stage) {
    retainedMarker.magic = 0;
    retainedMarker.scene = scene;
    retainedMarker.stage = stage;
    retainedMarker.magic = kMarkerMagic;
    scene_ = scene;
    stage_ = stage;
  }

  void sampleHeap() {
    const uint32_t free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const uint32_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    minFree_ = std::min(minFree_, free);
    minLargest_ = std::min(minLargest_, largest);
  }

  template <typename Console>
  void print(Console& out) {
    sampleHeap();
    out.printf("PIXOVUE RESETSTATUS uptime_ms=%lu scene=%s scene_id=%lu stage=%s internal_free=%lu internal_largest=%lu min_internal_free=%lu min_internal_largest=%lu\n",
               static_cast<unsigned long>(millis()), resetdiag::sceneName(scene_), static_cast<unsigned long>(scene_),
               stageName(stage_), static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
               static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
               static_cast<unsigned long>(minFree_), static_cast<unsigned long>(minLargest_));
    Preferences prefs;
    if (!prefs.begin("px-reset", true)) {
      out.println("PIXOVUE RESETHISTORY unavailable");
      return;
    }
    History history{};
    bool valid = prefs.getBytesLength("history") == sizeof(history) &&
                 prefs.getBytes("history", &history, sizeof(history)) == sizeof(history) &&
                 history.magic == kHistoryMagic && history.count <= kHistorySize && history.next < kHistorySize;
    prefs.end();
    if (!valid) {
      out.println("PIXOVUE RESETHISTORY empty-or-unavailable");
      return;
    }
    out.printf("PIXOVUE RESETHISTORY count=%u newest_first=1\n", unsigned(history.count));
    for (unsigned age = 0; age < history.count; ++age) {
      const size_t index = (history.next + kHistorySize - 1 - age) % kHistorySize;
      const Entry& entry = history.entries[index];
      out.printf("PIXOVUE RESET index=%u sequence=%lu reason=%s code=%ld prior_scene=%lu prior_stage=%s\n",
                 age, static_cast<unsigned long>(entry.sequence),
                 reasonName(static_cast<esp_reset_reason_t>(entry.reason)), static_cast<long>(entry.reason),
                 static_cast<unsigned long>(entry.priorScene), stageName(entry.priorStage));
    }
  }

 private:
  uint32_t scene_ = 0, stage_ = 1;
  uint32_t minFree_ = UINT32_MAX, minLargest_ = UINT32_MAX;
};

}  // namespace pixovue::resetdiag
