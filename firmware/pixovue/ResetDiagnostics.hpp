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
#include <atomic>
#include <cstdint>
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
#include "D1001CrashDiagnostics.hpp"
#include <array>
#include <esp_timer.h>
#include <esp_task_wdt.h>
#include <esp_app_desc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace pixovue::resetdiag {

#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
RTC_NOINIT_ATTR inline volatile TaskBreadcrumb retainedTasks[kCrashTaskCapacity];


struct NvsCrashStore {
  static const char* key(size_t slot) {
    static constexpr const char* keys[] = {"q0", "q1", "q2"};
    return slot < kCrashQueueCapacity ? keys[slot] : "";
  }
  bool read(size_t slot, CrashRecord& record) {
    Preferences prefs;
    if (slot >= kCrashQueueCapacity || !prefs.begin("px-reset", true)) return false;
    const bool ok = prefs.getBytesLength(key(slot)) == sizeof(record) &&
        prefs.getBytes(key(slot), &record, sizeof(record)) == sizeof(record) && validCrashRecord(record);
    prefs.end();
    return ok;
  }
  bool write(size_t slot, const CrashRecord& record) {
    Preferences prefs;
    if (slot >= kCrashQueueCapacity || !prefs.begin("px-reset", false)) return false;
    const bool ok = prefs.putBytes(key(slot), &record, sizeof(record)) == sizeof(record);
    prefs.end();
    return ok;
  }
  bool remove(size_t slot) {
    Preferences prefs;
    if (slot >= kCrashQueueCapacity || !prefs.begin("px-reset", false)) return false;
    const bool ok = prefs.remove(key(slot));
    prefs.end();
    return ok;
  }
};
#endif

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
  uint32_t bootId;
  uint32_t sequence;
  uint32_t crc;
};
struct LegacyCrashRecord {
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
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
struct PlannedMarker { uint32_t magic; uint8_t reason; uint8_t reserved[3]; uint32_t crc; };
struct BuildMarker {
  uint32_t magic;
  uint32_t bootId;
  uint8_t firmwareLength;
  uint8_t gitLength;
  uint8_t elfLength;
  uint8_t reserved;
  char firmware[24];
  char git[41];
  char elf[65];
  char idf[16];
  uint8_t profile;
  uint8_t padding[1];
  uint32_t crc;
};
struct RuntimeBreadcrumb {
  uint32_t magic;
  uint32_t bootId;
  uint32_t uptimeMs;
  uint32_t internalFree;
  uint32_t internalLargest;
  uint32_t dmaLargest;
  uint32_t psramFree;
  uint32_t phase, status, submit, complete, utc;
  uint32_t waits[kCrashLockCapacity], holds[kCrashLockCapacity];
  uint32_t crc;
};
RTC_NOINIT_ATTR inline volatile uint32_t retainedBootId;
RTC_NOINIT_ATTR inline volatile PlannedMarker retainedPlanned;
RTC_NOINIT_ATTR inline volatile BuildMarker retainedBuild;
RTC_NOINIT_ATTR inline volatile RuntimeBreadcrumb retainedRuntime;

inline uint32_t markerCrc(const Marker& value) { return crashCrc32(&value, offsetof(Marker, crc)); }
inline uint32_t plannedCrc(const PlannedMarker& value) { return crashCrc32(&value, offsetof(PlannedMarker, crc)); }
inline uint32_t buildCrc(const BuildMarker& value) { return crashCrc32(&value, offsetof(BuildMarker, crc)); }
inline uint32_t runtimeCrc(const RuntimeBreadcrumb& value) { return crashCrc32(&value, offsetof(RuntimeBreadcrumb, crc)); }
#endif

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
  return marker.magic == kMarkerMagic && marker.scene <= 24 && marker.stage <= kFingerprintDoneStage &&
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
         marker.bootId != 0 && marker.crc == markerCrc(marker);
#else
         true;
#endif
}

class Diagnostics {
 public:
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
  uint32_t bootSequence() const { return bootSequence_; }
  struct NullConsole {
    template <typename... Args> int printf(const char*, Args...) { return 0; }
    void println(const char* = nullptr) {}
  };
  void begin() { NullConsole sink; begin(sink); }
#endif

  template <typename Console>
  void begin(Console& out) {
    Marker previous{};
    previous.magic = retainedMarker.magic;
    previous.scene = retainedMarker.scene;
    previous.stage = retainedMarker.stage;
    previous.internalFree = retainedMarker.internalFree;
    previous.internalLargest = retainedMarker.internalLargest;
    previous.bootId = retainedMarker.bootId;
    previous.sequence = retainedMarker.sequence;
    previous.crc = retainedMarker.crc;
    const auto reason = esp_reset_reason();
    bool previousValid = validMarker(previous);
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    const bool retained = reason != ESP_RST_POWERON && reason != ESP_RST_BROWNOUT;
    previousBootId_ = retained ? retainedBootId : 0;
    previousValid = previousValid && previous.bootId == previousBootId_;
    BuildMarker oldBuild{};
    oldBuild.magic = retainedBuild.magic; oldBuild.bootId = retainedBuild.bootId;
    oldBuild.firmwareLength = retainedBuild.firmwareLength; oldBuild.gitLength = retainedBuild.gitLength;
    oldBuild.elfLength = retainedBuild.elfLength; oldBuild.reserved = retainedBuild.reserved;
    for (size_t i = 0; i < sizeof(oldBuild.firmware); ++i) oldBuild.firmware[i] = retainedBuild.firmware[i];
    for (size_t i = 0; i < sizeof(oldBuild.git); ++i) oldBuild.git[i] = retainedBuild.git[i];
    for (size_t i = 0; i < sizeof(oldBuild.elf); ++i) oldBuild.elf[i] = retainedBuild.elf[i];
    for (size_t i = 0; i < sizeof(oldBuild.idf); ++i) oldBuild.idf[i] = retainedBuild.idf[i];
    oldBuild.profile = retainedBuild.profile;
    oldBuild.padding[0]=0;
    oldBuild.crc = retainedBuild.crc;
    const bool oldBuildValid = previousBootId_ && oldBuild.magic == 0x50584249 && oldBuild.bootId == previousBootId_ &&
        oldBuild.firmwareLength < sizeof(oldBuild.firmware) && oldBuild.gitLength < sizeof(oldBuild.git) &&
        oldBuild.elfLength < sizeof(oldBuild.elf) && oldBuild.crc == buildCrc(oldBuild);
    PlannedMarker oldPlanned{};
    oldPlanned.magic = retainedPlanned.magic; oldPlanned.reason = retainedPlanned.reason;
    for (size_t i = 0; i < sizeof(oldPlanned.reserved); ++i) oldPlanned.reserved[i] = retainedPlanned.reserved[i];
    oldPlanned.crc = retainedPlanned.crc;
    const bool planned = reason==ESP_RST_SW && oldPlanned.magic == 0x5058504C && oldPlanned.reason && oldPlanned.crc == plannedCrc(oldPlanned);
#endif

#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    plannedRestart_=planned;
    retainedPlanned.magic=0;
    bootId_=esp_random();
    if (!bootId_) bootId_=1;
    ensureDeviceId();
    if (deviceId_) migrateLegacyCrash();
#endif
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
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
      bootSequence_ = history.sequence;
#endif
      if (previousValid) {
        entry.priorScene = previous.scene;
        entry.priorStage = previous.stage;
      }
      history.next = static_cast<uint8_t>((history.next + 1) % kHistorySize);
      history.count = static_cast<uint8_t>(std::min<size_t>(kHistorySize, history.count + 1));
      if (prefs.putBytes("history", &history, sizeof(history))!=sizeof(history)) ++storageErrors_;  // One NVS write per boot.
      if (isAbnormal(reason)) {
        LegacyCrashRecord crash{};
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
        if (prefs.putBytes("crash", &crash, sizeof(crash))!=sizeof(crash)) ++storageErrors_;
      }
      prefs.end();
    }
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    if (deviceId_ && (isAbnormal(reason) || (reason==ESP_RST_SW && !planned)))
      enqueueCrash(reason, previousValid ? &previous : nullptr, oldBuildValid ? &oldBuild : nullptr);
    retainedBootId = bootId_;
    saveCurrentBuildMarker();
#endif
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
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    retainedMarker.bootId = bootId_;
    retainedMarker.sequence = retainedMarker.sequence + 1;
    retainedMarker.internalFree = sampledFree_.load();
    retainedMarker.internalLargest = sampledLargest_.load();
    Marker current{kMarkerMagic, retainedMarker.scene, retainedMarker.stage,
                   retainedMarker.internalFree, retainedMarker.internalLargest,
                   retainedMarker.bootId, retainedMarker.sequence, 0};
    retainedMarker.crc = markerCrc(current);
    __sync_synchronize();
#endif
    retainedMarker.magic = kMarkerMagic;
    scene_ = scene;
    stage_ = stage;
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    taskProgress(TaskId::loop, static_cast<uint8_t>(stage), 0);
#endif
  }

  template <typename Console>
  void printCrash(Console& out) {
    Preferences prefs;
    LegacyCrashRecord crash{};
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
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    sampledFree_=free;
    sampledLargest_=largest;
#else
    if (retainedMarker.magic == kMarkerMagic) {
      retainedMarker.internalFree = free;
      retainedMarker.internalLargest = largest;
    }
#endif
    minFree_ = std::min(minFree_.load(),free);
    minLargest_ = std::min(minLargest_.load(),largest);
  }

#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
  void registerTask(TaskId id, TaskHandle_t handle) {
    const size_t index = static_cast<size_t>(id);
    if (index >= kCrashTaskCapacity || !handle) return;
    stackFree_[index].store(static_cast<uint16_t>(std::min<UBaseType_t>(uxTaskGetStackHighWaterMark(handle), UINT16_MAX - 1)), std::memory_order_relaxed);
    twdtStatus_[index].store(esp_task_wdt_status(handle) == ESP_OK ? 1 : 0, std::memory_order_relaxed);
    registered_[index].store(true, std::memory_order_release);
  }

  void taskProgress(TaskId id, uint8_t stage, uint8_t operation, uint16_t detail = 0) {
    const size_t index = static_cast<size_t>(id);
    if (index >= kCrashTaskCapacity) return;
    volatile TaskBreadcrumb& slot = retainedTasks[index];
    slot.commit = 0;
    slot.id = static_cast<uint8_t>(index);
    slot.stage = stage;
    slot.operation = operation;
    slot.cpu = static_cast<int8_t>(xPortGetCoreID());
    slot.reserved = detail;
    const uint32_t nowMs = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    slot.stackFree = registered_[index].load() ? stackFree_[index].load(std::memory_order_relaxed) : UINT16_MAX;
    slot.progressMs = nowMs;
    slot.bootId = bootId_;
    slot.sequence = slot.sequence + 1;
    TaskBreadcrumb copy{};
    copy.id = slot.id; copy.stage = slot.stage; copy.operation = slot.operation; copy.cpu = slot.cpu;
    copy.stackFree = slot.stackFree; copy.reserved = slot.reserved; copy.progressMs = slot.progressMs;
    copy.bootId = slot.bootId; copy.sequence = slot.sequence;
    slot.crc = taskBreadcrumbCrc(copy);
    __sync_synchronize();
    slot.commit = 0x50585442;
  }

  void taskWait(TaskId id, uint8_t stage, uint8_t lockId) { taskProgress(id, stage, lockId); }
  void taskDone(TaskId id, uint8_t stage) { taskProgress(id, stage, 0); }

  void sampleTaskRuntime(TaskId id) {
    const size_t index = static_cast<size_t>(id);
    if (index >= kCrashTaskCapacity) return;
    const uint32_t nowMs = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    if (nowMs - lastStackSampleMs_[index] < 5000 && lastStackSampleMs_[index] != 0) return;
    lastStackSampleMs_[index] = nowMs;
    stackFree_[index].store(static_cast<uint16_t>(std::min<UBaseType_t>(uxTaskGetStackHighWaterMark(nullptr), UINT16_MAX - 1)), std::memory_order_relaxed);
    twdtStatus_[index].store(esp_task_wdt_status(nullptr) == ESP_OK ? 1 : 0, std::memory_order_relaxed);
    registered_[index].store(true, std::memory_order_release);
  }

  void sampleRuntime(uint32_t nowMs, uint32_t phase, uint32_t status, uint32_t submit, uint32_t complete, uint32_t utc) {
    sampleHeap();
    RuntimeBreadcrumb sample{};
    sample.magic = 0x50585254; sample.bootId = bootId_; sample.uptimeMs = nowMs;
    sample.internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    sample.internalLargest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    sample.dmaLargest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    sample.psramFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    sample.phase=phase; sample.status=status; sample.submit=submit; sample.complete=complete; sample.utc=utc;
    memoryDmaLargest_=sample.dmaLargest; memoryPsramFree_=sample.psramFree;
    for (size_t i=0;i<kCrashLockCapacity;++i) {
      sample.waits[i]=lockStats_[i].waitUs;
      sample.holds[i]=lockStats_[i].holdUs;
    }
    sample.crc = runtimeCrc(sample);
    retainedRuntime.magic = 0;
    retainedRuntime.bootId = sample.bootId; retainedRuntime.uptimeMs = sample.uptimeMs;
    retainedRuntime.internalFree = sample.internalFree; retainedRuntime.internalLargest = sample.internalLargest;
    retainedRuntime.dmaLargest = sample.dmaLargest; retainedRuntime.psramFree = sample.psramFree;
    retainedRuntime.phase=phase; retainedRuntime.status=status; retainedRuntime.utc=utc;
    retainedRuntime.submit=submit; retainedRuntime.complete=complete;
    for (size_t i=0;i<kCrashLockCapacity;++i) {
      retainedRuntime.waits[i]=sample.waits[i];
      retainedRuntime.holds[i]=sample.holds[i];
    }
    retainedRuntime.crc = sample.crc;
    __sync_synchronize();
    retainedRuntime.magic = sample.magic;
  }

  template <typename Console>
  void printTasks(Console& out) {
    for (size_t i = 0; i < kCrashTaskCapacity; ++i) {
      TaskBreadcrumb snapshot{};
      volatile TaskBreadcrumb& slot = retainedTasks[i];
      snapshot.commit = slot.commit; snapshot.id = slot.id; snapshot.stage = slot.stage;
      snapshot.operation = slot.operation; snapshot.cpu = slot.cpu; snapshot.stackFree = slot.stackFree;
      snapshot.reserved = slot.reserved; snapshot.progressMs = slot.progressMs;
      snapshot.bootId = slot.bootId; snapshot.sequence = slot.sequence; snapshot.crc = slot.crc;
      const bool valid = validTaskBreadcrumb(snapshot, i) && snapshot.bootId == bootId_;
      const bool registered = registered_[i].load(std::memory_order_acquire);
      const int subscribed = registered ? twdtStatus_[i].load(std::memory_order_relaxed) : -1;
      const uint32_t age = valid ? static_cast<uint32_t>(esp_timer_get_time() / 1000) - snapshot.progressMs : kUnknown32;
      const uint32_t cachedStack = registered ? stackFree_[i].load(std::memory_order_relaxed) : UINT16_MAX;
      const uint32_t stack = cachedStack != UINT16_MAX ? cachedStack : (valid ? snapshot.stackFree : UINT16_MAX);
      if (age == kUnknown32 || stack == UINT16_MAX) {
        out.printf("PIXOVUE TASK id=%u name=%s valid=%u stage=%u op=%u cpu=%d progress_age_ms=%s stack_free=%s twdt=%d\n",
            unsigned(i), taskName(i), unsigned(valid), valid ? unsigned(snapshot.stage) : 0,
            valid ? unsigned(snapshot.operation) : 0, valid ? int(snapshot.cpu) : -1,
            age == kUnknown32 ? "null" : "set", stack == UINT16_MAX ? "null" : "set", subscribed);
      } else {
        out.printf("PIXOVUE TASK id=%u name=%s valid=%u stage=%u op=%u cpu=%d progress_age_ms=%lu stack_free=%lu twdt=%d\n",
            unsigned(i), taskName(i), unsigned(valid), unsigned(snapshot.stage), unsigned(snapshot.operation),
            int(snapshot.cpu), static_cast<unsigned long>(age), static_cast<unsigned long>(stack), subscribed);
      }
    }
  }

  template <typename Console>
  void printMemory(Console& out) {
    out.printf("PIXOVUE MEMORY internal_free=%lu internal_largest=%lu internal_min_free=%lu dma_largest=%lu psram_free=%lu\n",
        static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned long>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned long>(memoryDmaLargest_), static_cast<unsigned long>(memoryPsramFree_));
  }

  template <typename Console>
  void deviceId(Console& out) {
    out.printf("PIXOVUE DEVICEID %016llx\n", static_cast<unsigned long long>(deviceId_));
  }

  size_t peekJson(char* out, size_t cap, char* recordId, size_t idCap, bool newest = false) {
    CrashRecord record{};
    if (!queue_.peek(record, newest) || !makeRecordId(record, recordId, idCap)) return 0;
    return writeCrashJson(record, out, cap);
  }

  bool ack(const char* recordId) { return queue_.ack(recordId); }

  void markPlannedRestart(uint8_t reason) {
    PlannedMarker marker{};
    marker.magic = 0x5058504C;
    marker.reason = reason ? reason : 1;
    retainedPlanned.magic = 0;
    retainedPlanned.reason = marker.reason;
    for (auto& byte : retainedPlanned.reserved) byte=0;
    retainedPlanned.crc = plannedCrc(marker);
    __sync_synchronize();
    retainedPlanned.magic = marker.magic;
  }

  void recordLock(uint8_t id, uint32_t waitUs, uint32_t holdUs) {
    if (id >= kCrashLockCapacity) return;
    lockStats_[id].id = id;
    lockStats_[id].waitUs = waitUs;
    lockStats_[id].holdUs = holdUs;
    lockStats_[id].valid = 3;
  }

  template <typename Console>
  void printQueue(Console& out) {
    CrashRecord record{};
    const bool available = queue_.peek(record);
    uint32_t newest = 0;
    const size_t count = queue_.count(&newest);
    out.printf("PIXOVUE CRASHQUEUE pending=%u errors=%u oldest_seq=%u newest_seq=%u\n",
               unsigned(count), unsigned(storageErrors_), available ? unsigned(record.sequence) : 0, unsigned(newest));
  }

  // Do not hold the queue mutex during USB output or expose a device identifier.
  template <typename Console>
  void printLastCrash(Console& out) {
    CrashRecord record{};
    if (!queue_.peek(record, true)) {
      out.printf("PIXOVUE CRASHLAST available=0\n");
      return;
    }
    out.printf("PIXOVUE CRASHLAST available=1 sequence=%u code=%u tasks=%u dropped=%u\n",
               unsigned(record.sequence), unsigned(record.resetReason), unsigned(record.taskCount),
               unsigned(record.droppedRecords));
    printCrashTrace(out, record);
  }
#endif

  template <typename Console>
  void print(Console& out) {
#if !defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
    sampleHeap();
#endif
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
#if defined(PIXOVUE_D1001_WDT_DIAGNOSTICS)
  static const char* taskName(size_t id) {
    static constexpr const char* names[] = {"loop", "ambient", "net", "eew", "heartbeat", "seismic", "history", "alerts", "chime", "ws", "lcd", "nvs", "ota"};
    return id < kCrashTaskCapacity ? names[id] : "unknown";
  }

  void ensureDeviceId() {
    Preferences prefs;
    if (!prefs.begin("px-reset", false)) { ++storageErrors_; return; }
    if (prefs.getBytesLength("device") == sizeof(deviceId_) &&
        prefs.getBytes("device", &deviceId_, sizeof(deviceId_)) == sizeof(deviceId_) && deviceId_) {
      prefs.end();
      return;
    }
    deviceId_ = (static_cast<uint64_t>(esp_random()) << 32) | esp_random();
    if (!deviceId_) deviceId_ = 1;
    if (prefs.putBytes("device", &deviceId_, sizeof(deviceId_))!=sizeof(deviceId_)) { ++storageErrors_; deviceId_=0; }
    prefs.end();
  }

  void migrateLegacyCrash() {
    Preferences prefs;
    if (!prefs.begin("px-reset", true)) return;
    LegacyCrashRecord legacy{};
    const bool found = prefs.getBytesLength("crash") == sizeof(LegacyCrashRecord) &&
        prefs.getBytes("crash", &legacy, sizeof(LegacyCrashRecord)) == sizeof(LegacyCrashRecord) && legacy.magic == kCrashMagic;
    const bool imported=found && prefs.isKey("imported") && prefs.getUInt("imported")==legacy.sequence;
    prefs.end();
    if (!found || imported) return;
    CrashRecord record{};
    record.deviceId = deviceId_;
    record.bootId = 1;
    record.sequence = legacy.sequence;
    record.resetReason = static_cast<uint32_t>(legacy.reason);
    record.romReset0 = legacy.romReason0;
    record.romReset1 = legacy.romReason1;
    record.scene = legacy.priorScene <= 63 ? static_cast<uint8_t>(legacy.priorScene) : UINT8_MAX;
    if (legacy.internalFree) record.memoryInternalFree = legacy.internalFree;
    if (legacy.internalLargest) record.memoryInternalLargest = legacy.internalLargest;
    if (queue_.append(record)) markImported(legacy.sequence);
    else ++storageErrors_;
  }

  void markImported(uint32_t sequence) {
    Preferences prefs;
    if (!prefs.begin("px-reset",false)) { ++storageErrors_; return; }
    if (prefs.putUInt("imported",sequence)!=sizeof(sequence)) ++storageErrors_;
    prefs.end();
  }

  void enqueueCrash(esp_reset_reason_t reason, const Marker* previous, const BuildMarker* priorBuild) {
    CrashRecord record{};
    record.deviceId = deviceId_;
    record.bootId = previousBootId_ ? previousBootId_ : bootId_;
    record.sequence = bootSequence_ ? bootSequence_ : 1;
    record.resetReason = static_cast<uint32_t>(reason);
    record.romReset0 = esp_rom_get_reset_reason(0);
    record.romReset1 = esp_rom_get_reset_reason(1);
    RuntimeBreadcrumb runtime{};
    runtime.magic = retainedRuntime.magic; runtime.bootId = retainedRuntime.bootId;
    runtime.uptimeMs = retainedRuntime.uptimeMs; runtime.internalFree = retainedRuntime.internalFree;
    runtime.internalLargest = retainedRuntime.internalLargest; runtime.dmaLargest = retainedRuntime.dmaLargest;
    runtime.psramFree = retainedRuntime.psramFree; runtime.crc = retainedRuntime.crc;
    runtime.phase=retainedRuntime.phase; runtime.status=retainedRuntime.status; runtime.utc=retainedRuntime.utc;
    runtime.submit=retainedRuntime.submit; runtime.complete=retainedRuntime.complete;
    for (size_t i=0;i<kCrashLockCapacity;++i) {
      runtime.waits[i]=retainedRuntime.waits[i];
      runtime.holds[i]=retainedRuntime.holds[i];
    }
    const bool runtimeValid = previousBootId_ && runtime.magic == 0x50585254 && runtime.bootId == previousBootId_ && runtime.crc == runtimeCrc(runtime);
    if (runtimeValid) {
      record.lastUptimeMs = runtime.uptimeMs;
      record.networkPhase=runtime.phase; record.networkStatus=runtime.status;
      record.renderSubmit=runtime.submit; record.renderComplete=runtime.complete;
      if (runtime.utc) { record.synced=1; record.utc=runtime.utc; }
      for (size_t i=0;i<kCrashLockCapacity;++i) {
        auto& lock=record.locks[record.lockCount++];
        lock.id=i; lock.waitUs=runtime.waits[i]; lock.holdUs=runtime.holds[i];
        lock.valid=(lock.waitUs!=kUnknown32?1:0)|(lock.holdUs!=kUnknown32?2:0);
      }
      record.memoryInternalFree = runtime.internalFree;
      record.memoryInternalLargest = runtime.internalLargest;
      record.memoryDmaLargest = runtime.dmaLargest;
      record.memoryPsramFree = runtime.psramFree;
    }
    record.plannedRestart = plannedRestart_ ? 1 : 0;
    if (previous) {
      record.scene = previous->scene <= 63 ? static_cast<uint8_t>(previous->scene) : UINT8_MAX;
      if (!runtimeValid) { record.memoryInternalFree = previous->internalFree; record.memoryInternalLargest = previous->internalLargest; }
    }
    if (priorBuild) {
      if (priorBuild->firmwareLength) copyField(record.firmwareVersion, record.firmwareVersionLength,
                                                 priorBuild->firmware, priorBuild->firmwareLength + 1);
      if (priorBuild->gitLength) copyField(record.gitSha, record.gitShaLength, priorBuild->git, priorBuild->gitLength + 1);
      if (priorBuild->elfLength) copyField(record.elfSha, record.elfShaLength, priorBuild->elf, priorBuild->elfLength + 1);
      if (priorBuild->idf[0]) copyField(record.idfVersion, record.idfVersionLength, priorBuild->idf, sizeof(priorBuild->idf));
      record.buildProfile = priorBuild->profile;
    }
    for (size_t i = 0; i < kCrashTaskCapacity; ++i) {
      TaskBreadcrumb snapshot{};
      volatile TaskBreadcrumb& slot = retainedTasks[i];
      snapshot.commit = slot.commit; snapshot.id = slot.id; snapshot.stage = slot.stage;
      snapshot.operation = slot.operation; snapshot.cpu = slot.cpu; snapshot.stackFree = slot.stackFree;
      snapshot.reserved = slot.reserved; snapshot.progressMs = slot.progressMs;
      snapshot.sequence = slot.sequence; snapshot.crc = slot.crc;
      snapshot.bootId = slot.bootId;
      if (!previousBootId_ || !validTaskBreadcrumb(snapshot, i) || snapshot.bootId != previousBootId_) continue;
      CrashTask& task = record.tasks[record.taskCount++];
      task.id = snapshot.id; task.stage = snapshot.stage; task.cpu = snapshot.cpu;
      // Older version-1 records have zero here. Mark known operation zero separately.
      task.reserved = 0x0100u | snapshot.operation;
      task.progressMs = snapshot.progressMs;
      task.valid = static_cast<uint8_t>((task.progressMs != kUnknown32 ? 1 : 0) | (snapshot.stackFree != UINT16_MAX ? 2 : 0) | (snapshot.cpu >= 0 ? 4 : 0));
      task.stackFree = snapshot.stackFree;
    }
    if (!queue_.append(record)) ++storageErrors_;
    else if (isAbnormal(reason)) markImported(record.sequence);
  }

  template <size_t N>
  static void copyField(char (&dest)[N], uint8_t& length, const char* source, size_t maxLength) {
    const size_t n = std::min(N - 1, maxLength ? maxLength - 1 : 0);
    while (length < n && source[length]) { dest[length] = source[length]; ++length; }
  }

  void saveCurrentBuildMarker() {
    BuildMarker marker{};
    marker.magic = 0x50584249;
    marker.bootId = bootId_;
    const esp_app_desc_t* app = esp_app_get_description();
    if (app) {
      marker.firmwareLength = static_cast<uint8_t>(std::min(sizeof(marker.firmware) - 1, std::strlen(app->version)));
      std::memcpy(marker.firmware, app->version, marker.firmwareLength);
      marker.idf[0] = 0;
      const size_t idfLength = std::min(sizeof(marker.idf) - 1, std::strlen(app->idf_ver));
      std::memcpy(marker.idf, app->idf_ver, idfLength);
    }
#if defined(PIXOVUE_GIT_SHA)
    marker.gitLength = static_cast<uint8_t>(std::min(sizeof(marker.git) - 1, std::strlen(PIXOVUE_GIT_SHA)));
    std::memcpy(marker.git, PIXOVUE_GIT_SHA, marker.gitLength);
#endif
    if (app) {
      static constexpr char hex[] = "0123456789abcdef";
      for (size_t i = 0; i < 32; ++i) {
        const uint8_t byte = app->app_elf_sha256[i];
        marker.elf[i * 2] = hex[byte >> 4]; marker.elf[i * 2 + 1] = hex[byte & 0x0f];
      }
      marker.elfLength = 64;
    }
#if defined(PIXOVUE_FIXTURE)
    marker.profile = 3;
#elif CONFIG_BSP_LCD_COLOR_FORMAT_RGB888
    marker.profile = 1;
#else
    marker.profile = 2;
#endif
    marker.crc = buildCrc(marker);
    retainedBuild.magic = 0;
    retainedBuild.bootId = marker.bootId;
    retainedBuild.firmwareLength = marker.firmwareLength;
    retainedBuild.gitLength = marker.gitLength;
    retainedBuild.elfLength = marker.elfLength;
    for (size_t i = 0; i < sizeof(marker.firmware); ++i) retainedBuild.firmware[i] = marker.firmware[i];
    for (size_t i = 0; i < sizeof(marker.git); ++i) retainedBuild.git[i] = marker.git[i];
    for (size_t i = 0; i < sizeof(marker.elf); ++i) retainedBuild.elf[i] = marker.elf[i];
    for (size_t i = 0; i < sizeof(marker.idf); ++i) retainedBuild.idf[i] = marker.idf[i];
    retainedBuild.reserved = marker.reserved;
    retainedBuild.profile = marker.profile;
    retainedBuild.crc = marker.crc;
    __sync_synchronize();
    retainedBuild.magic = marker.magic;
  }

  NvsCrashStore queueStore_{};
  CrashQueue<NvsCrashStore> queue_{queueStore_};
  std::array<std::atomic<uint16_t>, kCrashTaskCapacity> stackFree_{};
  std::array<std::atomic<int8_t>, kCrashTaskCapacity> twdtStatus_{};
  std::array<std::atomic<bool>, kCrashTaskCapacity> registered_{};
  std::array<uint32_t, kCrashTaskCapacity> lastStackSampleMs_{};
  std::array<CrashLock, kCrashLockCapacity> lockStats_{};
  uint64_t deviceId_ = 0;
  uint32_t bootId_ = 0;
  uint32_t previousBootId_ = 0;
  uint32_t bootSequence_ = 0;
  std::atomic<uint32_t> sampledFree_{UINT32_MAX}, sampledLargest_{UINT32_MAX};
  std::atomic<uint32_t> memoryDmaLargest_{0}, memoryPsramFree_{0};
  bool plannedRestart_ = false;
#endif

  static bool isAbnormal(esp_reset_reason_t reason) {
    return reason != ESP_RST_POWERON && reason != ESP_RST_SW && reason != ESP_RST_DEEPSLEEP &&
           reason != ESP_RST_USB;
  }

  uint32_t storageErrors_=0;
  uint32_t scene_ = 0, stage_ = 1;
  std::atomic<uint32_t> minFree_{UINT32_MAX}, minLargest_{UINT32_MAX};
};

}  // namespace pixovue::resetdiag
