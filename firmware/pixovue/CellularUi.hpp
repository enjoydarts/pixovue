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

inline constexpr home::Rect monthlyLimitStep(bool more) {
  const auto box=control(3,true);
  return settings_style::adjustmentBox({box.x,box.y,box.w,box.h},more);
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
        const auto first=std::begin(kMonthlyLimits),last=std::end(kMonthlyLimits);
        if(!portrait&&x<kControlX+44){
          const auto previous=std::lower_bound(first,last,draft.monthlyLimitBytes);
          draft.monthlyLimitBytes=previous==first?*(last-1):*(previous-1);
        }else{
          const auto next=std::upper_bound(first,last,draft.monthlyLimitBytes);
          draft.monthlyLimitBytes=next==last?0:*next;
        }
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
  if(index==4||index==5) {
    settings_style::flatRow(c,{box.x,box.y,box.w,box.h},label,value);
    return;
  }
  c.rect(box.x,box.y+box.h-1,box.w,1,settings_style::rule);
  c.text(box.x+10,box.y+38,24,label,settings_style::ink);
  const auto fitted=uitext::fitText(value,portrait?278:250,24,18,0);
  c.text(box.x + box.w - 22, box.y + 38, fitted.size, fitted.value, settings_style::secondary, true);
}

inline void drawCommunication(Canvas& c, const Config& draft, const CommunicationView& view,
                              bool portrait = false) {
  const char* mode = draft.mode == LinkMode::WifiOnly ? "Wi-Fi 専用" :
                     draft.mode == LinkMode::Automatic ? "自動" : "LTE 専用";
  const char* preset = draft.preset == ApnPreset::ExciteFit ? "エキサイト Fit" :
                       draft.preset == ApnPreset::Custom ? (draft.configured() ? "カスタム" : "カスタム未設定") : "未設定";
  char limit[27], signal[24], retry[24];
  constexpr Color warning=rgb(0xe8c18d);
  char amount[24];
  std::snprintf(amount,sizeof amount,"%.2f",double(view.usageBytes)/1e9);
  if (draft.monthlyLimitBytes)
    std::snprintf(limit, sizeof limit, draft.monthlyLimitBytes%1'000'000'000?"%.2f GB":"%.0f GB", double(draft.monthlyLimitBytes) / 1e9);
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
    c.text(48,330,measure.size,measure.value,settings_style::ink);
    c.text(64+home::advance(measure.value,measure.size),330,38,"GB",settings_style::muted);
    c.text(48,384,25,draft.monthlyLimitBytes?std::string("月間推定使用量 / ")+limit:"月間推定使用量 / 上限未設定",settings_style::muted);
    c.rect(48,408,704,4,settings_style::rule);
    const int filled=draft.monthlyLimitBytes?int(std::clamp<double>(double(view.usageBytes)/draft.monthlyLimitBytes,0,1)*704):0;
    if(filled)c.rect(48,408,filled,4,usageColor);
    ticks(410,704);
    home::label(c,48,486,704,std::string(link)+"　・　"+ppp+usageLabel(view.usage)+(view.signalKnown?std::string("　・　")+signal:""),29,view.dialLocked||view.usage!=UsageState::Normal?warning:settings_style::secondary);
    c.text(48,520,20,std::string("次回試行 ")+(view.retrySeconds?retry:"未定")+"　・　最終成功 "+(view.lastSuccess?view.lastSuccess:"未取得"),settings_style::muted);
    c.text(48,548,19,std::string("候補回線 ")+(view.failure?view.failure:"未取得"),settings_style::faint);
  } else {
    const Color usageColor=view.usage==UsageState::Normal?settings_style::ink:warning;
    const auto measure=uitext::fitText(amount,461,144,36,0);
    c.text(48,333,measure.size,measure.value,settings_style::ink);
    c.text(64+home::advance(measure.value,measure.size),333,38,"GB",settings_style::muted);
    c.text(48,367,25,draft.monthlyLimitBytes?std::string("月間推定使用量 / ")+limit:"月間推定使用量 / 上限未設定",settings_style::muted);
    c.rect(48,426,536,5,settings_style::rule);
    const int filled=draft.monthlyLimitBytes?int(std::clamp<double>(double(view.usageBytes)/draft.monthlyLimitBytes,0,1)*536):0;
    if(filled)c.rect(48,426,filled,5,usageColor);
    ticks(428,536);
    home::label(c,48,494,536,std::string(link)+"　・　"+ppp+usageLabel(view.usage)+(view.signalKnown?std::string("　・　")+signal:""),24,view.dialLocked||view.usage!=UsageState::Normal?warning:settings_style::secondary);
    c.text(48,526,19,std::string("次回試行 ")+(view.retrySeconds?retry:"未定")+"　・　最終成功 "+(view.lastSuccess?view.lastSuccess:"未取得"),settings_style::muted);
    c.text(48,555,19,std::string("候補回線 ")+(view.failure?view.failure:"未取得"),settings_style::faint);
  }
  drawControl(c,portrait,0,"回線",mode);
  drawControl(c,portrait,1,"APN",preset);
  drawControl(c,portrait,2,"ローミング",draft.roamingAllowed?"許可":"停止");
  if(portrait) {
    const auto box=control(3,true);
    settings_style::flatRow(c,{box.x,box.y,box.w,box.h},"月間上限",draft.monthlyLimitBytes?limit:"未設定",true);
  } else drawControl(c,portrait,3,"月間上限",draft.monthlyLimitBytes?limit:"未設定");
  drawControl(c,portrait,4,"Fit 保護",draft.fitLimit?"ON":"OFF");
  drawControl(c,portrait,5,"LTE 一時停止",draft.ltePaused?"ON":"OFF");
  if(portrait) {
    c.text(48,1056,19,"Fit: 2.0 GB 警告　2.5 GB 制限　2.8 GB 停止",settings_style::faint);
  } else {
    c.text(640,590,18,"カスタム APN は USB 設定　・　LTE 停止時は LTE 防災受信も停止",settings_style::faint);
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
    const int y=(portrait?201:190)+index*(portrait?101:65);
    settings_style::row(c,y,name,value,48,c.width()-(index==0?72:48),index==1&&view.state==FixState::Busy?
        settings_style::warning:settings_style::muted);
  };
  stat(0,"測位モード",mode);
  stat(1,"測位状態",state);
  stat(2,"衛星数",haveFix?satellites:"--");
  stat(3,"HDOP",haveFix&&std::isfinite(view.hdop)?hdop:"--");
  stat(4,"測位経過",view.state==FixState::Busy?"--":elapsed);
  stat(5,"最終測位",haveFix?std::string(age)+"前":"--");
  if (view.showCoordinates && view.supported && haveFix &&
      std::isfinite(view.latitude) && std::abs(view.latitude) <= 90 &&
      std::isfinite(view.longitude) && std::abs(view.longitude) <= 180) {
    char text[56];
    std::snprintf(text, sizeof text, "%.5f°  %.5f°", view.latitude, view.longitude);
    stat(6,"端末内座標",text);
  } else stat(6,"端末内座標","非表示");
  const auto modeButton=settings_style::locationModeChoice(portrait);
  const int x=modeButton.x+modeButton.w-6,y=modeButton.y+modeButton.h/2;
  c.line({x-7,y-7},{x,y},settings_style::accent,2);
  c.line({x,y},{x-7,y+7},settings_style::accent,2);
  const auto stop=settings_style::locationStopChoice(portrait);
  c.rect(stop.x,stop.y,stop.w,1,settings_style::rule);
  settings_style::control(c,stop,"測位を停止");
  home::label(c,portrait?48:365,portrait?950:642,portrait?704:840,
      "PPP 中は測位を開始できません",19,settings_style::faint);
}

}  // namespace pixovue::cellular::ui
