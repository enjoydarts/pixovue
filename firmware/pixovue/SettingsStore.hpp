#pragma once
#include <ArduinoJson.h>
#include <Preferences.h>

#include <cstring>
#include <cstdlib>
#include <memory>
#include <new>
#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#include <nvs.h>
#endif

#include "core.hpp"
#include "SettingsLabels.hpp"

namespace pixovue {
inline const char* sceneName(SceneId id) {
  static const char* names[] = {"clock", "weather", "forecast", "markets", "indoor",
                                "news", "journey", "traffic", "astronomy", "cost", "night", "infra", "infra_world", "internet_health",
                                "earth", "air_quality", "space_weather", "transit", "fuel_prices", "cost_of_living", "outdoor_conditions",
                                "satellite", "day_night", "gallery", "my_infra"};
  static_assert(std::size(names)==kSceneCount);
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
inline bool parseMinute(const char* value, uint16_t& minute) {
  if (!value || strlen(value) != 5 || value[2] != ':' || value[0] < '0' || value[0] > '9' || value[1] < '0' ||
      value[1] > '9' || value[3] < '0' || value[3] > '9' || value[4] < '0' || value[4] > '9')
    return false;
  const unsigned h = (value[0] - '0') * 10 + value[1] - '0', m = (value[3] - '0') * 10 + value[4] - '0';
  if (h >= 24 || m >= 60) return false;
  minute = h * 60 + m;
  return true;
}
inline bool copySettingId(JsonVariantConst value,char* output,size_t capacity,bool required=true){
  if(value.isNull()){if(capacity)output[0]='\0';return !required;}
  if(!value.is<const char*>()||!capacity)return false;
  const char* text=value.as<const char*>();const size_t length=std::strlen(text);
  if((!length&&required)||length>=capacity)return false;
  for(size_t i=0;i<length;++i){const char c=text[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c==':'||c=='.'))return false;}
  strlcpy(output,text,capacity);return true;
}
inline bool copySettingCode(JsonVariantConst value,char output[3]){
  if(!copySettingId(value,output,3))return false;
  const int a=output[0]-'0',b=output[1]-'0';const int code=a*10+b;return output[0]>='0'&&output[0]<='9'&&output[1]>='0'&&output[1]<='9'&&code>=1&&code<=47;
}
inline bool copyCostSeries(JsonVariantConst value,char* output,size_t capacity){
  if(!value.is<const char*>()||!capacity)return false;
  const char* text=value.as<const char*>();const size_t length=std::strlen(text);
  if(length>=capacity)return false;
  size_t i=0;while(i<length){const uint8_t c=static_cast<uint8_t>(text[i]);if((c<0x20)||c==0x7f)return false;
    if(c<0x80){++i;continue;}size_t count=0;uint32_t cp=0;if(c>=0xc2&&c<=0xdf){count=2;cp=c&0x1f;}else if(c>=0xe0&&c<=0xef){count=3;cp=c&0x0f;}else if(c>=0xf0&&c<=0xf4){count=4;cp=c&7;}else return false;
    if(i+count>length)return false;
    for(size_t j=1;j<count;++j){const uint8_t tail=static_cast<uint8_t>(text[i+j]);if((tail&0xc0)!=0x80)return false;cp=(cp<<6)|(tail&0x3f);}
    if((count==3&&cp<0x800)||(count==4&&cp<0x10000)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
    i+=count;}
  strlcpy(output,text,capacity);return true;
}
inline constexpr const char* kCellularModes[] = {"wifi_only", "auto", "lte_only"};
inline constexpr const char* kGnssModes[] = {"off", "on_demand", "periodic"};
inline constexpr const char* kApnPresets[] = {"unset", "excite_fit", "custom"};

template<typename T, size_t N>
inline bool decodeCellularChoice(JsonVariantConst value, const char* const (&names)[N], T& output) {
  const auto text = value.as<JsonString>();
  if (!text) return false;
  const std::string_view choice(text.c_str(), text.size());
  for (size_t i = 0; i < N; ++i) if (choice == names[i]) {
    output = static_cast<T>(i);
    return true;
  }
  return false;
}

inline bool decodeCellularSettings(JsonVariantConst input, cellular::Config& config) {
  if (input.isUnbound()) return true;
  const auto object = input.as<JsonObjectConst>();
  if (object.isNull()) return false;
  for (const JsonPairConst entry : object) {
    const auto key = entry.key();
    const auto value = entry.value();
    if (key == "mode") {
      if (!decodeCellularChoice(value, kCellularModes, config.mode)) return false;
    } else if (key == "gnssMode") {
      if (!decodeCellularChoice(value, kGnssModes, config.gnssMode)) return false;
    } else if (key == "preset") {
      if (!decodeCellularChoice(value, kApnPresets, config.preset)) return false;
    } else if (key == "customApn") {
      const auto text = value.as<JsonString>();
      if (!text || !cellular::validApn({text.c_str(), text.size()})) return false;
      std::memcpy(config.customApn, text.c_str(), text.size());
    } else if (key == "monthlyLimitBytes") {
      if (!value.is<uint64_t>()) return false;
      config.monthlyLimitBytes = value.as<uint64_t>();
    } else if (key == "roamingAllowed" || key == "ltePaused" || key == "fitLimit") {
      if (!value.is<bool>()) return false;
      auto& field = key == "roamingAllowed" ? config.roamingAllowed :
                    key == "ltePaused" ? config.ltePaused : config.fitLimit;
      field = value.as<bool>();
    } else {
      return false;
    }
  }
  return cellular::valid(config);
}

inline void encodeSettings(const Settings& s, JsonDocument& d) {
  d["schemaVersion"] = s.schemaVersion;
  d["locale"] = "ja-JP";
  d["timeZone"] = "Asia/Tokyo";
  d["theme"] = s.theme == Theme::Auto ? "auto" : s.theme == Theme::Light ? "light" : "dark";
  d["motion"] = s.motion == Motion::Off ? "off" : "gentle";
  d["displayOrientation"] = displayOrientationName(s.displayOrientation);
  d["renderQuality"] = qualityName(s.renderQuality);
  d["dithering"] = s.dithering;
  d["brightnessPct"] = s.brightnessPct;
  d["transitionMs"] = s.transitionMs;
  d["resumeAfterSec"] = s.resumeAfterSec;
  auto cellular = d["cellular"].to<JsonObject>();
  cellular["mode"] = kCellularModes[static_cast<unsigned>(s.cellular.mode)];
  cellular["gnssMode"] = kGnssModes[static_cast<unsigned>(s.cellular.gnssMode)];
  cellular["preset"] = kApnPresets[static_cast<unsigned>(s.cellular.preset)];
  cellular["customApn"] = s.cellular.customApn;
  cellular["monthlyLimitBytes"] = s.cellular.monthlyLimitBytes;
  cellular["roamingAllowed"] = s.cellular.roamingAllowed;
  cellular["ltePaused"] = s.cellular.ltePaused;
  cellular["fitLimit"] = s.cellular.fitLimit;
  auto services=d["services"].to<JsonObject>();
  services["journeyExtras"]=s.journeyExtras;services["journeyElevation"]=s.journeyElevation;
  services["costBudgetUsd"]=s.costBudgetUsd;services["profilesEnabled"]=s.smartRotation.profilesEnabled;
  services["profile"]=static_cast<uint8_t>(s.smartRotation.profile);services["untilEpoch"]=s.smartRotation.untilEpoch;
  services["automatic"]=s.smartRotation.automatic;
  auto gallery=d["gallery"].to<JsonObject>();
  static constexpr const char* galleryThemes[]={"fine-art","time-travel","historical-atlas","natural-history","vintage-design","japanese-heritage","mixed","masterpieces"};
  static constexpr const char* galleryModes[]={"museum","immersive","curator","historical"};
  gallery["enabled"]=s.gallery.enabled;
  const bool masterpieces=s.gallery.theme==GalleryTheme::Masterpieces;
  gallery["theme"]=galleryThemes[masterpieces?static_cast<unsigned>(GalleryTheme::FineArt):static_cast<unsigned>(s.gallery.theme)];
  if(masterpieces)gallery["masterpieces"]=true;
  gallery["viewMode"]=galleryModes[static_cast<unsigned>(s.gallery.viewMode)];
  gallery["artworkIntervalSeconds"]=s.gallery.artworkIntervalSeconds;
  gallery["translateJapanese"]=s.gallery.translateJapanese;
  gallery["aiDescription"]=s.gallery.aiDescription;
  gallery["showClock"]=s.gallery.showClock;
  gallery["providerMask"]=s.gallery.providerMask;
  auto alerts=d["spaceWeatherAlerts"].to<JsonObject>();
  alerts["pollingEnabled"]=s.spaceWeatherAlerts.pollingEnabled;alerts["visualInterruptEnabled"]=s.spaceWeatherAlerts.visualInterruptEnabled;
  alerts["nightPolling"]=s.spaceWeatherAlerts.nightPolling;alerts["soundEnabled"]=s.spaceWeatherAlerts.soundEnabled;
  alerts["soundVolumePct"]=s.spaceWeatherAlerts.soundVolumePct;alerts["nightVolumePct"]=s.spaceWeatherAlerts.nightVolumePct;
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
  rules["transitDisruption"] = s.smartRotation.transitDisruption;
  rules["nationwideRailDisruption"] = s.smartRotation.nationwideRailDisruption;
  rules["fuelUpdated"] = s.smartRotation.fuelUpdated;
  rules["livingPriceUpdated"] = s.smartRotation.livingPriceUpdated;
  rules["outdoorExtreme"] = s.smartRotation.outdoorExtreme;
  rules["outdoorForecast"] = s.smartRotation.outdoorForecast;
  smart["outdoorForecastThreshold"] = s.smartRotation.outdoorForecastThreshold;
  auto transit=d["transit"].to<JsonObject>();
  transit["autoRegion"]=s.daily.transitAutoRegion;transit["showNationwide"]=s.daily.showNationwide;
  transit["fixedRegion"]=s.daily.transitFixedRegion[0]?s.daily.transitFixedRegion:nullptr;
  transit["departuresEnabled"]=s.daily.departuresEnabled;transit["vehiclesEnabled"]=s.daily.vehiclesEnabled;
  transit["commercialProviderEnabled"]=s.daily.commercialProviderEnabled;
  auto favoriteIds=transit["favoriteRouteIds"].to<JsonArray>();
  for(size_t i=0;i<s.daily.favoriteRouteCount;++i)favoriteIds.add(s.daily.favoriteRouteIds[i]);
  auto fuel=d["fuelPrices"].to<JsonObject>();fuel["autoPrefecture"]=s.daily.fuelAutoPrefecture;
  fuel["fixedPrefecture"]=s.daily.fuelFixedPrefecture[0]?s.daily.fuelFixedPrefecture:nullptr;fuel["product"]=s.daily.fuelProduct;
  auto costSettings=d["costOfLiving"].to<JsonObject>();costSettings["showNational"]=s.daily.costShowNational;costSettings["seriesId"]=s.daily.costSeriesId;
  auto outdoor=d["outdoor"].to<JsonObject>();outdoor["wbgtEnabled"]=s.daily.wbgtEnabled;
  outdoor["indoorWeatherSameSite"]=s.daily.indoorWeatherSameSite;
  if (s.daily.indoorSiteId[0]) outdoor["indoorSiteId"]=s.daily.indoorSiteId;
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
    if (static_cast<unsigned>(entry.id) < 14 || static_cast<unsigned>(entry.id) > 16) continue;
    auto row = extensions.add<JsonObject>();
    row["id"] = sceneName(entry.id);
    row["enabled"] = entry.enabled;
    row["seconds"] = entry.seconds;
  }
  auto dailyExtensions = d["dailyRotationExtensions"].to<JsonArray>();
  for (const auto& entry : s.rotation) {
    if (static_cast<unsigned>(entry.id) < 17) continue;
    auto row = dailyExtensions.add<JsonObject>();
    row["id"] = sceneName(entry.id);
    row["enabled"] = entry.enabled;
    row["seconds"] = entry.seconds;
  }
  auto order = d["rotationOrder"].to<JsonArray>();
  for (const auto& entry : s.rotation) if (static_cast<unsigned>(entry.id) < 17) order.add(sceneName(entry.id));
  auto dailyOrder = d["dailyRotationOrder"].to<JsonArray>();
  for (const auto& entry : s.rotation) dailyOrder.add(sceneName(entry.id));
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
inline void encodeLegacySettings(const Settings& s, JsonDocument& d) {
  encodeSettings(s, d);
  d.remove("displayOrientation");
  d.remove("smartRotation");
  d.remove("services");
  d.remove("cellular");
  d.remove("transit");
  d.remove("fuelPrices");
  d.remove("costOfLiving");
  d.remove("outdoor");
  d.remove("rotationOrder");
  d.remove("dailyRotationExtensions");
  d.remove("dailyRotationOrder");
}
inline void encodeExtendedSettings(const Settings& s, JsonDocument& d) {
  encodeSettings(s, d);
  // Keep the extension slot limited to fields an older firmware cannot use.
  d.remove("schemaVersion");d.remove("locale");d.remove("timeZone");d.remove("theme");d.remove("motion");
  d.remove("renderQuality");d.remove("dithering");d.remove("brightnessPct");d.remove("transitionMs");d.remove("resumeAfterSec");
  d.remove("rotation");d.remove("rotationExtensions");d.remove("rotationOrder");d.remove("gallery");
  d.remove("night");d.remove("chime");d.remove("privacy");d.remove("disaster");
  d["settingsStoreVersion"] = 2;
}
inline bool decodeSettings(const char* bytes, size_t length, Settings& output) {
  if (!bytes || !length || length > 8192) return false;
  JsonDocument d;
  if (deserializeJson(d, bytes, length, DeserializationOption::NestingLimit(5))) return false;
  Settings s;
  const auto orientation = d["displayOrientation"].as<JsonString>();
  const char* mode = orientation.c_str();
  s.displayOrientation = mode && orientation.size() == std::strlen(mode)
      ? parseDisplayOrientation(mode) : DisplayOrientation::Landscape0;
  if (!decodeCellularSettings(d["cellular"].as<JsonVariantConst>(), s.cellular)) return false;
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
  const bool legacy16Rotation = entryCount == 16;
  const bool oldDailyRotation = entryCount == 20;
  const bool oldGalleryRotation = entryCount == 22 || entryCount == 23;
  const bool fullRotation = entryCount == s.rotation.size();
  if (!legacyRotation && !old12Rotation && !old13Rotation && !legacy16Rotation && !oldDailyRotation && !oldGalleryRotation && !fullRotation) return false;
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
  if(legacy16Rotation){
    s.rotation[16]={SceneId::Transit,false,40};s.rotation[17]={SceneId::FuelPrices,false,30};
    s.rotation[18]={SceneId::CostOfLiving,false,40};s.rotation[19]={SceneId::OutdoorConditions,false,30};
  }
  if (oldDailyRotation) {
    const auto earth = std::find_if(s.rotation.begin(), s.rotation.begin() + entryCount,
                                    [](const RotationEntry& entry) { return entry.id == SceneId::Earth; });
    const bool earthEnabled = earth != s.rotation.begin() + entryCount && earth->enabled;
    s.rotation[entryCount] = {SceneId::Satellite, earthEnabled, 30};
    s.rotation[entryCount + 1] = {SceneId::DayNight, earthEnabled, 30};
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
  JsonArrayConst dailyExtensions=d["dailyRotationExtensions"].as<JsonArrayConst>();
  if(!dailyExtensions.isNull()){
    if(dailyExtensions.size()!=4 && dailyExtensions.size()!=6 && dailyExtensions.size()!=7 && dailyExtensions.size()!=8)return false;
    if(dailyExtensions.size()==4){
      const auto earth=std::find_if(s.rotation.begin(),s.rotation.end(),[](const RotationEntry& entry){return entry.id==SceneId::Earth;});
      const bool earthEnabled=earth!=s.rotation.end()&&earth->enabled;
      s.rotation[20]={SceneId::Satellite,earthEnabled,30};
      s.rotation[21]={SceneId::DayNight,earthEnabled,30};
    }
    size_t index=16;
    for(JsonVariantConst row:dailyExtensions){
      if(!row.is<JsonObjectConst>()||!parseScene(row["id"]|"",s.rotation[index].id)||
         !row["enabled"].is<bool>()||!row["seconds"].is<uint16_t>())return false;
      s.rotation[index].enabled=row["enabled"].as<bool>();s.rotation[index].seconds=row["seconds"].as<uint16_t>();++index;
    }
  }
  // Orders from earlier versions name only the scenes available then.
  // Append later IDs with their own opt-in flags, preserving saved order.
  auto applyOrder=[&](JsonArrayConst order,bool base)->bool{
    if(order.isNull())return true;
    const size_t n=order.size();
    if(!(base&&n==16)&&!(!base&&n==20)&&n!=22&&n!=23&&n!=kRotationCount)return false;
    std::array<RotationEntry,kRotationCount> ordered{};
    std::array<bool,kSceneCount> seen{};
    size_t index=0;
    for(JsonVariantConst item:order){
      SceneId id{};
      if(!parseScene(item|"",id))return false;
      const size_t numeric=static_cast<size_t>(id);
      if(numeric>=seen.size()||numeric>n||id==SceneId::Night||seen[numeric])return false;
      seen[numeric]=true;
      const auto existing=std::find_if(s.rotation.begin(),s.rotation.end(),[id](const RotationEntry& row){return row.id==id;});
      if(existing==s.rotation.end())return false;
      ordered[index++]=*existing;
    }
    for(const auto& row:s.rotation){
      const size_t numeric=static_cast<size_t>(row.id);
      if(numeric>=seen.size())return false;
      if(!seen[numeric]){
        if(index>=ordered.size())return false;
        ordered[index++]=row;
      }
    }
    if(index!=ordered.size())return false;
    s.rotation=ordered;
    return true;
  };
  if(!applyOrder(d["rotationOrder"].as<JsonArrayConst>(),true)||
     !applyOrder(d["dailyRotationOrder"].as<JsonArrayConst>(),false))return false;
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
    if(!rules["transitDisruption"].isNull()){if(!rules["transitDisruption"].is<bool>())return false;value.transitDisruption=rules["transitDisruption"].as<bool>();}
    if(!rules["nationwideRailDisruption"].isNull()){if(!rules["nationwideRailDisruption"].is<bool>())return false;value.nationwideRailDisruption=rules["nationwideRailDisruption"].as<bool>();}
    if(!rules["fuelUpdated"].isNull()){if(!rules["fuelUpdated"].is<bool>())return false;value.fuelUpdated=rules["fuelUpdated"].as<bool>();}
    if(!rules["livingPriceUpdated"].isNull()){if(!rules["livingPriceUpdated"].is<bool>())return false;value.livingPriceUpdated=rules["livingPriceUpdated"].as<bool>();}
    if(!rules["outdoorExtreme"].isNull()){if(!rules["outdoorExtreme"].is<bool>())return false;value.outdoorExtreme=rules["outdoorExtreme"].as<bool>();}
    if(!rules["outdoorForecast"].isNull()){if(!rules["outdoorForecast"].is<bool>())return false;value.outdoorForecast=rules["outdoorForecast"].as<bool>();}
    if(!smart["outdoorForecastThreshold"].isNull()){if(!smart["outdoorForecastThreshold"].is<uint8_t>()||smart["outdoorForecastThreshold"].as<uint8_t>()<25||smart["outdoorForecastThreshold"].as<uint8_t>()>40)return false;value.outdoorForecastThreshold=smart["outdoorForecastThreshold"].as<uint8_t>();}
  }
  auto transit=d["transit"];
  if(!transit.isNull()){
    if(!transit.is<JsonObjectConst>()||!transit["autoRegion"].is<bool>()||!transit["showNationwide"].is<bool>()||
       !transit["departuresEnabled"].is<bool>()||!transit["vehiclesEnabled"].is<bool>()||!transit["commercialProviderEnabled"].is<bool>())return false;
    s.daily.transitAutoRegion=transit["autoRegion"].as<bool>();s.daily.showNationwide=transit["showNationwide"].as<bool>();
    s.daily.departuresEnabled=transit["departuresEnabled"].as<bool>();s.daily.vehiclesEnabled=transit["vehiclesEnabled"].as<bool>();
    s.daily.commercialProviderEnabled=transit["commercialProviderEnabled"].as<bool>();
    if(!transit["fixedRegion"].isNull()&&!copySettingCode(transit["fixedRegion"],s.daily.transitFixedRegion))return false;
    auto favorites=transit["favoriteRouteIds"].as<JsonArrayConst>();if(!favorites.isNull()){
      if(favorites.size()>8)return false;
      size_t index=0;
      for(JsonVariantConst id:favorites){char value[65]{};if(!copySettingId(id,value,sizeof(value)))return false;
        for(size_t i=0;i<index;++i)if(!strcmp(value,s.daily.favoriteRouteIds[i]))return false;
        strlcpy(s.daily.favoriteRouteIds[index++],value,sizeof(s.daily.favoriteRouteIds[0]));}
      s.daily.favoriteRouteCount=static_cast<uint8_t>(index);
    }
  }
  auto fuel=d["fuelPrices"];
  if(!fuel.isNull()){
    if(!fuel.is<JsonObjectConst>()||!fuel["autoPrefecture"].is<bool>())return false;
    s.daily.fuelAutoPrefecture=fuel["autoPrefecture"].as<bool>();
    if(!fuel["fixedPrefecture"].isNull()&&!copySettingCode(fuel["fixedPrefecture"],s.daily.fuelFixedPrefecture))return false;
    if(!fuel["product"].isNull()){if(!fuel["product"].is<uint8_t>()||fuel["product"].as<uint8_t>()>3)return false;s.daily.fuelProduct=fuel["product"].as<uint8_t>();}
  }
  auto costSettings=d["costOfLiving"];
  if(!costSettings.isNull()){
    if(!costSettings.is<JsonObjectConst>()||!costSettings["showNational"].is<bool>()||
       !copyCostSeries(costSettings["seriesId"],s.daily.costSeriesId,sizeof(s.daily.costSeriesId)))return false;
    s.daily.costShowNational=costSettings["showNational"].as<bool>();
  }
  auto outdoor=d["outdoor"];
  if(!outdoor.isNull()){
    if(!outdoor.is<JsonObjectConst>()||!outdoor["wbgtEnabled"].is<bool>())return false;
    s.daily.wbgtEnabled=outdoor["wbgtEnabled"].as<bool>();
    if(!outdoor["indoorWeatherSameSite"].isUnbound()){
      if(!outdoor["indoorWeatherSameSite"].is<bool>())return false;
      s.daily.indoorWeatherSameSite=outdoor["indoorWeatherSameSite"].as<bool>();
    }
    if (!outdoor["indoorSiteId"].isUnbound()) {
      JsonString id=outdoor["indoorSiteId"].as<JsonString>();
      if (!id.c_str() || id.size()!=16 || std::memchr(id.c_str(),0,16)) return false;
      std::memcpy(s.daily.indoorSiteId,id.c_str(),16);
    }
  }
  auto services=d["services"];
  if(!services.isNull()){
    if(!services.is<JsonObjectConst>()||!services["journeyExtras"].is<bool>()||!services["journeyElevation"].is<bool>()||
       !services["costBudgetUsd"].is<uint16_t>()||!services["profilesEnabled"].is<bool>()||
       !services["profile"].is<uint8_t>()||!services["untilEpoch"].is<uint32_t>()||!services["automatic"].is<bool>())return false;
    s.journeyExtras=services["journeyExtras"].as<bool>();s.journeyElevation=services["journeyElevation"].as<bool>();
    s.costBudgetUsd=services["costBudgetUsd"].as<uint16_t>();
    s.smartRotation.profilesEnabled=services["profilesEnabled"].as<bool>();
    s.smartRotation.automatic=services["automatic"].as<bool>();
    s.smartRotation.profile=static_cast<SmartProfile>(services["profile"].as<uint8_t>());
    s.smartRotation.untilEpoch=services["untilEpoch"].as<uint32_t>();
  }
  auto gallery=d["gallery"];
  if(!gallery.isNull()){
    if(!gallery.is<JsonObjectConst>()||!gallery["enabled"].is<bool>()||!gallery["theme"].is<const char*>()||
       !gallery["viewMode"].is<const char*>()||!gallery["artworkIntervalSeconds"].is<uint32_t>()||
       !gallery["translateJapanese"].is<bool>()||!gallery["aiDescription"].is<bool>()||
       !gallery["showClock"].is<bool>()||!gallery["providerMask"].is<uint8_t>())return false;
    static constexpr const char* themes[]={"fine-art","time-travel","historical-atlas","natural-history","vintage-design","japanese-heritage","mixed","masterpieces"};
    static constexpr const char* modes[]={"museum","immersive","curator","historical"};
    bool found=false;const char* theme=gallery["theme"].as<const char*>();
    for(size_t i=0;i<std::size(themes);++i)if(!strcmp(theme,themes[i])){s.gallery.theme=static_cast<GalleryTheme>(i);found=true;break;}
    if(found&&gallery["masterpieces"].is<bool>()&&gallery["masterpieces"].as<bool>()&&s.gallery.theme==GalleryTheme::FineArt)
      s.gallery.theme=GalleryTheme::Masterpieces;
    if(!found)return false;
    found=false;const char* mode=gallery["viewMode"].as<const char*>();
    for(size_t i=0;i<std::size(modes);++i)if(!strcmp(mode,modes[i])){s.gallery.viewMode=static_cast<GalleryViewMode>(i);found=true;break;}
    if(!found)return false;
    s.gallery.enabled=gallery["enabled"].as<bool>();s.gallery.artworkIntervalSeconds=gallery["artworkIntervalSeconds"].as<uint32_t>();
    s.gallery.translateJapanese=gallery["translateJapanese"].as<bool>();s.gallery.aiDescription=gallery["aiDescription"].as<bool>();
    s.gallery.showClock=gallery["showClock"].as<bool>();s.gallery.providerMask=gallery["providerMask"].as<uint8_t>();
  }
  auto spaceAlerts=d["spaceWeatherAlerts"];
  if(!spaceAlerts.isNull()){
    if(!spaceAlerts.is<JsonObjectConst>()||!spaceAlerts["pollingEnabled"].is<bool>()||!spaceAlerts["visualInterruptEnabled"].is<bool>()||
       !spaceAlerts["nightPolling"].is<bool>()||!spaceAlerts["soundEnabled"].is<bool>()||!spaceAlerts["soundVolumePct"].is<uint8_t>()||
       !spaceAlerts["nightVolumePct"].is<uint8_t>()||spaceAlerts["soundVolumePct"].as<uint8_t>()>100||spaceAlerts["nightVolumePct"].as<uint8_t>()>100)return false;
    s.spaceWeatherAlerts.pollingEnabled=spaceAlerts["pollingEnabled"].as<bool>();s.spaceWeatherAlerts.visualInterruptEnabled=spaceAlerts["visualInterruptEnabled"].as<bool>();
    s.spaceWeatherAlerts.nightPolling=spaceAlerts["nightPolling"].as<bool>();s.spaceWeatherAlerts.soundEnabled=spaceAlerts["soundEnabled"].as<bool>();
    s.spaceWeatherAlerts.soundVolumePct=spaceAlerts["soundVolumePct"].as<uint8_t>();s.spaceWeatherAlerts.nightVolumePct=spaceAlerts["nightVolumePct"].as<uint8_t>();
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
  using ByteBuffer=std::unique_ptr<char,decltype(&std::free)>;
  static constexpr size_t kLegacyMaxBytes=2048,kFullMaxBytes=4096;
  static constexpr const char* kCellularAuthKey = "lte-auth";
  struct CellularAuthRecord {
    uint8_t version = 1;
    uint8_t method = 0;
    uint8_t flags = 0;
    char username[cellular::kCredentialCapacity]{};
    char password[cellular::kCredentialCapacity]{};
  };
  const char* lastSaveStage_="idle";
  uint8_t lastSaveAttempt_=0;
  size_t lastLegacyBytes_=0,lastExtensionBytes_=0;
  static ByteBuffer allocateTemporaryBuffer(size_t size){
#if defined(ESP_PLATFORM)
    void* memory=heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!memory)memory=heap_caps_malloc(size,MALLOC_CAP_8BIT);
    if(memory)std::memset(memory,0,size);
    return ByteBuffer(static_cast<char*>(memory),&std::free);
#else
    return ByteBuffer(static_cast<char*>(std::calloc(size,1)),&std::free);
#endif
  }
  static uint32_t hashBytes(const char* bytes,size_t length){
    uint32_t hash=2166136261u;
    for(size_t i=0;i<length;++i)hash=(hash^static_cast<uint8_t>(bytes[i]))*16777619u;
    return hash?hash:1u;
  }
  static const char* extensionKey(uint8_t slot){return slot==1?"xa":"xb";}
  static const char* extensionHashKey(uint8_t slot){return slot==1?"ha":"hb";}
  static bool read(Preferences& p, const char* key, Settings& s) {
    const size_t size = p.getBytesLength(key);
    if (!size || size > kFullMaxBytes) return false;
    ByteBuffer bytes=allocateTemporaryBuffer(size+1);
    return bytes&&p.getBytes(key, bytes.get(), size) == size && decodeSettings(bytes.get(), size, s);
  }
  static bool readExtended(Preferences& p,uint8_t slot,const char* baseKey,Settings& output){
    const size_t baseSize=p.getBytesLength(baseKey);
    if(!baseSize||baseSize>kFullMaxBytes)return false;
    ByteBuffer bytes=allocateTemporaryBuffer(kFullMaxBytes+1);
    if(!bytes||p.getBytes(baseKey,bytes.get(),baseSize)!=baseSize)return false;
    const uint32_t baseHash=hashBytes(bytes.get(),baseSize);
    if(p.getUInt(extensionHashKey(slot),0)!=baseHash)return false;
    const size_t fullSize=p.getBytesLength(extensionKey(slot));
    if(!fullSize||fullSize>kFullMaxBytes||p.getBytes(extensionKey(slot),bytes.get(),fullSize)!=fullSize)return false;
    JsonDocument extension;
    if(deserializeJson(extension,bytes.get(),fullSize,DeserializationOption::NestingLimit(5)))return false;
    if(extension["settingsStoreVersion"].as<uint8_t>()!=2)return decodeSettings(bytes.get(),fullSize,output);
    if(p.getBytes(baseKey,bytes.get(),baseSize)!=baseSize)return false;
    JsonDocument merged;
    if(deserializeJson(merged,bytes.get(),baseSize,DeserializationOption::NestingLimit(5)))return false;
    for(JsonPairConst pair:extension.as<JsonObjectConst>()){
      if(pair.key()=="settingsStoreVersion")continue;
      merged[pair.key()].set(pair.value());
    }
    const size_t mergedSize=measureJson(merged);
    if(!mergedSize||mergedSize>8192)return false;
    ByteBuffer mergedBytes(static_cast<char*>(std::calloc(mergedSize+1,1)),&std::free);
    if(!mergedBytes||serializeJson(merged,mergedBytes.get(),mergedSize+1)!=mergedSize)return false;
    return decodeSettings(mergedBytes.get(),mergedSize,output);
  }
  static void mergeExtensions(Settings& destination,const Settings& source){
    destination.smartRotation=source.smartRotation;
    destination.journeyExtras=source.journeyExtras;destination.journeyElevation=source.journeyElevation;
    destination.costBudgetUsd=source.costBudgetUsd;
    destination.daily=source.daily;
    destination.gallery=source.gallery;
    destination.spaceWeatherAlerts=source.spaceWeatherAlerts;
    destination.cellular=source.cellular;
    std::array<RotationEntry,kRotationCount> ordered{};
    for(size_t i=0;i<source.rotation.size();++i){
      const auto& sourceRow=source.rotation[i];
      const auto match=std::find_if(destination.rotation.begin(),destination.rotation.end(),[&](const RotationEntry& candidate){return candidate.id==sourceRow.id;});
      if(match==destination.rotation.end())return;
      ordered[i]=static_cast<unsigned>(sourceRow.id)>=17?sourceRow:*match;
    }
    destination.rotation=ordered;
  }

  bool writeSlot(Preferences& p,uint8_t target,const char* legacyKey,const char* extensionKeyName,
                 const char* hashKey,const char* legacyBytes,size_t legacyLength,
                 const char* fullBytes,size_t fullLength,uint32_t legacyHash,char* verify) {
    lastSaveStage_="write-extension";
    if(p.putBytes(extensionKeyName,fullBytes,fullLength)!=fullLength)return false;
    lastSaveStage_="verify-extension-length";
    if(p.getBytesLength(extensionKeyName)!=fullLength)return false;
    lastSaveStage_="verify-extension-data";
    if(p.getBytes(extensionKeyName,verify,fullLength)!=fullLength||
       hashBytes(verify,fullLength)!=hashBytes(fullBytes,fullLength))return false;
    lastSaveStage_="verify-extension-json";
    JsonDocument extension;
    if(deserializeJson(extension,verify,fullLength,DeserializationOption::NestingLimit(5))||
       extension["settingsStoreVersion"].as<uint8_t>()!=2)return false;
    lastSaveStage_="write-hash";
    if(p.putUInt(hashKey,legacyHash)!=sizeof(uint32_t)||p.getUInt(hashKey,0)!=legacyHash)return false;
    lastSaveStage_="write-legacy";
    if(p.putBytes(legacyKey,legacyBytes,legacyLength)!=legacyLength)return false;
    lastSaveStage_="verify-legacy-length";
    if(p.getBytesLength(legacyKey)!=legacyLength)return false;
    lastSaveStage_="verify-legacy-data";
    if(p.getBytes(legacyKey,verify,legacyLength)!=legacyLength||
       hashBytes(verify,legacyLength)!=legacyHash)return false;
    lastSaveStage_="decode-legacy";
    std::unique_ptr<Settings> verified(new(std::nothrow) Settings);
    if(!verified||!decodeSettings(verify,legacyLength,*verified))return false;
    lastSaveStage_="verify-merged-settings";
    return readExtended(p,target,legacyKey,*verified)&&valid(*verified);
  }
  bool reclaimInactive(Preferences& p,uint8_t active,uint8_t target) {
    if(active!=1&&active!=2)return false;
    const char* activeKey=active==1?"a":"b";
    std::unique_ptr<Settings> protectedSettings(new(std::nothrow) Settings);
    if(!protectedSettings)return false;
    const size_t activeSize=p.getBytesLength(activeKey);
    const bool hasCompletePair=readExtended(p,active,activeKey,*protectedSettings)&&valid(*protectedSettings);
    const bool hasStandaloneFull=activeSize>kLegacyMaxBytes&&read(p,activeKey,*protectedSettings)&&valid(*protectedSettings);
    if(!hasCompletePair&&!hasStandaloneFull)return false;
    const char* legacyKey=target==1?"a":"b";
    const char* extKey=extensionKey(target);
    const char* hashKey=extensionHashKey(target);
    if(p.isKey(extKey)&&!p.remove(extKey)){lastSaveStage_="reclaim-extension";return false;}
    if(p.isKey(hashKey)&&!p.remove(hashKey)){lastSaveStage_="reclaim-hash";return false;}
    if(p.isKey(legacyKey)&&!p.remove(legacyKey)){lastSaveStage_="reclaim-legacy";return false;}
    return true;
  }

 public:
  cellular::Credentials loadCellularCredentials() const {
    cellular::Credentials credentials{};
    Preferences p;
    if (!p.begin("pixovue", true)) return credentials;
    CellularAuthRecord record{};
    const bool read = p.getBytesLength(kCellularAuthKey) == sizeof(record) &&
                      p.getBytes(kCellularAuthKey, &record, sizeof(record)) == sizeof(record);
    p.end();
    if (read && record.version == 1 && record.flags <= 3) {
      credentials.method = static_cast<cellular::AuthMethod>(record.method);
      credentials.usernameSet = (record.flags & 1) != 0;
      credentials.passwordSet = (record.flags & 2) != 0;
      std::memcpy(credentials.username, record.username, sizeof(record.username));
      std::memcpy(credentials.password, record.password, sizeof(record.password));
      if (!cellular::valid(credentials)) credentials = {};
    }
    cellular::wipe(&record, sizeof(record));
    return credentials;
  }

  bool setCellularAuthentication(const char* bytes, size_t length) {
    if (!bytes || !length || length > 1024) return false;
    if (length == 5 && std::memcmp(bytes, "CLEAR", 5) == 0) {
      Preferences p;
      if (!p.begin("pixovue", false)) return false;
      const bool cleared = !p.isKey(kCellularAuthKey) || p.remove(kCellularAuthKey);
      p.end();
      return cleared;
    }
    JsonDocument doc;
    if (deserializeJson(doc, bytes, length, DeserializationOption::NestingLimit(2))) return false;
    const auto object = doc.as<JsonObjectConst>();
    if (object.isNull()) return false;
    CellularAuthRecord record{};
    bool valid = true;
    for (const JsonPairConst entry : object) {
      const auto key = entry.key();
      const auto value = entry.value();
      if (key == "method") {
        const auto method = value.as<JsonString>();
        if (method == "chap") record.method = static_cast<uint8_t>(cellular::AuthMethod::Chap);
        else valid = method == "pap";
      } else if (key == "username" || key == "password") {
        if (value.isNull()) continue;
        const auto text = value.as<JsonString>();
        valid = text && cellular::validCredential({text.c_str(), text.size()});
        if (valid) {
          const bool username = key == "username";
          std::memcpy(username ? record.username : record.password, text.c_str(), text.size());
          record.flags |= username ? 1 : 2;
        }
      } else {
        valid = false;
      }
      if (!valid) break;
    }
    bool saved = false;
    Preferences p;
    if (valid && p.begin("pixovue", false)) {
      saved = p.putBytes(kCellularAuthKey, &record, sizeof(record)) == sizeof(record);
      p.end();
    }
    cellular::wipe(&record, sizeof(record));
    return saved;
  }

  const char* lastSaveStage() const {return lastSaveStage_;}
  uint8_t lastSaveAttempt() const {return lastSaveAttempt_;}
  size_t lastLegacyBytes() const {return lastLegacyBytes_;}
  size_t lastExtensionBytes() const {return lastExtensionBytes_;}
  bool readActiveCellular(cellular::Config& output) const {
    Preferences p;
    if (!p.begin("pixovue", true)) return false;
    const uint8_t active = p.getUChar("active", 0);
    if (active != 1 && active != 2) {
      p.end();
      return false;
    }
    std::unique_ptr<Settings> stored(new(std::nothrow) Settings);
    const bool ok = stored && readExtended(p, active, active == 1 ? "a" : "b", *stored) &&
                    cellular::valid(stored->cellular);
    p.end();
    if (ok) output = stored->cellular;
    return ok;
  }
  Settings load(bool previouslyProvisioned = false) {
    Settings s;
    if (previouslyProvisioned) s.displayOrientation = DisplayOrientation::Landscape0;
    Preferences p;
    if (!p.begin("pixovue", true)) {
#if defined(ESP_PLATFORM)
      nvs_handle_t handle{};
      const auto error = nvs_open("pixovue", NVS_READONLY, &handle);
      if (error == ESP_OK) nvs_close(handle);
      if (error == ESP_ERR_NVS_NOT_FOUND) return s;
#endif
      s.displayOrientation = DisplayOrientation::Landscape0;
      return s;
    }
    const auto active = p.getUChar("active", 0);
    const bool empty = !p.isKey("active") && !p.isKey("a") && !p.isKey("b") &&
                       !p.isKey("xa") && !p.isKey("xb") && !p.isKey("ha") && !p.isKey("hb") &&
                       !p.isKey(kCellularAuthKey);
    bool found=false,migrate=false,recoveredFallback=false;
    uint8_t loadedSlot=0;
    if (active == 1 || active == 2) {
      const char* key=active==1?"a":"b";
      if(read(p,key,s)){
        found=true;loadedSlot=active;std::unique_ptr<Settings> extended(new(std::nothrow) Settings);
        if(extended&&readExtended(p,active,key,*extended))s=*extended;
        else{
          migrate=true;const size_t activeSize=p.getBytesLength(key);
          if(activeSize<=kLegacyMaxBytes){const uint8_t backup=active==1?2:1;const char* backupKey=backup==1?"a":"b";
            std::unique_ptr<Settings> preserved(new(std::nothrow) Settings);
            bool hasPreserved=preserved&&readExtended(p,backup,backupKey,*preserved);
            if(!hasPreserved&&preserved&&p.getBytesLength(backupKey)>kLegacyMaxBytes)hasPreserved=read(p,backupKey,*preserved);
            if(hasPreserved)mergeExtensions(s,*preserved);
          }
        }
      }else{
        const uint8_t fallback=active==1?2:1;const char* fallbackKey=fallback==1?"a":"b";
        if(read(p,fallbackKey,s)){
          found=true;loadedSlot=fallback;migrate=true;recoveredFallback=true;
          std::unique_ptr<Settings> extended(new(std::nothrow) Settings);
          if(extended&&readExtended(p,fallback,fallbackKey,*extended)){s=*extended;migrate=false;}
        }
      }
    }
    p.end();
    bool safeToMigrate=true;
    if(found&&recoveredFallback){
      Preferences repair;
      if(!repair.begin("pixovue",false))safeToMigrate=false;
      else{safeToMigrate=repair.putUChar("active",loadedSlot)==1;repair.end();}
    }
    if(found&&migrate&&safeToMigrate)save(s);
    if(!found&&!empty)s.displayOrientation=DisplayOrientation::Landscape0;
    return s;
  }
  bool save(const Settings& s) {
    lastSaveStage_="validate";
    lastSaveAttempt_=1;
    lastLegacyBytes_=0;
    lastExtensionBytes_=0;
    if (!valid(s)) return false;

    lastSaveStage_="encode-extension";
    JsonDocument fullDoc;encodeExtendedSettings(s,fullDoc);
    lastExtensionBytes_=measureJson(fullDoc);
    if(!lastExtensionBytes_||lastExtensionBytes_>kFullMaxBytes)return false;
    lastSaveStage_="allocate-buffers";
    ByteBuffer fullBytes(static_cast<char*>(std::calloc(kFullMaxBytes+1,1)),&std::free);
    ByteBuffer legacyBytes(static_cast<char*>(std::calloc(kLegacyMaxBytes+1,1)),&std::free);
    ByteBuffer verify(static_cast<char*>(std::calloc(kFullMaxBytes+1,1)),&std::free);
    if(!fullBytes||!legacyBytes||!verify)return false;
    if(serializeJson(fullDoc,fullBytes.get(),kFullMaxBytes+1)!=lastExtensionBytes_)return false;

    lastSaveStage_="encode-legacy";
    JsonDocument legacyDoc;encodeLegacySettings(s,legacyDoc);
    lastLegacyBytes_=measureJson(legacyDoc);
    if(!lastLegacyBytes_||lastLegacyBytes_>kLegacyMaxBytes)return false;
    if(serializeJson(legacyDoc,legacyBytes.get(),kLegacyMaxBytes+1)!=lastLegacyBytes_)return false;

    const uint32_t legacyHash=hashBytes(legacyBytes.get(),lastLegacyBytes_);
    Preferences p;
    lastSaveStage_="open-nvs";
    if (!p.begin("pixovue", false)) return false;
    const auto active=p.getUChar("active",0);
    const uint8_t target=active==1?2:1;
    const char* key=target==1?"a":"b";
    const char* extKey=extensionKey(target);
    const char* hashKey=extensionHashKey(target);

    bool ok=writeSlot(p,target,key,extKey,hashKey,legacyBytes.get(),lastLegacyBytes_,
                      fullBytes.get(),lastExtensionBytes_,legacyHash,verify.get());
    if(!ok){
      const bool writeFailure=!strcmp(lastSaveStage_,"write-extension")||
          !strcmp(lastSaveStage_,"write-hash")||!strcmp(lastSaveStage_,"write-legacy");
      if(!writeFailure){p.end();return false;}
      lastSaveStage_="reclaim-inactive";
      if(!reclaimInactive(p,active,target)){
        if(!strcmp(lastSaveStage_,"reclaim-inactive"))lastSaveStage_="reclaim-protected-slot";
        p.end();
        return false;
      }
      lastSaveAttempt_=2;
      ok=writeSlot(p,target,key,extKey,hashKey,legacyBytes.get(),lastLegacyBytes_,
                   fullBytes.get(),lastExtensionBytes_,legacyHash,verify.get());
      if(!ok){p.end();return false;}
    }
    lastSaveStage_="activate-slot";
    if(p.putUChar("active",target)!=1){p.end();return false;}
    p.end();
    lastSaveStage_="saved";
    return true;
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
