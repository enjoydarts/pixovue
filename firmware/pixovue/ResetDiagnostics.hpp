#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_attr.h>
#include <esp_partition.h>
#include <esp_rom_sys.h>
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
#include <esp_core_dump.h>
#endif

#include <algorithm>
#include <cstdint>

namespace pixovue::resetdiag {

constexpr uint32_t kHistoryMagic = 0x50585248;  // PXRH
constexpr uint32_t kMarkerMagic = 0x50585355;  // PXSU
constexpr uint32_t kCrashMagic = 0x50584352;  // PXCR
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
  uint32_t internalFree;
  uint32_t internalLargest;
};
struct CrashRecord {
  uint32_t magic = kCrashMagic;
  uint32_t sequence = 0;
  int32_t reason = 0;
  uint32_t romReason0 = 0;
  uint32_t romReason1 = 0;
  uint32_t priorScene = 0;
  uint32_t priorStage = 0;
  uint32_t internalFree = 0;
  uint32_t internalLargest = 0;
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
    case ESP_RST_USB: return "usb";
    default: return "other";
  }
}

inline constexpr uint32_t kDeviceWifiStatusStage = 19;
inline constexpr uint32_t kDeviceBatteryStatusStage = 20;
inline constexpr uint32_t kDeviceTimeStatusStage = 21;
inline constexpr uint32_t kPostDeviceStatusStage = 22;
inline constexpr uint32_t kLoopDelayStage = 23;
inline constexpr uint32_t kFingerprintDoneStage = 24;

inline const char* stageName(uint32_t stage) {
  switch (stage) {
    case 1: return "boot";
    case 2: return "loop";
    case 3: return "map-draw";
    case 4: return "lcd-transfer";
    case 5: return "clock-patch";
    case 6: return "status-overlay";
    case 7: return "diagnostic-draw";
    case 8: return "serial";
    case 9: return "wifi";
    case 10: return "availability";
    case 11: return "rotation";
    case 12: return "device-status";
    case 13: return "snapshot";
    case 14: return "fingerprint";
    case 15: return "scene-render";
    case 16: return "display-write";
    case 17: return "input";
    case 18: return "disaster-refresh";
    case kDeviceWifiStatusStage: return "device-status-wifi";
    case kDeviceBatteryStatusStage: return "device-status-battery";
    case kDeviceTimeStatusStage: return "device-status-time";
    case kPostDeviceStatusStage: return "post-status";
    case kLoopDelayStage: return "loop-delay";
    case kFingerprintDoneStage: return "fingerprint-done";
    default: return "unknown";
  }
}
inline const char* sceneName(uint32_t scene) {
  constexpr const char* names[] = {"clock", "weather", "forecast", "markets", "indoor", "news", "journey",
                                   "traffic", "astronomy", "cost", "night", "infra", "infra-world", "internet-health",
                                   "earth", "air_quality", "space_weather", "transit", "fuel_prices", "cost_of_living",
                                   "outdoor_conditions", "satellite", "day_night", "gallery", "my_infra"};
  return scene < sizeof(names) / sizeof(names[0]) ? names[scene] : "unknown";
}
inline bool validMarker(const Marker& marker) {
  return marker.magic == kMarkerMagic && marker.scene <= 24 && marker.stage <= kFingerprintDoneStage;
}

class Diagnostics {
 public:
  template <typename Console>
  void begin(Console& out) {
    Marker previous{};
    previous.magic = retainedMarker.magic;
    previous.scene = retainedMarker.scene;
    previous.stage = retainedMarker.stage;
    previous.internalFree = retainedMarker.internalFree;
    previous.internalLargest = retainedMarker.internalLargest;
    const bool previousValid = validMarker(previous);
    const auto reason = esp_reset_reason();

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
      if (isAbnormal(reason)) {
        CrashRecord crash{};
        crash.magic = kCrashMagic;
        crash.sequence = history.sequence;
        crash.reason = static_cast<int32_t>(reason);
        crash.romReason0 = esp_rom_get_reset_reason(0);
        crash.romReason1 = esp_rom_get_reset_reason(1);
        if (previousValid) {
          crash.priorScene = previous.scene;
          crash.priorStage = previous.stage;
          crash.internalFree = previous.internalFree;
          crash.internalLargest = previous.internalLargest;
        } else {
          crash.priorScene = UINT32_MAX;
          crash.priorStage = 0;
          crash.internalFree = crash.internalLargest = 0;
        }
        prefs.putBytes("crash", &crash, sizeof(crash));
      }
      prefs.end();
    }
    setStage(0, 1);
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

  template <typename Console>
  void printCrash(Console& out) {
    Preferences prefs;
    CrashRecord crash{};
    const bool opened = prefs.begin("px-reset", true);
    const bool available = opened && prefs.getBytesLength("crash") == sizeof(crash) &&
        prefs.getBytes("crash", &crash, sizeof(crash)) == sizeof(crash) && crash.magic == kCrashMagic;
    if (opened) prefs.end();
    if (available) {
      out.printf("PIXOVUE CRASH sequence=%lu reason=%s code=%ld rom0=%lu rom1=%lu prior=%s/%s internal_free=%lu internal_largest=%lu\n",
                 static_cast<unsigned long>(crash.sequence),
                 reasonName(static_cast<esp_reset_reason_t>(crash.reason)), static_cast<long>(crash.reason),
                 static_cast<unsigned long>(crash.romReason0), static_cast<unsigned long>(crash.romReason1),
                 resetdiag::sceneName(crash.priorScene), stageName(crash.priorStage),
                 static_cast<unsigned long>(crash.internalFree), static_cast<unsigned long>(crash.internalLargest));
    } else {
      out.println("PIXOVUE CRASH none");
    }
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, nullptr);
    out.printf("PIXOVUE COREDUMP partition=%s partition_address=0x%lx capacity=%lu\n",
               partition ? "found" : "missing", partition ? static_cast<unsigned long>(partition->address) : 0UL,
               partition ? static_cast<unsigned long>(partition->size) : 0UL);
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
    size_t address = 0, size = 0;
    const esp_err_t image = esp_core_dump_image_get(&address, &size);
    const esp_err_t check = image == ESP_OK ? esp_core_dump_image_check() : image;
    out.printf("PIXOVUE COREDUMP valid=%u result=%d image_address=0x%lx image_size=%lu\n",
               unsigned(check == ESP_OK), int(check), static_cast<unsigned long>(address),
               static_cast<unsigned long>(size));
#else
    out.println("PIXOVUE COREDUMP image=disabled");
#endif
  }

  void sampleHeap() {
    const uint32_t free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const uint32_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    minFree_ = std::min(minFree_, free);
    minLargest_ = std::min(minLargest_, largest);
    if (retainedMarker.magic == kMarkerMagic) {
      retainedMarker.internalFree = free;
      retainedMarker.internalLargest = largest;
    }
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
  static bool isAbnormal(esp_reset_reason_t reason) {
    return reason != ESP_RST_POWERON && reason != ESP_RST_SW && reason != ESP_RST_DEEPSLEEP &&
           reason != ESP_RST_USB;
  }

  uint32_t scene_ = 0, stage_ = 1;
  uint32_t minFree_ = UINT32_MAX, minLargest_ = UINT32_MAX;
};

}  // namespace pixovue::resetdiag
