#pragma once

// Portable high precision color and gradient helpers. This header deliberately
// has no dependency on the LCD driver; packRgb565() is the final RGB565 stage.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pixovue::quality {

enum class RenderQuality { Auto, High, Balanced, Performance };
enum class Interpolation { SRgb, LinearRgb, OKLab };
enum class Dither { Off, Bayer4, Bayer8, BlueNoiseLike8 };
enum class GradientShape { Linear, Radial };

struct Settings {
  RenderQuality mode = RenderQuality::Auto;
  bool dithering = true;
  Dither dither = Dither::Bayer8;
  Interpolation interpolation = Interpolation::OKLab;
};

struct ColorF {
  float r = 0, g = 0, b = 0, a = 1;
};
struct Stop {
  float position = 0;
  ColorF color{};
};

inline float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }
inline float srgbToLinear(float v) {
  v = clamp01(v);
  return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
inline float linearToSrgb(float v) {
  v = clamp01(v);
  return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}
inline ColorF toLinear(ColorF c) { return {srgbToLinear(c.r), srgbToLinear(c.g), srgbToLinear(c.b), c.a}; }
inline ColorF fromLinear(ColorF c) { return {linearToSrgb(c.r), linearToSrgb(c.g), linearToSrgb(c.b), c.a}; }

struct Lab {
  float L, a, b;
};
inline Lab linearToOklab(ColorF c) {
  const float l = 0.4122214708f * c.r + 0.5363325363f * c.g + 0.0514459929f * c.b;
  const float m = 0.2119034982f * c.r + 0.6806995451f * c.g + 0.1073969566f * c.b;
  const float s = 0.0883024619f * c.r + 0.2817188376f * c.g + 0.6299787005f * c.b;
  const float l_ = std::cbrt(l), m_ = std::cbrt(m), s_ = std::cbrt(s);
  return {0.2104542553f * l_ + 0.7936177850f * m_ - 0.0040720468f * s_,
          1.9779984951f * l_ - 2.4285922050f * m_ + 0.4505937099f * s_,
          0.0259040371f * l_ + 0.7827717662f * m_ - 0.8086757660f * s_};
}
inline ColorF oklabToLinear(Lab c) {
  const float l_ = c.L + 0.3963377774f * c.a + 0.2158037573f * c.b;
  const float m_ = c.L - 0.1055613458f * c.a - 0.0638541728f * c.b;
  const float s_ = c.L - 0.0894841775f * c.a - 1.2914855480f * c.b;
  const float l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
  return {4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s,
          -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s,
          -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s, 1};
}

inline ColorF interpolate(ColorF a, ColorF b, float t, Interpolation space) {
  t = clamp01(t);
  if (space == Interpolation::SRgb)
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
  ColorF al = toLinear(a), bl = toLinear(b), out;
  if (space == Interpolation::LinearRgb) {
    out = {al.r + (bl.r - al.r) * t, al.g + (bl.g - al.g) * t, al.b + (bl.b - al.b) * t,
           a.a + (b.a - a.a) * t};
    out.r = linearToSrgb(out.r);
    out.g = linearToSrgb(out.g);
    out.b = linearToSrgb(out.b);
  } else {
    Lab x = linearToOklab(al), y = linearToOklab(bl);
    out = oklabToLinear({x.L + (y.L - x.L) * t, x.a + (y.a - x.a) * t, x.b + (y.b - x.b) * t});
    out.a = a.a + (b.a - a.a) * t;
    out.r = linearToSrgb(out.r);
    out.g = linearToSrgb(out.g);
    out.b = linearToSrgb(out.b);
  }
  out.r = clamp01(out.r);
  out.g = clamp01(out.g);
  out.b = clamp01(out.b);
  out.a = clamp01(out.a);
  return out;
}

inline ColorF sampleStops(const std::vector<Stop>& stops, float t,
                          Interpolation space = Interpolation::OKLab) {
  if (stops.empty()) return {};
  if (t <= stops.front().position) return stops.front().color;
  for (size_t i = 1; i < stops.size(); ++i) {
    if (t <= stops[i].position) {
      const float span = stops[i].position - stops[i - 1].position;
      return interpolate(stops[i - 1].color, stops[i].color,
                         span > 0 ? (t - stops[i - 1].position) / span : 1, space);
    }
  }
  return stops.back().color;
}
inline ColorF sampleLinear(const std::vector<Stop>& stops, float x, float y, float x0, float y0, float x1,
                           float y1, Interpolation space = Interpolation::OKLab) {
  const float dx = x1 - x0, dy = y1 - y0, denom = dx * dx + dy * dy;
  return sampleStops(stops, denom > 0 ? ((x - x0) * dx + (y - y0) * dy) / denom : 0, space);
}
inline ColorF sampleRadial(const std::vector<Stop>& stops, float x, float y, float cx, float cy, float radius,
                           Interpolation space = Interpolation::OKLab) {
  return sampleStops(stops, radius > 0 ? std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) / radius : 0,
                     space);
}

// Precompute a gradient once, then use inexpensive table lookups per pixel.
// 1024 entries use 16 KiB; construction is where OKLab/pow/cbrt work happens.
class GradientLut {
 public:
  explicit GradientLut(const std::vector<Stop>& stops, Interpolation space = Interpolation::OKLab,
                       size_t entries = 1024)
      : colors_(std::max<size_t>(2, entries)) {
    if (stops.empty()) return;
    std::vector<ColorF> linear;
    std::vector<Lab> lab;
    if (space != Interpolation::SRgb) {
      for (const auto& stop : stops) {
        auto c = toLinear(stop.color);
        linear.push_back(c);
        if (space == Interpolation::OKLab) lab.push_back(linearToOklab(c));
      }
    }
    size_t segment = 1;
    for (size_t i = 0; i < colors_.size(); ++i) {
      const float t = float(i) / float(colors_.size() - 1);
      if (t <= stops.front().position) {
        colors_[i] = stops.front().color;
        continue;
      }
      while (segment < stops.size() && t > stops[segment].position) ++segment;
      if (segment >= stops.size()) {
        colors_[i] = stops.back().color;
        continue;
      }
      const size_t previous = segment - 1;
      const float distance = stops[segment].position - stops[previous].position;
      const float f = distance > 0 ? (t - stops[previous].position) / distance : 1;
      if (space == Interpolation::SRgb) {
        colors_[i] = interpolate(stops[previous].color, stops[segment].color, f, space);
        continue;
      }
      ColorF c;
      if (space == Interpolation::LinearRgb) {
        const auto a = linear[previous], b = linear[segment];
        c = {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, 1};
      } else {
        const auto a = lab[previous], b = lab[segment];
        c = oklabToLinear({a.L + (b.L - a.L) * f, a.a + (b.a - a.a) * f, a.b + (b.b - a.b) * f});
      }
      c = fromLinear(c);
      c.a = stops[previous].color.a + (stops[segment].color.a - stops[previous].color.a) * f;
      colors_[i] = c;
    }
  }
  ColorF sample(float t) const {
    t = clamp01(t);
    const float index = t * float(colors_.size() - 1);
    const size_t lo = size_t(index), hi = std::min(lo + 1, colors_.size() - 1);
    return interpolate(colors_[lo], colors_[hi], index - float(lo), Interpolation::SRgb);
  }
  ColorF sampleRadial(float x, float y, float cx, float cy, float radius) const {
    return sample(radius > 0 ? std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) / radius : 0);
  }
  size_t size() const { return colors_.size(); }

 private:
  std::vector<ColorF> colors_;
};

inline ColorF blendOver(ColorF fg, ColorF bg) {
  const float a = clamp01(fg.a), outA = a + clamp01(bg.a) * (1 - a);
  if (outA <= 0) return {0, 0, 0, 0};
  return {(fg.r * a + bg.r * bg.a * (1 - a)) / outA, (fg.g * a + bg.g * bg.a * (1 - a)) / outA,
          (fg.b * a + bg.b * bg.a * (1 - a)) / outA, outA};
}

inline int bayerValue(int x, int y, int n) {
  // Recursive Bayer rank matrix, returned in [0, n*n-1].
  static constexpr int b4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  if (n == 4) return b4[y & 3][x & 3];
  static constexpr int b8[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26},
                                   {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
                                   {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
                                   {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};
  return b8[y & 7][x & 7];
}
inline const std::array<uint8_t, 64>& blueNoiseLikeRanks() {
  // Deterministic toroidal farthest-point rank permutation. Each new rank is
  // placed at the point farthest from all earlier ranks, yielding a dispersed
  // threshold tile with blue-noise-like spatial structure (not optimized or
  // spectrally verified blue noise).
  static const std::array<uint8_t, 64> ranks = [] {
    std::array<uint8_t, 64> out{};
    std::array<bool, 64> chosen{};
    std::array<int, 64> nearest{};
    nearest.fill(1000);
    int pick = 0;
    for (int rank = 0; rank < 64; ++rank) {
      out[size_t(pick)] = uint8_t(rank);
      chosen[size_t(pick)] = true;
      const int px = pick & 7, py = pick >> 3;
      for (int i = 0; i < 64; ++i) {
        const int dx0 = std::abs((i & 7) - px), dy0 = std::abs((i >> 3) - py);
        const int dx = std::min(dx0, 8 - dx0), dy = std::min(dy0, 8 - dy0);
        nearest[size_t(i)] = std::min(nearest[size_t(i)], dx * dx + dy * dy);
      }
      int best = -1;
      for (int i = 0; i < 64; ++i)
        if (!chosen[size_t(i)] && (best < 0 || nearest[size_t(i)] > nearest[size_t(best)])) best = i;
      pick = best;
    }
    return out;
  }();
  return ranks;
}
inline uint16_t packRgb565(ColorF c, int x, int y, const Settings& settings = {}) {
  const int maxR = 31, maxG = 63, maxB = 31;
  float rr = clamp01(c.r) * maxR, gg = clamp01(c.g) * maxG, bb = clamp01(c.b) * maxB;
  if (settings.dithering && settings.dither != Dither::Off) {
    const int rank = settings.dither == Dither::Bayer4 ? bayerValue(x, y, 4)
                     : settings.dither == Dither::Bayer8
                         ? bayerValue(x, y, 8)
                         : int(blueNoiseLikeRanks()[size_t((y & 7) * 8 + (x & 7))]);
    const int n = settings.dither == Dither::Bayer4 ? 16 : 64;
    const float centered = (float(rank) + 0.5f) / float(n) - 0.5f;
    rr += centered;
    gg += centered;
    bb += centered;
  }
  return uint16_t(std::clamp(int(std::lround(rr)), 0, maxR) << 11 |
                  std::clamp(int(std::lround(gg)), 0, maxG) << 5 | std::clamp(int(std::lround(bb)), 0, maxB));
}

}  // namespace pixovue::quality
