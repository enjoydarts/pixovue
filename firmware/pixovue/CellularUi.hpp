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

constexpr settings_navigation::MenuTile control(int row) {
  return {kControlX, kControlTop + kControlSpacing * row, kControlWidth, kControlHeight};
}

inline Action edit(int page, int x, int y, Config& draft) {
  int row = (y - kControlTop) / kControlSpacing;
  if (row < 0 || row > 5 || !control(row).contains(x, y)) return Action::None;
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

inline void drawControl(Canvas& c, int index, std::string_view label, std::string_view value = {}) {
  const auto box = control(index);
  settings_style::panel(c, box.x, box.y, box.w, box.h, settings_style::surface);
  c.text(box.x + 20, box.y + 38, 25, label, home::ink);
  c.text(box.x + box.w - 22, box.y + 38, 23, value, settings_style::accent, true);
}

inline void drawCommunication(Canvas& c, const Config& draft, const CommunicationView& view) {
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

  drawControl(c, 0, "回線モード", mode);
  drawControl(c, 1, "APN", preset);
  drawControl(c, 2, "ローミング", draft.roamingAllowed ? "許可" : "停止");
  drawControl(c, 3, "LTE 月間上限", draft.monthlyLimitBytes ? limit : "未設定");
  drawControl(c, 4, "3 GB 以内を目指す", draft.fitLimit ? "ON" : "OFF");
  drawControl(c, 5, "LTE 一時停止", draft.ltePaused ? "停止中" : "OFF");

  const char* link = view.active == ActiveLink::Wifi ? "Wi-Fi" : view.active == ActiveLink::Lte ? "LTE" : "オフライン";
  settings_style::row(c, 182, "選択回線", link, 674);
  const char* ppp = view.dialLocked ? "LTE 発呼未承認" : view.supported ? view.status : "利用不可";
  settings_style::row(c, 250, "PPP", ppp, 674, 1200, view.dialLocked ? warning : settings_style::accent);
  settings_style::row(c, 318, "候補回線", view.failure, 674);
  settings_style::row(c, 386, "電波", view.signalKnown ? signal : "不明", 674);
  settings_style::row(c, 454, "次回試行", view.retrySeconds ? retry : "—", 674);
  settings_style::row(c, 522, "最終成功", view.lastSuccess, 674);
  settings_style::row(c, 590, "今月の推定通信量", usage, 674, 1200,
                      view.usage == UsageState::Normal ? settings_style::accent : warning);
  c.text(76, 570, 19, "カスタム APN と認証情報は USB で設定", home::muted);
  c.text(76, 608, 19, "LTE 停止時は LTE 経由の防災受信も停止", home::ink);
  c.text(76, 642, 19, "Fit の目安は 2.0 GB 警告・2.5 GB 制限・2.8 GB 停止", home::muted);
  c.text(674, 642, 19, "端末の PPP 集計。契約上の通信量は会員画面で確認", home::muted);
}

inline void drawLocation(Canvas& c, const Config& draft, const LocationView& view) {
  const char* mode = draft.gnssMode == GnssMode::Periodic ? "15 分ごと" :
                     draft.gnssMode == GnssMode::OnDemand ? "手動" : "OFF";
  drawControl(c, 0, "測位モード", mode);
  drawControl(c, 1, "一度だけ測位");
  drawControl(c, 2, "測位を停止");
  drawControl(c, 3, view.showCoordinates ? "位置の詳細を閉じる" : "位置の詳細を表示");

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
  settings_style::row(c, 182, "状態", state, 674);
  settings_style::row(c, 250, "情報源", "内蔵端末の GNSS", 674);
  settings_style::row(c, 318, "使用衛星数", haveFix ? satellites : "—", 674);
  settings_style::row(c, 386, "HDOP", haveFix && std::isfinite(view.hdop) ? hdop : "—", 674);
  settings_style::row(c, 454, "測位経過", elapsed, 674);
  settings_style::row(c, 522, "取得からの経過", haveFix ? age : "—", 674);

  if (view.showCoordinates && view.supported && haveFix &&
      std::isfinite(view.latitude) && std::abs(view.latitude) <= 90 &&
      std::isfinite(view.longitude) && std::abs(view.longitude) <= 180) {
    char text[56];
    std::snprintf(text, sizeof text, "%.5f°  %.5f°", view.latitude, view.longitude);
    settings_style::row(c, 590, "緯度・経度", text, 674);
  }
  c.text(76, 456, 20, "端末内で測位し、座標は詳細画面で表示", home::muted);
  c.text(76, 490, 20, "測位は LTE データ通信とは別に動作", home::muted);
  c.text(76, 524, 20, "モデムの給電中は網登録が発生する場合があります", home::muted);
}

}  // namespace pixovue::cellular::ui
