#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace pixovue::ambient {
// Forecast-area codes represented by the JMA tsunami GIS in DisasterMapData.
// The coast geometry also includes code 0, which is outside the 66 forecast areas.
inline constexpr std::array<uint16_t,66> tsunamiForecastCodes{
  100,101,102,110,111,120,200,201,202,210,220,230,240,250,300,310,311,
  312,320,321,330,340,341,350,360,361,370,380,390,391,400,500,510,520,
  521,522,530,540,550,551,560,570,580,590,600,601,610,700,701,710,711,
  712,720,730,731,740,750,751,760,770,771,772,773,800,801,802
};

inline bool knownTsunamiAreaCode(const char* code) {
  if(!code||std::strlen(code)!=3)return false;
  for(int i=0;i<3;++i)if(code[i]<'0'||code[i]>'9')return false;
  const uint16_t value=(code[0]-'0')*100+(code[1]-'0')*10+code[2]-'0';
  return std::binary_search(tsunamiForecastCodes.begin(),tsunamiForecastCodes.end(),value);
}
}
