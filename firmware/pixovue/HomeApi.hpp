#pragma once
#include <cstdint>
#include <string_view>
namespace pixovue::home {
inline bool locationUnavailable(int status, std::string_view body) {
  return status == 503 && body == R"({"error":"location_unavailable"})";
}

// One instance per endpoint path in the ambient task. Discard on credential
// change. A generic proxy 404 or truncated body does not establish support.
struct ApiRoute {
  static constexpr uint32_t probeInterval = 6 * 60 * 60 * 1000u;
  bool legacy = false;
  uint32_t since = 0;
  bool useV2(uint32_t now) const { return !legacy || now - since >= probeInterval; }
  bool observe(int status, bool complete, std::string_view body, uint32_t now) {
    if (!useV2(now) || !complete || status != 404 || body != R"({"error":"not_found"})") return false;
    legacy = true;
    since = now;
    return true;
  }
};
} // namespace pixovue::home
