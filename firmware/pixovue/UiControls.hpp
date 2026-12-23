#pragma once
#include "render.hpp"

namespace pixovue::controls {
struct Palette {
  Color background, panel, ink, muted, accent, grid, sea, land;
};
inline Palette palette(bool dark) {
  // The established Ambient/Indoor/Infrastructure scenes retain a subdued
  // navy surface during daytime, including the automatic/light theme.
  if (dark) return {rgb(0x101923), rgb(0x182835), rgb(0xeaf5fe), rgb(0xb1c3d2),
                    rgb(0x73e2bf), rgb(0x354959), rgb(0x132a3d), rgb(0x345265)};
  return {rgb(0x152a39), rgb(0x203949), rgb(0xe4edf5), rgb(0xb1c3d2),
          rgb(0x73e2bf), rgb(0x344b5c), rgb(0x142d3e), rgb(0x3b5b6a)};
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

inline void heading(Canvas& c, const Palette& p, const char* title, const char* subtitle) {
  c.fill(p.background);
  c.text(32, 51, 36, title, p.ink);
  c.text(32, 86, 20, subtitle, p.muted);
}
using FittedText = uitext::FittedText;
using uitext::utf8ScalarLength;
using uitext::conservativeTextAdvance;
using uitext::fitText;
inline void button(Canvas& c, const Palette& p, Rect b, const char* label, bool selected) {
  c.rect(b.x, b.y, b.w, b.h, selected ? p.accent : p.grid);
  const auto fitted=fitText(label,b.w);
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
