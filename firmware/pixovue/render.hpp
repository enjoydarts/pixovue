#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core.hpp"
#include "UiText.hpp"
#include "WeatherVisual.hpp"

namespace pixovue {
struct Color {
  uint8_t r = 0, g = 0, b = 0;
};
struct Point {
  int x = 0, y = 0;
};
struct GradientOptions {
  bool radial = false, horizontal = false, simulate565 = false, legacy = false;
  int interpolation = -1, dither = -1;
  Color glowColor{};
  float glowStrength = 0;
};
inline quality::ColorF colorF(Color c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f, 1}; }
inline Color color8(quality::ColorF c) {
  return {uint8_t(std::lround(quality::clamp01(c.r) * 255)),
          uint8_t(std::lround(quality::clamp01(c.g) * 255)),
          uint8_t(std::lround(quality::clamp01(c.b) * 255))};
}
struct Canvas {
  virtual ~Canvas() = default;
  virtual void fill(Color) = 0;
  virtual void rect(int, int, int, int, Color) = 0;
  virtual void line(Point, Point, Color, int) = 0;
  virtual void circle(Point, int, Color) = 0;
  virtual void text(int, int, int, std::string_view, Color, bool = false, bool = false) = 0;
  virtual void gradientRect(int x, int y, int w, int h, const std::vector<quality::Stop>& stops,
                            GradientOptions options = {}) {
    // Sample low-frequency light in small blocks without another framebuffer.
    if (options.glowStrength > 0 && w > 0) {
      const float radius = .492f * w, scale = 1.f / (radius * radius);
      const auto glow = colorF(options.glowColor);
      for (int yy = 0; yy < h; yy += 4) {
        if (yy % 32 == 0) renderCheckpoint();
        const auto base = quality::sampleStops(stops, float(yy) / std::max(1, h - 1));
        const float dy = yy - .319f * h;
        for (int xx = 0; xx < w; xx += 4) {
          const float dx = xx - .748f * w;
          const float f = std::max(0.f, 1.f - (dx * dx + dy * dy) * scale);
          const float a = options.glowStrength * f * f;
          rect(x + xx, y + yy, std::min(4, w - xx), std::min(4, h - yy),
               color8({base.r + (glow.r - base.r) * a, base.g + (glow.g - base.g) * a,
                       base.b + (glow.b - base.b) * a, 1}));
        }
      }
      return;
    }
    const int length = options.horizontal ? w : h;
    for (int i = 0; i < length; ++i) {
      const auto color = color8(quality::sampleStops(stops, float(i) / std::max(1, length - 1)));
      if (options.horizontal)
        rect(x + i, y, 1, h, color);
      else
        rect(x, y + i, w, 1, color);
    }
  }
  virtual void alphaRect(int x, int y, int w, int h, Color color, uint8_t alpha) {
    if (alpha >= 128) rect(x, y, w, h, color);
  }
  virtual void clockBackdrop() {}
  // Expensive map renderers call this at bounded intervals. Host canvases keep
  // the default no-op; hardware canvases may yield to the system task.
  virtual void renderCheckpoint() {}
  virtual bool restoreCachedRegion(uint64_t, int, int, int, int) { return false; }
  virtual void captureCachedRegion(uint64_t, int, int, int, int) {}
  virtual bool mapPng(int, int, int, int, const uint8_t*, size_t) { return false; }
  virtual bool logoPng(int, int, int, const uint8_t*, size_t) { return false; }
};
struct ForecastPoint {
  std::string day, condition;
  float high = 0, low = 0;
  bool valid = false;
  int weatherCode = -1;
};
struct HourPoint {
  std::string label;
  float temp = 0, rainPct = 0;
  bool valid = false;
  int weatherCode = -1;
};
struct TrafficRoadView {
  std::string name;
  unsigned congestion = 0, accident = 0, restrictions = 0, closures = 0;
  bool delayValid = false, affectedValid = false;
  int delayMinutes = 0;
  double affectedKm = 0;
};
struct Data {
  std::string time = "--:--", date, location, condition, observedAt;
  float temperature = 0, humidity = 0, indoorTemperature = 0;
  double marketValue = 0, change = 0, marketChangePct = 0;
  bool marketChangeValid = false, marketAbsoluteChangeValid = false;
  bool costValid = false;
  double todayUsd = 0, monthUsd = 0;
  uint32_t todayCalls = 0, monthCalls = 0;
  bool weatherValid = false, indoorValid = false, humidityValid = false, marketValid = false,
       astroValid = false, night = false, trusted = false, paused = false;
  int minuteOfDay = 0, weatherCode = -1;
  bool daylightKnown = false, daylight = false;
  Theme theme = Theme::Auto;
  std::string marketName = "USD / JPY", marketObserved, marketStatus, headline, summary, publisher, journey,
              traffic, trafficAttribution, trafficWait, sunrise, sunset, moonAge, indoorObserved, journeyObserved,
              costObserved, costDate, costMonth;
  bool trafficOverviewValid = false, trafficRestrictionCountValid = false, trafficRoadsTruncated = false;
  unsigned trafficCongestion = 0, trafficAccident = 0, trafficRestrictions = 0, trafficClosures = 0,
           trafficRoadTotal = 0;
  std::string trafficArea, trafficObserved;
  std::vector<TrafficRoadView> trafficRoads;
  std::array<ForecastPoint, 5> forecast{};
  std::array<HourPoint, 4> hours{};
  std::array<float, 20> series{};
  size_t seriesCount = 0;
  std::array<float, 24> indoorSeries{};
  size_t indoorSeriesCount = 0;
  std::vector<Point> journeyPath;
  std::shared_ptr<const uint8_t> journeyMap;
  size_t journeyMapSize = 0;
  std::string journeyMapId, journeyRouteStatus;
  double journeyDistanceKm = 0;
  bool journeyDistanceValid = false;
};
inline Color rgb(uint32_t v) { return {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)}; }
inline Color mix(Color a, Color b, float t) {
  return {uint8_t(a.r + (b.r - a.r) * t), uint8_t(a.g + (b.g - a.g) * t), uint8_t(a.b + (b.b - a.b) * t)};
}
inline std::string number(double value, int decimals = 0, bool sign = false) {
  if (!std::isfinite(value)) return "--";
  char buffer[40];
  snprintf(buffer, sizeof buffer, sign ? "%+.*f" : "%.*f", decimals, double(value));
  return buffer;
}
inline void gradient(Canvas& c, int w, int h, Color a, Color b) {
  c.gradientRect(0, 0, w, h, {{0, colorF(a)}, {1, colorF(b)}});
}
// UTF-8 wrapping uses conservative full-width character cells, with explicit line limits.
inline std::vector<std::string> wrap(std::string_view value, int cells, size_t maxLines) {
  std::vector<std::string> lines;
  size_t start = 0, pos = 0;
  int used = 0;
  while (pos < value.size() && lines.size() < maxLines) {
    unsigned char ch = value[pos];
    size_t n = ch < 128 ? 1 : ch < 224 ? 2 : ch < 240 ? 3 : 4;
    n = std::min(n, value.size() - pos);
    int count = ch < 128 ? 1 : 2;
    if (ch == '\n' || used + count > cells) {
      lines.emplace_back(value.substr(start, pos - start));
      if (ch == '\n') ++pos;
      start = pos;
      used = 0;
      continue;
    }
    used += count;
    pos += n;
  }
  if (lines.size() < maxLines && pos > start) lines.emplace_back(value.substr(start, pos - start));
  if (pos < value.size() && !lines.empty()) {
    auto& last = lines.back();
    if (!last.empty()) {
      size_t i = last.size() - 1;
      while (i && (static_cast<unsigned char>(last[i]) & 0xc0) == 0x80) --i;
      last.resize(i);
    }
    last += "…";
  }
  return lines;
}
inline void paragraph(Canvas& c, int x, int y, int px, int width, int maxLines, std::string_view text,
                      Color color) {
  int row = 0;
  for (const auto& line : uitext::wrapPixels(text, width, px, maxLines)) {
    c.text(x, y + row * (px + 18), px, line, color);
    ++row;
  }
}
template <size_t N>
inline bool graph(Canvas& c, const std::array<float, N>& series, size_t seriesCount, int left, int top,
                  int width, int height, Color color, bool connectMissing = false) {
  size_t count = std::min(seriesCount, series.size());
  if (count < 2) return false;
  float lo = INFINITY, hi = -INFINITY;
  for (size_t i = 0; i < count; ++i)
    if (std::isfinite(series[i])) {
      lo = std::min(lo, series[i]);
      hi = std::max(hi, series[i]);
    }
  if (!std::isfinite(lo)) return false;
  auto point = [&](size_t i) {
    float ratio = hi > lo ? (series[i] - lo) / (hi - lo) : 0.5f;
    return Point{left + int(i * width / (count - 1)), top + height - int(ratio * height)};
  };
  size_t previous = count;
  bool gaps = false;
  for (size_t i = 0; i < count; ++i) {
    if (!std::isfinite(series[i])) continue;
    if (previous < count) {
      const auto a = point(previous), b = point(i);
      if (i == previous + 1) c.line(a, b, color, 5);
      else if (connectMissing) {
        // The dashed connector compares actual observations without creating samples.
        gaps = true;
        const float length = std::hypot(float(b.x - a.x), float(b.y - a.y));
        auto at = [&](float distance) {
          const float t = length > 0 ? distance / length : 0.f;
          return Point{int(std::lround(a.x + (b.x - a.x) * t)), int(std::lround(a.y + (b.y - a.y) * t))};
        };
        for (float d = 0; d < length; d += 20) c.line(at(d), at(std::min(d + 13, length)), color, 4);
      }
    }
    previous = i;
  }
  for (size_t i = 0; i < count; ++i)
    if (std::isfinite(series[i])) c.circle(point(i), i == count - 1 ? 7 : 3, color);
  return gaps;
}
inline void weatherIcon(Canvas& c, Point center, int r, int code, bool night, Color background) {
  using K = WeatherKind;
  const auto visual = weatherVisual(code);
  const auto kind = visual.kind;
  auto at = [&](int x, int y) { return Point{center.x + x * r / 100, center.y + y * r / 100}; };
  auto celestial = [&](Point p, int radius) {
    c.circle(p, radius * 62 / 100, night ? rgb(0xb7c5d3) : rgb(0xd5b574));
    if (night) c.circle({p.x + radius * 29 / 100, p.y - radius * 23 / 100}, radius * 56 / 100, background);
    else for (int i = 0; i < 8; ++i) {
      const double a = i * 3.141592653589793 / 4;
      c.line({p.x + int(radius * .76 * std::cos(a)), p.y + int(radius * .76 * std::sin(a))},
             {p.x + int(radius * std::cos(a)), p.y + int(radius * std::sin(a))}, rgb(0xd5b574), std::max(2, radius / 15));
    }
  };
  if (kind == K::Clear) { celestial(center, r); return; }
  if (kind == K::Unknown) { c.text(center.x, center.y + r / 4, std::max(15, r), "?", rgb(0xb1c3d2), false, true); return; }
  const bool showers = kind == K::RainShower || kind == K::SnowShower;
  const bool partial = kind == K::MostlyClear || kind == K::PartlyCloudy || showers;
  if (partial) celestial(at(-37, -35), r * (kind == K::MostlyClear ? 63 : 55) / 100);
  const bool thunder = kind == K::Thunder || kind == K::Hail;
  const Color cloud = thunder ? rgb(0x65788e) : kind == K::IceFog ? rgb(0xa5b5c7) : rgb(0x879bad);
  const int dy = kind == K::MostlyClear ? 20 : 0;
  c.circle(at(-40, -10 + dy), r * (kind == K::MostlyClear ? 23 : 32) / 100, cloud);
  c.circle(at(8, -26 + dy), r * (kind == K::MostlyClear ? 30 : 39) / 100, cloud);
  c.circle(at(51, -5 + dy), r * 27 / 100, cloud);
  c.rect(center.x - r * 40 / 100, center.y + r * (dy - 12) / 100, r * 91 / 100, r * 34 / 100, cloud);
  const int count = 1 + visual.intensity * 2;
  auto precipitation = [&](bool drizzle, bool ice) {
    for (int i = 0; i < count; ++i) {
      const int x = -66 + 132 * i / std::max(1, count - 1);
      const int y = 44 + (i % 2) * 13;
      if (drizzle) c.circle(at(x, y + 13), std::max(2, r / 18), ice ? rgb(0xb9e0ee) : rgb(0x78b9e9));
      else c.line(at(x, y), at(x - 12, y + 28), ice ? rgb(0xb9e0ee) : rgb(0x78b9e9), std::max(2, r / 14));
      if (ice) c.circle(at(x + 8, 83), std::max(2, r / 20), rgb(0xcfe6f1));
    }
  };
  const bool icy = kind == K::FreezingDrizzle || kind == K::FreezingRain;
  if (kind == K::Drizzle || kind == K::FreezingDrizzle) precipitation(true, icy);
  if (kind == K::Rain || kind == K::RainShower || kind == K::FreezingRain || thunder) precipitation(false, icy);
  if (kind == K::Snow || kind == K::SnowShower || kind == K::SnowGrains || kind == K::Hail) {
    for (int i = 0; i < count; ++i) {
      const int x = -60 + 120 * i / std::max(1, count - 1), y = 51 + (i % 2) * 23;
      const Color ice = rgb(0xc8dce9);
      if (kind == K::SnowGrains || kind == K::Hail) c.circle(at(x, y), std::max(2, r / 15), ice);
      else {
        c.line(at(x - 8, y), at(x + 8, y), ice, std::max(2, r / 24));
        c.line(at(x, y - 8), at(x, y + 8), ice, std::max(2, r / 24));
        c.line(at(x - 5, y - 5), at(x + 5, y + 5), ice, std::max(1, r / 30));
      }
    }
  }
  if (kind == K::Fog || kind == K::IceFog) for (int y : {43, 62, 81})
    c.line(at(-75 + (y == 62 ? 12 : 0), y), at(75 - (y == 62 ? 12 : 0), y), cloud, std::max(2, r / 17));
  if (thunder) {
    const auto lightning = rgb(0xe6b963);
    const int stroke = std::max(3, r / 9);
    c.line(at(13, 28), at(-12, 58), lightning, stroke);
    c.line(at(-12, 58), at(13, 58), lightning, stroke);
    c.line(at(13, 58), at(-17, 98), lightning, stroke);
  }
}
// Home and detail renderers share the same surface, type and status colors.
namespace home {
enum class Tone { Sky, Green, Finance, Blue };
inline constexpr Color ink{251,250,246}, muted{182,195,204}, normal{168,226,196},
                       caution{255,212,158}, issue{255,184,155}, info{165,218,254};

inline void background(Canvas& c,Tone tone,bool dark=false,int width=1280,int height=800,bool detail=false) {
  struct ThemeColors { unsigned top,mid,bottom,light; };
  constexpr ThemeColors colors[]={
    {0x1b354d,0x182d42,0x101e2e,0xa7b9c3},
    {0x192c30,0x172829,0x0f1e22,0x528e79},
    {0x282936,0x202332,0x131924,0x986950},
    {0x182941,0x122239,0x0e1929,0x4379b6}
  };
  const auto& theme=colors[static_cast<int>(tone)];
  const auto base=[dark](unsigned color){return colorF(mix(rgb(color),rgb(0x04080e),dark?.38f:0.f));};
  GradientOptions options;
  options.glowColor=rgb(theme.light);
  options.glowStrength=dark?.14f:detail?.18f:.34f;
  c.gradientRect(0,0,width,height,{{0,base(theme.top)},{.53f,base(theme.mid)},{1,base(theme.bottom)}},options);
}
inline Tone sceneTone(SceneId scene) {
  switch(scene) {
    case SceneId::Clock:case SceneId::Weather:case SceneId::Forecast:case SceneId::OutdoorConditions:return Tone::Sky;
    case SceneId::Indoor:case SceneId::Earth:case SceneId::Transit:return Tone::Green;
    case SceneId::Markets:case SceneId::Cost:case SceneId::CostOfLiving:case SceneId::FuelPrices:return Tone::Finance;
    default:return Tone::Blue;
  }
}
} // namespace home
inline Color ambientForeground(bool) { return home::ink; }
inline void detailBackground(Canvas& c, int width, int height, SceneId scene, bool night) {
  home::background(c,home::sceneTone(scene),night,width,height,true);
}
inline void render(Canvas& c, SceneId s, const Data& d, int width = 1280, int height = 800,
                   bool notificationVisible = false) {
  const int m = 80, bottom = height - 64;
  const auto dark = rgb(0x0b1726), white = home::ink, muted = home::muted,
             green = home::normal, dim = rgb(0xb48066);
  const bool afterDark = d.daylightKnown ? !d.daylight : d.minuteOfDay < 360 || d.minuteOfDay >= 1200;
  const bool nightTheme = d.theme == Theme::Dark || (d.theme == Theme::Auto && afterDark);
  const Color foreground = ambientForeground(nightTheme);
  const Color secondary = muted;
  if (s == SceneId::Night) {
    c.fill(rgb(0x05070c));
    c.clockBackdrop();
    c.text(width / 2, height / 2 + 100, 220, d.time, dim, false, true);
    return;
  }
  switch (s) {
    case SceneId::Infra:
    case SceneId::InfraWorld:
      c.fill(dark);
      c.text(m, 100, 32, "稼働情報を読み込み中", foreground);
      break;
    case SceneId::InternetHealth:
      c.fill(dark);
      c.text(m,100,32,"通信実測を読み込み中",foreground);
      break;
    case SceneId::Transit:
    case SceneId::FuelPrices:
    case SceneId::CostOfLiving:
    case SceneId::OutdoorConditions:
      c.fill(dark);
      c.text(m,100,32,"日常モニターを読み込み中",foreground);
      break;
    case SceneId::Clock: {
      Color a = rgb(0x253044), b = rgb(0x33404b);
      if (d.minuteOfDay >= 600 && d.minuteOfDay < 1020) {
        a = rgb(0x1b3449);
        b = rgb(0x29404d);
      } else if (d.minuteOfDay >= 1020) {
        a = rgb(0x3e2c36);
        b = rgb(0x44384a);
      }
      if (nightTheme) {
        a = dark;
        b = rgb(0x31425c);
      }
      gradient(c, width, height, a, b);
      if (d.weatherValid)
        weatherIcon(c, {width - 300, height / 2 - 110}, 150, d.weatherCode, afterDark, mix(a, b, 0.36f));
      c.text(m, 112, 34, d.date, foreground);
      if (d.weatherValid)
        c.text(m, height * 62 / 100 + 75, 40,
               d.location + "　" + d.condition + "　" + number(d.temperature) + "°", foreground);
      if (d.weatherValid) c.text(width - m, bottom, 20, "Open-Meteo", secondary, true);
      c.clockBackdrop();
      c.text(m, height * 62 / 100, 268, d.time, foreground);
      break;
    }
    case SceneId::Weather: {
      detailBackground(c,width,height,s,nightTheme);
      const Color weatherTop=nightTheme?dark:rgb(0x192e42);
      const Color weatherBottom=nightTheme?rgb(0x23344a):rgb(0x0d1a29);
      const bool compact = height < 600;
      const int headingWidth = width - 184 - (compact ? 160 : 340);
      const auto fittedLocation = uitext::fitText(d.location, headingWidth, compact ? 26 : 36, compact ? 18 : 28, 0);
      const std::string subtitle = "現在の天気 ・ " + (d.observedAt.empty() ? "観測時刻未確認" : d.observedAt);
      const auto fittedSubtitle = uitext::fitText(subtitle, width - 2 * m - (compact ? 0 : 220), compact ? 18 : 26,
                                                  compact ? 16 : 20, 0);
      const std::string value = d.weatherValid ? number(d.temperature) + "°" : "--";
      const auto fittedValue = uitext::fitText(value, width - 2 * m - (compact ? 120 : 440), compact ? 130 : 260,
                                               compact ? 76 : 92, 0);
      c.text(compact?m:184, compact ? 112 : 64, fittedLocation.size,
             fittedLocation.value.empty() ? "地域未設定" : fittedLocation.value, foreground);
      c.text(compact?m:184, compact ? 140 : 86, compact?fittedSubtitle.size:20, fittedSubtitle.value, secondary);
      c.text(m - (compact ? 0 : 16), compact ? 192 : height / 2 - 6, fittedValue.size, fittedValue.value, foreground);
      c.text(m, compact ? 238 : height / 2 + 78, compact ? 28 : 42,
             d.weatherValid ? d.condition : "天気を取得できません", foreground);
      const int cx = width - (compact ? 250 : 360), cy = compact ? 175 : height * 36 / 100;
      if (d.weatherValid) weatherIcon(c, {cx, cy}, compact ? 86 : 168, d.weatherCode, afterDark, weatherTop);
      const int forecastLine = compact ? height - 170 : height * 68 / 100;
      c.line({m, forecastLine}, {width - m, forecastLine}, secondary, 1);
      const bool hasHours = std::any_of(d.hours.begin(), d.hours.end(), [](const auto& h) { return h.valid; });
      c.text(m, forecastLine + 42, compact ? 16 : 22,
             hasHours ? "今後の天気　気温 / 降水確率" : "今後の予報データなし", secondary);
      for (size_t i = 0; i < d.hours.size(); ++i)
        if (d.hours[i].valid) {
          int x = m + i * (width - 2 * m) / 4;
          c.text(x, forecastLine + (compact ? 90 : 90), compact ? 23 : 30, d.hours[i].label, secondary);
          const int h = d.hours[i].label.size() >= 2 ? std::atoi(d.hours[i].label.substr(0, 2).c_str()) : 12;
          if (d.hours[i].weatherCode >= 0)
            weatherIcon(c, {x + (width - 2 * m) / 4 - (compact ? 40 : 50), forecastLine + 92}, compact ? 24 : 32,
                        d.hours[i].weatherCode, h < 6 || h >= 20, weatherBottom);
          c.text(x, forecastLine + (compact ? 145 : 160), compact ? 28 : 38,
                 number(d.hours[i].temp) + "°　" + number(d.hours[i].rainPct) + "%",
                 foreground);
        }
      break;
    }
    case SceneId::Forecast: {
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "週間予報", foreground);
      c.text(width - m, 86, 20, d.location, secondary, true);
      c.text(width - m, bottom, 20, "Open-Meteo", secondary, true);
      const int column = (width - 2 * m) / 5;
      for (size_t i = 0; i < d.forecast.size(); ++i) {
        auto f = d.forecast[i];
        if (!f.valid) continue;
        int x = m + column * i + column / 2;
        if(i)c.line({m+column*int(i),176},{m+column*int(i),height-112},rgb(0x52636c),1);
        c.text(x, 240, 36, f.day, foreground, false, true);
        weatherIcon(c, {x, height / 2 - 55}, 62, f.weatherCode, false, dark);
        c.text(x, height / 2 + 50, f.condition.size() > 18 ? 22 : 27, f.condition, secondary, false, true);
        c.text(x, height / 2 + 140, 42, "↑" + number(f.high) + "°", foreground, false, true);
        c.text(x, height / 2 + 198, 38, "↓" + number(f.low) + "°", secondary, false, true);
      }
      break;
    }
    case SceneId::Markets: {
      detailBackground(c,width,height,s,nightTheme);
      const auto marketTitle=uitext::fitText(d.marketName,width-184-420,36,26,0);
      c.text(184,64,marketTitle.size,marketTitle.value.empty()?"市場":marketTitle.value,white);
      c.text(width - m, 86, 20, d.marketObserved + " " + d.marketStatus, secondary, true);
      const std::string marketValue=d.marketValid?number(d.marketValue,2):"--";
      const int marketSize=std::min(190,std::max(48,(width-2*m)*100/(62*int(marketValue.size()))));
      c.text(m, height / 2 - 45, marketSize, marketValue, white);
      const auto movement = !d.marketChangeValid     ? rgb(0xb8cbd9)
                            : d.marketChangePct >= 0 ? green
                                                     : rgb(0xf99b80);
      c.text(m, height / 2 + 24, 43,
             d.marketChangeValid ? (d.marketAbsoluteChangeValid ? number(d.change, 2, true) + "  " : "") +
                                       number(d.marketChangePct, 2, true) + "%"
                                 : "前営業日比　--",
             movement);
      if (d.seriesCount >= 2) {
        float lo = INFINITY, hi = -INFINITY;
        for (size_t i = 0; i < std::min(d.seriesCount, d.series.size()); ++i) {
          if (std::isfinite(d.series[i])) { lo = std::min(lo, d.series[i]); hi = std::max(hi, d.series[i]); }
        }
        if (std::isfinite(lo)) {
          const int chartTop = height / 2 + 68, chartH = bottom - chartTop - 42;
          const int chartW = width - 2 * m - 180;
          c.line({m, chartTop}, {m + chartW, chartTop}, rgb(0x3b4d58), 1);
          c.line({m, chartTop + chartH}, {m + chartW, chartTop + chartH}, rgb(0x3b4d58), 1);
          c.text(width - m, chartTop + 23, 23, number(hi, 2), secondary, true);
          c.text(width - m, chartTop + chartH, 23, number(lo, 2), secondary, true);
          graph(c, d.series, d.seriesCount, m, chartTop, chartW, chartH, movement);
        }
      }
      c.text(m, bottom, 30,
             d.seriesCount ? "直近" + std::to_string(d.seriesCount) + "営業日" : "系列データなし",
             rgb(0xb8cbd9));
      break;
    }
    case SceneId::Indoor: {
      const bool compact = height < 600;
      const Color label = rgb(0xaabdc5), value = rgb(0xf4f5f0);
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "室内環境", value);
      c.text(width - m, 86, 20, d.indoorObserved.empty() ? "観測時刻なし" : d.indoorObserved,
             label, true);
      const int gap = compact ? 18 : 28;
      const int cardY = compact ? 160 : 182;
      const int cardH = compact ? 150 : 200;
      const int cardW = (width - 2 * m - gap) / 2;
      const int temperatureX = m, humidityX = m + cardW + gap;
      c.rect(temperatureX, cardY, 3, cardH, rgb(0x73e2bf));
      c.rect(humidityX, cardY, 3, cardH, rgb(0x76b9ef));
      c.line({humidityX-gap/2,cardY+10},{humidityX-gap/2,cardY+cardH-10},rgb(0x52636c),1);
      const int labelY = cardY + (compact ? 38 : 46);
      const int valueY = cardY + (compact ? 112 : 146);
      c.text(temperatureX + 26, labelY, compact ? 20 : 24, "温度", label);
      c.text(temperatureX + 26, valueY, compact ? 68 : 88,
             d.indoorValid ? number(d.indoorTemperature, 1) + "°" : "--", value);
      c.text(humidityX + 26, labelY, compact ? 20 : 24, "湿度", label);
      c.text(humidityX + 26, valueY, compact ? 68 : 88,
             d.humidityValid ? number(d.humidity, 0) + "%" : "--", value);
      const int chartTop = cardY + cardH + (compact ? 34 : 56);
      const int chartBottom = height - (compact ? 62 : 88);
      c.text(m, chartTop, compact ? 18 : 22, "過去6時間の室温", label);
      if (d.indoorSeriesCount >= 2) {
        const bool gaps = graph(c, d.indoorSeries, d.indoorSeriesCount, m, chartTop + 28, width - 2 * m,
                                std::max(24, chartBottom - chartTop - 36), rgb(0x73e2bf), true);
        if (gaps) c.text(width - m, chartTop, compact ? 14 : 18, "破線は未観測区間", label, true);
        c.text(m, chartBottom + 22, compact ? 14 : 18, "6時間前", label);
        c.text(width - m, chartBottom + 22, compact ? 14 : 18, "現在", label, true);
      }
      else
        c.text(m, chartBottom, compact ? 16 : 18, "履歴データなし", label);
      break;
    }
    case SceneId::News: {
      const bool compact = height < 600;
      const Color ink = rgb(0xf4f5f0), body = rgb(0xb5c4ca), accent = rgb(0x73e2bf);
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "ニュース", ink);
      c.text(184, 86, 20, d.publisher.empty()?"最新記事":"最新記事　・　"+d.publisher, body);
      const int panelY = compact ? 184 : 218;
      const int panelBottom = height - (compact ? 74 : 94);
      c.rect(m, panelY, 3, panelBottom - panelY, accent);
      const int contentX = m + (compact ? 20 : 30);
      const int contentWidth = width - contentX - m - 24;
      c.text(contentX, panelY + (compact ? 44 : 52), compact ? 17 : 20, "今日の記事", accent);
      paragraph(c, contentX, panelY + (compact ? 94 : 124), compact ? 33 : 54, contentWidth, 2,
                d.headline.empty() ? "ニュース記事を取得できません" : d.headline, ink);
      if (!d.summary.empty()) {
        if (compact)
          paragraph(c, contentX, panelBottom - 58, 18, contentWidth, 1, d.summary, body);
        else
          paragraph(c, contentX, panelY + 258, 30, contentWidth, 3, d.summary, body);
      }
      if (!d.publisher.empty())
        c.text(contentX, panelBottom - (compact ? 18 : 25), compact ? 16 : 22, d.publisher, accent);
      break;
    }
    case SceneId::Journey: {
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "今日の移動", foreground);
      const int gap = std::max(32, width / 32);
      const int mapSide = std::max(200, std::min({512, height - 230, width / 2 - gap - 32}));
      const int mapX = width - m - mapSide, mapY = 138;
      const int leftW = mapX - m - gap;
      const bool compact = height < 600;
      c.text(width-m,86,20,d.journeyObserved.empty()?"今日の移動":d.journeyObserved,secondary,true);
      c.rect(m, 136, 3, height - 182, rgb(0x73e2bf));
      c.text(m + 30, compact ? 174 : 188, 26, "本日の移動距離", secondary);
      c.text(m + 30, compact ? 250 : 300, compact ? 72 : 92,
             d.journeyDistanceValid ? number(d.journeyDistanceKm, 1) : "--", foreground);
      c.text(m + 33, compact ? 292 : 350, 30, d.journeyDistanceValid ? "km" : "距離データなし", secondary);
      c.line({m+30, compact ? 318 : 414},{mapX-gap/2, compact ? 318 : 414},rgb(0x52636c),1);
      const bool mapProvided = d.journeyMap && d.journeyMapSize;
      const std::string place = d.journey.empty() ? (mapProvided ? "地名未取得" : "位置情報を取得できません") : d.journey;
      paragraph(c, m + 30, compact ? 356 : 470, compact ? 28 : 38, leftW - 60, 2, place, foreground);
      c.text(m + 30, height - (compact ? 70 : 126), 22, d.journeyObserved.empty() ? "更新時刻なし" : d.journeyObserved,
             secondary);

      const bool hasMap = d.journeyMap && d.journeyMapSize &&
                          c.mapPng(mapX, mapY, mapSide, mapSide, d.journeyMap.get(), d.journeyMapSize);
      if (!hasMap) {
        c.rect(mapX, mapY, mapSide, mapSide, nightTheme ? rgb(0x122132) : rgb(0x1b2c39));
        c.text(mapX + mapSide / 2, mapY + mapSide / 2 - 18, 28,
               d.journeyMapId.empty() ? "地図を準備しています" : "地図を表示できません", secondary, false, true);
        c.text(mapX + mapSide / 2, mapY + mapSide / 2 + 28, 19, "更新後にもう一度表示します", secondary,
               false, true);
      } else if (d.journeyPath.size() > 1) {
        // Only server supplied, privacy-filtered map-relative points are shown.
        auto point = [&](Point p) {
          return Point{mapX + std::clamp(p.x, 0, 1000) * mapSide / 1000,
                       mapY + std::clamp(p.y, 0, 1000) * mapSide / 1000};
        };
        for (size_t i = 1; i < d.journeyPath.size(); ++i) {
          const auto valid = [](Point p) { return p.x >= 0 && p.y >= 0 && p.x <= 1000 && p.y <= 1000; };
          if (!valid(d.journeyPath[i - 1]) || !valid(d.journeyPath[i])) continue;
          auto a = point(d.journeyPath[i - 1]), b = point(d.journeyPath[i]);
          c.line(a, b, rgb(0xe7f1f5), 9);
          c.line(a, b, rgb(0x28d4b0), 5);
        }
      }
      c.text(mapX, mapY + mapSide + 26, 16, "国土地理院の地理院タイルを加工して作成", secondary);
      c.text(mapX, mapY + mapSide + 48, 13, "maps.gsi.go.jp/development/siyou.html", secondary);
      if (!d.journey.empty()) {
        c.text(mapX, mapY + mapSide + 68, 13, "出典：「位置参照情報ダウンロードサービス」", secondary);
        c.text(mapX, mapY + mapSide + 84, 13, "（国土交通省）を加工して作成", secondary);
      }
      if (d.journeyRouteStatus == "insufficient")
        paragraph(c, m + 30, height - (compact ? 58 : 82), compact ? 16 : 20, leftW - 60, 2,
                  "プライバシー保護のため軌跡を省略しています", secondary);
      else if (d.journeyPath.size() < 2)
        paragraph(c, m + 30, height - (compact ? 58 : 82), compact ? 16 : 20, leftW - 60, 2,
                  "表示できる移動軌跡はありません", secondary);
      break;
    }
    case SceneId::Traffic: {
      const bool compact = height < 600;
      const Color edge = rgb(0x52636c);
      const Color mint = rgb(0x73e2bf), amber = rgb(0xf1a76f), soft = rgb(0xb8c7d2);
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "交通情報", foreground);
      if (!d.trafficArea.empty()) c.text(184, 86, 20, uitext::fitText(d.trafficArea, width-540, 20, 18, 0).value, secondary);
      if (!d.trafficObserved.empty()) c.text(width - m, 86, 20, d.trafficObserved, secondary, true);
      if (d.trafficOverviewValid) {
        const int panelY = 142, metricH = compact ? 68 : 82;
        const int metricW = (width - 2 * m) / 4;
        const std::array<std::string, 4> labels = {"渋滞", "事故", "規制", "通行止め"};
        const std::array<unsigned, 4> values = {d.trafficCongestion, d.trafficAccident,
                                                d.trafficRestrictions, d.trafficClosures};
        const std::array<bool, 4> valid = {true, true, d.trafficRestrictionCountValid, true};
        for (size_t i = 0; i < labels.size(); ++i) {
          const int x = m + int(i) * metricW;
          if (i) c.line({x,panelY+14},{x,panelY+metricH-12},edge,1);
          c.text(x + 22, panelY + 29, compact ? 16 : 18, labels[i], soft);
          c.text(x + metricW - 22, panelY + metricH - 13, compact ? 30 : 38,
                 valid[i] ? std::to_string(values[i]) + "件" : "--", i && values[i] ? amber : mint, true);
        }
        const int roadTop = panelY + metricH + 22;
        const size_t roadLimit = std::min<size_t>(d.trafficRoads.size(), compact ? 1 : height >= 780 ? 5 : 4);
        const int detailTextPx = compact ? 12 : 17;
        const int detailTextWidth = compact ? width - 2 * m - 36 : width - 2 * m - 150;
        const int detailLineStep = compact ? detailTextPx + 8 : detailTextPx + 18;
        const int rowH = height >= 780 ? 67 : 61;
        const int rowTop = roadTop + 37;
        const int attributionGap = d.trafficAttribution.empty() ? 52 : 80;
        const int contentBottom = height - std::max(attributionGap, notificationVisible ? 60 : 52);
        size_t shown = roadLimit;
        const int textOffset=compact?42:26;
        const int textWidth=compact?detailTextWidth:width-m-(m+150);
        const int requiredLines=d.traffic.empty()?0:int(uitext::wrapPixels(d.traffic,textWidth,detailTextPx,64).size());
        auto availableLines=[&](size_t rows){
          const int y=rows?rowTop+int(rows)*rowH+2:roadTop;
          return std::max(0,(contentBottom-y-textOffset-4)/detailLineStep);
        };
        while(shown>0&&availableLines(shown)<requiredLines)--shown;
        if (shown) c.text(m, roadTop, 23,
                          d.trafficRoadsTruncated ? "道路別の状況（影響上位）" : "道路別の状況", foreground);
        if (d.trafficRoadTotal) c.text(width - m, roadTop, 17,
          std::to_string(shown) + "/" + std::to_string(d.trafficRoadTotal) + "路線", secondary, true);
        for (size_t i = 0; i < shown; ++i) {
          const auto& road = d.trafficRoads[i];
          const int y = rowTop + int(i) * rowH;
          const bool issue = road.accident || road.closures || road.restrictions;
          c.rect(m, y+8, 3, rowH - 20, issue ? amber : mint);
          if(i)c.line({m+12,y},{width-m,y},edge,1);
          paragraph(c, m + 22, y + 25, 21, width - 2 * m - 360, 1, road.name, foreground);
          std::string status;
          if (road.accident) status += "事故 " + std::to_string(road.accident) + "　";
          if (road.closures) status += "通行止め " + std::to_string(road.closures) + "　";
          if (road.restrictions) status += "規制 " + std::to_string(road.restrictions) + "　";
          if (road.congestion) status += "混雑 " + std::to_string(road.congestion);
          if (status.empty()) status = "目立った事象なし";
          c.text(m + 22, y + rowH - 16, 15, status, issue ? amber : soft);
          std::string measure;
          if (road.delayValid) measure = "最大遅延 " + std::to_string(road.delayMinutes) + "分";
          if (road.affectedValid) {
            if (!measure.empty()) measure += "　";
            measure += "最大影響 " + number(road.affectedKm, 1) + "km";
          }
          if (!measure.empty()) c.text(width - m - 20, y + rowH / 2 + 6, 17, measure, mint, true);
        }
        const int detailY = (shown ? rowTop + int(shown) * rowH + 2 : roadTop);
        if (!d.traffic.empty()) {
          c.line({m,detailY},{width-m,detailY},edge,1);
          const int labelOffset=compact?20:24;
          const int maxLines=std::max(0,(contentBottom-detailY-textOffset-4)/detailLineStep);
          const int textX=compact?m+18:m+150;
          const auto detailLines=uitext::wrapPixels(d.traffic,textWidth,detailTextPx,maxLines);
          if(maxLines>0){
            c.text(m+18,detailY+labelOffset,compact?14:16,"注目情報",amber);
            for(size_t i=0;i<detailLines.size();++i)
              c.text(textX,detailY+textOffset+int(i)*detailLineStep,detailTextPx,detailLines[i],foreground);
          }
        } else if (!shown) {
          const bool noEvents = !d.trafficCongestion && !d.trafficAccident && !d.trafficClosures &&
              d.trafficRestrictionCountValid && !d.trafficRestrictions;
          c.text(m, detailY + 45, 25, noEvents ? "対象エリアで報告中の交通事象はありません" : "道路別情報を取得できません", mint);
        }
      } else {
        c.rect(m, 162, 3, 150, mint);
        const std::string fallback = d.traffic.empty() ? (d.trafficWait.empty() ?
            "交通情報を取得できません。しばらくしてから再確認してください。" : d.trafficWait) : d.traffic;
        const int textY=221, textSize=26, lineStep=textSize+18;
        const int contentBottom=height-std::max(80,notificationVisible?60:52);
        const int maxLines=std::max(1,(contentBottom-textY-4)/lineStep);
        const auto lines=uitext::wrapPixels(fallback,width-2*m-50,textSize,maxLines);
        for(size_t i=0;i<lines.size();++i)c.text(m+25,textY+int(i)*lineStep,textSize,lines[i],d.traffic.empty()?secondary:foreground);
      }
      if (!d.trafficAttribution.empty()) c.text(width - m, bottom, 15, d.trafficAttribution, secondary, true);
      break;
    }
    case SceneId::Astronomy: {
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "月と太陽", white);
      c.text(width-m,86,20,d.location.empty()?"日の出・日の入り":d.location,secondary,true);
      if (d.astroValid && !d.moonAge.empty()) {
        char* end = nullptr;
        const double age = std::strtod(d.moonAge.c_str(), &end);
        if (end && *end == 0 && end != d.moonAge.c_str() && age >= 0 && age < 29.531) {
          const Point center{width / 2, height / 2 - 40};
          const int radius = 135;
          c.circle(center, radius, rgb(0x43516a));
          const double phase = age / 29.53059;
          const double terminator = std::cos(phase * 6.283185307179586);
          for (int y = -radius + 1; y < radius; ++y) {
            const int half = std::sqrt(radius * radius - y * y);
            const int edge = std::round(terminator * half);
            if (phase <= .5)
              c.line({center.x + edge, center.y + y}, {center.x + half, center.y + y}, rgb(0xe4d9b2), 1);
            else
              c.line({center.x - half, center.y + y}, {center.x - edge, center.y + y}, rgb(0xe4d9b2), 1);
          }
        }
        c.text(width / 2, height / 2 + 160, 44, "月齢 " + d.moonAge, white, false, true);
      }
      c.text(m, bottom, 42, d.astroValid ? "日の出　" + d.sunrise : "日の出　--", white);
      c.text(width - m, bottom, 42, d.astroValid ? "日の入り　" + d.sunset : "日の入り　--", white, true);
      break;
    }
    case SceneId::Cost: {
      detailBackground(c,width,height,s,nightTheme);
      c.text(184, 64, 36, "API利用コスト", white);
      c.text(width - m, 86, 20, "推定・USD", secondary, true);
      if (d.costValid) {
        // Keep large values numeric: the 240px native atlas has smooth digits and
        // a decimal point, while currency symbols live in the small UI atlas.
        const auto amount = [](double value) {
          if (value > 0 && value < .0001) return std::string("0.0001");
          return number(value, value > 0 && value < .01 ? 4 : 2);
        };
        const auto today = amount(d.todayUsd), month = amount(d.monthUsd);
        const bool compact = height < 600;
        const int contentWidth = width - 2 * m - 40;
        // DisplayCanvas measures the real glyph advances and shrinks a line to
        // fit. This estimate also bounds the requested size for other canvases.
        const auto fitSize = [contentWidth](const std::string& value, int preferred) {
          return std::min(preferred, std::max(48, contentWidth * 100 / (62 * int(value.size()))));
        };
        const int todayLabelY = compact ? 154 : height * 22 / 100;
        const int todayValueY = compact ? 260 : height * 47 / 100;
        const int monthLabelY = compact ? 326 : height * 60 / 100;
        const int monthValueY = compact ? 418 : height * 79 / 100;
        const int todaySize = fitSize(today, compact ? 120 : 240);
        const int monthSize = fitSize(month, compact ? 92 : 160);
        const auto label = [](std::string_view period, const std::string& date, uint32_t calls) {
          std::string out(period);
          if (!date.empty()) out += "　" + date;
          out += "　・　" + std::to_string(calls) + " 回";
          return out;
        };
        auto todayLabel = label("今日", d.costDate, d.todayCalls);
        auto monthLabel = label("今月", d.costMonth, d.monthCalls);
        if (d.todayUsd > 0 && d.todayUsd < .0001) todayLabel += "　・　表示額未満";
        if (d.monthUsd > 0 && d.monthUsd < .0001) monthLabel += "　・　表示額未満";
        c.text(width / 2, todayLabelY, compact ? 21 : 27,
               todayLabel, muted, false, true);
        c.text(width / 2, todayValueY, todaySize, today, rgb(0x8fe2c2), false, true);
        c.text(width / 2, monthLabelY, compact ? 20 : 25,
               monthLabel, muted, false, true);
        c.text(width / 2, monthValueY, monthSize, month, white, false, true);
        if (!compact && !d.costObserved.empty())
          c.text(width / 2, bottom, 20, d.costObserved, muted, false, true);
      } else {
        c.text(width / 2, height / 2, 48, "コストデータ未取得", muted, false, true);
      }
      break;
    }
    case SceneId::Night:
      break;
    case SceneId::Earth:
      detailBackground(c,width,height,s,nightTheme);
      c.text(184,64,36,"地球観測",foreground);
      c.text(184,86,20,"データを読み込み中",secondary);
      break;
    case SceneId::AirQuality:
      detailBackground(c,width,height,s,nightTheme);
      c.text(184,64,36,"大気質",foreground);
      c.text(184,86,20,"予報を読み込み中",secondary);
      break;
    case SceneId::SpaceWeather:
      detailBackground(c,width,height,s,nightTheme);
      c.text(184,64,36,"宇宙天気",foreground);
      c.text(184,86,20,"データを読み込み中",secondary);
      break;
  }
}
inline Data fixtureData() {
  Data d;
  d.trusted = true;
  d.time = "07:24";
  d.date = "12月20日　日曜日";
  d.minuteOfDay = 444;
  d.location = "松戸市";
  d.condition = "晴れ時々曇り";
  d.weatherCode = 2;
  d.temperature = 14;
  d.weatherValid = true;
  d.observedAt = "13:10 観測";
  d.hours = {{{"14時", 14, 0, true, 2}, {"16時", 12, 10, true, 3}, {"18時", 10, 10, true, 61}, {"20時", 8, 20, true, 0}}};
  d.forecast = {{{"今日", "晴れ", 14, 3, true, 1},
                 {"月", "くもり", 12, 1, true, 3},
                 {"火", "雨", 11, 2, true, 63},
                 {"水", "弱い雪", 3, -4, true, 71},
                 {"木", "雷雨", 15, 5, true, 95}}};
  d.marketValid = true;
  d.marketChangeValid = true;
  d.marketAbsoluteChangeValid = true;
  d.marketValue = 156.42f;
  d.change = .65f;
  d.marketChangePct = .42f;
  d.marketObserved = "2026/12/18";
  d.marketStatus = "終値";
  d.seriesCount = 20;
  d.series = {154,   154.4, 154.1, 154.8, 154.6, 155,   154.9, 155.1, 155.3, 155.1,
              155.5, 155.7, 155.4, 155.7, 155.8, 156.1, 156,   156.2, 156.1, 156.42};
  d.indoorValid = true;
  d.indoorSeriesCount = 7;
  d.indoorSeries = {19.8f, 20.2f, 20.5f, 21.f, 21.7f, 22.f, 22.4f};
  d.humidityValid = true;
  d.indoorTemperature = 22.4f;
  d.humidity = 53;
  d.headline = "電子ペーパーの小さな駅案内板、太陽光だけで冬を越せるか";
  d.summary =
      "山間の無人駅で、発車時刻と運休情報を表示する実験が始まった。日照の少ない時期に更新頻度と電池残量の変化"
      "を調べる。";
  d.publisher = "暮らしの技術通信 ・ 14:20配信";
  d.journey = "12.4 km　松戸市";
  d.journeyPath = {{100, 600}, {180, 500}, {290, 520}, {390, 350},
                   {-1, -1},   {500, 400}, {740, 200}, {900, 290}};
  d.traffic = "常磐道　上り\n柏IC → 三郷JCT\n渋滞 2.4 km　遅延 8分";
  d.astroValid = true;
  d.sunrise = "06:47";
  d.sunset = "16:30";
  d.moonAge = "10.2";
  return d;
}
}  // namespace pixovue
