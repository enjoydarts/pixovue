#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>

#include "CellularUi.hpp"
#include "SettingsStore.hpp"
#include "SmartSettingsControls.hpp"
#include "PortraitSettings.hpp"
#include "PortraitWifiSettings.hpp"

using namespace pixovue;
static void displayOrientationSettings(const Settings& defaults) {
  using Orientation = DisplayOrientation;
  using namespace display_orientation_controls;
  assert(Settings{}.displayOrientation==Orientation::Auto);
  assert(defaults.displayOrientation==Orientation::Landscape0);
  SettingsStore store;
  assert(store.load().displayOrientation==Orientation::Auto);
  assert(store.load(true).displayOrientation==Orientation::Landscape0);

  Settings saved=defaults;
  const Orientation modes[]{Orientation::Landscape0,Orientation::Portrait90,Orientation::Landscape180,
                            Orientation::Portrait270,Orientation::Auto};
  for (const auto mode:modes) {
    saved.displayOrientation=mode;
    assert(store.save(saved));
    assert(store.load(true).displayOrientation==mode);
    JsonDocument exported;
    encodeSettings(saved,exported);
    assert(exported["displayOrientation"]==displayOrientationName(mode));
    std::string json;
    serializeJson(exported,json);
    Settings imported;
    assert(decodeSettings(json.data(),json.size(),imported));
    assert(imported.displayOrientation==mode);
  }

  JsonDocument exported;
  encodeSettings(saved,exported);
  const auto checkFallback=[&]() {
    std::string json;
    serializeJson(exported,json);
    Settings imported;
    assert(decodeSettings(json.data(),json.size(),imported));
    assert(imported.displayOrientation==Orientation::Landscape0);
    assert(imported.brightnessPct==saved.brightnessPct);
  };
  exported["displayOrientation"]="portrait";
  checkFallback();
  exported["displayOrientation"]=90;
  checkFallback();
  exported.remove("displayOrientation");
  checkFallback();

  Settings draft=saved;
  draft.brightnessPct=81;
  Preview preview;
  constexpr uint32_t start=UINT32_MAX-500;
  assert(preview.select(draft.displayOrientation,saved.displayOrientation,Orientation::Portrait90,
                        Orientation::Landscape180,start));
  assert(preview.active() && preview.secondsLeft(start)==15);
  assert(!preview.expire(draft.displayOrientation,saved.displayOrientation,start+14999));
  assert(draft.displayOrientation==Orientation::Portrait90);
  assert(preview.expire(draft.displayOrientation,saved.displayOrientation,start+15000));
  assert(draft.displayOrientation==Orientation::Auto && draft.brightnessPct==81);
  assert(preview.previousEffective()==Orientation::Landscape180);
  assert(preview.select(draft.displayOrientation,saved.displayOrientation,Orientation::Portrait270,
                        Orientation::Landscape0,2));
  assert(preview.select(draft.displayOrientation,saved.displayOrientation,Orientation::Portrait90,
                        Orientation::Portrait270,3));
  assert(preview.previousEffective()==Orientation::Landscape0);
  assert(preview.revert(draft.displayOrientation,saved.displayOrientation));
  assert(draft.displayOrientation==Orientation::Auto && draft.brightnessPct==81);
  assert(preview.select(draft.displayOrientation,saved.displayOrientation,Orientation::Portrait270,
                        Orientation::Landscape0,4));
  preview.confirm();
  assert(!preview.expire(draft.displayOrientation,saved.displayOrientation,25000));
  assert(draft.displayOrientation==Orientation::Portrait270);

  const auto original=store.load();
  Preferences::failKey="active";
  assert(!store.save(draft));
  Preferences::failKey.clear();
  assert(store.load().displayOrientation==original.displayOrientation);
  assert(store.load().brightnessPct==original.brightnessPct);
  assert(store.save(draft));
  assert(store.load().displayOrientation==Orientation::Portrait270);
  assert(store.load().brightnessPct==81);
  assert(store.reset());
  Preferences::values["pixovue/active"]={99};
  assert(store.load().displayOrientation==Orientation::Landscape0);
  assert(store.reset());
  assert(store.load().displayOrientation==Orientation::Auto);

  for (bool portrait:{false,true}) {
    const auto fix=portrait_settings::center(shortcutRect(portrait));
    assert(actionAt(portrait,fix.x,fix.y)==Action::FixCurrent);
    for (unsigned i=0;i<5;++i) {
      const auto point=portrait_settings::center(choiceRect(portrait,i));
      assert(selection(actionAt(portrait,point.x,point.y),Orientation::Portrait270)==modes[(i+4)%5]);
    }
    const auto save=portrait_settings::center(footerRect(portrait,2));
    const auto revert=portrait_settings::center(footerRect(portrait,3));
    assert(actionAt(portrait,save.x,save.y)==Action::Save);
    assert(actionAt(portrait,revert.x,revert.y)==Action::Revert);
  }
}

static void landscapeRotationAndDiscard() {
  using namespace settings_navigation;
  for(int index=0;index<int(kRotationCount);++index){
    const bool second=index>=kRowsPerPage;
    for(auto action:{RotationAction::Toggle,RotationAction::Decrease,RotationAction::Increase,
                     RotationAction::MoveUp,RotationAction::MoveDown}){
      const auto area=settings_style::rotationChoice(index,action);
      const auto center=portrait_settings::center(area);
      const auto hit=settings_style::rotationTouch(center.x,center.y,second);
      assert(hit.row==index && hit.action==action);
      if(action!=RotationAction::Toggle)assert(area.w>=44 && area.h>=44);
    }
  }
  for(bool portrait:{false,true}){
    const auto keep=settings_style::discardChoice(portrait,false), discard=settings_style::discardChoice(portrait,true);
    assert(keep.x+keep.w==discard.x && keep.h>=44 && discard.h>=44);
  }
  const auto control=portrait_settings::center(settings_style::adjustmentBox(settings_style::settingRow(0,3),true));
  const auto night=settings_style::landscapeTouch(1,control.x,control.y);
  assert(settings_style::adjustments[3].contains(night.x,night.y));
  for(int page:{5,6}){
    const int rows=page==6?4:6;
    for(int level=0;level<4;++level)for(bool plus:{false,true}){
      const int index=level+2;
      const auto location=portrait_settings::center(settings_style::adjustmentBox(
          settings_style::settingRow(index/rows,index%rows),plus));
      const auto mapped=settings_style::landscapeTouch(page,location.x,location.y);
      const auto action=audio_controls::hitAt(mapped.x,mapped.y);
      assert(action && action.row==level/2 && action.column==level%2 && action.delta==(plus?5:-5));
    }
  }
  for(int i=0;i<15;++i){
    const auto expected=settings_style::gallerySettingPoint(i);
    const auto horizontal=portrait_settings::center(settings_style::galleryRow(false,i));
    const auto vertical=portrait_settings::center(settings_style::galleryRow(true,i));
    const auto landscape=settings_style::landscapeTouch(13,horizontal.x,horizontal.y);
    const auto portrait=portrait_settings::mapTouch(13,vertical.x,vertical.y,Settings{});
    const auto action=settings_navigation::gallerySettingActionAt(expected.x,expected.y);
    assert(action!=GallerySettingAction::None);
    assert(settings_navigation::gallerySettingActionAt(landscape.x,landscape.y)==action);
    assert(settings_navigation::gallerySettingActionAt(portrait.x,portrait.y)==action);
  }
  const miruba::WifiAccessPoint unsecured{"Legacy Setup",-72,false,false,true};
  assert(miruba::portrait_wifi::protectionText(unsecured)=="オープン ・ 非対応");
}

static void portraitSettingsInput(const Settings& defaults) {
  using namespace portrait_settings;
  const auto touch = [&](int page, Rect box, bool modal = false) {
    const auto point = center(box);
    return mapTouch(page, point.x, point.y, defaults, modal);
  };
  for (const bool second : {false,true}) {
    const int first = second ? settings_navigation::kRowsPerPage : 0;
    for (int i=0;i<settings_navigation::kRowsPerPage && first+i<int(kRotationCount);++i) {
      const auto sceneRow = row(i,148,75,68);
      const auto scene = mapTouch(second?11:0,80,sceneRow.y+sceneRow.h/2,defaults);
      assert(settings_navigation::rotationActionAt(scene.x,scene.y,800,second).row==first+i);
      assert(sceneRow.y+sceneRow.h<kFooterTop);
    }
  }
  const auto save=mapTouch(9,80,kFooterTop+12,defaults);
  assert(settings_navigation::footerActionAt(save.x,save.y,800)==0);
  const auto install=touch(7,settings_style::footerBox(true,7,1));
  assert(home::update::install.contains(install.x,install.y));
  const auto confirm=touch(7,settings_style::updateDecision(true,false),true);
  const auto modalFooter=mapTouch(7,20,kFooterTop+12,defaults,true);
  assert(home::update::confirm.contains(confirm.x,confirm.y));
  assert(modalFooter.x<0);
  assert(touch(7,row(1,364),true).x<0);
  const auto close=portrait_settings::center(profileChoice(true,3));
  const auto profileClose=profileTouch(true,close.x,close.y);
  assert(home::closeRegion.contains(profileClose.x,profileClose.y));
  for (const auto page:{settings_navigation::kCommunicationPage,settings_navigation::kLocationPage}) {
    const auto footer=touch(page,settings_style::footerBox(true,page,page==16?2:0));
    assert(settings_navigation::footerActionAt(footer.x,footer.y,800)==0);
    const auto status=mapTouch(page,80,748,defaults);
    if(page==settings_navigation::kCommunicationPage) {
      const auto expected=cellular::ui::control(2,false,page);
      assert(status.x==expected.x+expected.w/2 && status.y==expected.y+expected.h/2);
    } else assert(status.x<0);
    assert(settings_navigation::footerActionAt(status.x,status.y,800)<0);
    const int rows=page==settings_navigation::kCommunicationPage?6:4;
    for(int i=0;i<rows;++i) {
      const auto portrait=page!=16?home::Rect{48,576+76*i,704,64}:
          i==0?settings_style::locationModeChoice(true):i==2?settings_style::locationStopChoice(true):
          settings_style::footerBox(true,page,i==1?0:1);
      const auto landscape=cellular::ui::control(i,false,page);
      const auto mapped=touch(page,page==15&&i==3?cellular::ui::monthlyLimitStep(true):portrait);
      assert(landscape.contains(mapped.x,mapped.y));
      assert(settings_navigation::footerActionAt(mapped.x,mapped.y,800)<0);
    }
  }
  auto draft=defaults.cellular;
  const auto less=touch(15,cellular::ui::monthlyLimitStep(false));
  const auto more=touch(15,cellular::ui::monthlyLimitStep(true));
  draft.monthlyLimitBytes=2'000'000'000;
  assert(cellular::ui::edit(15,less.x,less.y,draft)==cellular::ui::Action::Changed);
  assert(draft.monthlyLimitBytes==1'000'000'000);
  assert(cellular::ui::edit(15,more.x,more.y,draft)==cellular::ui::Action::Changed);
  assert(draft.monthlyLimitBytes==2'000'000'000);
  const auto communication=cellular::ui::control(5,true);
  const auto location=cellular::ui::control(3,true,settings_navigation::kLocationPage);
  assert(cellular::ui::edit(settings_navigation::kCommunicationPage,communication.x+2,communication.y+1,draft,true)==cellular::ui::Action::PauseLte);
  assert(cellular::ui::edit(settings_navigation::kLocationPage,location.x+2,location.y+1,draft,true)==cellular::ui::Action::ToggleLocationDetails);

  namespace wifi=miruba::portrait_wifi;
  for(bool symbols:{false,true})wifi::eachKey(true,symbols,[&](const wifi::Key& item){
    const auto key=item.box;
    assert(key.x>=36&&key.x+key.w<=764&&key.y>=wifi::kPasswordField.y+wifi::kPasswordField.h);
    assert(key.w>=56&&key.h>=56&&key.y+key.h<wifi::passwordFooter(true,0).y);
  });
  for(bool portrait:{false,true}){
    auto draft=defaults;
    const auto number=settings_style::smartNumberRow(8,portrait,8);
    const auto less=center(settings_style::adjustmentBox(number,false));
    const auto more=center(settings_style::adjustmentBox(number,true));
    assert(settings_style::adjustSmartAt(draft,8,portrait,less.x,less.y));
    assert(draft.smartRotation.maxPriorityConsecutive==1);
    assert(settings_style::adjustSmartAt(draft,8,portrait,more.x,more.y));
    assert(draft.smartRotation.maxPriorityConsecutive==defaults.smartRotation.maxPriorityConsecutive);
  }
  const auto lastNetwork=wifi::listRow(wifi::kVisibleNetworks-1);
  assert(lastNetwork.y+lastNetwork.h<wifi::kBack.y);
}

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
  displayOrientationSettings(defaults);
  landscapeRotationAndDiscard();
  portraitSettingsInput(defaults);
  using namespace pixovue::cellular;
  assert(defaults.cellular.mode == LinkMode::WifiOnly && defaults.cellular.gnssMode == GnssMode::Off);
  assert(!defaults.cellular.configured() && !defaults.cellular.roamingAllowed);
  using ui::FixState;
  assert(ui::fixWithHistory(FixState::Unknown, true, 1200) == FixState::Current);
  assert(ui::fixWithHistory(FixState::Unknown, true, 1201) == FixState::Previous);
  assert(ui::fixWithHistory(FixState::NoFix, true, 1) == FixState::Previous);
  assert(ui::fixWithHistory(FixState::NoFix, false, 0) == FixState::NoFix);
  assert(ui::fixWithHistory(FixState::Locating, true, 1) == FixState::Locating);
  assert(std::string_view(ui::usageLabel(ui::UsageState::Warning)).find("警告") != std::string_view::npos);
  assert(std::string_view(ui::usageLabel(ui::UsageState::Restricted)).find("通信制限") != std::string_view::npos);
  {
    Settings next = defaults;
    next.cellular.mode = LinkMode::Automatic;
    next.cellular.gnssMode = GnssMode::Periodic;
    next.cellular.preset = ApnPreset::ExciteFit;
    assert(std::strcmp(next.cellular.apn(), "vmobile.jp") == 0);
    next.cellular.preset = ApnPreset::Custom;
    std::strcpy(next.cellular.customApn, "example.test-apn");
    next.cellular.monthlyLimitBytes = 3'000'000'000;
    next.cellular.roamingAllowed = next.cellular.fitLimit = true;
    assert(valid(next));

    JsonDocument doc;
    encodeSettings(next, doc);
    std::string wire;
    serializeJson(doc, wire);
    Settings restored;
    assert(decodeSettings(wire.data(), wire.size(), restored));
    assert(restored.cellular.mode == LinkMode::Automatic && restored.cellular.gnssMode == GnssMode::Periodic);
    assert(std::strcmp(restored.cellular.apn(), "example.test-apn") == 0);
    assert(restored.cellular.monthlyLimitBytes == 3'000'000'000 && restored.cellular.fitLimit);
    doc["cellular"]["customApn"] = "bad\"apn";
    wire.clear();
    serializeJson(doc, wire);
    assert(!decodeSettings(wire.data(), wire.size(), restored));
    doc["cellular"]["customApn"] = "valid.apn";
    doc["cellular"]["password"] = "fixture-secret";
    wire.clear();
    serializeJson(doc, wire);
    assert(!decodeSettings(wire.data(), wire.size(), restored));

    SettingsStore cellularStore;
    const char credentialCommand[] = R"({"method":"chap","password":"","username":null})";
    assert(cellularStore.setCellularAuthentication(credentialCommand, sizeof(credentialCommand) - 1));
    auto credentials = cellularStore.loadCellularCredentials();
    assert(credentials.method == AuthMethod::Chap && !credentials.usernameValue());
    assert(credentials.passwordValue() && !credentials.passwordValue()[0]);
    const char secretCommand[] = R"({"method":"pap","username":"fixture-username","password":"fixture-secret"})";
    assert(cellularStore.setCellularAuthentication(secretCommand, sizeof(secretCommand) - 1));
    const char invalidCommand[] = R"({"username":"bad\rinput"})";
    const char invalidEmbeddedNul[] = R"({"password":"bad\u0000input"})";
    assert(!cellularStore.setCellularAuthentication(invalidCommand, sizeof(invalidCommand) - 1));
    assert(!cellularStore.setCellularAuthentication(invalidEmbeddedNul, sizeof(invalidEmbeddedNul) - 1));
    assert(cellularStore.save(next));

    auto draft = cellularStore.load();
    const auto comm0=ui::control(0,false,settings_navigation::kCommunicationPage);
    const auto comm5=ui::control(5,false,settings_navigation::kCommunicationPage);
    const auto location1=ui::control(1,false,settings_navigation::kLocationPage);
    const auto location3=ui::control(3,false,settings_navigation::kLocationPage);
    assert(ui::edit(settings_navigation::kCommunicationPage,comm0.x+2,comm0.y+2,draft.cellular) == ui::Action::Changed);
    assert(draft.cellular.mode == LinkMode::LteOnly && cellularStore.load().cellular.mode == LinkMode::Automatic);
    assert(ui::edit(settings_navigation::kCommunicationPage,comm5.x+2,comm5.y+2,draft.cellular) == ui::Action::PauseLte);
    assert(draft.cellular.ltePaused && !cellularStore.load().cellular.ltePaused);
    assert(ui::edit(settings_navigation::kLocationPage,location1.x+2,location1.y+2,draft.cellular) == ui::Action::LocateOnce);
    assert(ui::edit(settings_navigation::kLocationPage,location3.x+2,location3.y+2,draft.cellular) == ui::Action::ToggleLocationDetails);
    assert(cellularStore.save(draft));
    assert(cellularStore.load().cellular.ltePaused);
    credentials = cellularStore.loadCellularCredentials();
    assert(std::strcmp(credentials.usernameValue(), "fixture-username") == 0);
    assert(std::strcmp(credentials.passwordValue(), "fixture-secret") == 0);
    for (const auto& entry : Preferences::values) {
      if (entry.first == "pixovue/lte-auth") continue;
      const std::string bytes(entry.second.begin(), entry.second.end());
      assert(bytes.find("fixture-secret") == std::string::npos);
      assert(bytes.find("fixture-username") == std::string::npos);
    }
    assert(cellularStore.setCellularAuthentication("CLEAR", 5));
    assert(!cellularStore.loadCellularCredentials().passwordValue());
    assert(cellularStore.setCellularAuthentication(secretCommand, sizeof(secretCommand) - 1));
    assert(cellularStore.reset());
    assert(!cellularStore.loadCellularCredentials().passwordValue());
    assert(cellularStore.load().cellular.mode == LinkMode::WifiOnly);

    Config savedCellular;
    savedCellular.mode = LinkMode::LteOnly;
    assert(!cellularStore.readActiveCellular(savedCellular));
    assert(savedCellular.mode == LinkMode::LteOnly);
    next.cellular.mode = LinkMode::WifiOnly;
    next.cellular.ltePaused = true;
    assert(cellularStore.save(next));
    assert(cellularStore.readActiveCellular(savedCellular));
    assert(savedCellular.mode == LinkMode::WifiOnly);

    next.cellular.mode = LinkMode::Automatic;
    assert(cellularStore.save(next));
    assert(cellularStore.readActiveCellular(savedCellular));
    assert(savedCellular.mode == LinkMode::Automatic && savedCellular.gnssMode == GnssMode::Periodic);
    assert(savedCellular.preset == ApnPreset::Custom && std::strcmp(savedCellular.apn(), "example.test-apn") == 0);
    assert(savedCellular.monthlyLimitBytes == 3'000'000'000);
    assert(savedCellular.roamingAllowed && savedCellular.fitLimit && savedCellular.ltePaused);

    const bool activeA = Preferences::values.at("pixovue/active")[0] == 1;
    Preferences::values[activeA ? "pixovue/xa" : "pixovue/xb"] = {0};
    const auto corruptStore = Preferences::values;
    assert(!cellularStore.readActiveCellular(savedCellular));
    assert(savedCellular.mode == LinkMode::Automatic && savedCellular.ltePaused);
    assert(Preferences::values == corruptStore);
    assert(cellularStore.reset());
  }
  Settings profiles=defaults;
  profiles.smartRotation.profilesEnabled=true;profiles.smartRotation.profile=SmartProfile::Work;
  profiles.smartRotation.untilEpoch=1798180000;profiles.journeyExtras=true;profiles.journeyElevation=true;
  profiles.costBudgetUsd=200; profiles.rotation.back().enabled=true;
  JsonDocument serviceDoc;encodeSettings(profiles,serviceDoc);
  std::string serviceJson;serializeJson(serviceDoc,serviceJson);Settings loaded;
  assert(decodeSettings(serviceJson.data(),serviceJson.size(),loaded));
  assert(loaded.smartRotation.profile==SmartProfile::Work&&loaded.smartRotation.untilEpoch==1798180000);
  assert(loaded.journeyExtras&&loaded.journeyElevation&&loaded.costBudgetUsd==200&&loaded.rotation.back().enabled);
  serviceDoc["services"]["profile"]=255;serviceJson.clear();serializeJson(serviceDoc,serviceJson);
  assert(!decodeSettings(serviceJson.data(),serviceJson.size(),loaded));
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
  defaults.daily.indoorWeatherSameSite=true;
  std::strcpy(defaults.daily.indoorSiteId,"1234567890abcdef");
  defaults.daily.transitAutoRegion=false;
  defaults.daily.fuelAutoPrefecture=false;
  strlcpy(defaults.daily.transitFixedRegion,"13",sizeof(defaults.daily.transitFixedRegion));
  strlcpy(defaults.daily.fuelFixedPrefecture,"47",sizeof(defaults.daily.fuelFixedPrefecture));
  defaults.smartRotation.outdoorForecastThreshold=31;
  defaults.gallery.enabled=true;
  assert(!defaults.spaceWeatherAlerts.pollingEnabled&&!defaults.spaceWeatherAlerts.visualInterruptEnabled);
  assert(!defaults.spaceWeatherAlerts.nightPolling&&!defaults.spaceWeatherAlerts.soundEnabled);
  assert(defaults.spaceWeatherAlerts.soundVolumePct==20&&defaults.spaceWeatherAlerts.nightVolumePct==0);
  defaults.spaceWeatherAlerts.pollingEnabled=true;defaults.spaceWeatherAlerts.visualInterruptEnabled=true;
  defaults.spaceWeatherAlerts.nightPolling=true;defaults.spaceWeatherAlerts.soundEnabled=true;
  defaults.spaceWeatherAlerts.soundVolumePct=65;defaults.spaceWeatherAlerts.nightVolumePct=15;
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
  assert(restored.daily.indoorWeatherSameSite);
  assert(!std::strcmp(restored.daily.indoorSiteId,"1234567890abcdef"));
  assert(!restored.daily.transitAutoRegion&&!restored.daily.fuelAutoPrefecture);
  assert(!strcmp(restored.daily.transitFixedRegion,"13")&&!strcmp(restored.daily.fuelFixedPrefecture,"47"));
  assert(restored.smartRotation.outdoorForecastThreshold==31);
  assert(restored.gallery.enabled&&restored.gallery.theme==GalleryTheme::JapaneseHeritage&&restored.gallery.viewMode==GalleryViewMode::Curator);
  assert(encoded["gallery"]["theme"]=="japanese-heritage");
  assert(encoded["gallery"]["masterpieces"].isNull());
  assert(restored.gallery.artworkIntervalSeconds==3600&&restored.gallery.providerMask==0xa5&&restored.gallery.translateJapanese&&restored.gallery.showClock);
  assert(restored.spaceWeatherAlerts.pollingEnabled&&restored.spaceWeatherAlerts.visualInterruptEnabled&&restored.spaceWeatherAlerts.nightPolling&&restored.spaceWeatherAlerts.soundEnabled);
  assert(restored.spaceWeatherAlerts.soundVolumePct==65&&restored.spaceWeatherAlerts.nightVolumePct==15);
  assert(restored.rotation.size() == 24 && restored.rotation[9].id == SceneId::Cost && restored.rotation[9].enabled);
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
  preGalleryDoc["dailyRotationExtensions"].as<JsonArray>().remove(7);
  preGalleryDoc["dailyRotationOrder"].as<JsonArray>().remove(23);
  preGalleryDoc.remove("services");
  std::string v213;serializeJson(preGalleryDoc,v213);Settings migratedV213;
  assert(decodeSettings(v213.data(),v213.size(),migratedV213));
  assert(!migratedV213.journeyExtras&&!migratedV213.journeyElevation&&!migratedV213.smartRotation.profilesEnabled);
  assert(migratedV213.rotation.back().id==SceneId::MyInfra&&!migratedV213.rotation.back().enabled);
  preGalleryDoc["dailyRotationExtensions"].as<JsonArray>().remove(6);
  preGalleryDoc["dailyRotationOrder"].as<JsonArray>().remove(22);
  preGalleryDoc.remove("gallery");
  std::string preGalleryBytes;serializeJson(preGalleryDoc,preGalleryBytes);
  Settings preGallerySettings;assert(decodeSettings(preGalleryBytes.data(),preGalleryBytes.size(),preGallerySettings));
  assert(preGallerySettings.rotation[22].id==SceneId::Gallery&&!preGallerySettings.gallery.enabled);
  assert(encoded["rotation"].as<JsonArrayConst>().size() == 13);
  assert(encoded["rotationExtensions"].as<JsonArrayConst>().size() == 3);
  assert(encoded["dailyRotationExtensions"].as<JsonArrayConst>().size() == 8);
  assert(encoded["rotationOrder"].as<JsonArrayConst>().size() == 16);
  assert(encoded["dailyRotationOrder"].as<JsonArrayConst>().size() == 24);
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
    assert(converted.rotation.size()==24&&converted.rotation[12].id==SceneId::InternetHealth&&!converted.rotation[12].enabled);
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
  applyGallerySettingAction(galleryActions,GallerySettingAction::NextTheme);
  assert(galleryActions.gallery.theme==GalleryTheme::Masterpieces);
  galleryActions.gallery.theme=GalleryTheme::Masterpieces;
  JsonDocument masterpiecesEncoded;encodeSettings(galleryActions,masterpiecesEncoded);
  assert(masterpiecesEncoded["gallery"]["theme"]=="fine-art");
  assert(masterpiecesEncoded["gallery"]["masterpieces"]==true);
  std::string masterpiecesJson;serializeJson(masterpiecesEncoded,masterpiecesJson);
  Settings masterpiecesRestored;
  assert(decodeSettings(masterpiecesJson.data(),masterpiecesJson.size(),masterpiecesRestored));
  assert(masterpiecesRestored.gallery.theme==GalleryTheme::Masterpieces);
  applyGallerySettingAction(galleryActions,GallerySettingAction::NextTheme);
  assert(galleryActions.gallery.theme==GalleryTheme::FineArt);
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
  assert(store.load().daily.indoorWeatherSameSite);
  assert(!std::strcmp(store.load().daily.indoorSiteId,"1234567890abcdef"));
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
  preDualDoc.remove("cellular");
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
  assert(migratedPreDual.cellular.mode == LinkMode::WifiOnly && !migratedPreDual.cellular.configured());
  assert(Preferences::values["pixovue/b"].size()<=2048);
  Preferences migrationCheck;
  assert(migrationCheck.begin("pixovue",true));
  assert(migrationCheck.getUChar("active",0)==2);
  migrationCheck.end();
  std::cout << "settings: ok\n";
}
