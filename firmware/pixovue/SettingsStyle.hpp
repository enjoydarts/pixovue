#pragma once
#include "HomeRender.hpp"
#include "SmartSettingsControls.hpp"
#include "SettingsLabels.hpp"
#include "ObservatoryStyle.hpp"

namespace pixovue::settings_style {
inline constexpr Color ink=rgb(0xf1f0e9), muted=rgb(0xbcc7c1), faint=rgb(0x82918a);
inline constexpr Color accent=rgb(0xd4b887), surface=rgb(0x111a1a), selected=rgb(0x20302b);
inline constexpr Color rule=rgb(0x344540), secondary=rgb(0x93c0b2), warning=rgb(0xe8c18d);

inline void panel(Canvas& c,int x,int y,int w,int h,Color color) {
  c.rect(x,y,w,h,color);
  c.rect(x,y+h-1,w,1,rule);
}

inline int pageNumber(int page) {
  for(size_t i=0;i<settings_navigation::kPageOrder.size();++i)
    if(settings_navigation::kPageOrder[i]==page)return int(i)+1;
  return 0;
}

inline constexpr const char* titles[]={
  "表示順・時間 1 / 2","画面・夜間・連携","描画品質","チャイム","防災情報",
  "緊急地震速報の音","津波の音","ファームウェア更新","スマートローテーション",
  "スマート判定ルール","日常モニター設定","表示順・時間 2 / 2","設定メニュー","Gallery","宇宙天気通知","通信","位置情報"};

inline void header(Canvas& c,int page) {
  c.fill(rgb(0x0b1112));
  c.rect(56,48,3,36,accent);
  c.text(80,82,36,titles[page],ink);
  const int n=pageNumber(page);
  c.text(1200,80,24,n?"設定    "+std::to_string(n)+" / "+std::to_string(settings_navigation::kPageOrder.size()):"Pixovue",muted,true);
  if(n)c.rect(56,106,1168,1,rule);
}

inline void menu(Canvas& c) {
  c.text(80,121,20,"主表示で詳細　余白で一時停止　左右スワイプで移動　ダブルタップで時計　長押しで設定",muted);
  for(size_t i=0;i<settings_navigation::kPageOrder.size();++i){
    const auto tile=settings_navigation::menuTile(i);
    panel(c,tile.x,tile.y,tile.w,tile.h,surface);
    c.text(tile.x+24,tile.y+39,25,titles[settings_navigation::menuPageAt(i)],ink);
    const int arrow=tile.x+tile.w-39;
    c.line({arrow,tile.y+20},{arrow+9,tile.y+30},home::info,3);
    c.line({arrow+9,tile.y+30},{arrow,tile.y+40},home::info,3);
  }
}

inline void row(Canvas& c,int y,std::string_view name,std::string_view value,
                int x=80,int right=1200,Color color=accent) {
  c.text(x,y,30,name,ink);
  c.text(right,y,30,value,color,true);
  c.alphaRect(x,y+27,right-x,1,muted,55);
}

inline void footer(Canvas& c,int page,const char* notice) {
  using namespace settings_navigation;
  const int top=800-kFooterTopOffset,n=pageNumber(page);
  static constexpr const char* labels[]={"保存","破棄","メニュー","前へ","次へ"};
  if(page!=0&&page!=11)c.rect(56,top-16,1168,1,rule);
  for(size_t i=0;i<kFooterX.size();++i){
    const int x=kFooterX[i];
    const bool disabled=(i==3&&n<=1)||(i==4&&(!n||n==static_cast<int>(kPageOrder.size())));
    const bool current=i==2&&!n;
    panel(c,x,top,kFooterWidth,kFooterHeight,i==0?accent:disabled?rgb(0x111a1a):current?selected:surface);
    if(current)c.rect(x+84,top+3,52,3,accent);
    const auto fitted=uitext::fitText(i==0&&notice[0]?notice:labels[i],kFooterWidth-20,24,16,0);
    c.text(x+kFooterWidth/2,top+41,fitted.size,fitted.value,i==0?rgb(0x0b1112):disabled?faint:ink,false,true);
  }
}
inline constexpr int kChimeControlMinusX=620, kChimeControlPlusX=880;
inline constexpr int kChimeControlWidth=230, kChimeControlHeight=80;
inline constexpr int kChimeControlY[3]={230,320,410};
inline constexpr int kSpaceVolumeControlY[2]={430,505};
inline constexpr int kSpaceVolumeControlHeight=60;

struct Adjustment {
  int x,y,delta;
  static constexpr int w=116,h=60;
  constexpr bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
inline constexpr Adjustment adjustments[]={
  {304,134,-1},{448,134,1},{880,214,-1},{1024,214,1},
  {304,294,-1},{448,294,1},{880,294,-1},{1024,294,1}
};

struct State {
  bool chimeFailed=false, customWarning=false, eewEnabled=false, eewConnected=false;
  int bits=24;
  const char* api="未接続";
  const char* status="";
  bool scheduledNight=false;
  bool eewGap=false,eewSubscribing=false;
};

inline const char* settingsSceneLabel(SceneId id){
      static constexpr const char* labels[]={"時計","天気","週間予報","市場","室内","ニュース","移動","道路交通","天文","API費用","夜間表示","サービス稼働","世界稼働","通信実測","地球観測","大気質","宇宙天気","鉄道","燃料価格","生活物価","外出環境","衛星画像","昼夜境界","Gallery","自分のサービス"};
      static_assert(std::size(labels)==kSceneCount);
      const auto index=static_cast<size_t>(id);return index<std::size(labels)?labels[index]:"不明";
}

inline void content(Canvas& c,int settingsPage_,const Settings& draft_,const bool* available_,State state) {
    const auto sub=muted;
    const auto enabledText=[](bool enabled){return enabled?"ON":"OFF";};
    const auto drawRotationRow=[&](int index){
      const auto e=draft_.rotation[index];const int row=index%settings_navigation::kRowsPerPage,rowHeight=settings_navigation::rotationRowHeight(800),y=120+row*rowHeight;
      c.text(80,y+40,27,settingsSceneLabel(e.id),ink);
      const auto toggle=settings_navigation::rotationActionRect(settings_navigation::RotationAction::Toggle,index,800);
      panel(c,toggle.x,toggle.y,toggle.w,toggle.h,e.enabled?settings_style::selected:surface);
      c.text(toggle.x+toggle.w/2,toggle.y+toggle.h/2+9,22,e.enabled?"ON":"OFF",e.enabled?accent:sub,false,true);
      if(e.enabled){const bool ready=available_[static_cast<unsigned>(e.id)];c.text(412,y+40,20,ready?"取得済":"未取得",ready?accent:sub);}
      c.text(570,y+40,26,std::to_string(e.seconds)+" 秒",ink);
      const auto minus=settings_navigation::rotationActionRect(settings_navigation::RotationAction::Decrease,index,800);
      const auto plus=settings_navigation::rotationActionRect(settings_navigation::RotationAction::Increase,index,800);
      const auto up=settings_navigation::rotationActionRect(settings_navigation::RotationAction::MoveUp,index,800);
      const auto down=settings_navigation::rotationActionRect(settings_navigation::RotationAction::MoveDown,index,800);
      for(const auto button:{minus,plus,up,down})panel(c,button.x,button.y,button.w,button.h,surface);
      c.text(minus.x+minus.w/2,minus.y+minus.h/2+10,26,"−",ink,false,true);
      c.text(plus.x+plus.w/2,plus.y+plus.h/2+10,26,"＋",ink,false,true);
      c.text(up.x+up.w/2,up.y+up.h/2+10,24,"↑",index==0?faint:sub,false,true);
      c.text(down.x+down.w/2,down.y+down.h/2+10,24,"↓",index==int(kRotationCount)-1?faint:sub,false,true);
    };
    if(settingsPage_==12){
      menu(c);
    } else if(settingsPage_==13){
      const auto& g=draft_.gallery;
      constexpr const char* themes[]={"Fine Art","Time Travel","Historical Atlas","Natural History","Vintage Design","Japanese Heritage","Mixed Gallery","世界の名画"};
      constexpr const char* modes[]={"美術館","没入","作品解説","歴史資料"};
      constexpr uint32_t intervals[]={60,300,900,1800,3600,10800,86400};
      constexpr const char* intervalNames[]={"1 分","5 分","15 分","30 分","1 時間","3 時間","24 時間"};
      const auto bounded=[](unsigned value,unsigned count){return value<count?value:0;};
      row(c,170,"Gallery",enabledText(g.enabled),80,570);
      row(c,245,"テーマ",themes[bounded(static_cast<unsigned>(g.theme),std::size(themes))],80,570);
      row(c,320,"表示モード",modes[bounded(static_cast<unsigned>(g.viewMode),std::size(modes))],80,570);
      size_t intervalIndex=2;for(size_t i=0;i<std::size(intervals);++i)if(intervals[i]==g.artworkIntervalSeconds)intervalIndex=i;
      row(c,395,"作品切替",intervalNames[intervalIndex],80,570);
      row(c,470,"日本語翻訳",enabledText(g.translateJapanese),80,570);
      row(c,545,"AI解説",enabledText(g.aiDescription),80,570);
      row(c,620,"時計表示",enabledText(g.showClock),80,570);
      constexpr const char* providers[]={"Europeana","Art Institute of Chicago","The Met","Cleveland Museum of Art","Smithsonian","Japan Search","National Diet Library","Rijksmuseum"};
      for(size_t i=0;i<std::size(providers);++i){
        const int x=650+(i%2)*280,y=160+(i/2)*78;const bool selected=(g.providerMask&(1u<<i))!=0;
        panel(c,x,y,260,60,selected?settings_style::selected:surface);
        home::label(c,x+12,y+38,236,providers[i],21,selected?accent:sub);
      }
      c.text(650,510,22,"提供元ごとに選択できます",sub);
      c.text(650,550,22,"Galleryの画面切替は表示順設定で変更",sub);
    } else if(settingsPage_==14){
      const auto& a=draft_.spaceWeatherAlerts;
      row(c,170,"速報データ取得",enabledText(a.pollingEnabled));
      row(c,245,"画面割り込み",enabledText(a.visualInterruptEnabled));
      row(c,320,"夜間も取得",enabledText(a.nightPolling));
      row(c,395,"速報チャイム",enabledText(a.soundEnabled));
      row(c,470,"通常時の音量",std::to_string(a.soundVolumePct)+"%",80,560);
      row(c,545,"夜間の音量",std::to_string(a.nightVolumePct)+"%",80,560);
      for(const int y:kSpaceVolumeControlY){
        panel(c,kChimeControlMinusX,y,kChimeControlWidth,kSpaceVolumeControlHeight,surface);
        c.text(kChimeControlMinusX+kChimeControlWidth/2,y+42,34,"−",ink,false,true);
        panel(c,kChimeControlPlusX,y,kChimeControlWidth,kSpaceVolumeControlHeight,surface);
        c.text(kChimeControlPlusX+kChimeControlWidth/2,y+42,34,"＋",ink,false,true);
      }
      c.text(80,625,21,"公式速報と観測閾値判定を分けて表示します。音声は合成チャイムのみ。",sub);
      c.text(80,660,20,"宇宙天気は補助情報です。地震・津波など既存の緊急表示が優先されます。",sub);
    } else if (settingsPage_ == 0) {
      for(int i=0;i<settings_navigation::kRowsPerPage;++i)drawRotationRow(i);
    } else if(settingsPage_==11){
      for(int i=settings_navigation::kRowsPerPage;i<int(kRotationCount);++i)drawRotationRow(i);
    } else if (settingsPage_ == 1) {

      row(c,180,"明るさ",std::to_string(draft_.brightnessPct)+"%",80,260);
      row(c,180,"テーマ",draft_.theme==Theme::Auto?"自動":draft_.theme==Theme::Light?"ライト":"ダーク",640);
      row(c,260,"夜間",enabledText(draft_.nightEnabled),80,580);
      row(c,260,"夜間輝度",std::to_string(draft_.nightBrightnessPct)+"%",640,830);
      row(c,340,"開始",minuteText(draft_.nightFromMinute),80,260);
      row(c,340,"終了",minuteText(draft_.nightUntilMinute),640,800);
      for(const auto& b:adjustments){
        panel(c,b.x,b.y,b.w,b.h,surface);
        c.text(b.x+b.w/2,b.y+40,30,b.delta>0?"＋":"−",ink,false,true);
      }
      row(c,420,"動き",draft_.motion==Motion::Gentle?"gentle":"off",80,580);
      row(c,420,"チャイム",state.chimeFailed?"利用不可":enabledText(draft_.chime.enabled),640);
      panel(c,80,454,500,62,surface);
      c.text(104,495,28,"Wi-Fi 設定を開く",ink);
      row(c,500,"Pixovue API",state.api,640,1200,sub);
      row(c,580,"詳細診断","USB STATUS",80,580,sub);
      row(c,580,"位置情報秘匿","ON",640,1200,sub);
      panel(c,80,616,500,62,surface);
      c.text(104,657,28,"初期設定に戻す",home::caution);
      home::label(c,640,700,560,state.status,19,sub);
    } else if (settingsPage_ == 2) {
      row(c,180,"描画品質",qualityName(draft_.renderQuality));
      row(c,270,"ディザリング",enabledText(draft_.dithering));
      row(c,360,"LCD出力",std::to_string(state.bits)+" bit",80,1200,sub);
      panel(c,80,400,1120,84,surface);
      c.text(104,454,30,"描画品質診断を開く",accent);
      c.text(80,550,26,"保存後の描画設定を診断へ反映",sub);
    } else if (settingsPage_ == 3) {
      row(c,180,"毎時チャイム",enabledText(draft_.chime.enabled));
      row(c,280,"音量",std::to_string(draft_.chime.volumePct)+"%",80,560);
      row(c,370,"開始",minuteText(draft_.chime.fromMinute),80,560);
      row(c,460,"終了",minuteText(draft_.chime.untilMinute),80,560);
      for(int i=0;i<3;++i){
        const int y=kChimeControlY[i];
        panel(c,kChimeControlMinusX,y,kChimeControlWidth,kChimeControlHeight,surface);
        c.text(kChimeControlMinusX+kChimeControlWidth/2,y+54,40,"−",ink,false,true);
        panel(c,kChimeControlPlusX,y,kChimeControlWidth,kChimeControlHeight,surface);
        c.text(kChimeControlPlusX+kChimeControlWidth/2,y+54,40,"＋",ink,false,true);
      }
      c.text(80, 550, 28, state.chimeFailed ? "音声出力エラー" : "夜間・時刻未同期では鳴りません", sub);
    }

    else if (settingsPage_ == 4) {
      const auto& d=draft_.disaster;
      row(c,180,"気象警報",enabledText(d.weatherAlertsEnabled));
      row(c,270,"重大警報の割り込み",enabledText(d.alertInterruptEnabled));
      row(c,360,"夜間の警報取得",enabledText(d.alertNightPolling));
      row(c,450,"緊急地震速報",enabledText(d.eewEnabled));
      c.text(80,550,26,"気象庁の公式情報を確認してください",sub);
      c.text(1200,550,26,!d.eewEnabled?"停止中":!state.eewEnabled?"保存後に接続":state.eewConnected?(state.eewGap?"受信中・未受信区間あり":"受信中"):state.eewSubscribing?"購読中":"未接続・復旧待ち",sub,true);
    }
    else if(settingsPage_==5){
      const auto& d=draft_.disaster;
      row(c,164,"警報音",enabledText(d.warningSound),80,590);
      row(c,164,"予報音",enabledText(d.forecastSound),640,1170);
      row(c,252,"警報昼",std::to_string(d.warningDay)+"%",80,328);
      row(c,252,"予報昼",std::to_string(d.forecastDay)+"%",640,906);
      row(c,333,"警報夜",std::to_string(d.warningNight)+"%",80,328);
      row(c,333,"予報夜",std::to_string(d.forecastNight)+"%",640,906);
      for(int row=0;row<2;++row)for(int col=0;col<2;++col){
        const auto minus=audio_controls::button(false,col,row),plus=audio_controls::button(true,col,row);
        panel(c,minus.x,minus.y,minus.width,minus.height,surface);
        c.text(minus.x+minus.width/2,minus.y+46,38,"−",ink,false,true);
        panel(c,plus.x,plus.y,plus.width,plus.height,surface);
        c.text(plus.x+plus.width/2,plus.y+46,38,"＋",ink,false,true);
      }
      row(c,408,"夜間警報音",enabledText(d.nightWarning),80,590);
      row(c,408,"夜間予報音",enabledText(d.nightForecast),640,1170);
      constexpr const char* intensity[]={"0","1","2","3","4","5弱","5強","6弱","6強","7"};
      row(c,490,"予報の通知震度",intensity[d.forecastThreshold],80,590);
      row(c,490,"全国警報音",enabledText(d.nationwideWarning),640,1170);
      panel(c,80,528,510,68,surface);c.text(110,574,32,"警報音を試聴（テスト）",accent);
      panel(c,640,528,530,68,surface);c.text(670,574,32,"予報音を試聴（テスト）",accent);
      c.text(80,654,25,state.chimeFailed?"音声出力不可":state.customWarning?"登録した警報音を使用・試聴はテスト音です。":"試聴はテスト音です。実際の警報ではありません。",sub);
    }
    else if(settingsPage_==6){
      const auto& d=draft_.disaster;
      row(c,164,"津波警報音",enabledText(d.tsunamiWarningSound),80,590);
      row(c,164,"津波注意報音",enabledText(d.tsunamiAdvisorySound),640,1170);
      row(c,252,"警報昼",std::to_string(d.tsunamiWarningDay)+"%",80,328);
      row(c,252,"注意報昼",std::to_string(d.tsunamiAdvisoryDay)+"%",640,906);
      row(c,333,"警報夜",std::to_string(d.tsunamiWarningNight)+"%",80,328);
      row(c,333,"注意報夜",std::to_string(d.tsunamiAdvisoryNight)+"%",640,906);
      for(int row=0;row<2;++row)for(int col=0;col<2;++col){
        const auto minus=audio_controls::button(false,col,row),plus=audio_controls::button(true,col,row);
        panel(c,minus.x,minus.y,minus.width,minus.height,surface);
        c.text(minus.x+minus.width/2,minus.y+46,38,"−",ink,false,true);
        panel(c,plus.x,plus.y,plus.width,plus.height,surface);
        c.text(plus.x+plus.width/2,plus.y+46,38,"＋",ink,false,true);
      }
      panel(c,80,528,510,68,surface);c.text(110,574,32,"津波警報音を試聴",accent);
      panel(c,640,528,530,68,surface);c.text(670,574,32,"津波注意報音を試聴",accent);
      c.text(80,654,25,state.chimeFailed?"音声出力不可":"試聴はテスト音です。実際の警報ではありません。",sub);
    }
    else if (settingsPage_ == 8) {
      const auto& smart = draft_.smartRotation;
      c.text(80,174,34,"切替方式",ink);
      for(size_t i=0;i<2;++i){
        const auto& b=smart_controls::mode[i].box;
        const bool selected=smart.enabled==(i==1);
        panel(c,b.x,b.y,b.w,b.h,selected?accent:surface);
        c.text(b.x+b.w/2,b.y+47,30,i==1?"Smart 有効":"固定順",selected?rgb(0x10222e):ink,false,true);
      }
      auto row=[&](size_t index,const char* label,const std::string& value,bool enabled){
        const auto& b=smart_controls::rules[index].box;
        panel(c,b.x,b.y,b.w,b.h,surface);
        c.text(b.x+22,b.y+40,27,label,ink);
        panel(c,b.x+b.w-154,b.y+8,142,b.h-16,enabled?settings_style::selected:surface);
        c.text(b.x+b.w-83,b.y+40,25,value,enabled?accent:sub,false,true);
      };
      row(0,"夜間の優先抑制",smart.quietAtNight?"ON":"OFF",smart.quietAtNight);
      row(1,"切替理由を表示",smart.showReason?"ON":"OFF",smart.showReason);
      row(2,"降水予報",smart.precipitation?"ON":"OFF",smart.precipitation);
      row(3,"通信障害",smart.infraAnomaly?"ON":"OFF",smart.infraAnomaly);
      row(4,"大気質",smart.airQuality?"ON":"OFF",smart.airQuality);
      row(5,"宇宙天気",smart.spaceWeather?"ON":"OFF",smart.spaceWeather);
      row(6,"自然現象新着",smart.earthEvent?"ON":"OFF",smart.earthEvent);
      row(7,"連続優先上限",std::to_string(smart.maxPriorityConsecutive),true);
      row(8,"待ち判定",std::to_string(smart.maxStarvationSec)+"秒",true);
      row(9,"プロファイル",smart.profilesEnabled?"設定":"OFF",smart.profilesEnabled);
      c.text(80,632,24,"実効待ち判定 "+std::to_string(Controller(draft_).smartStarvationSec(available_))+" 秒",sub);
      c.text(80,668,23,"保存すると切替方式を適用します",sub);
      if(smart.enabled&&state.scheduledNight&&smart.quietAtNight)
        home::label(c,640,650,550,"夜間は優先表示を停止",24,home::caution);
    } else if(settingsPage_==9){
      const auto& smart=draft_.smartRotation;const bool values[]={smart.transitDisruption,smart.nationwideRailDisruption,smart.fuelUpdated,smart.livingPriceUpdated,smart.outdoorExtreme,smart.outdoorForecast};
      const char* labels[]={"移動の運行障害 (75)","全国の鉄道障害 (55)","燃料統計の更新 (20)","生活物価の更新 (20)","暑さ指数・公式警報 (55)","外出予報 (40)"};
      for(int i=0;i<6;++i){const int x=80+(i%2)*560,y=150+(i/2)*78;panel(c,x,y,520,62,surface);c.text(x+18,y+40,25,labels[i],ink);c.text(x+500,y+40,25,values[i]?"ON":"OFF",values[i]?accent:sub,true);}
      c.text(80,430,23,"サービス連携　・　追加取得には提供元の許可も必要です",sub);
      const auto option=[&](smart_controls::Rect b,const char* name,const std::string& value,bool on){
        panel(c,b.x,b.y,b.w,b.h,surface);
        c.text(b.x+18,b.y+40,25,name,ink);
        c.text(b.x+b.w-20,b.y+40,25,value,on?accent:sub,true);
      };
      option(smart_controls::journeyExtras,"移動の履歴・ロガー",enabledText(draft_.journeyExtras),draft_.journeyExtras);
      option(smart_controls::journeyElevation,"高度の取得（詳細のみ）",enabledText(draft_.journeyElevation),draft_.journeyElevation);
      option(smart_controls::costBudget,"月の予算",draft_.costBudgetUsd?std::to_string(draft_.costBudgetUsd)+" USD":"未設定",draft_.costBudgetUsd);
      c.text(80,654,23,"予算は推定費用の目安です。課金の上限は変更しません。",sub);
      c.text(80,500,25,"外出予報の暑さ指数　"+std::to_string(smart.outdoorForecastThreshold)+"　（タップで変更）",ink);
    } else if(settingsPage_==10){
      const auto& d=draft_.daily;constexpr const char* fuelNames[]={"レギュラー","ハイオク","軽油","灯油"};
      constexpr const char* prefectures[]={"北海道","青森県","岩手県","宮城県","秋田県","山形県","福島県","茨城県","栃木県","群馬県","埼玉県","千葉県","東京都","神奈川県","新潟県","富山県","石川県","福井県","山梨県","長野県","岐阜県","静岡県","愛知県","三重県","滋賀県","京都府","大阪府","兵庫県","奈良県","和歌山県","鳥取県","島根県","岡山県","広島県","山口県","徳島県","香川県","愛媛県","高知県","福岡県","佐賀県","長崎県","熊本県","大分県","宮崎県","鹿児島県","沖縄県"};
      auto prefectureName=[&](const char code[3]){if(!code[0])return std::string("未指定");const int i=(code[0]-'0')*10+(code[1]-'0')-1;return i>=0&&i<47?std::string(prefectures[i]):std::string("未指定");};
      row(c,180,"鉄道 全国表示",enabledText(d.showNationwide));
      c.text(80,260,29,std::string("鉄道地域 ")+(d.transitAutoRegion?"自動":"固定")+"　"+prefectureName(d.transitFixedRegion),ink);
      panel(c,760,232,130,48,d.transitAutoRegion?settings_style::selected:surface);c.text(825,264,23,"自動",d.transitAutoRegion?accent:ink,false,true);
      panel(c,920,232,110,48,surface);c.text(975,264,23,"地域 −",ink,false,true);panel(c,1040,232,110,48,surface);c.text(1095,264,23,"地域 ＋",ink,false,true);
      c.text(80,340,29,std::string("燃料地域 ")+(d.fuelAutoPrefecture?"自動":"固定")+"　"+prefectureName(d.fuelFixedPrefecture),ink);
      panel(c,760,312,130,48,d.fuelAutoPrefecture?settings_style::selected:surface);c.text(825,344,23,"自動",d.fuelAutoPrefecture?accent:ink,false,true);
      panel(c,920,312,110,48,surface);c.text(975,344,23,"地域 −",ink,false,true);panel(c,1040,312,110,48,surface);c.text(1095,344,23,"地域 ＋",ink,false,true);
      row(c,420,"燃料品目",fuelNames[d.fuelProduct]);
      row(c,500,"生活物価","全国CPI・野菜卸売価格",80,1200,sub);
      row(c,580,"暑さ指数",enabledText(d.wbgtEnabled));
      row(c,660,"室内と天気の地点が同じ",enabledText(d.indoorWeatherSameSite));
    }
}

struct UpdateState {
  const char* version;
  int bits;
  struct { const char* version; const char* profile; uint32_t size; } offer;
  bool active,valid;
  const char *stage,*status;
  uint32_t received,total;
  bool downloading;
  const char* previous;
  bool confirm,rollback;
};

inline void updatePage(Canvas& c,const UpdateState& state) {
      const auto sub=muted;
      home::label(c,80,174,1110,std::string("現在の版　")+state.version+
                            "　"+(state.bits==24?"RGB888":"RGB565"),34,ink);
      if(state.confirm||state.rollback){
        observatory::label(c,80,260,1120,state.rollback?"前の版へ戻しますか？":"この版をインストールしますか？",
                           40,ink,true);
        const auto target=state.rollback?std::string("戻す版　")+state.previous:
            std::string("更新先　")+state.offer.version+"　"+state.offer.profile;
        observatory::label(c,80,326,1120,target,30,accent,true);
        if(!state.rollback)
          observatory::label(c,80,372,1120,"サイズ　"+std::to_string(state.offer.size)+" bytes",22,sub,true);
        const auto button=[&](home::Rect b,const char* name,bool execute){
          panel(c,b.x,b.y,b.w,b.h,execute?accent:selected);
          c.text(b.x+b.w/2,b.y+b.h/2+10,28,name,execute?rgb(0x0b1112):ink,false,true);
        };
        button(home::update::confirm,"実行する",true);
        button(home::update::cancel,"キャンセル",false);
        observatory::label(c,80,564,1120,state.status,24,sub,true);
        return;
      }
      if (state.offer.version[0]) {
        home::label(c,80,238,700,std::string("確認済みの最新版　")+state.offer.version,30,accent);
        home::label(c,80,298,700,std::string("対象　")+state.offer.profile+"　サイズ　"+std::to_string(state.offer.size)+" bytes",26,sub);
      } else {
        c.text(80, 238, 30, "更新情報は手動で確認してください", sub);
      }
      const auto updateButton=[&](home::Rect r,Color color){settings_style::panel(c,r.x,r.y,r.w,r.h,color);};
      const bool active=state.active;
      updateButton(home::update::check, active ? surface : selected);
      c.text(112, 399, 30, "最新版を確認", active ? sub : accent);
      updateButton(home::update::install, (!state.valid || active) ? surface : selected);
      c.text(462, 399, 30, "確認済みの版を更新", (!state.valid || active) ? sub : accent);
      c.text(80, 482, 28, state.stage, ink);
      if (state.total) {
        const unsigned pct = std::min<uint64_t>(100, uint64_t(state.received) * 100 / state.total);
        c.text(360, 482, 28, std::to_string(pct) + "%  " + std::to_string(state.received) +
                               "/" + std::to_string(state.total) + " bytes", sub);
      }
      c.text(80, 538, 28, state.status, sub);
      if (state.downloading) {
        updateButton(home::update::stop, selected); c.text(108, 612, 28, "ダウンロードを中止", ink);
      }
      if (state.previous[0]) {
        home::label(c,820,238,360,std::string("戻せる版　") + state.previous,28,sub);
        updateButton(home::update::rollback, active ? surface : selected);
        c.text(850, 399, 28, "前の版へ戻す…", active ? sub : ink);
      } else {
        c.text(820, 238, 28, "戻せる版はありません", sub);
      }

}
} // namespace pixovue::settings_style
