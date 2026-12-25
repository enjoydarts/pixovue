#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace pixovue::spaceaudio {

inline constexpr size_t kLedgerCapacity = 24;
inline constexpr uint32_t kRetentionSeconds = 30u * 24u * 60u * 60u;
inline constexpr uint32_t kMaximumAgeSeconds = 120;
inline constexpr uint32_t kLedgerVersion = 1;

enum class Delivery : uint8_t { Reserved, Started, Completed, Interrupted, Failed };

struct Ticket {
  uint64_t key = 0;
  uint32_t expiresAt = 0;
  uint8_t volume = 0;
};

struct Entry {
  uint64_t key = 0;
  uint32_t reservedAt = 0;
  Delivery delivery = Delivery::Reserved;
  std::array<uint8_t, 3> reserved{};
};

struct Ledger {
  uint32_t version = kLedgerVersion;
  uint32_t reserved = 0;
  std::array<Entry, kLedgerCapacity> entries{};
};

inline uint64_t key(std::string_view family, std::string_view episode, uint8_t level) {
  if (family.empty() || episode.empty() || level < 1 || level > 5) return 0;
  uint64_t hash = 14695981039346656037ull;
  const auto append = [&](uint8_t byte) { hash = (hash ^ byte) * 1099511628211ull; };
  for (unsigned char byte : family) append(byte);
  append(0);
  for (unsigned char byte : episode) append(byte);
  append(0);
  append(level);
  return hash;
}

inline bool eligible(const Ticket& ticket, uint32_t now) {
  return ticket.key && ticket.volume && ticket.volume <= 100 && now &&
      ticket.expiresAt > now && ticket.expiresAt - now <= kMaximumAgeSeconds;
}

inline bool valid(const Ledger& ledger) {
  if (ledger.version != kLedgerVersion || ledger.reserved) return false;
  for (const auto& entry : ledger.entries) {
    if ((entry.key && !entry.reservedAt) || entry.delivery > Delivery::Failed ||
        entry.reserved[0] || entry.reserved[1] || entry.reserved[2]) return false;
  }
  return true;
}

inline bool reserve(Ledger& ledger, uint64_t id, uint32_t now) {
  if (!id || !now || !valid(ledger)) return false;
  Entry *available = nullptr;
  for (auto& entry : ledger.entries) {
    const bool expired = entry.key && now >= entry.reservedAt &&
        now - entry.reservedAt >= kRetentionSeconds;
    if (entry.key == id && !expired) return false;
    if (!available && (!entry.key || expired)) available = &entry;
    if (entry.key == id && expired) available = &entry;
  }
  if (!available) return false;
  *available = Entry{id, now, Delivery::Reserved, {}};
  return true;
}

inline bool update(Ledger& ledger, uint64_t id, Delivery delivery) {
  if (!id || !valid(ledger)) return false;
  for (auto& entry : ledger.entries) {
    if (entry.key != id) continue;
    if (entry.delivery >= Delivery::Completed || delivery <= entry.delivery ||
        delivery > Delivery::Failed) return false;
    entry.delivery = delivery;
    return true;
  }
  return false;
}

}  // namespace pixovue::spaceaudio
