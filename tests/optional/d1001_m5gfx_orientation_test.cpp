#include <cassert>
#include <cstdio>
#include "lgfx/v1/LGFX_Sprite.hpp"
#include "DisplayOrientation.hpp"

int main() {
  using namespace pixovue;
  constexpr uint32_t color[] = {0xff0000u, 0x00ff00u, 0x0000ffu, 0xffffffu};
  for (const auto depth : {lgfx::rgb565_nonswapped, lgfx::rgb888_nonswapped}) {
    const bool packed888 = depth == lgfx::rgb888_nonswapped;
    lgfx::LGFX_Sprite sprite;
    sprite.setColorDepth(depth);
    assert(sprite.createSprite(kPhysicalDisplayWidth, kPhysicalDisplayHeight));
    sprite.setSwapBytes(false);
    for (const auto orientation : kFixedOrientations) {
      const DisplayTransform t(orientation);
      sprite.setRotation(d1001SpriteRotation(orientation));
      assert(sprite.width() == t.width() && sprite.height() == t.height());
      sprite.fillScreen(uint32_t(0));
      const DisplayPoint points[] = {
          {0, 0}, {t.width() - 1, 0}, {0, t.height() - 1}, {t.width() - 1, t.height() - 1}};
      for (int i = 0; i < 4; ++i)
        sprite.drawPixel(points[i].x, points[i].y, color[i]);

      for (int i = 0; i < 4; ++i) {
        const auto index = t.pixelIndex(points[i]);
        const auto current = color[i];
        const auto replacement = color[3 - i];
        if (packed888) {
          auto* pixel = static_cast<uint8_t*>(sprite.getBuffer()) + index * 3;
          assert(pixel[0] == uint8_t(current));
          assert(pixel[1] == uint8_t(current >> 8));
          assert(pixel[2] == uint8_t(current >> 16));
          pixel[0] = replacement;
          pixel[1] = replacement >> 8;
          pixel[2] = replacement >> 16;
        } else {
          auto* pixel = static_cast<uint16_t*>(sprite.getBuffer()) + index;
          assert(*pixel == lgfx::color565(current >> 16, current >> 8, current));
          *pixel = lgfx::color565(replacement >> 16, replacement >> 8, replacement);
        }
        assert(sprite.readPixelValue(points[i].x, points[i].y) == (packed888 ? replacement :
               lgfx::color565(replacement >> 16, replacement >> 8, replacement)));
      }
    }
  }
  std::puts("Pinned M5GFX: four corner colors read and written in all orientations, RGB565 and RGB888");
}
