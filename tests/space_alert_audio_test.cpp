#include "SpaceAlertAudio.hpp"
#include <cassert>

using namespace pixovue::spaceaudio;

int main() {
  constexpr uint32_t now = 1798200000;
  Ledger ledger{};
  const auto event = key("radio", "flare-1", 3);
  assert(event && event != key("radio", "flare-1", 4));
  assert(event != key("radio", "flare-2", 3));
  assert(!key("radio", "", 3));
  assert(!eligible({event, now, 20}, now));
  assert(!eligible({event, now + 121, 20}, now));
  assert(!eligible({event, now + 120, 0}, now));
  assert(eligible({event, now + 120, 20}, now));
  assert(reserve(ledger, event, now));
  assert(!reserve(ledger, event, now + 1));
  auto reboot = ledger;
  assert(valid(reboot));
  assert(!reserve(reboot, event, now + 100));
  assert(update(reboot, event, Delivery::Completed));
  assert(!reserve(reboot, event, now + kRetentionSeconds - 1));
  assert(reserve(reboot, event, now + kRetentionSeconds));
  for (size_t i=1; i<kLedgerCapacity; ++i)
    assert(reserve(reboot, event + i, now + kRetentionSeconds));
  assert(!reserve(reboot, event + kLedgerCapacity, now + kRetentionSeconds));
  assert(reserve(reboot, event + kLedgerCapacity, now + 2*kRetentionSeconds));
  reboot.entries[0].delivery = static_cast<Delivery>(255);
  assert(!valid(reboot));
}
