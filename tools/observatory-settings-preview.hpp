#pragma once

#include "CellularUi.hpp"
#include "DisplayOrientationControls.hpp"
#include "SettingsStyle.hpp"
#include "Diagnostic.hpp"
#include "PortraitSettings.hpp"
#include "HomeServicesRender.hpp"

template<class Save>
void observatorySettingsPreviews(Save save) {
  using namespace pixovue;
  Settings settings;
  settings.theme=Theme::Dark;
  settings.gallery.enabled=true;
  settings.daily.showNationwide=true;
  settings.cellular.mode=cellular::LinkMode::Automatic;
  settings.cellular.preset=cellular::ApnPreset::ExciteFit;
  settings.cellular.gnssMode=cellular::GnssMode::OnDemand;
  settings.cellular.monthlyLimitBytes=3'000'000'000;
  settings.cellular.fitLimit=true;
  bool available[kSceneCount]{};
  for(size_t i=0;i<kSceneCount;++i)available[i]=i%3!=0;
  settings_style::State state{};
  state.bits=24;state.api="設定済み";state.status="天気・災害情報を更新しました";

  for(int page=0;page<=settings_navigation::kLocationPage;++page) {
    save("settings-"+std::to_string(page),[&](Canvas& c) {
      settings_style::header(c,page);
      if(page==settings_navigation::kCommunicationPage) {
        cellular::ui::CommunicationView view;
        view.active=cellular::ui::ActiveLink::Lte;view.status="IP 取得済";
        view.failure="接続失敗";view.signalKnown=true;view.signalDbm=-89;view.retrySeconds=15;
        view.usageBytes=2'250'000'000;view.lastSuccess="15 秒前";view.supported=true;
        view.usage=cellular::ui::UsageState::Warning;
        cellular::ui::drawCommunication(c,settings.cellular,view,false);
      } else if(page==settings_navigation::kLocationPage) {
        cellular::ui::LocationView view;
        view.state=cellular::ui::FixState::Current;view.satellites=9;view.hdop=.8;
        view.ageSeconds=16;view.elapsedSeconds=5;view.supported=true;
        cellular::ui::drawLocation(c,settings.cellular,view,false);
      } else if(page==7) {
        settings_style::updatePage(c,{"2.17.2",24,{"2.17.3","RGB888",3276800},
          false,true,"待機中","更新情報を確認",0,0,false,"2.17.1",false,false});
      } else settings_style::content(c,page,settings,available,state);
      if(page==1)display_orientation_controls::drawEntry(c,false,settings.displayOrientation);
      settings_style::footer(c,page,"");
    });
  }

  save("settings-ota-confirm",[&](Canvas& c) {
    settings_style::header(c,7);
    settings_style::updatePage(c,{"2.17.2",24,{"2.17.3","RGB888",3276800},
      false,true,"待機中","確認済みの署名・互換性を検証します",0,0,false,"2.17.1",true,false});
  });
  save("settings-ota-rollback",[&](Canvas& c) {
    settings_style::header(c,7);
    settings_style::updatePage(c,{"2.17.2",24,{"2.17.3","RGB888",3276800},
      false,true,"待機中","署名確認済み",0,0,false,"2.17.1",false,true});
  });
  constexpr DisplayOrientation modes[]={DisplayOrientation::Auto,DisplayOrientation::Landscape0,
      DisplayOrientation::Portrait90,DisplayOrientation::Landscape180,DisplayOrientation::Portrait270};
  constexpr const char* orientationNames[]={"auto","landscape0","portrait90","landscape180","portrait270"};
  for(size_t i=0;i<std::size(modes);++i)save(std::string("settings-orientation-")+orientationNames[i],[&,i](Canvas& c) {
    display_orientation_controls::Preview preview;
    auto draft=modes[i];
    preview.select(draft,DisplayOrientation::Landscape0,modes[i],DisplayOrientation::Landscape0,1000);
    display_orientation_controls::draw(c,false,draft,DisplayOrientation::Landscape0,true,preview,2500,"");
  });
  save("settings-orientation-no-imu",[&](Canvas& c) {
    display_orientation_controls::draw(c,false,DisplayOrientation::Auto,DisplayOrientation::Landscape0,false,{},0,"");
  });

  for(int page=0;page<3;++page)save("diagnostic-"+std::to_string(page+1),[&](Canvas& c) {
    DiagnosticInfo info;info.colorBits=24;info.mode="未計測";info.version="未計測";
    renderDiagnostic(c,page,1280,800,info);
  });
  save("settings-cellular-status",[&](Canvas& c) {
    settings_style::header(c,settings_navigation::kCommunicationPage);
    cellular::ui::CommunicationView view;
    view.active=cellular::ui::ActiveLink::Lte;view.status="IP 取得済";view.failure="接続失敗";
    view.signalKnown=true;view.signalDbm=-89;view.retrySeconds=15;view.usageBytes=2'250'000'000;
    view.lastSuccess="15 秒前";view.supported=true;view.usage=cellular::ui::UsageState::Warning;
    cellular::ui::drawCommunication(c,settings.cellular,view,false);
  });
  save("settings-cellular-locked",[&](Canvas& c) {
    settings_style::header(c,settings_navigation::kCommunicationPage);
    cellular::ui::CommunicationView view;
    view.active=cellular::ui::ActiveLink::Wifi;view.status="Wi-Fi 接続済み";
    view.failure="LTE 発呼は承認されていません";view.signalKnown=true;view.signalDbm=-89;
    view.retrySeconds=15;view.lastSuccess="15 秒前";view.supported=true;view.dialLocked=true;
    view.usageBytes=2'250'000'000;view.usage=cellular::ui::UsageState::Warning;
    cellular::ui::drawCommunication(c,settings.cellular,view,false);
  });
  save("settings-location-busy",[&](Canvas& c) {
    settings_style::header(c,settings_navigation::kLocationPage);
    cellular::ui::LocationView view;view.state=cellular::ui::FixState::Busy;
    view.supported=true;view.elapsedSeconds=12;
    cellular::ui::drawLocation(c,settings.cellular,view,false);
  });
  save("settings-location-no-fix",[&](Canvas& c) {
    settings_style::header(c,settings_navigation::kLocationPage);
    cellular::ui::LocationView view;view.state=cellular::ui::FixState::NoFix;
    view.supported=true;view.elapsedSeconds=44;
    cellular::ui::drawLocation(c,settings.cellular,view,false);
  });
  save("settings-orientation-trial",[&](Canvas& c) {
    auto draft=DisplayOrientation::Portrait90;
    display_orientation_controls::Preview preview;
    preview.select(draft,DisplayOrientation::Landscape0,DisplayOrientation::Portrait90,
                   DisplayOrientation::Landscape0,1000);
    display_orientation_controls::draw(c,false,draft,DisplayOrientation::Landscape0,true,preview,3500,"");
  });
  save("settings-discard",[&](Canvas& c) {
    auto draft=settings;draft.brightnessPct=35;draft.nightEnabled=true;draft.nightBrightnessPct=12;
    settings_style::header(c,1);
    settings_style::content(c,1,draft,available,{false,false,false,false,24,"設定済み","保存前の変更"});
    settings_style::footer(c,1,"変更を破棄すると元の設定に戻ります");
  });
  v2::RotationView profile;
  profile.profile=SmartProfile::Work;profile.enabled=true;profile.until="19:00";
  profile.reason="曜日と時刻で選択";profile.candidates={"市場","室内","通信実測","外出環境",""};
  profile.candidateCount=4;
  save("settings-profile",[&](Canvas& c) { v2::rotation(c,profile); });
}

template<class Save>
void observatoryExtraSettingsPortrait(Save save) {
  using namespace pixovue;
  Settings settings;
  settings.theme=Theme::Dark;
  settings.cellular.mode=cellular::LinkMode::Automatic;
  settings.cellular.preset=cellular::ApnPreset::ExciteFit;
  settings.cellular.monthlyLimitBytes=3'000'000'000;
  settings.cellular.fitLimit=true;

  save("settings-orientation-trial",[&](Canvas& c) {
    auto draft=DisplayOrientation::Portrait270;
    display_orientation_controls::Preview preview;
    preview.select(draft,DisplayOrientation::Portrait90,DisplayOrientation::Portrait270,
                   DisplayOrientation::Portrait270,1000);
    display_orientation_controls::draw(c,true,draft,DisplayOrientation::Portrait270,true,preview,3500,"");
  });

  save("settings-discard",[&](Canvas& c) {
    settings.brightnessPct=35;
    settings.nightEnabled=true;
    settings.nightBrightnessPct=12;
    portrait_settings::header(c,1);
    portrait_settings::content(c,1,settings,nullptr,{false,false,false,false,24,"設定済み","保存前の変更"});
    portrait_settings::footer(c,1,"変更を破棄すると元の設定に戻ります");
  });

  save("settings-cellular-locked",[&](Canvas& c) {
    portrait_settings::header(c,settings_navigation::kCommunicationPage);
    cellular::ui::CommunicationView view;
    view.active=cellular::ui::ActiveLink::Wifi;view.status="Wi-Fi 接続済み";
    view.failure="LTE 発呼は承認されていません";view.signalKnown=true;view.signalDbm=-89;
    view.retrySeconds=15;view.lastSuccess="15 秒前";view.supported=true;view.dialLocked=true;
    view.usageBytes=2'250'000'000;view.usage=cellular::ui::UsageState::Warning;
    cellular::ui::drawCommunication(c,settings.cellular,view,true);
    portrait_settings::footer(c,settings_navigation::kCommunicationPage,"");
  });

  save("settings-location-busy",[&](Canvas& c) {
    portrait_settings::header(c,settings_navigation::kLocationPage);
    cellular::ui::LocationView view;view.state=cellular::ui::FixState::Busy;
    view.supported=true;view.elapsedSeconds=12;
    cellular::ui::drawLocation(c,settings.cellular,view,true);
    portrait_settings::footer(c,settings_navigation::kLocationPage,"");
  });

  save("settings-location-no-fix",[&](Canvas& c) {
    portrait_settings::header(c,settings_navigation::kLocationPage);
    cellular::ui::LocationView view;view.state=cellular::ui::FixState::NoFix;
    view.supported=true;view.elapsedSeconds=44;
    cellular::ui::drawLocation(c,settings.cellular,view,true);
    portrait_settings::footer(c,settings_navigation::kLocationPage,"");
  });
}
