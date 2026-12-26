// Rasterize the primary glyphs through the same smooth font as the host preview.
#include "SmoothFont.hpp"
#if __has_include("HomePrimary.hpp")
#include "HomePrimary.hpp"
#define PIXOVUE_MEASURE_CURRENT 1
#else
#define PIXOVUE_MEASURE_CURRENT 0
#endif

#include <iostream>
#include <string>

namespace {
class Bounds final : public pixovue::aa::PixelWriter {
 public:
  explicit Bounds(int threshold):threshold_(threshold) {}
  int width()const override{return 1280;}
  int height()const override{return 800;}
  pixovue::aa::Rgb read(int,int)const override{return {};}
  void write(int x,int y,pixovue::aa::Rgb pixel)override{
    if(pixel.r<threshold_)return;
    left_=std::min(left_,x);
    top_=std::min(top_,y);
    right_=std::max(right_,x);
    bottom_=std::max(bottom_,y);
  }
  void print()const{
    std::cout<<left_<<' '<<top_<<' '<<right_-left_+1<<' '<<bottom_-top_+1;
  }
 private:
  int threshold_;
  int left_=1280,top_=800,right_=-1,bottom_=-1;
};
}

int main(){
  using pixovue::aa::SmoothFont;
  constexpr int startX=64;
  constexpr pixovue::aa::Rgb white{255,255,255};
  int drawnSize=0,requestedSize=0,baseline=0,nominalGeometry=0;
  std::string value,unit;
  while(std::cin>>drawnSize>>requestedSize>>baseline>>nominalGeometry>>value>>unit){
    if(unit=="-")unit.clear();
    int source=drawnSize>=100?SmoothFont::kClockSize:SmoothFont::kUiSize;
    if(!SmoothFont::measureScaled(value,drawnSize,source).complete)source=SmoothFont::kUiSize;
    Bounds traced(1);
    if(!SmoothFont::drawScaled(traced,startX,baseline,value,drawnSize,source,white).complete)return 1;
    Bounds digits(128);
    int x=startX;
    // The service profile uses a Japanese label in the primary region.
    if(value.find_first_of("0123456789")==std::string::npos){
      SmoothFont::drawScaled(digits,startX,baseline,value,drawnSize,source,white);
    }else for(char character:value){
      if(character!='<'&&character!='-'&&character!='.'&&character!=':'&&(character<'0'||character>'9'))return 1;
      const std::string_view glyph(&character,1);
      if(character>='0'&&character<='9')SmoothFont::drawScaled(digits,x,baseline,glyph,drawnSize,source,white);
      x+=SmoothFont::measureScaled(glyph,drawnSize,source).advance;
    }
#if PIXOVUE_MEASURE_CURRENT
    const int primaryWidth=pixovue::home::primaryLayout(value,unit,requestedSize,nominalGeometry).rightX-startX;
#else
    const int primaryWidth=nominalGeometry;
#endif
    traced.print();
    std::cout<<' ';
    digits.print();
    std::cout<<' '<<source<<' '<<primaryWidth<<'\n';
  }
  return std::cin.eof()?0:1;
}
