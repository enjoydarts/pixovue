#include <array>
#include <cassert>
#include <cmath>
#include "../firmware/pixovue/Antialias.hpp"

using namespace pixovue::aa;
struct Buffer final : PixelWriter {
  static constexpr int W = 180, H = 100;
  std::array<Rgb, W * H> pixels{};
  Buffer() { pixels.fill({0, 0, 0}); }
  int width() const override { return W; }
  int height() const override { return H; }
  Rgb read(int x, int y) const override { return pixels[size_t(y * W + x)]; }
  void write(int x, int y, Rgb c) override { pixels[size_t(y * W + x)] = c; }
};

int main() {
  Buffer b;
  blend(b, 2, 2, {255, 0, 0}, 128);
  assert(b.read(2, 2).r == 128 && b.read(2, 2).g == 0);
  blend(b, -1, 2, {255, 255, 255}, 255);  // clipped, no write
  assert(b.read(0, 2).r == 0);

  line(b, 10, 12, 65, 53, 5, {255, 255, 255});
  unsigned partial = 0, opaque = 0;
  for (int y = 0; y < b.height(); ++y) for (int x = 0; x < b.width(); ++x) {
    auto c = b.read(x, y);
    if (c.r && c.r < 255) ++partial;
    if (c.r == 255) ++opaque;
  }
  assert(partial > 0 && opaque > 0);

  Buffer c;
  circle(c, 50.5f, 50.5f, 20, {255, 255, 255});
  assert(c.read(50, 50).r == 255);
  assert(c.read(30, 50).r == c.read(70, 50).r);
  assert(c.read(50, 30).r == c.read(50, 70).r);

  Buffer clock;
  const float end1 = clockText(clock, 4, 10, 70, "12:34", {240, 200, 100});
  const float end2 = clockText(clock, 4, 10, 70, "12:34", {240, 200, 100});
  assert(end1 == end2 && end1 > 4);
  bool hasInk = false, hasEdge = false;
  for (int y = 0; y < clock.height(); ++y) for (int x = 0; x < clock.width(); ++x) {
    const auto p = clock.read(x, y);
    hasInk |= p.r != 0;
    hasEdge |= p.r > 0 && p.r < 240;
  }
  assert(hasInk && hasEdge);
}
