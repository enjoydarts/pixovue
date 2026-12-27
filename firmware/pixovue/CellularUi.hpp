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
  const char* failure = "—";
  int signalDbm = 0;
  bool signalKnown = false;
  uint32_t retrySeconds = 0;
  uint64_t usageBytes = 0;
  const char* lastSuccess = "—";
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

inline constexpr int kControlX = 56;
inline constexpr int kControlWidth = 568;
inline constexpr int kControlHeight = 58;
inline constexpr int kControlTop = 144;
inline constexpr int kControlSpacing = 68;
inline constexpr uint64_t kMonthlyLimits[] = {
    0, 1'000'000'000, 2'000'000'000, 3'000'000'000, 5'000'000'000, 10'000'000'000,
    20'000'000'000, 50'000'000'000, 100'000'000'000,
};

constexpr int kPortraitControlTop = 152, kPortraitControlSpacing = 76;
constexpr settings_navigation::MenuTile control(int row, bool portrait = false) {
  if (portrait) return {48,kPortraitControlTop+kPortraitControlSpacing*row,704,64};
  return {kControlX, kControlTop + kControlSpacing * row, kControlWidth, kControlHeight};
}

inline Action edit(int page, int x, int y, Config& draft, bool portrait = false) {
  int row = (y - control(0,portrait).y) / (portrait ? kPortraitControlSpacing : kControlSpacing);
  if (row < 0 || row > 5 || !control(row,portrait).contains(x, y)) return Action::None;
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

inline void drawControl(Canvas& c, bool portrait, int index, std::string_view label, std::string_view value = {}) {
  const auto box = control(index,portrait);
  if (portrait && !value.empty())
    c.rect(box.x,box.y+box.h-1,box.w,1,rgb(0x34495b));
  else
    settings_style::panel(c,box.x,box.y,box.w,box.h,settings_style::surface);
  c.text(box.x + 20, box.y + 38, 25, label, home::ink);
  c.text(box.x + box.w - 22, box.y + 38, 23, value, settings_style::accent, true);
}

// Center the text between dividers. The landscape settings rows use a
// different line pitch, so keep their existing typography and offsets.
inline void portraitStat(Canvas& c,int baseline,std::string_view label,std::string_view value,
                         Color color=settings_style::accent) {
  c.text(48,baseline,26,label,home::ink);
  const auto fitted=uitext::fitText(value,435,26,20,0);
  c.text(752,baseline,fitted.size,fitted.value,color,true);
  c.rect(48,baseline+17,704,1,rgb(0x34495b));
}

inline void drawCommunication(Canvas& c, const Config& draft, const CommunicationView& view,
                              bool portrait = false) {
  const char* mode = draft.mode == LinkMode::WifiOnly ? "Wi-Fi 専用" :
                     draft.mode == LinkMode::Automatic ? "自動" : "LTE 専用";
  const char* preset = draft.preset == ApnPreset::ExciteFit ? "エキサイトモバイル Fit" :
                       draft.preset == ApnPreset::Custom ? (draft.configured() ? "カスタム" : "カスタム未設定") : "未設定";
  char usage[48], limit[27], signal[24], retry[24];
  constexpr Color warning{0xf0, 0xcb, 0x91};
  std::snprintf(usage, sizeof usage, "%.2f GB%s", double(view.usageBytes) / 1e9, usageLabel(view.usage));
  if (draft.monthlyLimitBytes)
    std::snprintf(limit, sizeof limit, "%.2f GB", double(draft.monthlyLimitBytes) / 1e9);
  if (view.signalKnown) std::snprintf(signal, sizeof signal, "%d dBm", view.signalDbm);
  if (view.retrySeconds) std::snprintf(retry, sizeof retry, "%u 秒", unsigned(view.retrySeconds));

  drawControl(c, portrait, 0, "回線モード", mode);
  drawControl(c, portrait, 1, "APN", preset);
  drawControl(c, portrait, 2, "ローミング", draft.roamingAllowed ? "許可" : "停止");
  drawControl(c, portrait, 3, "LTE 月間上限", draft.monthlyLimitBytes ? limit : "未設定");
  drawControl(c, portrait, 4, "3 GB 以内を目指す", draft.fitLimit ? "ON" : "OFF");
  drawControl(c, portrait, 5, "LTE 一時停止", draft.ltePaused ? "停止中" : "OFF");

  const char* link = view.active == ActiveLink::Wifi ? "Wi-Fi" : view.active == ActiveLink::Lte ? "LTE" : "オフライン";
  const char* ppp = view.dialLocked ? "LTE 発呼未承認" : view.supported ? view.status : "利用不可";
  const auto stat = [&](int index, std::string_view label, std::string_view value,
                        Color color = settings_style::accent) {
    if(portrait)portraitStat(c,674+index*48,label,value,color);
    else settings_style::row(c,182+index*68,label,value,674,1200,color);
  };
  if (portrait) c.text(48,632,28,"通信状態",home::ink);
  stat(0,"選択回線",link);
  stat(1,"PPP",ppp,view.dialLocked?warning:settings_style::accent);
  stat(2,"候補回線",view.failure);
  stat(3,"電波",view.signalKnown?signal:"不明");
  stat(4,"次回試行",view.retrySeconds?retry:"—");
  stat(5,"最終成功",view.lastSuccess);
  stat(6,"今月の推定通信量",usage,view.usage==UsageState::Normal?settings_style::accent:warning);
  if (portrait) {
    home::label(c,48,1015,728,"カスタム APN と認証情報は USB で設定",21);
    home::label(c,48,1047,728,"LTE 停止時は LTE 経由の防災受信も停止",21,home::ink);
    home::label(c,48,1079,728,"Fit の目安は 2.0 GB 警告・2.5 GB 制限・2.8 GB 停止",21);
    home::label(c,48,1111,728,"端末の PPP 集計。契約上の通信量は会員画面で確認",21);
  } else {
    c.text(76,570,19,"カスタム APN と認証情報は USB で設定",home::muted);
    c.text(76,608,19,"LTE 停止時は LTE 経由の防災受信も停止",home::ink);
    c.text(76,642,19,"Fit の目安は 2.0 GB 警告・2.5 GB 制限・2.8 GB 停止",home::muted);
    c.text(674,642,19,"端末の PPP 集計。契約上の通信量は会員画面で確認",home::muted);
  }
}

inline void drawLocation(Canvas& c, const Config& draft, const LocationView& view,
                         bool portrait = false) {
  const char* mode = draft.gnssMode == GnssMode::Periodic ? "15 分ごと" :
                     draft.gnssMode == GnssMode::OnDemand ? "手動" : "OFF";
  drawControl(c, portrait, 0, "測位モード", mode);
  drawControl(c, portrait, 1, "一度だけ測位");
  drawControl(c, portrait, 2, "測位を停止");
  drawControl(c, portrait, 3, view.showCoordinates ? "位置の詳細を閉じる" : "位置の詳細を表示");

  const bool haveFix = view.state == FixState::Current || view.state == FixState::Previous;
  const char* state = "未測位";
  if (!view.supported || view.state == FixState::Unsupported) state = "非対応";
  else if (view.state == FixState::Locating) state = "測位中";
  else if (view.state == FixState::Busy) state = "PPP 中の測位不可";
  else if (haveFix) state = view.state == FixState::Previous || view.ageSeconds > 1200 ? "前回位置" : "取得済";
  char satellites[24], hdop[24], elapsed[24], age[24];
  std::snprintf(satellites, sizeof satellites, "%u", view.satellites);
  std::snprintf(hdop, sizeof hdop, "%.2f", view.hdop);
  std::snprintf(elapsed, sizeof elapsed, "%u 秒", unsigned(view.elapsedSeconds));
  std::snprintf(age, sizeof age, "%u 秒", unsigned(view.ageSeconds));
  const auto stat = [&](int index, std::string_view label, std::string_view value) {
    if(portrait)portraitStat(c,540+index*63,label,value);
    else settings_style::row(c,182+index*68,label,value,674,1200);
  };
  if (portrait) c.text(48,492,28,"測位状況",home::ink);
  stat(0,"状態",state);
  stat(1,"情報源","内蔵端末の GNSS");
  stat(2,"使用衛星数",haveFix?satellites:"—");
  stat(3,"HDOP",haveFix&&std::isfinite(view.hdop)?hdop:"—");
  stat(4,"測位経過",elapsed);
  stat(5,"取得からの経過",haveFix?age:"—");

  if (view.showCoordinates && view.supported && haveFix &&
      std::isfinite(view.latitude) && std::abs(view.latitude) <= 90 &&
      std::isfinite(view.longitude) && std::abs(view.longitude) <= 180) {
    char text[56];
    std::snprintf(text, sizeof text, "%.5f°  %.5f°", view.latitude, view.longitude);
    stat(6,"緯度・経度",text);
  }
  const int notesX=portrait?48:76, notesY=portrait?982:456;
  c.text(notesX,notesY,20,"端末内で測位し、座標は詳細画面で表示",home::muted);
  c.text(notesX,notesY+34,20,"測位は LTE データ通信とは別に動作",home::muted);
  c.text(notesX,notesY+68,20,"モデムの給電中は網登録が発生する場合があります",home::muted);
}

}  // namespace pixovue::cellular::ui
