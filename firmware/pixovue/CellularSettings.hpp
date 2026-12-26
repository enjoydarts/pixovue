#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace pixovue::cellular {

enum class LinkMode : uint8_t { WifiOnly, Automatic, LteOnly };
enum class GnssMode : uint8_t { Off, OnDemand, Periodic };
enum class ApnPreset : uint8_t { Unset, ExciteFit, Custom };
enum class AuthMethod : uint8_t { Pap, Chap };

inline constexpr std::size_t kApnCapacity = 64;
inline constexpr std::size_t kCredentialCapacity = 64;
inline constexpr uint64_t kMaxMonthlyLimitBytes = 100'000'000'000;
inline constexpr uint64_t kFitWarningBytes = 2'000'000'000;
inline constexpr uint64_t kFitRestrictedBytes = 2'500'000'000;
inline constexpr uint64_t kFitStopBytes = 2'800'000'000;
inline constexpr uint32_t kGnssIntervalSeconds = 15 * 60;

struct Config {
  LinkMode mode = LinkMode::WifiOnly;
  GnssMode gnssMode = GnssMode::Off;
  ApnPreset preset = ApnPreset::Unset;
  char customApn[kApnCapacity]{};
  uint64_t monthlyLimitBytes = 0;
  bool roamingAllowed = false;
  bool ltePaused = false;
  bool fitLimit = false;

  const char* apn() const {
    if (preset == ApnPreset::ExciteFit) return "vmobile.jp";
    if (preset == ApnPreset::Custom) return customApn;
    return "";
  }
  bool configured() const { return apn()[0] != '\0'; }
};

// Null means the provider credential is unset. A nonnull empty string is
// an explicitly supplied blank credential, which some drivers distinguish.
struct Credentials {
  AuthMethod method = AuthMethod::Pap;
  bool usernameSet = false;
  bool passwordSet = false;
  char username[kCredentialCapacity]{};
  char password[kCredentialCapacity]{};

  const char* usernameValue() const { return usernameSet ? username : nullptr; }
  const char* passwordValue() const { return passwordSet ? password : nullptr; }
};

inline void wipe(void* buffer, std::size_t size) {
  auto* bytes = static_cast<volatile unsigned char*>(buffer);
  for (std::size_t i = 0; i < size; ++i) bytes[i] = 0;
}

inline bool validApn(std::string_view text) {
  if (text.size() >= kApnCapacity) return false;
  if (text.empty()) return true;
  bool needAlnum = true;
  bool lastAlnum = false;
  for (const char value : text) {
    const bool alnum = (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
                       (value >= '0' && value <= '9');
    if (value == '.') {
      if (!lastAlnum) return false;
      needAlnum = true;
    } else {
      if (!alnum && (needAlnum || value != '-')) return false;
      needAlnum = false;
    }
    lastAlnum = alnum;
  }
  return lastAlnum;
}

inline bool validCredential(std::string_view text) {
  if (text.size() >= kCredentialCapacity) return false;
  for (const auto value : text)
    if (value < 0x20 || value > 0x7e || value == '"' || value == '\\') return false;
  return true;
}

inline bool valid(const Config& config) {
  return config.mode <= LinkMode::LteOnly && config.gnssMode <= GnssMode::Periodic &&
         config.preset <= ApnPreset::Custom &&
         std::memchr(config.customApn, 0, sizeof config.customApn) &&
         validApn(config.customApn) && config.monthlyLimitBytes <= kMaxMonthlyLimitBytes;
}

inline bool valid(const Credentials& credentials) {
  return credentials.method <= AuthMethod::Chap &&
         std::memchr(credentials.username, 0, sizeof credentials.username) &&
         std::memchr(credentials.password, 0, sizeof credentials.password) &&
         validCredential(credentials.username) && validCredential(credentials.password) &&
         (credentials.usernameSet || !credentials.username[0]) &&
         (credentials.passwordSet || !credentials.password[0]);
}

}  // namespace pixovue::cellular
