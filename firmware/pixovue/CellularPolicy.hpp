#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

#include "CellularSettings.hpp"

namespace pixovue::cellular {

enum class Route : uint8_t { None, Wifi, Lte };
enum class LinkState : uint8_t { Offline, Probing, Ready, Degraded };
enum class LteStage : uint8_t { Idle, Usb, Registration, Ppp, IpReady, Failed };
enum class Reason : uint8_t {
  None, NoWifi, WifiLost, DnsFailure, TcpFailure, CaptivePortal, ApiError, TlsError,
  NoModem, UsbTimeout, RegistrationTimeout, PppTimeout, LteLost, SimMissing, SimPin, SimPuk,
  RegistrationDenied, RoamingDenied, Authentication, Paused, UsageLimit, SettingsRequired, Cancelled
};
enum class ProbeResult : uint8_t { Success, DnsFailure, TcpFailure, CaptivePortal, TlsError, ServiceError };
enum class ProbeKind : uint8_t { None, Verify, Diagnose, Recover };
enum class UsageTier : uint8_t { Normal, Warning, EssentialOnly, Stopped };
enum class RequestClass : uint8_t {
  TimeAndConnectivity, Disaster, Weather, Indoor, Market, News, Traffic, Cost, Astronomy, LightJson, WifiOnly, Gallery
};

struct ProbeTicket {
  Route route = Route::None;
  uint32_t session = 0;
  uint32_t id = 0;
  ProbeKind kind = ProbeKind::None;
  explicit constexpr operator bool() const { return kind != ProbeKind::None; }
};

struct LinkInputs {
  LinkMode mode = LinkMode::WifiOnly;
  bool wifiConfigured = false;
  bool wifiHasIp = false;
  uint32_t wifiSession = 0;
  bool manualWifi = false;
  bool lteConfigured = false;
  bool ltePaused = false;
  UsageTier usage = UsageTier::Normal;
  LteStage lteStage = LteStage::Idle;
  uint32_t lteSession = 0;
  Reason lteFailure = Reason::None;
  bool manualLte = false;
  bool automaticLte = true;
  bool probeEnabled = true;
  uint32_t configurationGeneration = 0;
  bool deferLteStart = false;  // Previous route still owns network resources.
};

struct LinkActions {
  bool startLte = false;
  bool stopLte = false;
  bool connectWifi = false;
  uint32_t lteSession = 0;
  ProbeTicket probe{};
};

struct LinkSnapshot {
  Route route = Route::None;
  LinkState state = LinkState::Offline;
  uint32_t generation = 0;
  Reason reason = Reason::None;
  Reason wifiReason = Reason::None;
  Reason lteReason = Reason::None;
  uint32_t nextWifiAttempt = 0;
  uint32_t nextLteAttempt = 0;
  uint32_t lastSuccess = 0;
  UsageTier usage = UsageTier::Normal;
  bool wifiHasIp = false;
  bool wifiVerified = false;
  bool lteHasIp = false;
  bool lteVerified = false;

  bool canFetch(RequestClass request) const;
};

struct UsageCheckpoint {
  uint64_t bytes = 0;
  uint32_t jstMonth = 0;
};

class UsagePolicy {
 public:
  static constexpr uint64_t warningBytes = 2000000000ULL;
  static constexpr uint64_t essentialBytes = 2500000000ULL;
  static constexpr uint64_t stopBytes = 2800000000ULL;
  static constexpr uint64_t checkpointBytes = 1000000ULL;
  static constexpr uint32_t checkpointMs = 1800000;

  void restore(UsageCheckpoint value, uint32_t now = 0);
  void addOctets(uint64_t received, uint64_t sent);
  bool observeTime(int64_t utcSeconds, bool trusted);
  UsageCheckpoint checkpoint() const { return current_; }
  bool checkpointDue(uint32_t now, bool stopping = false) const;
  void markPersisted(uint32_t now);
  UsageTier tier(bool fitLimit, uint64_t monthlyLimit = 0) const;

 private:
  UsageCheckpoint current_{};
  UsageCheckpoint persisted_{};
  uint32_t persistedAt_ = 0;
  int64_t lastUtc_ = 0;
};

RequestClass classifyRequest(std::string_view path);
bool lteAllowsOrigin(std::string_view origin);
bool lteAllowsIpv4(uint32_t address);

class LinkPolicy {
 public:
  static constexpr uint32_t startupWifiMs = 20000;
  static constexpr uint32_t wifiLossGraceMs = 5000;
  static constexpr uint32_t diagnosticIntervalMs = 10000;
  static constexpr uint32_t wifiRecoverySpacingMs = 15000;
  static constexpr uint32_t minimumLteStayMs = 60000;
  static constexpr uint32_t usbTimeoutMs = 20000;
  static constexpr uint32_t registrationTimeoutMs = 90000;
  static constexpr uint32_t pppTimeoutMs = 30000;
  static constexpr uint32_t lteDiagnosticTimeoutMs = 30000;
  // Allow several fully bound verification probes before cycling a healthy
  // PPP session when a public TCP endpoint is temporarily slow to answer.
  static constexpr uint32_t lteVerificationTimeoutMs = 90000;

  LinkActions update(uint32_t now, const LinkInputs& input);
  const LinkSnapshot& snapshot() const { return snapshot_; }
  bool reportProbe(uint32_t now, ProbeTicket ticket, ProbeResult result,
                   bool boundToRoute, bool independentlyConfirmed = false);
  bool reportRequestFailure(uint32_t now, Route route, uint32_t generation, Reason reason);
  bool reportRequestSuccess(uint32_t now, Route route, uint32_t generation);
  bool invalidateRoute(uint32_t now, Route route, uint32_t session, Reason reason);
  void setForcedPause(bool paused) { forcedPause_ = paused; }
  void setOtaActive(bool active) { otaActive_ = active; }

 private:
  void observeWifi(uint32_t now, const LinkInputs& input);
  void observeLte(uint32_t now, const LinkInputs& input, LinkActions& actions);
  void changeRoute(uint32_t now, Route route, LinkState state);
  void stopLte(LinkActions& actions);
  void failLte(uint32_t now, Reason reason, LinkActions& actions);
  void scheduleProbe(uint32_t now, bool wifiAllowed, const LinkInputs& input, LinkActions& actions);
  void clearWifiProofs();

  LinkSnapshot snapshot_{};
  ProbeTicket pending_{};
  uint32_t probeId_ = 0;
  uint32_t probeIssuedAt_ = 0;
  uint32_t bootAt_ = 0;
  uint32_t wifiSession_ = 0;
  uint32_t wifiIpAt_ = 0;
  uint32_t wifiLostAt_ = 0;
  uint32_t wifiProbeAt_ = 0;
  uint32_t wifiReconnectAt_ = 0;
  uint32_t wifiLastProof_ = 0;
  uint32_t lteSession_ = 0;
  uint32_t lteStageAt_ = 0;
  uint32_t lteSelectedAt_ = 0;
  uint32_t lteProbeAt_ = 0;
  uint32_t lteDiagnosingAt_ = 0;
  uint32_t configurationGeneration_ = 0;
  uint8_t wifiProofCount_ = 0;
  uint8_t wifiFailedProbes_ = 0;
  uint8_t wifiReconnectFailures_ = 0;
  uint8_t lteFailures_ = 0;
  uint8_t lteProbeFailures_ = 0;
  LteStage lteStage_ = LteStage::Idle;
  LinkMode lastMode_ = LinkMode::WifiOnly;
  Reason lteFailure_ = Reason::None;
  Reason wifiReason_ = Reason::None;
  bool started_ = false;
  bool knownWifiSession_ = false;
  bool wifiInvalidated_ = false;
  bool wifiLossGrace_ = false;
  bool wifiDiagnosing_ = false;
  bool wifiRouteFailed_ = false;
  bool wifiUnconfirmed_ = false;
  bool wifiReconnectScheduled_ = false;
  bool lteRequested_ = false;
  bool lteBlocked_ = false;
  bool lteRetryScheduled_ = false;
  bool lteDiagnosing_ = false;
  bool forcedPause_ = false;
  bool otaActive_ = false;
  bool wasManualLte_ = false;
};

} // namespace pixovue::cellular

namespace pixovue::cellular {
namespace detail {

constexpr bool deadlineReached(uint32_t now, uint32_t deadline) {
  return static_cast<int32_t>(now - deadline) >= 0;
}

constexpr uint64_t saturatingAdd(uint64_t current, uint64_t additional) {
  return additional > std::numeric_limits<uint64_t>::max() - current
      ? std::numeric_limits<uint64_t>::max() : current + additional;
}

inline uint32_t jstMonth(int64_t utcSeconds) {
  if (utcSeconds < 0 || utcSeconds > 253402300799LL - 32400) return 0;
  // Civil date conversion from days since the Unix epoch, using the Gregorian calendar.
  const int64_t days = (utcSeconds + 32400) / 86400 + 719468;
  const int64_t era = days / 146097;
  const int64_t dayOfEra = days % 146097;
  const int64_t yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
  const int64_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const int64_t marchBasedMonth = (5 * dayOfYear + 2) / 153;
  const int64_t month = marchBasedMonth + (marchBasedMonth < 10 ? 3 : -9);
  const int64_t year = yearOfEra + era * 400 + (month <= 2);
  return static_cast<uint32_t>(100 * year + month);
}

inline bool pathPrefix(std::string_view value, std::string_view prefix) {
  return value.size() > prefix.size() && value.substr(0, prefix.size()) == prefix;
}

constexpr bool alpha(char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'); }
constexpr bool digit(char ch) { return ch >= '0' && ch <= '9'; }
constexpr char lower(char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 32) : ch; }

inline bool equalHostLabel(std::string_view label, std::string_view lowerText) {
  return label.size() == lowerText.size() &&
      std::equal(label.begin(), label.end(), lowerText.begin(), [](char a, char b) { return lower(a) == b; });
}

inline bool pathSuffix(std::string_view value, std::string_view ending) {
  return value.size() >= ending.size() && equalHostLabel(value.substr(value.size() - ending.size()), ending);
}

inline bool fixedFailure(Reason reason) {
  switch (reason) {
    case Reason::SimMissing: case Reason::SimPin: case Reason::SimPuk: case Reason::Authentication:
    case Reason::RoamingDenied: case Reason::RegistrationDenied: case Reason::SettingsRequired:
      return true;
    default: return false;
  }
}

inline bool reachabilityFailure(Reason reason) {
  return reason == Reason::DnsFailure || reason == Reason::TcpFailure || reason == Reason::CaptivePortal;
}

inline Reason probeReason(ProbeResult result) {
  switch (result) {
    case ProbeResult::DnsFailure: return Reason::DnsFailure;
    case ProbeResult::TcpFailure: return Reason::TcpFailure;
    case ProbeResult::CaptivePortal: return Reason::CaptivePortal;
    case ProbeResult::TlsError: return Reason::TlsError;
    case ProbeResult::ServiceError: return Reason::ApiError;
    case ProbeResult::Success: return Reason::None;
  }
  return Reason::None;
}

} // namespace detail

inline void UsagePolicy::restore(UsageCheckpoint value, uint32_t now) {
  current_ = persisted_ = value;
  persistedAt_ = now;
  lastUtc_ = 0;
}

inline void UsagePolicy::addOctets(uint64_t received, uint64_t sent) {
  current_.bytes = detail::saturatingAdd(detail::saturatingAdd(current_.bytes, received), sent);
}

inline bool UsagePolicy::observeTime(int64_t utcSeconds, bool trusted) {
  if (!trusted || utcSeconds < lastUtc_) return false;
  const uint32_t month = detail::jstMonth(utcSeconds);
  if (!month || month < current_.jstMonth) return false;
  lastUtc_ = utcSeconds;
  if (month == current_.jstMonth) return false;
  if (current_.jstMonth) current_.bytes = 0;
  current_.jstMonth = month;
  return true;
}

inline bool UsagePolicy::checkpointDue(uint32_t now, bool stopping) const {
  if (current_.jstMonth != persisted_.jstMonth) return true;
  if (current_.bytes == persisted_.bytes) return false;
  return stopping || now - persistedAt_ >= checkpointMs ||
      current_.bytes - persisted_.bytes >= checkpointBytes;
}

inline void UsagePolicy::markPersisted(uint32_t now) {
  persisted_ = current_;
  persistedAt_ = now;
}

inline UsageTier UsagePolicy::tier(bool fitLimit, uint64_t monthlyLimit) const {
  if ((monthlyLimit && current_.bytes >= monthlyLimit) || (fitLimit && current_.bytes >= stopBytes))
    return UsageTier::Stopped;
  if (fitLimit && current_.bytes >= essentialBytes) return UsageTier::EssentialOnly;
  if (fitLimit && current_.bytes >= warningBytes) return UsageTier::Warning;
  return UsageTier::Normal;
}

inline bool LinkSnapshot::canFetch(RequestClass request) const {
  if (route == Route::None) return false;
  if (route == Route::Lte && (usage == UsageTier::Stopped || request == RequestClass::WifiOnly)) return false;
  if (request == RequestClass::TimeAndConnectivity) return true;
  if (state != LinkState::Ready && state != LinkState::Degraded) return false;
  return route != Route::Lte || usage != UsageTier::EssentialOnly || request == RequestClass::Disaster;
}

// A slow artwork download is not evidence that the disaster socket's
// underlying link has failed. Gallery owns its own retry schedule.
inline bool reportsLinkFailure(RequestClass request) {
  return request != RequestClass::Gallery;
}

// Gallery requests, including cache prefetch, follow the configured link and
// usage policy exactly like other display data.
inline bool galleryRequestAllowed(const LinkSnapshot& link, bool foreground, bool prefetch) {
  // Gallery uses the same configured LTE policy and usage accounting as the
  // other display providers. Prefetch remains subject to canFetch(), including
  // the user's pause and monthly cap.
  (void)foreground;
  (void)prefetch;
  return link.canFetch(RequestClass::Gallery);
}

// Independent of the selected artwork. Skipping a bad asset or changing the
// scene must not clear LTE backoff for the next request.
class GalleryLteRetry {
 public:
  bool ready(uint32_t now) const { return now - started_ >= delay_; }
  void failed(uint32_t now, uint32_t retryAfterSeconds) {
    started_ = now;
    delay_ = std::clamp<uint32_t>(retryAfterSeconds, 60, 86400) * 1000u;
  }
 private:
  uint32_t started_ = 0;
  uint32_t delay_ = 0;
};

inline RequestClass classifyRequest(std::string_view urlPath) {
  if (urlPath.find('#') != std::string_view::npos ||
      std::any_of(urlPath.begin(), urlPath.end(), [](unsigned char ch) { return ch <= 32 || ch >= 127 || ch == '\\'; }))
    return RequestClass::WifiOnly;
  const std::string_view path = urlPath.substr(0, urlPath.find('?'));
  const auto safeHexAsset = [](std::string_view candidate, std::string_view suffix) {
    return candidate.size() == 64 + suffix.size() && candidate.substr(64) == suffix &&
        candidate.substr(0, 64).find_first_not_of("0123456789abcdef") == std::string_view::npos;
  };
  constexpr std::string_view assets = "/v1/pixovue/gallery/assets/";
  if (urlPath == path && path.size() == assets.size() + 64 + 4 &&
      path.substr(0, assets.size()) == assets && path.substr(assets.size() + 64) == ".jpg" &&
      path.substr(assets.size(), 64).find_first_not_of("0123456789abcdef") == std::string_view::npos)
    return RequestClass::Gallery;
  constexpr std::string_view earthAssets = "/v1/pixovue/earth/assets/";
  constexpr std::string_view infraLogos = "/v1/pixovue/infra/logos/";
  if (path.substr(0, earthAssets.size()) == earthAssets && safeHexAsset(path.substr(earthAssets.size()), ".png"))
    return RequestClass::LightJson;
  if (path.substr(0, infraLogos.size()) == infraLogos && safeHexAsset(path.substr(infraLogos.size()), ".png"))
    return RequestClass::LightJson;
  if (detail::pathSuffix(path, ".png") || detail::pathSuffix(path, ".jpg") ||
      detail::pathSuffix(path, ".jpeg") || detail::pathSuffix(path, ".bin")) return RequestClass::WifiOnly;
  if (path.find('%') != std::string_view::npos || path.find("..") != std::string_view::npos ||
      path.find("//") != std::string_view::npos) return RequestClass::WifiOnly;

  if (path == "/healthz") return RequestClass::TimeAndConnectivity;
  if (path == "/v1/board" || detail::pathPrefix(path, "/v1/favorites/")) return RequestClass::Market;
  if (path == "/v1/weather") return RequestClass::Weather;
  if (path == "/v1/traffic" || detail::pathPrefix(path, "/v1/traffic/")) return RequestClass::Traffic;
  constexpr std::string_view v1 = "/v1/pixovue/";
  constexpr std::string_view v2 = "/v2/pixovue/";
  if (path.substr(0, v1.size()) != v1 && path.substr(0, v2.size()) != v2) return RequestClass::WifiOnly;
  const auto name = path.substr(v1.size());
  if (name == "scenes/gallery") return RequestClass::Gallery;
  const auto safeEventId = [](std::string_view id) {
    return !id.empty() && id.size() <= 190 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_:-") == std::string_view::npos;
  };
  constexpr std::string_view journeyMap = "journey/map/";
  const auto safeJourneyId = [](std::string_view id) {
    return id.size() == 36 && id.find_first_not_of("0123456789abcdef-") == std::string_view::npos;
  };
  if (name.substr(0, journeyMap.size()) == journeyMap && safeJourneyId(name.substr(journeyMap.size())))
    return RequestClass::LightJson;
  if (name == "internet-health/world" || name == "seismic-history") return RequestClass::LightJson;
  constexpr std::string_view historyDetail = "seismic-history/";
  const auto safeHistoryId = [](std::string_view id) {
    return !id.empty() && id.size() <= 40 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string_view::npos;
  };
  if (name.substr(0, historyDetail.size()) == historyDetail && safeHistoryId(name.substr(historyDetail.size())))
    return RequestClass::LightJson;
  constexpr std::string_view infraEvent = "infra/events/";
  if (name.substr(0, infraEvent.size()) == infraEvent && safeEventId(name.substr(infraEvent.size())))
    return RequestClass::LightJson;
  if (name == "infra/regions" || name == "infra/world") return RequestClass::LightJson;
  if (name == "dmdata/socket" || name == "disaster-area" || name == "weather-alerts" || name == "typhoons" ||
      name == "seismic-snapshot" || name == "space-weather/alerts") return RequestClass::Disaster;
  if (name == "traffic/nearby") return RequestClass::Traffic;
  if (name == "scenes/weather" || name == "scenes/outdoor_conditions") return RequestClass::Weather;
  if (name == "scenes/indoor") return RequestClass::Indoor;
  if (name == "scenes/news") return RequestClass::News;
  if (name == "scenes/astronomy") return RequestClass::Astronomy;
  if (name == "scenes/cost" || name == "scenes/cost_of_living") return RequestClass::Cost;
  constexpr std::array<std::string_view, 9> light {{
    "scenes/journey", "scenes/journey_elevation", "scenes/earth", "scenes/air_quality", "scenes/space_weather",
    "scenes/transit", "scenes/fuel_prices", "scenes/my_infra", "infra/summary"
  }};
  return std::find(light.begin(), light.end(), name) != light.end() ? RequestClass::LightJson : RequestClass::WifiOnly;
}

// Consumes the numeric address in host byte order. The transport must check
// the actual destination after resolving the configured hostname.
inline bool lteAllowsIpv4(uint32_t address) {
  const auto a = (address >> 24) & 255U;
  const auto b = (address >> 16) & 255U;
  const auto c = (address >> 8) & 255U;
  return !(a == 0 || a == 10 || a == 127 || a >= 224 ||
      (a == 100 && b >= 64 && b <= 127) || (a == 169 && b == 254) ||
      (a == 172 && b >= 16 && b <= 31) ||
      (a == 192 && ((b == 0 && (c == 0 || c == 2)) || b == 168 || (b == 88 && c == 99))) ||
      (a == 198 && (b == 18 || b == 19 || (b == 51 && c == 100))) ||
      (a == 203 && b == 0 && c == 113));
}

inline bool lteAllowsOrigin(std::string_view origin) {
  constexpr std::string_view scheme = "https://";
  if (origin.substr(0, scheme.size()) != scheme) return false;
  origin.remove_prefix(scheme.size());
  if (!origin.empty() && origin.back() == '/') origin.remove_suffix(1);
  if (origin.empty() || origin.size() > 259) return false;
  const auto colon = origin.find(':');
  const auto host = origin.substr(0, colon);
  if (colon != std::string_view::npos) {
    const auto port = origin.substr(colon + 1);
    if (port.empty() || port.size() > 5) return false;
    unsigned number = 0;
    for (const char ch : port) {
      if (!detail::digit(ch)) return false;
      number = number * 10 + static_cast<unsigned>(ch - '0');
    }
    if (!number || number > 65535) return false;
  }
  if (host.size() > 253 || host.find('.') == std::string_view::npos || host.back() == '.') return false;
  auto remaining = host;
  for (;;) {
    const auto dot = remaining.find('.');
    const auto label = remaining.substr(0, dot);
    if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-' ||
        !std::all_of(label.begin(), label.end(), [](char ch) { return detail::alpha(ch) || detail::digit(ch) || ch == '-'; }))
      return false;
    if (dot == std::string_view::npos) {
      if (label.size() < 2 || !detail::alpha(label.front())) return false;
      constexpr std::array<std::string_view, 10> privateSuffixes {{
        "local", "localhost", "lan", "home", "internal", "arpa", "onion", "test", "example", "invalid"
      }};
      return std::none_of(privateSuffixes.begin(), privateSuffixes.end(),
          [&](std::string_view suffix) { return detail::equalHostLabel(label, suffix); });
    }
    remaining.remove_prefix(dot + 1);
  }
}

inline void LinkPolicy::clearWifiProofs() {
  wifiProofCount_ = 0;
  snapshot_.wifiVerified = false;
}

inline void LinkPolicy::observeWifi(uint32_t now, const LinkInputs& input) {
  const bool newSession = !knownWifiSession_ || static_cast<int32_t>(input.wifiSession - wifiSession_) > 0;
  if (!newSession && input.wifiSession != wifiSession_) return;
  if (newSession) {
    if (snapshot_.route == Route::Wifi) changeRoute(now, Route::None, LinkState::Offline);
    knownWifiSession_ = true;
    wifiSession_ = input.wifiSession;
    wifiInvalidated_ = false;
    if (pending_.route == Route::Wifi) pending_ = {};
    clearWifiProofs();
    wifiDiagnosing_ = false;
    wifiRouteFailed_ = false;
    wifiUnconfirmed_ = false;
    wifiFailedProbes_ = 0;
    wifiProbeAt_ = now;
    wifiIpAt_ = now;
  }
  const bool hasIp = input.wifiHasIp && !wifiInvalidated_;
  if (!hasIp && snapshot_.wifiHasIp) {
    wifiLostAt_ = now;
    wifiLossGrace_ = true;
    wifiReason_ = Reason::WifiLost;
    wifiReconnectScheduled_ = false;
    wifiReconnectFailures_ = 0;
    clearWifiProofs();
    if (pending_.route == Route::Wifi) pending_ = {};
  }
  if (hasIp && !snapshot_.wifiHasIp) {
    wifiProbeAt_ = now;
    wifiLossGrace_ = false;
    wifiRouteFailed_ = false;
    wifiUnconfirmed_ = false;
    wifiDiagnosing_ = false;
    wifiFailedProbes_ = 0;
    wifiReason_ = Reason::None;
    wifiReconnectFailures_ = 0;
    wifiReconnectScheduled_ = false;
    wifiIpAt_ = now;
  }
  snapshot_.wifiHasIp = hasIp;
}

inline void LinkPolicy::changeRoute(uint32_t now, Route route, LinkState state) {
  if (snapshot_.route != route) {
    pending_ = {};
    ++snapshot_.generation;
    snapshot_.route = route;
    if (route == Route::Lte) lteSelectedAt_ = now;
  }
  snapshot_.state = state;
}

inline void LinkPolicy::stopLte(LinkActions& actions) {
  if (!lteRequested_) return;
  actions.stopLte = true;
  actions.lteSession = lteSession_;
  lteRequested_ = false;
  lteStage_ = LteStage::Idle;
  snapshot_.lteHasIp = false;
  snapshot_.lteVerified = false;
  lteDiagnosing_ = false;
  lteDiagnosingAt_ = 0;
  lteProbeFailures_ = 0;
  if (pending_.route == Route::Lte) pending_ = {};
}

inline void LinkPolicy::failLte(uint32_t now, Reason reason, LinkActions& actions) {
  stopLte(actions);
  lteFailure_ = reason;
  lteBlocked_ = detail::fixedFailure(reason);
  lteRetryScheduled_ = !lteBlocked_;
  if (lteRetryScheduled_) {
    constexpr std::array<uint32_t, 6> delays {{5000, 15000, 30000, 60000, 120000, 300000}};
    const auto jitter = (now ^ (lteSession_ * 2654435761U)) % 1000;
    snapshot_.nextLteAttempt = now + delays[lteFailures_] + jitter;
    if (static_cast<size_t>(lteFailures_ + 1) < delays.size()) ++lteFailures_;
  } else snapshot_.nextLteAttempt = 0;
}

inline void LinkPolicy::observeLte(uint32_t now, const LinkInputs& input, LinkActions& actions) {
  if (!lteRequested_) return;
  if (lteStage_ == LteStage::Failed) {
    failLte(now, lteFailure_ == Reason::None ? Reason::LteLost : lteFailure_, actions);
    return;
  }
  if (input.lteSession == lteSession_) {
    if (input.lteStage == LteStage::Failed || (input.lteStage == LteStage::Idle && lteStage_ == LteStage::IpReady)) {
      failLte(now, input.lteFailure == Reason::None ? Reason::LteLost : input.lteFailure, actions);
      return;
    }
    if (input.lteStage > lteStage_) {
      lteStage_ = input.lteStage;
      lteStageAt_ = now;
      if (lteStage_ == LteStage::IpReady) {
        snapshot_.lteHasIp = true;
        lteProbeAt_ = now;
      }
    }
  }
  const uint32_t elapsed = now - lteStageAt_;
  if (lteStage_ == LteStage::Usb && elapsed >= usbTimeoutMs) failLte(now, Reason::UsbTimeout, actions);
  if (lteStage_ == LteStage::Registration && elapsed >= registrationTimeoutMs)
    failLte(now, Reason::RegistrationTimeout, actions);
  if (lteStage_ == LteStage::Ppp && elapsed >= pppTimeoutMs) failLte(now, Reason::PppTimeout, actions);
  if (lteStage_ == LteStage::IpReady && !snapshot_.lteVerified && elapsed >= lteVerificationTimeoutMs)
    failLte(now, lteFailure_ == Reason::None ? Reason::TcpFailure : lteFailure_, actions);
}

inline void LinkPolicy::scheduleProbe(uint32_t now, bool wifiAllowed, const LinkInputs& input, LinkActions& actions) {
  if (lteDiagnosing_ && now - lteDiagnosingAt_ >= lteDiagnosticTimeoutMs) {
    // A diagnostic that cannot bind or finish must not leave an old proof
    // valid forever. Keep PPP up and resume the normal verification cadence.
    snapshot_.lteVerified = false;
    snapshot_.state = LinkState::Probing;
    lteStageAt_ = now;
    lteDiagnosing_ = false;
    lteDiagnosingAt_ = 0;
    lteProbeFailures_ = 0;
  }
  if (pending_ && now - probeIssuedAt_ >= diagnosticIntervalMs) {
    if (pending_.route == Route::Wifi && pending_.kind != ProbeKind::Recover) {
      wifiUnconfirmed_ = true;
      wifiDiagnosing_ = false;
      wifiFailedProbes_ = 0;
    }
    pending_ = {};
  }
  if (pending_ || !input.probeEnabled) return;
  if ((snapshot_.route == Route::Lte || input.manualLte) && snapshot_.lteHasIp &&
      (!snapshot_.lteVerified || lteDiagnosing_) &&
      detail::deadlineReached(now, lteProbeAt_)) {
    actions.probe = {Route::Lte, lteSession_, ++probeId_,
                     lteDiagnosing_ ? ProbeKind::Diagnose : ProbeKind::Verify};
    lteProbeAt_ = now + diagnosticIntervalMs;
  } else if (wifiAllowed && input.mode != LinkMode::WifiOnly && snapshot_.wifiHasIp && !input.manualWifi &&
             detail::deadlineReached(now, wifiProbeAt_)) {
    if (snapshot_.route == Route::Lte || lteRequested_) {
      actions.probe = {Route::Wifi, wifiSession_, ++probeId_, ProbeKind::Recover};
      wifiProbeAt_ = now + wifiRecoverySpacingMs;
    } else if (wifiDiagnosing_ || (!snapshot_.wifiVerified && !wifiUnconfirmed_)) {
      const auto kind = wifiDiagnosing_ ? ProbeKind::Diagnose : ProbeKind::Verify;
      actions.probe = {Route::Wifi, wifiSession_, ++probeId_, kind};
      wifiProbeAt_ = now + diagnosticIntervalMs;
    }
  }
  if (actions.probe) {
    pending_ = actions.probe;
    probeIssuedAt_ = now;
  }
}

inline LinkActions LinkPolicy::update(uint32_t now, const LinkInputs& input) {
  LinkActions actions;
  const bool firstUpdate = !started_;
  if (firstUpdate) {
    started_ = true;
    bootAt_ = now;
    wifiProbeAt_ = now;
    lteSelectedAt_ = now;
    lteProbeAt_ = now;
  }
  if (configurationGeneration_ != input.configurationGeneration || lastMode_ != input.mode ||
      (input.manualLte && !wasManualLte_)) {
    if (lastMode_ != input.mode && input.mode == LinkMode::WifiOnly) {
      wifiRouteFailed_ = false;
      wifiDiagnosing_ = false;
      wifiFailedProbes_ = 0;
      if (pending_.route == Route::Wifi) pending_ = {};
    }
    configurationGeneration_ = input.configurationGeneration;
    lastMode_ = input.mode;
    lteBlocked_ = false;
    lteRetryScheduled_ = false;
    lteFailures_ = 0;
    lteFailure_ = Reason::None;
    snapshot_.nextLteAttempt = 0;
  }
  wasManualLte_ = input.manualLte;
  snapshot_.usage = input.usage;
  observeWifi(now, input);
  if (input.manualWifi && pending_.route == Route::Wifi) pending_ = {};

  const bool lteMode = input.manualLte || input.mode == LinkMode::LteOnly ||
      (input.mode == LinkMode::Automatic && input.automaticLte);
  const bool lteAllowed = lteMode && input.lteConfigured && !input.ltePaused && !forcedPause_ &&
      input.usage != UsageTier::Stopped;
  const bool wifiAllowed = input.mode != LinkMode::LteOnly && (!input.manualLte || !lteAllowed);
  if (lteAllowed) observeLte(now, input, actions);
  else stopLte(actions);

  const bool wifiCandidate = wifiAllowed && snapshot_.wifiHasIp && !wifiRouteFailed_;
  const bool legacyWifi = input.mode == LinkMode::WifiOnly;
  const bool usableWifi = wifiCandidate && (snapshot_.wifiVerified || legacyWifi ||
      (!input.probeEnabled && input.mode == LinkMode::Automatic));
  const bool uncertainWifi = wifiCandidate && (wifiUnconfirmed_ || now - wifiIpAt_ >= startupWifiMs);
  const bool wasLte = snapshot_.route == Route::Lte;
  const bool lteAvailable = lteAllowed && snapshot_.lteHasIp;
  const bool canReturnToWifi = usableWifi && (!wasLte || !lteAvailable ||
      (!input.manualWifi && wifiProofCount_ >= 2 && now - lteSelectedAt_ >= minimumLteStayMs));
  // The manual test is a bound PPP probe. Keep an existing Wi-Fi route and
  // its live disaster socket throughout, even while registration is pending.
  const bool keepWifi = input.manualLte && lteAllowed && input.mode != LinkMode::LteOnly &&
      snapshot_.route == Route::Wifi && snapshot_.wifiHasIp && !wifiRouteFailed_;
  if (keepWifi) {
    changeRoute(now, Route::Wifi, snapshot_.state);
  } else if (canReturnToWifi) {
    changeRoute(now, Route::Wifi, wifiDiagnosing_ ? LinkState::Degraded : LinkState::Ready);
    stopLte(actions);
  } else if (lteAvailable) {
    changeRoute(now, Route::Lte, snapshot_.lteVerified ? LinkState::Ready : LinkState::Probing);
  } else if (wifiCandidate) {
    changeRoute(now, Route::Wifi, uncertainWifi ? LinkState::Degraded : LinkState::Probing);
  } else {
    changeRoute(now, Route::None, LinkState::Offline);
  }

  const bool startupGrace = input.wifiConfigured && !snapshot_.wifiHasIp && now - bootAt_ < startupWifiMs;
  const bool recoveryGrace = wifiLossGrace_ && now - wifiLostAt_ < wifiLossGraceMs;
  const bool waitingForWifi = wifiAllowed && !wasLte &&
      (wifiCandidate || (!wifiRouteFailed_ && (startupGrace || recoveryGrace)));
  if (lteAllowed && !lteRequested_ && !actions.stopLte && !lteBlocked_ && !otaActive_ && !usableWifi &&
      !input.deferLteStart && !waitingForWifi && (!lteRetryScheduled_ || detail::deadlineReached(now, snapshot_.nextLteAttempt))) {
    if (++lteSession_ == 0) ++lteSession_;
    lteRequested_ = true;
    lteStage_ = LteStage::Usb;
    lteStageAt_ = now;
    lteFailure_ = Reason::None;
    lteRetryScheduled_ = false;
    snapshot_.nextLteAttempt = 0;
    actions.startLte = true;
    actions.lteSession = lteSession_;
  }

  if (wifiAllowed && input.wifiConfigured && !input.manualWifi && !snapshot_.wifiHasIp &&
      (!wifiReconnectScheduled_ || detail::deadlineReached(now, wifiReconnectAt_))) {
    constexpr std::array<uint32_t, 5> reconnect {{30000, 60000, 120000, 240000, 300000}};
    actions.connectWifi = true;
    // Let the station try the next saved network inside the initial Wi-Fi
    // window. Otherwise even the first retry comes after a paid LTE start.
    wifiReconnectAt_ = now + (firstUpdate ? startupWifiMs / 2 : reconnect[wifiReconnectFailures_]);
    wifiReconnectScheduled_ = true;
    if (!firstUpdate && static_cast<size_t>(wifiReconnectFailures_ + 1) < reconnect.size()) ++wifiReconnectFailures_;
  }

  if (snapshot_.route == Route::Wifi) snapshot_.reason = wifiReason_;
  else if (snapshot_.route == Route::Lte) snapshot_.reason = lteFailure_;
  else if (lteMode && input.usage == UsageTier::Stopped) snapshot_.reason = Reason::UsageLimit;
  else if (lteMode && (input.ltePaused || forcedPause_)) snapshot_.reason = Reason::Paused;
  else if (lteFailure_ != Reason::None) snapshot_.reason = lteFailure_;
  else if (lteMode && !input.lteConfigured) snapshot_.reason = Reason::SettingsRequired;
  else snapshot_.reason = wifiReason_ != Reason::None ? wifiReason_ : Reason::NoWifi;

  snapshot_.wifiReason = wifiReason_;
  snapshot_.lteReason = lteFailure_;
  snapshot_.nextWifiAttempt = wifiReconnectScheduled_ ? wifiReconnectAt_ : 0;
  scheduleProbe(now, wifiAllowed, input, actions);
  return actions;
}

inline bool LinkPolicy::reportProbe(uint32_t now, ProbeTicket ticket, ProbeResult result,
                                   bool boundToRoute, bool independentlyConfirmed) {
  if (!pending_ || ticket.id != pending_.id || ticket.session != pending_.session ||
      ticket.route != pending_.route || ticket.kind != pending_.kind) return false;
  pending_ = {};
  if (!boundToRoute || now - probeIssuedAt_ >= diagnosticIntervalMs) {
    if (ticket.route == Route::Wifi && ticket.kind != ProbeKind::Recover) {
      wifiUnconfirmed_ = true;
      wifiDiagnosing_ = false;
      wifiFailedProbes_ = 0;
    }
    return false;
  }
  const Reason reason = detail::probeReason(result);
  if (ticket.route == Route::Lte) {
    if (!lteRequested_ || !snapshot_.lteHasIp || ticket.session != lteSession_) return false;
    if (result == ProbeResult::Success) {
      snapshot_.lteVerified = true;
      snapshot_.lastSuccess = now;
      lteFailures_ = 0;
      lteProbeFailures_ = 0;
      lteDiagnosing_ = false;
      lteDiagnosingAt_ = 0;
      lteFailure_ = reason;
    } else {
      lteFailure_ = reason;
      if (lteDiagnosing_ && snapshot_.lteVerified) {
        if (++lteProbeFailures_ >= 2) {
          snapshot_.lteVerified = false;
          snapshot_.state = LinkState::Probing;
          lteStageAt_ = now;
          lteDiagnosing_ = false;
          lteDiagnosingAt_ = 0;
          lteProbeFailures_ = 0;
        } else {
          lteProbeAt_ = now + diagnosticIntervalMs;
        }
      }
    }
    return true;
  }
  if (ticket.route != Route::Wifi || !snapshot_.wifiHasIp || ticket.session != wifiSession_) return false;
  if (result == ProbeResult::Success) {
    if (wifiProofCount_ == 0 || now - wifiLastProof_ >= wifiRecoverySpacingMs) {
      wifiLastProof_ = now;
      if (wifiProofCount_ < 2) ++wifiProofCount_;
    }
    snapshot_.wifiVerified = true;
    wifiFailedProbes_ = 0;
    wifiDiagnosing_ = false;
    wifiRouteFailed_ = false;
    wifiUnconfirmed_ = false;
    wifiReason_ = Reason::None;
    if (snapshot_.route == Route::Wifi) snapshot_.lastSuccess = now;
    wifiProbeAt_ = now + wifiRecoverySpacingMs;
    return true;
  }

  wifiReason_ = reason;
  if (ticket.kind == ProbeKind::Recover) {
    clearWifiProofs();
    return true;
  }
  const bool pathFailure = detail::reachabilityFailure(reason);
  if (pathFailure && independentlyConfirmed) {
    wifiUnconfirmed_ = false;
    if (++wifiFailedProbes_ >= 3) {
      clearWifiProofs();
      wifiRouteFailed_ = true;
      wifiDiagnosing_ = false;
    } else {
      wifiDiagnosing_ = true;
    }
  } else {
    wifiFailedProbes_ = 0;
    wifiDiagnosing_ = false;
    wifiUnconfirmed_ = true;
  }
  return true;
}

inline bool LinkPolicy::reportRequestFailure(uint32_t now, Route route, uint32_t generation, Reason reason) {
  if (route == Route::None || route != snapshot_.route || generation != snapshot_.generation ||
      !detail::reachabilityFailure(reason)) return false;
  if (route == Route::Wifi) {
    wifiReason_ = reason;
    if (!wifiDiagnosing_) {
      wifiDiagnosing_ = true;
      if (!wifiUnconfirmed_) wifiProbeAt_ = now;
    }
  } else if (snapshot_.lteVerified) {
    lteFailure_ = reason;
    if (!lteDiagnosing_) {
      lteDiagnosing_ = true;
      lteDiagnosingAt_ = now;
      lteProbeAt_ = now;
    }
  }
  return true;
}

inline bool LinkPolicy::reportRequestSuccess(uint32_t now, Route route, uint32_t generation) {
  if (route == Route::None || route != snapshot_.route || generation != snapshot_.generation) return false;
  snapshot_.lastSuccess = now;
  if (route == Route::Wifi) {
    snapshot_.wifiVerified = true;
    wifiReason_ = Reason::None;
    wifiDiagnosing_ = false;
    wifiUnconfirmed_ = false;
    wifiFailedProbes_ = 0;
    if (pending_.route == Route::Wifi && pending_.kind == ProbeKind::Diagnose) pending_ = {};
  } else {
    snapshot_.lteVerified = true;
    lteFailure_ = Reason::None;
    lteFailures_ = 0;
    lteProbeFailures_ = 0;
    lteDiagnosing_ = false;
    lteDiagnosingAt_ = 0;
    if (pending_.route == Route::Lte && pending_.kind == ProbeKind::Diagnose) pending_ = {};
  }
  return true;
}

inline bool LinkPolicy::invalidateRoute(uint32_t now, Route route, uint32_t session, Reason reason) {
  if (route == Route::Wifi && knownWifiSession_ && session == wifiSession_ && !wifiInvalidated_) {
    wifiInvalidated_ = true;
    wifiReason_ = reason;
    clearWifiProofs();
  } else if (route == Route::Lte && lteRequested_ && session == lteSession_) {
    lteStage_ = LteStage::Failed;
    lteFailure_ = reason;
    snapshot_.lteHasIp = false;
    snapshot_.lteVerified = false;
    lteDiagnosing_ = false;
    lteDiagnosingAt_ = 0;
    lteProbeFailures_ = 0;
  } else return false;
  if (pending_.route == route) pending_ = {};
  if (snapshot_.route == route) changeRoute(now, Route::None, LinkState::Offline);
  return true;
}

} // namespace pixovue::cellular
