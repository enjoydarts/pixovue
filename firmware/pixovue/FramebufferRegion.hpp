#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace pixovue {

namespace framebuffer_region_detail {

inline bool validRegion(int width, int height, int bytesPerPixel, int x, int y,
                        int w, int h, std::size_t capacity,
                        std::size_t& required) {
  if (width <= 0 || height <= 0 || (bytesPerPixel != 2 && bytesPerPixel != 3) ||
      x < 0 || y < 0 || w <= 0 || h <= 0 || x > width || y > height ||
      w > width - x || h > height - y) {
    return false;
  }

  const std::size_t max = std::numeric_limits<std::size_t>::max();
  const std::size_t sw = static_cast<std::size_t>(w);
  const std::size_t sh = static_cast<std::size_t>(h);
  const std::size_t bpp = static_cast<std::size_t>(bytesPerPixel);
  if (sw > max / sh || sw * sh > max / bpp) return false;
  required = sw * sh * bpp;
  return capacity >= required;
}

}  // namespace framebuffer_region_detail

// The framebuffer stores each logical x column as a contiguous physical row.
inline bool captureFramebufferRegion(const std::uint8_t* framebuffer, int width,
                                     int height, int bytesPerPixel, int x, int y,
                                     int w, int h, std::uint8_t* saved,
                                     std::size_t capacity) {
  std::size_t required = 0;
  if (!framebuffer || !saved ||
      !framebuffer_region_detail::validRegion(width, height, bytesPerPixel, x, y,
                                               w, h, capacity, required)) {
    return false;
  }

  const std::size_t rowBytes = static_cast<std::size_t>(h) * bytesPerPixel;
  const std::size_t firstPhysicalRow = static_cast<std::size_t>(width - x - w);
  for (int row = 0; row < w; ++row) {
    const std::size_t source =
        ((firstPhysicalRow + static_cast<std::size_t>(row)) * height + y) *
        bytesPerPixel;
    std::memcpy(saved + static_cast<std::size_t>(row) * rowBytes,
                framebuffer + source, rowBytes);
  }
  return true;
}

inline bool restoreFramebufferRegion(std::uint8_t* framebuffer, int width,
                                     int height, int bytesPerPixel, int x, int y,
                                     int w, int h, const std::uint8_t* saved,
                                     std::size_t capacity) {
  std::size_t required = 0;
  if (!framebuffer || !saved ||
      !framebuffer_region_detail::validRegion(width, height, bytesPerPixel, x, y,
                                               w, h, capacity, required)) {
    return false;
  }

  const std::size_t rowBytes = static_cast<std::size_t>(h) * bytesPerPixel;
  const std::size_t firstPhysicalRow = static_cast<std::size_t>(width - x - w);
  for (int row = 0; row < w; ++row) {
    const std::size_t target =
        ((firstPhysicalRow + static_cast<std::size_t>(row)) * height + y) *
        bytesPerPixel;
    std::memcpy(framebuffer + target,
                saved + static_cast<std::size_t>(row) * rowBytes, rowBytes);
  }
  return true;
}

inline bool copyFramebufferRegion(std::uint8_t* target, const std::uint8_t* source,
                                  int width, int height, int bytesPerPixel,
                                  int x, int y, int w, int h) {
  std::size_t required=0;
  if(!target||!source||!framebuffer_region_detail::validRegion(width,height,bytesPerPixel,
      x,y,w,h,std::numeric_limits<std::size_t>::max(),required))return false;
  const auto stride=static_cast<std::size_t>(height)*bytesPerPixel;
  const auto rowBytes=required/static_cast<std::size_t>(w);
  auto offset=static_cast<std::size_t>(width-x-w)*stride+static_cast<std::size_t>(y)*bytesPerPixel;
  for(int row=0;row<w;++row,offset+=stride)std::memcpy(target+offset,source+offset,rowBytes);
  return true;
}

}  // namespace pixovue
