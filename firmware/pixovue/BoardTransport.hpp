#pragma once

#include "FirmwareVersion.hpp"
#include "D1001Progress.hpp"

#include "ConfigStore.hpp"
#if PIXOVUE_CELLULAR
#include "CellularRoute.hpp"
#include "CellularProbe.hpp"
#endif
#include "JourneyMapPng.hpp"

#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_timer.h>
#include <strings.h>
#include <array>
#include <atomic>

#if __has_include("TrustAnchor.local.hpp")
#include "TrustAnchor.local.hpp"
#endif

namespace miruba {

enum class FetchError { None, Network, TLS, Timeout, Protocol, Deferred };

using EntityTag = std::array<char, 67>;
struct ConditionalFetch {
  const EntityTag* previous = nullptr;
  EntityTag* received = nullptr;
};

struct FetchResult {
  FetchError error = FetchError::Network;
  int status = 0;
  size_t length = 0;
  uint32_t retryAfter = 0;
};

namespace transport {

inline std::atomic<unsigned> activeApiRequests{0};
struct ApiRequestScope {
  ApiRequestScope(){++activeApiRequests;}
  ~ApiRequestScope(){--activeApiRequests;}
};

enum class ContentMode : uint8_t { Json, HomeJson, Png, TrafficJson, JourneyMapPng, InfraLogoPng, GalleryJpeg };
constexpr size_t maxTrafficBodyBytes = 4u * 1024u * 1024u;
constexpr size_t maxGalleryImageBytes = 512u * 1024u;
inline bool validGalleryJpeg(const uint8_t* bytes,size_t length) {
  return bytes&&length>=4&&length<=maxGalleryImageBytes&&bytes[0]==0xff&&bytes[1]==0xd8&&
         bytes[length-2]==0xff&&bytes[length-1]==0xd9;
}

struct Transfer {
  uint8_t* buffer;
  size_t capacity;
  size_t length = 0;
  size_t declared = 0;
  uint32_t retryAfter = 0;
  bool lengthPresent = false;
  bool retryPresent = false;
  bool json = false;
  bool png = false;
  bool jpeg = false;
  ContentMode contentMode = ContentMode::Json;
  char observedAt[21]{};
  EntityTag entityTag{};
  bool readEntityTag = false;
  bool entityTagPresent = false;
  bool connected = false;
  bool invalid = false;
};

inline bool validEntityTag(const char* text) {
  if(!text||std::strlen(text)!=66||text[0]!='"'||text[65]!='"')return false;
  for(size_t i=1;i<65;++i){
    const char ch=text[i];
    if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')))return false;
  }
  return true;
}

inline bool decimal(const char* text, size_t limit, size_t& value) {
  value = 0;
  if (!text || *text == '\0') return false;
  for (; *text; ++text) {
    if (*text < '0' || *text > '9') return false;
    const unsigned digit = static_cast<unsigned>(*text - '0');
    if (digit > limit || value > (limit - digit) / 10) return false;
    value = value * 10 + digit;
  }
  return true;
}

inline void header(Transfer& transfer, const char* name, const char* value) {
  if (!name || !value) return;
  if (strcasecmp(name, "Content-Length") == 0) {
    if (transfer.lengthPresent || !decimal(value, transfer.capacity, transfer.declared)) {
      transfer.invalid = true;
    }
    transfer.lengthPresent = true;
  } else if (strcasecmp(name, "Transfer-Encoding") == 0 ||
             (strcasecmp(name, "Content-Encoding") == 0 && strcasecmp(value, "identity") != 0)) {
    transfer.invalid = true;
  } else if (strcasecmp(name, "Content-Type") == 0) {
    constexpr size_t jsonLength = sizeof("application/json") - 1;
    transfer.json = strncasecmp(value, "application/json", jsonLength) == 0 &&
                    (value[jsonLength] == '\0' || value[jsonLength] == ';');
    constexpr size_t pngLength = sizeof("image/png") - 1;
    transfer.png = strncasecmp(value, "image/png", pngLength) == 0 &&
                   (value[pngLength] == '\0' || value[pngLength] == ';');
    constexpr size_t jpegLength = sizeof("image/jpeg") - 1;
    transfer.jpeg = strncasecmp(value, "image/jpeg", jpegLength) == 0 &&
                    (value[jpegLength] == '\0' || value[jpegLength] == ';');
  } else if ((transfer.contentMode == ContentMode::Png || transfer.contentMode == ContentMode::JourneyMapPng) &&
             strcasecmp(name, "X-JMA-Observed-At") == 0 && transfer.contentMode == ContentMode::Png) {
    if (std::strlen(value) == 20 && value[4] == '-' && value[7] == '-' && value[10] == 'T' &&
        value[13] == ':' && value[16] == ':' && value[19] == 'Z')
      std::strncpy(transfer.observedAt, value, sizeof(transfer.observedAt) - 1);
    else transfer.invalid = true;
  } else if (transfer.readEntityTag && strcasecmp(name, "ETag") == 0) {
    if(transfer.entityTagPresent||!validEntityTag(value))transfer.entityTag.fill('\0');
    else std::memcpy(transfer.entityTag.data(),value,transfer.entityTag.size());
    transfer.entityTagPresent=true;
  } else if (strcasecmp(name, "Retry-After") == 0) {
    size_t seconds;
    transfer.retryAfter = !transfer.retryPresent && decimal(value, 86400, seconds)
                            ? static_cast<uint32_t>(seconds) : 0;
    transfer.retryPresent = true;
  }
}

inline bool galleryBadQueryBody(const char* path, const uint8_t* body, size_t length) {
  constexpr char route[] = "/v2/pixovue/scenes/gallery?";
  constexpr char error[] = R"({"error":"bad_query"})";
  return path && std::strncmp(path, route, sizeof(route) - 1) == 0 && body &&
      length == sizeof(error) - 1 && std::memcmp(body, error, sizeof(error) - 1) == 0;
}

inline esp_err_t receive(esp_http_client_event_t* event) {
  auto& transfer = *static_cast<Transfer*>(event->user_data);
  switch (event->event_id) {
    case HTTP_EVENT_ON_CONNECTED:
      PX_DIAG(pixovue::wdt::httpProgress(2,46));
      transfer.connected = true;
      break;
    case HTTP_EVENT_ON_HEADER:
      PX_DIAG(pixovue::wdt::httpProgress(3,47));
      header(transfer, event->header_key, event->header_value);
      break;
    case HTTP_EVENT_ON_DATA:
      PX_DIAG(pixovue::wdt::httpProgress(4,48));
      if (esp_http_client_get_status_code(event->client) != 200 &&
          !(transfer.contentMode == ContentMode::HomeJson &&
            (esp_http_client_get_status_code(event->client) == 400 || esp_http_client_get_status_code(event->client) == 404 || esp_http_client_get_status_code(event->client) == 503) &&
            transfer.lengthPresent && transfer.declared <= 64)) break;
      if (event->data_len == 0) break;
      if (transfer.invalid || !transfer.lengthPresent || event->data_len < 0 ||
          static_cast<size_t>(event->data_len) > transfer.declared - transfer.length) {
        transfer.invalid = true;
        return ESP_FAIL;
      }
      std::memcpy(transfer.buffer + transfer.length, event->data, event->data_len);
      transfer.length += static_cast<size_t>(event->data_len);
      break;
    default:
      break;
  }
  return ESP_OK;
}

} // namespace transport

inline FetchResult fetchApi(const DeviceConfig& config, const char* path, esp_http_client_method_t method,
                            uint8_t* buffer, size_t capacity, int timeoutMs = 5000,
                            transport::ContentMode contentMode = transport::ContentMode::Json,
                            char* observedAt = nullptr,const std::atomic<bool>* cancelled = nullptr,
                            ConditionalFetch conditional = {}, uint32_t galleryAddress = 0) {
#if !PIXOVUE_CELLULAR
  (void)galleryAddress;
#endif
  if(conditional.received)conditional.received->fill('\0');
  const auto* previous=conditional.previous&&conditional.previous->front()?conditional.previous:nullptr;
  if(previous&&(!conditional.received||method!=HTTP_METHOD_GET||
    previous->back()||!transport::validEntityTag(previous->data())))return {FetchError::Protocol,0,0,0};
  const size_t maxCapacity = contentMode == transport::ContentMode::GalleryJpeg ? transport::maxGalleryImageBytes :
                             (contentMode == transport::ContentMode::Png || contentMode == transport::ContentMode::JourneyMapPng || contentMode == transport::ContentMode::InfraLogoPng)
                               ? transport::maxJourneyMapBytes :
                             contentMode == transport::ContentMode::TrafficJson ? transport::maxTrafficBodyBytes : 32768u;
  if (!buffer || capacity == 0 || capacity > maxCapacity ||
      std::strncmp(config.origin, "https://", 8) != 0 || !path || path[0] != '/' ||
      std::strlen(path) > 256) {
    return {FetchError::Protocol, 0, 0, 0};
  }

  char url[sizeof(config.origin) + 258];
  snprintf(url, sizeof url, "%s%s", config.origin, path);
#if PIXOVUE_CELLULAR
  namespace cell=pixovue::cellular;
  auto route=cell::binding();
  const auto request=cell::classifyRequest(path);
  if (!cell::valid(route.epoch)||!route.allows(request)) return {FetchError::Deferred};
  const bool isLte=route.link.route==cell::Route::Lte;
  cell::ProbeTarget server{};
  char ip[INET_ADDRSTRLEN]{}, authority[170]{};
  if (isLte) {
    if (!cell::makeProbeTarget(config.origin,server)) return {FetchError::Deferred};
    if (request==cell::RequestClass::Gallery) {
      // Gallery resolved the configured host before taking the HTTP lease.
      // Never fall back to the blocking system resolver under that lease.
      const struct in_addr address{htonl(galleryAddress)};
      if (!cell::lteAllowsIpv4(galleryAddress) ||
          !inet_ntop(AF_INET,&address,ip,sizeof ip)) return {FetchError::Deferred};
    } else if (!cell::publicAddress(config.origin,ip)) return {};
    if (!cell::valid(route.epoch)) return {FetchError::Deferred};
    snprintf(url,sizeof(url),"https://%s:%u%s",ip,unsigned(server.port),path);
    if (server.port==443) snprintf(authority,sizeof(authority),"%s",server.host);
    else snprintf(authority,sizeof(authority),"%s:%u",server.host,unsigned(server.port));
  }
#endif
  transport::Transfer transfer{buffer, capacity};
  transfer.contentMode = contentMode;
  transfer.readEntityTag = conditional.received != nullptr;
  esp_http_client_config_t options{};
  options.url = url;
#if PIXOVUE_CELLULAR
  options.if_name=&route.iface;
  if (isLte) {
    options.addr_type=HTTP_ADDR_TYPE_INET;
    options.common_name=server.host;
  }
#endif
  options.method = method;
  options.transport_type = HTTP_TRANSPORT_OVER_SSL;
  options.timeout_ms = timeoutMs;
  options.disable_auto_redirect = true;
  options.max_authorization_retries = -1;
  options.event_handler = transport::receive;
  options.user_data = &transfer;
  options.is_async = true;
#ifdef MIRUBA_LOCAL_TRUST_ANCHOR
  options.cert_pem = MirubaTestRootCA;
#else
  options.crt_bundle_attach = esp_crt_bundle_attach;
#endif

  transport::ApiRequestScope requestScope;
  auto client = esp_http_client_init(&options);
  if (!client) return {};

  char authorization[7 + sizeof config.token];
  snprintf(authorization, sizeof authorization, "Bearer %s", config.token);
  const bool headersSet =
#if PIXOVUE_CELLULAR
                          (!isLte || esp_http_client_set_header(client, "Host", authority)==ESP_OK) &&
#endif
                          esp_http_client_set_header(client, "Authorization", authorization) == ESP_OK &&
                          esp_http_client_set_header(client, "Accept-Encoding", "identity") == ESP_OK &&
                          esp_http_client_set_header(client, "Accept",
                              contentMode == transport::ContentMode::GalleryJpeg ? "image/jpeg" :
                              (contentMode == transport::ContentMode::Png || contentMode == transport::ContentMode::JourneyMapPng || contentMode == transport::ContentMode::InfraLogoPng)
                                ? "image/png" : "application/json") == ESP_OK &&
                          esp_http_client_set_header(client, "X-Tab5-Firmware", firmwareVersion) == ESP_OK &&
                          (!previous||esp_http_client_set_header(client,"If-None-Match",previous->data())==ESP_OK);
  volatile char* sensitive = authorization;
  for (size_t i = 0; i < sizeof authorization; ++i) sensitive[i] = '\0';

  FetchResult result;
  if (headersSet) {
    const int64_t started = esp_timer_get_time();
    PX_DIAG(pixovue::wdt::httpProgress(1,45));
    const int64_t connectedDeadline = timeoutMs > 12000 ? int64_t(timeoutMs) * 1000 : 12000000;
    esp_err_t code;
    bool canceled=false;
    do {
      if(cancelled&&cancelled->load()){canceled=true;break;}
#if PIXOVUE_CELLULAR
      if(!cell::valid(route.epoch) ||
         (isLte && request==cell::RequestClass::Gallery && !cell::can(request))){
        canceled=true;break;
      }
#endif
      { PX_TIME(HttpPerform); code = esp_http_client_perform(client); }
      if (esp_timer_get_time() - started >= (transfer.connected ? connectedDeadline : 5000000)) {
        result.error = FetchError::Timeout;
        break;
      }
      if ((code != ESP_ERR_HTTP_EAGAIN && code != ESP_ERR_HTTP_CONNECTING) ||
          transfer.invalid) break;
      delay(10);
    } while (true);
    if(canceled){
      PX_DIAG(++pixovue::wdt::cancellations; pixovue::wdt::httpProgress(5,49));
      PX_TIME(HttpCleanup); esp_http_client_cleanup(client);return {};
    }
    if (code == ESP_ERR_HTTP_WRITE_DATA
#ifdef ESP_ERR_HTTP_READ_TIMEOUT
        || code == ESP_ERR_HTTP_READ_TIMEOUT
#endif
    ) {
      result.error = FetchError::Timeout;
    }

    result.status = esp_http_client_get_status_code(client);
    result.retryAfter = transfer.retryAfter;
    if(result.status==304&&conditional.received){
      if(previous&&!transfer.invalid&&code==ESP_OK&&result.error!=FetchError::Timeout&&
         transfer.entityTag==*previous){
        *conditional.received=transfer.entityTag;
        result.error=FetchError::None;
      }else result.error=FetchError::Protocol;
    } else if (result.status >= 300 && result.status < 400) {
      result.error = FetchError::TLS;
    } else if (result.status == 200 && (transfer.invalid ||
               (contentMode == transport::ContentMode::GalleryJpeg ? !transfer.jpeg :
               ((contentMode == transport::ContentMode::Png || contentMode == transport::ContentMode::JourneyMapPng || contentMode == transport::ContentMode::InfraLogoPng)
                  ? !transfer.png : !transfer.json)))) {
      result.error = FetchError::Protocol;
    } else if (result.status >= 400 && result.status < 600) {
      if (contentMode == transport::ContentMode::HomeJson && (result.status == 404 || result.status == 503) &&
          result.error != FetchError::Timeout && code == ESP_OK && !transfer.invalid &&
          transfer.json && transfer.lengthPresent && transfer.length == transfer.declared &&
          esp_http_client_is_complete_data_received(client)) result.length = transfer.length;
      if (contentMode == transport::ContentMode::HomeJson && result.status == 400 &&
          result.error != FetchError::Timeout && code == ESP_OK && !transfer.invalid && transfer.json &&
          transfer.lengthPresent && transfer.length == transfer.declared &&
          esp_http_client_is_complete_data_received(client) &&
          transport::galleryBadQueryBody(path, buffer, transfer.length)) result.length = transfer.length;
      result.error = FetchError::None;
    } else if (result.error != FetchError::Timeout && code == ESP_OK) {
      if (result.status == 200 && (contentMode == transport::ContentMode::GalleryJpeg ? transfer.jpeg :
                                  ((contentMode == transport::ContentMode::Png || contentMode == transport::ContentMode::JourneyMapPng || contentMode == transport::ContentMode::InfraLogoPng)
                                    ? transfer.png : transfer.json)) &&
          (contentMode != transport::ContentMode::Png || transfer.observedAt[0]) && transfer.lengthPresent &&
          transfer.declared != 0 && transfer.length == transfer.declared &&
          esp_http_client_is_complete_data_received(client) &&
          (contentMode != transport::ContentMode::JourneyMapPng || transport::validJourneyMapPng(buffer, transfer.length)) &&
          (contentMode != transport::ContentMode::GalleryJpeg || transport::validGalleryJpeg(buffer, transfer.length))) {
        result.error = FetchError::None;
        result.length = transfer.length;
        if (observedAt) std::strncpy(observedAt, transfer.observedAt, 21);
        if (conditional.received) *conditional.received=transfer.entityTag;
      } else {
        result.error = FetchError::Protocol;
      }
    } else if (result.error != FetchError::Timeout) {
      int tlsCode = 0;
      int tlsFlags = 0;
      esp_http_client_get_and_clear_last_tls_error(client, &tlsCode, &tlsFlags);
      if (tlsCode != 0 || tlsFlags != 0) result.error = FetchError::TLS;
    }
  }
  PX_DIAG(pixovue::wdt::httpProgress(5,49));
  { PX_TIME(HttpCleanup); esp_http_client_cleanup(client); }
  return result;
}

inline FetchResult fetchBoard(const DeviceConfig& config, uint8_t* buffer, size_t capacity) {
  return fetchApi(config, "/v1/board", HTTP_METHOD_GET, buffer, capacity);
}

} // namespace miruba
