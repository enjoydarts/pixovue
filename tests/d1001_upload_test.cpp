#include "D1001CrashUpload.hpp"
#include "D1001CrashDiagnostics.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

using namespace d1001::crash_upload;

int main() {
  constexpr char id[] = "0123456789abcdef-01234567-89abcdef";
  constexpr char ack[] = R"({"record_id":"0123456789abcdef-01234567-89abcdef"})";
  assert(validRecordId(id));
  assert(!validRecordId("0123456789ABCDEF-01234567-89abcdef"));
  assert(!validRecordId("0123456789abcdef-01234567-89abcde"));
  assert(ackMatches(reinterpret_cast<const uint8_t*>(ack), std::strlen(ack), id));
  constexpr char spaced[] = " { \"record_id\" : \"0123456789abcdef-01234567-89abcdef\" } \n";
  assert(ackMatches(reinterpret_cast<const uint8_t*>(spaced), std::strlen(spaced), id));
  constexpr char wrongId[] = R"({"record_id":"fedcba9876543210-01234567-89abcdef"})";
  constexpr char extraKey[] = R"({"record_id":"0123456789abcdef-01234567-89abcdef","accepted":true})";
  constexpr char wrongType[] = R"({"record_id":42})";
  constexpr char malformed[] = R"({"record_id":"0123456789abcdef-01234567-89abcdef")";
  assert(!ackMatches(reinterpret_cast<const uint8_t*>(wrongId), std::strlen(wrongId), id));
  assert(!ackMatches(reinterpret_cast<const uint8_t*>(extraKey), std::strlen(extraKey), id));
  assert(!ackMatches(reinterpret_cast<const uint8_t*>(wrongType), std::strlen(wrongType), id));
  assert(!ackMatches(reinterpret_cast<const uint8_t*>(malformed), std::strlen(malformed), id));
  assert(!ackMatches(reinterpret_cast<const uint8_t*>(ack), maxResponseBytes + 1, id));

  pixovue::resetdiag::CrashRecord queued{};
  queued.deviceId = 0x1234567890abcdefull;
  queued.bootId = 0xaabbccddu;
  queued.sequence = 0x0000002au;
  queued.resetReason = 6;
  queued.romReset0 = 17;
  queued.taskCount = 1;
  queued.tasks[0].id = 3;
  queued.tasks[0].stage = 7;
  queued.tasks[0].cpu = 1;
  queued.tasks[0].valid = 7;
  queued.tasks[0].progressMs = 120;
  queued.tasks[0].stackFree = 1024;
  queued.lockCount = 3;
  for (uint8_t i = 0; i < queued.lockCount; ++i) {
    queued.locks[i].id = i;
    queued.locks[i].valid = 3;
    queued.locks[i].waitUs = 10 + i;
    queued.locks[i].holdUs = 20 + i;
  }
  queued.dumpState = 1;
  std::memcpy(queued.firmwareVersion, "2.14.0", 6);
  queued.firmwareVersionLength = 6;
  pixovue::resetdiag::sealCrashRecord(queued);
  char queueJson[maxRequestBytes]{};
  const size_t queueBytes = pixovue::resetdiag::writeCrashJson(queued, queueJson, sizeof queueJson);
  constexpr char goldenQueueJson[] = R"({"schema_version":1,"board":"D1001","record_id":"1234567890abcdef-aabbccdd-0000002a","device_opaque_id":"1234567890abcdef","reset_reason_raw":6,"rom_reset_0":17,"rom_reset_1":null,"firmware_version":"2.14.0","git_sha":null,"elf_sha256":null,"idf_version":null,"build_profile":null,"last_uptime_ms":null,"utc":null,"synced":false,"scene":null,"planned_restart":false,"dropped_records":0,"tasks":[{"id":3,"stage":7,"cpu":1,"progress_ms":120,"stack_free":1024}],"memory":{"internal_free":null,"internal_largest":null,"dma_largest":null,"psram_free":null},"network":{"phase":null,"status":null},"render":{"submit":null,"complete":null},"locks":[{"id":0,"wait_us":10,"hold_us":20},{"id":1,"wait_us":11,"hold_us":21},{"id":2,"wait_us":12,"hold_us":22}],"dump":{"state":"none","size":null,"hash":null,"crashed_task":null,"pc":null}})";
  constexpr char queuedId[] = "1234567890abcdef-aabbccdd-0000002a";
  assert(queueBytes == std::strlen(goldenQueueJson));
  assert(std::memcmp(queueJson, goldenQueueJson, queueBytes) == 0);
  assert(validRecordId(queuedId));
  assert(ackMatches(reinterpret_cast<const uint8_t*>(R"({"record_id":"1234567890abcdef-aabbccdd-0000002a"})"),
                    sizeof(R"({"record_id":"1234567890abcdef-aabbccdd-0000002a"})") - 1, queuedId));

  assert(classify(200, true, true) == Result::Acked);
  assert(classify(200, true, false) == Result::Rejected);
  assert(classify(401, false, false) == Result::AuthBlocked);
  assert(classify(403, false, false) == Result::AuthBlocked);
  assert(classify(429, false, false) == Result::Retry);
  assert(classify(503, false, false) == Result::Retry);
  assert(classify(0, false, false) == Result::Retry);
  assert(classify(409, false, false) == Result::Rejected);
  assert(completeAckPayload(true, true, true, sizeof(ack) - 1, sizeof(ack) - 1, true));
  assert(!completeAckPayload(true, true, false, sizeof(ack) - 1, sizeof(ack) - 1, true));
  assert(!completeAckPayload(true, true, true, sizeof(ack), sizeof(ack) - 1, true));
  assert(!completeAckPayload(true, false, true, sizeof(ack) - 1, sizeof(ack) - 1, true));
  assert(!completeAckPayload(false, true, true, sizeof(ack) - 1, sizeof(ack) - 1, false));

  assert(retryDelaySeconds(0, 0, 0) == 30);
  assert(retryDelaySeconds(0, 0, 999) <= 36);
  assert(retryDelaySeconds(3, 120, 0) == 240);
  assert(retryDelaySeconds(20, 0, UINT32_MAX) <= maxBackoffSeconds);
  assert(retryDelaySeconds(2, 3600, 0) == 3600);
  assert(due(1000, 1000));
  assert(!due(999, 1000));
  assert(due(0x00000020u, 0xfffffff0u));

  std::cout << "D1001 crash upload: strict ACK, retry policy, preemption classification OK\n";
}
