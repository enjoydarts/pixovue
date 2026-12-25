#include "FramebufferRegion.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

namespace {

void exercise(int bytesPerPixel) {
  constexpr int width = 9;
  constexpr int height = 7;
  constexpr int x = 2;
  constexpr int y = 1;
  constexpr int regionWidth = 4;
  constexpr int regionHeight = 3;
  const std::size_t frameSize =
      static_cast<std::size_t>(width) * height * bytesPerPixel;
  std::vector<std::uint8_t> frame(frameSize);
  for (std::size_t i = 0; i < frame.size(); ++i) {
    frame[i] = static_cast<std::uint8_t>((i * 37 + 11) & 0xff);
  }

  const auto original = frame;
  std::vector<std::uint8_t> saved(
      static_cast<std::size_t>(regionWidth) * regionHeight * bytesPerPixel);
  assert(pixovue::captureFramebufferRegion(
      frame.data(), width, height, bytesPerPixel, x, y, regionWidth,
      regionHeight, saved.data(), saved.size()));

  // Captured bytes follow native contiguous rows for the reversed-x layout.
  const std::size_t rowBytes = static_cast<std::size_t>(regionHeight) * bytesPerPixel;
  for (int row = 0; row < regionWidth; ++row) {
    const std::size_t source =
        (static_cast<std::size_t>(width - x - regionWidth + row) * height + y) *
        bytesPerPixel;
    for (std::size_t byte = 0; byte < rowBytes; ++byte) {
      assert(saved[static_cast<std::size_t>(row) * rowBytes + byte] ==
             original[source + byte]);
    }
  }

  // Change the captured region and unrelated pixels. Restore must touch only
  // the requested region and preserve every native byte in it.
  for (int logicalX = 0; logicalX < width; ++logicalX) {
    for (int logicalY = 0; logicalY < height; ++logicalY) {
      const std::size_t offset =
          (static_cast<std::size_t>(width - 1 - logicalX) * height + logicalY) *
          bytesPerPixel;
      const bool inside = logicalX >= x && logicalX < x + regionWidth &&
                          logicalY >= y && logicalY < y + regionHeight;
      for (int channel = 0; channel < bytesPerPixel; ++channel) {
        frame[offset + channel] = inside ? 0xee : static_cast<std::uint8_t>(0x80 + channel);
      }
    }
  }
  const auto beforeRestore = frame;
  assert(pixovue::restoreFramebufferRegion(
      frame.data(), width, height, bytesPerPixel, x, y, regionWidth,
      regionHeight, saved.data(), saved.size()));
  auto patched=beforeRestore;
  assert(pixovue::copyFramebufferRegion(patched.data(),original.data(),width,height,
                                       bytesPerPixel,x,y,regionWidth,regionHeight));
  assert(patched==frame);
  for (int logicalX = 0; logicalX < width; ++logicalX) {
    for (int logicalY = 0; logicalY < height; ++logicalY) {
      const std::size_t offset =
          (static_cast<std::size_t>(width - 1 - logicalX) * height + logicalY) *
          bytesPerPixel;
      const bool inside = logicalX >= x && logicalX < x + regionWidth &&
                          logicalY >= y && logicalY < y + regionHeight;
      for (int channel = 0; channel < bytesPerPixel; ++channel) {
        assert(frame[offset + channel] ==
               (inside ? original[offset + channel] : beforeRestore[offset + channel]));
      }
    }
  }
}

void rejectsInvalidInputs() {
  std::uint8_t frame[64]{};
  std::uint8_t saved[64]{};
  using pixovue::captureFramebufferRegion;
  using pixovue::restoreFramebufferRegion;
  assert(!captureFramebufferRegion(nullptr, 4, 4, 2, 0, 0, 1, 1, saved, sizeof(saved)));
  assert(!captureFramebufferRegion(frame, 4, 4, 2, 0, 0, 1, 1, nullptr, sizeof(saved)));
  assert(!captureFramebufferRegion(frame, 4, 4, 1, 0, 0, 1, 1, saved, sizeof(saved)));
  assert(!captureFramebufferRegion(frame, 4, 4, 2, -1, 0, 1, 1, saved, sizeof(saved)));
  assert(!captureFramebufferRegion(frame, 4, 4, 2, 3, 0, 2, 1, saved, sizeof(saved)));
  assert(!captureFramebufferRegion(frame, 4, 4, 2, 0, 0, 1, 1, saved, 1));
  assert(!restoreFramebufferRegion(frame, 4, 4, 3, 0, 0, 2, 2, saved, 11));
  assert(!pixovue::copyFramebufferRegion(frame,saved,4,4,3,0,3,2,2));
}

}  // namespace

int main() {
  exercise(2);
  exercise(3);
  rejectsInvalidInputs();
  return 0;
}
