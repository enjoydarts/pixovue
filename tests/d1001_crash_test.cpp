#include "D1001CrashDiagnostics.hpp"

#include <array>
#include <cassert>
#include <cstring>
#include <string>

using namespace pixovue::resetdiag;

struct MemoryStore {
  std::array<CrashRecord, kCrashQueueCapacity> records{};
  std::array<bool, kCrashQueueCapacity> present{};

  bool read(size_t slot, CrashRecord& record) {
    if (slot >= records.size() || !present[slot]) return false;
    record = records[slot];
    return true;
  }
  bool write(size_t slot, const CrashRecord& record) {
    if (slot >= records.size()) return false;
    records[slot] = record;
    present[slot] = true;
    return true;
  }
  bool remove(size_t slot) {
    if (slot >= records.size() || !present[slot]) return false;
    present[slot] = false;
    return true;
  }
};

static CrashRecord sample(uint32_t sequence) {
  CrashRecord record{};
  record.deviceId = 0x1234567890abcdefULL;
  record.bootId = 0xaabbccdd;
  record.sequence = sequence;
  record.resetReason = 6;
  record.romReset0 = 0x11;
  record.romReset1 = kUnknown32;
  record.lastUptimeMs = 765432;
  record.synced = 1;
  record.scene = 16;
  record.taskCount = 1;
  record.tasks[0] = CrashTask{3, 7, 1, 7, 120, 1024, 0};
  record.memoryInternalFree = 28000;
  record.memoryInternalLargest = 12000;
  record.memoryDmaLargest = 8000;
  record.memoryPsramFree = 3000000;
  record.lockCount = 1;
  record.locks[0] = CrashLock{1, 3, 0, 420, 900};
  record.dumpState = 1;
  sealCrashRecord(record);
  return record;
}

int main() {
  CrashRecord valid = sample(42);
  assert(validCrashRecord(valid));
  CrashRecord torn = valid;
  torn.tasks[0].stage++;
  assert(!validCrashRecord(torn));
  auto malformed=valid;
  malformed.gitShaLength=UINT8_MAX;
  sealCrashRecord(malformed);
  assert(!validCrashRecord(malformed));

  char id[35]{};
  assert(makeRecordId(valid, id, sizeof(id)));
  assert(std::string(id) == "1234567890abcdef-aabbccdd-0000002a");
  char tooShort[34]{};
  assert(!makeRecordId(valid, tooShort, sizeof(tooShort)));

  char json[4096]{};
  const size_t jsonSize = writeCrashJson(valid, json, sizeof(json));
  assert(jsonSize > 0);
  const std::string body(json, jsonSize);
  assert(body.find("\"schema_version\":1") != std::string::npos);
  assert(body.find("\"record_id\":\"1234567890abcdef-aabbccdd-0000002a\"") != std::string::npos);
  assert(body.find("\"rom_reset_1\":null") != std::string::npos);
  assert(body.find("\"tasks\":[{\"id\":3,\"stage\":7,\"cpu\":1,\"progress_ms\":120,\"stack_free\":1024}]") != std::string::npos);
  char small[8]{};
  assert(writeCrashJson(valid, small, sizeof(small)) == 0);

  MemoryStore storage;
  CrashQueue<MemoryStore> queue(storage);
  assert(queue.count() == 0);
  assert(queue.append(sample(1)));
  assert(queue.append(sample(2)));
  assert(queue.append(sample(3)));
  assert(queue.count() == 3);
  assert(queue.append(sample(4)));
  assert(queue.count() == 3);
  CrashRecord next{};
  assert(queue.peek(next));
  assert(next.sequence == 2);
  assert(!queue.ack("1234567890abcdef-aabbccdd-00000001"));
  char nextId[35]{};
  assert(makeRecordId(next, nextId, sizeof(nextId)));
  assert(queue.ack(nextId));
  assert(queue.count() == 2);
  assert(queue.peek(next) && next.sequence == 3);
  assert(makeRecordId(next, nextId, sizeof(nextId)));
  assert(queue.ack(nextId));
  assert(queue.peek(next) && next.sequence == 4 && next.droppedRecords == 1);
}
