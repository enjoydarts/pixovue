#include "Quality.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace pixovue::quality;
int main() {
  ColorF black{0,0,0,1}, white{1,1,1,1};
  auto srgb = interpolate(black, white, 0.5f, Interpolation::SRgb);
  auto linear = interpolate(black, white, 0.5f, Interpolation::LinearRgb);
  auto lab = interpolate(black, white, 0.5f, Interpolation::OKLab);
  assert(std::abs(srgb.r-0.5f) < 0.001f);
  assert(linear.r > 0.72f && linear.r < 0.74f);
  assert(lab.r > 0.3f && lab.r < 0.8f);

  std::vector<Stop> dark{{0,{0.015f,0.025f,0.04f,1}}, {0.5f,{0.08f,0.11f,0.16f,1}},
                         {1,{0.28f,0.34f,0.43f,1}}};
  auto lin = sampleLinear(dark, 0.5f, 0, 0, 0, 1, 0, Interpolation::OKLab);
  auto rad = sampleRadial(dark, 0.5f, 0, 0, 0, 1, Interpolation::LinearRgb);
  assert(lin.r > dark[0].color.r && lin.r < dark[2].color.r);
  assert(std::abs(rad.r - dark[1].color.r) < 0.002f);
  assert(sampleStops({}, 0.5f).a == 1);
  GradientLut lut(dark, Interpolation::OKLab);
  assert(lut.size() == 1024);
  auto lutMid = lut.sample(0.5f);
  assert(std::abs(lutMid.r-dark[1].color.r) < 0.002f);
  assert(std::abs(lut.sampleRadial(0.5f,0,0,0,1).r-lutMid.r) < 0.002f);

  Settings settings;
  settings.dither = Dither::Bayer8;
  const ColorF nearBlack{0.022f,0.031f,0.045f,1};
  uint16_t repeated = packRgb565(nearBlack, 19, 27, settings);
  for (int i=0; i<100; ++i) assert(packRgb565(nearBlack, 19, 27, settings) == repeated);
  settings.dither = Dither::Off;
  uint16_t plain = packRgb565(nearBlack, 19, 27, settings);
  assert(plain == packRgb565(nearBlack, 19, 27, settings));
  settings.dithering = false;
  settings.dither = Dither::BlueNoiseLike8;
  assert(packRgb565(nearBlack, 2, 3, settings) == plain);
  settings.dithering = true;
  const auto bayer = packRgb565(nearBlack, 2, 3, settings);
  settings.dither = Dither::BlueNoiseLike8;
  const auto blue = packRgb565(nearBlack, 2, 3, settings);
  assert(bayer <= 65535 && blue <= 65535);
  for (int y=0;y<8;++y) for (int x=0;x<8;++x) {
    assert(blueNoiseLikeRanks()[size_t(y*8+x)] < 64);
    for (int yy=0;yy<8;++yy) for (int xx=0;xx<8;++xx)
      if (x!=xx || y!=yy) assert(blueNoiseLikeRanks()[size_t(y*8+x)] != blueNoiseLikeRanks()[size_t(yy*8+xx)]);
  }

  const auto blended = blendOver({1,0,0,0.5f}, {0,0,1,1});
  assert(std::abs(blended.r-0.5f) < 0.001f && std::abs(blended.b-0.5f) < 0.001f && blended.a == 1);
  assert(packRgb565({1,1,1,1}, 0, 0, Settings{RenderQuality::Auto,false,Dither::Off}) == 0xffff);
  // The direct float-to-5-bit path preserves a value that 8-bit staging loses.
  assert(packRgb565({0.5f/31.0f,0,0,1}, 0, 0,
                    Settings{RenderQuality::Auto,false,Dither::Off}) == 0x0800);
  std::cout << "quality: ok\n";
}
