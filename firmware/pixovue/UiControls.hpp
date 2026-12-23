#pragma once
#include "HomeRender.hpp"
#include "render.hpp"

namespace pixovue::controls {
struct Palette {
  Color background, panel, ink, muted, accent, grid, sea, land;
  bool dark = false;
};
inline Palette palette(bool dark) {
  // Detail pages share the home screen's navy visual system in both themes.
  if (dark) return {rgb(0x101923), rgb(0x14212d), home::ink, home::muted,
                    home::normal, rgb(0x293b49), rgb(0x132a3d), rgb(0x345265),true};
  return {rgb(0x111f30), rgb(0x17293a), home::ink, home::muted,
          home::normal, rgb(0x293f50), rgb(0x142d3e), rgb(0x3b5b6a),false};
}
struct Rect {
  int x, y, w, h;
  bool contains(int px, int py) const { return px >= x && px < x+w && py >= y && py < y+h; }
};
inline constexpr Rect tabs{32, 700, 1216, 52};

inline Rect rowButton(Rect row,int index,int count,int gap=6) {
  if(count<=0||index<0||index>=count)return {row.x,row.y,0,row.h};
  gap=std::max(0,gap);
  const int buttonSpace=std::max(0,row.w-gap*(count-1));
  const int base=buttonSpace/count,remainder=buttonSpace%count;
  const int x=row.x+index*(base+gap)+std::min(index,remainder);
  return {x,row.y,base+(index<remainder?1:0),row.h};
}
inline int rowButtonAt(Rect row,int x,int y,int count,int gap=6) {
  for(int index=0;index<count;++index)if(rowButton(row,index,count,gap).contains(x,y))return index;
  return -1;
}

inline void heading(Canvas& c, const Palette& p, const char* title, const char* subtitle, home::Tone tone=home::Tone::Blue) {
  home::background(c,tone,p.dark);
  // The close control owns x=32..160, y=16..84 on every detail screen.
  std::string_view localTitle(title);
  if(const auto slash=localTitle.find(" / ");slash!=std::string_view::npos)localTitle=localTitle.substr(0,slash);
  home::label(c,184,54,410,localTitle,34,p.ink);
  home::label(c,184,86,930,subtitle,20,p.muted);
}
using FittedText = uitext::FittedText;
using uitext::utf8ScalarLength;
using uitext::conservativeTextAdvance;
using uitext::fitText;
inline void button(Canvas& c, const Palette& p, Rect b, const char* label, bool selected) {
  home::surface(c,b.x,b.y,b.w,b.h,selected?p.accent:rgb(0x263c52));
  const auto fitted=fitText(label,b.w,b.h>=52?27:22);
  c.text(b.x+b.w/2, b.y+b.h/2+fitted.size/3, fitted.size, fitted.value, selected ? rgb(0x10252b) : p.ink, false, true);
}
template <size_t N>
inline void tabBar(Canvas& c, const Palette& p, const char* const (&labels)[N], int selected) {
  for (size_t i = 0; i < N; ++i)
    button(c,p,rowButton(tabs,int(i),int(N)), labels[i], int(i)==selected);
}
inline int tabAt(int x,int y,int count) {
  return rowButtonAt(tabs,x,y,count);
}
} // namespace pixovue::controls
