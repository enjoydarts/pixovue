#pragma once
#include "HomeLayout.hpp"
#include "UiText.hpp"
#include "render.hpp"

namespace pixovue::home {
inline void label(Canvas& c,int x,int y,int width,std::string_view value,int size=28,Color color=muted) {
  auto fitted=uitext::fitText(value,width,size,std::min(18,size),0);
  c.text(x,y,fitted.size,fitted.value,color);
}
inline void surface(Canvas& c,int x,int y,int w,int h,Color fill,int radius=8) {
  const int r=std::min({radius,w/2,h/2});
  if(r<1){c.rect(x,y,w,h,fill);return;}
  c.rect(x+r,y,w-2*r,h,fill);
  c.rect(x,y+r,w,h-2*r,fill);
  for(int cx:{x+r,x+w-r-1})for(int cy:{y+r,y+h-r-1})c.circle({cx,cy},r,fill);
}
// Keep the active portrait tab distinguishable when the accent hue is hard to see.
template<class Box>
inline void portraitSelection(Canvas& c,const Box& box,Color color) {
  c.rect(box.x+box.w/2-20,box.y+box.h-8,40,4,color);
}
inline void sectionTitle(Canvas& c,std::string_view title) {
  c.rect(32,52,5,35,normal);
  label(c,56,86,820,title,38,ink);
}
inline void drawClose(Canvas& c) {
  const auto r=closeRegion;
  const int mid=r.y+r.h/2;
  surface(c,r.x,r.y,r.w,r.h,rgb(0x304b60),12);
  c.line({r.x+30,mid-10},{r.x+20,mid},ink,3);
  c.line({r.x+20,mid},{r.x+30,mid+10},ink,3);
  c.text(r.x+79,mid+9,22,"閉じる",ink,false,true);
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
  const auto lines=uitext::wrapPixels(value,contentWidth-132,20,2);
  if(lines.empty())return;
  const int first=baseline-(int(lines.size())-1)*26;
  for(size_t i=0;i<lines.size();++i)
    c.text(edge,first+int(i)*26,20,lines[i],muted);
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
