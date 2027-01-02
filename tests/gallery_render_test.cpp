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
  struct TextCall { int x=0,y=0,px=0; std::string text; bool right=false; };
  struct RectCall { int x=0,y=0,w=0,h=0; };
  bool portrait=false;
  int width()const override{return portrait?800:1280;}
  int height()const override{return portrait?1280:800;}
  int rectCount=0;
  ImageCall image{};
  bool imageDrawn=false;
  std::vector<TextCall> texts;
  std::vector<RectCall> rects;
  void fill(Color) override {}
  void rect(int x,int y,int w,int h,Color) override { ++rectCount;rects.push_back({x,y,w,h}); }
  void line(Point,Point,Color,int) override {}
  void circle(Point,int,Color) override {}
  void text(int x,int y,int px,std::string_view text,Color,bool,bool right) override {
    texts.push_back({x,y,px,std::string(text),right});
  }
  bool imageRgb565(int x,int y,int w,int h,int sourceW,int sourceH,const uint8_t* data,size_t bytes) override {
    assert(data&&bytes>=size_t(sourceW)*sourceH*2);
    image={x,y,w,h,sourceW,sourceH};imageDrawn=true;return true;
  }
};

static bool hasText(const GalleryCanvas& canvas,std::string_view value) {
  return std::any_of(canvas.texts.begin(),canvas.texts.end(),[&](const auto& text){return text.text.find(value)!=std::string::npos;});
}

static gallery::Image makeImage(const char* id,int width,int height) {
  const size_t bytes=size_t(width)*height*2;
  auto* pixels=new uint8_t[bytes]{};
  gallery::Image image{};
  image.pixels=std::shared_ptr<const uint8_t>(pixels,[](const uint8_t* p){delete[] p;});
  image.bytes=bytes;image.width=static_cast<uint16_t>(width);image.height=static_cast<uint16_t>(height);
  copyText(image.id,id);return image;
}

int main() {
  assert(gallery::ownsTap(SceneId::Gallery,true));
  assert(!gallery::ownsTap(SceneId::Gallery,false));
  assert(!gallery::ownsTap(SceneId::Clock,true));
  assert(!gallery::ownsTap(SceneId::Weather,true));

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

  // Rotation can change the page count. Keep the selected byte through
  // repeated reflows, then advance from the page currently on screen.
  gallery::ReadingPosition position;
  assert(position.resolve({0,110,220,330,400},2)==2);
  assert(position.resolve({0,200,400},2)==1);
  assert(position.resolve({0,110,220,330,400},1)==2);
  position={};
  assert(position.resolve({0,200,400},99)==1);
  const auto wide=makeImage(work.imageId,1200,600);
  const auto tall=makeImage(work.imageId,600,800);
  const auto square=makeImage(work.imageId,640,640);
  assert(gallery::sourceLink("https://museum.example/works/1"));
  assert(!gallery::sourceLink("javascript:invalid")&&!gallery::sourceLink("https:///no-host"));

  for(bool portrait:{false,true}){
    for(auto mode:{GalleryViewMode::Museum,GalleryViewMode::Immersive,GalleryViewMode::Curator,GalleryViewMode::Historical}){
      for(const auto* source:{&wide,&tall,&square}){
        GalleryCanvas c;c.portrait=portrait;
        gallery::render(c,&data,0,source,mode,true,"12:34",false,true,true);
        assert(c.imageDrawn&&c.image.x>=0&&c.image.y>=0&&c.image.x+c.image.w<=c.width());
        assert(std::abs(c.image.w*source->height-c.image.h*source->width)<=std::max(source->width,source->height));
        assert(c.image.y+c.image.h<=(portrait?1220:755));
        assert(hasText(c,"12:34")&&hasText(c,"Public Domain")&&hasText(c,"Example Museum"));
        for(const auto& text:c.texts)assert(text.y<(portrait?1220:755));
      }
    }

    const auto credit=std::string(165,'W')+" CREDIT-END";
    copyText(work.rightsAttribution,credit.c_str());
    for(bool detail:{false,true}){
      GalleryCanvas c;c.portrait=portrait;
      gallery::render(c,&data,0,&wide,GalleryViewMode::Museum,true,"13:41",false,false,true,detail);
      assert(c.imageDrawn&&hasText(c,"CREDIT-END"));
      if(detail){
        assert(hasText(c,"解説")&&hasText(c,"固定")&&hasText(c,"戻る"));
        assert(hasText(c,"原典を開く")&&hasText(c,work.sourceUrl));
        assert(hasText(c,"出典")&&hasText(c,"権利")&&hasText(c,"展示"));
        for(int i=0;i<5;++i){
          const auto box=gallery::stripButton(portrait,i,5,portrait?1070:639);
          assert(gallery::detailActionAt(portrait,box.x,box.y)==i);
          assert(box.w>=44&&box.h>=44&&box.x+box.w<=c.width());
        }
      }
    }

    GalleryData empty{};empty.valid=true;
    GalleryCanvas loading,unavailable,filtered;
    loading.portrait=unavailable.portrait=filtered.portrait=portrait;
    gallery::render(loading,&data,0,nullptr,GalleryViewMode::Museum,false,"");
    gallery::render(unavailable,&empty,0,nullptr,GalleryViewMode::Museum,false,"");
    gallery::render(filtered,nullptr,0,nullptr,GalleryViewMode::Museum,false,"",false,false,true,true,false,true,false,{},true);
    assert(!loading.imageDrawn&&hasText(loading,"作品を取得中"));
    assert(!unavailable.imageDrawn&&hasText(unavailable,"作品がありません"));
    assert(!filtered.imageDrawn&&hasText(filtered,"条件に一致する作品なし")&&hasText(filtered,"条件変更"));

    for(const auto mode:{gallery::BrowseMode::Favorites,gallery::BrowseMode::History,gallery::BrowseMode::Hidden,
                         gallery::BrowseMode::Exhibition,gallery::BrowseMode::Masterpieces}){
      GalleryCanvas listCanvas;listCanvas.portrait=portrait;
      const gallery::BrowseList list{mode,{{"湖畔の朝","例示の作品","13:41","one"},
        {"水面","例示の作品","12:35","two"}},1};
      gallery::render(listCanvas,&data,0,&wide,GalleryViewMode::Museum,false,"",false,false,false,true,
                    false,false,false,{},false,nullptr,nullptr,0,nullptr,nullptr,false,&list);
      assert(listCanvas.imageDrawn&&hasText(listCanvas,gallery::browseTitle(mode)));
      assert(hasText(listCanvas,"湖畔の朝")&&hasText(listCanvas,"水面"));
      assert(hasText(listCanvas,"13:41")&&hasText(listCanvas,"12:35")&&hasText(listCanvas,"選択"));
    }

    GalleryData longData{};
    std::string body;
    for(int i=0;i<500;++i)body+="展";
    copyText(longData.descriptionLong,body.c_str());
    std::string rendered;
    size_t pages=1;
    for(size_t index=0;index<pages;++index){
      GalleryCanvas reader;reader.portrait=portrait;
      gallery::render(reader,&data,0,&wide,GalleryViewMode::Museum,false,"",false,false,false,true,
                    false,false,false,{},false,nullptr,&longData,index,&pages,nullptr,true);
      assert(!reader.imageDrawn&&hasText(reader,"作品解説")&&hasText(reader,"戻る"));
      assert(hasText(reader,std::to_string(index+1)+" / "+std::to_string(pages)));
      for(const auto& text:reader.texts)
        if(text.px==36&&text.y>=365){assert(text.text.find("…")==std::string::npos);rendered+=text.text;}
    }
    assert(pages>1&&rendered==body);
  }
  std::cout<<"gallery presentation and reading flow passed\n";
}
