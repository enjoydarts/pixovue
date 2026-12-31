#pragma once
#include <cstdint>

namespace pixovue {
// Open-Meteo WMO weather interpretation codes. The same code drives labels and icons.
enum class WeatherKind : uint8_t { Clear, MostlyClear, PartlyCloudy, Overcast, Fog, IceFog, Drizzle,
  FreezingDrizzle, Rain, FreezingRain, Snow, SnowGrains, RainShower, SnowShower, Thunder, Hail, Unknown };
struct WeatherVisual { const char* label; WeatherKind kind; uint8_t intensity; };
inline WeatherVisual weatherVisual(int code) {
  using K = WeatherKind;
  switch (code) {
    case 0: return {"快晴", K::Clear, 0};
    case 1: return {"晴れ", K::MostlyClear, 0};
    case 2: return {"晴れ時々曇り", K::PartlyCloudy, 0};
    case 3: return {"くもり", K::Overcast, 0};
    case 45: return {"霧", K::Fog, 0};
    case 48: return {"着氷性の霧", K::IceFog, 0};
    case 51: return {"弱い霧雨", K::Drizzle, 1};
    case 53: return {"霧雨", K::Drizzle, 2};
    case 55: return {"強い霧雨", K::Drizzle, 3};
    case 56: return {"弱い凍る霧雨", K::FreezingDrizzle, 1};
    case 57: return {"凍る霧雨", K::FreezingDrizzle, 3};
    case 61: return {"弱い雨", K::Rain, 1};
    case 63: return {"雨", K::Rain, 2};
    case 65: return {"強い雨", K::Rain, 3};
    case 66: return {"弱い着氷性の雨", K::FreezingRain, 1};
    case 67: return {"強い着氷性の雨", K::FreezingRain, 3};
    case 71: return {"弱い雪", K::Snow, 1};
    case 73: return {"雪", K::Snow, 2};
    case 75: return {"大雪", K::Snow, 3};
    case 77: return {"霧雪", K::SnowGrains, 2};
    case 80: return {"弱いにわか雨", K::RainShower, 1};
    case 81: return {"にわか雨", K::RainShower, 2};
    case 82: return {"激しいにわか雨", K::RainShower, 3};
    case 85: return {"にわか雪", K::SnowShower, 1};
    case 86: return {"強いにわか雪", K::SnowShower, 3};
    case 95: return {"雷雨", K::Thunder, 2};
    case 96: return {"雷雨・ひょう", K::Hail, 1};
    case 97: return {"激しい雷雨", K::Thunder, 3};
    case 99: return {"強い雷雨・ひょう", K::Hail, 3};
    default: return {"天候不明", K::Unknown, 0};
  }
}
inline const char* weatherLabel(int code) { return weatherVisual(code).label; }
}  // namespace pixovue
