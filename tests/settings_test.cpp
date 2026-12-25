#include <cassert>
#include <cstring>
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
  Settings invalidRegion=defaults;
  invalidRegion.daily.transitFixedRegion[0]='1';
  invalidRegion.daily.transitFixedRegion[1]='3';
  invalidRegion.daily.transitFixedRegion[2]='x';
  assert(!valid(invalidRegion));
  assert(defaults.brightnessPct == 55 && defaults.rotation[5].enabled && !defaults.rotation[6].enabled);
  assert(!defaults.rotation[20].enabled && !defaults.rotation[21].enabled);
  assert(!defaults.disaster.tsunamiWarningSound&&!defaults.disaster.tsunamiAdvisorySound);
  assert(defaults.disaster.tsunamiWarningDay==40&&defaults.disaster.tsunamiWarningNight==25);
  defaults.disaster.tsunamiWarningSound=true;
  defaults.disaster.tsunamiAdvisoryNight=17;
  strlcpy(defaults.daily.costSeriesId,"東京都・生鮮野菜",sizeof(defaults.daily.costSeriesId));
  defaults.daily.transitAutoRegion=false;
  defaults.daily.fuelAutoPrefecture=false;
  strlcpy(defaults.daily.transitFixedRegion,"13",sizeof(defaults.daily.transitFixedRegion));
  strlcpy(defaults.daily.fuelFixedPrefecture,"47",sizeof(defaults.daily.fuelFixedPrefecture));
  defaults.smartRotation.outdoorForecastThreshold=31;
  defaults.gallery.enabled=true;
  defaults.gallery.theme=GalleryTheme::JapaneseHeritage;
  defaults.gallery.viewMode=GalleryViewMode::Curator;
  defaults.gallery.artworkIntervalSeconds=3600;
  defaults.gallery.providerMask=0xa5;
  JsonDocument encoded;
  encodeSettings(defaults, encoded);
  std::string roundTrip;
  serializeJson(encoded, roundTrip);
  Settings restored;
  assert(decodeSettings(roundTrip.data(), roundTrip.size(), restored));
  assert(restored.disaster.tsunamiWarningSound&&restored.disaster.tsunamiAdvisoryNight==17);
  assert(!strcmp(restored.daily.costSeriesId,"東京都・生鮮野菜"));
  assert(!restored.daily.transitAutoRegion&&!restored.daily.fuelAutoPrefecture);
  assert(!strcmp(restored.daily.transitFixedRegion,"13")&&!strcmp(restored.daily.fuelFixedPrefecture,"47"));
  assert(restored.smartRotation.outdoorForecastThreshold==31);
  assert(restored.gallery.enabled&&restored.gallery.theme==GalleryTheme::JapaneseHeritage&&restored.gallery.viewMode==GalleryViewMode::Curator);
  assert(restored.gallery.artworkIntervalSeconds==3600&&restored.gallery.providerMask==0xa5&&restored.gallery.translateJapanese&&restored.gallery.showClock);
  assert(restored.rotation.size() == 23 && restored.rotation[9].id == SceneId::Cost && restored.rotation[9].enabled);
  assert(restored.rotation[12].id==SceneId::InternetHealth&&!restored.rotation[12].enabled&&restored.rotation[12].seconds==30);
  assert(restored.rotation[13].id==SceneId::Earth&&!restored.rotation[13].enabled);
  assert(restored.rotation[14].id==SceneId::AirQuality&&!restored.rotation[14].enabled);
  assert(restored.rotation[15].id==SceneId::SpaceWeather&&!restored.rotation[15].enabled);
  assert(restored.rotation[16].id==SceneId::Transit&&!restored.rotation[16].enabled);
  assert(restored.rotation[17].id==SceneId::FuelPrices&&!restored.rotation[17].enabled);
  assert(restored.rotation[18].id==SceneId::CostOfLiving&&!restored.rotation[18].enabled);
  assert(restored.rotation[19].id==SceneId::OutdoorConditions&&!restored.rotation[19].enabled);
  assert(restored.rotation[20].id==SceneId::Satellite&&!restored.rotation[20].enabled);
  assert(restored.rotation[21].id==SceneId::DayNight&&!restored.rotation[21].enabled);
  assert(restored.rotation[22].id==SceneId::Gallery&&!restored.rotation[22].enabled);
  JsonDocument preGalleryDoc;encodeSettings(defaults,preGalleryDoc);
  preGalleryDoc["dailyRotationExtensions"].as<JsonArray>().remove(6);
  preGalleryDoc["dailyRotationOrder"].as<JsonArray>().remove(22);
  preGalleryDoc.remove("gallery");
  std::string preGalleryBytes;serializeJson(preGalleryDoc,preGalleryBytes);
  Settings preGallerySettings;assert(decodeSettings(preGalleryBytes.data(),preGalleryBytes.size(),preGallerySettings));
  assert(preGallerySettings.rotation[22].id==SceneId::Gallery&&!preGallerySettings.gallery.enabled);
  assert(encoded["rotation"].as<JsonArrayConst>().size() == 13);
  assert(encoded["rotationExtensions"].as<JsonArrayConst>().size() == 3);
  assert(encoded["dailyRotationExtensions"].as<JsonArrayConst>().size() == 7);
  assert(encoded["rotationOrder"].as<JsonArrayConst>().size() == 16);
  assert(encoded["dailyRotationOrder"].as<JsonArrayConst>().size() == 23);
  JsonDocument baseEncoded;encodeLegacySettings(defaults,baseEncoded);std::string baseJson;serializeJson(baseEncoded,baseJson);
  assert(baseJson.size()<=2048&&baseEncoded["rotation"].as<JsonArrayConst>().size()==13);
  assert(baseEncoded["rotationExtensions"].as<JsonArrayConst>().size()==3);
  assert(baseEncoded["smartRotation"].isNull()&&baseEncoded["transit"].isNull()&&baseEncoded["dailyRotationOrder"].isNull());
  Settings baseRestored;assert(decodeSettings(baseJson.data(),baseJson.size(),baseRestored));
  assert(baseRestored.brightnessPct==defaults.brightnessPct&&baseRestored.rotation[12].id==SceneId::InternetHealth);
  JsonDocument legacyDoc;
  assert(!deserializeJson(legacyDoc, roundTrip));
  legacyDoc.remove("rotationExtensions");
  legacyDoc.remove("rotationOrder");
  legacyDoc.remove("dailyRotationExtensions");
  legacyDoc.remove("dailyRotationOrder");
  legacyDoc["rotation"].as<JsonArray>().remove(12);
  std::string legacy; serializeJson(legacyDoc, legacy);
  Settings migrated;
  assert(decodeSettings(legacy.data(), legacy.size(), migrated));
  assert(migrated.rotation[8].id == SceneId::Astronomy && migrated.rotation[9].id == SceneId::Cost && migrated.rotation[9].enabled);
  assert(migrated.rotation[11].id==SceneId::InfraWorld&&migrated.rotation[12].id==SceneId::InternetHealth&&!migrated.rotation[12].enabled);
  for(size_t oldCount:{size_t(10),size_t(11),size_t(12)}){
    JsonDocument old;assert(!deserializeJson(old,roundTrip));old.remove("rotationExtensions");old.remove("rotationOrder");old.remove("dailyRotationExtensions");old.remove("dailyRotationOrder");auto oldEntries=old["rotation"].as<JsonArray>();while(oldEntries.size()>oldCount)oldEntries.remove(oldEntries.size()-1);
    std::string oldJson;serializeJson(old,oldJson);Settings converted;assert(decodeSettings(oldJson.data(),oldJson.size(),converted));
    assert(converted.rotation.size()==23&&converted.rotation[12].id==SceneId::InternetHealth&&!converted.rotation[12].enabled);
    assert(converted.rotation[0].id==SceneId::Clock&&converted.rotation[0].enabled&&converted.rotation[0].seconds==60);
    assert(converted.rotation[9].id==SceneId::Cost&&converted.rotation[10].id==SceneId::Infra&&converted.rotation[11].id==SceneId::InfraWorld);
  }
  // Old full settings had 20 rotation entries. New Earth views inherit the old Earth enabled state.
  for (bool earthEnabled : {false, true}) {
    JsonDocument oldEarthDoc;
    encodeSettings(defaults, oldEarthDoc);
    oldEarthDoc["rotationExtensions"][0]["enabled"] = earthEnabled;
    auto oldDaily = oldEarthDoc["dailyRotationExtensions"].as<JsonArray>();
    while (oldDaily.size() > 4) oldDaily.remove(oldDaily.size() - 1);
    auto oldDailyOrder = oldEarthDoc["dailyRotationOrder"].as<JsonArray>();
    while (oldDailyOrder.size() > 20) oldDailyOrder.remove(oldDailyOrder.size() - 1);
    std::string oldEarthJson;
    serializeJson(oldEarthDoc, oldEarthJson);
    Settings migratedEarth;
    assert(decodeSettings(oldEarthJson.data(), oldEarthJson.size(), migratedEarth));
    assert(migratedEarth.rotation[13].enabled == earthEnabled);
    assert(migratedEarth.rotation[20].id == SceneId::Satellite && migratedEarth.rotation[20].enabled == earthEnabled);
    assert(migratedEarth.rotation[21].id == SceneId::DayNight && migratedEarth.rotation[21].enabled == earthEnabled);
    assert(migratedEarth.rotation[22].id == SceneId::Gallery&&!migratedEarth.rotation[22].enabled);
  }
  assert(restored.smartRotation.enabled == false);
  Settings galleryActions=restored;
  applyGallerySettingAction(galleryActions,GallerySettingAction::NextTheme);
  assert(galleryActions.gallery.theme==GalleryTheme::Mixed);
  applyGallerySettingAction(galleryActions,GallerySettingAction::NextInterval);
  assert(galleryActions.gallery.artworkIntervalSeconds==10800);
  applyGallerySettingAction(galleryActions,GallerySettingAction::ToggleProvider7);
  assert((galleryActions.gallery.providerMask&0x80)==0);
  assert(settings_navigation::gallerySettingActionAt(200,180)==GallerySettingAction::ToggleEnabled);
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
  assert(smartRestored.smartRotation.outdoorForecastThreshold==31);
  JsonDocument invalidDaily;
  assert(!deserializeJson(invalidDaily,smartJson));
  invalidDaily["transit"]["fixedRegion"]="48";
  std::string invalidDailyJson;serializeJson(invalidDaily,invalidDailyJson);
  assert(!decodeSettings(invalidDailyJson.data(),invalidDailyJson.size(),smartRestored));
  encoded["schemaVersion"] = 2;
  roundTrip.clear();
  serializeJson(encoded, roundTrip);
  assert(!decodeSettings(roundTrip.data(), roundTrip.size(), restored));
  assert(!decodeSettings("{broken", 7, restored));
  SettingsStore store;
  assert(store.load().brightnessPct == 55);
  // Seed a committed pair so the recovery path has a protected active slot and
  // a real inactive slot to reclaim.
  assert(store.save(defaults));
  assert(store.save(defaults));
  defaults.brightnessPct = 45;
  Preferences::failNextKey=Preferences::values["pixovue/active"][0]==1?"xb":"xa";
  assert(store.save(defaults));
  if(store.lastSaveAttempt()!=2||strcmp(store.lastSaveStage(),"saved"))std::cerr<<"save stage "<<store.lastSaveStage()<<" attempt "<<unsigned(store.lastSaveAttempt())<<" legacy "<<store.lastLegacyBytes()<<" extension "<<store.lastExtensionBytes()<<"\n";
  assert(store.lastSaveAttempt()==2&&!strcmp(store.lastSaveStage(),"saved"));
  assert(store.lastLegacyBytes()>0&&store.lastLegacyBytes()<=2048);
  assert(store.lastExtensionBytes()>0&&store.lastExtensionBytes()<=4096);
  assert(store.load().brightnessPct == 45);
  assert(Preferences::values["pixovue/a"].size()<=2048);
  assert(Preferences::values["pixovue/xa"].size()<=4096);
  assert(store.load().smartRotation.outdoorForecastThreshold==31);
  assert(!store.load().daily.transitAutoRegion&&!strcmp(store.load().daily.transitFixedRegion,"13"));
  assert(!store.load().daily.fuelAutoPrefecture&&!strcmp(store.load().daily.fuelFixedPrefecture,"47"));
  defaults.brightnessPct = 70;
  Preferences::failKey="active";
  assert(!store.save(defaults));
  assert(store.lastSaveAttempt()==1&&!strcmp(store.lastSaveStage(),"activate-slot"));
  assert(store.load().brightnessPct == 45);
  Preferences::failKey.clear();
  assert(store.save(defaults));
  const uint8_t committedSlot=Preferences::values["pixovue/active"][0];
  Preferences::values[committedSlot==1?"pixovue/b":"pixovue/a"] = {0};
  assert(store.load().brightnessPct == 70);
  Settings legacyEdited=store.load();legacyEdited.brightnessPct=42;JsonDocument oldSettingsDoc;encodeLegacySettings(legacyEdited,oldSettingsDoc);
  std::string oldSettingsBytes;serializeJson(oldSettingsDoc,oldSettingsBytes);assert(oldSettingsBytes.size()<=2048);
  Preferences oldFirmware;assert(oldFirmware.begin("pixovue",false));const uint8_t activeSlot=oldFirmware.getUChar("active",0);const uint8_t oldTarget=activeSlot==1?2:1;
  assert(oldFirmware.putBytes(oldTarget==1?"a":"b",oldSettingsBytes.data(),oldSettingsBytes.size())==oldSettingsBytes.size());
  assert(oldFirmware.putUChar("active",oldTarget)==1);oldFirmware.end();
  const Settings afterRollback=store.load();assert(afterRollback.brightnessPct==42);
  assert(afterRollback.smartRotation.outdoorForecastThreshold==31);
  assert(!afterRollback.daily.transitAutoRegion&&!strcmp(afterRollback.daily.transitFixedRegion,"13"));
  assert(!afterRollback.daily.fuelAutoPrefecture&&!strcmp(afterRollback.daily.fuelFixedPrefecture,"47"));
  Settings largeMigrated=afterRollback;
  largeMigrated.daily.favoriteRouteCount=8;
  for(size_t i=0;i<largeMigrated.daily.favoriteRouteCount;++i){
    std::memset(largeMigrated.daily.favoriteRouteIds[i],static_cast<int>('a'+i),sizeof(largeMigrated.daily.favoriteRouteIds[i])-1);
    largeMigrated.daily.favoriteRouteIds[i][sizeof(largeMigrated.daily.favoriteRouteIds[i])-1]='\0';
  }
  std::memset(largeMigrated.daily.costSeriesId,'x',sizeof(largeMigrated.daily.costSeriesId)-1);
  largeMigrated.daily.costSeriesId[sizeof(largeMigrated.daily.costSeriesId)-1]='\0';
  JsonDocument largeFullDoc;encodeSettings(largeMigrated,largeFullDoc);std::string largeFullJson;serializeJson(largeFullDoc,largeFullJson);
  assert(largeFullJson.size()>4096&&valid(largeMigrated));
  assert(store.save(largeMigrated));
  assert(Preferences::values["pixovue/xa"].size()<=4096);
  Settings maximumLegacy=largeMigrated;
  maximumLegacy.allowHeadlines=false;
  for(auto& entry:maximumLegacy.rotation){entry.seconds=600;if(entry.id==SceneId::News)entry.enabled=false;}
  JsonDocument maximumLegacyDoc;encodeLegacySettings(maximumLegacy,maximumLegacyDoc);
  assert(valid(maximumLegacy));
  assert(measureJson(maximumLegacyDoc)<=2048);
  const Settings largeRestored=store.load();
  assert(largeRestored.gallery.enabled&&largeRestored.gallery.theme==largeMigrated.gallery.theme);
  assert(largeRestored.daily.favoriteRouteCount==8&&!strcmp(largeRestored.daily.favoriteRouteIds[7],largeMigrated.daily.favoriteRouteIds[7]));
  assert(!strcmp(largeRestored.daily.costSeriesId,largeMigrated.daily.costSeriesId));
  size_t pixovueBytes=0;for(const auto& entry:Preferences::values)if(entry.first.rfind("pixovue/",0)==0)pixovueBytes+=entry.second.size();
  assert(pixovueBytes<20480);
  // A legacy-only active slot must protect the useful extension in the
  // inactive slot. Simulate a failed write before any reclaim can happen.
  const auto savedPreferenceValues=Preferences::values;
  for(auto it=Preferences::values.begin();it!=Preferences::values.end();){
    if(it->first.rfind("pixovue/",0)==0)it=Preferences::values.erase(it);else ++it;
  }
  Preferences::failCommit=false;Preferences::failKey.clear();Preferences::failNextKey.clear();
  SettingsStore guardedStore;
  Settings older;older.daily.transitAutoRegion=false;std::strcpy(older.daily.transitFixedRegion,"01");
  assert(guardedStore.save(older));
  Settings newer=older;std::strcpy(newer.daily.transitFixedRegion,"13");
  assert(guardedStore.save(newer));
  Preferences guardPrefs;assert(guardPrefs.begin("pixovue",false));
  assert(guardPrefs.remove("xa")&&guardPrefs.remove("ha"));
  assert(guardPrefs.putUChar("active",1)==1);guardPrefs.end();
  const auto protectedBase=Preferences::values["pixovue/a"];
  const auto protectedInactiveBase=Preferences::values["pixovue/b"];
  const auto protectedExtension=Preferences::values["pixovue/xb"];
  const auto protectedHash=Preferences::values["pixovue/hb"];
  Settings attempted=newer;attempted.brightnessPct=44;
  Preferences::failNextKey="xb";
  assert(!guardedStore.save(attempted));
  assert(guardedStore.lastSaveAttempt()==1&&!strcmp(guardedStore.lastSaveStage(),"reclaim-protected-slot"));
  assert(Preferences::values["pixovue/active"][0]==1);
  assert(Preferences::values["pixovue/a"]==protectedBase);
  assert(Preferences::values["pixovue/b"]==protectedInactiveBase);
  assert(Preferences::values["pixovue/xb"]==protectedExtension);
  assert(Preferences::values["pixovue/hb"]==protectedHash);
  Preferences::values=savedPreferenceValues;
  Preferences common;
  common.begin("t5market", false);
  common.putUChar("active", 1);
  common.end();
  assert(store.reset());
  common.begin("t5market", true);
  assert(common.getUChar("active", 0) == 1);
  common.end();
  assert(store.load().brightnessPct == 55);
  JsonDocument preDualDoc;
  encodeSettings(defaults,preDualDoc);
  std::string preDualJson;
  serializeJson(preDualDoc,preDualJson);
  assert(preDualJson.size()>2048&&preDualJson.size()<=4096);
  Preferences preDual;
  assert(preDual.begin("pixovue",false));
  assert(preDual.putBytes("a",preDualJson.data(),preDualJson.size())==preDualJson.size());
  assert(preDual.putUChar("active",1)==1);
  preDual.end();
  const Settings migratedPreDual=store.load();
  assert(migratedPreDual.smartRotation.outdoorForecastThreshold==31);
  assert(!strcmp(migratedPreDual.daily.transitFixedRegion,"13"));
  assert(Preferences::values["pixovue/b"].size()<=2048);
  Preferences migrationCheck;
  assert(migrationCheck.begin("pixovue",true));
  assert(migrationCheck.getUChar("active",0)==2);
  migrationCheck.end();
  std::cout << "settings: ok\n";
}
