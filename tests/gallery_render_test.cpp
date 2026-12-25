#include "GalleryRender.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace pixovue;

template <size_t N> static void copyText(char (&output)[N],const char* value) {
  std::strncpy(output,value,N-1);output[N-1]='\0';
}

struct GalleryCanvas final : Canvas {
  struct ImageCall { int x=0,y=0,w=0,h=0,sourceW=0,sourceH=0; };
  struct TextCall { int x=0,y=0,px=0; std::string text; };
  int rectCount=0;
  ImageCall image{};
  bool imageDrawn=false;
  std::vector<TextCall> texts;
  void fill(Color) override {}
  void rect(int,int,int,int,Color) override { ++rectCount; }
  void line(Point,Point,Color,int) override {}
  void circle(Point,int,Color) override {}
  void text(int x,int y,int px,std::string_view text,Color,bool,bool) override {
    texts.push_back({x,y,px,std::string(text)});
  }
  bool imageRgb565(int x,int y,int w,int h,int sourceW,int sourceH,const uint8_t* data,size_t bytes) override {
    assert(data&&bytes>=size_t(sourceW)*sourceH*2);
    image={x,y,w,h,sourceW,sourceH};imageDrawn=true;return true;
  }
};

static gallery::Image makeImage(const char* id,int width,int height) {
  const size_t bytes=size_t(width)*height*2;
  auto* pixels=new uint8_t[bytes]{};
  gallery::Image image{};
  image.pixels=std::shared_ptr<const uint8_t>(pixels,[](const uint8_t* p){delete[] p;});
  image.bytes=bytes;image.width=static_cast<uint16_t>(width);image.height=static_cast<uint16_t>(height);
  copyText(image.id,id);return image;
}

int main() {
  GalleryData data{};data.valid=true;data.count=1;
  auto& work=data.artworks[0];
  copyText(work.id,"artwork-1");
  copyText(work.imageId,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
  copyText(work.title,"A deliberately long original title from the museum");
  copyText(work.titleJa,"日本語の長い作品名を複数行で確認するための合成タイトル");
  copyText(work.creator,"Example Artist");
  copyText(work.creationDate,"1899");
  copyText(work.institution,"Example Museum");
  copyText(work.country,"France");
  copyText(work.category,"fine-art");
  copyText(work.provider,"museum");
  copyText(work.rightsIdentifier,"Public Domain");
  copyText(work.sourceUrl,"https://museum.example/artwork/1");
  work.hasQr=true;work.qrSize=21;
  copyText(work.descriptionJa,"公開データに含まれる作品解説を使った合成文章です。");
  work.descriptionAi=true;

  const auto landscape=makeImage(work.imageId,1200,600);
  const auto portrait=makeImage(work.imageId,600,800);
  for(const auto mode:{GalleryViewMode::Museum,GalleryViewMode::Immersive,
                       GalleryViewMode::Curator,GalleryViewMode::Historical}){
    GalleryCanvas canvas;
    gallery::render(canvas,&data,0,&landscape,mode,true,"12:34",true,false,false);
    assert(canvas.imageDrawn&&canvas.image.sourceW==1200&&canvas.image.sourceH==600);
    assert(std::abs(double(canvas.image.w)/canvas.image.h-double(canvas.image.sourceW)/canvas.image.sourceH)<0.01);
    assert(canvas.image.x>=0&&canvas.image.y>=0&&canvas.image.x+canvas.image.w<=1280&&canvas.image.y+canvas.image.h<=800);
    assert(canvas.rectCount>=3&&!canvas.texts.empty());
    if(mode==GalleryViewMode::Curator)
      assert(std::any_of(canvas.texts.begin(),canvas.texts.end(),[](const auto& t){return t.text=="AI生成の解説";}));
    if(mode==GalleryViewMode::Historical)
      assert(std::any_of(canvas.texts.begin(),canvas.texts.end(),[](const auto& t){return t.text=="1899";}));
  }

  GalleryCanvas portraitCanvas;
  gallery::render(portraitCanvas,&data,0,&portrait,GalleryViewMode::Museum,false,"");
  assert(portraitCanvas.imageDrawn&&std::abs(double(portraitCanvas.image.w)/portraitCanvas.image.h-0.75)<0.01);

  GalleryCanvas missing;
  gallery::render(missing,&data,0,nullptr,GalleryViewMode::Museum,false,"");
  assert(!missing.imageDrawn);
  assert(std::any_of(missing.texts.begin(),missing.texts.end(),[](const auto& t){return t.text.find("作品画像を読み込み中")!=std::string::npos;}));

  GalleryCanvas unavailable;
  gallery::render(unavailable,nullptr,0,nullptr,GalleryViewMode::Museum,false,"");
  assert(!unavailable.imageDrawn);
  assert(std::any_of(unavailable.texts.begin(),unavailable.texts.end(),[](const auto& t){return t.text.find("作品を読み込み中")!=std::string::npos;}));
  GalleryCanvas detail;
  gallery::render(detail,&data,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true);
  assert(std::any_of(detail.texts.begin(),detail.texts.end(),[](const auto& t){return t.text=="PIXOVUE  /  GALLERY  /  作品詳細";}));
  assert(std::any_of(detail.texts.begin(),detail.texts.end(),[](const auto& t){return t.text.find("所蔵機関の原典")!=std::string::npos;}));
  assert(detail.rectCount>=3);
  std::cout<<"gallery layouts, image bounds, and detail rendering passed\n";
}
