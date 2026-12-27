#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

#include "SmoothFont.hpp"

using namespace pixovue::aa;

struct FontBuffer final : PixelWriter {
  int w, h;
  std::vector<Rgb> pixels;
  FontBuffer(int width, int height) : w(width), h(height), pixels(size_t(width * height), {0, 0, 0}) {}
  int width() const override { return w; }
  int height() const override { return h; }
  Rgb read(int x, int y) const override { return pixels[size_t(y * w + x)]; }
  void write(int x, int y, Rgb c) override { pixels[size_t(y * w + x)] = c; }
  void clear(int x, int y, int width, int height) {
    for (int row = y; row < y + height; ++row)
      for (int col = x; col < x + width; ++col) write(col, row, {0, 0, 0});
  }
};

struct Fnv64 {
  uint64_t value = 14695981039346656037ull;
  void byte(uint8_t b) { value = (value ^ b) * 1099511628211ull; }
  void u16(uint16_t x) {
    byte(uint8_t(x));
    byte(uint8_t(x >> 8));
  }
  void u32(uint32_t x) {
    for (int i = 0; i < 4; ++i) byte(uint8_t(x >> (8 * i)));
  }
  void i16(int16_t x) { u16(uint16_t(x)); }
};

static std::string encodeUtf8(uint32_t cp) {
  std::string result;
  if (cp < 0x80) {
    result.push_back(char(cp));
  } else if (cp < 0x800) {
    result.push_back(char(0xc0 | (cp >> 6)));
    result.push_back(char(0x80 | (cp & 0x3f)));
  } else {
    result.push_back(char(0xe0 | (cp >> 12)));
    result.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
    result.push_back(char(0x80 | (cp & 0x3f)));
  }
  return result;
}

static void hashMetadata(Fnv64& hash, const smooth_data::Glyph& g) {
  hash.u16(g.size);
  hash.u32(g.cp);
  hash.u16(g.width);
  hash.u16(g.height);
  hash.i16(g.left);
  hash.i16(g.top);
  hash.u16(g.advance);
}

static void hashMask(Fnv64& hash, const FontBuffer& buffer, int x, int y, int w, int h) {
  for (int row = 0; row < h; ++row)
    for (int col = 0; col < w; ++col) hash.byte(buffer.read(x + col, y + row).r);
}

int main() {
  constexpr int kGlyphX = 100, kBaseline = 300;
  FontBuffer native(512, 512), scaled(512, 512);
  Fnv64 nativeHash, scaledHash;
  size_t count = 0;

  for (const auto& glyph : smooth_data::glyphs) {
    ++count;
    hashMetadata(nativeHash, glyph);
    hashMetadata(scaledHash, glyph);

    const int left = kGlyphX + glyph.left;
    const int top = kBaseline + glyph.top;
    native.clear(left, top, glyph.width, glyph.height);
    scaled.clear(left, top, glyph.width, glyph.height);

    const auto text = encodeUtf8(glyph.cp);
    const auto drawn = SmoothFont::drawText(native, kGlyphX, kBaseline, text, glyph.size, {255, 255, 255});
    const auto resized = SmoothFont::drawScaled(scaled, kGlyphX, kBaseline, text, glyph.size, glyph.size,
                                                 {255, 255, 255});
    assert(drawn.complete && drawn.advance == glyph.advance);
    assert(resized.complete && resized.advance == glyph.advance);
    hashMask(nativeHash, native, left, top, glyph.width, glyph.height);
    hashMask(scaledHash, scaled, left, top, glyph.width, glyph.height);
  }

  // Baseline ad0fa9a. The checks cover bearings, advance and every alpha
  // sample, deliberately excluding storage offsets and encoded byte lengths.
  assert(count == 3697);
  assert(nativeHash.value == 0x3acb486f4c15feb3ull);
  assert(scaledHash.value == 0x3acb486f4c15feb3ull);

  FontBuffer b(800, 300);
  const auto jp = SmoothFont::measure("東京・天気", SmoothFont::kUiSize);
  assert(jp.complete && jp.advance > 0);
  const auto nativeText = SmoothFont::drawText(b, 4, 45, "東京・天気 20%", SmoothFont::kUiSize, {255, 255, 255});
  assert(nativeText.complete && nativeText.advance > jp.advance);

  const auto scaledMetrics = SmoothFont::measureScaled("日本語", 42, SmoothFont::kUiSize);
  assert(scaledMetrics.complete && scaledMetrics.advance > jp.advance / 3);
  const auto scaledText = SmoothFont::drawScaled(b, 8, 110, "日本語", 42, SmoothFont::kUiSize, {255, 210, 100});
  assert(scaledText.complete && scaledText.advance == scaledMetrics.advance);

  const auto clock = SmoothFont::measureScaled("12:34°%", 196, SmoothFont::kClockSize);
  assert(clock.complete && clock.advance > 0);
  assert(SmoothFont::drawScaled(b, 10, 280, "12:34°%", 196, SmoothFont::kClockSize,
                                {180, 220, 255}).complete);

  const auto missing = SmoothFont::measure("🗻", SmoothFont::kUiSize);
  assert(!missing.complete && missing.advance > 0);
  const auto invalidSource = SmoothFont::measureScaled("A", 24, 99);
  assert(!invalidSource.complete);

  bool antialiased = false, opaque = false;
  for (const auto p : b.pixels) {
    antialiased |= p.r > 0 && p.r < 255;
    opaque |= p.r == 255;
  }
  assert(antialiased && opaque);
}
