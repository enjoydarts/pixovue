#pragma once

#include <cstddef>
#include <cstdint>

namespace miruba::d1001 {

enum class LcdUpdateResult : uint8_t {
  completed,
  no_change,
  in_flight,
  submit_error,
  allocation_error,
  timeout,
  recovery_failed,
};

// One outstanding transfer at a time. ESP-IDF's DPI callback has no transfer
// token, so generations are serialized: a new generation is not admitted
// until the callback for the active generation has been consumed.
class LcdTransferState {
 public:
  uint32_t begin(uint32_t startedUs, size_t bytes, bool renderBufferPinned = false) {
    if (inFlight_) return 0;
    ++generation_;
    if (generation_ == 0) ++generation_;
    activeGeneration_ = generation_;
    startedUs_ = startedUs;
    bytes_ = bytes;
    renderBufferPinned_ = renderBufferPinned;
    inFlight_ = true;
    ++submitted_;
    return activeGeneration_;
  }

  bool complete(uint32_t generation, uint32_t completedUs) {
    if (!inFlight_ || generation == 0 || generation != activeGeneration_) {
      ++staleCompletions_;
      return false;
    }
    elapsedUs_ = completedUs - startedUs_;
    completedBytes_ = bytes_;
    completedGeneration_ = generation;
    inFlight_ = false;
    renderBufferPinned_ = false;
    ++completed_;
    if (elapsedUs_ > maxElapsedUs_) maxElapsedUs_ = elapsedUs_;
    return true;
  }

  bool reject(uint32_t generation) {
    if (!inFlight_ || generation == 0 || generation != activeGeneration_) return false;
    inFlight_ = false;
    renderBufferPinned_ = false;
    bytes_ = 0;
    ++submitErrors_;
    return true;
  }

  void noteStaleCallbacks(uint32_t count = 1) { staleCompletions_ += count; }

  LcdUpdateResult poll(uint32_t nowUs, uint32_t timeoutUs) {
    if (!inFlight_) return LcdUpdateResult::no_change;
    if (uint32_t(nowUs - startedUs_) >= timeoutUs) {
      ++timeouts_;
      return LcdUpdateResult::timeout;
    }
    return LcdUpdateResult::in_flight;
  }

  bool inFlight() const { return inFlight_; }
  bool renderBufferPinned() const { return renderBufferPinned_; }
  uint32_t activeGeneration() const { return activeGeneration_; }
  uint32_t completedGeneration() const { return completedGeneration_; }
  uint32_t elapsedUs() const { return elapsedUs_; }
  uint32_t maxElapsedUs() const { return maxElapsedUs_; }
  size_t completedBytes() const { return completedBytes_; }
  uint32_t submittedCount() const { return submitted_; }
  uint32_t completedCount() const { return completed_; }
  uint32_t timeoutCount() const { return timeouts_; }
  uint32_t submitErrorCount() const { return submitErrors_; }
  uint32_t staleCompletionCount() const { return staleCompletions_; }

 private:
  uint32_t generation_ = 0;
  uint32_t activeGeneration_ = 0;
  uint32_t completedGeneration_ = 0;
  uint32_t startedUs_ = 0;
  uint32_t elapsedUs_ = 0;
  uint32_t maxElapsedUs_ = 0;
  size_t bytes_ = 0;
  size_t completedBytes_ = 0;
  uint32_t submitted_ = 0;
  uint32_t completed_ = 0;
  uint32_t timeouts_ = 0;
  uint32_t submitErrors_ = 0;
  uint32_t staleCompletions_ = 0;
  bool inFlight_ = false;
  bool renderBufferPinned_ = false;
};

}  // namespace miruba::d1001
