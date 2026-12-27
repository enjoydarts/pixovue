#include "FramebufferRegion.hpp"

#include <algorithm>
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

void exerciseRotated(int bytesPerPixel) {
  using pixovue::DisplayOrientation;
  using pixovue::DisplayRect;
  constexpr int stride = pixovue::kPhysicalDisplayWidth;
  constexpr int rows = pixovue::kPhysicalDisplayHeight;
  constexpr DisplayRect logical{14, 25, 17, 31};
  constexpr DisplayRect expectedPhysical[] = {
      {25, 1249, 31, 17}, {769, 1224, 17, 31}, {744, 14, 31, 17}, {14, 25, 17, 31}};
  constexpr DisplayRect expectedCorner[] = {
      {799, 0, 1, 1}, {0, 0, 1, 1}, {0, 1279, 1, 1}, {799, 1279, 1, 1}};

  const std::size_t frameSize = static_cast<std::size_t>(stride) * rows * bytesPerPixel;
  std::vector<std::uint8_t> source(frameSize);
  for (int v = 0; v < rows; ++v) {
    for (int u = 0; u < stride; ++u) {
      const auto pixel = (static_cast<std::size_t>(v) * stride + u) * bytesPerPixel;
      for (int channel = 0; channel < bytesPerPixel; ++channel)
        source[pixel + channel] = static_cast<std::uint8_t>((v * 19 + u * 37 + channel * 3) & 0x7f);
    }
  }

  for (const auto orientation : pixovue::kFixedOrientations) {
    const auto index = static_cast<std::size_t>(orientation);
    const bool portrait = index % 2 != 0;
    const int width = portrait ? stride : rows;
    const int height = portrait ? rows : stride;
    const auto exerciseRegion = [&](DisplayRect area, DisplayRect physical) {
      const std::size_t rowBytes = static_cast<std::size_t>(physical.w) * bytesPerPixel;
      std::vector<std::uint8_t> saved(rowBytes * physical.h + 2, 0xfe);
      assert(pixovue::captureFramebufferRegion(source.data(), width, height, bytesPerPixel,
          area.x, area.y, area.w, area.h, saved.data() + 1, saved.size() - 2, orientation));
      assert(saved.front() == 0xfe && saved.back() == 0xfe);

      std::vector<std::uint8_t> expected(frameSize, 0xff);
      for (int row = 0; row < physical.h; ++row) {
        const auto offset = (static_cast<std::size_t>(physical.y + row) * stride + physical.x) * bytesPerPixel;
        assert(std::equal(source.data() + offset, source.data() + offset + rowBytes,
                          saved.data() + 1 + static_cast<std::size_t>(row) * rowBytes));
        std::copy_n(source.data() + offset, rowBytes, expected.data() + offset);
      }

      std::vector<std::uint8_t> restored(frameSize, 0xff);
      std::vector<std::uint8_t> copied(frameSize, 0xff);
      assert(pixovue::restoreFramebufferRegion(restored.data(), width, height, bytesPerPixel,
          area.x, area.y, area.w, area.h, saved.data() + 1, saved.size() - 2, orientation));
      assert(pixovue::copyFramebufferRegion(copied.data(), source.data(), width, height, bytesPerPixel,
          area.x, area.y, area.w, area.h, orientation));
      assert(restored == expected && copied == expected);
    };
    exerciseRegion(logical, expectedPhysical[index]);
    exerciseRegion({width - 1, height - 1, 1, 1}, expectedCorner[index]);
  }

  std::uint8_t invalid[4]{};
  assert(!pixovue::captureFramebufferRegion(source.data(), stride, rows, bytesPerPixel,
      0, 0, 1, 1, invalid, sizeof(invalid), DisplayOrientation::Auto));
  assert(!pixovue::restoreFramebufferRegion(source.data(), rows, stride, bytesPerPixel,
      0, 0, 1, 1, invalid, sizeof(invalid), DisplayOrientation::Portrait90));
  assert(!pixovue::copyFramebufferRegion(source.data(), invalid, stride, rows, bytesPerPixel,
      stride - 1, rows - 1, 2, 1, DisplayOrientation::Portrait270));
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
  exerciseRotated(2);
  exerciseRotated(3);
  rejectsInvalidInputs();
  return 0;
}
