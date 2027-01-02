#pragma once
#include "SettingsStyle.hpp"

namespace pixovue::observatory {
inline constexpr home::Rect kOtaProgress{48,148,1184,630};
inline constexpr home::Rect kOtaStop{48,698,1184,66};
inline constexpr home::Rect kPortraitOtaProgress{48,148,704,1074};
inline constexpr home::Rect kPortraitOtaStop{48,1116,704,68};

inline constexpr home::Rect otaMeterRegion(bool portrait) {
  return portrait?home::Rect{48,148,704,401}:home::Rect{48,148,1184,333};
}

inline void updateMeter(Canvas& c,const char* stage,unsigned percent,bool portrait) {
  using namespace settings_style;
  const auto meter=otaMeterRegion(portrait);
  c.rect(meter.x,meter.y,meter.w,meter.h,background);
  const auto value=std::min(percent,100u);
  const int valueY=portrait?373:334,stageY=portrait?441:393,barY=portrait?542:474;
  const std::string number=std::to_string(value);
  c.text(48,valueY,186,number,ink);
  c.text(66+home::advance(number,186),valueY,39,"%",muted);
  home::label(c,48,stageY,meter.w,stage,34,muted);
  c.rect(48,barY,meter.w,7,rule);
  if(value)c.rect(48,barY,meter.w*value/100,7,accent);
}

inline void updateProgress(Canvas& c,const char* version,const char* stage,unsigned percent,
                           bool downloading,bool full,bool portrait) {
  using namespace settings_style;
  const auto progress=portrait?kPortraitOtaProgress:kOtaProgress;
  const auto stop=portrait?kPortraitOtaStop:kOtaStop;
  if(full)sectionHeader(c,"システム","ファームウェア更新");
  c.rect(progress.x,progress.y,progress.w,progress.h,background);
  updateMeter(c,stage,percent,portrait);
  const int barY=portrait?542:474;
  home::label(c,48,barY+61,progress.w,"電源を切らずにお待ちください。",26,warning);
  home::label(c,48,barY+105,progress.w,std::string("更新先　v")+version,22,muted);
  c.rect(stop.x,stop.y-6,stop.w,1,rule);
  control(c,stop,downloading?"中止":"中止不可",downloading?accent:faint);
}

inline void drawOtaInstall(Canvas& c,const char* version,const char* stage,unsigned percent,
                           bool downloading,bool full) {
  updateProgress(c,version,stage,percent,downloading,full,false);
}
} // namespace pixovue::observatory
