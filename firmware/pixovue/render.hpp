#pragma once
#include "HomeFreshness.hpp"
#include "HomeLayout.hpp"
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
// The input PNG is validated at 512 x 512 by the transport. The displayed
// region may be larger. Journey projects the route into that same rectangle.
inline constexpr bool mapViewportFits(int screenWidth,int screenHeight,int x,int y,int w,int h) {
  return w>0&&h>0&&w<=screenWidth&&h<=screenHeight&&x>=0&&y>=0&&
         x<=screenWidth-w&&y<=screenHeight-h;
}

#define PIXOVUE_SATELLITE_VIEWPORT 1
struct Canvas {
  virtual ~Canvas() = default;
  // Default dimensions keep legacy host canvases and landscape fixtures intact.
  virtual int width() const { return 1280; }
  virtual int height() const { return 800; }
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
  // A medium-size gauge benefits from downscaling the existing numeral atlas.
  virtual void gaugeNumber(int x,int y,int px,std::string_view value,Color c) {
    text(x,y,px,value,c,false,true);
  }
  virtual void clockBackdrop() {}
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
  virtual void traceAction(int,int,int,int,std::string_view) {}
#endif
  // Expensive map renderers call this at bounded intervals. Host canvases keep
  // the default no-op; hardware canvases may yield to the system task.
  virtual void renderCheckpoint() {}
  virtual bool restoreCachedRegion(uint64_t, int, int, int, int) { return false; }
  virtual void captureCachedRegion(uint64_t, int, int, int, int) {}
  virtual bool mapPng(int, int, int, int, const uint8_t*, size_t) { return false; }
  // Centre crop of a square source. Canvases without clipping support keep
  // the complete frame, rather than stretching geographic features.
  virtual bool satellitePng(int x,int y,int w,int h,const uint8_t* data,size_t bytes) {
    const int side=std::min(w,h);
    return mapPng(x+(w-side)/2,y+(h-side)/2,side,side,data,bytes);
  }
  // Pre-decoded little-endian RGB565 image. Decode on the ambient worker so
  // image work never blocks emergency rendering on the UI thread.
  virtual bool imageRgb565(int, int, int, int, int, int, const uint8_t*, size_t) { return false; }
  virtual bool logoPng(int, int, int, const uint8_t*, size_t) { return false; }
};
struct ForecastPoint {
  std::string day, condition;
  float high = 0, low = 0;
  bool valid = false;
  int weatherCode = -1;
  std::string date{};
  float precipitationPct = NAN, windSpeed = NAN;
};
struct HourPoint {
  std::string label;
  float temp = 0, rainPct = 0;
  bool valid = false;
  int weatherCode = -1;
  int64_t validAt = 0;
  bool daylightKnown = false, daylight = false;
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
  int64_t nowEpoch = 0, weatherModelAt = 0, weatherFetchedAt = 0;
  home::LocationFreshness weatherLocation{}, trafficLocation{};
  bool weatherStale = false, weatherHumidityValid = false, indoorStale = false;
  float weatherFeelsLike = NAN, weatherHumidity = NAN, weatherWindSpeed = NAN, weatherPressure = NAN;
  float indoorOutdoorDelta = NAN;
  home::ComparisonStatus indoorComparison = home::ComparisonStatus::NotConfirmed;
  int weatherWindDirection = -1;
  uint8_t weatherForecastDays = 5;
  struct RelatedQuote {
    std::string name,asOf;
    double price=0,changePct=0;
    bool changeValid=false;
  };
  std::array<RelatedQuote,2> relatedQuotes{};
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
  bool newsExcerpt = false, nightWake = false;
  uint32_t newsPart=0,newsParts=1;
  std::string newsNotice;
  size_t newsOffset = 0;  // Byte position of the first visible line across rotations.
  std::string marketName = "USD / JPY", marketObserved, marketStatus, headline, summary, publisher, journey,
              traffic, trafficAttribution, trafficWait, sunrise, sunset, moonAge, indoorObserved, journeyObserved,
              costObserved, costDate, costMonth;
  std::string moonrise, moonset;
  bool trafficOverviewValid = false, trafficRestrictionCountValid = false, trafficRoadsTruncated = false;
  unsigned trafficCongestion = 0, trafficAccident = 0, trafficRestrictions = 0, trafficClosures = 0,
           trafficRoadTotal = 0;
  std::string trafficArea, trafficObserved;
  std::vector<TrafficRoadView> trafficRoads;
  std::array<ForecastPoint, 7> forecast{};
  std::array<HourPoint, 4> hours{};
  std::array<HourPoint, 12> weatherHours{};
  std::array<float, 20> series{};
  size_t seriesCount = 0;
  std::array<float, 24> indoorSeries{};
  std::array<int64_t, 24> indoorTimes{};
  size_t indoorSeriesCount = 0;
  std::vector<Point> journeyPath;
  std::shared_ptr<const uint8_t> journeyMap;
  size_t journeyMapSize = 0;
  std::string journeyMapId, journeyRouteStatus;
  double journeyDistanceKm = 0;
  bool journeyDistanceValid = false;
};
inline std::string trafficLocationText(const Data& d,std::string text) {
  const auto& location=d.trafficLocation;
  const std::string_view current="現在地周辺";
  std::string_view replacement=current;
  if(location.lastKnown)replacement="最終確認地点周辺";
  else if(!location.known)replacement="対象地点未確認";
  if(replacement==current)return text;
  size_t at=0;
  while((at=text.find(current,at))!=std::string::npos) {
    text.replace(at,current.size(),replacement);
    at+=replacement.size();
  }
  return text;
}
inline std::string trafficAreaLabel(const Data& d) {
  if(d.trafficLocation.expired)return "対象地点未確認";
  if(d.trafficLocation.lastKnown) {
    if(d.trafficArea.empty()||d.trafficArea=="現在地周辺")return "最終確認地点周辺";
    return "最終確認地点周辺 "+d.trafficArea;
  }
  if(d.trafficOverviewValid&&d.trafficArea.empty())
    return trafficLocationText(d,"現在地周辺");
  return trafficLocationText(d,d.trafficArea);
}
inline constexpr Color rgb(uint32_t v) { return {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)}; }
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
namespace observatory {
struct Palette {
  Color bg,ink,muted,faint,accent,secondary,rule,soft,warn,alert,danger;
};

inline bool nightSky(const Data& d) {
  return d.daylightKnown?!d.daylight:d.minuteOfDay<360||d.minuteOfDay>=1200;
}

inline constexpr Palette palette(bool dark) {
  // The existing daytime theme uses a lighter blue field with light text.
  // Keep enough contrast for the independently restored device status.
  if(!dark)
    return {rgb(0x193743),rgb(0xfffdf5),rgb(0xd6e3df),rgb(0xb5cbd0),rgb(0xefd09a),
            rgb(0xa4decc),rgb(0x4c6c72),rgb(0x274953),rgb(0xffd49e),rgb(0xffb3ad),rgb(0x38262a)};
  return {rgb(0x0b1112),rgb(0xf1f0e9),rgb(0xbcc7c1),rgb(0x9daaa2),rgb(0xd4b887),
          rgb(0x93c0b2),rgb(0x344540),rgb(0x20302b),rgb(0xe8c18d),rgb(0xff9d96),rgb(0x25191a)};
}

inline Palette palette(const Data& d) {
  return palette(d.theme==Theme::Dark||(d.theme==Theme::Auto&&nightSky(d)));
}

} // namespace observatory

namespace home {
enum class Tone { Sky, Green, Finance, Blue };
inline constexpr auto darkTheme=observatory::palette(true);
inline constexpr auto ink=darkTheme.ink,muted=darkTheme.muted,normal=darkTheme.secondary,
    caution=darkTheme.warn,issue=darkTheme.alert,info=darkTheme.secondary;

inline void background(Canvas& c,Tone,bool dark=true,int width=0,int height=0,bool=false) {
  const auto bg=observatory::palette(dark).bg;
  if(!width)width=c.width();
  if(!height)height=c.height();
  if(width==c.width()&&height==c.height())c.fill(bg);
  else c.rect(0,0,width,height,bg);
}
inline Tone sceneTone(SceneId scene) {
  switch(scene) {
    case SceneId::Clock:case SceneId::Weather:case SceneId::Forecast:case SceneId::OutdoorConditions:return Tone::Sky;
    case SceneId::Indoor:case SceneId::Satellite:case SceneId::DayNight:case SceneId::Earth:case SceneId::Transit:return Tone::Green;
    case SceneId::Markets:case SceneId::Cost:case SceneId::CostOfLiving:case SceneId::FuelPrices:return Tone::Finance;
    default:return Tone::Blue;
  }
}
} // namespace home
inline Color ambientForeground(bool) { return home::ink; }
inline void detailBackground(Canvas& c, int width, int height, SceneId scene, bool night) {
  home::background(c,home::sceneTone(scene),night,width,height,true);
}
// Time and date share one aligned, uniformly dark dirty rectangle.
inline void drawNightTime(Canvas& c,const Data& d,bool portrait) {
  const auto box=portrait?home::portraitNightTimeRect:home::landscapeNightTimeRect;
  const std::string_view time=d.trusted?std::string_view(d.time):std::string_view("--:--");
  const int center=box.x+box.w/2;
  const int advance=aa::SmoothFont::measureScaled(time,240,aa::SmoothFont::kClockSize).advance;
  const int size=advance>box.w-16?(box.w-16)*240/advance:240;
  c.text(center,portrait?646:438,size,time,rgb(0xbca483),false,true);
  const auto date=uitext::fitText(d.trusted?d.date:"時刻未同期",box.w-16,30,20,0);
  c.text(center,portrait?784:501,date.size,date.value,rgb(0xa39884),false,true);
}

inline void render(Canvas& c, SceneId s, const Data& d, int width = 1280, int height = 800,
                   bool notificationVisible = false) {
  const int m = 80, bottom = height - 64;
  const auto muted = home::muted;
  const bool afterDark = d.daylightKnown ? !d.daylight : d.minuteOfDay < 360 || d.minuteOfDay >= 1200;
  const bool nightTheme = d.theme == Theme::Dark || (d.theme == Theme::Auto && afterDark);
  const Color foreground = ambientForeground(nightTheme);
  const Color secondary = muted;
  if (s == SceneId::Night) {
    c.fill(rgb(0x080c0d));
    c.clockBackdrop();
    drawNightTime(c,d,width<height);
    if(d.nightWake)c.text(width/2,height*7/10+8,23,"一時点灯中",rgb(0xad9471),false,true);
    return;
  }
  if (s != SceneId::Traffic) return;
  const bool compact = height < 600;
  const Color edge = rgb(0x52636c);
  const Color mint = rgb(0x73e2bf), amber = rgb(0xf1a76f), soft = rgb(0xb8c7d2);
  detailBackground(c,width,height,s,nightTheme);
  c.text(184, 64, 36, "交通情報", foreground);
  const auto area=trafficAreaLabel(d);
  if (!area.empty()) c.text(184, 86, 20, uitext::fitText(area, width-540, 20, 18, 0).value,
      d.trafficLocation.warning?amber:secondary);
  if(!d.trafficLocation.status.empty())
    c.text(184,111,19,d.trafficLocation.status,d.trafficLocation.warning?amber:secondary);
  if (!d.trafficObserved.empty()) c.text(width - m, 86, 20, d.trafficObserved, secondary, true);
  if (d.trafficOverviewValid&&!d.trafficLocation.expired) {
    const int top = compact ? 140 : 150;
    if(!d.trafficRoads.empty()||d.traffic.empty())c.text(m, top, compact ? 20 : 30, "個別の交通事象", foreground);
    const bool split=!compact&&!d.traffic.empty()&&!d.trafficRoads.empty();
    const int end=split?690:width-m;
    const size_t limit = std::min<size_t>(d.trafficRoads.size(), compact ? 2 : height >= 780 ? 5 : 4);
    if (limit&&d.trafficRoadTotal) c.text(end, top, 21,
      std::to_string(limit) + "/" +
      std::to_string(d.trafficRoadTotal) + "路線", secondary, true);
    const int rowTop = top + 38;
    const int rowH = compact ? 68 : height>=780?92:90;
    for (size_t i=0; i<limit; ++i) {
      const auto& road=d.trafficRoads[i];
      const int y=rowTop+int(i)*rowH;
      const bool issue=road.accident||road.closures||road.restrictions;
      c.rect(m,y+8,4,rowH-18,issue?amber:mint);
      const int namePx=compact?17:27;
      const auto name=uitext::fitText(road.name,end-m-290,namePx,compact?14:18,0);
      c.text(m+20,y+34,name.size,name.value,foreground);
      std::string events;
      if(road.accident) events += "事故 " + std::to_string(road.accident) + "件　";
      if(road.closures) events += "通行止め " + std::to_string(road.closures) + "件　";
      if(road.restrictions) events += "規制 " + std::to_string(road.restrictions) + "件　";
      if(road.congestion) events += "渋滞 " + std::to_string(road.congestion) + "件　";
      if(events.empty()) events="報告中の事象なし";
      const int eventPx=compact?13:21;
      c.text(m+20,y+rowH-12,eventPx,uitext::fitText(events,end-m-40,eventPx,compact?11:14,0).value,issue?amber:soft);
      std::string extra;
      if(road.delayValid) extra="遅延 "+std::to_string(road.delayMinutes)+"分";
      if(road.affectedValid) {
        if(!extra.empty()) extra+="　";
        extra+="影響 "+number(road.affectedKm,1)+" km";
      }
      if(!extra.empty()){
        const auto impact=uitext::fitText(extra,255,compact?14:21,14,0);
        c.text(end,y+34,impact.size,impact.value,mint,true);
      }
      if(i) c.line({m+12,y},{end,y},edge,1);
    }
    if(d.trafficRoadsTruncated) c.text(m,rowTop+int(limit)*rowH+20,compact?13:21,
      "影響の大きい路線を表示しています",secondary);
    if(!d.traffic.empty()) {
      const int x=split?756:m;
      const int noteY=split||!limit?top:rowTop+int(limit)*rowH+(d.trafficRoadsTruncated?42:12);
      if(split)c.line({720,top-24},{720,bottom-35},edge,1);
      const int px=compact?12:25,step=px+(compact?6:12);
      const int maxLines=std::max(1,(bottom-noteY-12)/step);
      const auto lines=uitext::wrapPixels(trafficLocationText(d,d.traffic),width-m-x,px,maxLines);
      c.text(x,noteY,compact?14:30,"事象の詳細",amber);
      for(size_t i=0;i<lines.size();++i)c.text(x,noteY+(int(i)+1)*step,px,lines[i],foreground);
    } else if(limit==0) {
      const bool noEvents=!d.trafficCongestion&&!d.trafficAccident&&!d.trafficClosures&&
          d.trafficRestrictionCountValid&&!d.trafficRestrictions;
      c.text(m,rowTop+44,24,noEvents?"対象エリアで報告中の交通事象はありません":"個別の道路情報を取得できません",mint);
    }
  } else {
    c.rect(m, 162, 3, 150, mint);
    const bool expired=d.trafficOverviewValid&&d.trafficLocation.expired;
    const std::string fallback = expired ? "位置の再取得待ち" : d.traffic.empty() ? (d.trafficWait.empty() ?
        "交通情報を取得できません。しばらくしてから再確認してください。" : d.trafficWait) : trafficLocationText(d,d.traffic);
    const int textY=221, textSize=26, lineStep=textSize+18;
    const int contentBottom=height-std::max(80,notificationVisible?60:52);
    const int maxLines=std::max(1,(contentBottom-textY-4)/lineStep);
    const auto lines=uitext::wrapPixels(fallback,width-2*m-50,textSize,maxLines);
    for(size_t i=0;i<lines.size();++i)c.text(m+25,textY+int(i)*lineStep,textSize,lines[i],d.traffic.empty()?secondary:foreground);
  }
  if (!d.trafficAttribution.empty()) c.text(m, bottom, compact?15:20, d.trafficAttribution, secondary);
}
inline Data fixtureData() {
  Data d;
  d.trusted = true;
  d.time = "13:41";
  d.date = "12月20日　日曜日";
  d.minuteOfDay = 13*60+41;
  d.nowEpoch = 1797741660; // 2026-12-20 13:41 JST
  d.weatherModelAt = d.nowEpoch-11*60;
  d.weatherFetchedAt = d.nowEpoch-6*60;
  d.weatherLocation = home::locationFreshness(d.nowEpoch,d.nowEpoch-8*60);
  d.location = "松戸市";
  d.condition = "晴れ時々曇り";
  d.weatherCode = 2;
  d.temperature = 14;
  d.weatherValid = true;
  d.observedAt = "13:30 モデル値　13:35 取得";
  d.weatherFeelsLike = 11;
  d.weatherHumidity = 58;
  d.weatherHumidityValid = true;
  d.weatherWindSpeed = 3.2f;
  d.weatherWindDirection = 0;
  d.weatherPressure = 1018;
  const auto nextHour=d.nowEpoch+19*60;
  d.hours = {{{"14時", 14, 0, true, 2, nextHour}, {"15時", 13, 10, true, 3, nextHour+3600},
              {"16時", 12, 10, true, 61, nextHour+2*3600}, {"17時", 11, 20, true, 0, nextHour+3*3600}}};
  d.forecast = {{{"今日", "晴れ", 14, 3, true, 1, "2026-12-20", 50, 6.2f},
                 {"月", "くもり", 12, 1, true, 3, "2026-12-21", 70},
                 {"火", "雨", 11, 2, true, 63, "2026-12-22", 30},
                 {"水", "弱い雪", 3, -4, true, 71, "2026-12-23", 10},
                 {"木", "雷雨", 15, 5, true, 95, "2026-12-24", 10}}};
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
  d.indoorSeriesCount = d.indoorSeries.size();
  d.indoorSeries = {20.f, 19.9f, 19.8f, 19.9f, 20.2f, 20.2f, 20.5f, 20.6f, 20.7f, 20.6f, 20.8f, 20.9f,
                    21.f, 21.2f, 21.2f, 21.5f, 21.5f, 21.6f, 21.8f, 22.f, 22.2f, 22.1f, 22.3f, 22.4f};
  for(size_t i=0;i<d.indoorTimes.size();++i)
    d.indoorTimes[i]=d.nowEpoch-60-int64_t(d.indoorTimes.size()-1-i)*900;
  d.indoorObserved = "13:40 観測";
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
