#pragma once

#include "ObservatoryStyle.hpp"
#include "ObservatoryMoonTexture.hpp"

namespace pixovue::observatory::moon {
inline constexpr double synodicMonth = 29.53059;

inline void draw(Canvas& canvas, int left, int top, int diameter, double age, Color background) {
  // The age is displayed to a tenth of a day. Finer bins keep a cached disc
  // consistent even when the caller supplies additional decimal places.
  const auto ageBin = static_cast<unsigned>(std::lround(age * 1000));
  const uint64_t cacheKey = 0x4d4f000000000000ull |
      (uint64_t(background.r) << 32) | (uint64_t(background.g) << 24) |
      (uint64_t(background.b) << 16) | ageBin;
  if (canvas.restoreCachedRegion(cacheKey, left, top, diameter, diameter)) return;

  const double phase = (ageBin / 1000.0) * (6.283185307179586 / synodicMonth);
  const float sunX = std::sin(phase);
  const float sunZ = -std::cos(phase);
  constexpr int step = 2;
  const float normalScale = 2.f / diameter;
  const float coverageScale = diameter / (4.f * step);
  for (int y = 0; y < diameter; y += step) {
    if (y % 16 == 0) canvas.renderCheckpoint();
    const float ny = (y + step * .5f) * normalScale - 1.f;
    const int textureY = int((ny + 1) * (textureSide * .5f));
    for (int x = 0; x < diameter; x += step) {
      const float nx = (x + step * .5f) * normalScale - 1.f;
      const float depthSquared = 1.f - nx * nx - ny * ny;
      const float coverage = std::min(1.f, .5f + depthSquared * coverageScale);
      if (coverage <= 0) continue;
      const float nz = std::sqrt(std::max(0.f, depthSquared));
      const float sunlight = std::clamp(sunX * nx + sunZ * nz, 0.f, 1.f);
      const float shade = .16f + .84f * sunlight;
      const int textureX = int((nx + 1) * (textureSide * .5f));
      const Color sample = texturePalette[texturePixels[textureY * textureSide + textureX]];
      const auto channel = [shade, coverage](uint8_t texture, uint8_t bg) {
        return uint8_t(bg + (texture * shade - bg) * coverage + .5f);
      };
      canvas.rect(left + x, top + y, step, step,
                  {channel(sample.r, background.r), channel(sample.g, background.g),
                   channel(sample.b, background.b)});
    }
  }
  canvas.captureCachedRegion(cacheKey, left, top, diameter, diameter);
}
}
