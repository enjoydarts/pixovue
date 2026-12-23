#pragma once
#include "HomeLayout.hpp"
#include "UiText.hpp"
#include "render.hpp"

namespace pixovue::home {
enum class Tone { Sky, Green, Finance, Blue };
inline constexpr Color ink{251,250,246}, muted{182,195,204}, normal{168,226,196},
                       caution{255,212,158}, issue{255,184,155}, info{165,218,254};

inline void background(Canvas& c,Tone tone,bool dark=false) {
  struct ThemeColors { unsigned top,mid,bottom,light; };
  constexpr ThemeColors colors[]={
    {0x1b354d,0x182d42,0x101e2e,0xa7b9c3},
    {0x192c30,0x172829,0x0f1e22,0x528e79},
    {0x282936,0x202332,0x131924,0x986950},
    {0x182941,0x122239,0x0e1929,0x4379b6}
  };
  const auto& theme=colors[static_cast<int>(tone)];
  const auto base=[dark](unsigned color){return colorF(mix(rgb(color),rgb(0x04080e),dark?.38f:0.f));};
  GradientOptions options;
  options.glowColor=rgb(theme.light);
  options.glowStrength=dark?.14f:.34f;
  c.gradientRect(0,0,1280,800,{{0,base(theme.top)},{.53f,base(theme.mid)},{1,base(theme.bottom)}},options);
}
inline void label(Canvas& c,int x,int y,int width,std::string_view value,int size=28,Color color=muted) {
  auto fitted=uitext::fitText(value,width,size,std::min(18,size),0);
  c.text(x,y,fitted.size,fitted.value,color);
}
inline void drawClose(Canvas& c) {
  const auto r=closeRegion;
  c.rect(r.x,r.y,r.w,r.h,rgb(0x263546));
  c.rect(r.x,r.y,r.w,1,rgb(0x526575));
  c.text(r.x+r.w/2,r.y+r.h/2+9,21,"閉じる",ink,false,true);
}
inline void header(Canvas& c,std::string_view title,std::string_view subtitle) {
  label(c,edge,87,750,title,36,ink);
  label(c,edge,131,750,subtitle,24);
}
inline int advance(std::string_view text,int size) {
  using Font=aa::SmoothFont;
  if(size>=100){
    const auto m=Font::measureScaled(text,size,Font::kClockSize);
    if(m.complete)return m.advance;
  }
  const auto m=Font::measureScaled(text,size,Font::kUiSize);
  return m.complete?m.advance:uitext::conservativeTextAdvance(text,size);
}
inline int metric(Canvas& c,std::string_view value,std::string_view unit,int x=edge,int baseline=370,
                  int width=590,int size=208,Color color=ink) {
  const bool degree=unit=="°";
  const int unitSize=degree?size/2:std::clamp(size/4,20,46);
  const int gap=unit.empty()?0:14;
  const int available=width-advance(unit,unitSize)-gap;
  int span=advance(value,size);
  while(span>available&&size>18){
    size=std::max(18,std::min(size-1,size*available/std::max(1,span)));
    span=advance(value,size);
  }
  c.text(x,baseline,size,value,color);
  if(!unit.empty())c.text(x+span+gap,degree?baseline-size/3:baseline+unitSize/9,unitSize,unit,degree?ink:muted);
  return x+span+gap+advance(unit,unitSize);
}
inline void divider(Canvas& c,int y=505){c.alphaRect(edge,y,contentWidth,2,muted,55);}
inline void footer(Canvas& c,std::string_view value,bool notification=false){
  const int baseline=notification?739:757;
  if(advance(value,20)<=995){c.text(edge,baseline,20,value,muted);return;}
  const auto pos=value.find(" https://");
  if(pos!=std::string_view::npos){
    label(c,edge,baseline-26,1120,value.substr(0,pos),20);
    label(c,edge,baseline,995,value.substr(pos+1),20);
  }else paragraph(c,edge,baseline-26,18,990,2,std::string(value),muted);
}
inline void columnSeparator(Canvas& c,int i,int count) {
  if(i>0)c.alphaRect(columnRect(i,count).x-16,554,2,116,muted,36);
}
inline void column(Canvas& c,int i,int count,std::string_view name,std::string_view value,
                   std::string_view detail={},Color color=ink){
  const auto rect=columnRect(i,count);
  columnSeparator(c,i,count);
  label(c,rect.x,584,rect.w-32,name,28);
  label(c,rect.x,detail.empty()?665:644,rect.w-32,value,detail.empty()?46:36,color);
  if(!detail.empty())label(c,rect.x,690,rect.w-32,detail,22);
}
} // namespace pixovue::home
