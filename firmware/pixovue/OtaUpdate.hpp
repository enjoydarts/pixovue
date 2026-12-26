#pragma once

#include <ArduinoJson.h>
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#if defined(ESP_PLATFORM)
#include <esp_app_desc.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#if PIXOVUE_CELLULAR
#include "CellularRoute.hpp"
#endif
#include <esp_partition.h>
#include <mbedtls/sha256.h>
#include <strings.h>
#endif

namespace pixovue::ota {

inline constexpr const char* kManifestUrl =
    "https://github.com/enjoydarts/pixovue/releases/latest/download/pixovue-d1001-ota.json";
inline constexpr const char* kBoard = "d1001-v1";
inline constexpr const char* kLayout = "ab-v1";
inline constexpr size_t kManifestLimit = 16 * 1024;
inline constexpr uint32_t kMaximumImageSize = 0x7f0000;

enum class Status : uint8_t {
  Available,
  NoUpdate,
  RebootRequired,
  BootConfirmed,
  NoPendingVerification,
  RollbackUnavailable,
  NetworkError,
  InvalidManifest,
  UnsupportedTarget,
  InvalidProfile,
  BootNotReady,
  SizeMismatch,
  HashMismatch,
  UpdateError,
  Cancelled,
};
enum class Stage : uint8_t { Checking, Downloading, Verifying, Installing, Complete, Failed, Cancelled };
struct Offer {
  char version[32]{};
  char profile[8]{};
  uint32_t size = 0;
  uint8_t sha256[32]{};
};
struct Progress { Stage stage = Stage::Checking; uint32_t received = 0, total = 0; Status status = Status::Available; };
using ProgressCallback = void (*)(const Progress&, void*);

inline bool exactKeys(const JsonObjectConst& object, const char* const* keys, size_t count) {
  if (object.size() != count) return false;
  for (size_t i = 0; i < count; ++i) if (object[keys[i]].isUnbound()) return false;
  for (JsonPairConst pair : object) {
    bool found = false;
    for (size_t i = 0; i < count; ++i) if (pair.key() == keys[i]) { found = true; break; }
    if (!found) return false;
  }
  return true;
}

inline bool parseVersion(const char* text, uint32_t out[3]) {
  if (!text || !*text || std::strlen(text) >= 32) return false;
  const char* p = text;
  for (size_t index = 0; index < 3; ++index) {
    if (*p < '0' || *p > '9') return false;
    if (*p == '0' && p[1] >= '0' && p[1] <= '9') return false;
    uint64_t value = 0;
    while (*p >= '0' && *p <= '9') {
      value = value * 10 + static_cast<unsigned>(*p - '0');
      if (value > UINT32_MAX) return false;
      ++p;
    }
    out[index] = static_cast<uint32_t>(value);
    if (index < 2) { if (*p++ != '.') return false; }
    else if (*p != '\0') return false;
  }
  return true;
}

inline int compareVersion(const char* left, const char* right) {
  uint32_t a[3]{}, b[3]{};
  if (!parseVersion(left, a) || !parseVersion(right, b)) return 0;
  for (size_t i = 0; i < 3; ++i) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
  return 0;
}

inline bool expectedAssetUrl(const char* version, bool rgb888, char* output, size_t capacity) {
  uint32_t parsed[3]{};
  if (!output || !capacity || !parseVersion(version, parsed)) return false;
  const int written = std::snprintf(output, capacity,
      "https://github.com/enjoydarts/pixovue/releases/download/v%s/pixovue-d1001-v1%s-%s.bin",
      version, rgb888 ? "" : "-rgb565", version);
  return written > 0 && static_cast<size_t>(written) < capacity;
}

inline bool parseHash(const char* text, uint8_t output[32]) {
  if (!text || std::strlen(text) != 64 || !output) return false;
  for (size_t i = 0; i < 32; ++i) {
    auto nibble = [](char value) -> int {
      if (value >= '0' && value <= '9') return value - '0';
      if (value >= 'a' && value <= 'f') return value - 'a' + 10;
      if (value >= 'A' && value <= 'F') return value - 'A' + 10;
      return -1;
    };
    const int high = nibble(text[i * 2]), low = nibble(text[i * 2 + 1]);
    if (high < 0 || low < 0) return false;
    output[i] = static_cast<uint8_t>((high << 4) | low);
  }
  return true;
}

inline bool parseProfile(JsonObjectConst profile, const char* version, bool rgb888, Offer& output) {
  constexpr const char* keys[] = {"url", "size", "sha256"};
  if (!exactKeys(profile, keys, 3) || !profile["url"].is<const char*>() ||
      !profile["size"].is<uint32_t>() || !profile["sha256"].is<const char*>()) return false;
  char expectedUrl[256]{};
  if (!expectedAssetUrl(version, rgb888, expectedUrl, sizeof(expectedUrl)) ||
      std::strcmp(profile["url"].as<const char*>(), expectedUrl) != 0) return false;
  const uint32_t size = profile["size"].as<uint32_t>();
  if (!size || size > kMaximumImageSize) return false;
  const char* profileName = rgb888 ? "rgb888" : "rgb565";
  if (std::strlen(version) >= sizeof(output.version)) return false;
  std::strcpy(output.version, version);
  std::strcpy(output.profile, profileName);
  output.size = size;
  return parseHash(profile["sha256"].as<const char*>(), output.sha256);
}

/** Strictly parses the public release manifest and selects one display profile. */
inline Status parseManifest(const uint8_t* bytes, size_t length, const char* runningVersion,
                            bool rgb888, Offer& output) {
  if (!bytes || !length || length > kManifestLimit || !runningVersion) return Status::InvalidManifest;
  JsonDocument document;
  const DeserializationError error = deserializeJson(document, bytes, length,
      DeserializationOption::NestingLimit(6));
  if (error || !document.is<JsonObjectConst>()) return Status::InvalidManifest;
  const JsonObjectConst root = document.as<JsonObjectConst>();
  constexpr const char* rootKeys[] = {"schemaVersion", "version", "board", "layout", "profiles"};
  if (!exactKeys(root, rootKeys, 5) || !root["schemaVersion"].is<uint8_t>() || root["schemaVersion"].as<uint8_t>() != 1 ||
      !root["version"].is<const char*>() || !root["board"].is<const char*>() ||
      !root["layout"].is<const char*>() || !root["profiles"].is<JsonObjectConst>()) return Status::InvalidManifest;
  const char* version = root["version"].as<const char*>();
  uint32_t versionParts[3]{}, runningParts[3]{};
  if (!parseVersion(version, versionParts) || !parseVersion(runningVersion, runningParts)) return Status::InvalidManifest;
  if (std::strcmp(root["board"].as<const char*>(), kBoard) != 0 ||
      std::strcmp(root["layout"].as<const char*>(), kLayout) != 0) return Status::UnsupportedTarget;
  const JsonObjectConst profiles = root["profiles"].as<JsonObjectConst>();
  constexpr const char* profileKeys[] = {"rgb888", "rgb565"};
  if (!exactKeys(profiles, profileKeys, 2)) return Status::InvalidManifest;
  Offer rgb888Offer{}, rgb565Offer{};
  if (!profiles["rgb888"].is<JsonObjectConst>() || !profiles["rgb565"].is<JsonObjectConst>() ||
      !parseProfile(profiles["rgb888"].as<JsonObjectConst>(), version, true, rgb888Offer) ||
      !parseProfile(profiles["rgb565"].as<JsonObjectConst>(), version, false, rgb565Offer)) return Status::InvalidManifest;
  output = rgb888 ? rgb888Offer : rgb565Offer;
  if (compareVersion(version, runningVersion) <= 0) return Status::NoUpdate;
  return Status::Available;
}

inline const char* statusText(Status status) {
  switch (status) {
    case Status::Available: return "更新があります";
    case Status::NoUpdate: return "最新版です";
    case Status::RebootRequired: return "再起動が必要です";
    case Status::BootConfirmed: return "起動を確認しました";
    case Status::NoPendingVerification: return "確認待ちの更新はありません";
    case Status::RollbackUnavailable: return "復元できる版がありません";
    case Status::NetworkError: return "更新情報を取得できません";
    case Status::InvalidManifest: return "更新情報を検証できません";
    case Status::UnsupportedTarget: return "この機器用の更新ではありません";
    case Status::InvalidProfile: return "画面構成が一致しません";
    case Status::BootNotReady: return "起動確認後に更新できます";
    case Status::SizeMismatch: return "更新サイズが一致しません";
    case Status::HashMismatch: return "更新ファイルを検証できません";
    case Status::UpdateError: return "更新に失敗しました";
    case Status::Cancelled: return "更新を中止しました";
  }
  return "更新に失敗しました";
}

#if defined(ESP_PLATFORM)
inline constexpr size_t kMaximumUrlLength = 2048;
struct HttpSink {
  void* context = nullptr;
  esp_err_t (*consume)(void*, const uint8_t*, size_t) = nullptr;
  size_t total = 0, limit = 0;
  char location[kMaximumUrlLength]{};
  Status failure = Status::Available;
  bool failed = false;
};

inline esp_err_t httpEvent(esp_http_client_event_t* event) {
  auto* sink = static_cast<HttpSink*>(event->user_data);
  if (!sink || sink->failed) return ESP_FAIL;
  if (event->event_id == HTTP_EVENT_ON_HEADER && event->header_key && event->header_value &&
      !strcasecmp(event->header_key, "Location")) {
    const size_t length = std::strlen(event->header_value);
    if (!length || length >= sizeof(sink->location)) { sink->failed = true; sink->failure = Status::NetworkError; return ESP_FAIL; }
    std::memcpy(sink->location, event->header_value, length + 1);
  } else if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
    if (esp_http_client_get_status_code(event->client) != 200) return ESP_OK;
    const size_t length = static_cast<size_t>(event->data_len);
    if (length > sink->limit - std::min(sink->limit, sink->total)) {
      sink->failed = true; sink->failure = Status::SizeMismatch; return ESP_FAIL;
    }
    if (sink->consume && sink->consume(sink->context,
          reinterpret_cast<const uint8_t*>(event->data), length) != ESP_OK) {
      sink->failed = true; sink->failure = Status::NetworkError; return ESP_FAIL;
    }
    sink->total += length;
  }
  return ESP_OK;
}

inline bool safeHttpsUrl(const char* url) {
  if (!url || std::strlen(url) >= kMaximumUrlLength || std::strncmp(url, "https://", 8) != 0 || std::strchr(url, '#')) return false;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(url); *p; ++p)
    if (*p <= 0x20 || *p == 0x7f) return false;
  const char* authority = url + 8;
  const char* end = std::strpbrk(authority, "/?");
  const size_t length = end ? static_cast<size_t>(end - authority) : std::strlen(authority);
  if (!length || std::memchr(authority, '@', length) || std::memchr(authority, ':', length)) return false;
  const char* host = authority;
  const size_t hostLength = length;
  return (hostLength == std::strlen("github.com") && !strncasecmp(host, "github.com", hostLength)) ||
         (hostLength == std::strlen("release-assets.githubusercontent.com") &&
          !strncasecmp(host, "release-assets.githubusercontent.com", hostLength));
}

inline Status httpsGet(const char* startUrl, size_t limit, esp_err_t (*consume)(void*, const uint8_t*, size_t),
                       void* context, size_t& total, const std::atomic_bool* cancel = nullptr) {
  char url[kMaximumUrlLength]{};
  if (!startUrl || std::strlen(startUrl) >= sizeof(url)) return Status::NetworkError;
  std::strcpy(url, startUrl);
  for (unsigned redirect = 0; redirect <= 3; ++redirect) {
    if (!safeHttpsUrl(url)) return Status::NetworkError;
    HttpSink sink{context, consume, 0, limit, {}, Status::Available, false};
    esp_http_client_config_t config{};
    config.url = url;
#if PIXOVUE_CELLULAR
    auto route=cellular::binding();
    if (!cellular::valid(route.epoch)||!route.allows(cellular::RequestClass::WifiOnly)) return Status::Cancelled;
    config.if_name=&route.iface;
#endif
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = 30000;
    // GitHub release redirects carry ~1 KiB signed request targets and CSP headers
    // can exceed 4 KiB. These buffers exist only for each OTA HTTP hop.
    config.buffer_size = 8192;
    config.buffer_size_tx = 2048;
    config.disable_auto_redirect = true;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.event_handler = httpEvent;
    config.user_data = &sink;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return Status::NetworkError;
    esp_http_client_set_header(client, "Accept-Encoding", "identity");
    esp_http_client_set_header(client, "Accept", "application/json, application/octet-stream");
    const esp_err_t performed = cancel && cancel->load() ? ESP_FAIL : esp_http_client_perform(client);
    const int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
#if PIXOVUE_CELLULAR
    if (!cellular::valid(route.epoch)) return Status::Cancelled;
#endif
    if (cancel && cancel->load()) return Status::Cancelled;
    if (sink.failed) return sink.failure;
    if (performed != ESP_OK) return Status::NetworkError;
    if (status == 200) { total = sink.total; return Status::Available; }
    if ((status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && sink.location[0]) {
      if (redirect == 3 || !safeHttpsUrl(sink.location)) return Status::NetworkError;
      std::strcpy(url, sink.location);
      continue;
    }
    return Status::NetworkError;
  }
  return Status::NetworkError;
}

struct BufferSink { uint8_t* data = nullptr; size_t capacity = 0, used = 0; };
inline esp_err_t bufferData(void* context, const uint8_t* bytes, size_t length) {
  auto* sink = static_cast<BufferSink*>(context);
  if (!sink || !sink->data || length > sink->capacity - std::min(sink->capacity, sink->used)) return ESP_FAIL;
  std::memcpy(sink->data + sink->used, bytes, length);
  sink->used += length;
  return ESP_OK;
}

inline const char* runningVersion() {
  const esp_app_desc_t* description = esp_app_get_description();
  return description ? description->version : "";
}

inline Status readOffer(bool rgb888, Offer& output, const std::atomic_bool* cancel = nullptr) {
  auto* bytes = static_cast<uint8_t*>(heap_caps_malloc(kManifestLimit, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!bytes) return Status::NetworkError;
  BufferSink sink{bytes, kManifestLimit, 0};
  size_t total = 0;
  const Status fetched = httpsGet(kManifestUrl, kManifestLimit, bufferData, &sink, total, cancel);
  const Status parsed = fetched == Status::Available
      ? parseManifest(bytes, total, runningVersion(), rgb888, output) : fetched;
  heap_caps_free(bytes);
  return parsed;
}

inline bool layoutSupported() {
  const esp_partition_t* ota0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  const esp_partition_t* ota1 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, nullptr);
  const esp_partition_t* data = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
  return ota0 && ota1 && data && ota0->address == 0x10000 && ota1->address == 0x800000 &&
      ota0->size > 0 && ota1->size > 0 && ota0->size <= kMaximumImageSize && ota1->size <= kMaximumImageSize &&
      uint64_t(ota0->address) + ota0->size <= 0x1000000 && uint64_t(ota1->address) + ota1->size <= 0x1000000 &&
      data->address == 0xFF0000 && data->size >= 0x2000 && uint64_t(data->address) + data->size <= 0x1000000;
}

inline const esp_partition_t* nextUpdatePartition() {
  if (!layoutSupported()) return nullptr;
  const esp_partition_t* running = esp_ota_get_running_partition();
  const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
  if (!running || !target || target->address == running->address || target->type != ESP_PARTITION_TYPE_APP ||
      (target->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 && target->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1) ||
      target->size > kMaximumImageSize) return nullptr;
  return target;
}

inline bool bootPendingVerification() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state{};
  return running && esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
}
inline bool updateReady() {
  if (!layoutSupported()) return false;
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (!running || (running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 && running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1)) return false;
  esp_ota_img_states_t state{};
  const esp_app_desc_t* description = esp_app_get_description();
  uint32_t version[3]{};
  return description && std::strcmp(description->project_name, "pixovue_d1001") == 0 &&
      parseVersion(description->version, version) && esp_ota_get_state_partition(running, &state) == ESP_OK &&
      state == ESP_OTA_IMG_VALID && nextUpdatePartition() != nullptr;
}

inline bool sameOffer(const Offer& left, const Offer& right) {
  return std::strcmp(left.version, right.version) == 0 && std::strcmp(left.profile, right.profile) == 0 &&
      left.size == right.size && std::memcmp(left.sha256, right.sha256, sizeof(left.sha256)) == 0;
}

inline Status checkRelease(bool rgb888, Offer& output, ProgressCallback callback = nullptr, void* context = nullptr) {
  if (callback) callback({Stage::Checking, 0, 0, Status::Available}, context);
  if (!updateReady()) return Status::BootNotReady;
  const esp_partition_t* partition = nextUpdatePartition();
  if (!partition) return Status::UnsupportedTarget;
  Offer candidate{};
  const Status status = readOffer(rgb888, candidate);
  if (status == Status::NoUpdate) {
    output = candidate;
    if (callback) callback({Stage::Complete, 0, 0, status}, context);
    return status;
  }
  if (status != Status::Available) {
    if (callback) callback({Stage::Failed, 0, 0, status}, context);
    return status;
  }
  if (candidate.size > partition->size) return Status::SizeMismatch;
  output = candidate;
  if (callback) callback({Stage::Complete, 0, candidate.size, Status::Available}, context);
  return Status::Available;
}

struct DownloadSink {
  esp_ota_handle_t handle = 0;
  mbedtls_sha256_context* hash = nullptr;
  ProgressCallback callback = nullptr;
  void* callbackContext = nullptr;
  const std::atomic_bool* cancel = nullptr;
  size_t received = 0;
  uint32_t total = 0;
};
inline esp_err_t writeImage(void* context, const uint8_t* bytes, size_t length) {
  auto* sink = static_cast<DownloadSink*>(context);
  if (!sink || (sink->cancel && sink->cancel->load()) || length > sink->total - std::min<size_t>(sink->total, sink->received)) return ESP_FAIL;
  if (mbedtls_sha256_update(sink->hash, bytes, length) != 0 || esp_ota_write(sink->handle, bytes, length) != ESP_OK) return ESP_FAIL;
  sink->received += length;
  if (sink->callback) sink->callback({Stage::Downloading, static_cast<uint32_t>(sink->received), sink->total,
      Status::Available}, sink->callbackContext);
  return ESP_OK;
}

inline Status install(const Offer& requested, bool rgb888, ProgressCallback callback = nullptr, void* context = nullptr,
                      const std::atomic_bool* cancel = nullptr) {
  if (!updateReady()) return Status::BootNotReady;
  if (cancel && cancel->load()) return Status::Cancelled;
  Offer current{};
  const Status check = readOffer(rgb888, current, cancel);
  if (check != Status::Available) return check;
  if (!sameOffer(requested, current)) return Status::InvalidManifest;
  if (std::strcmp(requested.profile, rgb888 ? "rgb888" : "rgb565") != 0) return Status::InvalidProfile;
  const esp_partition_t* target = nextUpdatePartition();
  if (!target) return Status::UnsupportedTarget;
  if (requested.size > target->size || requested.size > kMaximumImageSize) return Status::SizeMismatch;
  char url[256]{};
  if (!expectedAssetUrl(requested.version, rgb888, url, sizeof(url))) return Status::InvalidManifest;
  esp_ota_handle_t handle = 0;
  if (esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) return Status::UpdateError;
  mbedtls_sha256_context hash;
  mbedtls_sha256_init(&hash);
  if (mbedtls_sha256_starts(&hash, 0) != 0) { mbedtls_sha256_free(&hash); esp_ota_abort(handle); return Status::UpdateError; }
  DownloadSink sink{handle, &hash, callback, context, cancel, 0, requested.size};
  if (callback) callback({Stage::Downloading, 0, requested.size, Status::Available}, context);
  size_t received = 0;
  const Status downloaded = httpsGet(url, requested.size, writeImage, &sink, received, cancel);
  uint8_t digest[32]{};
  const bool hashFinished = mbedtls_sha256_finish(&hash, digest) == 0;
  mbedtls_sha256_free(&hash);
  if (downloaded == Status::Cancelled || (cancel && cancel->load())) { esp_ota_abort(handle); return Status::Cancelled; }
  if (downloaded != Status::Available) { esp_ota_abort(handle); return downloaded; }
  if (received != requested.size || sink.received != requested.size) { esp_ota_abort(handle); return Status::SizeMismatch; }
  if (!hashFinished || std::memcmp(digest, requested.sha256, sizeof(digest)) != 0) { esp_ota_abort(handle); return Status::HashMismatch; }
  if (callback) callback({Stage::Verifying, requested.size, requested.size, Status::Available}, context);
  if (esp_ota_end(handle) != ESP_OK) return Status::UpdateError;
  esp_app_desc_t image{};
  if (esp_ota_get_partition_description(target, &image) != ESP_OK ||
      std::strcmp(image.project_name, "pixovue_d1001") != 0 || std::strcmp(image.version, requested.version) != 0) {
    return Status::UnsupportedTarget;
  }
  if (callback) callback({Stage::Installing, requested.size, requested.size, Status::Available}, context);
  if (esp_ota_set_boot_partition(target) != ESP_OK) return Status::UpdateError;
  if (callback) callback({Stage::Complete, requested.size, requested.size, Status::RebootRequired}, context);
  return Status::RebootRequired;
}

inline Status confirmBoot() {
  if (!bootPendingVerification()) return Status::NoPendingVerification;
  return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK ? Status::BootConfirmed : Status::UpdateError;
}
inline bool previousSlotVersion(char output[32]) {
  if (output) output[0] = '\0';
  if (!output || !layoutSupported()) return false;
  const esp_partition_t* running = esp_ota_get_running_partition();
  const esp_partition_t* previous = esp_ota_get_next_update_partition(nullptr);
  if (!running || !previous || previous->address == running->address) return false;
  esp_ota_img_states_t state{};
  esp_app_desc_t description{};
  uint32_t parts[3]{};
  if (esp_ota_get_state_partition(previous, &state) != ESP_OK || state != ESP_OTA_IMG_VALID ||
      esp_ota_get_partition_description(previous, &description) != ESP_OK ||
      std::strcmp(description.project_name, "pixovue_d1001") != 0 || !parseVersion(description.version, parts)) return false;
  const size_t length = std::strlen(description.version);
  if (length >= 32) return false;
  std::memcpy(output, description.version, length + 1);
  return true;
}
inline Status selectPreviousForRollback() {
  char version[32]{};
  if (!previousSlotVersion(version)) return Status::RollbackUnavailable;
  const esp_partition_t* previous = esp_ota_get_next_update_partition(nullptr);
  if (!previous) return Status::RollbackUnavailable;
  return esp_ota_set_boot_partition(previous) == ESP_OK ? Status::RebootRequired : Status::UpdateError;
}
#else
inline Status checkRelease(bool, Offer&, ProgressCallback = nullptr, void* = nullptr) { return Status::UnsupportedTarget; }
inline Status install(const Offer&, bool, ProgressCallback = nullptr, void* = nullptr, const std::atomic_bool* = nullptr) { return Status::UnsupportedTarget; }
inline bool bootPendingVerification() { return false; }
inline bool updateReady() { return false; }
inline Status confirmBoot() { return Status::NoPendingVerification; }
inline bool previousSlotVersion(char output[32]) { if (output) output[0] = '\0'; return false; }
inline Status selectPreviousForRollback() { return Status::RollbackUnavailable; }
#endif

}  // namespace pixovue::ota
