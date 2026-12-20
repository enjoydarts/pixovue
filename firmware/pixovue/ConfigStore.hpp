#pragma once

#include <ArduinoJson.h>
#include <Preferences.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace miruba {

struct WifiCredential {
  char ssid[33]{};
  char password[64]{};
};

struct DeviceConfig {
  char origin[161]{};
  char token[44]{};
  WifiCredential wifi[3]{};
  uint8_t wifiCount = 0;
  uint8_t brightness = 98;
  int8_t rotation = -1;
  bool night = true;
};

class ConfigStore {
public:
  static constexpr size_t PayloadLimit = 1440;

  enum class Load { Missing, Active, Fallback };
  enum class Save { OK, Invalid, Storage };

  static bool validEndpoint(const DeviceConfig& candidate) {
    return strnlen(candidate.origin, sizeof candidate.origin) < sizeof candidate.origin &&
           strnlen(candidate.token, sizeof candidate.token) == 43 &&
           originValid(candidate.origin) && tokenValid(candidate.token);
  }

  Load load(DeviceConfig& output) {
    Preferences prefs;
    if (!prefs.begin("t5market", true)) return Load::Missing;

    Slot saved;
    uint8_t slotIndex;
    const Load result = restore(prefs, saved, output, slotIndex);
    prefs.end();
    return result;
  }

  Save save(const uint8_t* json, size_t length, DeviceConfig& output) {
    DeviceConfig candidate;
    if (!parse(json, length, candidate)) {
      wipe(&candidate, sizeof candidate);
      return Save::Invalid;
    }

    Preferences prefs;
    if (!prefs.begin("t5market", false)) {
      wipe(&candidate, sizeof candidate);
      return Save::Storage;
    }

    Slot record;
    uint8_t active;
    const Load restored = restore(prefs, record, candidate, active);

    const uint8_t target = active == 1 ? 2 : 1;
    record.generation = restored == Load::Missing ? 1 : record.generation + 1;
    record.magic = Magic;
    record.length = static_cast<uint32_t>(length);
    std::memcpy(record.payload, json, length);
    record.checksum = checksum(record);

    const uint32_t generation = record.generation;
    const uint32_t expectedChecksum = record.checksum;
    const size_t bytes = HeaderBytes + length;
    const bool written = prefs.putBytes(key(target), &record, bytes) == bytes;
    const bool readCorrectly = written && read(prefs, target, record, candidate) &&
                               record.generation == generation && record.length == length &&
                               record.checksum == expectedChecksum;
    const bool committed = readCorrectly && prefs.putUChar("active", target) == 1;
    prefs.end();
    if (committed) output = candidate;
    wipe(&candidate, sizeof candidate);
    return committed ? Save::OK : Save::Storage;
  }

  Save save(const DeviceConfig& settings, DeviceConfig& output) {
    const size_t originLength = strnlen(settings.origin, sizeof settings.origin);
    const size_t tokenLength = strnlen(settings.token, sizeof settings.token);
    if (originLength == sizeof settings.origin || !originValid(settings.origin) ||
        tokenLength != 43 || !tokenValid(settings.token) || settings.brightness < 12 ||
        settings.brightness > 220 || settings.rotation < -1 || settings.rotation > 3 ||
        settings.wifiCount == 0 || settings.wifiCount > 3) return Save::Invalid;
    for (uint8_t i = 0; i < settings.wifiCount; ++i) {
      if (!validWifiCredential(settings.wifi[i])) return Save::Invalid;
      for (uint8_t j = 0; j < i; ++j) {
        if (std::strcmp(settings.wifi[i].ssid, settings.wifi[j].ssid) == 0) return Save::Invalid;
      }
    }

    JsonDocument document;
    document["v"] = 1;
    document["url"] = settings.origin;
    document["token"] = settings.token;
    JsonArray networks = document["wifi"].to<JsonArray>();
    for (uint8_t i = 0; i < settings.wifiCount; ++i) {
      JsonObject network = networks.add<JsonObject>();
      network["ssid"] = settings.wifi[i].ssid;
      network["password"] = settings.wifi[i].password;
    }
    document["brightness"] = settings.brightness;
    if (settings.rotation >= 0) document["rotation"] = static_cast<uint8_t>(settings.rotation);
    document["night"] = settings.night;

    uint8_t payload[PayloadLimit + 1]{};
    const size_t length = serializeJson(document, payload, sizeof payload);
    if (length == 0 || length > PayloadLimit) {
      wipe(payload, sizeof payload);
      return Save::Invalid;
    }
    const Save result = save(payload, length, output);
    wipe(payload, sizeof payload);
    return result;
  }

  // Save the endpoint independently when USB setup happens before Wi-Fi setup.
  // The typed save path validates the complete candidate and commits it using
  // the existing two-slot transaction, retaining the currently selected UI
  // settings and network credentials.
  Save saveEndpoint(const uint8_t* json, size_t length, const DeviceConfig& current,
                    DeviceConfig& output) {
    if (!json || length == 0 || length > PayloadLimit ||
        std::memchr(json, '\0', length) != nullptr || current.wifiCount == 0 ||
        current.wifiCount > 3) return Save::Invalid;
    for (uint8_t i = 0; i < current.wifiCount; ++i) {
      if (!validWifiCredential(current.wifi[i])) return Save::Invalid;
    }

    Input input{json, length};
    JsonDocument document;
    if (deserializeJson(document, input, DeserializationOption::NestingLimit(1))) {
      return Save::Invalid;
    }
    for (size_t i = input.consumed; i < length; ++i) {
      if (!whitespace(json[i])) return Save::Invalid;
    }

    const JsonObjectConst object = document.as<JsonObjectConst>();
    if (object.isNull() || object.size() != 3 || !object["v"].is<unsigned>() ||
        object["v"].as<unsigned>() != 1) return Save::Invalid;
    for (JsonPairConst pair : object) {
      const JsonString key = pair.key();
      if (!(key == "v" || key == "url" || key == "token")) return Save::Invalid;
    }

    DeviceConfig candidate = current;
    if (!copyString(object["url"], candidate.origin) || !originValid(candidate.origin) ||
        !copyString(object["token"], candidate.token, 43) || !tokenValid(candidate.token)) {
      wipe(&candidate, sizeof candidate);
      return Save::Invalid;
    }
    const Save result = save(candidate, output);
    wipe(&candidate, sizeof candidate);
    return result;
  }

  bool loadInitialWifi(WifiCredential& output) {
    WifiCredential candidate{};
    Preferences prefs;
    if (!prefs.begin("t5market", true)) return false;
    const bool read = prefs.getBytesLength("wifi0") == sizeof candidate &&
                      prefs.getBytes("wifi0", &candidate, sizeof candidate) == sizeof candidate;
    prefs.end();
    const bool valid = read && validWifiCredential(candidate);
    if (valid) output = candidate;
    wipe(&candidate, sizeof candidate);
    return valid;
  }

  bool saveInitialWifi(const WifiCredential& credential) {
    WifiCredential candidate = credential;
    if (!validWifiCredential(candidate)) {
      wipe(&candidate, sizeof candidate);
      return false;
    }

    Preferences prefs;
    if (!prefs.begin("t5market", false)) {
      wipe(&candidate, sizeof candidate);
      return false;
    }
    const bool written = prefs.putBytes("wifi0", &candidate, sizeof candidate) == sizeof candidate;
    WifiCredential check{};
    const bool verified = written && prefs.getBytesLength("wifi0") == sizeof check &&
                          prefs.getBytes("wifi0", &check, sizeof check) == sizeof check &&
                          validWifiCredential(check) &&
                          std::memcmp(&candidate, &check, sizeof check) == 0;
    prefs.end();
    wipe(&candidate, sizeof candidate);
    wipe(&check, sizeof check);
    return verified;
  }

  static bool validWifiCredential(const WifiCredential& credential) {
    const void* terminator = std::memchr(credential.ssid, '\0', sizeof credential.ssid);
    if (!terminator || credential.ssid[0] == '\0' || !wifiNameValid(credential.ssid)) return false;
    const size_t passwordLength = strnlen(credential.password, sizeof credential.password);
    if (passwordLength < 8 || passwordLength == sizeof credential.password) return false;
    for (size_t i = 0; i < passwordLength; ++i) {
      if (credential.password[i] < ' ' || credential.password[i] > '~') return false;
    }
    return true;
  }

  bool clear() {
    Preferences prefs;
    if (!prefs.begin("t5market", false)) return false;
    const bool cleared = prefs.clear();
    prefs.end();
    return cleared;
  }

private:
  static constexpr uint32_t Magic = 0x4d495201;
  static constexpr size_t HeaderBytes = 4 * sizeof(uint32_t);

  static void wipe(void* data, size_t length) {
    volatile auto* bytes = static_cast<volatile uint8_t*>(data);
    while (length--) *bytes++ = 0;
  }

  struct Slot {
    uint32_t magic = 0;
    uint32_t generation = 0;
    uint32_t length = 0;
    uint32_t checksum = 0;
    uint8_t payload[PayloadLimit]{};

    ~Slot() { wipe(this, sizeof *this); }
  };

  static_assert(offsetof(Slot, payload) == HeaderBytes, "Unexpected configuration header layout");

  struct Input {
    const uint8_t* bytes;
    size_t length;
    size_t consumed = 0;

    int read() { return consumed == length ? -1 : bytes[consumed++]; }

    size_t readBytes(char* output, size_t count) {
      if (count > length - consumed) count = length - consumed;
      std::memcpy(output, bytes + consumed, count);
      consumed += count;
      return count;
    }
  };

  static bool whitespace(uint8_t c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t';
  }

  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }

  static bool originValid(const char* origin) {
    constexpr size_t schemeLength = 8;
    if (std::strncmp(origin, "https://", schemeLength) != 0) return false;

    const char* p = origin + schemeLength;
    unsigned labelCount = 0;
    bool numeric = true;
    while (true) {
      const char* start = p;
      numeric = true;
      if (!letter(*p) && !digit(*p)) return false;
      while (letter(*p) || digit(*p) || *p == '-') {
        numeric = numeric && digit(*p);
        ++p;
      }
      if (p - start > 63 || p[-1] == '-') return false;
      ++labelCount;
      if (*p != '.') break;
      ++p;
    }
    if (labelCount < 2 || numeric) return false;
    if (*p == '\0') return true;
    if (*p++ != ':' || !digit(*p)) return false;

    unsigned port = 0;
    unsigned digits = 0;
    for (; digit(*p); ++p) {
      if (++digits > 5) return false;
      port = port * 10 + static_cast<unsigned>(*p - '0');
    }
    return *p == '\0' && port > 0 && port <= 65535;
  }

  static bool tokenValid(const char* token) {
    bool example = true;
    for (size_t i = 0; i < 43; ++i) {
      const char c = token[i];
      if (!letter(c) && !digit(c) && c != '-' && c != '_') return false;
      example = example && c == 'Z';
    }
    return !example;
  }

  static bool wifiNameValid(const char* name) {
    // Validate UTF-8 and reject control characters disallowed by the USB protocol.
    const auto* bytes = reinterpret_cast<const uint8_t*>(name);
    while (*bytes != 0) {
      const uint8_t lead = *bytes++;
      if (lead < 0x80) {
        if (lead == '\r' || lead == '\n') return false;
        continue;
      }

      uint32_t codepoint;
      uint32_t minimum;
      unsigned suffix;
      if (lead >= 0xc2 && lead <= 0xdf) {
        codepoint = lead & 0x1f;
        minimum = 0x80;
        suffix = 1;
      } else if (lead >= 0xe0 && lead <= 0xef) {
        codepoint = lead & 0x0f;
        minimum = 0x800;
        suffix = 2;
      } else if (lead >= 0xf0 && lead <= 0xf4) {
        codepoint = lead & 0x07;
        minimum = 0x10000;
        suffix = 3;
      } else {
        return false;
      }

      for (unsigned i = 0; i < suffix; ++i) {
        if ((*bytes & 0xc0) != 0x80) return false;
        codepoint = (codepoint << 6) | (*bytes++ & 0x3f);
      }
      if (codepoint < minimum || codepoint > 0x10ffff ||
          (codepoint >= 0xd800 && codepoint <= 0xdfff)) return false;
    }
    return true;
  }

  template<size_t N>
  static bool copyString(JsonVariantConst value, char (&output)[N], size_t minimum = 1) {
    if (!value.is<const char*>()) return false;
    const JsonString text = value.as<JsonString>();
    if (text.size() < minimum || text.size() >= N ||
        std::memchr(text.c_str(), '\0', text.size()) != nullptr) return false;
    std::memcpy(output, text.c_str(), text.size());
    output[text.size()] = '\0';
    return true;
  }

  static bool knownKey(JsonString key) {
    static const char* const allowed[] = {
      "v", "url", "token", "wifi", "brightness", "rotation", "night",
    };
    for (const char* option : allowed) {
      if (key.size() == std::strlen(option) &&
          std::memcmp(key.c_str(), option, key.size()) == 0) return true;
    }
    return false;
  }

  static bool parse(const uint8_t* data, size_t length, DeviceConfig& config) {
    if (!data || length == 0 || length > PayloadLimit ||
        std::memchr(data, '\0', length) != nullptr) return false;
    Input input{data, length};
    JsonDocument doc;
    if (deserializeJson(doc, input, DeserializationOption::NestingLimit(4))) return false;
    for (size_t i = input.consumed; i < length; ++i) {
      if (!whitespace(data[i])) return false;
    }

    const JsonObjectConst object = doc.as<JsonObjectConst>();
    if (object.isNull() || !object["v"].is<unsigned>() || object["v"].as<unsigned>() != 1) {
      return false;
    }

    if (!copyString(object["url"], config.origin) || !originValid(config.origin) ||
        !copyString(object["token"], config.token, 43) || !tokenValid(config.token)) return false;

    const JsonArrayConst networks = object["wifi"].as<JsonArrayConst>();
    if (networks.size() < 1 || networks.size() > 3) return false;
    for (JsonVariantConst item : networks) {
      const JsonObjectConst network = item.as<JsonObjectConst>();
      auto& entry = config.wifi[config.wifiCount];
      if (network.size() != 2 || !copyString(network["ssid"], entry.ssid) ||
          !wifiNameValid(entry.ssid) || !copyString(network["password"], entry.password, 8)) {
        return false;
      }
      for (const char* p = entry.password; *p; ++p) {
        if (*p < ' ' || *p > '~') return false;
      }
      for (uint8_t i = 0; i < config.wifiCount; ++i) {
        if (std::strcmp(config.wifi[i].ssid, entry.ssid) == 0) return false;
      }
      ++config.wifiCount;
    }

    for (JsonPairConst pair : object) {
      const JsonString field = pair.key();
      if (!knownKey(field)) return false;
      if (field == "brightness") {
        if (!pair.value().is<unsigned>()) return false;
        const unsigned value = pair.value().as<unsigned>();
        if (value < 12 || value > 220) return false;
        config.brightness = static_cast<uint8_t>(value);
      } else if (field == "rotation") {
        if (!pair.value().is<unsigned>() || pair.value().as<unsigned>() > 3) return false;
        config.rotation = static_cast<int8_t>(pair.value().as<unsigned>());
      } else if (field == "night") {
        if (!pair.value().is<bool>()) return false;
        config.night = pair.value().as<bool>();
      }
    }
    return true;
  }

  static uint32_t crcUpdate(uint32_t crc, const uint8_t* input, size_t length) {
    while (length--) {
      crc ^= *input++;
      for (unsigned bit = 0; bit < 8; ++bit) {
        crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
      }
    }
    return crc;
  }

  static uint32_t checksum(const Slot& record) {
    uint32_t crc = crcUpdate(UINT32_MAX, reinterpret_cast<const uint8_t*>(&record),
                             offsetof(Slot, checksum));
    return ~crcUpdate(crc, record.payload, record.length);
  }

  static const char* key(uint8_t index) { return index == 1 ? "cfgA" : "cfgB"; }

  static bool read(Preferences& prefs, uint8_t index, Slot& record, DeviceConfig& config) {
    const size_t length = prefs.getBytesLength(key(index));
    if (length <= HeaderBytes || length > sizeof(Slot) ||
        prefs.getBytes(key(index), &record, length) != length || record.magic != Magic ||
        record.length != length - HeaderBytes || record.checksum != checksum(record)) {
      return false;
    }
    DeviceConfig candidate;
    const bool valid = parse(record.payload, record.length, candidate);
    if (valid) config = candidate;
    wipe(&candidate, sizeof candidate);
    return valid;
  }

  static Load restore(Preferences& prefs, Slot& record, DeviceConfig& config, uint8_t& slot) {
    slot = 0;
    const uint8_t active = prefs.getUChar("active", 0);
    if (active != 1 && active != 2) return Load::Missing;
    if (read(prefs, active, record, config)) {
      slot = active;
      return Load::Active;
    }
    const uint8_t fallback = active == 1 ? 2 : 1;
    if (read(prefs, fallback, record, config)) {
      slot = fallback;
      return Load::Fallback;
    }
    return Load::Missing;
  }
};

} // namespace miruba
