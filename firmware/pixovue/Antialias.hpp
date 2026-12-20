#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

// Small, allocation-free antialiasing primitives for render targets that can
// read and write an RGB pixel. Analytic edge coverage stays stable between frames.
namespace pixovue::aa {
struct Rgb {
  uint8_t r = 0, g = 0, b = 0;
};

class PixelWriter {
 public:
  virtual ~PixelWriter() = default;
  virtual int width() const = 0;
  virtual int height() const = 0;
  virtual Rgb read(int x, int y) const = 0;
  virtual void write(int x, int y, Rgb color) = 0;
  virtual void span(int x, int y, int count, Rgb color) {
    for (int i = 0; i < count; ++i) write(x + i, y, color);
  }
};

inline void blend(PixelWriter& dst, int x, int y, Rgb color, uint8_t coverage) {
  if (!coverage || x < 0 || y < 0 || x >= dst.width() || y >= dst.height()) return;
  if (coverage == 255) {
    dst.write(x, y, color);
    return;
  }
  const Rgb under = dst.read(x, y);
  const unsigned a = coverage, inv = 255 - a;
  dst.write(x, y,
            {uint8_t((unsigned(color.r) * a + unsigned(under.r) * inv + 127) / 255),
             uint8_t((unsigned(color.g) * a + unsigned(under.g) * inv + 127) / 255),
             uint8_t((unsigned(color.b) * a + unsigned(under.b) * inv + 127) / 255)});
}

// Blend one pixel at the analytic signed-distance boundary. Fast interior paths
// write opaque pixels directly, with no background read or library-specific blend.
inline uint8_t edgeCoverage(float distance, float radius) {
  return uint8_t(std::lround(std::clamp(radius + .5f - distance, 0.f, 1.f) * 255.f));
}
inline void line(PixelWriter& dst, float x0, float y0, float x1, float y1, float thickness, Rgb color,
                 bool smooth = true) {
  if (!(thickness > 0) || !std::isfinite(thickness)) return;
  const float radius = thickness * .5f, outer = radius + (smooth ? .5f : 0.f),
              inner = std::max(0.f, radius - (smooth ? .5f : 0.f));
  const float dx = x1 - x0, dy = y1 - y0, d2 = dx * dx + dy * dy, inv = d2 > 0 ? 1.f / d2 : 0;
  const int top = std::max(0, int(std::floor(std::min(y0, y1) - outer))),
            bottom = std::min(dst.height() - 1, int(std::ceil(std::max(y0, y1) + outer)));
  for (int y = top; y <= bottom; ++y) {
    float l = std::min(x0, x1) - outer, r = std::max(x0, x1) + outer;
    if (std::abs(dy) > 1e-5f) {
      const float ta = std::clamp((y + .5f - outer - y0) / dy, 0.f, 1.f),
                  tb = std::clamp((y + .5f + outer - y0) / dy, 0.f, 1.f);
      l = std::min(x0 + ta * dx, x0 + tb * dx) - outer;
      r = std::max(x0 + ta * dx, x0 + tb * dx) + outer;
    }
    for (int x = std::max(0, int(std::floor(l))); x <= std::min(dst.width() - 1, int(std::ceil(r))); ++x) {
      const float a = x + .5f - x0, b = y + .5f - y0, t = std::clamp((a * dx + b * dy) * inv, 0.f, 1.f);
      const float ex = a - t * dx, ey = b - t * dy, dist = ex * ex + ey * ey;
      if (dist <= inner * inner)
        dst.write(x, y, color);
      else if (smooth && dist < outer * outer)
        blend(dst, x, y, color, edgeCoverage(std::sqrt(dist), radius));
    }
  }
}
inline void circle(PixelWriter& dst, float cx, float cy, float radius, Rgb color) {
  if (!(radius > 0) || !std::isfinite(radius)) return;
  const float outer = radius + .5f, inner = std::max(0.f, radius - .5f);
  for (int y = std::max(0, int(std::floor(cy - outer)));
       y <= std::min(dst.height() - 1, int(std::ceil(cy + outer))); ++y) {
    const float dy = y + .5f - cy, dy2 = dy * dy;
    if (dy2 >= outer * outer) continue;
    const float extent = std::sqrt(outer * outer - dy2);
    const int left = std::max(0, int(std::floor(cx - extent - .5f))),
              right = std::min(dst.width() - 1, int(std::ceil(cx + extent - .5f)));
    int solidLeft = right + 1, solidRight = left - 1;
    if (dy2 < inner * inner) {
      const float solid = std::sqrt(inner * inner - dy2);
      solidLeft = std::max(left, int(std::ceil(cx - solid - .5f)));
      solidRight = std::min(right, int(std::floor(cx + solid - .5f)));
      if (solidRight >= solidLeft) dst.span(solidLeft, y, solidRight - solidLeft + 1, color);
    }
    auto edge = [&](int x) {
      const float dx = x + .5f - cx;
      blend(dst, x, y, color, edgeCoverage(std::sqrt(dx * dx + dy2), radius));
    };
    if (solidRight < solidLeft) {
      for (int x = left; x <= right; ++x) edge(x);
    } else {
      for (int x = left; x < solidLeft; ++x) edge(x);
      for (int x = solidRight + 1; x <= right; ++x) edge(x);
    }
  }
}

// Vector clock face for ASCII digits and colon. height is the glyph height;
// glyphs use rounded segment caps and no bitmap scaling. Unsupported bytes are skipped.
inline float clockText(PixelWriter& dst, float x, float y, float height, std::string_view text, Rgb color) {
  if (!(height > 0)) return x;
  constexpr std::array<std::array<float, 4>, 7> seg{{{{.12f, .08f, .88f, .08f}},
                                                     {{.91f, .12f, .91f, .46f}},
                                                     {{.91f, .54f, .91f, .88f}},
                                                     {{.12f, .92f, .88f, .92f}},
                                                     {{.09f, .54f, .09f, .88f}},
                                                     {{.09f, .12f, .09f, .46f}},
                                                     {{.12f, .50f, .88f, .50f}}}};
  constexpr std::array<uint8_t, 10> mask{{0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}};
  const float advance = height * .68f, sw = height * .085f;
  for (char ch : text) {
    if (ch >= '0' && ch <= '9') {
      const auto bits = mask[size_t(ch - '0')];
      for (size_t i = 0; i < seg.size(); ++i)
        if (bits & (1u << i)) {
          const auto& s = seg[i];
          line(dst, x + s[0] * height, y + s[1] * height, x + s[2] * height, y + s[3] * height, sw, color);
        }
      x += advance;
    } else if (ch == ':') {
      circle(dst, x + height * .34f, y + height * .34f, sw * .54f, color);
      circle(dst, x + height * .34f, y + height * .66f, sw * .54f, color);
      x += height * .46f;
    } else if (ch == ' ')
      x += height * .30f;
  }
  return x;
}
}  // namespace pixovue::aa
