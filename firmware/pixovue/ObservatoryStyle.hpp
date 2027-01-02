#pragma once
#include "ClassicHomeCharts.hpp"

namespace pixovue::observatory {
struct Palette {
  Color bg,ink,muted,faint,accent,secondary,rule,soft,warn,alert,danger;
};

inline bool nightSky(const Data& d) {
  return d.daylightKnown?!d.daylight:d.minuteOfDay<360||d.minuteOfDay>=1200;
}

inline Palette palette(const Data& d) {
  // The existing daytime theme uses a lighter blue field with light text.
  // Keep enough contrast for the independently restored device status.
  if(d.theme==Theme::Light||(d.theme==Theme::Auto&&!nightSky(d)))
    return {rgb(0x193743),rgb(0xfffdf5),rgb(0xd6e3df),rgb(0xb5cbd0),rgb(0xefd09a),
            rgb(0xa4decc),rgb(0x4c6c72),rgb(0x274953),rgb(0xffd49e),rgb(0xffb3ad),rgb(0x38262a)};
  return {rgb(0x0b1112),rgb(0xf1f0e9),rgb(0xbcc7c1),rgb(0x9daaa2),rgb(0xd4b887),
          rgb(0x93c0b2),rgb(0x344540),rgb(0x20302b),rgb(0xe8c18d),rgb(0xff9d96),rgb(0x25191a)};
}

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
                   std::string_view subtitle,bool warning=false) {
  const int width=portrait?704:1184;
  c.fill(p.bg);
  label(c,48,65,width-300,title,32,p.ink);
  label(c,48,104,width,subtitle,23,warning?p.warn:p.muted);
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
