#pragma once

#include "DisplayOrientation.hpp"

namespace miruba::d1001 {

// Seeed's portrait sensor demo uses (-raw.y, raw.x) on its native screen.
// Express that vector in Pixovue's existing landscape basis (right, down).
// Confirm the signs and mount orientation with the five physical R01 poses.
inline constexpr pixovue::GravityVector d1001LandscapeGravity(pixovue::GravityVector raw) {
  return {-raw.x, -raw.y, raw.z};
}

inline constexpr float accelerationG(uint8_t low, uint8_t high) {
  const int32_t word = (int32_t(high) << 8) | low;
  const int32_t count = word >= 0x8000 ? word - 0x10000 : word;
  return float(count) * 0.000061f;  // ST DocID030071 Rev 3, ±2 g, 0.061 mg/LSB.
}

inline constexpr pixovue::GravityVector decodeD1001Acceleration(const uint8_t (&bytes)[6]) {
  return d1001LandscapeGravity(
      {accelerationG(bytes[0], bytes[1]), accelerationG(bytes[2], bytes[3]), accelerationG(bytes[4], bytes[5])});
}

}  // namespace miruba::d1001
