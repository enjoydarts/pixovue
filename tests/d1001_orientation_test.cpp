#include <array>
#include <cassert>
#include <climits>
#include <cstdint>
#include <limits>
#include <vector>

#include "D1001OrientationInput.hpp"
#include "DisplayOrientation.hpp"

namespace {
using namespace pixovue;
using Orientation = DisplayOrientation;

void expectPoint(DisplayPoint actual, DisplayPoint expected) {
  assert(actual.x == expected.x && actual.y == expected.y);
}

void expectRect(DisplayRect actual, DisplayRect expected) {
  assert(actual.x == expected.x && actual.y == expected.y);
  assert(actual.w == expected.w && actual.h == expected.h);
}

void checkNames() {
  assert(parseDisplayOrientation(nullptr) == Orientation::Landscape0);
  assert(parseDisplayOrientation("") == Orientation::Landscape0);
  assert(parseDisplayOrientation("Landscape180") == Orientation::Landscape0);
  assert(parseDisplayOrientation("portrait") == Orientation::Landscape0);
  assert(parseDisplayOrientation("auto ") == Orientation::Landscape0);
  assert(parseDisplayOrientation("auto") == Orientation::Auto);
  for (const auto orientation : kFixedOrientations)
    assert(parseDisplayOrientation(displayOrientationName(orientation)) == orientation);
}

void checkCornersAndPoints() {
  constexpr DisplayPoint expectedCorners[][4] = {
      {{0, 1279}, {0, 0}, {799, 1279}, {799, 0}},
      {{799, 1279}, {0, 1279}, {799, 0}, {0, 0}},
      {{799, 0}, {799, 1279}, {0, 0}, {0, 1279}},
      {{0, 0}, {799, 0}, {0, 1279}, {799, 1279}},
  };
  constexpr DisplayPoint expectedTouches[][2] = {
      {{1079, 100}, {279, 700}},
      {{699, 1079}, {99, 279}},
      {{200, 699}, {1000, 99}},
      {{100, 200}, {700, 1000}},
  };

  for (const auto orientation : kFixedOrientations) {
    const DisplayTransform transform(orientation);
    const auto index = static_cast<size_t>(orientation);
    const bool portrait = index % 2 != 0;
    assert(transform.width() == (portrait ? 800 : 1280));
    assert(transform.height() == (portrait ? 1280 : 800));
    assert(d1001SpriteRotation(orientation) == 3 - index);
    const DisplayPoint corners[] = {{0, 0}, {transform.width() - 1, 0},
                                   {0, transform.height() - 1}, {transform.width() - 1, transform.height() - 1}};
    for (size_t corner = 0; corner < std::size(corners); ++corner)
      expectPoint(transform.toPhysical(corners[corner]), expectedCorners[index][corner]);
    expectPoint(transform.toLogical({100, 200}), expectedTouches[index][0]);
    expectPoint(transform.toLogical({700, 1000}), expectedTouches[index][1]);
    assert(!transform.containsPhysical({-1, 0}));
    assert(!transform.containsPhysical({0, 1280}));
    assert(!transform.containsPhysical({800, 1000}));

    for (int y = 0; y < transform.height(); ++y) {
      for (int x = 0; x < transform.width(); ++x) {
        const auto p = transform.toPhysical({x, y});
        assert(transform.containsPhysical(p));
        expectPoint(transform.toLogical(p), {x, y});
        assert(transform.pixelIndex({x, y}) == size_t(p.y) * 800 + p.x);
      }
    }
    for (int v = 0; v < kPhysicalDisplayHeight; ++v)
      for (int u = 0; u < kPhysicalDisplayWidth; ++u)
        expectPoint(transform.toPhysical(transform.toLogical({u, v})), {u, v});
  }
}

void checkRectangles() {
  for (const auto orientation : kFixedOrientations) {
    const DisplayTransform t(orientation);
    expectRect(t.toPhysicalRect({0, 0, t.width(), t.height()}), {0, 0, 800, 1280});
    expectRect(t.toPhysicalRect({-1, -1, INT_MAX, INT_MAX}), {0, 0, 800, 1280});
    assert(t.toPhysicalRect({10, 10, 0, 10}).empty());
    assert(t.toPhysicalRect({10, 10, 10, -1}).empty());
    assert(t.toPhysicalRect({-15, 100, 15, 20}).empty());
    assert(t.toPhysicalRect({5, -520, 20, 400}).empty());
    assert(t.toPhysicalRect({INT_MAX, INT_MAX, INT_MAX, INT_MAX}).empty());
    assert(t.toPhysicalRect({INT_MIN, INT_MIN, INT_MAX, INT_MAX}).empty());
    assert(t.toPhysicalRect({t.width(), 0, 1, 1}).empty());
    assert(t.toPhysicalRect({0, t.height(), 1, 1}).empty());

    const auto last = t.toPhysical({t.width() - 1, t.height() - 1});
    expectRect(t.toPhysicalRect({t.width() - 1, t.height() - 1, 10, 10}), {last.x, last.y, 1, 1});
    const auto first = t.toPhysical({0, 0});
    expectRect(t.toPhysicalRect({-5, -10, 6, 11}), {first.x, first.y, 1, 1});
    for (const DisplayPoint p : {DisplayPoint{0, 0}, DisplayPoint{2, 773}, DisplayPoint{799, 1279}}) {
      const auto logical = t.toLogical(p);
      expectRect(t.toPhysicalRect({logical.x, logical.y, 1, 1}), {p.x, p.y, 1, 1});
    }
  }
  expectRect(alignDisplayTransferRect({0, 1279, 1, 1}), {0, 1279, 4, 1});
  expectRect(alignDisplayTransferRect({3, 100, 5, 4}), {0, 100, 8, 4});
  expectRect(alignDisplayTransferRect({799, 1279, 1, 1}), {796, 1279, 4, 1});
  expectRect(alignDisplayTransferRect({796, 0, 4, 1280}), {796, 0, 4, 1280});
}

void checkPartialTransfer(int bytesPerPixel) {
  for (const auto orientation : kFixedOrientations) {
    const DisplayTransform t(orientation);
    const auto byteCount = size_t(800 * 1280 * bytesPerPixel);
    std::vector<uint8_t> previous(byteCount, 0x31);
    auto rendered = previous;
    const DisplayRect damage[] = {{23, 51, 41, 43}, {-4, 35, 8, 19}, {73, -2, 18, 5},
                                  {t.width() - 4, t.height() - 7, 10, 12}, {INT_MIN, -1, 3, 3}};
    for (const auto rect : damage) {
      const auto physical = t.toPhysicalRect(rect);
      if (physical.empty()) continue;
      for (int y = std::max(0, rect.y); y < std::min(t.height(), rect.y + rect.h); ++y) {
        for (int x = std::max(0, rect.x); x < std::min(t.width(), rect.x + rect.w); ++x) {
          const auto offset = t.pixelIndex({x, y}) * bytesPerPixel;
          for (int byte = 0; byte < bytesPerPixel; ++byte)
            rendered[offset + byte] = uint8_t(3 * x + 7 * y + 11 * byte);
        }
      }
      const auto aligned = alignDisplayTransferRect(physical);
      const size_t rowBytes = size_t(aligned.w) * bytesPerPixel;
      std::vector<uint8_t> snapshot(rowBytes * aligned.h);
      for (int row = 0; row < aligned.h; ++row) {
        const size_t from = (size_t(aligned.y + row) * 800 + aligned.x) * bytesPerPixel;
        std::copy_n(rendered.data() + from, rowBytes, snapshot.data() + size_t(row) * rowBytes);
      }
      for (int row = 0; row < aligned.h; ++row) {
        const size_t to = (size_t(aligned.y + row) * 800 + aligned.x) * bytesPerPixel;
        std::copy_n(snapshot.data() + size_t(row) * rowBytes, rowBytes, previous.data() + to);
      }
      assert(previous == rendered);
    }
  }
}

constexpr GravityVector kRight{1.f, 0.f, 0.f};
constexpr GravityVector kDown{0.f, 1.f, 0.f};
constexpr GravityVector kUp{0.f, -1.f, 0.f};
constexpr GravityVector kLeft{-1.f, 0.f, 0.f};
constexpr GravityVector kFlat{0.f, 0.f, 1.f};

Orientation sample(OrientationFilter& filter, uint32_t time, GravityVector direction,
                   Orientation current = Orientation::Landscape0, bool inhibited = false) {
  return filter.sample({direction, time, true}, current, inhibited);
}

void checkDirectionAndDwell() {
  constexpr GravityVector directions[] = {kDown, kRight, kUp, kLeft};
  for (const auto next : kFixedOrientations) {
    const auto index = static_cast<size_t>(next);
    const auto previous = kFixedOrientations[(index + 3) % 4];
    const auto gravity = directions[index];
    OrientationFilter filter;
    for (uint32_t at = 0; at < 650; at += 25)
      assert(sample(filter, at, gravity, previous) == Orientation::Auto);
    assert(sample(filter, 649, gravity, previous) == Orientation::Auto);
    assert(sample(filter, 650, gravity, previous) == next);
    assert(sample(filter, 650, gravity, previous) == Orientation::Auto);
    assert(sample(filter, 675, gravity, previous) == Orientation::Auto);
    assert(filter.pending() == next);  // LCD submission can defer a valid request.
    filter.commit(675);
    assert(filter.pending() == Orientation::Auto);
    for (uint32_t at = 700; at <= 1800; at += 25)
      assert(sample(filter, at, gravity, next) == Orientation::Auto);
  }
}

void checkGapCooldownAndRollover() {
  OrientationFilter filter;
  constexpr uint32_t base = 0xfffffe80u;
  for (uint32_t elapsed = 0; elapsed < 650; elapsed += 50)
    assert(sample(filter, base + elapsed, kRight) == Orientation::Auto);
  assert(sample(filter, base + 650, kRight) == Orientation::Portrait90);
  filter.commit(base + 700);
  // A sample captured before commit must not end the cooldown.
  assert(sample(filter, base + 685, kUp, Orientation::Portrait90) == Orientation::Auto);
  for (uint32_t elapsed = 725; elapsed < 1700; elapsed += 25)
    assert(sample(filter, base + elapsed, kUp, Orientation::Portrait90) == Orientation::Auto);
  assert(sample(filter, base + 1700, kUp, Orientation::Portrait90) == Orientation::Landscape180);

  OrientationFilter gap;
  for (uint32_t at = 0; at <= 600; at += 100)
    assert(sample(gap, at, kRight) == Orientation::Auto);
  assert(sample(gap, 851, kRight) == Orientation::Auto);  // 251 ms breaks continuity.
  for (uint32_t at = 901; at < 1501; at += 50)
    assert(sample(gap, at, kRight) == Orientation::Auto);
  assert(sample(gap, 1501, kRight) == Orientation::Portrait90);

  OrientationFilter limit;
  assert(sample(limit, 0, kRight) == Orientation::Auto);
  assert(sample(limit, 250, kRight) == Orientation::Auto);
  assert(sample(limit, 500, kRight) == Orientation::Auto);
  assert(sample(limit, 650, kRight) == Orientation::Portrait90);
}

void checkInhibitAndRecovery() {
  OrientationFilter filter;
  for (uint32_t at = 0; at <= 650; at += 50) sample(filter, at, kRight);
  assert(filter.pending() == Orientation::Portrait90);
  assert(sample(filter, 655, kRight, Orientation::Landscape0, true) == Orientation::Auto);
  assert(filter.pending() == Orientation::Auto);
  assert(sample(filter, 655, kRight) == Orientation::Auto);
  for (uint32_t at = 700; at < 1350; at += 50)
    assert(sample(filter, at, kRight) == Orientation::Auto);
  assert(sample(filter, 1350, kRight) == Orientation::Portrait90);

  // An unavailable sensor invalidates a deferred request before a retry.
  for (uint32_t at = 1400; at < 3000; at += 50)
    assert(filter.sample({{}, at, false}, Orientation::Landscape0) == Orientation::Auto);
  assert(filter.pending() == Orientation::Auto);
  for (uint32_t at = 3000; at < 3650; at += 50)
    assert(sample(filter, at, kLeft) == Orientation::Auto);
  assert(sample(filter, 3650, kLeft) == Orientation::Portrait270);
}

void checkAmbiguityAndMotion() {
  OrientationFilter filter;
  for (uint32_t at = 0; at < 1300; at += 25) {
    const GravityVector edge = (at % 50 == 0) ? GravityVector{0.73f, 0.68f, 0.f}
                                             : GravityVector{0.68f, 0.73f, 0.f};
    assert(sample(filter, at, edge) == Orientation::Auto);
  }
  for (uint32_t at = 1300; at < 2400; at += 25)
    assert(sample(filter, at, kFlat) == Orientation::Auto);
  for (uint32_t at = 2400; at < 3500; at += 25) {
    const GravityVector shaking = (at % 50 == 0) ? GravityVector{0.97f, 0.24f, 0.f}
                                                 : GravityVector{0.97f, -0.24f, 0.f};
    assert(sample(filter, at, shaking) == Orientation::Auto);
  }
  for (uint32_t at = 3500; at < 4800; at += 25) {
    const GravityVector spike = (at % 50 == 0) ? GravityVector{1.21f, 0.f, 0.f} : kRight;
    assert(sample(filter, at, spike) == Orientation::Auto);
  }
  const float nan = std::numeric_limits<float>::quiet_NaN();
  assert(sample(filter, 4800, {nan, 0.f, 0.f}) == Orientation::Auto);
  assert(sample(filter, 4850, {0.79f, 0.f, 0.f}) == Orientation::Auto);
  assert(sample(filter, 4900, {0.64f, 0.f, 0.78f}) == Orientation::Auto);
  for (uint32_t at = 4950; at < 5600; at += 50)
    assert(sample(filter, at, kRight) == Orientation::Auto);
  assert(sample(filter, 5600, kRight) == Orientation::Portrait90);
}

void checkDecoder() {
  // +16,393 raw counts, -16,393 raw counts and +16,393 raw counts, in little endian.
  constexpr uint8_t bytes[] = {0x09, 0x40, 0xf7, 0xbf, 0x09, 0x40};
  constexpr auto gravity = miruba::d1001::decodeD1001Acceleration(bytes);
  assert(std::abs(gravity.x + 1.f) < 0.0001f);
  assert(std::abs(gravity.y - 1.f) < 0.0001f);
  assert(std::abs(gravity.z - 1.f) < 0.0001f);
  assert(miruba::d1001::accelerationG(0, 0) == 0);
  assert(miruba::d1001::accelerationG(0, 0x80) < -1.99f);
  assert(miruba::d1001::accelerationG(0xff, 0x7f) > 1.99f);
}
}  // namespace

int main() {
  checkNames();
  checkCornersAndPoints();
  checkRectangles();
  checkPartialTransfer(2);
  checkPartialTransfer(3);
  checkDirectionAndDwell();
  checkGapCooldownAndRollover();
  checkInhibitAndRecovery();
  checkAmbiguityAndMotion();
  checkDecoder();
}
