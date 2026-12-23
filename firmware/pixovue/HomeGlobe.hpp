#pragma once

#include <cstring>
#include "HomeLand.hpp"
#include "HomeRender.hpp"
#include "InfraWorldData.hpp"

namespace pixovue::home {
// Inverse orthographic projection. Centre slightly southwest of the selected
// country so the marker has room. Unknown locations never get a marker.
inline void globe(Canvas& c,const char* selected) {
  const infra_world::CountryPoint* target=nullptr;
  if(selected)for(const auto& p:infra_world::countries)
    if(std::strcmp(p.country,selected)==0){target=&p;break;}
  constexpr float deg=3.14159265f/180;
  const float lon=target?target->x*.36f-180:125;
  const float lat=target?90-target->y*.3f:15;
  const float lon0=lon-16,lat0=std::clamp(lat-19.f,-65.f,65.f);
  const float s=std::sin(lat0*deg),co=std::cos(lat0*deg);
  constexpr int r=187,cx=952,cy=295;
  for(int y=-r;y<=r;++y) {
    const int half=int(std::sqrt(float(r*r-y*y)));
    c.rect(cx-half,cy+y,half*2+1,1,mix(rgb(0x274968),rgb(0x142b45),float(y+r)/(2*r)));
  }
  for(int j=-r+1;j<r;j+=7) {
    c.renderCheckpoint();
    const float y=-float(j)/r;
    for(int i=-r+1;i<r;i+=7) {
      const float x=float(i)/r,q=1-x*x-y*y;
      if(q<=0)continue;
      const float z=std::sqrt(q);
      const int row=int(90-std::asin(std::clamp(y*co+z*s,-1.f,1.f))/deg);
      const int col=int(540+lon0+std::atan2(x,z*co-y*s)/deg)%360;
      if(row>=0 && row<180 && (land[row*45+col/8] & (1<<(col%8))))
        c.circle({cx+i,cy+j},2,mix(rgb(0x48718f),rgb(0x86bbde),z));
    }
  }
  if(!target)return;
  const float phi=lat*deg,dl=(lon-lon0)*deg;
  const Point marker{cx+int(r*std::cos(phi)*std::sin(dl)),
                     cy-int(r*(co*std::sin(phi)-s*std::cos(phi)*std::cos(dl)))};
  c.circle(marker,21,rgb(0x41739c));
  c.circle(marker,13,rgb(0x74b2e4));
  c.circle(marker,7,ink);
}
} // namespace pixovue::home
