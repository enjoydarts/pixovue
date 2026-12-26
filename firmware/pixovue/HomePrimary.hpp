#pragma once
#include "HomeRender.hpp"
#include "HomeFreshness.hpp"

namespace pixovue::home {
struct PrimaryLayout {
  int valueEnd, unitX, unitSize, rightX;
};
// Keep the numeric glyphs at their requested size. The longest supported
// temperature (-100.0) and time both fit with the unit on the baseline.
inline PrimaryLayout primaryLayout(std::string_view value, std::string_view unit,
                                   int size, int preferredRightX) {
  const int end = edge + advance(value, size);
  const int unitSize = 46;
  const int unitX = end + (unit.empty() ? 0 : 14);
  const int rightX = std::max(preferredRightX, unitX + advance(unit, unitSize) + 32);
  return {end, unitX, unitSize, rightX > right - 365 ? right : rightX};
}
inline int primary(Canvas& c, std::string_view value, std::string_view unit,
                   int baseline, int size, int preferredRightX=680, Color color=ink) {
  if (value.empty() || value=="—") value="--";
  if (value=="--") unit={};
  const auto layout = primaryLayout(value, unit, size, preferredRightX);
  c.text(edge, baseline, size, value, color);
  if (!unit.empty()) c.text(layout.unitX, baseline+layout.unitSize/9, layout.unitSize, unit, ink);
  return layout.rightX;
}
} // namespace pixovue::home
