#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pixovue {

enum class DisplayOrientation : uint8_t { Landscape0, Portrait90, Landscape180, Portrait270, Auto };

inline constexpr DisplayOrientation kFixedOrientations[] = {
    DisplayOrientation::Landscape0, DisplayOrientation::Portrait90,
    DisplayOrientation::Landscape180, DisplayOrientation::Portrait270};

inline constexpr const char* displayOrientationName(DisplayOrientation orientation) {
  switch (orientation) {
    case DisplayOrientation::Portrait90: return "portrait90";
    case DisplayOrientation::Landscape180: return "landscape180";
    case DisplayOrientation::Portrait270: return "portrait270";
    case DisplayOrientation::Auto: return "auto";
    case DisplayOrientation::Landscape0: return "landscape0";
  }
  return "landscape0";
}

inline DisplayOrientation parseDisplayOrientation(const char* name) {
  if (name == nullptr) return DisplayOrientation::Landscape0;
  if (std::strcmp(name, displayOrientationName(DisplayOrientation::Auto)) == 0) return DisplayOrientation::Auto;
  for (const auto orientation : kFixedOrientations)
    if (std::strcmp(name, displayOrientationName(orientation)) == 0) return orientation;
  return DisplayOrientation::Landscape0;
}

struct DisplayPoint {
  int x = -1, y = -1;
};

struct DisplayRect {
  int x = 0, y = 0, w = 0, h = 0;
  constexpr bool empty() const { return w <= 0 || h <= 0; }
};

inline constexpr int kPhysicalDisplayWidth = 800;
inline constexpr int kPhysicalDisplayHeight = 1280;

inline constexpr bool isFixedOrientation(DisplayOrientation orientation) {
  return static_cast<uint8_t>(orientation) < static_cast<uint8_t>(DisplayOrientation::Auto);
}

inline constexpr bool isPortrait(DisplayOrientation orientation) {
  return orientation == DisplayOrientation::Portrait90 || orientation == DisplayOrientation::Portrait270;
}

inline constexpr int orientationWidth(DisplayOrientation orientation) {
  return isPortrait(orientation) ? kPhysicalDisplayWidth : kPhysicalDisplayHeight;
}

inline constexpr int orientationHeight(DisplayOrientation orientation) {
  return isPortrait(orientation) ? kPhysicalDisplayHeight : kPhysicalDisplayWidth;
}

// The pinned M5GFX 0.3.1 sprite mirrors logical axes before swapping them.
inline constexpr uint8_t d1001SpriteRotation(DisplayOrientation orientation) {
  return isFixedOrientation(orientation) ? 3 - static_cast<uint8_t>(orientation) : 3;
}

// Apply only to nonempty physical rectangles from DisplayTransform.
inline constexpr DisplayRect alignDisplayTransferRect(DisplayRect physical) {
  const int first = physical.x & ~3;
  const int pastLast = std::min(kPhysicalDisplayWidth, (physical.x + physical.w + 3) & ~3);
  return {first, physical.y, pastLast - first, physical.h};
}

class DisplayTransform {
 public:
  constexpr explicit DisplayTransform(DisplayOrientation orientation) : orientation_(orientation) {}

  constexpr int width() const { return orientationWidth(orientation_); }
  constexpr int height() const { return orientationHeight(orientation_); }

  constexpr bool containsLogical(DisplayPoint point) const {
    return point.x >= 0 && point.x < width() && point.y >= 0 && point.y < height();
  }

  static constexpr bool containsPhysical(DisplayPoint point) {
    return point.x >= 0 && point.x < kPhysicalDisplayWidth && point.y >= 0 && point.y < kPhysicalDisplayHeight;
  }

  constexpr DisplayPoint toPhysical(DisplayPoint point) const {
    switch (orientation_) {
      case DisplayOrientation::Portrait90: return {kPhysicalDisplayWidth - 1 - point.x,
                                                  kPhysicalDisplayHeight - 1 - point.y};
      case DisplayOrientation::Landscape180: return {kPhysicalDisplayWidth - 1 - point.y, point.x};
      case DisplayOrientation::Portrait270: return point;
      default: return {point.y, kPhysicalDisplayHeight - 1 - point.x};
    }
  }

  constexpr DisplayPoint toLogical(DisplayPoint point) const {
    switch (orientation_) {
      case DisplayOrientation::Portrait90: return {kPhysicalDisplayWidth - 1 - point.x,
                                                  kPhysicalDisplayHeight - 1 - point.y};
      case DisplayOrientation::Landscape180: return {point.y, kPhysicalDisplayWidth - 1 - point.x};
      case DisplayOrientation::Portrait270: return point;
      default: return {kPhysicalDisplayHeight - 1 - point.y, point.x};
    }
  }

  // Callers can check containsLogical before indexing arbitrary input.
  constexpr size_t pixelIndex(DisplayPoint point) const {
    const auto physical = toPhysical(point);
    return size_t(physical.y) * kPhysicalDisplayWidth + physical.x;
  }

  constexpr DisplayRect toPhysicalRect(DisplayRect logical) const {
    if (logical.empty()) return {};
    const int left = std::max(0, logical.x);
    const int top = std::max(0, logical.y);
    const int right = std::min<int64_t>(width(), int64_t(logical.x) + logical.w);
    const int bottom = std::min<int64_t>(height(), int64_t(logical.y) + logical.h);
    if (right <= left || bottom <= top) return {};
    const DisplayPoint corners[] = {
        toPhysical({left, top}), toPhysical({right - 1, top}),
        toPhysical({left, bottom - 1}), toPhysical({right - 1, bottom - 1})};
    const auto minX = std::min({corners[0].x, corners[1].x, corners[2].x, corners[3].x});
    const auto maxX = std::max({corners[0].x, corners[1].x, corners[2].x, corners[3].x});
    const auto minY = std::min({corners[0].y, corners[1].y, corners[2].y, corners[3].y});
    const auto maxY = std::max({corners[0].y, corners[1].y, corners[2].y, corners[3].y});
    return {minX, minY, maxX - minX + 1, maxY - minY + 1};
  }

 private:
  DisplayOrientation orientation_;
};

struct GravityVector {
  float x = 0, y = 0, z = 0;
};

struct OrientationSample {
  GravityVector gravity;
  uint32_t atMs = 0;
  bool available = false;
};

class OrientationFilter {
 public:
  static constexpr uint32_t kSampleGapMs = 250;
  static constexpr uint32_t kStableMs = 650;
  static constexpr uint32_t kCooldownMs = 1000;

  // Returns a concrete request once per stable candidate. Auto means no new request.
  // pending() remains valid between samples until the candidate is lost or committed.
  DisplayOrientation sample(OrientationSample sample, DisplayOrientation current, bool inhibited = false) {
    if (!sample.available || inhibited) {
      resetCandidate();
      if (sample.available) {
        lastAtMs_ = sample.atMs;
        seenSample_ = true;
      }
      return DisplayOrientation::Auto;
    }
    const uint32_t elapsed = sample.atMs - lastAtMs_;
    if (seenSample_ && elapsed == 0) return DisplayOrientation::Auto;
    seenSample_ = true;
    lastAtMs_ = sample.atMs;
    if (elapsed > kSampleGapMs) resetCandidate();
    const uint32_t sinceCommit = sample.atMs - committedAtMs_;
    if (cooldown_ && sinceCommit >= kCooldownMs && sinceCommit < 0x80000000u) cooldown_ = false;

    const auto gravity = sample.gravity;
    const float magnitudeSquared = gravity.x * gravity.x + gravity.y * gravity.y + gravity.z * gravity.z;
    if (!(magnitudeSquared >= 0.8f * 0.8f && magnitudeSquared <= 1.2f * 1.2f) ||
        gravity.x * gravity.x + gravity.y * gravity.y < kPlaneMinimum * kPlaneMinimum) {
      resetCandidate();
      return DisplayOrientation::Auto;
    }
    if (!hasSample_) {
      filtered_ = gravity;
    } else {
      const float dx = gravity.x - previous_.x;
      const float dy = gravity.y - previous_.y;
      const float dz = gravity.z - previous_.z;
      if (dx * dx + dy * dy + dz * dz > kMotionThreshold * kMotionThreshold) {
        // A step or rapid vibration breaks stability even when its norm stays close to 1 g.
        // Retain the low-pass history but require fresh time against the new direction.
        clearCandidate();
      }
      const float alpha = -std::expm1(-float(elapsed) / 180.0f);
      filtered_.x += (gravity.x - filtered_.x) * alpha;
      filtered_.y += (gravity.y - filtered_.y) * alpha;
      filtered_.z += (gravity.z - filtered_.z) * alpha;
      if (!agreesWithFilter(gravity)) {
        clearCandidate();
        previous_ = gravity;
        return DisplayOrientation::Auto;
      }
    }
    previous_ = gravity;
    hasSample_ = true;

    if (filtered_.x * filtered_.x + filtered_.y * filtered_.y < kPlaneMinimum * kPlaneMinimum) {
      clearCandidate();
      return DisplayOrientation::Auto;
    }
    const float x = std::abs(filtered_.x);
    const float y = std::abs(filtered_.y);
    const float dominance = std::abs(x - y);
    const auto next = x > y
        ? (filtered_.x > 0 ? DisplayOrientation::Portrait90 : DisplayOrientation::Portrait270)
        : (filtered_.y > 0 ? DisplayOrientation::Landscape0 : DisplayOrientation::Landscape180);
    if (next == current || dominance < 0.10f) {
      clearCandidate();
      return DisplayOrientation::Auto;
    }
    if (next != candidate_) {
      clearCandidate();
      if (dominance < 0.20f) return DisplayOrientation::Auto;
      candidate_ = next;
      candidateSinceMs_ = sample.atMs;
    }
    if (!cooldown_ && pending_ == DisplayOrientation::Auto && sample.atMs - candidateSinceMs_ >= kStableMs) {
      pending_ = candidate_;
      return pending_;
    }
    return DisplayOrientation::Auto;
  }

  DisplayOrientation pending() const { return pending_; }

  void resetCandidate() {
    hasSample_ = false;
    clearCandidate();
  }

  void commit(uint32_t atMs) {
    resetCandidate();
    committedAtMs_ = atMs;
    cooldown_ = true;
  }

 private:
  static constexpr float kPlaneMinimum = 0.65f;
  static constexpr float kMotionThreshold = 0.25f;
  GravityVector filtered_{};
  GravityVector previous_{};
  DisplayOrientation candidate_ = DisplayOrientation::Auto;
  DisplayOrientation pending_ = DisplayOrientation::Auto;
  uint32_t lastAtMs_ = 0;
  uint32_t candidateSinceMs_ = 0;
  uint32_t committedAtMs_ = 0;
  bool hasSample_ = false;
  bool seenSample_ = false;
  bool cooldown_ = false;

  void clearCandidate() {
    candidate_ = DisplayOrientation::Auto;
    pending_ = DisplayOrientation::Auto;
  }

  bool agreesWithFilter(GravityVector gravity) const {
    const float dx = gravity.x - filtered_.x;
    const float dy = gravity.y - filtered_.y;
    const float dz = gravity.z - filtered_.z;
    return dx * dx + dy * dy + dz * dz <= kMotionThreshold * kMotionThreshold;
  }
};

}  // namespace pixovue
