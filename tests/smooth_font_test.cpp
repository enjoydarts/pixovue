#include <cassert>
#include <vector>
#include "../firmware/pixovue/SmoothFont.hpp"

using namespace pixovue::aa;
struct FontBuffer final : PixelWriter {
  int w, h;
  std::vector<Rgb> pixels;
  FontBuffer(int width, int height) : w(width), h(height), pixels(size_t(width * height)) {}
  int width() const override { return w; }
  int height() const override { return h; }
  Rgb read(int x, int y) const override { return pixels[size_t(y * w + x)]; }
  void write(int x, int y, Rgb c) override { pixels[size_t(y * w + x)] = c; }
};

int main() {
  FontBuffer b(800, 300);
  const auto jp = SmoothFont::measure("東京・天気", SmoothFont::kUiSize);
  assert(jp.complete && jp.advance > 0);
  const auto native = SmoothFont::drawText(b, 4, 45, "東京・天気 20%", SmoothFont::kUiSize, {255, 255, 255});
  assert(native.complete && native.advance > jp.advance);

  const auto scaledMetrics = SmoothFont::measureScaled("日本語", 42, SmoothFont::kUiSize);
  assert(scaledMetrics.complete && scaledMetrics.advance > jp.advance / 3);
  const auto scaled = SmoothFont::drawScaled(b, 8, 110, "日本語", 42, SmoothFont::kUiSize, {255, 210, 100});
  assert(scaled.complete && scaled.advance == scaledMetrics.advance);

  const auto clock = SmoothFont::measureScaled("12:34°%", 196, SmoothFont::kClockSize);
  assert(clock.complete && clock.advance > 0);
  assert(SmoothFont::drawScaled(b, 10, 280, "12:34°%", 196, SmoothFont::kClockSize, {180, 220, 255}).complete);

  const auto missing = SmoothFont::measure("🗻", SmoothFont::kUiSize);
  assert(!missing.complete && missing.advance > 0);  // '?' fallback is measurable
  const auto invalidSource = SmoothFont::measureScaled("A", 24, 99);
  assert(!invalidSource.complete);

  bool antialiased = false, opaque = false;
  for (const auto p : b.pixels) {
    antialiased |= p.r > 0 && p.r < 255;
    opaque |= p.r == 255;
  }
  assert(antialiased && opaque);
}
