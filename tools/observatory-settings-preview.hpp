#pragma once

#include "CellularUi.hpp"
#include "DisplayOrientationControls.hpp"
#include "SettingsStyle.hpp"
#include "Diagnostic.hpp"
#include "PortraitSettings.hpp"

template<class Save>
void observatorySettingsPreviews(Save save) {
#ifdef PIXOVUE_OBSERVATORY_AFTER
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
  const settings_style::State state{false,false,true,true,24,"設定済み","天気・災害情報を更新しました"};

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
      settings_style::footer(c,page,"");
    });
  }

  struct AccessPoint { const char* ssid;int rssi;bool supported;bool saved; };
  constexpr AccessPoint networks[]={{"Pixovue Home",-45,true,true},{"Studio Guest",-67,true,false},
    {"Legacy Setup",-72,false,false},{"Workshop",-79,true,false},{"Public Wi-Fi",-84,true,false}};
  save("settings-wifi-list",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));
    c.text(48,76,35,"Wi-Fi ネットワーク",rgb(0xf1f0e9));
    c.text(48,112,21,"利用可能なネットワーク",rgb(0xbcc7c1));
    c.rect(32,124,1216,1,rgb(0x344540));
    for(unsigned i=0;i<std::size(networks);++i) {
      const int y=144+int(i)*82;
      c.text(56,y+35,27,networks[i].ssid,networks[i].supported?rgb(0xf1f0e9):rgb(0x9daaa2));
      c.text(610,y+35,20,std::to_string(networks[i].rssi)+" dBm",rgb(0x9daaa2),true);
      c.text(1218,y+35,22,networks[i].saved?"保存済み":"›",networks[i].saved?rgb(0x93c0b2):rgb(0xd4b887),true);
      c.rect(48,y+56,1184,1,rgb(0x344540));
    }
    for(int i=0;i<3;++i)settings_style::panel(c,48+i*400,640,384,64,settings_style::surface);
    c.text(240,681,23,"再検索",settings_style::ink,false,true);
    c.text(640,681,23,"前へ　　次へ",settings_style::ink,false,true);
    c.text(1040,681,23,"戻る",settings_style::ink,false,true);
  });
  save("settings-wifi-keyboard",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));
    c.text(48,72,35,"Wi-Fi パスワード",rgb(0xf1f0e9));
    c.text(48,114,24,"Pixovue Home",rgb(0xbcc7c1));
    c.rect(48,138,1184,66,rgb(0x111a1a));c.rect(48,138,1184,66,rgb(0x344540));
    c.text(72,181,26,"**********",rgb(0xf1f0e9));
    c.text(1216,181,19,"10 文字",rgb(0xd4b887),true);
    for(int row=0;row<5;++row) {
      const int y=226+row*78;
      const int columns=row==2?9:row==3?8:row==4?3:10;
      const int gap=8,width=(1184-(columns-1)*gap)/columns;
      for(int col=0;col<columns;++col) {
        const int x=48+col*(width+gap);
        settings_style::panel(c,x,y,width,62,settings_style::surface);
        std::string key;
        if(row==0)key=std::string(1,"1234567890"[col]);
        else if(row==1)key=std::string(1,"qwertyuiop"[col]);
        else if(row==2)key=std::string(1,"asdfghjkl"[col]);
        else if(row==3)key=col==0?"Shift":col==7?"削除":std::string(1,"zxcvbnm"[std::min(6,col-1)]);
        else key=col==0?"記号":col==1?"Space":"接続";
        c.text(x+width/2,y+40,22,key,settings_style::ink,false,true);
      }
    }
    settings_style::panel(c,1000,640,232,64,settings_style::surface);
    c.text(1116,681,23,"戻る",settings_style::ink,false,true);
  });
  save("settings-wifi-symbols",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));
    c.text(48,72,35,"Wi-Fi パスワード",rgb(0xf1f0e9));
    c.text(48,114,24,"Pixovue Home　·　記号",rgb(0xbcc7c1));
    c.rect(48,138,1184,66,rgb(0x111a1a));c.rect(48,138,1184,66,rgb(0x344540));
    c.text(72,181,26,"**********",rgb(0xf1f0e9));
    constexpr const char* lines[]={"!  @  #  $  %  ^  &  *  (  )","-  _  =  +  [  ]  {  }  ;  :","'  \",  .  <  >  /  ?  \\  |"};
    for(int row=0;row<3;++row) {
      const int y=244+row*100;
      for(int col=0;col<10;++col) {
        const int x=48+col*119;
        settings_style::panel(c,x,y,111,68,settings_style::surface);
        c.text(x+55,y+43,21,std::string(1,lines[row][3*col]),settings_style::ink,false,true);
      }
    }
    settings_style::panel(c,48,552,250,62,settings_style::surface);
    settings_style::panel(c,318,552,560,62,settings_style::surface);
    settings_style::panel(c,898,552,334,62,settings_style::surface);
    c.text(173,592,22,"英字",settings_style::ink,false,true);
    c.text(598,592,22,"Space",settings_style::ink,false,true);
    c.text(1065,592,22,"削除",settings_style::ink,false,true);
    settings_style::panel(c,1000,640,232,64,settings_style::surface);
    c.text(1116,681,23,"戻る",settings_style::ink,false,true);
  });
  save("settings-wifi-connecting",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));c.text(48,72,35,"Wi-Fi 接続中",rgb(0xf1f0e9));
    c.text(48,128,22,"接続先",rgb(0xbcc7c1));c.text(48,196,40,"Pixovue Home",rgb(0xf1f0e9));
    c.rect(48,232,1184,1,rgb(0x344540));
    c.text(48,322,28,"ネットワークへの接続を確認しています",rgb(0xbcc7c1));
  });
  save("settings-wifi-no-networks",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));c.text(48,72,35,"Wi-Fi ネットワーク",rgb(0xf1f0e9));
    c.text(48,112,22,"見つかったネットワークはありません",rgb(0xbcc7c1));
    c.rect(32,124,1216,1,rgb(0x344540));
    c.text(640,365,30,"近くのネットワークを検索してください",rgb(0x9daaa2),false,true);
    settings_style::panel(c,48,640,384,64,settings_style::surface);
    settings_style::panel(c,848,640,384,64,settings_style::surface);
    c.text(240,681,23,"再検索",settings_style::ink,false,true);
    c.text(1040,681,23,"戻る",settings_style::ink,false,true);
  });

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
  save("settings-ota-install",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));
    c.text(48,78,38,"ファームウェアを更新中",rgb(0xf1f0e9));
    c.text(48,140,31,"Pixovue v2.17.3",rgb(0xbcc7c1));
    c.text(48,242,30,"ダウンロード・書き込み中",rgb(0xbcc7c1));
    c.text(48,412,144,"46%",rgb(0xf1f0e9));
    c.rect(48,470,1184,10,rgb(0x344540));c.rect(48,470,544,10,rgb(0xd4b887));
    c.text(48,570,26,"更新データを受信しています",rgb(0x93c0b2));
    settings_style::panel(c,450,620,380,68,settings_style::surface);
    c.text(640,665,26,"更新を中止",rgb(0xf1f0e9),false,true);
  });
  save("settings-ota-verify",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));
    c.text(48,78,38,"ファームウェアを更新中",rgb(0xf1f0e9));
    c.text(48,140,31,"Pixovue v2.17.3",rgb(0xbcc7c1));
    c.text(48,242,30,"検証中",rgb(0xbcc7c1));
    c.text(48,412,144,"100%",rgb(0xf1f0e9));
    c.rect(48,470,1184,10,rgb(0x344540));c.rect(48,470,1184,10,rgb(0xd4b887));
    c.text(48,570,26,"ハッシュと署名を確認しています",rgb(0x93c0b2));
    c.text(48,710,25,"電源を切らないでください",rgb(0xe8c18d));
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
  save("settings-profile",[&](Canvas& c) {
    c.fill(rgb(0x0b1112));
    c.text(48,78,38,"スマートローテーション",rgb(0xf1f0e9));
    c.text(48,122,22,"プロファイル設定　・　有効",rgb(0xbcc7c1));
    c.rect(48,142,1184,1,rgb(0x344540));
    c.text(48,210,28,"現在のプロファイル",rgb(0x9daaa2));
    c.text(48,280,48,profileLabel(profile.profile),rgb(0xf1f0e9));
    c.text(48,330,23,profile.reason,rgb(0xbcc7c1));
    c.text(48,410,24,"表示候補",rgb(0xd4b887));
    for(size_t i=0;i<profile.candidateCount;++i) {
      const int x=48+int(i%2)*592,y=444+int(i/2)*74;
      c.text(x,y,27,profile.candidates[i],rgb(0xf1f0e9));
      c.rect(x,y+16,560,1,rgb(0x344540));
    }
    c.text(48,630,21,"プロファイル　設定済み　・　適用期間　19:00 まで",rgb(0xbcc7c1));
    c.text(48,692,20,"自動選択　有効",rgb(0xbcc7c1));
  });
#else
  (void)save;
#endif
}

template<class Save>
void observatoryExtraSettingsPortrait(Save save) {
#ifdef PIXOVUE_OBSERVATORY_AFTER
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

  save("settings-discard-preview",[&](Canvas& c) {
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
#else
  (void)save;
#endif
}
