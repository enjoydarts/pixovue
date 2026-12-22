#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
#include <string>
#include "render.hpp"
#include "DisasterMapData.hpp"

namespace pixovue::disaster_map {
constexpr double kEarthRadiusKm=6371.0088;
struct GeoPoint {double latitude=0,longitude=0;};
struct ScreenPoint {double x=0,y=0;};
struct Bounds {double south=20,west=122,north=46,east=154;};
struct Rect {int x,y,w,h;};
enum class InitialExtent {Municipality,Prefecture,Region,National};
enum class Mode {Automatic,Current,National,Manual};
inline bool valid(GeoPoint p){return std::isfinite(p.latitude)&&std::isfinite(p.longitude)&&std::abs(p.latitude)<=90&&std::abs(p.longitude)<=180;}
inline double greatCircleKm(GeoPoint a,GeoPoint b){if(!valid(a)||!valid(b))return NAN;constexpr double rad=3.14159265358979323846/180.;double p1=a.latitude*rad,p2=b.latitude*rad,dp=(b.latitude-a.latitude)*rad,dl=(b.longitude-a.longitude)*rad;double h=std::sin(dp/2)*std::sin(dp/2)+std::cos(p1)*std::cos(p2)*std::sin(dl/2)*std::sin(dl/2);return 2*kEarthRadiusKm*std::asin(std::sqrt(std::clamp(h,0.,1.)));}
inline InitialExtent extentForDistance(double km){return !std::isfinite(km)||km>400?InitialExtent::National:km<=50?InitialExtent::Municipality:km<=150?InitialExtent::Prefecture:InitialExtent::Region;}
inline bool contains(Bounds b,GeoPoint p){return valid(p)&&p.latitude>=b.south&&p.latitude<=b.north&&p.longitude>=b.west&&p.longitude<=b.east;}
inline Bounds boundsOf(const std::vector<GeoPoint>& pts,double padding=0){Bounds b{90,180,-90,-180};for(auto p:pts)if(valid(p)){b.south=std::min(b.south,p.latitude);b.north=std::max(b.north,p.latitude);b.west=std::min(b.west,p.longitude);b.east=std::max(b.east,p.longitude);}if(b.south>b.north)return {-90,-180,90,180};return {std::max(-90.,b.south-padding),std::max(-180.,b.west-padding),std::min(90.,b.north+padding),std::min(180.,b.east+padding)};}
inline bool representative(const char* code,uint8_t kind,GeoPoint& out){if(!code||!*code)return false;char* tail=nullptr;auto id=strtoul(code,&tail,10);if(!tail||*tail)return false;for(const auto& p:assets::representatives)if(p.kind==kind&&p.code==id){out={p.lat/10000.,p.lon/10000.};return true;}return false;}
inline bool municipalityRepresentative(const char* code,GeoPoint& out){return representative(code,1,out)||representative(code,0,out);}
inline ScreenPoint project(GeoPoint p,Bounds b,int w,int h){double dx=std::max(1e-9,b.east-b.west),dy=std::max(1e-9,b.north-b.south);return {(p.longitude-b.west)*w/dx,(b.north-p.latitude)*h/dy};}
struct Viewport {Bounds bounds{};Mode mode=Mode::Automatic;double zoom=1,panX=0,panY=0;};
inline bool shouldRefitOnDetailChange(const Viewport& v){return v.mode==Mode::Automatic;}
inline Bounds centered(GeoPoint p,double spanKm,double aspect){double half=spanKm/222.,lon=half/std::max(.4,std::cos(p.latitude*3.14159265358979323846/180.))*aspect;return {p.latitude-half,p.longitude-lon,p.latitude+half,p.longitude+lon};}
inline void fit(Viewport& v,const std::vector<GeoPoint>& points,double padding=1){if(v.mode==Mode::Automatic)v.bounds=boundsOf(points,padding);}
inline Bounds withAspect(Bounds b,double aspect){
 const double lat=std::max(1e-9,b.north-b.south),lon=std::max(1e-9,b.east-b.west);
 const double target=std::max(.1,aspect);
 if(lon/lat<target){const double extra=(lat*target-lon)/2;b.west-=extra;b.east+=extra;}
 else{const double extra=(lon/target-lat)/2;b.south-=extra;b.north+=extra;}
 return b;
}
inline double landBoundsCoverage(Bounds b){
 const double area=std::max(1e-9,(b.north-b.south)*(b.east-b.west));double covered=0;
 for(const auto& path:assets::paths){if(path.kind!=0)continue;const double south=std::max(b.south,path.south/10000.),north=std::min(b.north,path.north/10000.);const double west=std::max(b.west,path.west/10000.),east=std::min(b.east,path.east/10000.);if(north>south&&east>west)covered+=(north-south)*(east-west);}
 return covered/area;
}
inline void automatic(Viewport& v,const GeoPoint* local,const GeoPoint* epicenter,const std::vector<GeoPoint>& nearby,double aspect){
 v.mode=Mode::Automatic;v.zoom=1;v.panX=v.panY=0;v.bounds={20,122,46,154};
 if(!nearby.empty()){
  auto observed=nearby;
  if(epicenter&&valid(*epicenter))observed.push_back(*epicenter);
  if(local&&valid(*local)&&(!epicenter||!valid(*epicenter)||greatCircleKm(*local,*epicenter)<=400))observed.push_back(*local);
  v.bounds=withAspect(boundsOf(observed,.5),aspect);
 }else if(local&&epicenter&&valid(*epicenter)&&valid(*local)){
  const auto extent=extentForDistance(greatCircleKm(*local,*epicenter));if(extent==InitialExtent::National)return;
  const double span=extent==InitialExtent::Municipality?90:extent==InitialExtent::Prefecture?240:600;
  GeoPoint center{(local->latitude+epicenter->latitude)/2,(local->longitude+epicenter->longitude)/2};v.bounds=centered(center,span,aspect);
 }else if(epicenter&&valid(*epicenter)&&epicenter->latitude>=20&&epicenter->latitude<=46&&epicenter->longitude>=122&&epicenter->longitude<=154)v.bounds=centered(*epicenter,500,aspect);
 // Offshore reports can otherwise frame only tiny islands. Use the summed
 // intersecting land-polygon bounding boxes as a cheap context estimate; when
 // they cover under 2%, widen to Japan's context while preserving all points
 // already in the automatic viewport. User-selected view modes are untouched.
 if(landBoundsCoverage(v.bounds)<.02){const auto old=v.bounds;v.bounds=withAspect({std::min(20.,old.south),std::min(122.,old.west),std::max(46.,old.north),std::max(154.,old.east)},aspect);}
}
inline void pan(Viewport& v,double dx,double dy){v.mode=Mode::Manual;v.panX+=dx;v.panY+=dy;}
inline void zoom(Viewport& v,double factor){if(std::isfinite(factor)&&factor>0){v.zoom=std::clamp(v.zoom*factor,.5,32.);v.mode=Mode::Manual;}}
inline Bounds effective(const Viewport& v,int w,int h){double lon=(v.bounds.east-v.bounds.west)/v.zoom,lat=(v.bounds.north-v.bounds.south)/v.zoom;double centerLon=(v.bounds.east+v.bounds.west)/2-v.panX*lon/w,centerLat=(v.bounds.south+v.bounds.north)/2+v.panY*lat/h;return {centerLat-lat/2,centerLon-lon/2,centerLat+lat/2,centerLon+lon/2};}
inline bool segment(ScreenPoint& a,ScreenPoint& b,int w,int h){double dx=b.x-a.x,dy=b.y-a.y,t0=0,t1=1;const double p[]={-dx,dx,-dy,dy},q[]={a.x,w-1-a.x,a.y,h-1-a.y};for(int i=0;i<4;++i){if(std::abs(p[i])<1e-9){if(q[i]<0)return false;continue;}double u=q[i]/p[i];if(p[i]<0)t0=std::max(t0,u);else t1=std::min(t1,u);if(t0>t1)return false;}const auto old=a;a={old.x+t0*dx,old.y+t0*dy};b={old.x+t1*dx,old.y+t1*dy};return true;}
inline void clippedLine(Canvas& c,Rect r,ScreenPoint a,ScreenPoint b,Color color,int width){if(segment(a,b,r.w,r.h))c.line({r.x+int(a.x),r.y+int(a.y)},{r.x+int(b.x),r.y+int(b.y)},color,width);}
inline void fillPolygon(Canvas& c,Rect r,const std::vector<ScreenPoint>& polygon,Color color){if(polygon.size()<3)return;double low=r.h,high=0;for(auto p:polygon){low=std::min(low,p.y);high=std::max(high,p.y);}int top=std::max(0,int(std::floor(low))),bottom=std::min(r.h-1,int(std::ceil(high)));std::vector<double> crossings;crossings.reserve(polygon.size());for(int y=top;y<=bottom;++y){crossings.clear();double row=y+.5;for(size_t i=1;i<polygon.size();++i){auto a=polygon[i-1],b=polygon[i];if((a.y<=row&&b.y>row)||(b.y<=row&&a.y>row))crossings.push_back(a.x+(row-a.y)*(b.x-a.x)/(b.y-a.y));if((i&127)==0)c.renderCheckpoint();}std::sort(crossings.begin(),crossings.end());for(size_t i=1;i<crossings.size();i+=2){int x0=std::clamp(int(std::ceil(crossings[i-1])),0,r.w),x1=std::clamp(int(std::floor(crossings[i]))+1,0,r.w);if(x1>x0)c.rect(r.x+x0,r.y+y,x1-x0,1,color);}if((y&7)==0)c.renderCheckpoint();}}
inline bool intersects(Bounds b,const assets::Path& p){return p.south/10000.<=b.north&&p.north/10000.>=b.south&&p.west/10000.<=b.east&&p.east/10000.>=b.west;}
struct Coast {uint32_t code;int severity;};
inline Color coastColor(int severity){return severity>=3?rgb(0xd394ff):severity==2?rgb(0xf16b6d):rgb(0xffda66);}
inline void renderBase(Canvas& c,const Viewport& v,Rect rect,const std::vector<Coast>& coasts={},uint32_t warningArea=0,int warningSeverity=0){
 const auto b=effective(v,rect.w,rect.h);const Color sea=rgb(0x102d46),land=rgb(0x294b5a),border=rgb(0x577482);c.rect(rect.x,rect.y,rect.w,rect.h,sea);std::vector<ScreenPoint> points;
 for(int pass=0;pass<2;++pass)for(const auto& path:assets::paths){if(path.kind!=pass||!intersects(b,path))continue;points.clear();points.reserve(path.count);for(uint32_t i=0;i<path.count;++i){const auto& p=assets::vertices[path.offset+i];points.push_back(project({p.lat/10000.,p.lon/10000.},b,rect.w,rect.h));}fillPolygon(c,rect,points,pass?sea:warningArea&&path.code==warningArea?coastColor(warningSeverity):land);if(pass==0&&b.north-b.south<6)for(size_t i=1;i<points.size();++i)clippedLine(c,rect,points[i-1],points[i],border,1);}
 for(const auto& path:assets::paths){if(path.kind!=2||!intersects(b,path))continue;int severity=0;for(const auto& coast:coasts)if(coast.code==path.code)severity=std::max(severity,coast.severity);if(!severity)continue;for(uint32_t i=1;i<path.count;++i){const auto& a=assets::vertices[path.offset+i-1];const auto& z=assets::vertices[path.offset+i];clippedLine(c,rect,project({a.lat/10000.,a.lon/10000.},b,rect.w,rect.h),project({z.lat/10000.,z.lon/10000.},b,rect.w,rect.h),coastColor(severity),severity==3?7:5);}}
}
inline Color intensityColor(int rank){constexpr uint32_t colors[]={0x9fb4c6,0xb5d2e4,0x66cfe7,0xffd46b,0xf5a54f,0xf17c6d,0xda572e,0xbc365b,0xb46ad9,0x9a5fc3};return rgb(colors[std::clamp(rank,0,9)]);}
inline const char* intensityLabel(int n){constexpr const char* labels[]={"0","1","2","3","4","5弱","5強","6弱","6強","7"};return n>=0&&n<=9?labels[n]:"?";}
struct MapPoint {GeoPoint position;int value=0;unsigned count=1;Color color{255,255,255};};
inline void renderPoints(Canvas& c,const Viewport& v,const std::vector<MapPoint>& points,int x,int y,int w,int h,int radius=18){Rect r{x,y,w,h};auto b=effective(v,w,h);struct Group{int x,y,rank;unsigned count;};std::vector<Group> groups;for(const auto& p:points){if(!contains(b,p.position))continue;auto q=project(p.position,b,w,h);if(q.x<radius||q.x>=w-radius||q.y<radius||q.y>=h-radius)continue;bool found=false;for(auto& g:groups)if(std::abs(g.x-int(q.x))<radius*2&&std::abs(g.y-int(q.y))<radius*2){g.rank=std::max(g.rank,p.value);g.count+=p.count;found=true;break;}if(!found)groups.push_back({int(q.x),int(q.y),p.value,p.count});}for(auto g:groups){c.circle({r.x+g.x,r.y+g.y},radius,intensityColor(g.rank));const int size=g.rank>=5?18:24;c.text(r.x+g.x,r.y+g.y+size/2,size,intensityLabel(g.rank),rgb(0x091927),false,true);if(g.count>1)c.text(r.x+g.x+radius,r.y+g.y+radius,17,std::to_string(g.count),rgb(0xe3f2ff));}}
inline void renderRadius(Canvas& c,const Viewport& v,Rect r,GeoPoint center,double km,Color color,int width=2){
 if(!valid(center)||km<=0||!std::isfinite(km))return;
 const auto b=effective(v,r.w,r.h);constexpr double rad=3.14159265358979323846/180.;const double distance=km/kEarthRadiusKm;
 ScreenPoint previous{};
 for(int i=0;i<=72;++i){
  const double bearing=i*5*rad,lat=center.latitude*rad,lon=center.longitude*rad;
  const double targetLat=std::asin(std::clamp(std::sin(lat)*std::cos(distance)+std::cos(lat)*std::sin(distance)*std::cos(bearing),-1.,1.));
  const double targetLon=lon+std::atan2(std::sin(bearing)*std::sin(distance)*std::cos(lat),std::cos(distance)-std::sin(lat)*std::sin(targetLat));
  const auto current=project({targetLat/rad,targetLon/rad},b,r.w,r.h);if(i)clippedLine(c,r,previous,current,color,width);previous=current;
 }
}
inline void renderMarker(Canvas& c,const Viewport& v,Rect r,GeoPoint point,bool epicenter){auto b=effective(v,r.w,r.h);if(!contains(b,point))return;auto p=project(point,b,r.w,r.h);if(p.x<14||p.y<14||p.x>r.w-14||p.y>r.h-14)return;const Point pos{r.x+int(p.x),r.y+int(p.y)};if(epicenter){c.line({pos.x-13,pos.y-13},{pos.x+13,pos.y+13},rgb(0xff6571),6);c.line({pos.x-13,pos.y+13},{pos.x+13,pos.y-13},rgb(0xff6571),6);}else{c.circle(pos,12,rgb(0xffffff));c.circle(pos,8,rgb(0x278cff));}}
}
