#pragma once
#include <ArduinoJson.h>
#include <Preferences.h>

#include <cstring>

#include "core.hpp"

namespace pixovue {
inline const char* sceneName(SceneId id) {
  static const char* names[] = {"clock", "weather", "forecast", "markets", "indoor",
                                "news", "journey", "traffic", "astronomy", "cost", "night", "infra", "infra_world", "internet_health",
                                "earth", "air_quality", "space_weather"};
  const auto i = static_cast<unsigned>(id);
  return i < kSceneCount ? names[i] : "unknown";
}
inline bool parseScene(const char* value, SceneId& id) {
  for (unsigned i = 0; value && i < kSceneCount; ++i)
    if (!strcmp(value, sceneName(static_cast<SceneId>(i)))) {
      id = static_cast<SceneId>(i);
      return true;
    }
  return false;
}
inline std::string minuteText(unsigned minutes) {
  if (minutes >= 1440) return "--:--";
  const unsigned h = minutes / 60, m = minutes % 60;
  const char result[] = {char('0' + h / 10), char('0' + h % 10), ':',
                         char('0' + m / 10), char('0' + m % 10), 0};
  return result;
}
inline bool parseMinute(const char* value, uint16_t& minute) {
  if (!value || strlen(value) != 5 || value[2] != ':' || value[0] < '0' || value[0] > '9' || value[1] < '0' ||
      value[1] > '9' || value[3] < '0' || value[3] > '9' || value[4] < '0' || value[4] > '9')
    return false;
  const unsigned h = (value[0] - '0') * 10 + value[1] - '0', m = (value[3] - '0') * 10 + value[4] - '0';
  if (h >= 24 || m >= 60) return false;
  minute = h * 60 + m;
  return true;
}
inline const char* qualityName(quality::RenderQuality q) {
  switch (q) {
    case quality::RenderQuality::Auto:
      return "Auto";
    case quality::RenderQuality::High:
      return "High";
    case quality::RenderQuality::Balanced:
      return "Balanced";
    case quality::RenderQuality::Performance:
      return "Performance";
  }
  return "Auto";
}
inline void encodeSettings(const Settings& s, JsonDocument& d) {
  d["schemaVersion"] = s.schemaVersion;
  d["locale"] = "ja-JP";
  d["timeZone"] = "Asia/Tokyo";
  d["theme"] = s.theme == Theme::Auto ? "auto" : s.theme == Theme::Light ? "light" : "dark";
  d["motion"] = s.motion == Motion::Off ? "off" : "gentle";
  d["renderQuality"] = qualityName(s.renderQuality);
  d["dithering"] = s.dithering;
  d["brightnessPct"] = s.brightnessPct;
  d["transitionMs"] = s.transitionMs;
  d["resumeAfterSec"] = s.resumeAfterSec;
  auto smart = d["smartRotation"].to<JsonObject>();
  smart["enabled"] = s.smartRotation.enabled;
  smart["nightPolicy"] = s.smartRotation.quietAtNight ? "quiet" : "normal";
  smart["showReason"] = s.smartRotation.showReason;
  smart["maxPriorityConsecutive"] = s.smartRotation.maxPriorityConsecutive;
  smart["maxStarvationSec"] = s.smartRotation.maxStarvationSec;
  smart["minSwitchIntervalSec"] = s.smartRotation.minSwitchIntervalSec;
  smart["cooldownSec"] = s.smartRotation.cooldownSec;
  auto rules = smart["rules"].to<JsonObject>();
  rules["precipitation"] = s.smartRotation.precipitation;
  rules["journey"] = s.smartRotation.journey;
  rules["marketSession"] = s.smartRotation.marketSession;
  rules["infraAnomaly"] = s.smartRotation.infraAnomaly;
  rules["airQuality"] = s.smartRotation.airQuality;
  rules["spaceWeather"] = s.smartRotation.spaceWeather;
  rules["earthEvent"] = s.smartRotation.earthEvent;
  auto entries = d["rotation"].to<JsonArray>();
  for (const auto& entry : s.rotation) {
    if (static_cast<unsigned>(entry.id) >= 14) continue;
    auto row = entries.add<JsonObject>();
    row["id"] = sceneName(entry.id);
    row["enabled"] = entry.enabled;
    row["seconds"] = entry.seconds;
  }
  auto extensions = d["rotationExtensions"].to<JsonArray>();
  for (const auto& entry : s.rotation) {
    if (static_cast<unsigned>(entry.id) < 14) continue;
    auto row = extensions.add<JsonObject>();
    row["id"] = sceneName(entry.id);
    row["enabled"] = entry.enabled;
    row["seconds"] = entry.seconds;
  }
  auto order = d["rotationOrder"].to<JsonArray>();
  for (const auto& entry : s.rotation) order.add(sceneName(entry.id));
  auto n = d["night"].to<JsonObject>();
  n["enabled"] = s.nightEnabled;
  n["from"] = minuteText(s.nightFromMinute);
  n["until"] = minuteText(s.nightUntilMinute);
  n["brightnessPct"] = s.nightBrightnessPct;
  auto c = d["chime"].to<JsonObject>();
  c["enabled"] = s.chime.enabled;
  c["from"] = minuteText(s.chime.fromMinute);
  c["until"] = minuteText(s.chime.untilMinute);
  c["volumePct"] = s.chime.volumePct;
  auto disaster = d["disaster"].to<JsonObject>();
  const auto& a = s.disaster;
  disaster["weatherAlertsEnabled"] = a.weatherAlertsEnabled;
  disaster["alertInterruptEnabled"] = a.alertInterruptEnabled;
  disaster["alertNightPolling"] = a.alertNightPolling;
  disaster["eewEnabled"] = a.eewEnabled;
  disaster["warningSound"] = a.warningSound;
  disaster["forecastSound"] = a.forecastSound;
  disaster["nightWarning"] = a.nightWarning;
  disaster["nightForecast"] = a.nightForecast;
  disaster["nationwideWarning"] = a.nationwideWarning;
  disaster["warningDay"] = a.warningDay;
  disaster["warningNight"] = a.warningNight;
  disaster["forecastDay"] = a.forecastDay;
  disaster["forecastNight"] = a.forecastNight;
  disaster["tsunamiWarningSound"] = a.tsunamiWarningSound;
  disaster["tsunamiAdvisorySound"] = a.tsunamiAdvisorySound;
  disaster["tsunamiWarningDay"] = a.tsunamiWarningDay;
  disaster["tsunamiWarningNight"] = a.tsunamiWarningNight;
  disaster["tsunamiAdvisoryDay"] = a.tsunamiAdvisoryDay;
  disaster["tsunamiAdvisoryNight"] = a.tsunamiAdvisoryNight;
  disaster["forecastThreshold"] = a.forecastThreshold;
  auto p = d["privacy"].to<JsonObject>();
  p["hidePreciseLocation"] = true;
  p["allowHeadlines"] = s.allowHeadlines;
}
inline bool decodeSettings(const char* bytes, size_t length, Settings& output) {
  if (!bytes || !length || length > 4096) return false;
  JsonDocument d;
  if (deserializeJson(d, bytes, length, DeserializationOption::NestingLimit(5))) return false;
  Settings s;
  if (!d["schemaVersion"].is<uint16_t>() || d["schemaVersion"].as<uint16_t>() != 1 ||
      !d["brightnessPct"].is<uint8_t>() || !d["transitionMs"].is<uint16_t>() ||
      !d["resumeAfterSec"].is<uint16_t>())
    return false;
  if (strcmp(d["locale"] | "", "ja-JP") || strcmp(d["timeZone"] | "", "Asia/Tokyo")) return false;
  const char* theme = d["theme"] | "";
  const char* motion = d["motion"] | "";
  if (!strcmp(theme, "auto"))
    s.theme = Theme::Auto;
  else if (!strcmp(theme, "light"))
    s.theme = Theme::Light;
  else if (!strcmp(theme, "dark"))
    s.theme = Theme::Dark;
  else
    return false;
  if (!strcmp(motion, "off"))
    s.motion = Motion::Off;
  else if (!strcmp(motion, "gentle"))
    s.motion = Motion::Gentle;
  else
    return false;
  if (!d["renderQuality"].isNull()) {
    const char* q = d["renderQuality"] | "";
    bool found = false;
    for (unsigned i = 0; i < 4; ++i)
      if (!strcmp(q, qualityName(static_cast<quality::RenderQuality>(i)))) {
        s.renderQuality = static_cast<quality::RenderQuality>(i);
        found = true;
        break;
      }
    if (!found) return false;
  }
  if (!d["dithering"].isNull()) {
    if (!d["dithering"].is<bool>()) return false;
    s.dithering = d["dithering"].as<bool>();
  }
  s.brightnessPct = d["brightnessPct"].as<uint8_t>();
  s.transitionMs = d["transitionMs"].as<uint16_t>();
  s.resumeAfterSec = d["resumeAfterSec"].as<uint16_t>();
  auto entries = d["rotation"].as<JsonArrayConst>();
  const size_t entryCount=entries.size();
  const bool legacyRotation = entryCount == 10 || entryCount == 11;
  const bool old12Rotation = entryCount == 12;
  const bool old13Rotation = entryCount == 13;
  const bool fullRotation = entryCount == s.rotation.size();
  if (!legacyRotation && !old12Rotation && !old13Rotation && !fullRotation) return false;
  size_t i = 0;
  for (auto row : entries) {
    auto& e = s.rotation[i++];
    if (!parseScene(row["id"] | "", e.id) || !row["enabled"].is<bool>() || !row["seconds"].is<uint16_t>())
      return false;
    e.enabled = row["enabled"].as<bool>();
    e.seconds = row["seconds"].as<uint16_t>();
  }
  if (legacyRotation) {
    s.rotation[10] = {SceneId::Infra, true, 30};
    s.rotation[11] = {SceneId::InfraWorld, true, 30};
  }
  if(legacyRotation||old12Rotation||old13Rotation){
    // Normalize the pre-InternetHealth rotations first, then append the new
    // opt-in scene without changing any existing ID, enabled flag or duration.
    if(entryCount==10) s.rotation[9] = {SceneId::Cost, true, 30};
    if (entryCount <= 12) s.rotation[12] = {SceneId::InternetHealth, false, 30};
    s.rotation[13] = {SceneId::Earth, false, 30};
    s.rotation[14] = {SceneId::AirQuality, false, 30};
    s.rotation[15] = {SceneId::SpaceWeather, false, 30};
  }
  JsonArrayConst extensions = d["rotationExtensions"].as<JsonArrayConst>();
  if (!extensions.isNull()) {
    if (extensions.size() != 3) return false;
    size_t index = 13;
    for (JsonVariantConst row : extensions) {
      if (!row.is<JsonObjectConst>() || !parseScene(row["id"] | "", s.rotation[index].id) ||
          !row["enabled"].is<bool>() || !row["seconds"].is<uint16_t>()) return false;
      s.rotation[index].enabled = row["enabled"].as<bool>();
      s.rotation[index].seconds = row["seconds"].as<uint16_t>();
      ++index;
    }
  }
  JsonArrayConst order = d["rotationOrder"].as<JsonArrayConst>();
  if (!order.isNull()) {
    if (order.size() != kRotationCount) return false;
    std::array<RotationEntry, kRotationCount> ordered{};
    std::array<bool, kSceneCount> seen{};
    size_t index = 0;
    for (JsonVariantConst item : order) {
      SceneId id{};
      if (!parseScene(item | "", id)) return false;
      const auto numericId = static_cast<size_t>(id);
      if (numericId >= seen.size() || id == SceneId::Night || seen[numericId]) return false;
      seen[numericId] = true;
      const auto existing = std::find_if(s.rotation.begin(), s.rotation.end(), [id](const RotationEntry& entry) {
        return entry.id == id;
      });
      if (existing == s.rotation.end()) return false;
      ordered[index++] = *existing;
    }
    s.rotation = ordered;
  }
  auto smart = d["smartRotation"];
  if (!smart.isNull()) {
    if (!smart.is<JsonObjectConst>()) return false;
    auto& value = s.smartRotation;
    const char* nightPolicy = smart["nightPolicy"] | "";
    auto rules = smart["rules"];
    if (!smart["enabled"].is<bool>() || !smart["maxPriorityConsecutive"].is<uint8_t>() ||
        !smart["maxStarvationSec"].is<uint16_t>() || !smart["minSwitchIntervalSec"].is<uint16_t>() ||
        !smart["cooldownSec"].is<uint16_t>() || !smart["showReason"].is<bool>() ||
        (strcmp(nightPolicy, "quiet") && strcmp(nightPolicy, "normal")) || !rules.is<JsonObjectConst>() ||
        !rules["precipitation"].is<bool>() || !rules["journey"].is<bool>() ||
        !rules["marketSession"].is<bool>() || !rules["infraAnomaly"].is<bool>() ||
        !rules["airQuality"].is<bool>() || !rules["spaceWeather"].is<bool>() || !rules["earthEvent"].is<bool>()) return false;
    value.enabled = smart["enabled"].as<bool>();
    value.quietAtNight = !strcmp(nightPolicy, "quiet");
    value.showReason = smart["showReason"].as<bool>();
    value.maxPriorityConsecutive = smart["maxPriorityConsecutive"].as<uint8_t>();
    value.maxStarvationSec = smart["maxStarvationSec"].as<uint16_t>();
    value.minSwitchIntervalSec = smart["minSwitchIntervalSec"].as<uint16_t>();
    value.cooldownSec = smart["cooldownSec"].as<uint16_t>();
    value.precipitation = rules["precipitation"].as<bool>();
    value.journey = rules["journey"].as<bool>();
    value.marketSession = rules["marketSession"].as<bool>();
    value.infraAnomaly = rules["infraAnomaly"].as<bool>();
    value.airQuality = rules["airQuality"].as<bool>();
    value.spaceWeather = rules["spaceWeather"].as<bool>();
    value.earthEvent = rules["earthEvent"].as<bool>();
  }
  auto n = d["night"];
  auto c = d["chime"];
  auto p = d["privacy"];
  if (!n["enabled"].is<bool>() || !n["brightnessPct"].is<uint8_t>() || !c["enabled"].is<bool>() ||
      !c["volumePct"].is<uint8_t>() || !p["hidePreciseLocation"].is<bool>() ||
      !p["hidePreciseLocation"].as<bool>() || !p["allowHeadlines"].is<bool>())
    return false;
  if (!parseMinute(n["from"] | "", s.nightFromMinute) || !parseMinute(n["until"] | "", s.nightUntilMinute) ||
      !parseMinute(c["from"] | "", s.chime.fromMinute) || !parseMinute(c["until"] | "", s.chime.untilMinute))
    return false;
  s.nightEnabled = n["enabled"].as<bool>();
  s.nightBrightnessPct = n["brightnessPct"].as<uint8_t>();
  s.chime.enabled = c["enabled"].as<bool>();
  s.chime.volumePct = c["volumePct"].as<uint8_t>();
  s.allowHeadlines = p["allowHeadlines"].as<bool>();
  if (!d["disaster"].isNull()) {
    auto a = d["disaster"].as<JsonObjectConst>();
    if (a.isNull()) return false;
    if (!a["weatherAlertsEnabled"].isNull()) { if (!a["weatherAlertsEnabled"].is<bool>()) return false; s.disaster.weatherAlertsEnabled = a["weatherAlertsEnabled"].as<bool>(); }
    if (!a["alertInterruptEnabled"].isNull()) { if (!a["alertInterruptEnabled"].is<bool>()) return false; s.disaster.alertInterruptEnabled = a["alertInterruptEnabled"].as<bool>(); }
    if (!a["alertNightPolling"].isNull()) { if (!a["alertNightPolling"].is<bool>()) return false; s.disaster.alertNightPolling = a["alertNightPolling"].as<bool>(); }
    if (!a["eewEnabled"].isNull()) { if (!a["eewEnabled"].is<bool>()) return false; s.disaster.eewEnabled = a["eewEnabled"].as<bool>(); }
    if (!a["warningSound"].isNull()) { if (!a["warningSound"].is<bool>()) return false; s.disaster.warningSound = a["warningSound"].as<bool>(); }
    if (!a["forecastSound"].isNull()) { if (!a["forecastSound"].is<bool>()) return false; s.disaster.forecastSound = a["forecastSound"].as<bool>(); }
    if (!a["nightWarning"].isNull()) { if (!a["nightWarning"].is<bool>()) return false; s.disaster.nightWarning = a["nightWarning"].as<bool>(); }
    if (!a["nightForecast"].isNull()) { if (!a["nightForecast"].is<bool>()) return false; s.disaster.nightForecast = a["nightForecast"].as<bool>(); }
    if (!a["nationwideWarning"].isNull()) { if (!a["nationwideWarning"].is<bool>()) return false; s.disaster.nationwideWarning = a["nationwideWarning"].as<bool>(); }
    if (!a["warningDay"].isNull()) { if (!a["warningDay"].is<uint8_t>()) return false; s.disaster.warningDay = a["warningDay"].as<uint8_t>(); }
    if (!a["warningNight"].isNull()) { if (!a["warningNight"].is<uint8_t>()) return false; s.disaster.warningNight = a["warningNight"].as<uint8_t>(); }
    if (!a["forecastDay"].isNull()) { if (!a["forecastDay"].is<uint8_t>()) return false; s.disaster.forecastDay = a["forecastDay"].as<uint8_t>(); }
    if (!a["forecastNight"].isNull()) { if (!a["forecastNight"].is<uint8_t>()) return false; s.disaster.forecastNight = a["forecastNight"].as<uint8_t>(); }
    if (!a["tsunamiWarningSound"].isNull()) { if (!a["tsunamiWarningSound"].is<bool>()) return false; s.disaster.tsunamiWarningSound = a["tsunamiWarningSound"].as<bool>(); }
    if (!a["tsunamiAdvisorySound"].isNull()) { if (!a["tsunamiAdvisorySound"].is<bool>()) return false; s.disaster.tsunamiAdvisorySound = a["tsunamiAdvisorySound"].as<bool>(); }
    if (!a["tsunamiWarningDay"].isNull()) { if (!a["tsunamiWarningDay"].is<uint8_t>()) return false; s.disaster.tsunamiWarningDay = a["tsunamiWarningDay"].as<uint8_t>(); }
    if (!a["tsunamiWarningNight"].isNull()) { if (!a["tsunamiWarningNight"].is<uint8_t>()) return false; s.disaster.tsunamiWarningNight = a["tsunamiWarningNight"].as<uint8_t>(); }
    if (!a["tsunamiAdvisoryDay"].isNull()) { if (!a["tsunamiAdvisoryDay"].is<uint8_t>()) return false; s.disaster.tsunamiAdvisoryDay = a["tsunamiAdvisoryDay"].as<uint8_t>(); }
    if (!a["tsunamiAdvisoryNight"].isNull()) { if (!a["tsunamiAdvisoryNight"].is<uint8_t>()) return false; s.disaster.tsunamiAdvisoryNight = a["tsunamiAdvisoryNight"].as<uint8_t>(); }
    if (!a["forecastThreshold"].isNull()) { if (!a["forecastThreshold"].is<uint8_t>()) return false; s.disaster.forecastThreshold = a["forecastThreshold"].as<uint8_t>(); }
  }
  if (!valid(s)) return false;
  output = s;
  return true;
}
class SettingsStore {
  static bool read(Preferences& p, const char* key, Settings& s) {
    const size_t size = p.getBytesLength(key);
    if (!size || size > 4096) return false;
    char bytes[4097]{};
    return p.getBytes(key, bytes, size) == size && decodeSettings(bytes, size, s);
  }

 public:
  Settings load() {
    Settings s;
    Preferences p;
    if (!p.begin("pixovue", true)) return s;
    const auto active = p.getUChar("active", 0);
    if (active == 1 || active == 2) {
      if (!read(p, active == 1 ? "a" : "b", s)) read(p, active == 1 ? "b" : "a", s);
    }
    p.end();
    return s;
  }
  bool save(const Settings& s) {
    if (!valid(s)) return false;
    JsonDocument d;
    encodeSettings(s, d);
    char bytes[4097]{};
    const auto length = serializeJson(d, bytes, sizeof bytes);
    if (!length || length >= sizeof bytes - 1) return false;
    Preferences p;
    if (!p.begin("pixovue", false)) return false;
    const auto active = p.getUChar("active", 0);
    const auto target = active == 1 ? 2 : 1;
    const auto key = target == 1 ? "a" : "b";
    Settings verify;
    bool ok =
        p.putBytes(key, bytes, length) == length && read(p, key, verify) && p.putUChar("active", target) == 1;
    p.end();
    return ok;
  }
  bool reset() {
    Preferences p;
    if (!p.begin("pixovue", false)) return false;
    bool ok = p.clear();
    p.end();
    return ok;
  }
};
}  // namespace pixovue
