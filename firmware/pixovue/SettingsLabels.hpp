#pragma once
#include "core.hpp"

namespace pixovue {
inline std::string minuteText(unsigned minutes) {
  if (minutes >= 1440) return "--:--";
  const unsigned h = minutes / 60, m = minutes % 60;
  const char result[] = {char('0' + h / 10), char('0' + h % 10), ':',
                         char('0' + m / 10), char('0' + m % 10), 0};
  return result;
}
inline const char* qualityName(quality::RenderQuality q) {
  switch (q) {
    case quality::RenderQuality::Auto:
      return "Auto";
    case quality::RenderQuality::High:
      return "High";
    case quality::RenderQuality::Balanced:
      return "Balanced";
    case quality::RenderQuality::Performance:
      return "Performance";
  }
  return "Auto";
}
} // namespace pixovue
