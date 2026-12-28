#pragma once

#include "CellularDns.hpp"

#include <cstring>
#include <esp_crt_bundle.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_tls.h>
#include <lwip/inet.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <unistd.h>

namespace pixovue::cellular {

struct ProbeTarget {
  char host[161]{};
  uint16_t port = 443;
};

struct ProbeJob {
  ProbeTicket ticket{};
  struct ifreq iface{};
  uint32_t dns = 0, backup = 0;  // Network byte order, same interface.
  ProbeTarget targets[2]{};
  bool trusted = false;
};

struct ProbeAnswer {
  ProbeTicket ticket{};
  ProbeResult result = ProbeResult::ServiceError;
  bool bound = false;
  bool independent = false;
};

inline bool makeProbeTarget(const char* origin, ProbeTarget& target) {
  target = {};
  if (!origin) return false;
  const size_t length = strnlen(origin, 268);
  if (length == 268 || !lteAllowsOrigin(std::string_view(origin, length))) return false;
  auto authority = std::string_view(origin, length).substr(8);
  if (authority.back() == '/') authority.remove_suffix(1);
  const auto colon = authority.find(':');
  const auto host = authority.substr(0, colon);
  if (host.size() >= sizeof target.host) return false;
  for (size_t i = 0; i < host.size(); ++i) target.host[i] = detail::lower(host[i]);
  if (colon != std::string_view::npos) {
    unsigned port = 0;
    for (const char ch : authority.substr(colon + 1)) port = port * 10 + unsigned(ch - '0');
    target.port = static_cast<uint16_t>(port);
  }
  return true;
}

// The configured origin can only resolve to public IPv4 addresses. Call this
// while the intended route owns DNS and before dispatching an authenticated request.
inline bool publicAddress(const char* origin, char* numericHost = nullptr) {
  if (numericHost) numericHost[0] = '\0';
  ProbeTarget target;
  if (!makeProbeTarget(origin, target)) return false;
  struct addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo* results = nullptr;
  if (getaddrinfo(target.host, nullptr, &hints, &results) != 0 || !results) return false;
  bool valid = true;
  for (const struct addrinfo* entry = results; entry; entry = entry->ai_next) {
    if (entry->ai_family != AF_INET || !entry->ai_addr || entry->ai_addrlen < sizeof(struct sockaddr_in) ||
        !lteAllowsIpv4(ntohl(reinterpret_cast<const struct sockaddr_in*>(entry->ai_addr)->sin_addr.s_addr))) {
      valid = false;
      break;
    }
  }
  if (valid && numericHost) {
    const auto* first = reinterpret_cast<const struct sockaddr_in*>(results->ai_addr);
    valid = inet_ntop(AF_INET, &first->sin_addr, numericHost, INET_ADDRSTRLEN) != nullptr;
  }
  freeaddrinfo(results);
  return valid;
}

namespace probe {

struct Attempt {
  ProbeResult result = ProbeResult::ServiceError;
  bool bound = false;
  uint32_t address = 0;
};

inline bool networkFailure(ProbeResult result) {
  return result == ProbeResult::DnsFailure || result == ProbeResult::TcpFailure ||
      result == ProbeResult::CaptivePortal;
}

inline dns::Result resolveOn(const ProbeJob& job, const ProbeTarget& target, bool& bound, uint32_t server) {
  const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) return {};
  const struct timeval timeout {0, 800000};
  bound = setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, &job.iface, sizeof job.iface) == 0;
  if (!bound || setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) != 0 ||
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) != 0) {
    close(fd);
    bound = false;
    return {};
  }
  uint8_t buffer[dns::maxPacket + 1];
  const auto id = static_cast<uint16_t>(esp_random());
  const size_t used = dns::makeQuery(target.host, id, buffer, sizeof buffer);
  struct sockaddr_in resolver{};
  resolver.sin_family = AF_INET;
  resolver.sin_port = htons(53);
  resolver.sin_addr.s_addr = server;
  int received = -1;
  if (used && connect(fd, reinterpret_cast<const struct sockaddr*>(&resolver), sizeof resolver) == 0 &&
      send(fd, buffer, used, 0) == static_cast<int>(used)) {
    // A connected UDP socket only accepts responses from the chosen resolver.
    received = recv(fd, buffer, sizeof buffer, 0);
  }
  close(fd);
  return received > 0 ? dns::parseAnswer(buffer, static_cast<size_t>(received), id, target.host) : dns::Result{};
}

inline Attempt attempt(const ProbeJob& job, const ProbeTarget& target, int64_t deadline) {
  Attempt result;
  if (!target.host[0] || strnlen(target.host, sizeof target.host) == sizeof target.host || !target.port ||
      esp_timer_get_time() >= deadline) return result;
  auto resolved = resolveOn(job, target, result.bound, job.dns);
  if (result.bound && resolved.status == dns::Status::Invalid && job.backup && job.backup != job.dns &&
      deadline - esp_timer_get_time() > 1700000)
    resolved = resolveOn(job, target, result.bound, job.backup);
  if (!result.bound) return result;
  if (resolved.status == dns::Status::PrivateAddress) {
    result.result = ProbeResult::CaptivePortal;
    return result;
  }
  if (resolved.status != dns::Status::Address) {
    result.result = ProbeResult::DnsFailure;
    return result;
  }
  result.address = resolved.address;
  if (!job.trusted) {
    // A DNS-only success is never sufficient for route verification.
    result.bound = false;
    return result;
  }

  const int64_t remainingMs = (deadline - esp_timer_get_time()) / 1000;
  if (remainingMs <= 0) {
    result.bound = false;
    return result;
  }
  struct in_addr address{htonl(resolved.address)};
  char numeric[INET_ADDRSTRLEN]{};
  if (!inet_ntop(AF_INET, &address, numeric, sizeof numeric)) {
    result.bound = false;
    return result;
  }
  esp_tls_t* tls = esp_tls_init();
  if (!tls) {
    result.bound = false;
    return result;
  }
  struct ifreq iface = job.iface;
  esp_tls_cfg_t config{};
  config.if_name = &iface;
  config.addr_family = ESP_TLS_AF_INET;
  config.common_name = target.host;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  const bool lteProbe = job.ticket.route == Route::Lte;
  const int connectTimeoutMs = lteProbe ? 2600 : 2100;
  const int maxConnectAttempts = lteProbe ? 2 : 1;
  config.timeout_ms = static_cast<int>(std::min<int64_t>(connectTimeoutMs, remainingMs));
  config.non_block = true;
  // A numeric destination avoids a second DNS lookup. common_name supplies
  // the original hostname for TLS verification and SNI. Send no HTTP data.
  // One transient SYN/TCP timeout is common on a newly established PPP link.
  // Retry the same resolved public address once while preserving the original
  // hostname for SNI and certificate validation. Never treat DNS alone as proof.
  for (int attempt = 0; attempt < maxConnectAttempts; ++attempt) {
    const int64_t leftMs = (deadline - esp_timer_get_time()) / 1000;
    if (leftMs <= 0) break;
    config.timeout_ms = static_cast<int>(std::min<int64_t>(connectTimeoutMs, leftMs));
    const int status = esp_tls_conn_new_sync(numeric, std::strlen(numeric), target.port, &config, tls);
    if (status == 1) {
      result.result = ProbeResult::Success;
      break;
    }
    esp_tls_error_handle_t error = nullptr;
    esp_err_t code = ESP_OK;
    int certificateFlags = 0;
    if (esp_tls_get_error_handle(tls, &error) == ESP_OK && error)
      code = esp_tls_get_and_clear_last_error(error, nullptr, &certificateFlags);
    if (code == ESP_ERR_ESP_TLS_SOCKET_SETOPT_FAILED || code == ESP_ERR_ESP_TLS_CANNOT_CREATE_SOCKET) {
      result.bound = false;
    } else if (status == 0 || code == ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT || code == ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST) {
      result.result = ProbeResult::TcpFailure;
    } else {
      result.result = ProbeResult::TlsError;
    }
    if (!result.bound || result.result != ProbeResult::TcpFailure || attempt != 0 ||
        deadline - esp_timer_get_time() < 350000) break;
    // esp_tls_conn_new_sync may leave a partially initialized socket behind.
    // Reset it before the one retry on this same validated address.
    esp_tls_conn_destroy(tls);
    tls = esp_tls_init();
    if (!tls) { result.bound = false; break; }
  }
  esp_tls_conn_destroy(tls);
  return result;
}

} // namespace probe

inline ProbeAnswer runProbe(const ProbeJob& job) {
  ProbeAnswer answer;
  answer.ticket = job.ticket;
  if (!job.ticket || !job.dns || !job.iface.ifr_name[0] ||
      strnlen(job.iface.ifr_name, sizeof job.iface.ifr_name) == sizeof job.iface.ifr_name) return answer;
  // Preserve the existing Wi-Fi diagnostic budget. LTE receives enough time
  // for one TCP retry and a fully bound alternate service host while staying
  // below the policy's 10s stale-probe window.
  const int64_t deadline = esp_timer_get_time() +
      (job.ticket.route == Route::Lte ? 9200000 : 7700000);
  const auto primary = probe::attempt(job, job.targets[0], deadline);
  answer.result = primary.result;
  answer.bound = primary.bound;
  if (job.ticket.route == Route::Lte && primary.bound &&
      probe::networkFailure(primary.result) && job.targets[1].host[0] &&
      std::strncmp(job.targets[0].host, job.targets[1].host, sizeof job.targets[0].host) != 0 &&
      deadline - esp_timer_get_time() > 1700000) {
    // LTE can use the separately configured API host when the ambient host is
    // transiently unreachable. Each host is DNS-resolved on the bound PPP
    // interface and must complete a verified TLS handshake to count as proof.
    const auto secondary = probe::attempt(job, job.targets[1], deadline);
    if (secondary.bound && secondary.result == ProbeResult::Success)
      answer.result = ProbeResult::Success;
    return answer;
  }
  if (!primary.bound || !probe::networkFailure(primary.result) ||
      job.ticket.route != Route::Wifi || job.ticket.kind == ProbeKind::Recover ||
      !job.targets[1].host[0] || std::strncmp(job.targets[0].host, job.targets[1].host, sizeof job.targets[0].host) == 0)
    return answer;

  // Leave enough time for another bounded UDP DNS attempt.
  if (deadline - esp_timer_get_time() <= 1700000) return answer;
  const auto secondary = probe::attempt(job, job.targets[1], deadline);
  if (!secondary.bound) return answer;
  if (secondary.result == ProbeResult::Success || secondary.result == ProbeResult::TlsError) {
    answer.result = ProbeResult::ServiceError;
    return answer;
  }
  answer.independent = probe::networkFailure(secondary.result) &&
      (!primary.address || !secondary.address || primary.address != secondary.address);
  return answer;
}

} // namespace pixovue::cellular
