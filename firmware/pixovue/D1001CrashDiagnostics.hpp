#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace pixovue::resetdiag {

constexpr size_t kCrashQueueCapacity = 3;
constexpr size_t kCrashTaskCapacity = 13;
constexpr size_t kCrashLockCapacity = 3;
constexpr uint32_t kUnknown32 = UINT32_MAX;
constexpr uint64_t kUnknown64 = UINT64_MAX;
inline uint32_t crashCrc32(const void* data, size_t length);

enum class TaskId : uint8_t {
  loop = 0, ambient = 1, net = 2, eew = 3, heartbeat = 4, seismic = 5,
  history = 6, alerts = 7, chime = 8, ws = 9, lcd = 10, nvs = 11, ota = 12
};

struct CrashTask {
  uint8_t id = 0;
  uint8_t stage = 0;
  int8_t cpu = -1;
  uint8_t valid = 0;  // bit 0: progress_ms, bit 1: stack_free, bit 2: cpu
  uint32_t progressMs = kUnknown32;
  uint16_t stackFree = UINT16_MAX;
  uint16_t reserved = 0;
};

struct CrashLock {
  uint8_t id = 0;
  uint8_t valid = 0;  // bit 0: wait_us, bit 1: hold_us
  uint16_t reserved = 0;
  uint32_t waitUs = kUnknown32;
  uint32_t holdUs = kUnknown32;
};

struct TaskBreadcrumb {
  uint32_t commit = 0;
  uint8_t id = 0;
  uint8_t stage = 0;
  uint8_t operation = 0;
  int8_t cpu = -1;
  uint16_t stackFree = UINT16_MAX;
  uint16_t reserved = 0;
  uint32_t progressMs = kUnknown32;
  uint32_t bootId = 0;
  uint32_t sequence = 0;
  uint32_t crc = 0;
};

inline uint32_t taskBreadcrumbCrc(const TaskBreadcrumb& task) {
  return crashCrc32(reinterpret_cast<const uint8_t*>(&task) + offsetof(TaskBreadcrumb, id),
                    offsetof(TaskBreadcrumb, crc) - offsetof(TaskBreadcrumb, id));
}

inline bool validTaskBreadcrumb(const TaskBreadcrumb& task, size_t slot) {
  return task.commit == 0x50585442 && task.id == slot && task.crc == taskBreadcrumbCrc(task);
}

// Versioned fixed-size summary. It deliberately excludes core-dump bytes and
// arbitrary strings from the durable queue.
struct CrashRecord {
  uint32_t magic = 0x50584431;  // PXD1
  uint16_t version = 1;
  uint16_t size = sizeof(CrashRecord);
  uint64_t deviceId = 0;
  uint32_t bootId = 0;
  uint32_t sequence = 0;
  uint32_t resetReason = 0;
  uint32_t romReset0 = kUnknown32;
  uint32_t romReset1 = kUnknown32;
  uint32_t lastUptimeMs = kUnknown32;
  uint32_t utc = kUnknown32;
  uint8_t synced = 0;
  uint8_t plannedRestart = 0;
  uint8_t scene = UINT8_MAX;
  uint8_t taskCount = 0;
  uint8_t buildProfile = 0;  // 0 unknown, 1 rgb888, 2 rgb565, 3 fixture
  uint32_t droppedRecords = 0;
  uint32_t memoryInternalFree = kUnknown32;
  uint32_t memoryInternalLargest = kUnknown32;
  uint32_t memoryDmaLargest = kUnknown32;
  uint32_t memoryPsramFree = kUnknown32;
  uint32_t networkPhase = kUnknown32;
  uint32_t networkStatus = kUnknown32;
  uint32_t renderSubmit = kUnknown32;
  uint32_t renderComplete = kUnknown32;
  uint8_t lockCount = 0;
  uint8_t dumpState = 0;  // unknown, none, valid, invalid, truncated
  uint16_t dumpCrashingTask = UINT16_MAX;
  uint32_t dumpSize = kUnknown32;
  uint32_t dumpHashPrefix = kUnknown32;  // never a substitute for a raw dump
  uint32_t dumpPc = kUnknown32;
  uint8_t firmwareVersionLength = 0;
  uint8_t gitShaLength = 0;
  uint8_t elfShaLength = 0;
  uint8_t idfVersionLength = 0;
  char firmwareVersion[24]{};
  char gitSha[41]{};
  char elfSha[65]{};
  char idfVersion[16]{};
  CrashTask tasks[kCrashTaskCapacity]{};
  CrashLock locks[kCrashLockCapacity]{};
  uint32_t crc = 0;
};

inline uint32_t crashCrc32(const void* data, size_t length) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < length; ++i) {
    crc ^= bytes[i];
    for (unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

inline uint32_t crashRecordCrc(const CrashRecord& record) {
  return crashCrc32(&record, offsetof(CrashRecord, crc));
}

inline void sealCrashRecord(CrashRecord& record) {
  record.magic = 0x50584431;
  record.version = 1;
  record.size = sizeof(CrashRecord);
  record.taskCount = static_cast<uint8_t>(std::min<size_t>(record.taskCount, kCrashTaskCapacity));
  record.lockCount = static_cast<uint8_t>(std::min<size_t>(record.lockCount, kCrashLockCapacity));
  record.crc = crashRecordCrc(record);
}

inline bool validCrashRecord(const CrashRecord& record) {
  return record.magic == 0x50584431 && record.version == 1 && record.size == sizeof(CrashRecord) &&
         record.taskCount <= kCrashTaskCapacity && record.lockCount <= kCrashLockCapacity &&
         record.firmwareVersionLength < sizeof(record.firmwareVersion) &&
         record.gitShaLength < sizeof(record.gitSha) && record.elfShaLength < sizeof(record.elfSha) &&
         record.idfVersionLength < sizeof(record.idfVersion) &&
         record.crc == crashRecordCrc(record);
}

inline bool makeRecordId(const CrashRecord& record, char* out, size_t capacity) {
  if (!out || capacity < 35 || !record.deviceId) return false;
  const int written = std::snprintf(out, capacity, "%016llx-%08x-%08x",
      static_cast<unsigned long long>(record.deviceId), static_cast<unsigned>(record.bootId), static_cast<unsigned>(record.sequence));
  return written == 34;
}

inline size_t writeCrashJson(const CrashRecord& r, char* out, size_t capacity) {
  if (!out || capacity == 0 || !validCrashRecord(r)) return 0;
  char recordId[35]{};
  if (!makeRecordId(r, recordId, sizeof(recordId))) return 0;
  size_t used = 0;
  auto add = [&](const char* format, auto... args) {
    if (used >= capacity) return false;
    int n = 0;
    if constexpr (sizeof...(args) == 0) n = std::snprintf(out + used, capacity - used, "%s", format);
    else n = std::snprintf(out + used, capacity - used, format, args...);
    if (n < 0 || static_cast<size_t>(n) >= capacity - used) return false;
    used += static_cast<size_t>(n);
    return true;
  };
  auto nullable32 = [&](uint32_t value, bool valid) {
    return valid ? add("%lu", static_cast<unsigned long>(value)) : add("%s", "null");
  };
  const char* dumpState = r.dumpState == 1 ? "none" : r.dumpState == 2 ? "valid" :
      r.dumpState == 3 ? "invalid" : r.dumpState == 4 ? "truncated" : "unknown";
  if (!add("{\"schema_version\":1,\"board\":\"D1001\",\"record_id\":\"%s\",\"device_opaque_id\":\"%016llx\",\"reset_reason_raw\":%lu,\"rom_reset_0\":",
           recordId, static_cast<unsigned long long>(r.deviceId), static_cast<unsigned long>(r.resetReason)) ||
      !nullable32(r.romReset0, r.romReset0 != kUnknown32) || !add(",\"rom_reset_1\":") ||
      !nullable32(r.romReset1, r.romReset1 != kUnknown32) || !add(",\"firmware_version\":")) return false;
  if (r.firmwareVersionLength) { if (!add("\"%.*s\"", int(r.firmwareVersionLength), r.firmwareVersion)) return false; }
  else if (!add("%s", "null")) return 0;
  if (!add(",\"git_sha\":")) return false;
  if (r.gitShaLength) { if (!add("\"%.*s\"", int(r.gitShaLength), r.gitSha)) return false; }
  else if (!add("%s", "null")) return 0;
  if (!add(",\"elf_sha256\":")) return false;
  if (r.elfShaLength) { if (!add("\"%.*s\"", int(r.elfShaLength), r.elfSha)) return false; }
  else if (!add("%s", "null")) return 0;
  if (!add(",\"idf_version\":")) return false;
  if (r.idfVersionLength) { if (!add("\"%.*s\"", int(r.idfVersionLength), r.idfVersion)) return false; }
  else if (!add("%s", "null")) return 0;
  const char* profile = r.buildProfile == 1 ? "rgb888" : r.buildProfile == 2 ? "rgb565" : r.buildProfile == 3 ? "fixture" : nullptr;
  if (!add(",\"build_profile\":%s%s%s,\"last_uptime_ms\":", profile ? "\"" : "", profile ? profile : "null", profile ? "\"" : "") ||
      !nullable32(r.lastUptimeMs, r.lastUptimeMs != kUnknown32) || !add(",\"utc\":" ) ||
      !nullable32(r.utc, r.utc != kUnknown32) || !add(",\"synced\":%s,\"scene\":", r.synced ? "true" : "false") ||
      !nullable32(r.scene, r.scene != UINT8_MAX) || !add(",\"planned_restart\":%s,\"dropped_records\":%lu,\"tasks\":[",
          r.plannedRestart ? "true" : "false", static_cast<unsigned long>(r.droppedRecords))) return false;
  for (uint8_t i = 0; i < r.taskCount; ++i) {
    const CrashTask& t = r.tasks[i];
    if (i && !add("%s", ",")) return 0;
    if (!add("{\"id\":%u,\"stage\":%u,\"cpu\":", unsigned(t.id), unsigned(t.stage)) ||
        !nullable32(t.cpu < 0 ? 0u : static_cast<uint32_t>(t.cpu), (t.valid & 4) != 0) ||
        !add(",\"progress_ms\":") || !nullable32(t.progressMs, (t.valid & 1) != 0) ||
        !add(",\"stack_free\":") || !nullable32(t.stackFree, (t.valid & 2) != 0) || !add("%s", "}")) return 0;
  }
  if (!add("],\"memory\":{\"internal_free\":" ) || !nullable32(r.memoryInternalFree, r.memoryInternalFree != kUnknown32) ||
      !add(",\"internal_largest\":" ) || !nullable32(r.memoryInternalLargest, r.memoryInternalLargest != kUnknown32) ||
      !add(",\"dma_largest\":" ) || !nullable32(r.memoryDmaLargest, r.memoryDmaLargest != kUnknown32) ||
      !add(",\"psram_free\":" ) || !nullable32(r.memoryPsramFree, r.memoryPsramFree != kUnknown32) ||
      !add("},\"network\":{\"phase\":" ) || !nullable32(r.networkPhase, r.networkPhase != kUnknown32) ||
      !add(",\"status\":" ) || !nullable32(r.networkStatus, r.networkStatus != kUnknown32) ||
      !add("},\"render\":{\"submit\":" ) || !nullable32(r.renderSubmit, r.renderSubmit != kUnknown32) ||
      !add(",\"complete\":" ) || !nullable32(r.renderComplete, r.renderComplete != kUnknown32) ||
      !add("},\"locks\":[")) return false;
  for (uint8_t i = 0; i < r.lockCount; ++i) {
    const CrashLock& l = r.locks[i];
    if (i && !add("%s", ",")) return 0;
    if (!add("{\"id\":%u,\"wait_us\":", unsigned(l.id)) || !nullable32(l.waitUs, l.valid & 1) ||
        !add(",\"hold_us\":" ) || !nullable32(l.holdUs, l.valid & 2) || !add("%s", "}")) return 0;
  }
  if (!add("],\"dump\":{\"state\":\"%s\",\"size\":", dumpState) ||
      !nullable32(r.dumpSize, r.dumpSize != kUnknown32) || !add(",\"hash\":null,\"crashed_task\":" ) ||
      !nullable32(r.dumpCrashingTask, r.dumpCrashingTask != UINT16_MAX) || !add(",\"pc\":" ) ||
      !nullable32(r.dumpPc, r.dumpPc != kUnknown32) || !add("%s", "}}")) return 0;
  return used;
}

// Store supplies read(slot, record), write(slot, record), and remove(slot).
// The mutex covers each complete read/modify/write operation, including NVS
// access, so peek and ack remain safe when serial and uploader run together.
template <typename Store>
class CrashQueue {
 public:
  explicit CrashQueue(Store& store) : store_(store) {}

  bool append(CrashRecord record) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (!record.deviceId) return false;
    char incomingId[35]{};
    if (!makeRecordId(record, incomingId, sizeof(incomingId))) return false;
    size_t empty = kCrashQueueCapacity;
    size_t oldest = 0;
    uint32_t oldestSequence = UINT32_MAX;
    uint32_t dropped = record.droppedRecords;
    bool full = true;
    for (size_t i = 0; i < kCrashQueueCapacity; ++i) {
      CrashRecord existing{};
      if (!store_.read(i, existing) || !validCrashRecord(existing)) {
        if (empty == kCrashQueueCapacity) empty = i;
        full = false;
      } else {
        char existingId[35]{};
        if (makeRecordId(existing, existingId, sizeof(existingId)) && std::strcmp(existingId, incomingId) == 0) return true;
        dropped = std::max(dropped, existing.droppedRecords);
        if (existing.sequence < oldestSequence) { oldestSequence = existing.sequence; oldest = i; }
      }
    }
    record.droppedRecords = dropped + (full ? 1u : 0u);
    sealCrashRecord(record);
    return store_.write(full ? oldest : empty, record);
  }

  bool peek(CrashRecord& out, bool newest = false) {
    std::lock_guard<std::mutex> guard(mutex_);
    bool found = false;
    uint32_t selectedSequence = 0;
    for (size_t i = 0; i < kCrashQueueCapacity; ++i) {
      CrashRecord record{};
      if (store_.read(i, record) && validCrashRecord(record) &&
          (!found || (newest ? record.sequence > selectedSequence : record.sequence < selectedSequence))) {
        out = record;
        selectedSequence = record.sequence;
        found = true;
      }
    }
    return found;
  }

  bool ack(const char* recordId) {
    if (!recordId) return false;
    std::lock_guard<std::mutex> guard(mutex_);
    for (size_t i = 0; i < kCrashQueueCapacity; ++i) {
      CrashRecord record{};
      char current[35]{};
      if (store_.read(i, record) && validCrashRecord(record) && makeRecordId(record, current, sizeof(current)) &&
          std::strcmp(current, recordId) == 0) return store_.remove(i);
    }
    return false;
  }

  size_t count(uint32_t* newestSequence = nullptr) {
    std::lock_guard<std::mutex> guard(mutex_);
    size_t total = 0;
    uint32_t maxSequence = 0;
    for (size_t i = 0; i < kCrashQueueCapacity; ++i) {
      CrashRecord record{};
      if (store_.read(i, record) && validCrashRecord(record)) {
        ++total;
        maxSequence = std::max(maxSequence, record.sequence);
      }
    }
    if (newestSequence) *newestSequence = maxSequence;
    return total;
  }

 private:
  Store& store_;
  std::mutex mutex_;
};

template <typename Console>
bool printCrashTrace(Console& out, const CrashRecord& record) {
  if (!validCrashRecord(record)) return false;
  for (uint8_t i = 0; i < record.taskCount; ++i) {
    const CrashTask& task = record.tasks[i];
    const int operation = (task.reserved & 0xFF00u) == 0x0100u ? int(task.reserved & 0x00FFu) : -1;
    const int cpu = (task.valid & 0x04u) && task.cpu >= 0 ? int(task.cpu) : -1;
    const long long progress = (task.valid & 0x01u) ? static_cast<long long>(task.progressMs) : -1LL;
    const int stackFree = (task.valid & 0x02u) && task.stackFree != UINT16_MAX ? int(task.stackFree) : -1;
    out.printf("PIXOVUE CRASHTASK sequence=%u id=%u stage=%u op=%d cpu=%d progress_ms=%lld stack_free=%d\n",
               static_cast<unsigned>(record.sequence), unsigned(task.id), unsigned(task.stage), operation,
               cpu, progress, stackFree);
  }
  return true;
}

}  // namespace pixovue::resetdiag
