// Host-only visual comparison harness. Output is a PPM at the path in argv[1].
#include "Antialias.hpp"
#include "Quality.hpp"
#include "SmoothFont.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <string>
#include <vector>

using pixovue::quality::ColorF;
using pixovue::quality::Dither;
using pixovue::quality::GradientLut;
using pixovue::quality::Interpolation;
using pixovue::quality::Settings;

struct Image final : pixovue::aa::PixelWriter {
  int w, h;
  std::vector<pixovue::aa::Rgb> p;
  Image(int width,int height):w(width),h(height),p(size_t(width)*height){}
  int width() const override { return w; }
  int height() const override { return h; }
  pixovue::aa::Rgb read(int x,int y) const override { return p[size_t(y)*w+x]; }
  void write(int x,int y,pixovue::aa::Rgb c) override { if(x>=0&&y>=0&&x<w&&y<h)p[size_t(y)*w+x]=c; }
  void fill(int x,int y,int width,int height,pixovue::aa::Rgb c) {
    for(int yy=std::max(y,0);yy<std::min(y+height,h);++yy)
      for(int xx=std::max(x,0);xx<std::min(x+width,w);++xx) write(xx,yy,c);
  }
};
static pixovue::aa::Rgb rgb(ColorF c) {
  return {uint8_t(std::lround(pixovue::quality::clamp01(c.r)*255)),
          uint8_t(std::lround(pixovue::quality::clamp01(c.g)*255)),
          uint8_t(std::lround(pixovue::quality::clamp01(c.b)*255))};
}
static pixovue::aa::Rgb expand565(uint16_t c) {
  const unsigned r=(c>>11)&31,g=(c>>5)&63,b=c&31;
  return {uint8_t((r*255+15)/31),uint8_t((g*255+31)/63),uint8_t((b*255+15)/31)};
}
static void nearestClock(Image& im,int ox,int baselineY) {
  // Approximate the old raster path fairly: rasterize the same Noto sans text
  // at 48px, then enlarge its coverage mask with nearest-neighbor 4x sampling.
  Image source(220,72);
  pixovue::aa::SmoothFont::drawScaled(source,0,58,"12:34",48,240,{255,255,255});
  const int scale=4;
  const int left=ox+22;
  for(int y=0;y<source.h;++y) for(int x=0;x<source.w;++x) {
    const auto coverage=source.read(x,y).r > 48 ? uint8_t(255) : uint8_t(0);
    if(coverage) im.fill(left+x*scale,baselineY-58*scale+y*scale,scale,scale,{232,244,255});
  }
}
static void hardCircle(Image& im,int cx,int cy,int radius,pixovue::aa::Rgb color) {
  for(int y=cy-radius;y<=cy+radius;++y) for(int x=cx-radius;x<=cx+radius;++x)
    if((x-cx)*(x-cx)+(y-cy)*(y-cy)<=radius*radius) im.write(x,y,color);
}
static void hardLine(Image& im,int x0,int y0,int x1,int y1,int width,pixovue::aa::Rgb color) {
  int dx=std::abs(x1-x0), sx=x0<x1?1:-1, dy=-std::abs(y1-y0), sy=y0<y1?1:-1, err=dx+dy;
  for(;;) { im.fill(x0-width/2,y0-width/2,width,width,color); if(x0==x1&&y0==y1) break; const int e2=2*err;
    if(e2>=dy){err+=dy;x0+=sx;} if(e2<=dx){err+=dx;y0+=sy;} }
}
int main(int argc,char**argv) {
  if(argc!=2) return 2;
  constexpr int W=1280,H=800,P=640;
  Image im(W,H);
  const std::vector<pixovue::quality::Stop> stops{{0,{0.012f,0.019f,0.035f,1}},
    {0.48f,{0.035f,0.075f,0.14f,1}}, {1,{0.20f,0.27f,0.39f,1}}};
  GradientLut high(stops,Interpolation::OKLab,1024);
  GradientLut coarse(stops,Interpolation::SRgb,96);
  Settings q; q.dithering=false; q.dither=Dither::Off;
  for(int y=0;y<H;++y) {
    const ColorF c=high.sample(float(y)/float(H-1));
    for(int x=P;x<W;++x) im.write(x,y,rgb(c));
    if(y%8==0) {
      const auto band=coarse.sample(float(y)/float(H-1));
      const auto quantized=expand565(pixovue::quality::packRgb565(band,0,y,q));
      im.fill(0,y,P,std::min(8,H-y),quantized);
    }
  }
  nearestClock(im,0,535);
  hardCircle(im,510,160,81,{248,202,118});
  hardCircle(im,527,142,75,{30,54,86});
  hardLine(im,72,620,530,567,5,{117,226,191});
  hardLine(im,62,687,190,632,3,{165,190,221});
  hardLine(im,190,632,321,660,3,{165,190,221});
  hardLine(im,321,660,545,600,3,{165,190,221});
  pixovue::aa::SmoothFont::drawScaled(im,P+22,535,"12:34",192,240,{232,244,255});
  pixovue::aa::line(im,P+72,620,P+530,567,5,{117,226,191});
  pixovue::aa::circle(im,P+510,160,81,{248,202,118});
  pixovue::aa::circle(im,P+527,142,75,{30,54,86}); // crescent cutout
  pixovue::aa::line(im,P+62,687,P+190,632,3,{165,190,221});
  pixovue::aa::line(im,P+190,632,P+321,660,3,{165,190,221});
  pixovue::aa::line(im,P+321,660,P+545,600,3,{165,190,221});
  // Native Japanese atlas sample on the high-quality side.
  pixovue::aa::SmoothFont::drawText(im,P+46,733,"高精細描画",32,{205,220,238});
  std::ofstream out(argv[1],std::ios::binary);
  out<<"P6\n"<<W<<" "<<H<<"\n255\n";
  for(const auto&c:im.p) { out.put(char(c.r)); out.put(char(c.g)); out.put(char(c.b)); }
}
