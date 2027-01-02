#pragma once

#include <cmath>
#include <cstdio>

#include "SettingsStyle.hpp"

namespace pixovue::cellular::ui {

enum class Action : uint8_t { None, Changed, PauseLte, LocateOnce, StopLocation, ToggleLocationDetails };
enum class ActiveLink : uint8_t { Offline, Wifi, Lte };
enum class UsageState : uint8_t { Normal, Warning, Restricted, Stopped };
enum class FixState : uint8_t { Unknown, Locating, Current, Previous, NoFix, Unsupported, Busy };

struct CommunicationView {
  ActiveLink active = ActiveLink::Offline;
  const char* status = "未接続";
  const char* failure = "未取得";
  int signalDbm = 0;
  bool signalKnown = false;
  uint32_t retrySeconds = 0;
  uint64_t usageBytes = 0;
  const char* lastSuccess = "未取得";
  bool supported = false;
  bool dialLocked = false;
  UsageState usage = UsageState::Normal;
};

struct LocationView {
  FixState state = FixState::Unknown;
  unsigned satellites = 0;
  double hdop = 0;
  uint32_t ageSeconds = 0;
  uint32_t elapsedSeconds = 0;
  double latitude = 0;
  double longitude = 0;
  bool showCoordinates = false;
  bool supported = false;
};

constexpr FixState fixWithHistory(FixState state, bool hasFix, uint32_t ageSeconds) {
  if (!hasFix || (state != FixState::Unknown && state != FixState::NoFix)) return state;
  return state == FixState::NoFix || ageSeconds > 1200 ? FixState::Previous : FixState::Current;
}

constexpr const char* usageLabel(UsageState usage) {
  switch (usage) {
    case UsageState::Warning: return "  警告";
    case UsageState::Restricted: return "  通信制限";
    case UsageState::Stopped: return "  LTE 停止";
    default: return "";
  }
}

inline constexpr int kControlX = 640;
inline constexpr int kControlWidth = 584;
inline constexpr int kControlHeight = 58;
inline constexpr int kControlTop = 144;
inline constexpr int kControlSpacing = 68;
inline constexpr uint64_t kMonthlyLimits[] = {
    0, 1'000'000'000, 2'000'000'000, 3'000'000'000, 5'000'000'000, 10'000'000'000,
    20'000'000'000, 50'000'000'000, 100'000'000'000,
};

constexpr int kPortraitControlTop = 576, kPortraitLocationTop = 152, kPortraitControlSpacing = 76;
constexpr settings_navigation::MenuTile control(int row, bool portrait = false, int page=settings_navigation::kCommunicationPage) {
  if (portrait) return {48,(page==settings_navigation::kLocationPage?kPortraitLocationTop:kPortraitControlTop)+kPortraitControlSpacing*row,704,64};
  return {kControlX, kControlTop + kControlSpacing * row, kControlWidth, kControlHeight};
}

inline Action edit(int page, int x, int y, Config& draft, bool portrait = false) {
  int row = (y - control(0,portrait,page).y) / (portrait ? kPortraitControlSpacing : kControlSpacing);
  if (row < 0 || row > 5 || !control(row,portrait,page).contains(x, y)) return Action::None;
  if (page == settings_navigation::kCommunicationPage) {
    switch (row) {
      case 0: draft.mode = static_cast<LinkMode>((static_cast<unsigned>(draft.mode) + 1) % 3); break;
      case 1: draft.preset = static_cast<ApnPreset>((static_cast<unsigned>(draft.preset) + 1) % 3); break;
      case 2: draft.roamingAllowed = !draft.roamingAllowed; break;
      case 3: {
        const auto* next = std::upper_bound(std::begin(kMonthlyLimits), std::end(kMonthlyLimits),
                                           draft.monthlyLimitBytes);
        draft.monthlyLimitBytes = next == std::end(kMonthlyLimits) ? 0 : *next;
        break;
      }
      case 4: draft.fitLimit = !draft.fitLimit; break;
      case 5:
        draft.ltePaused = !draft.ltePaused;
        if (draft.ltePaused) return Action::PauseLte;
        break;
    }
    return Action::Changed;
  }
  if (page != settings_navigation::kLocationPage) return Action::None;
  switch (row) {
    case 0:
      draft.gnssMode = static_cast<GnssMode>((static_cast<unsigned>(draft.gnssMode) + 1) % 3);
      return draft.gnssMode == GnssMode::Off ? Action::StopLocation : Action::Changed;
    case 1: return Action::LocateOnce;
    case 2:
      draft.gnssMode = GnssMode::Off;
      return Action::StopLocation;
    case 3: return Action::ToggleLocationDetails;
    default: return Action::None;
  }
}

inline void drawControl(Canvas& c, bool portrait, int index, std::string_view label, std::string_view value = {},
                        int page=settings_navigation::kCommunicationPage) {
  const auto box = control(index,portrait,page);
  c.rect(box.x,box.y+box.h-1,box.w,1,settings_style::rule);
  c.text(box.x+10,box.y+38,24,label,settings_style::ink);
  const auto fitted=uitext::fitText(value,portrait?278:250,24,18,0);
  c.text(box.x + box.w - 22, box.y + 38, fitted.size, fitted.value, settings_style::secondary, true);
}

// Center the text between dividers. The landscape settings rows use a
// different line pitch, so keep their existing typography and offsets.
inline void portraitStat(Canvas& c,int baseline,std::string_view label,std::string_view value,
                         Color color=settings_style::accent) {
  c.text(48,baseline,26,label,home::ink);
  const auto fitted=uitext::fitText(value,435,26,20,0);
  c.text(752,baseline,fitted.size,fitted.value,color,true);
  c.rect(48,baseline+17,704,1,settings_style::rule);
}

inline void drawCommunication(Canvas& c, const Config& draft, const CommunicationView& view,
                              bool portrait = false) {
  const char* mode = draft.mode == LinkMode::WifiOnly ? "Wi-Fi 専用" :
                     draft.mode == LinkMode::Automatic ? "自動" : "LTE 専用";
  const char* preset = draft.preset == ApnPreset::ExciteFit ? "エキサイトモバイル Fit" :
                       draft.preset == ApnPreset::Custom ? (draft.configured() ? "カスタム" : "カスタム未設定") : "未設定";
  char limit[27], signal[24], retry[24];
  constexpr Color warning=rgb(0xe8c18d);
  char amount[24];
  std::snprintf(amount,sizeof amount,"%.2f",double(view.usageBytes)/1e9);
  if (draft.monthlyLimitBytes)
    std::snprintf(limit, sizeof limit, "%.2f GB", double(draft.monthlyLimitBytes) / 1e9);
  if (view.signalKnown) std::snprintf(signal, sizeof signal, "%d dBm", view.signalDbm);
  if (view.retrySeconds) std::snprintf(retry, sizeof retry, "%u 秒", unsigned(view.retrySeconds));

  const char* link = view.active == ActiveLink::Wifi ? "Wi-Fi" : view.active == ActiveLink::Lte ? "LTE" : "オフライン";
  const char* ppp = view.dialLocked ? "LTE 発呼未承認" : view.supported ? view.status : "利用不可";
  const auto ticks=[&](int y,int width) {
    if(!draft.monthlyLimitBytes)return;
    constexpr uint64_t marks[]={2'000'000'000,2'500'000'000,2'800'000'000};
    constexpr const char* labels[]={"2.0","2.5","2.8"};
    for(int i=0;i<3;++i)if(marks[i]<draft.monthlyLimitBytes){
      const int x=48+int(double(marks[i])*width/draft.monthlyLimitBytes);
      c.circle({x,y},5,settings_style::accent);
      c.text(x,y+27,17,labels[i],settings_style::muted,false,true);
    }
  };
  if (portrait) {
    const Color usageColor=view.usage==UsageState::Normal?settings_style::ink:warning;
    const auto measure=uitext::fitText(amount,599,144,46,0);
    c.text(48,330,measure.size,measure.value,usageColor);
    c.text(64+home::advance(measure.value,measure.size),330,38,"GB",settings_style::muted);
    c.text(48,384,25,draft.monthlyLimitBytes?std::string("月間推定使用量 / ")+limit:"月間推定使用量 / 上限未設定",settings_style::muted);
    c.rect(48,408,704,4,settings_style::rule);
    const int filled=draft.monthlyLimitBytes?int(std::clamp<double>(double(view.usageBytes)/draft.monthlyLimitBytes,0,1)*704):0;
    if(filled)c.rect(48,408,filled,4,usageColor);
    ticks(410,704);
    c.text(48,486,29,std::string(link)+"　・　"+ppp+(view.signalKnown?std::string("　・　")+signal:""),view.dialLocked?warning:settings_style::secondary);
    c.text(48,520,20,std::string("次回試行 ")+(view.retrySeconds?retry:"未定")+"　・　最終成功 "+(view.lastSuccess?view.lastSuccess:"未取得"),settings_style::muted);
    c.text(48,548,19,std::string("候補回線 ")+(view.failure?view.failure:"未取得"),settings_style::faint);
  } else {
    const Color usageColor=view.usage==UsageState::Normal?settings_style::ink:warning;
    const auto measure=uitext::fitText(amount,461,144,36,0);
    c.text(48,320,measure.size,measure.value,usageColor);
    c.text(64+home::advance(measure.value,measure.size),320,38,"GB",settings_style::muted);
    c.text(48,354,25,draft.monthlyLimitBytes?std::string("月間推定使用量 / ")+limit:"月間推定使用量 / 上限未設定",settings_style::muted);
    c.rect(48,390,536,5,settings_style::rule);
    const int filled=draft.monthlyLimitBytes?int(std::clamp<double>(double(view.usageBytes)/draft.monthlyLimitBytes,0,1)*536):0;
    if(filled)c.rect(48,390,filled,5,usageColor);
    ticks(392,536);
    c.text(48,494,24,std::string(link)+"　・　"+ppp+(view.signalKnown?std::string("　・　")+signal:""),view.dialLocked?warning:settings_style::secondary);
    c.text(48,526,19,std::string("次回試行 ")+(view.retrySeconds?retry:"未定")+"　・　最終成功 "+(view.lastSuccess?view.lastSuccess:"未取得"),settings_style::muted);
    c.text(48,555,19,std::string("候補回線 ")+(view.failure?view.failure:"未取得"),settings_style::faint);
  }
  drawControl(c,portrait,0,"回線",mode);
  drawControl(c,portrait,1,"APN",preset);
  drawControl(c,portrait,2,"ローミング",draft.roamingAllowed?"許可":"停止");
  drawControl(c,portrait,3,"月間上限",draft.monthlyLimitBytes?limit:"未設定");
  drawControl(c,portrait,4,"Fit 保護",draft.fitLimit?"ON":"OFF");
  drawControl(c,portrait,5,"LTE 一時停止",draft.ltePaused?"停止中":"OFF");
  if(portrait) {
    c.text(48,1056,19,"Fit: 2.0 GB 警告　2.5 GB 制限　2.8 GB 停止",settings_style::faint);
    c.text(48,1084,19,"通信量は端末推定値・請求量ではありません",settings_style::faint);
  } else {
    c.text(640,590,18,"カスタム APN は USB 設定　・　LTE 停止時は LTE 防災受信も停止",settings_style::faint);
    c.text(48,642,20,"通信量は端末推定値・請求量ではありません",settings_style::muted);
  }
}

inline void drawLocation(Canvas& c, const Config& draft, const LocationView& view,
                         bool portrait = false) {
  const char* mode = draft.gnssMode == GnssMode::Periodic ? "15 分ごと" :
                     draft.gnssMode == GnssMode::OnDemand ? "必要時のみ" : "オフ";
  const bool haveFix = view.state == FixState::Current || view.state == FixState::Previous;
  const char* state = "測位待ち";
  if (!view.supported || view.state == FixState::Unsupported) state = "非対応";
  else if (view.state == FixState::Locating) state = "測位中";
  else if (view.state == FixState::Busy) state = "PPP 中の測位不可";
  else if (haveFix) state = view.state == FixState::Previous || view.ageSeconds > 1200 ? "前回位置" : "測位済み";
  char satellites[24], hdop[24], elapsed[24], age[24];
  std::snprintf(satellites, sizeof satellites, "%u", view.satellites);
  std::snprintf(hdop, sizeof hdop, "%.2f", view.hdop);
  std::snprintf(elapsed, sizeof elapsed, "%u 秒", unsigned(view.elapsedSeconds));
  std::snprintf(age, sizeof age, "%u 秒", unsigned(view.ageSeconds));
  const auto stat = [&](int index,std::string_view name,std::string_view value) {
    if(portrait) portraitStat(c,574+index*61,name,value);
    else settings_style::row(c,180+index*64,name,value,48,584);
  };
  stat(0,"状態",state);
  stat(1,"衛星数",haveFix?satellites:"未取得");
  stat(2,"HDOP",haveFix&&std::isfinite(view.hdop)?hdop:"未取得");
  stat(3,"測位経過",view.state==FixState::Busy?"--":elapsed);
  stat(4,"最終測位",haveFix?age:"未取得");
  if (view.showCoordinates && view.supported && haveFix &&
      std::isfinite(view.latitude) && std::abs(view.latitude) <= 90 &&
      std::isfinite(view.longitude) && std::abs(view.longitude) <= 180) {
    char text[56];
    std::snprintf(text, sizeof text, "%.5f°  %.5f°", view.latitude, view.longitude);
    stat(5,"端末内座標",text);
  } else stat(5,"端末内座標","非表示");
  if(!portrait) {
    c.text(48,594,22,"GNSS　・　端末内の位置情報",settings_style::muted);
    c.text(48,626,19,"座標は明示操作時のみ表示　・　送信しません",settings_style::faint);
    c.text(48,656,19,"PPP 中は測位を開始できません",settings_style::faint);
  } else {
    c.text(48,1000,19,"座標は明示操作時のみ表示　・　端末外へ送信しません",settings_style::faint);
    c.text(48,1030,19,"PPP 使用中は測位できません",settings_style::muted);
  }
  drawControl(c,portrait,0,"測位モード",mode,settings_navigation::kLocationPage);
  drawControl(c,portrait,1,"一度だけ測位",{},settings_navigation::kLocationPage);
  drawControl(c,portrait,2,"測位を停止",{},settings_navigation::kLocationPage);
  drawControl(c,portrait,3,view.showCoordinates?"座標を閉じる":"座標を表示",{},settings_navigation::kLocationPage);
}

}  // namespace pixovue::cellular::ui
