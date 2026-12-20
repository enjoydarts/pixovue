#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "Antialias.hpp"
#include "SmoothFontData.hpp"

namespace pixovue::aa {
struct TextMetrics {
  int advance = 0;
  bool complete = true;  // false when any scalar was replaced with '?' or skipped
};

// Native grayscale glyph masks from Noto Sans JP. The standard atlas contains
// 28px Japanese/Latin UI and 240px clock digits. Scaled rendering reuses a per-string scratch buffer.
class SmoothFont {
 public:
  static constexpr int kUiSize = 28;
  static constexpr int kClockSize = 240;

  static TextMetrics measure(std::string_view utf8, int size = kUiSize) {
    TextMetrics result;
    forEachCodepoint(utf8, [&](uint32_t cp) {
      const auto* glyph = find(size, cp);
      if (!glyph) {
        glyph = find(size, '?');
        result.complete = false;
      }
      if (glyph)
        result.advance += glyph->advance;
      else
        result.complete = false;
    });
    return result;
  }

  static TextMetrics measureScaled(std::string_view utf8, int px, int sourceSize) {
    TextMetrics result;
    if (px <= 0 || sourceSize <= 0) {
      result.complete = false;
      return result;
    }
    const float scale = float(px) / sourceSize;
    forEachCodepoint(utf8, [&](uint32_t cp) {
      const auto* glyph = find(sourceSize, cp);
      if (!glyph) {
        glyph = find(sourceSize, '?');
        result.complete = false;
      }
      if (glyph)
        result.advance += int(std::lround(glyph->advance * scale));
      else
        result.complete = false;
    });
    return result;
  }

  // baselineY is the font baseline. Unknown characters draw '?' and report
  // complete=false, allowing the caller to choose its existing IPA fallback.
  static TextMetrics drawText(PixelWriter& dst, int x, int baselineY, std::string_view utf8, int size,
                              Rgb color) {
    TextMetrics result;
    forEachCodepoint(utf8, [&](uint32_t cp) {
      const auto* glyph = find(size, cp);
      if (!glyph) {
        glyph = find(size, '?');
        result.complete = false;
      }
      if (!glyph) {
        result.complete = false;
        return;
      }
      drawGlyph(dst, x, baselineY, *glyph, color);
      x += glyph->advance;
      result.advance += glyph->advance;
    });
    return result;
  }

  static TextMetrics drawCentered(PixelWriter& dst, int centerX, int baselineY, std::string_view utf8,
                                  int size, Rgb color) {
    const auto metrics = measure(utf8, size);
    auto drawn = drawText(dst, centerX - metrics.advance / 2, baselineY, utf8, size, color);
    drawn.complete = drawn.complete && metrics.complete;
    return drawn;
  }

  // Bilinear coverage resampling keeps arbitrary intermediate sizes smooth.
  // px is target em-height; sourceSize must match an embedded native atlas size.
  static TextMetrics drawScaled(PixelWriter& dst, int x, int baselineY, std::string_view utf8, int px,
                                int sourceSize, Rgb color) {
    TextMetrics result;
    if (px <= 0 || sourceSize <= 0) {
      result.complete = false;
      return result;
    }
    const float scale = float(px) / sourceSize;
    std::vector<uint8_t> scratch;
    std::vector<Sample> samples;
    forEachCodepoint(utf8, [&](uint32_t cp) {
      const auto* glyph = find(sourceSize, cp);
      if (!glyph) {
        glyph = find(sourceSize, '?');
        result.complete = false;
      }
      if (!glyph) {
        result.complete = false;
        return;
      }
      drawGlyphScaled(dst, x, baselineY, *glyph, scale, color, scratch, samples);
      const int advance = int(std::lround(glyph->advance * scale));
      x += advance;
      result.advance += advance;
    });
    return result;
  }

 private:
  static const smooth_data::Glyph* find(int size, uint32_t cp) {
    size_t lo = 0, hi = sizeof(smooth_data::glyphs) / sizeof(smooth_data::glyphs[0]);
    while (lo < hi) {
      const size_t mid = lo + (hi - lo) / 2;
      const auto& g = smooth_data::glyphs[mid];
      if (g.size < size || (g.size == size && g.cp < cp))
        lo = mid + 1;
      else
        hi = mid;
    }
    if (lo < sizeof(smooth_data::glyphs) / sizeof(smooth_data::glyphs[0])) {
      const auto& g = smooth_data::glyphs[lo];
      if (g.size == size && g.cp == cp) return &g;
    }
    return nullptr;
  }

  template <typename F>
  static void forEachCodepoint(std::string_view text, F&& fn) {
    size_t i = 0;
    while (i < text.size()) {
      const uint8_t lead = static_cast<uint8_t>(text[i++]);
      uint32_t cp = 0xfffd;
      size_t tails = 0;
      if (lead < 0x80)
        cp = lead;
      else if ((lead & 0xe0) == 0xc0) {
        cp = lead & 0x1f;
        tails = 1;
      } else if ((lead & 0xf0) == 0xe0) {
        cp = lead & 0x0f;
        tails = 2;
      } else if ((lead & 0xf8) == 0xf0) {
        cp = lead & 0x07;
        tails = 3;
      }
      if (i + tails > text.size()) {
        fn(0xfffd);
        break;
      }
      bool valid = true;
      for (size_t j = 0; j < tails; ++j) {
        const uint8_t tail = static_cast<uint8_t>(text[i++]);
        if ((tail & 0xc0) != 0x80) {
          valid = false;
          continue;
        }
        cp = (cp << 6) | (tail & 0x3f);
      }
      if (!valid || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
      fn(cp);
    }
  }

  static void drawGlyph(PixelWriter& dst, int x, int baselineY, const smooth_data::Glyph& g, Rgb color) {
    const int left = x + g.left, top = baselineY + g.top;
    size_t cursor = g.offset;
    for (uint16_t row = 0; row < g.height; ++row) {
      int col = 0;
      while (col < g.width && cursor + 1 < g.offset + g.length) {
        const uint8_t run = smooth_data::pixels[cursor++];
        const uint8_t alpha = smooth_data::pixels[cursor++];
        const int end = col + run;
        if (alpha)
          for (; col < end; ++col) blend(dst, left + col, top + row, color, alpha);
        else
          col = end;
      }
    }
  }

  struct Sample {
    int low, high;
    unsigned fraction;
  };
  static Sample sampleFor(int position, float scale, int size) {
    const float coordinate = std::clamp((position + .5f) / scale - .5f, 0.f, float(size - 1));
    const int low = int(coordinate);
    return {low, std::min(low + 1, size - 1), unsigned(std::lround((coordinate - low) * 256.f))};
  }
  static void drawGlyphScaled(PixelWriter& dst, int x, int baselineY, const smooth_data::Glyph& g,
                              float scale, Rgb color, std::vector<uint8_t>& scratch,
                              std::vector<Sample>& samples) {
    scratch.resize(size_t(g.width) * g.height);
    size_t cursor = g.offset;
    for (uint16_t row = 0; row < g.height; ++row) {
      size_t col = 0;
      while (col < g.width && cursor + 1 < g.offset + g.length) {
        const uint8_t run = smooth_data::pixels[cursor++];
        const uint8_t alpha = smooth_data::pixels[cursor++];
        const size_t end = std::min<size_t>(g.width, col + run);
        std::fill(scratch.begin() + row * g.width + col, scratch.begin() + row * g.width + end, alpha);
        col = end;
      }
    }
    const int width = int(std::lround(g.width * scale));
    const int height = int(std::lround(g.height * scale));
    const int left = x + int(std::lround(g.left * scale));
    const int top = baselineY + int(std::lround(g.top * scale));
    samples.resize(width);
    for (int dx = 0; dx < width; ++dx) samples[dx] = sampleFor(dx, scale, g.width);
    for (int dy = 0; dy < height; ++dy) {
      const auto sy = sampleFor(dy, scale, g.height);
      const auto* row0 = scratch.data() + size_t(sy.low) * g.width;
      const auto* row1 = scratch.data() + size_t(sy.high) * g.width;
      for (int dx = 0; dx < width; ++dx) {
        const auto sx = samples[dx];
        const unsigned a = row0[sx.low] * (256 - sx.fraction) + row0[sx.high] * sx.fraction;
        const unsigned b = row1[sx.low] * (256 - sx.fraction) + row1[sx.high] * sx.fraction;
        const auto alpha = uint8_t((a * (256 - sy.fraction) + b * sy.fraction + 32768) >> 16);
        if (alpha) blend(dst, left + dx, top + dy, color, alpha);
      }
    }
  }
};
}  // namespace pixovue::aa
