#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

#include "SettingsStore.hpp"
#include "SmartSettingsControls.hpp"

using namespace pixovue;
int main() {
  using SmartAction = pixovue::smart_controls::Action;
  assert(pixovue::smart_controls::at(540,126)==SmartAction::Fixed);
  assert(pixovue::smart_controls::at(1199,197)==SmartAction::Smart);
  assert(pixovue::smart_controls::at(853,160)==SmartAction::None);
  assert(pixovue::smart_controls::at(899,230)==SmartAction::Reason);
  std::ifstream input("examples/defaults.json");
  const std::string json((std::istreambuf_iterator<char>(input)), {});
  Settings defaults;
  assert(decodeSettings(json.data(), json.size(), defaults));
  assert(defaults.brightnessPct == 55 && defaults.rotation[5].enabled && !defaults.rotation[6].enabled);
  assert(!defaults.disaster.tsunamiWarningSound&&!defaults.disaster.tsunamiAdvisorySound);
  assert(defaults.disaster.tsunamiWarningDay==40&&defaults.disaster.tsunamiWarningNight==25);
  defaults.disaster.tsunamiWarningSound=true;
  defaults.disaster.tsunamiAdvisoryNight=17;
  JsonDocument encoded;
  encodeSettings(defaults, encoded);
  std::string roundTrip;
  serializeJson(encoded, roundTrip);
  Settings restored;
  assert(decodeSettings(roundTrip.data(), roundTrip.size(), restored));
  assert(restored.disaster.tsunamiWarningSound&&restored.disaster.tsunamiAdvisoryNight==17);
  assert(restored.rotation.size() == 16 && restored.rotation[9].id == SceneId::Cost && restored.rotation[9].enabled);
  assert(restored.rotation[12].id==SceneId::InternetHealth&&!restored.rotation[12].enabled&&restored.rotation[12].seconds==30);
  assert(restored.rotation[13].id==SceneId::Earth&&!restored.rotation[13].enabled);
  assert(restored.rotation[14].id==SceneId::AirQuality&&!restored.rotation[14].enabled);
  assert(restored.rotation[15].id==SceneId::SpaceWeather&&!restored.rotation[15].enabled);
  assert(encoded["rotation"].as<JsonArrayConst>().size() == 13);
  assert(encoded["rotationExtensions"].as<JsonArrayConst>().size() == 3);
  JsonDocument legacyDoc;
  assert(!deserializeJson(legacyDoc, roundTrip));
  legacyDoc.remove("rotationExtensions");
  legacyDoc.remove("rotationOrder");
  legacyDoc["rotation"].as<JsonArray>().remove(12);
  std::string legacy; serializeJson(legacyDoc, legacy);
  Settings migrated;
  assert(decodeSettings(legacy.data(), legacy.size(), migrated));
  assert(migrated.rotation[8].id == SceneId::Astronomy && migrated.rotation[9].id == SceneId::Cost && migrated.rotation[9].enabled);
  assert(migrated.rotation[11].id==SceneId::InfraWorld&&migrated.rotation[12].id==SceneId::InternetHealth&&!migrated.rotation[12].enabled);
  for(size_t oldCount:{size_t(10),size_t(11),size_t(12)}){
    JsonDocument old;assert(!deserializeJson(old,roundTrip));old.remove("rotationExtensions");old.remove("rotationOrder");auto oldEntries=old["rotation"].as<JsonArray>();while(oldEntries.size()>oldCount)oldEntries.remove(oldEntries.size()-1);
    std::string oldJson;serializeJson(old,oldJson);Settings converted;assert(decodeSettings(oldJson.data(),oldJson.size(),converted));
    assert(converted.rotation.size()==16&&converted.rotation[12].id==SceneId::InternetHealth&&!converted.rotation[12].enabled);
    assert(converted.rotation[0].id==SceneId::Clock&&converted.rotation[0].enabled&&converted.rotation[0].seconds==60);
    assert(converted.rotation[9].id==SceneId::Cost&&converted.rotation[10].id==SceneId::Infra&&converted.rotation[11].id==SceneId::InfraWorld);
  }
  assert(restored.smartRotation.enabled == false);
  defaults.smartRotation.enabled = true;
  defaults.smartRotation.showReason = false;
  defaults.smartRotation.airQuality = false;
  defaults.smartRotation.maxStarvationSec = 900;
  JsonDocument smartEncoded;
  encodeSettings(defaults, smartEncoded);
  std::string smartJson;
  serializeJson(smartEncoded, smartJson);
  Settings smartRestored;
  assert(decodeSettings(smartJson.data(), smartJson.size(), smartRestored));
  assert(smartRestored.smartRotation.enabled && !smartRestored.smartRotation.airQuality &&
         smartRestored.smartRotation.maxStarvationSec == 900 && !smartRestored.smartRotation.showReason &&
         smartRestored.smartRotation.quietAtNight);
  encoded["schemaVersion"] = 2;
  roundTrip.clear();
  serializeJson(encoded, roundTrip);
  assert(!decodeSettings(roundTrip.data(), roundTrip.size(), restored));
  assert(!decodeSettings("{broken", 7, restored));
  SettingsStore store;
  assert(store.load().brightnessPct == 55);
  defaults.brightnessPct = 45;
  assert(store.save(defaults));
  assert(store.load().brightnessPct == 45);
  defaults.brightnessPct = 70;
  Preferences::failCommit = true;
  assert(!store.save(defaults));
  assert(store.load().brightnessPct == 45);
  Preferences::failCommit = false;
  assert(store.save(defaults));
  Preferences::values["pixovue/b"] = {0};
  assert(store.load().brightnessPct == 45);
  Preferences common;
  common.begin("t5market", false);
  common.putUChar("active", 1);
  common.end();
  assert(store.reset());
  common.begin("t5market", true);
  assert(common.getUChar("active", 0) == 1);
  common.end();
  assert(store.load().brightnessPct == 55);
  std::cout << "settings: ok\n";
}
