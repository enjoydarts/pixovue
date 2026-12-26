#include <cassert>
#include <cstdint>

#include "LcdTransferState.hpp"

using miruba::d1001::LcdTransferState;
using miruba::d1001::LcdUpdateResult;

int main() {
  LcdTransferState transfer;

  // Submit errors relinquish the generation immediately and preserve the
  // ability to submit a newer frame.
  const auto rejected = transfer.begin(100, 2400);
  assert(rejected != 0);
  assert(!transfer.reject(rejected + 1));
  assert(transfer.inFlight());
  assert(transfer.reject(rejected));
  assert(!transfer.inFlight());
  assert(transfer.submitErrorCount() == 1);

  // A callback from an older generation cannot release the current transfer.
  const auto current = transfer.begin(200, 4800);
  assert(current != 0 && current != rejected);
  assert(!transfer.complete(rejected, 250));
  assert(transfer.inFlight());
  assert(transfer.staleCompletionCount() == 1);

  // Timeout is reported without relinquishing the source buffer. A late,
  // matching callback releases it and captures duration and byte count.
  assert(transfer.poll(1'000'199, 1'000'000) == LcdUpdateResult::in_flight);
  assert(transfer.poll(1'000'200, 1'000'000) == LcdUpdateResult::timeout);
  assert(transfer.inFlight());
  assert(transfer.timeoutCount() == 1);
  assert(!transfer.begin(1'000'201, 9600));
  assert(transfer.complete(current, 1'100'200));
  assert(!transfer.inFlight());
  assert(transfer.completedGeneration() == current);
  assert(transfer.elapsedUs() == 1'100'000);
  assert(transfer.completedBytes() == 4800);
  assert(transfer.maxElapsedUs() == 1'100'000);
  assert(!transfer.renderBufferPinned());

  // Unsigned elapsed arithmetic remains valid across the esp_timer 32-bit
  // microsecond wraparound window.
  const auto wrapped = transfer.begin(0xfffffff0u, 100);
  assert(transfer.complete(wrapped, 0x00000020u));
  assert(transfer.elapsedUs() == 48);

  // A duplicate/late callback while idle is ignored and cannot affect the
  // next generation's ownership.
  assert(!transfer.complete(wrapped, 0x00000030u));
  const auto next = transfer.begin(0x00000040u, 200);
  assert(next != wrapped);
  assert(transfer.inFlight());
  assert(!transfer.renderBufferPinned());  // Independent snapshot allows drawing while DMA owns it.
  assert(transfer.complete(next, 0x00000080u));

  // Allocation-pressure fallback pins the framebuffer itself. Timeout keeps
  // it unavailable until the late completion releases ownership.
  const auto fallback = transfer.begin(0x00000090u, 800 * 1280 * 3, true);
  assert(fallback != next);
  assert(transfer.renderBufferPinned());
  assert(transfer.poll(0x000000a0u, 10) == LcdUpdateResult::timeout);
  assert(transfer.renderBufferPinned());
  assert(transfer.complete(fallback, 0x000000b0u));
  assert(!transfer.renderBufferPinned());
  assert(transfer.submittedCount() == 5);
  assert(transfer.completedCount() == 4);
  assert(transfer.timeoutCount() == 2);
  assert(transfer.staleCompletionCount() == 2);
}
