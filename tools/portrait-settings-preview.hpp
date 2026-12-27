#pragma once

#include "CellularUi.hpp"
#include "PortraitSettings.hpp"
#include "HomeServicesRender.hpp"
#include "PortraitWifiSettings.hpp"

template<class Save>
void portraitSettingsPreviews(Save save,bool low) {
  using namespace pixovue;
  namespace ps=portrait_settings;
  namespace rotate=display_orientation_controls;
  namespace wifi=miruba::portrait_wifi;
  Settings settings;
  settings.displayOrientation=DisplayOrientation::Auto;
  settings.gallery.enabled=true;
  settings.daily.showNationwide=true;
  settings.cellular.mode=cellular::LinkMode::Automatic;
  settings.cellular.preset=cellular::ApnPreset::ExciteFit;
  settings.cellular.gnssMode=cellular::GnssMode::OnDemand;
  settings.cellular.monthlyLimitBytes=3'000'000'000;
  bool available[kSceneCount]{};
  for (size_t i=0;i<kSceneCount;++i) available[i]=i%3!=0;
  const settings_style::State status{false,false,true,true,low?16:24,"設定済み","天気・災害情報を更新しました"};

  constexpr int last=settings_navigation::kLocationPage;
  for (int page=0;page<=last;++page) {
    const std::string name="settings-"+std::to_string(page);
    save(name.c_str(),[&](Canvas& c) {
      ps::header(c,page);
      if (page == settings_navigation::kCommunicationPage) {
        cellular::ui::CommunicationView view;
        view.active=cellular::ui::ActiveLink::Lte;
        view.status="IP 取得済";
        view.failure="接続失敗";
        view.signalKnown=true;
        view.signalDbm=-89;
        view.retrySeconds=15;
        view.usageBytes=2'250'000'000;
        view.lastSuccess="15 秒前";
        view.supported=true;
        view.usage=cellular::ui::UsageState::Warning;
        cellular::ui::drawCommunication(c,settings.cellular,view,true);
      } else if (page == settings_navigation::kLocationPage) {
        cellular::ui::LocationView view;
        view.state=cellular::ui::FixState::Current;
        view.satellites=9;
        view.hdop=0.8;
        view.ageSeconds=16;
        view.elapsedSeconds=5;
        view.supported=true;
        cellular::ui::drawLocation(c,settings.cellular,view,true);
      } else if (page == 7) {
        ps::updatePage(c,{"2.15.1",low?16:24,{"2.16.0",low?"RGB565":"RGB888",3276800},false,true,
            "ダウンロード・書き込み中","更新情報を確認",0,0,false,"2.15.0",false,false});
      } else {
        ps::content(c,page,settings,available,status);
        if(page==1)rotate::drawEntry(c,true,settings.displayOrientation);
      }
      ps::footer(c,page,"");
    });
  }

  v2::RotationView profile;
  profile.profile=SmartProfile::Work;
  profile.enabled=true;
  profile.until="19:00";
  profile.reason="曜日と時刻で選択";
  profile.candidates={"市場","室内","通信実測","外出環境",""};
  profile.candidateCount=4;
  save("settings-profile",[&](Canvas& c) { ps::profile(c,profile); });
  save("settings-ota-confirm",[&](Canvas& c) {
    ps::header(c,7);
    ps::updatePage(c,{"2.15.1",low?16:24,{"2.16.0",low?"RGB565":"RGB888",3276800},false,true,
        "待機中","更新情報を確認",0,0,false,"2.15.0",true,false});
  });
  save("settings-ota-rollback",[&](Canvas& c) {
    ps::header(c,7);
    ps::updatePage(c,{"2.15.1",low?16:24,{"2.16.0",low?"RGB565":"RGB888",3276800},false,true,
        "待機中","更新情報を確認",0,0,false,"2.15.0",false,true});
  });
  save("settings-ota-install",[&](Canvas& c) {
    ps::drawOtaInstall(c,"2.16.0","ダウンロード・書き込み中",46,true,true);
  });

  save("settings-ota-verify",[&](Canvas& c) {
    ps::drawOtaInstall(c,"2.16.0","検証中",100,false,true);
  });
  constexpr DisplayOrientation modes[]={DisplayOrientation::Auto,DisplayOrientation::Landscape0,
      DisplayOrientation::Portrait90,DisplayOrientation::Landscape180,DisplayOrientation::Portrait270};
  for (const auto mode:modes) {
    const auto name=std::string("settings-orientation-")+displayOrientationName(mode);
    rotate::Preview preview;
    auto draft=DisplayOrientation::Landscape0;
    preview.select(draft,DisplayOrientation::Landscape0,mode,DisplayOrientation::Landscape0,5);
    save(name.c_str(),[&](Canvas& c) {
      rotate::draw(c,true,mode,mode==DisplayOrientation::Auto?DisplayOrientation::Portrait90:mode,true,preview,5,"");
    });
  }
  save("settings-orientation-no-imu",[&](Canvas& c) {
    rotate::draw(c,true,DisplayOrientation::Auto,DisplayOrientation::Portrait90,false,{},5,"");
  });

  constexpr miruba::WifiAccessPoint networks[]={{"Pixovue Home",-45,true,true},{"Studio Guest",-67,true,false},
      {"Legacy Setup",-72,false,false},{"Workshop",-79,true,false},{"Public Wi-Fi",-84,true,false}};
  save("settings-wifi-list",[&](Canvas& c) { wifi::list(c,networks,std::size(networks),0,0,false,nullptr); });
  save("settings-wifi-keyboard",[&](Canvas& c) { wifi::password(c,networks[0],10,false,true,nullptr); });
  save("settings-wifi-symbols",[&](Canvas& c) { wifi::password(c,networks[0],10,true,false,nullptr); });
  save("settings-wifi-connecting",[&](Canvas& c) { wifi::connecting(c,networks[0],nullptr); });
  save("settings-wifi-no-networks",[&](Canvas& c) { wifi::list(c,networks,0,0,0,false,nullptr); });
}
