#pragma once

#include <algorithm>
#include <cmath>

namespace pixovue::equalearth {

// Spherical Equal Earth projection (Šavrič, Patterson and Jenny, 2018).
// https://proj.org/en/stable/operations/projections/eqearth.html
inline constexpr double pi=3.14159265358979323846;
inline constexpr double radians=pi/180.0;
inline constexpr double a1=1.340264,a2=-0.081106,a3=0.000893,a4=0.003796;
inline constexpr double m=0.86602540378443864676;
inline constexpr double maxX=pi/(m*a1),maxY=1.3173627591574;

struct Row {double latitude=0,north=0,longitudeScale=0;};

inline double northing(double theta){
  const double t2=theta*theta,t6=t2*t2*t2;
  return theta*(a1+a2*t2+t6*(a3+a4*t2));
}
inline double derivative(double theta){
  const double t2=theta*theta,t6=t2*t2*t2;
  return a1+3*a2*t2+t6*(7*a3+9*a4*t2);
}
inline Row atLatitude(double latitude){
  latitude=std::clamp(latitude,-90.0,90.0);
  const double theta=std::asin(m*std::sin(latitude*radians));
  return {latitude,northing(theta),std::cos(theta)/(m*derivative(theta))};
}
inline Row atNorthing(double north){
  north=std::clamp(north,-maxY,maxY);
  double theta=north/a1;
  for(int i=0;i<8;++i){
    const double delta=(northing(theta)-north)/derivative(theta);
    theta-=delta;
    if(std::abs(delta)<1e-11)break;
  }
  const double latitude=std::asin(std::clamp(std::sin(theta)/m,-1.0,1.0))/radians;
  return {latitude,north,std::cos(theta)/(m*derivative(theta))};
}
struct Viewport {
  double centerX=0,centerY=0,scale=0;
  Viewport(int width,int height):centerX((width-1)/2.0),centerY((height-1)/2.0),
      scale(std::min(centerX/maxX,centerY/maxY)){}
  double x(const Row& row,double longitude)const{
    return centerX+std::clamp(longitude,-180.0,180.0)*radians*row.longitudeScale*scale;
  }
  double y(const Row& row)const{return centerY-row.north*scale;}
  bool rowAt(double pixelY,Row& row)const{
    if(scale<=0)return false;
    const double north=(centerY-pixelY)/scale;
    if(std::abs(north)>maxY)return false;
    row=atNorthing(north);return true;
  }
};
} // namespace pixovue::equalearth
