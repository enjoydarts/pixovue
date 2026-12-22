#include <cassert>
#include <cmath>
#include "../firmware/pixovue/DisasterMap.hpp"
using namespace pixovue::disaster_map;
int main(){
  GeoPoint tokyo{35.6812,139.7671};
  assert(std::abs(greatCircleKm(tokyo,tokyo))<1e-9);
  assert(std::abs(greatCircleKm({0,0},{0,1})-111.195)<0.02);
  assert(extentForDistance(50)==InitialExtent::Municipality);
  assert(extentForDistance(50.001)==InitialExtent::Prefecture);
  assert(extentForDistance(150)==InitialExtent::Prefecture);
  assert(extentForDistance(150.001)==InitialExtent::Region);
  assert(extentForDistance(400)==InitialExtent::Region);
  assert(extentForDistance(400.001)==InitialExtent::National);
  GeoPoint representativePoint{};
  assert(representative("0410001",0,representativePoint));
  assert(!representative("9999999",0,representativePoint));
  std::vector<uint32_t> coastCodes;
  for(const auto& path:assets::paths){
    assert(path.count>=2&&path.offset+path.count<=sizeof(assets::vertices)/sizeof(assets::vertices[0]));
    if(path.kind==2)coastCodes.push_back(path.code);
  }
  std::sort(coastCodes.begin(),coastCodes.end());
  coastCodes.erase(std::unique(coastCodes.begin(),coastCodes.end()),coastCodes.end());
  assert(coastCodes.size()==67); // 66 forecast codes and 000 unclassified coastline.
  const std::vector<GeoPoint> pts{{35,139},{36,140}};
  auto b=boundsOf(pts,1);
  assert(b.south==34&&b.north==37&&b.west==138&&b.east==141);
  assert(contains(b,{35,139})&&!contains(b,{38,139}));
  // Offshore epicenters must not hide observed islands from the initial view.
  Viewport offshore;
  GeoPoint torishima{29.4,141.7},ogasawara{};
  assert(municipalityRepresentative("1342100",ogasawara));
  automatic(offshore,nullptr,&torishima,{ogasawara},736./465.);
  assert(contains(offshore.bounds,torishima)&&contains(offshore.bounds,ogasawara));
  assert(landBoundsCoverage(offshore.bounds)>=.02);
  assert(offshore.bounds.south<=24&&offshore.bounds.north>=45);
  Viewport beyondJapan;GeoPoint distantEpicenter{10,160};automatic(beyondJapan,nullptr,&distantEpicenter,{ogasawara},736./465.);
  assert(contains(beyondJapan.bounds,distantEpicenter)&&contains(beyondJapan.bounds,ogasawara));
  bool observedLandInView=false;
  for(const auto& path:assets::paths)if(path.kind==0&&path.code==1342100&&intersects(offshore.bounds,path))observedLandInView=true;
  assert(observedLandInView);
  Viewport nearbyLocal;GeoPoint local{35.6812,139.7671},quakeNearby{35.0,140.0};
  automatic(nearbyLocal,&local,&quakeNearby,{quakeNearby},736./465.);
  assert(contains(nearbyLocal.bounds,local));
  Viewport distantLocal;automatic(distantLocal,&local,&torishima,{ogasawara},736./465.);
  assert(contains(distantLocal.bounds,torishima)&&contains(distantLocal.bounds,ogasawara));
  assert(shouldRefitOnDetailChange(offshore));
  offshore.mode=Mode::Manual;assert(!shouldRefitOnDetailChange(offshore));
  offshore.mode=Mode::Current;assert(!shouldRefitOnDetailChange(offshore));
  offshore.mode=Mode::National;assert(!shouldRefitOnDetailChange(offshore));
  Viewport v; fit(v,pts,1); assert(v.bounds.south==34);
  pan(v,3,-2); auto old=v.bounds; fit(v,{{0,0}}); assert(v.bounds.south==old.south);
  zoom(v,2); assert(v.zoom==2&&v.mode==Mode::Manual);
}
