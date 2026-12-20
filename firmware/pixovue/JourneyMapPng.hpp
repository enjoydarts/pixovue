#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace miruba::transport {

constexpr size_t maxJourneyMapBytes = 524288u;

inline bool validJourneyMapPng(const uint8_t* bytes, size_t length) {
  static constexpr uint8_t signature[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
  if (!bytes || length < 24 || length > maxJourneyMapBytes || std::memcmp(bytes, signature, sizeof signature) != 0)
    return false;
  return bytes[8] == 0 && bytes[9] == 0 && bytes[10] == 0 && bytes[11] == 13 &&
         std::memcmp(bytes + 12, "IHDR", 4) == 0 &&
         bytes[16] == 0 && bytes[17] == 0 && bytes[18] == 2 && bytes[19] == 0 &&
         bytes[20] == 0 && bytes[21] == 0 && bytes[22] == 2 && bytes[23] == 0;
}

} // namespace miruba::transport
