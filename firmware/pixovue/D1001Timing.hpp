#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace pixovue::wdt {
// Serial IDs, append only. Values are elapsed time, not CPU time.
enum Metric : uint8_t {
  UiWait, UiHold, ApiWait, ApiHold, BeatWait, BeatHold, Http, HttpPerform,
  HttpCleanup, WsParse, WsPoll, WsStart, WsStop, GalleryRefresh, GallerySha, GalleryJpeg,
  GalleryDraw, Smart, Snapshot, Fingerprint, Controller, Frame, Full, Partial,
  Wifi, Touch, Status, Brightness, Nvs, Ota, Pixels, Gradient, Count
};
constexpr uint32_t slowLimit(Metric m) {
  if (m == UiHold || m == UiWait) return 5000;
  if (m == Http || m == ApiWait || m == ApiHold) return 5000000;
  return 100000;
}
struct Summary { uint32_t count, p50, p95, p99, max, slow; };
class Samples {
  // Producers never wait on the console reader. A concurrent snapshot may
  // include samples from the next window. Zero denotes an unused cell.
 public:
  static constexpr size_t capacity = 128;
  void push(uint32_t us, uint32_t limit) {
    const auto n = cursor_.fetch_add(1, std::memory_order_relaxed);
    values_[n % capacity].store(std::max(1u, unsigned(us)), std::memory_order_relaxed);
    if (us >= limit) slow_.fetch_add(1, std::memory_order_relaxed);
    auto high = max_.load(std::memory_order_relaxed);
    while (us > high && !max_.compare_exchange_weak(high, us, std::memory_order_relaxed)) {}
  }
  Summary read() const {
    std::array<uint32_t, capacity> samples{};
    size_t size = 0;
    for (const auto& cell : values_) {
      auto v = cell.load(std::memory_order_relaxed);
      if (v) samples[size++] = v;
    }
    std::sort(samples.begin(), samples.begin() + size);
    auto p = [&](size_t rank) { return size ? samples[(size * rank - 1) / 100] : 0u; };
    return {cursor_.load(), p(50), p(95), p(99), max_.load(), slow_.load()};
  }
 private:
  std::array<std::atomic<uint32_t>, capacity> values_{};
  std::atomic<uint32_t> cursor_{0}, max_{0}, slow_{0};
};
} // namespace pixovue::wdt
