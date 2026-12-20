#pragma once
#include "ConfigStore.hpp"

namespace pixovue {
struct AmbientEndpoint {
  char origin[161]{};
  char token[44]{};

  bool configured() const {
    miruba::DeviceConfig candidate{};
    std::memcpy(candidate.origin, origin, sizeof origin);
    std::memcpy(candidate.token, token, sizeof token);
    return miruba::ConfigStore::validEndpoint(candidate);
  }
  miruba::DeviceConfig transportConfig() const {
    miruba::DeviceConfig candidate{};
    std::memcpy(candidate.origin, origin, sizeof origin);
    std::memcpy(candidate.token, token, sizeof token);
    return candidate;
  }
  static AmbientEndpoint load() {
    AmbientEndpoint candidate{};
    Preferences prefs;
    if (!prefs.begin("pixovue-api", true)) return {};
    const bool loaded = prefs.getBytesLength("endpoint") == sizeof candidate &&
                        prefs.getBytes("endpoint", &candidate, sizeof candidate) == sizeof candidate;
    prefs.end();
    return loaded && candidate.configured() ? candidate : AmbientEndpoint{};
  }
  static bool save(const char* json, size_t size, AmbientEndpoint& output) {
    AmbientEndpoint candidate{};
    JsonDocument doc;
    if (std::memchr(json, 0, size) || deserializeJson(doc, json, size, DeserializationOption::NestingLimit(1)))
      return false;
    const JsonObjectConst obj = doc.as<JsonObjectConst>();
    if (obj.size() != 3 || !obj["v"].is<unsigned>() || obj["v"].as<unsigned>() != 1) return false;
    JsonString origin = obj["url"].as<JsonString>(), token = obj["token"].as<JsonString>();
    if (!origin.c_str() || !token.c_str() || origin.size() >= sizeof candidate.origin || token.size() != 43 ||
        std::memchr(origin.c_str(), 0, origin.size()) || std::memchr(token.c_str(), 0, token.size())) return false;
    std::memcpy(candidate.origin, origin.c_str(), origin.size());
    std::memcpy(candidate.token, token.c_str(), token.size());
    if (!candidate.configured()) return false;
    Preferences prefs;
    if (!prefs.begin("pixovue-api", false)) return false;
    const bool written = prefs.putBytes("endpoint", &candidate, sizeof candidate) == sizeof candidate;
    prefs.end();
    if (written) output = candidate;
    return written;
  }
  static bool clear() {
    Preferences prefs;
    if (!prefs.begin("pixovue-api", false)) return false;
    const bool cleared = prefs.clear();
    prefs.end();
    return cleared;
  }
};
}
