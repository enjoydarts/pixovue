#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

#include "SettingsStore.hpp"

using namespace pixovue;
int main() {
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
  assert(restored.rotation.size() == 13 && restored.rotation[9].id == SceneId::Cost && restored.rotation[9].enabled);
  assert(restored.rotation[12].id==SceneId::InternetHealth&&!restored.rotation[12].enabled&&restored.rotation[12].seconds==30);
  JsonDocument legacyDoc;
  assert(!deserializeJson(legacyDoc, roundTrip));
  legacyDoc["rotation"].as<JsonArray>().remove(12);
  std::string legacy; serializeJson(legacyDoc, legacy);
  Settings migrated;
  assert(decodeSettings(legacy.data(), legacy.size(), migrated));
  assert(migrated.rotation[8].id == SceneId::Astronomy && migrated.rotation[9].id == SceneId::Cost && migrated.rotation[9].enabled);
  assert(migrated.rotation[11].id==SceneId::InfraWorld&&migrated.rotation[12].id==SceneId::InternetHealth&&!migrated.rotation[12].enabled);
  for(size_t oldCount:{size_t(10),size_t(11),size_t(12)}){
    JsonDocument old;assert(!deserializeJson(old,roundTrip));auto oldEntries=old["rotation"].as<JsonArray>();while(oldEntries.size()>oldCount)oldEntries.remove(oldEntries.size()-1);
    std::string oldJson;serializeJson(old,oldJson);Settings converted;assert(decodeSettings(oldJson.data(),oldJson.size(),converted));
    assert(converted.rotation.size()==13&&converted.rotation[12].id==SceneId::InternetHealth&&!converted.rotation[12].enabled);
    assert(converted.rotation[0].id==SceneId::Clock&&converted.rotation[0].enabled&&converted.rotation[0].seconds==60);
    assert(converted.rotation[9].id==SceneId::Cost&&converted.rotation[10].id==SceneId::Infra&&converted.rotation[11].id==SceneId::InfraWorld);
  }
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
