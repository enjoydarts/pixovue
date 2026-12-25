#pragma once
#include <cstdio>
#include <ctime>
#include <string>
#include "SpaceAlertData.hpp"
#include "UiControls.hpp"
namespace pixovue::spacealert::render {
inline std::string localTime(int64_t epoch) {
  if (epoch <= 0) return "時刻未確認";
  const time_t at = static_cast<time_t>(epoch + 9 * 3600);
  struct tm value{};
  if (!gmtime_r(&at, &value)) return "時刻未確認";
  char out[24]{};
  strftime(out, sizeof(out), "%m/%d %H:%M JST", &value);
  return out;
}
inline const char* coverageLabel(Coverage c) {
  switch (c) {
    case Coverage::Fresh:
      return "最新データを確認";
    case Coverage::Partial:
      return "一部データのみ確認";
    case Coverage::Disabled:
      return "配信停止中";
    case Coverage::Unknown:
      return "現在の状態を未確認";
  }
  return "現在の状態を未確認";
}
inline const char* originLabel(const Event& e) {
  if (e.origin == Origin::Official) return "NOAA SWPC";
  return e.kind == Kind::Published ? "NOAA公表値" : "Pixovue観測判定";
}
inline const char* lifecycleLabel(Lifecycle s) {
  switch (s) {
    case Lifecycle::Alert:
      return "速報中";
    case Lifecycle::Watch:
      return "監視情報";
    case Lifecycle::Warning:
      return "警戒情報";
    case Lifecycle::Observed:
      return "観測判定";
    case Lifecycle::Ended:
      return "終了";
    case Lifecycle::Canceled:
      return "取消";
    case Lifecycle::Expired:
      return "期限終了";
    case Lifecycle::Downgraded:
      return "引下げ";
    case Lifecycle::Conflict:
      return "内容確認中";
  }
  return "未確認";
}
inline void header(Canvas& c, const controls::Palette& p, const Snapshot& s, const char* title) {
  c.rect(48, 132, 1184, 54, p.panel);
  c.text(72, 167, 26, title, p.ink);
  c.text(1208, 165, 20, coverageLabel(s.valid ? s.coverage : Coverage::Unknown),
         s.valid && s.coverage == Coverage::Fresh ? home::info : home::caution, true);
  c.text(72, 206, 17, "最終取得 " + localTime(s.revision ? s.snapshotAt : 0), p.muted);
  if (s.synthetic) c.text(1208, 206, 17, "合成データ", home::caution, true);
}
inline const char* kindLabel(Kind k) {
  switch (k) {
    case Kind::Observed:
      return "観測";
    case Kind::Estimated:
      return "推定";
    case Kind::Forecast:
      return "予報";
    case Kind::Published:
      return "公式発表";
  }
  return "種別未確認";
}
inline void eventCard(Canvas& c, const controls::Palette& p, const Event& e, int x, int y, int w) {
  c.alphaRect(x, y, w, 112, p.panel, 190);
  c.rect(x, y, 4, 112, e.origin == Origin::Official ? home::info : home::normal);
  home::label(c, x + 18, y + 27, w - 36,
              std::string(originLabel(e)) + " / " + kindLabel(e.kind) + " / " + lifecycleLabel(e.lifecycle) +
                  " " + std::to_string(e.level),
              18, e.origin == Origin::Official ? home::info : home::normal);
  home::label(c, x + 18, y + 59, w - 36, e.summaryJa, 23, p.ink);
  const auto at = e.origin == Origin::Official ? e.issuedAt : e.evidenceAt;
  std::string provenance = e.sourceRef[0] ? std::string(e.sourceRef) + " / " : "";
  home::label(c, x + 18, y + 88, w - 36,
              provenance + (e.origin == Origin::Official ? "発表 " : "観測 ") + localTime(at), 16, p.muted);
}
inline void alerts(Canvas& c, const controls::Palette& p, const Snapshot& s, bool history) {
  header(c, p, s, history ? "速報履歴" : "宇宙天気速報");
  if (s.valid && s.coverage == Coverage::Unknown)
    c.text(1208, 230, 17, "保存済み情報 / 現況未確認", home::caution, true);
  if (!s.valid || s.coverage == Coverage::Disabled) {
    c.text(640, 410, 34, s.coverage == Coverage::Disabled ? "速報配信を停止中" : "現在の状態を未確認",
           p.muted, false, true);
    return;
  }
  const Event* rows[8]{};
  size_t count = 0;
  if (history) {
    for (size_t i = 0; i < s.recentCount; ++i) rows[count++] = &s.recent[i];
  } else {
    for (size_t i = 0; i < s.activeCount && count < 8; ++i) rows[count++] = &s.active[i];
  }
  if (!count) {
    c.text(640, 390, 36, history ? "履歴はありません" : "有効な速報はありません", p.ink, false, true);
    c.text(640, 438, 21, s.coverage == Coverage::Fresh ? "取得できた範囲の情報です" : "現在の状態を未確認",
           p.muted, false, true);
    return;
  }
  for (size_t i = 0; i < count; ++i)
    eventCard(c, p, *rows[i], 56 + int(i % 2) * 596, 245 + int(i / 2) * 128, 568);
  if (s.truncated) c.text(1208, 690, 18, "一部のみ表示", p.accent, true);
}
inline void domestic(Canvas& c, const controls::Palette& p, const Snapshot& s) {
  header(c, p, s, "国内電離圏");
  c.text(80, 300, 42, "NICT データ連携は未許諾", home::caution);
  c.text(80, 360, 25, "国内の電離圏嵐は未確認", p.ink);
  c.text(80, 410, 21, "観測状況はNICT宇宙天気予報で確認できます", p.muted);
}
inline void page(Canvas& c, const Snapshot& s, bool dark, int mode = 2) {
  const auto p = controls::palette(dark);
  if (mode == 4)
    domestic(c, p, s);
  else
    alerts(c, p, s, mode == 3);
}
inline void interrupt(Canvas& c, const Event& e) {
  c.rect(100, 120, 1080, 142, rgb(0x17293a));
  c.rect(100, 120, 6, 142, home::info);
  c.text(132, 155, 20, "宇宙天気速報（Pixovue）", home::info);
  c.text(1148, 155, 18, originLabel(e), home::muted, true);
  home::label(c, 132, 201, 1018, e.summaryJa, 31, home::ink);
  c.text(132, 235, 18, "補助情報・通信や測位への影響の可能性", home::muted);
  c.alphaRect(1034, 216, 128, 36, rgb(0x26394a), 255);
  c.text(1098, 240, 18, "閉じる", home::ink, false, true);
}
}  // namespace pixovue::spacealert::render
