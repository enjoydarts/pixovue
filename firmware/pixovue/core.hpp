#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "Quality.hpp"

namespace pixovue {

inline std::string marketDate(int32_t day) {
  const std::string digits = std::to_string(day);
  if (digits.size() != 8 || day < 10000101) return "—";
  return digits.substr(0, 4) + "/" + digits.substr(4, 2) + "/" + digits.substr(6, 2);
}

enum class SceneId { Clock=0, Weather=1, Forecast=2, Markets=3, Indoor=4, News=5, Journey=6, Traffic=7, Astronomy=8, Cost=9, Night=10, Infra=11, InfraWorld=12, InternetHealth=13 };
inline constexpr size_t kRotationCount = 13;
enum class Theme { Auto, Light, Dark };
enum class Motion { Off, Gentle };
enum class Gesture { None, Next, Previous, TogglePause, OpenSettings };

struct RotationEntry {
  SceneId id;
  bool enabled;
  uint16_t seconds;
};
struct ChimeConfig {
  bool enabled = false;
  uint8_t volumePct = 10;
  uint16_t fromMinute = 540;
  uint16_t untilMinute = 1260;
};
namespace audio_controls {
struct Rect {
  int x = 0, y = 0, width = 0, height = 0;
  constexpr bool contains(int px, int py) const {
    return px >= x && px < x + width && py >= y && py < y + height;
  }
};
inline constexpr int buttonWidth = 120, buttonHeight = 74;
inline constexpr int rowY[2] = {205, 287};
inline constexpr int minusX[2] = {350, 930}, plusX[2] = {490, 1070};
inline constexpr Rect button(bool plus, int column, int row) {
  if (column < 0 || column > 1 || row < 0 || row > 1) return {};
  return {plus ? plusX[column] : minusX[column], rowY[row], buttonWidth, buttonHeight};
}
struct Hit {
  int delta = 0, column = -1, row = -1;
  constexpr explicit operator bool() const { return delta != 0; }
};
inline constexpr Hit hitAt(int x, int y) {
  for (int row = 0; row < 2; ++row) for (int column = 0; column < 2; ++column) {
    if (button(false, column, row).contains(x, y)) return {-5, column, row};
    if (button(true, column, row).contains(x, y)) return {5, column, row};
  }
  return {};
}
inline constexpr uint8_t adjustPercent(uint8_t value, int delta) {
  return static_cast<uint8_t>(std::clamp<int>(static_cast<int>(value) + delta, 0, 100));
}
}
struct DisasterConfig {
  bool weatherAlertsEnabled = true;
  bool alertInterruptEnabled = true;
  bool alertNightPolling = true;
  bool eewEnabled = false;
  bool warningSound = true, forecastSound = true;
  bool nightWarning = true, nightForecast = false;
  bool nationwideWarning = false;
  uint8_t warningDay = 40, warningNight = 25, forecastDay = 20, forecastNight = 20;
  bool tsunamiWarningSound = false, tsunamiAdvisorySound = false;
  uint8_t tsunamiWarningDay = 40, tsunamiWarningNight = 25, tsunamiAdvisoryDay = 20, tsunamiAdvisoryNight = 15;
  uint8_t forecastThreshold = 4;
};
struct Settings {
  uint16_t schemaVersion = 1;
  Theme theme = Theme::Auto;
  Motion motion = Motion::Gentle;
  quality::RenderQuality renderQuality = quality::RenderQuality::Auto;
  bool dithering = true;
  uint8_t brightnessPct = 55;
  uint16_t transitionMs = 450;
  uint16_t resumeAfterSec = 120;
  std::array<RotationEntry, kRotationCount> rotation{{{SceneId::Clock, true, 60},
                                         {SceneId::Weather, true, 45},
                                         {SceneId::Forecast, true, 30},
                                         {SceneId::Markets, true, 40},
                                         {SceneId::Indoor, true, 30},
                                         {SceneId::News, true, 35},
                                         {SceneId::Journey, false, 45},
                                         {SceneId::Traffic, false, 30},
                                         {SceneId::Astronomy, true, 30},
                                         {SceneId::Cost, true, 30},
                                         {SceneId::Infra, true, 30},
                                         {SceneId::InfraWorld, true, 30},
                                         {SceneId::InternetHealth, false, 30}}};
  bool nightEnabled = true;
  uint16_t nightFromMinute = 1380;
  uint16_t nightUntilMinute = 420;
  uint8_t nightBrightnessPct = 5;
  ChimeConfig chime{};
  DisasterConfig disaster{};
  bool allowHeadlines = true;
  bool hidePreciseLocation = true;
};

inline bool valid(const Settings& s) {
  if (static_cast<unsigned>(s.theme) > 2 || static_cast<unsigned>(s.motion) > 1 ||
      static_cast<unsigned>(s.renderQuality) > 3 || !s.hidePreciseLocation)
    return false;
  if (s.schemaVersion != 1 || s.brightnessPct < 1 || s.brightnessPct > 100 || s.nightBrightnessPct < 1 ||
      s.nightBrightnessPct > 100 || s.resumeAfterSec < 10 || s.resumeAfterSec > 600 ||
      s.transitionMs > 5000 || s.nightFromMinute >= 1440 || s.nightUntilMinute >= 1440 ||
      s.nightFromMinute == s.nightUntilMinute || s.chime.volumePct > 100 || s.chime.fromMinute >= 1440 ||
      s.chime.untilMinute >= 1440 || s.chime.fromMinute == s.chime.untilMinute ||
      s.disaster.warningDay > 100 || s.disaster.warningNight > 100 || s.disaster.forecastDay > 100 ||
      s.disaster.forecastNight > 100 || s.disaster.tsunamiWarningDay > 100 || s.disaster.tsunamiWarningNight > 100 ||
      s.disaster.tsunamiAdvisoryDay > 100 || s.disaster.tsunamiAdvisoryNight > 100 || s.disaster.forecastThreshold < 3 || s.disaster.forecastThreshold > 9)
    return false;
  std::array<bool, 14> seen{};
  for (const auto& e : s.rotation) {
    const auto id = static_cast<unsigned>(e.id);
    if (id >= seen.size() || e.id == SceneId::Night || seen[id] || e.seconds < 10 || e.seconds > 600) return false;
    if (e.id == SceneId::News && e.enabled != s.allowHeadlines) return false;
    seen[id] = true;
  }
  return true;
}

inline bool inWindow(uint16_t minute, uint16_t from, uint16_t until) {
  return from < until ? minute >= from && minute < until : minute >= from || minute < until;
}
inline bool isNight(const Settings& s, uint16_t minute) {
  return s.nightEnabled && inWindow(minute, s.nightFromMinute, s.nightUntilMinute);
}
inline Theme resolveTheme(Theme theme, uint16_t minute) {
  if (theme != Theme::Auto) return theme;
  if (minute < 360 || minute >= 1200) return Theme::Dark;
  if (minute < 600) return Theme::Light;
  if (minute < 1020) return Theme::Light;
  return Theme::Dark;
}

// Transport scheduling is independent of scene visits and uses a monotonic clock.
inline uint32_t retryDelayMs(bool ok, int status, uint32_t retryAfterSeconds, uint32_t& failures,
                             uint32_t normal, uint32_t jitter) {
  if (ok) {
    failures = 0;
    return normal;
  }
  failures = std::min<uint32_t>(failures + 1, 7);
  if (status == 401 || status == 403) return 3600000;
  const auto delay = std::min<uint32_t>(300000, 5000u << std::min<uint32_t>(failures, 6));
  return std::max<uint32_t>(delay + jitter % 3000, std::min<uint32_t>(retryAfterSeconds, 86400) * 1000u);
}

class Controller {
 public:
  explicit Controller(Settings settings = {}) : settings_(valid(settings) ? settings : Settings{}) {}
  SceneId scene() const { return scene_; }
  bool paused() const { return paused_; }
  bool night() const { return night_; }
  bool scheduledNight() const { return scheduledNight_; }
  bool chimeDue() const { return chimeDue_; }
  bool ready() const { return trusted_; }
  size_t infraPage() const { return infraPage_; }
  void setInfraPageCount(size_t pages) {
    infraPages_=std::max<size_t>(1,pages);
    if(infraPage_>=infraPages_)infraPage_=0;
  }
  uint8_t brightness() const {
    return !trusted_ ? 5 : night_ && !wakeBoost() ? settings_.nightBrightnessPct : settings_.brightnessPct;
  }
  bool wakeBoost() const { return awake_ && lastNow_ - wakeAt_ < 30000u; }
  bool apply(const Settings& settings) {
    if (!valid(settings)) return false;
    settings_ = settings;
    reset(lastNow_);
    return true;
  }
  void tick(uint32_t now, uint16_t minute, bool trustedTime, bool chimeCapable,
            const bool* available = nullptr, int64_t epochMinute = -1) {
    lastNow_ = now;
    chimeDue_ = false;
    const bool wasTrusted = trusted_;
    trusted_ = trustedTime;
    const bool wasNight = night_;
    const bool wasScheduledNight = scheduledNight_;
    const bool scheduledNight = trusted_ && isNight(settings_, minute);
    scheduledNight_ = scheduledNight;
    if (dayOverride_ &&
        (!trusted_ || !scheduledNight || now - dayOverrideAt_ >= kDayOverrideDurationMs))
      dayOverride_ = false;
    night_ = scheduledNight && !dayOverride_;
    if (awake_ && now - wakeAt_ >= 30000u) awake_ = false;
    if (!trusted_) {
      reset(now);
      previousEpoch_ = -1;
      return;
    }
    if (!wasTrusted || wasNight != night_) reset(now);
    // Require a natural one-minute boundary and monotonic elapsed time. Never play on first sync.
    const int64_t clock = epochMinute >= 0 ? epochMinute : minute;
    if (previousEpoch_ != clock) {
      const bool continuous = previousEpoch_ >= 0 && clock == previousEpoch_ + 1 &&
                              now - previousChange_ >= 50000u && now - previousChange_ <= 65000u;
      if (continuous && !scheduledNight_ && !wasScheduledNight && chimeCapable && settings_.chime.enabled && minute % 60 == 0 &&
          inWindow(minute, settings_.chime.fromMinute, settings_.chime.untilMinute) && clock > lastChime_) {
        chimeDue_ = true;
        lastChime_ = clock;
      }
      previousEpoch_ = clock;
      previousChange_ = now;
    }
    if (night_) {
      scene_ = SceneId::Night;
      return;
    }
    if (scene_ != SceneId::Clock && (!allowed(scene_, available) || !enabled(scene_))) {
      advance(1, available);
      started_ = now;
    }
    if (paused_) return;
    if (manual_) {
      if (now - started_ < uint32_t(settings_.resumeAfterSec) * 1000u) return;
      manual_ = false;
      advance(1, available);
      started_ = now;
      return;
    }
    if (now - started_ >= uint32_t(duration()) * 1000u) {
      if(scene_==SceneId::Infra&&infraPage_+1<infraPages_)++infraPage_;
      else advance(1, available);
      started_ = now;
    }
  }
  void next(uint32_t now, const bool* available = nullptr) { step(1, now, available); }
  void previous(uint32_t now, const bool* available = nullptr) { step(-1, now, available); }
  void holdCurrent(uint32_t now) {
    if(night_||!trusted_)return;
    manual_=true;
    started_=now;
  }
  void returnToClock(uint32_t now, bool wasPaused) {
    scene_ = SceneId::Clock;
    infraPage_ = 0;
    started_ = now;
    manual_ = false;
    awake_ = false;
    paused_ = wasPaused;
  }
  bool beginDayOverride(uint32_t now) {
    if (!trusted_ || !night_) return false;
    dayOverride_ = true;
    dayOverrideAt_ = now;
    night_ = false;
    returnToClock(now, false);
    return true;
  }
  bool dayOverride() const { return dayOverride_; }
  void togglePause(uint32_t now) {
    if (night_) {
      awake_ = true;
      wakeAt_ = now;
      return;
    }
    paused_ = !paused_;
    started_ = now;
  }
  Gesture touch(uint32_t down, uint32_t up, int dx, int dy) const {
    if (std::abs(dx) < 24 && std::abs(dy) < 24)
      return up - down >= 800 ? Gesture::OpenSettings : Gesture::TogglePause;
    if (std::abs(dx) > 64 && std::abs(dx) > std::abs(dy)) return dx > 0 ? Gesture::Previous : Gesture::Next;
    return Gesture::None;
  }

 private:
  Settings settings_;
  SceneId scene_ = SceneId::Clock;
  size_t infraPage_=0,infraPages_=1;
  uint32_t started_ = 0, lastNow_ = 0, wakeAt_ = 0, previousChange_ = 0;
  static constexpr uint32_t kDayOverrideDurationMs = 5u * 60u * 1000u;
  uint32_t dayOverrideAt_ = 0;
  int64_t previousEpoch_ = -1, lastChime_ = -1;
  bool trusted_ = false, paused_ = false, manual_ = false, night_ = false, scheduledNight_ = false, chimeDue_ = false, awake_ = false, dayOverride_ = false;
  void reset(uint32_t now) {
    scene_ = SceneId::Clock;
    infraPage_=0;
    started_ = now;
    paused_ = false;
    manual_ = false;
    awake_ = false;
    dayOverride_ = false;
  }
  size_t index() const {
    for (size_t i = 0; i < settings_.rotation.size(); ++i)
      if (settings_.rotation[i].id == scene_) return i;
    return 0;
  }
  uint16_t duration() const { return settings_.rotation[index()].seconds; }
  bool enabled(SceneId id) const {
    for (auto e : settings_.rotation)
      if (e.id == id) return e.enabled;
    return false;
  }
  static bool allowed(SceneId id, const bool* availability) {
    return !availability || availability[static_cast<unsigned>(id)];
  }
  void step(int direction, uint32_t now, const bool* availability) {
    if (night_ || !trusted_) return;
    advance(direction, availability);
    started_ = now;
    manual_ = true;
  }
  void advance(int direction, const bool* availability) {
    infraPage_=0;
    const int n = settings_.rotation.size();
    const int start = index();
    for (int count = 1; count <= n; ++count) {
      const auto& e = settings_.rotation[(start + n + direction * count) % n];
      if (e.enabled && allowed(e.id, availability)) {
        scene_ = e.id;
        return;
      }
    }
    scene_ = SceneId::Clock;
  }
};

}  // namespace pixovue
