#pragma once

#include "CellularUi.hpp"
#include "DisplayOrientationControls.hpp"
#include "ObservatoryUpdate.hpp"

namespace pixovue::portrait_settings {
using home::Rect;
using settings_style::accent;
using settings_style::surface;
using home::ink;
using home::muted;

inline constexpr int kLeft = 36, kRight = 764, kWidth = kRight - kLeft;
inline constexpr int kFooterTop = 1148;
inline constexpr Color kBackground=rgb(0x0b1112);
inline constexpr Color kRule=rgb(0x344540);

constexpr Rect row(int index, int top = 152, int pitch = 76, int height = 64) {
  return {kLeft,top+index*pitch,kWidth,height};
}

template<typename R> constexpr Point center(R box) { return {box.x+box.w/2,box.y+box.h/2}; }
constexpr Point noTouch{-1,-1};

class Layout {
 public:
  explicit Layout(Canvas& canvas) : canvas_(&canvas) {}
  Layout(int x, int y) : touch_{x,y} {}
  Point hit() const { return hit_; }

  void text(int y, std::string_view text, int size = 24, Color color = muted) {
    if (canvas_) home::label(*canvas_, kLeft, y, kWidth, text, size, color);
  }

  void button(Rect box, Point action, std::string_view label, std::string_view value = {},
              Color background = surface, Color labelColor = ink, int reservedValueWidth = 0) {
    if (action.x >= 0 && box.contains(touch_.x,touch_.y)) hit_ = action;
    if (!canvas_) return;
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    if(action.x>=0)canvas_->traceAction(box.x,box.y,box.w,box.h,label);
#endif
    if (value.empty() || background.r!=surface.r || background.g!=surface.g || background.b!=surface.b)
      settings_style::panel(*canvas_,box.x,box.y,box.w,box.h,background);
    else canvas_->rect(box.x,box.y+box.h-1,box.w,1,kRule);
    const int baseline = box.y + box.h/2 + 9;
    if (value.empty()) {
      const auto fitted = uitext::fitText(label,box.w-20,26,18,0);
      canvas_->text(box.x+box.w/2,baseline,fitted.size,fitted.value,labelColor,false,true);
    } else {
      const int valueWidth = reservedValueWidth ? reservedValueWidth : box.w * 2 / 5;
      const auto split = reservedValueWidth && label.size()>20 ? label.rfind(' ',18) : std::string_view::npos;
      if (split == std::string_view::npos)
        home::label(*canvas_,box.x+16,baseline,box.w-valueWidth-20,label,26,labelColor);
      else {
        home::label(*canvas_,box.x+12,baseline-14,box.w-valueWidth-18,label.substr(0,split),24,labelColor);
        home::label(*canvas_,box.x+12,baseline+14,box.w-valueWidth-18,label.substr(split+1),24,labelColor);
      }
      const bool toggle=value=="ON"||value=="OFF";
      const bool on=value=="ON";
      const bool slider=toggle&&valueWidth>=95;
      const auto fitted = uitext::fitText(toggle?(on?"オン":"オフ"):value,valueWidth-18-(slider?32:0),24,18,0);
      canvas_->text(box.x+box.w-(slider?60:18),baseline,fitted.size,fitted.value,toggle?(on?settings_style::secondary:muted):accent,true);
      if(slider){
        const int end=box.x+box.w-24;
        canvas_->rect(end-29,baseline-10,29,3,on?settings_style::secondary:kRule);
        canvas_->circle({on?end:end-29,baseline-9},7,on?settings_style::secondary:settings_style::faint);
      }
    }
  }

  void choice(Rect box, Point action, std::string_view label, bool selected) {
    button(box,action,label,{},selected?settings_style::selected:surface);
    if(canvas_&&selected)home::portraitSelection(*canvas_,box,accent);
  }

  void separator(int y) {
    if(canvas_)canvas_->rect(48,y,704,1,kRule);
  }

  void footerChoice(Rect box,Point action,std::string_view label,bool disabled,bool split) {
    if(action.x>=0&&box.contains(touch_.x,touch_.y))hit_=action;
    if(!canvas_)return;
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    if(action.x>=0)canvas_->traceAction(box.x,box.y,box.w,box.h,label);
#endif
    settings_style::control(*canvas_,box,label,disabled?settings_style::faint:accent,split);
  }

  void menuChoice(Rect box,Point action,std::string_view caption) {
    if(action.x>=0&&box.contains(touch_.x,touch_.y))hit_=action;
    if(!canvas_)return;
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    canvas_->traceAction(box.x,box.y,box.w,box.h,caption);
#endif
    canvas_->rect(box.x,box.y,box.w,1,kRule);
    home::label(*canvas_,box.x+7,box.y+box.h/2+8,box.w-48,caption,23,ink);
    const int x=box.x+box.w-17,y=box.y+box.h/2;
    canvas_->line({x-6,y-7},{x,y},accent,2);
    canvas_->line({x,y},{x-6,y+7},accent,2);
  }

  void sceneChoice(Rect box,Point action,std::string_view label,std::string_view seconds,bool enabled,bool ready) {
    if(action.x>=0&&box.contains(touch_.x,touch_.y))hit_=action;
    if(!canvas_)return;
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    canvas_->traceAction(box.x,box.y,box.w,box.h,label);
#endif
    canvas_->rect(48,box.y,704,1,kRule);
    canvas_->circle({box.x+12,box.y+35},6,enabled?settings_style::secondary:settings_style::faint);
    home::label(*canvas_,box.x+29,box.y+43,264,label,24,enabled?ink:muted);
    canvas_->text(box.x+box.w-6,box.y+43,22,seconds,muted,true);
    if(enabled&&!ready)canvas_->circle({box.x+289,box.y+38},3,settings_style::warning);
  }

  void smartNumber(Rect box,std::string_view label,std::string_view value) {
    if(!canvas_)return;
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    for(bool more:{false,true}){
      const auto key=settings_style::adjustmentBox(box,more);
      canvas_->traceAction(key.x,key.y,key.w,key.h,std::string(label)+(more?"＋":"−"));
    }
#endif
    settings_style::flatRow(*canvas_,box,label,value,true);
  }

  void adjust(Rect box, Point minus, Point plus, std::string_view label, std::string_view value) {
    button({box.x,box.y,box.w-156,box.h},noTouch,label,value);
    button({box.x+box.w-146,box.y,68,box.h},minus,"−");
    button({box.x+box.w-68,box.y,68,box.h},plus,"＋");
  }

 private:
  Canvas* canvas_ = nullptr;
  Point touch_ = noTouch, hit_ = noTouch;
};

inline void header(Canvas& c, int page) {
  settings_style::header(c,page);
}

inline void footerControls(Layout& ui,int page) {
  const auto items=settings_style::footerItems(page);
  for(unsigned i=0;i<items.count;++i){
    const auto action=items.actions[i];
    const auto box=settings_style::footerBox(true,page,i);
    const bool enabled=settings_style::footerEnabled(page,action);
    ui.footerChoice(box,enabled?settings_style::footerTarget(action):noTouch,
                    settings_style::footerCaption(page,action),!enabled,i>0);
  }
}

inline void footer(Canvas& c,int page,const char* notice) {
  settings_style::footer(c,page,notice,true);
}

inline std::string percent(int amount) { return std::to_string(amount)+"%"; }
inline const char* on(bool enabled) { return enabled ? "ON" : "OFF"; }

inline void sceneOrder(Layout& ui, bool second, const Settings& settings, const bool* available) {
  using Action = settings_navigation::RotationAction;
  for (int i=0;i<settings_navigation::kRowsPerPage;++i) {
    const int index = i + (second ? settings_navigation::kRowsPerPage : 0);
    if (index >= int(kRotationCount)) break;
    const auto& e = settings.rotation[index];
    const auto coord = [&](Action action) { return center(settings_navigation::rotationActionRect(action,index,800)); };
    const auto r = row(i,154,77,71);
    const bool ready = available && available[static_cast<unsigned>(e.id)];
    const auto value=std::to_string(e.seconds)+"秒";
    ui.sceneChoice({48,r.y,510,r.h},coord(Action::Toggle),settings_style::settingsSceneLabel(e.id),value,e.enabled,ready);
    ui.button({558,r.y,48,r.h},coord(Action::Decrease),"−");
    ui.button({606,r.y,48,r.h},coord(Action::Increase),"＋");
    ui.button({654,r.y,48,r.h},index>0?coord(Action::MoveUp):noTouch,"↑",{},surface,index>0?ink:muted);
    const bool canMoveDown=index+1<int(kRotationCount);
    ui.button({702,r.y,50,r.h},canMoveDown?coord(Action::MoveDown):noTouch,"↓",{},surface,canMoveDown?ink:muted);
  }
}

inline void updateControls(Layout& ui,bool modal) {
  if(modal){
    ui.footerChoice(settings_style::updateDecision(true,false),center(home::update::confirm),"更新を開始",false,false);
    ui.footerChoice(settings_style::updateDecision(true,true),center(home::update::cancel),"キャンセル",false,true);
    return;
  }
  ui.button(settings_style::otaRollbackChoice(true),center(home::update::rollback),"前の版へ戻す");
  ui.button(settings_style::otaStopChoice(true),center(home::update::stop),"ダウンロードを中止");
}

inline void updatePage(Canvas& c,const settings_style::UpdateState& state) {
  settings_style::updatePage(c,state);
}

inline constexpr Rect kOtaProgress=observatory::kPortraitOtaProgress;
inline constexpr Rect kOtaStop=observatory::kPortraitOtaStop;

inline void drawOtaInstall(Canvas& c,const char* version,const char* stage,unsigned percent,
                           bool downloading,bool full) {
  observatory::updateProgress(c,version,stage,percent,downloading,full,true);
}

inline constexpr home::Rect profileChoice(bool portrait,int index) {
  const int width=portrait?704:1184;
  if(index<2)return {48+index*width/2,portrait?933:586,width/2,61};
  return {48+(index-2)*width/2,portrait?1122:670,width/2,66};
}

inline Point profileTouch(bool portrait,int x,int y) {
  for(int i=0;i<4;++i)
    if(profileChoice(portrait,i).contains(x,y))
      return i==3?center(home::closeRegion):center(home::serviceLayout::column(i));
  return noTouch;
}

template<class RotationView>
inline void profile(Canvas& c,const RotationView& view) {
  const bool portrait=c.height()>c.width();
  const int width=c.width()-96;
  settings_style::sectionHeader(c,"巡回プロファイル","Smart profile  ・  自動選択");
  const std::string_view current=!view.enabled?"従来モード":
      view.profile==SmartProfile::Work?"Work":profileLabel(view.profile);
  home::label(c,48,259,width,current,95,ink);
  home::label(c,48,316,width,view.until.empty()?view.reason:view.until+"まで ・ "+view.reason,28,muted);
  const auto count=std::min(view.candidateCount,view.candidates.size());
  if(!count||!view.enabled)home::label(c,48,402,width,"優先候補なし",28,muted);
  else for(size_t i=0;i<count;++i)
    settings_style::row(c,399+int(i)*(portrait?78:44),view.candidates[i],"優先",48,48+width,settings_style::secondary);
  const std::string until=view.until.empty()?"適用期間　未設定":"適用期間　"+view.until;
  settings_style::control(c,profileChoice(portrait,0),"プロファイルを選択");
  settings_style::control(c,profileChoice(portrait,1),until,accent,true);
  const auto footer=profileChoice(portrait,2);
  c.rect(48,footer.y-5,width,1,settings_style::rule);
  settings_style::control(c,footer,view.automatic?"自動選択　オン":"自動選択　オフ");
  settings_style::control(c,profileChoice(portrait,3),"戻る",accent,true);
  c.text(48,portrait?1228:773,19,"スマートローテーション",settings_style::faint);
}

template<class RotationView>
inline void profileLandscape(Canvas& c,const RotationView& view) { profile(c,view); }

inline void pageControls(Layout& ui,int page,const Settings& s,const bool* available,settings_style::State state) {
  const auto field = [&](int index,Point point,std::string_view label,std::string_view value = {}) {
    ui.button(row(index),point,label,value);
  };
  const auto& a=s.disaster;
  const auto& smart=s.smartRotation;
  switch (page) {
    case settings_navigation::kMenuPage:
      for(size_t i=0;i<std::size(settings_style::menuPages);++i)
        ui.menuChoice(settings_style::menuChoice(true,i),settings_style::menuTarget(i),settings_style::menuCaption(i));
      break;
    case 0: case 11:
      sceneOrder(ui,page==11,s,available);
      break;
    case 1: {
      const auto adjust = [&](int index, int first, std::string_view label, std::string_view value) {
        const auto b = settings_style::adjustments[first], c = settings_style::adjustments[first+1];
        ui.adjust(row(index,152,79,66),{b.x+12,b.y+12},{c.x+12,c.y+12},label,value);
      };
      adjust(0,0,"明るさ",percent(s.brightnessPct));
      ui.button(row(1,152,79,66),{650,175},"テーマ",s.theme==Theme::Auto?"自動":s.theme==Theme::Light?"ライト":"ダーク");
      ui.button(row(2,152,79,66),{300,248},"夜間",on(s.nightEnabled));
      adjust(3,2,"夜間輝度",percent(s.nightBrightnessPct));
      adjust(4,4,"夜間の開始",minuteText(s.nightFromMinute));
      adjust(5,6,"夜間の終了",minuteText(s.nightUntilMinute));
      ui.button(row(6,152,79,66),{300,410},"動き",s.motion==Motion::Gentle?"gentle":"off");
      ui.button(row(7,152,79,66),{650,410},"チャイム",state.chimeFailed?"利用不可":on(s.chime.enabled));
      ui.button(row(8,152,79,66),{300,480},"Wi-Fi 設定を開く");
      ui.button(row(10,152,79,66),{300,650},"初期設定に戻す",{},surface,home::caution);
      ui.text(1032,std::string("Pixovue API　")+state.api+"　・　位置情報秘匿 ON");
      ui.text(1067,"詳細診断　USB STATUS");
      if (state.status && *state.status) ui.text(1103,state.status,22);
      break;
    }
    case 2:
      field(0,{250,182},"描画品質",qualityName(s.renderQuality));
      field(1,{250,270},"ディザリング",on(s.dithering));
      ui.text(350,"LCD出力　"+std::to_string(state.bits)+" bit");
      field(4,{250,440},"描画品質診断を開く");
      ui.text(568,"保存後の描画設定を診断へ反映");
      break;
    case 3:
      field(0,{250,185},"毎時チャイム",on(s.chime.enabled));
      for (int i=0;i<3;++i) {
        constexpr const char* labels[]={"音量","開始","終了"};
        const int y=settings_style::kChimeControlY[i]+25;
        const auto value=i==0?percent(s.chime.volumePct):minuteText(i==1?s.chime.fromMinute:s.chime.untilMinute);
        ui.adjust(row(i+1),{settings_style::kChimeControlMinusX+30,y},{settings_style::kChimeControlPlusX+30,y},labels[i],value);
      }
      ui.text(470,state.chimeFailed?"音声出力エラー":"夜間・時刻未同期では鳴りません");
      break;
    case 4:
      field(0,{250,180},"気象警報",on(a.weatherAlertsEnabled));
      field(1,{250,270},"重大警報の割り込み",on(a.alertInterruptEnabled));
      field(2,{250,360},"夜間の警報取得",on(a.alertNightPolling));
      field(3,{250,450},"緊急地震速報",on(a.eewEnabled));
      ui.text(492,std::string("受信状態　")+(!a.eewEnabled?"停止中":!state.eewEnabled?"保存後に接続":state.eewConnected?
              (state.eewGap?"受信中・未受信区間あり":"受信中"):state.eewSubscribing?"購読中":"未接続・復旧待ち"));
      ui.text(546,"気象庁の公式情報を確認してください");
      break;
    case 5: case 6: {
      const bool tsunami=page==6;
      field(0,{250,164},tsunami?"津波警報音":"警報音",on(tsunami?a.tsunamiWarningSound:a.warningSound));
      field(1,{800,164},tsunami?"津波注意報音":"予報音",on(tsunami?a.tsunamiAdvisorySound:a.forecastSound));
      const int levels[]={tsunami?a.tsunamiWarningDay:a.warningDay,tsunami?a.tsunamiAdvisoryDay:a.forecastDay,
          tsunami?a.tsunamiWarningNight:a.warningNight,tsunami?a.tsunamiAdvisoryNight:a.forecastNight};
      const char* labels[]={"警報・昼",tsunami?"注意報・昼":"予報・昼","警報・夜",tsunami?"注意報・夜":"予報・夜"};
      for (int i=0;i<4;++i) {
        const auto minus=audio_controls::button(false,i%2,i/2);
        const auto plus=audio_controls::button(true,i%2,i/2);
        ui.adjust(row(i+2),{minus.x+30,minus.y+30},{plus.x+30,plus.y+30},labels[i],percent(levels[i]));
      }
      if (!tsunami) {
        constexpr const char* intensity[]={"0","1","2","3","4","5弱","5強","6弱","6強","7"};
        field(6,{250,408},"夜間警報音",on(a.nightWarning));
        field(7,{800,408},"夜間予報音",on(a.nightForecast));
        field(8,{250,490},"予報の通知震度",intensity[std::min<size_t>(a.forecastThreshold,std::size(intensity)-1)]);
        field(9,{800,490},"全国警報音",on(a.nationwideWarning));
      }
      const int next=tsunami?6:10;
      field(next,{250,552},tsunami?"津波警報音を試聴":"警報音を試聴（テスト）");
      field(next+1,{800,552},tsunami?"津波注意報音を試聴":"予報音を試聴（テスト）");
      ui.text(row(next+2).y+22,state.chimeFailed?"音声出力不可":!tsunami&&state.customWarning?
          "登録した警報音を使用・試聴はテスト音です。":"試聴はテスト音です。実際の警報ではありません。",22);
      break;
    }
    case 8: {
      field(0,center(smart_controls::mode[smart.enabled?0:1].box),"切替方式",smart.enabled?"Smart 有効":"固定順");
      const char* labels[]={"夜間の優先抑制","切替理由を表示","降水予報","通信障害","大気質","宇宙天気",
          "自然現象新着","連続優先上限","待ち判定","プロファイル"};
      const bool enabled[]={smart.quietAtNight,smart.showReason,smart.precipitation,smart.infraAnomaly,
          smart.airQuality,smart.spaceWeather,smart.earthEvent};
      for (int i=0;i<10;++i) {
        const std::string value=i<7?on(enabled[i]):i==7?std::to_string(smart.maxPriorityConsecutive):
            i==8?std::to_string(smart.maxStarvationSec)+" 秒":smart.profilesEnabled?"設定":"OFF";
        if(i==7||i==8)ui.smartNumber(row(i+1),labels[i],value);
        else field(i+1,center(smart_controls::rules[i].box),labels[i],value);
      }
      if (available) ui.text(1010,"実効待ち判定 "+std::to_string(Controller(s).smartStarvationSec(available))+" 秒");
      if(smart.enabled&&state.scheduledNight&&smart.quietAtNight) ui.text(1091,"夜間は優先表示を停止",23,home::caution);
      break;
    }
    case 9: {
      const char* labels[]={"地域の鉄道障害 (75)","全国の鉄道障害 (55)","燃料統計の更新 (20)",
          "生活物価の更新 (20)","暑さ指数・公式警報 (55)","外出予報 (40)"};
      const bool enabled[]={smart.transitDisruption,smart.nationwideRailDisruption,smart.fuelUpdated,
          smart.livingPriceUpdated,smart.outdoorExtreme,smart.outdoorForecast};
      for (int i=0;i<6;++i) field(i,{i%2==0?120:680,174+(i/2)*78},labels[i],on(enabled[i]));
      ui.smartNumber(row(6),"外出予報の暑さ指数",std::to_string(smart.outdoorForecastThreshold));
      field(7,center(smart_controls::journeyExtras),"移動の履歴・ロガー",on(s.journeyExtras));
      field(8,center(smart_controls::journeyElevation),"高度の取得（詳細のみ）",on(s.journeyElevation));
      ui.smartNumber(row(9),"月の予算",s.costBudgetUsd?std::to_string(s.costBudgetUsd)+" USD":"未設定");
      ui.text(933,"追加取得には提供元の許可も必要です",22);
      ui.text(974,"予算は推定費用の目安です。課金の上限は変更しません。",22);
      break;
    }
    case 10: {
      const auto& d=s.daily;
      constexpr const char* fuels[]={"レギュラー","ハイオク","軽油","灯油"};
      constexpr const char* prefectures[]={"北海道","青森県","岩手県","宮城県","秋田県","山形県","福島県","茨城県","栃木県","群馬県","埼玉県","千葉県","東京都","神奈川県","新潟県","富山県","石川県","福井県","山梨県","長野県","岐阜県","静岡県","愛知県","三重県","滋賀県","京都府","大阪府","兵庫県","奈良県","和歌山県","鳥取県","島根県","岡山県","広島県","山口県","徳島県","香川県","愛媛県","高知県","福岡県","佐賀県","長崎県","熊本県","大分県","宮崎県","鹿児島県","沖縄県"};
      field(0,{100,180},"鉄道 全国表示",on(d.showNationwide));
      for (int i=0;i<2;++i) {
        const auto r=row(i+1);
        const char* code=i==0?d.transitFixedRegion:d.fuelFixedPrefecture;
        const bool automatic=i==0?d.transitAutoRegion:d.fuelAutoPrefecture;
        const int index=code[0]?(code[0]-'0')*10+(code[1]-'0')-1:-1;
        const int y=260+i*80;
        ui.button({kLeft,r.y,352,r.h},noTouch,i==0?"鉄道地域":"燃料地域",
                  index>=0&&index<int(std::size(prefectures))?prefectures[index]:"未指定");
        ui.button({400,r.y,130,r.h},{825,y},automatic?"自動":"固定",{},automatic?settings_style::selected:surface);
        ui.button({542,r.y,105,r.h},{975,y},"−");
        ui.button({659,r.y,105,r.h},{1095,y},"＋");
      }
      field(3,{100,420},"燃料品目",fuels[d.fuelProduct%std::size(fuels)]);
      field(4,{100,500},"生活物価","全国CPI・野菜卸売価格");
      field(5,{100,580},"暑さ指数",on(d.wbgtEnabled));
      field(6,{100,660},"室内と天気の地点が同じ",on(d.indoorWeatherSameSite));
      break;
    }
    case 13: {
      const auto& g=s.gallery;
      const char* themes[]={"Fine Art","Time Travel","Historical Atlas","Natural History","Vintage Design","Japanese Heritage","Mixed Gallery","世界の名画"};
      const char* modes[]={"美術館","没入","作品解説","歴史資料"};
      const uint32_t intervals[]={60,300,900,1800,3600,10800,86400};
      const char* intervalNames[]={"1 分","5 分","15 分","30 分","1 時間","3 時間","24 時間"};
      const auto k=std::find(std::begin(intervals),std::end(intervals),g.artworkIntervalSeconds)-std::begin(intervals);
      const char* labels[]={"Gallery","テーマ","表示モード","作品切替","日本語翻訳","AI解説","時計表示"};
      const char* values[]={on(g.enabled),themes[static_cast<unsigned>(g.theme)%std::size(themes)],
          modes[static_cast<unsigned>(g.viewMode)%std::size(modes)],intervalNames[k<std::ptrdiff_t(std::size(intervals))?k:2],
          on(g.translateJapanese),on(g.aiDescription),on(g.showClock)};
      for(int i=0;i<7;++i)
        ui.button(settings_style::galleryRow(true,i),settings_style::gallerySettingPoint(i),labels[i],values[i],surface,ink,110);
      constexpr const char* providers[]={"Europeana","Art Institute of Chicago","The Met","Cleveland Museum of Art",
          "Smithsonian","Japan Search","National Diet Library","Rijksmuseum"};
      for(int i=0;i<int(std::size(providers));++i){
        const int index=i+7;
        ui.button(settings_style::galleryRow(true,index),settings_style::gallerySettingPoint(index),providers[i],
                  on((g.providerMask&(1u<<i))!=0),surface,ink,80);
      }
      ui.text(1120,"Galleryの画面切替は表示順設定で変更",22);
      break;
    }
    case 14: {
      const auto& alerts=s.spaceWeatherAlerts;
      field(0,{250,170},"速報データ取得",on(alerts.pollingEnabled));
      field(1,{250,245},"画面割り込み",on(alerts.visualInterruptEnabled));
      field(2,{250,320},"夜間も取得",on(alerts.nightPolling));
      field(3,{250,395},"速報チャイム",on(alerts.soundEnabled));
      for (int i=0;i<2;++i) {
        const int y=settings_style::kSpaceVolumeControlY[i]+24;
        ui.adjust(row(i+4),{settings_style::kChimeControlMinusX+30,y},{settings_style::kChimeControlPlusX+30,y},
                  i==0?"通常時の音量":"夜間の音量",percent(i==0?alerts.soundVolumePct:alerts.nightVolumePct));
      }
      ui.text(620,"公式速報と観測閾値判定を分けて表示します。",22);
      ui.text(666,"音声は合成チャイムのみ。地震・津波の表示が優先されます。",22);
      break;
    }
  }
}

inline void content(Canvas& c,int page,const Settings& settings,const bool* available,settings_style::State state) {
  Layout ui(c);
  pageControls(ui,page,settings,available,state);
}

inline Point mapTouch(int page,int x,int y,const Settings& settings,bool updateModal=false) {
  Layout ui(x,y);
  if (!updateModal) {
    footerControls(ui,page);
    if (ui.hit().x>=0) return ui.hit();
  }
  if (page==7) updateControls(ui,updateModal);
  else if (page==settings_navigation::kCommunicationPage || page==settings_navigation::kLocationPage) {
    if(page==settings_navigation::kLocationPage){
      if(settings_style::locationModeChoice(true).contains(x,y))return center(cellular::ui::control(0,false,page));
      if(settings_style::locationStopChoice(true).contains(x,y))return center(cellular::ui::control(2,false,page));
      return noTouch;
    }
    if(cellular::ui::monthlyLimitStep(false).contains(x,y))
      return {cellular::ui::kControlX+16,center(cellular::ui::control(3,false,page)).y};
    if(cellular::ui::monthlyLimitStep(true).contains(x,y))
      return center(cellular::ui::control(3,false,page));
    for(int i=0;i<6;++i)
      if(i!=3&&cellular::ui::control(i,true,page).contains(x,y))return center(cellular::ui::control(i,false,page));
    return noTouch;
  } else pageControls(ui,page,settings,nullptr,{});
  return ui.hit();
}
}  // namespace pixovue::portrait_settings
