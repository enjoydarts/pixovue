#pragma once

#include <algorithm>
#include <cstdint>

namespace pixovue {

// Limit visible jumps in the voltage estimate. An observed charge session can
// infer a full display after the charger stops at a stable high estimate.
class BatteryIndicator {
 public:
  static constexpr uint32_t sampleIntervalMs = 5000;
  static constexpr uint32_t fullConfirmMs = 60000;

  int update(int estimate, bool externalPower, bool charging, uint32_t now) {
    if (estimate < 0 || estimate > 100) {
      *this = BatteryIndicator{};
      return -1;
    }

    charging = externalPower && charging;
    if (!externalPower) observedCharging_ = false;
    if (charging) observedCharging_ = true;

    const bool nearFull = externalPower && observedCharging_ && !charging && estimate >= 95;
    if (nearFull && !fullCandidate_) fullCandidateAt_ = now;
    fullCandidate_ = nearFull;
    if (nearFull && (displayed_ == 100 || now - fullCandidateAt_ >= fullConfirmMs)) {
      displayed_ = 100;
      lastStepAt_ = now;
      return displayed_;
    }

    const int target = charging ? std::min(estimate, 99) : estimate;
    if (displayed_ < 0 || estimate <= 5) {
      displayed_ = target;
      lastStepAt_ = now;
    } else if (target != displayed_ && (now - lastStepAt_ >= sampleIntervalMs || (charging && displayed_ == 100))) {
      displayed_ += target > displayed_ ? 1 : -1;
      lastStepAt_ = now;
    }
    return displayed_;
  }

 private:
  bool observedCharging_ = false;
  bool fullCandidate_ = false;
  int displayed_ = -1;
  uint32_t lastStepAt_ = 0;
  uint32_t fullCandidateAt_ = 0;
};

}  // namespace pixovue
