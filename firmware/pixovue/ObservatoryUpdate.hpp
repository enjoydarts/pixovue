#pragma once
#include "ObservatoryStyle.hpp"

namespace pixovue::observatory {
inline constexpr home::Rect kOtaProgress{48,244,1184,428};
inline constexpr home::Rect kOtaStop{450,572,380,68};

inline void drawOtaInstall(Canvas& c,const char* version,const char* stage,unsigned percent,
                           bool downloading,bool full) {
  constexpr auto p=palette(true);
  if(full){
    header(c,p,false,"ファームウェアを更新中",std::string("Pixovue v")+version);
    label(c,48,743,1184,"電源を切らずにお待ちください",26,p.warn,true);
  }
  const auto b=kOtaProgress;
  c.rect(b.x,b.y,b.w,b.h,p.bg);
  label(c,48,310,1184,stage,36,p.muted,true);
  const auto value=std::min(percent,100u);
  c.text(640,458,108,std::to_string(value)+"%",p.ink,false,true);
  c.rect(160,502,960,18,p.soft);
  if(value)c.rect(160,502,960*value/100,18,p.accent);
  if(downloading){
    const auto stop=kOtaStop;
    c.rect(stop.x,stop.y,stop.w,stop.h,p.soft);
    label(c,stop.x,stop.y+45,stop.w,"更新を中止",28,p.ink,true);
  }
}
} // namespace pixovue::observatory
