#pragma once
#include "ClassicHomeCharts.hpp"

namespace pixovue::observatory {
inline std::string temperatureText(float value) {
  return number(value,value==std::round(value)?0:1);
}

inline int measure(std::string_view value,int px) {return home::advance(value,px);}

inline int fitSize(std::string_view value,int px,int width) {
  const int advance=measure(value,px);
  if(advance<=width)return px;
  px=std::max(16,px*width/advance);
  while(px>16&&measure(value,px)>width)--px;
  return px;
}

inline void label(Canvas& c,int x,int baseline,int width,std::string_view value,int px,Color color,
                  bool center=false,bool right=false) {
  if(value.empty()||width<1)return;
  const int anchor=x+(center?width/2:right?width:0);
  const int size=fitSize(value,px,width);
  if(size<=16&&measure(value,size)>width) {
    const auto fit=uitext::fitText(value,width,size,size,0);
    c.text(anchor,baseline,size,fit.value,color,right,center);
  }else c.text(anchor,baseline,size,value,color,right,center);
}

inline void header(Canvas& c,const Palette& p,bool portrait,std::string_view title,
                   std::string_view subtitle,bool warning=false,bool detail=false) {
  const int width=portrait?704:1184;
  const int left=detail?184:48;
  const int available=width-(left-48);
  c.fill(p.bg);
  label(c,left,65,available-300,title,32,p.ink);
  label(c,left,104,available,subtitle,23,warning?p.warn:p.muted);
  c.rect(48,123,width,1,p.rule);
}

inline void footer(Canvas& c,const Palette& p,bool portrait,bool banner,std::string_view text) {
  const int width=portrait?704:1184;
  const int y=portrait?(banner?1211:1232):748;
  if(portrait&&!banner&&measure(text,17)>width) {
    const auto lines=uitext::wrapPixels(text,width,17,2);
    for(size_t i=0;i<lines.size();++i)label(c,48,y+int(i)*22,width,lines[i],17,p.faint);
  }else label(c,48,y,width,text,17,p.faint);
}

inline Point polar(Point center,float radius,float degrees) {
  const float radians=degrees*.01745329252f;
  return {center.x+int(std::lround(radius*std::sin(radians))),
          center.y-int(std::lround(radius*std::cos(radians)))};
}

inline void emptyState(Canvas& c,const Palette& p,bool portrait,
                       std::string_view headline,std::string_view message) {
  const int w=portrait?704:1184;
  const Point center{48+w/2,portrait?417:290};
  auto a=polar(center,52,112);
  for(int angle=116;angle<=428;angle+=4) {
    const auto b=polar(center,52,angle);
    c.line(a,b,p.accent,3);
    a=b;
  }
  c.line({center.x-15,center.y},{center.x+15,center.y},p.muted,3);
  label(c,48,center.y+155,w,headline,49,p.ink,true);
  const auto lines=uitext::wrapPixels(message,w-40,26,4);
  for(size_t i=0;i<lines.size();++i)
    label(c,68,center.y+215+int(i)*38,w-40,lines[i],26,p.muted);
}

inline void metric(Canvas& c,const Palette& p,int x,int y,int w,std::string_view caption,
                   std::string_view value,Color color) {
  label(c,x,y,w,caption,22,p.muted);
  label(c,x,y+54,w,value,42,color);
}

inline void hero(Canvas& c,const Palette& p,int x,int y,int w,std::string_view value,
                 std::string_view unit,int px) {
  const int gap=unit.empty()?0:18;
  const int room=w-gap-measure(unit,36);
  const int size=fitSize(value,px,room);
  label(c,x,y,room,value,size,p.ink);
  if(!unit.empty())label(c,x+measure(value,size)+gap,y-3,w-room-gap,unit,36,p.muted);
}

inline void action(Canvas& c,const Palette& p,int x,int y,int w,int h,std::string_view name,bool active=false) {
  c.rect(x,y,w,active?3:1,active?p.accent:p.rule);
  label(c,x+5,y+h/2+10,w-10,name,23,active?p.accent:p.muted,true);
}

inline constexpr home::Rect detailAction(bool portrait,int column) {
  const int span=portrait?704:1184;
  const int left=column*span/3;
  return {48+left,portrait?1095:649,(column+1)*span/3-left,56};
}
inline void detailActions(Canvas& c,const Palette& p,bool portrait,bool pages=true) {
  for(int i=0;i<3;++i){
    const auto b=detailAction(portrait,i);
    c.rect(b.x,b.y,b.w,1,p.rule);
    if(pages&&i)c.rect(b.x,b.y+9,1,b.h-18,p.rule);
    if(pages||i==1)label(c,b.x+4,b.y+37,b.w-8,i==0?"前へ":i==1?"戻る":"次へ",23,p.accent,true);
  }
}

inline void dial(Canvas& c,const Palette& p,Point center,int radius) {
  // A stroked rim avoids painting the entire interior twice.
  auto a=polar(center,radius,0);
  for(int i=1;i<=120;++i) {
    const auto b=polar(center,radius,i*3);
    c.line(a,b,p.rule,1);
    if(i%2==0) {
      const bool major=i%10==0;
      c.line(polar(center,radius-(major?16:8),i*3),b,major?p.accent:p.rule,major?2:1);
    }
    a=b;
  }
}

inline void dashed(Canvas& c,Point a,Point b,Color color,int thickness) {
  const int dx=b.x-a.x,dy=b.y-a.y;
  const int length=std::max(1,int(std::lround(std::sqrt(float(dx*dx+dy*dy)))));
  const auto at=[&](int i){return Point{a.x+dx*i/length,a.y+dy*i/length};};
  for(int i=0;i<length;i+=11)c.line(at(i),at(std::min(i+5,length)),color,thickness);
}
} // namespace pixovue::observatory
