#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>

#if defined(PIXOVUE_DIAGNOSTIC_UPLOAD) && defined(ESP_PLATFORM)
#include "BoardTransport.hpp"
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_timer.h>
#include <atomic>
#endif

namespace d1001::crash_upload {

constexpr char endpointPath[] = "/v1/pixovue/diagnostics/crashes";
constexpr size_t maxRequestBytes = 4096;
constexpr size_t maxResponseBytes = 128;
constexpr uint32_t initialBackoffSeconds = 30;
constexpr uint32_t maxBackoffSeconds = 6 * 60 * 60;

enum class Result : uint8_t { Acked, Retry, AuthBlocked, Rejected, Preempted, Disabled };
struct Attempt {
  Result result = Result::Retry;
  int status = 0;
  uint32_t retryAfterSeconds = 0;
};

inline bool validRecordId(const char* value) {
  if (!value || std::strlen(value) != 34 || value[16] != '-' || value[25] != '-') return false;
  for (size_t i = 0; i < 34; ++i) {
    if (i == 16 || i == 25) continue;
    if (!((value[i] >= '0' && value[i] <= '9') || (value[i] >= 'a' && value[i] <= 'f'))) return false;
  }
  return true;
}

inline bool ackMatches(const uint8_t* bytes, size_t length, const char* expectedRecordId) {
  if (!bytes || !length || length > maxResponseBytes || !validRecordId(expectedRecordId) ||
      std::memchr(bytes, '\0', length)) return false;
  JsonDocument document;
  if (deserializeJson(document, bytes, length, DeserializationOption::NestingLimit(1))) return false;
  const JsonObjectConst object = document.as<JsonObjectConst>();
  if (object.size() != 1 || !object["record_id"].is<JsonString>()) return false;
  const JsonString id = object["record_id"].as<JsonString>();
  return id.size() == 34 && std::memcmp(id.c_str(), expectedRecordId, 34) == 0;
}

inline Result classify(int status, bool transportComplete, bool ackValid) {
  if (status == 200) return transportComplete && ackValid ? Result::Acked : Result::Rejected;
  if (status == 401 || status == 403) return Result::AuthBlocked;
  if (status == 0 || status == 429 || (status >= 500 && status <= 599)) return Result::Retry;
  return Result::Rejected;
}

inline bool completeAckPayload(bool transportOk, bool jsonContentType, bool lengthPresent,
                               size_t declaredLength, size_t receivedLength, bool completeData) {
  return transportOk && jsonContentType && lengthPresent && declaredLength > 0 &&
      receivedLength == declaredLength && completeData;
}

inline uint32_t retryDelaySeconds(uint8_t failures, uint32_t retryAfterSeconds, uint32_t entropy) {
  const unsigned exponent = std::min<unsigned>(failures, 10);
  const uint32_t base = std::min<uint32_t>(initialBackoffSeconds << exponent, maxBackoffSeconds);
  const uint32_t jitterRoom = base / 5;
  const uint32_t jitter = jitterRoom ? entropy % (jitterRoom + 1) : 0;
  return std::max<uint32_t>(std::min<uint32_t>(maxBackoffSeconds, base + jitter), retryAfterSeconds);
}

inline bool due(uint32_t nowMs, uint32_t nextAttemptMs) {
  return static_cast<int32_t>(nowMs - nextAttemptMs) >= 0;
}

#if defined(PIXOVUE_DIAGNOSTIC_UPLOAD) && defined(ESP_PLATFORM)

inline Attempt post(const miruba::DeviceConfig& config, const char* recordJson, size_t recordBytes,
                    const char* expectedRecordId, const std::atomic<bool>* cancelled = nullptr,
                    int timeoutMs = 7000) {
  if (!miruba::ConfigStore::validEndpoint(config)) return {Result::Disabled, 0, 0};
  if (!recordJson || recordBytes == 0 || recordBytes > maxRequestBytes || !validRecordId(expectedRecordId))
    return {Result::Rejected, 0, 0};
  if (cancelled && cancelled->load()) return {Result::Preempted, 0, 0};

  uint8_t response[maxResponseBytes]{};
  miruba::transport::Transfer transfer{response, sizeof response};
  transfer.contentMode = miruba::transport::ContentMode::Json;
  char url[sizeof(config.origin) + sizeof(endpointPath) + 1]{};
  const int urlLength = std::snprintf(url, sizeof url, "%s%s", config.origin, endpointPath);
  if (urlLength <= 0 || static_cast<size_t>(urlLength) >= sizeof url) return {Result::Disabled, 0, 0};

  esp_http_client_config_t options{};
  options.url = url;
  options.method = HTTP_METHOD_POST;
  options.transport_type = HTTP_TRANSPORT_OVER_SSL;
  options.timeout_ms = std::clamp(timeoutMs, 1000, 10000);
  options.disable_auto_redirect = true;
  options.max_authorization_retries = -1;
  options.event_handler = miruba::transport::receive;
  options.user_data = &transfer;
  options.is_async = true;
#ifdef MIRUBA_LOCAL_TRUST_ANCHOR
  options.cert_pem = MirubaTestRootCA;
#else
  options.crt_bundle_attach = esp_crt_bundle_attach;
#endif

  miruba::transport::ApiRequestScope requestScope;
  esp_http_client_handle_t client = esp_http_client_init(&options);
  if (!client) return {Result::Retry, 0, 0};

  char authorization[7 + sizeof config.token]{};
  std::snprintf(authorization, sizeof authorization, "Bearer %s", config.token);
  const bool headersSet =
      esp_http_client_set_header(client, "Authorization", authorization) == ESP_OK &&
      esp_http_client_set_header(client, "Content-Type", "application/json") == ESP_OK &&
      esp_http_client_set_header(client, "Accept", "application/json") == ESP_OK &&
      esp_http_client_set_header(client, "Accept-Encoding", "identity") == ESP_OK &&
      esp_http_client_set_header(client, "X-Tab5-Firmware", miruba::firmwareVersion) == ESP_OK &&
      esp_http_client_set_post_field(client, recordJson, static_cast<int>(recordBytes)) == ESP_OK;
  volatile char* sensitive = authorization;
  for (size_t i = 0; i < sizeof authorization; ++i) sensitive[i] = '\0';
  if (!headersSet) { esp_http_client_cleanup(client); return {Result::Retry, 0, 0}; }

  const int64_t started = esp_timer_get_time();
  const uint32_t timeout = static_cast<uint32_t>(std::clamp(timeoutMs, 1000, 10000));
  esp_err_t code = ESP_OK;
  bool preempted = false;
  for (;;) {
    if (cancelled && cancelled->load()) { preempted = true; break; }
    code = esp_http_client_perform(client);
    if (code != ESP_ERR_HTTP_EAGAIN && code != ESP_ERR_HTTP_CONNECTING) break;
    if (esp_timer_get_time() - started >= int64_t(timeout) * 1000) break;
    delay(10);
  }
  if (preempted) {
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return {Result::Preempted, 0, 0};
  }

  const int status = code == ESP_OK ? esp_http_client_get_status_code(client) : 0;
  const bool complete = !transfer.invalid && completeAckPayload(code == ESP_OK, transfer.json,
      transfer.lengthPresent, transfer.declared, transfer.length,
      esp_http_client_is_complete_data_received(client));
  const bool ackValid = status == 200 && complete &&
      ackMatches(response, transfer.length, expectedRecordId);
  const Attempt result{classify(status, complete, ackValid), status, transfer.retryAfter};
  esp_http_client_cleanup(client);
  return result;
}

#endif
} // namespace d1001::crash_upload
