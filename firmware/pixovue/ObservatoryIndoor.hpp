#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include "ObservatoryStyle.hpp"

namespace pixovue::observatory {

namespace indoor_detail {

struct Sample {
  int64_t at = 0;
  float value = 0;
};

inline std::string timeText(int64_t epoch) {
  return epoch > 0 ? classic::timeLabel(epoch) : std::string("--:--");
}

inline std::string number(float value, int decimals = 1) {
  return std::isfinite(value) ? pixovue::number(value, decimals) : std::string("--");
}

inline void arc(Canvas& c, Point center, int radius, float start, float sweep,
                Color color, int thickness) {
  if (sweep <= 0) return;
  const int segments = std::max(1, static_cast<int>(std::ceil(sweep / 3.f)));
  Point previous = polar(center, static_cast<float>(radius), start);
  for (int i = 1; i <= segments; ++i) {
    const float angle = start + sweep * static_cast<float>(i) / segments;
    const Point next = polar(center, static_cast<float>(radius), angle);
    c.line(previous, next, color, thickness);
    previous = next;
  }
}

inline void gauge(Canvas& c, const Palette& p, Point center, int radius,
                  std::string_view title, std::string_view value,
                  std::string_view unit, bool valid, float amount,
                  Color progress, int valueSize, int titleSize, int unitSize) {
  dial(c, p, center, radius);
  if (valid)
    arc(c, center, radius - 26, 0, 360 * std::clamp(amount, 0.f, 1.f), progress, 5);

  label(c, center.x - radius + 22, center.y - 37, 2 * radius - 44,
        title, titleSize, p.muted, true);
  const int width = 2 * (radius - 38);
  const auto metrics = aa::SmoothFont::measureScaled(value, valueSize, aa::SmoothFont::kClockSize);
  const int size = metrics.advance > width ? valueSize * width / metrics.advance : valueSize;
  c.gaugeNumber(center.x, center.y + 36, size, value, valid ? p.ink : p.muted);
  label(c, center.x - radius + 35, center.y + 99,
        2 * radius - 70, unit, unitSize, p.muted, true);
}

inline void chart(Canvas& c, const Palette& p, const Data& d,
                  int x, int top, int right, int bottom, int labelPx,
                  int valuePx, int noteY) {
  const int64_t end = d.nowEpoch;
  const int64_t start = end - 6 * 3600;
  std::array<Sample, 24> samples{};
  size_t count = 0;
  const size_t slots = std::min(d.indoorSeriesCount, d.indoorSeries.size());
  for (size_t i = 0; i < slots; ++i) {
    const float value = d.indoorSeries[i];
    const int64_t at = d.indoorTimes[i];
    if (!std::isfinite(value) || at <= 0 || at < start || at > end) continue;
    samples[count++] = {at, value};
  }

  label(c, x, top, right - x, "過去6時間　・　温度 / °C", labelPx, p.muted);
  if (!count) {
    label(c, x, noteY, right - x, "室温の時系列未取得", labelPx, p.muted);
    return;
  }

  float low = samples[0].value, high = samples[0].value;
  for (size_t i = 1; i < count; ++i) {
    low = std::min(low, samples[i].value);
    high = std::max(high, samples[i].value);
  }
  if (count > 1)
    label(c, x, noteY, right - x, "最低 " + number(low) + "°C　最高 " + number(high) + "°C",
          20, p.muted);
  if (high - low < 1.f) {
    const float mid = (low + high) * .5f;
    low = mid - .5f;
    high = mid + .5f;
  } else {
    const float pad = (high - low) * .10f;
    low -= pad;
    high += pad;
  }

  const int plotLeft = x + (right - x) / 12;
  const int plotRight = right - 12;
  const int plotTop = top + 22;
  const int plotBottom = bottom - 36;
  const auto yAt = [&](float value) {
    return plotBottom - static_cast<int>(std::lround((value - low) / (high - low) * (plotBottom - plotTop)));
  };
  for (int i = 0; i <= 2; ++i) {
    const float value = low + (high - low) * i / 2.f;
    const int y = yAt(value);
    c.line({plotLeft, y}, {plotRight, y}, p.rule, 1);
    label(c, x, y + 6, plotLeft - x - 10, number(value, 1), valuePx, p.faint, false, true);
  }

  Point previous{};
  int64_t previousAt = 0;
  Point latestPoint{};
  for (size_t i = 0; i < count; ++i) {
    const auto& sample = samples[i];
    const int px = plotLeft + int((sample.at - start) * (plotRight - plotLeft) / (end - start));
    const Point point{std::clamp(px, plotLeft, plotRight), yAt(sample.value)};
    if (previousAt > 0 && sample.at > previousAt) {
      const int64_t gap = sample.at - previousAt;
      if (gap <= 15 * 60) c.line(previous, point, p.secondary, 3);
      else if (gap <= 60 * 60) dashed(c, previous, point, p.secondary, 2);
    }
    c.circle(point, 4, p.secondary);
    previous = point;
    latestPoint = point;
    previousAt = sample.at;
  }

  const int labelY = bottom - 3;
  const std::array<int64_t, 3> ticks{start, start + 3 * 3600, end};
  for (size_t i = 0; i < ticks.size(); ++i) {
    const int tx = plotLeft + i * (plotRight - plotLeft) / 2;
    const auto text = timeText(ticks[i]);
    label(c, tx - (i == 2 ? 90 : 45), labelY, 90, text, valuePx, p.faint, i != 2, i == 2);
  }
  const auto& latest = samples[count - 1];
  const int latestLabelX = latestPoint.x < plotRight - 100 ? latestPoint.x + 8 : latestPoint.x - 82;
  label(c, std::max(plotLeft, latestLabelX), latestPoint.y - 8, 78,
        number(latest.value, 1), valuePx, p.ink, false, latestPoint.x >= plotRight - 100);

  if (count == 1) label(c, x, noteY, right - x, "履歴を蓄積中", labelPx, p.muted);
  else {
    bool dashedGap = false, missingGap = false;
    for (size_t i = 1; i < count; ++i) {
      const int64_t gap = samples[i].at - samples[i - 1].at;
      if (gap > 15 * 60 && gap <= 60 * 60) dashedGap = true;
      if (gap > 60 * 60) missingGap = true;
    }
    const std::string note = missingGap ? (dashedGap ? "破線は未観測区間　・　欠測あり" : "欠測あり") :
                             dashedGap ? "破線は未観測区間" : "";
    if (!note.empty()) label(c, x, noteY + 34, right - x, note, 20, p.warn);
  }
}

} // namespace indoor_detail

inline void indoor(Canvas& c, const Data& d, bool portrait, bool banner) {
  const auto p = palette(d);
  const bool temperature = d.indoorValid && std::isfinite(d.indoorTemperature);
  const bool humidity = d.humidityValid && std::isfinite(d.humidity) && d.humidity >= 0 && d.humidity <= 100;
  const bool comparison = temperature && !d.indoorStale &&
                          d.indoorComparison == home::ComparisonStatus::Ready && !d.weatherLocation.expired && !d.weatherStale &&
                          std::isfinite(d.indoorOutdoorDelta) && d.weatherValid &&
                          std::isfinite(d.temperature);
  const Color tempColor = d.indoorStale ? p.warn : p.accent;
  const std::string subtitle = std::string("室内センサー　・　") +
      (d.indoorObserved.empty() ? "観測時刻未確認" : d.indoorObserved);
  header(c, p, portrait, "室内環境", subtitle, d.indoorStale);

  const int radius = portrait ? 143 : 138;
  const Point tempCenter = portrait ? Point{218, 340} : Point{208, 327};
  const Point humidityCenter = portrait ? Point{582, 340} : Point{510, 327};
  indoor_detail::gauge(c, p, tempCenter, radius, "温度",
      temperature ? indoor_detail::number(d.indoorTemperature) : "--",
      "°C", temperature, (d.indoorTemperature + 10.f) / 50.f, tempColor, 80, 23, 28);
  indoor_detail::gauge(c, p, humidityCenter, radius, "湿度",
      humidity ? indoor_detail::number(d.humidity, 0) : "--",
      "%", humidity, d.humidity / 100.f, p.secondary, 80, 23, 28);

  const int column = portrait ? 400 : 328;
  const int heading = portrait ? 555 : 554;
  const int baseline = portrait ? 606 : 604;
  const Color color = comparison ? p.ink : p.faint;
  label(c, 48, heading, column - 60, "外気温", 25, p.muted);
  label(c, 48, baseline, column - 60, comparison ? temperatureText(d.temperature) + "°C" : "--", 42, color);
  label(c, column, heading, 340, "室内外差", 25, p.muted);
  if (comparison) {
    const float delta = std::round(d.indoorOutdoorDelta * 10) / 10;
    label(c, column, baseline, 340, delta == 0 ? "0.0°C" : pixovue::number(delta, 1, true) + "°C", 42, color);
  } else {
    label(c, column, baseline, 340, temperature ? home::comparisonMessage(d.indoorComparison) : "室温未取得",
          22, color);
  }
  if (portrait) indoor_detail::chart(c, p, d, 48, 711, 752, 1090, 24, 17, 1148);
  else indoor_detail::chart(c, p, d, 704, 202, 1210, 608, 23, 16, 650);

  const std::string footerText = comparison ?
      "Vistink　・　外気は Open-Meteo モデル値　・　外気は整数のため推定差" : "Vistink";
  footer(c, p, portrait, banner, footerText);
}

} // namespace pixovue::observatory
