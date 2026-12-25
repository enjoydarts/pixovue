#pragma once

#include <array>
#include <cstring>
#include <string>
#include "HomeRender.hpp"
#include "SceneData.hpp"
#include "SpaceAlertData.hpp"

namespace pixovue::spacealert::overview {

inline const Event* currentEvent(const Snapshot& snapshot, const char* family) {
  const Event* best = nullptr;
  for (size_t i = 0; i < snapshot.activeCount; ++i) {
    const auto& event = snapshot.active[i];
    if (std::strcmp(event.family, family) ||
        (event.lifecycle != Lifecycle::Alert && event.lifecycle != Lifecycle::Observed) ||
        (event.kind != Kind::Published && event.kind != Kind::Observed))
      continue;
    if (!best || event.level > best->level || (event.level == best->level && event.eventAt > best->eventAt))
      best = &event;
  }
  if (!best)
    for (size_t i = 0; i < snapshot.recentCount; ++i) {
      const auto& event = snapshot.recent[i];
      if (std::strcmp(event.family, family) || event.origin != Origin::Derived ||
          event.kind != Kind::Published || event.lifecycle != Lifecycle::Observed)
        continue;
      if (!best || event.eventAt > best->eventAt) best = &event;
    }
  return best;
}

inline bool sourceFresh(const Snapshot& snapshot, const char* source, int64_t now, int64_t maxAge) {
  for (size_t i = 0; i < snapshot.sourceCount; ++i) {
    const auto& feed = snapshot.sources[i];
    if (std::strcmp(feed.source, source)) continue;
    const auto at = !std::strcmp(source, "noaa-alerts") ? feed.lastSuccessAt : feed.observedAt;
    return !std::strcmp(feed.state, "fresh") && at > 0 && at <= now && now - at <= maxAge;
  }
  return false;
}

inline Color severity(uint8_t level) {
  static const std::array<Color, 6> colors{home::normal,  rgb(0xe9db73), rgb(0xffc67e),
                                           rgb(0xffae83), rgb(0xffa7a0), rgb(0xf4b4e7)};
  return level < colors.size() ? colors[level] : home::muted;
}

inline void strip(Canvas& canvas, const Snapshot& snapshot, const scenedata::SpaceWeather& observations,
                  int64_t now, bool dark) {
  struct Panel {
    const char* title;
    const char* family;
    const char* source;
    int16_t maxAge;
    char scale;
  };
  constexpr std::array<Panel, 5> panels{{
      {"太陽フレア", "flare", "noaa-xray", 300, ' '},
      {"磁気嵐", "geomagnetic", "noaa-kp", 5400, 'G'},
      {"電波障害", "radio", "noaa-scales", 900, 'R'},
      {"放射線嵐", "radiation", "noaa-protons", 1200, 'S'},
      {"国内電離圏", "ionosphere", "nict", 0, 'I'},
  }};
  constexpr int left = 64, width = 224, gap = 8;
  for (size_t i = 0; i < panels.size(); ++i) {
    const auto& panel = panels[i];
    const int x = left + int(i) * (width + gap);
    const auto* event = currentEvent(snapshot, panel.family);
    const bool known =
        snapshot.valid && snapshot.coverage != Coverage::Unknown && snapshot.coverage != Coverage::Disabled;
    const bool fresh = known && sourceFresh(snapshot, panel.source, now, panel.maxAge);
    const bool official = event && event->origin == Origin::Official && known && event->issuedAt > 0 &&
                          event->issuedAt <= now && now - event->issuedAt <= 600 &&
                          sourceFresh(snapshot, "noaa-alerts", now, 180);
    const bool published = event && event->kind == Kind::Published;
    const int64_t evidenceAge = published ? 900 : panel.maxAge;
    const bool evidenceFresh =
        published ? known && sourceFresh(snapshot, "noaa-scales", now, evidenceAge) : fresh;
    const bool measured = event && event->origin == Origin::Derived && evidenceFresh &&
                          event->evidenceAt > 0 && event->evidenceAt <= now &&
                          now - event->evidenceAt <= evidenceAge;
    std::string value = i == panels.size() - 1 ? "連携未許諾" : "未確認";
    Color ink = home::muted;
    if (i == 0 && observations.xrayValid && observations.xrayAt > 0 && observations.xrayAt <= now &&
        now - observations.xrayAt <= 300) {
      value = std::string(observations.xrayClass) + " / 観測";
      ink = measured ? severity(event->level) : home::info;
    } else if (i == 0 && measured) {
      value = "観測判定あり";
      ink = severity(event->level);
    } else if (i > 0 && i < panels.size() - 1 && (measured || official)) {
      const char* origin = official                         ? " / 公式"
                           : event->kind == Kind::Published ? " / 公表値"
                                                            : " / 観測相当";
      value = std::string(1, panel.scale) + std::to_string(event->level) + origin;
      ink = severity(event->level);
    } else if (i > 0 && i < panels.size() - 1 && fresh && !event) {
      value = "新着なし";
    }
    canvas.alphaRect(x, 450, width, 48, rgb(dark ? 0x102331 : 0x142c40), 196);
    canvas.rect(x, 450, 3, 48, ink);
    home::label(canvas, x + 12, 469, width - 24, panel.title, 17, home::muted);
    home::label(canvas, x + 12, 490, width - 24, value, 18, ink);
  }
}

}  // namespace pixovue::spacealert::overview
