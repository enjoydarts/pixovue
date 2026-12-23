#include "SolarTerminator.hpp"
#include <cassert>
#include <cmath>

using namespace pixovue::solar;

int main() {
  // Approximate geometric daylight at equinox and solstices. These epochs are
  // 12:00 UTC on the indicated dates; refraction is intentionally excluded.
  const auto march = subsolar(1774008000); // 2026-03-20
  assert(march.valid && std::abs(march.latitude) < 1.5);
  assert(std::abs(march.longitude) < 4);
  assert(incidence(march,0,0) > .99);
  assert(incidence(march,0,180) < -.99);
  assert(std::abs(incidence(march,0,march.longitude+90)) < 1e-9);
  const auto june = subsolar(1782043200); // 2026-06-21
  assert(june.latitude > 22 && june.latitude < 24);
  assert(incidence(june,90,180) > 0 && incidence(june,-90,180) < 0);
  const auto december = subsolar(1797854400); // 2026-12-21
  assert(december.latitude < -22 && december.latitude > -24);
  assert(incidence(december,-90,0) > 0 && incidence(december,90,0) < 0);
  const auto midnight = subsolar(1773964800);
  assert(std::abs(midnight.longitude) > 170);
  assert(std::abs(incidence(midnight,13,-180)-incidence(midnight,13,180)) < 1e-9);
  const auto leap = subsolar(1709208000); // 2024-02-29
  const auto after = subsolar(1709294400);
  assert(leap.valid && after.valid && std::abs(leap.latitude-after.latitude) < 1);
  assert(!subsolar(0).valid);
}
