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
  for(const auto& key:gallery::portraitButtons){
    assert(key.box.w>=56&&key.box.h>=56&&key.box.x>=0&&key.box.x+key.box.w<=800);
    assert(key.box.y>=44&&key.box.y+key.box.h<=1212);
    const auto mapped=gallery::portraitAction(key.box.x,key.box.y);
    assert(key.landscape.contains(mapped.x,mapped.y));
  }
  assert(gallery::portraitButtons[0].box.y==48); // Keep the compact status band clear.
  assert(gallery::portraitButtons[3].box.y-gallery::portraitButtons[0].box.y-
         gallery::portraitButtons[0].box.h>=18);
  assert(gallery::portraitAction(0,0).x<0);
  const auto landscape=makeImage(work.imageId,1200,600);
  const auto portrait=makeImage(work.imageId,600,800);
  // A QR must not truncate the end of the credit in either presentation.
  const std::string credit=std::string(165,'W')+" CREDIT-END";
  copyText(work.rightsAttribution,credit.c_str());
  for(bool detail:{false,true}){
    GalleryCanvas c;c.portrait=true;
    gallery::render(c,&data,0,&portrait,GalleryViewMode::Museum,true,"13:41",false,false,true,detail);
    std::string rendered;
    for(const auto& part:c.texts)if(part.px==(detail?20:17))rendered+=part.text;
    assert(rendered.find("CREDIT-END")!=std::string::npos);
    assert(c.imageDrawn&&c.image.h>0);
  }
  work.rightsAttribution[0]=0;
  for(const auto* sample:{&landscape,&portrait}){
    for(bool detail:{false,true}){
      GalleryCanvas c;c.portrait=true;
      gallery::render(c,&data,0,sample,GalleryViewMode::Museum,true,"13:41",false,false,true,detail);
      const int inset=detail?36:0;
      assert(c.imageDrawn&&c.image.x>=inset&&c.image.y>=0&&c.image.x+c.image.w<=800-inset&&c.image.y+c.image.h<=1170);
      assert(std::abs(c.image.w*sample->height-c.image.h*sample->width)<=std::max(sample->width,sample->height));
      assert(hasText(c,"Example Museum")&&hasText(c,"Public Domain"));
      if(detail){
        assert(hasText(c,"閉じる"));
        assert(c.image.y>=gallery::portraitButtons[3].box.y+gallery::portraitButtons[3].box.h+16);
        const auto number=std::find_if(c.texts.begin(),c.texts.end(),[](const auto& t){return t.text=="1 / 1";});
        assert(number!=c.texts.end());
        const auto close=gallery::portraitButtons[6].box, previous=gallery::portraitButtons[7].box;
        assert(number->x>close.x+close.w&&number->x<previous.x);
        assert(number->y==close.y+(close.h+number->px)/2);
      }else{
        const auto ownClock=std::find_if(c.texts.begin(),c.texts.end(),[](const auto& t){return t.text=="13:41";});
        assert(ownClock!=c.texts.end()&&ownClock->y>=44);
      }
    }
  }
  for(const auto mode:{GalleryViewMode::Museum,GalleryViewMode::Immersive,
                       GalleryViewMode::Curator,GalleryViewMode::Historical}){
    GalleryCanvas portraitMode;portraitMode.portrait=true;
    gallery::render(portraitMode,&data,0,&landscape,mode,true,"12:34");
    const bool full=mode==GalleryViewMode::Museum||mode==GalleryViewMode::Immersive;
    assert(portraitMode.imageDrawn&&portraitMode.image.x==(full?0:48)&&portraitMode.image.w==(full?800:704));
    assert(std::abs(portraitMode.image.w*landscape.height-portraitMode.image.h*landscape.width)<=std::max(landscape.width,landscape.height));
    assert(hasText(portraitMode,"Public Domain")&&hasText(portraitMode,"Example Museum"));
    assert(hasText(portraitMode,"1 / 1")&&!hasText(portraitMode,"タップで作品解説と操作を表示"));
    GalleryCanvas portraitTall;portraitTall.portrait=true;
    gallery::render(portraitTall,&data,0,&portrait,mode,true,"12:34");
    const int expectedHeight=mode==GalleryViewMode::Curator?564:mode==GalleryViewMode::Historical?660:0;
    assert(portraitTall.imageDrawn&&(full?portraitTall.image.y>=46:portraitTall.image.y==150));
    if(full)assert(portraitTall.image.h>=1000&&portraitTall.image.h<=1110);
    else assert(portraitTall.image.h==expectedHeight);
    assert(std::abs(portraitTall.image.w*portrait.height-portraitTall.image.h*portrait.width)<=portrait.height);
    for(const auto& text:portraitTall.texts){
      if(text.x==48&&text.px>=35)assert(portraitTall.image.y+portraitTall.image.h<=text.y-text.px);
      if(text.text=="12:34")assert(full?text.y>portraitTall.image.y+portraitTall.image.h:text.y<portraitTall.image.y);
      assert(text.y<1220);
    }
    if(mode==GalleryViewMode::Curator)assert(hasText(portraitMode,"AI生成の解説"));
    if(mode==GalleryViewMode::Historical)assert(hasText(portraitMode,"France"));
    for(const auto& control:gallery::portraitButtons)
      assert(control.box.x>=0&&control.box.y>=44&&control.box.x+control.box.w<=800&&control.box.y+control.box.h<=1212);
    GalleryCanvas canvas;
    gallery::render(canvas,&data,0,&landscape,mode,true,"12:34",true,false,false);
    assert(canvas.imageDrawn&&canvas.image.sourceW==1200&&canvas.image.sourceH==600);
    assert(std::abs(double(canvas.image.w)/canvas.image.h-double(canvas.image.sourceW)/canvas.image.sourceH)<0.01);
    assert(canvas.image.x>=0&&canvas.image.y>=0&&canvas.image.x+canvas.image.w<=1280&&canvas.image.y+canvas.image.h<=800);
    assert(!canvas.texts.empty());
    assert(!hasText(canvas,"タップで作品解説と操作を表示"));
    assert(!hasText(canvas,"Gallery")&&!hasText(canvas,"Museum View")&&!hasText(canvas,"Immersive View")&&
           !hasText(canvas,"Curator View")&&!hasText(canvas,"Historical View"));
    for(const auto& text:canvas.texts)assert(text.y>=48||text.text=="12:34");
    assert(!hasText(canvas,"お気に入り")&&!hasText(canvas,"履歴")&&!hasText(canvas,"企画展")&&
           !hasText(canvas,"作品を固定")&&!hasText(canvas,"今後非表示")&&!hasText(canvas,"前の作品")&&
           !hasText(canvas,"次の作品")&&!hasText(canvas,"作品詳細"));
    if(mode==GalleryViewMode::Curator){
      assert(std::any_of(canvas.texts.begin(),canvas.texts.end(),[](const auto& t){return t.text=="AI生成の解説";}));
      assert(canvas.image.w==700);
    }
    if(mode==GalleryViewMode::Historical){
      assert(std::any_of(canvas.texts.begin(),canvas.texts.end(),[](const auto& t){return t.text=="1899";}));
      assert(canvas.image.w==700);
    }
  }

  const auto square=makeImage(work.imageId,640,640);
  const auto archival=makeImage(work.imageId,900,575);
  for(const auto mode:{GalleryViewMode::Museum,GalleryViewMode::Immersive}){
    GalleryCanvas wide;
    gallery::render(wide,&data,0,&landscape,mode,true,"12:34");
    assert(wide.imageDrawn&&wide.image.x==0&&wide.image.w==1280&&wide.image.h==640);
    assert(hasText(wide,"12:34")&&!hasText(wide,"PIXOVUE")&&!hasText(wide,"GALLERY"));

    // The image now occupies the full area above a separate credit.
    const int artHeight=800-18-22-(mode==GalleryViewMode::Museum?108:36);
    GalleryCanvas tall;
    gallery::render(tall,&data,0,&portrait,mode,false,"12:34");
    assert(tall.imageDrawn&&tall.image.y==0&&tall.image.h==artHeight&&tall.image.w==artHeight*3/4);
    assert(!hasText(tall,"12:34"));

    GalleryCanvas small;
    gallery::render(small,&data,0,&square,mode,false,"");
    assert(small.imageDrawn&&small.image.x==(1280-artHeight)/2&&small.image.w==artHeight&&small.image.h==artHeight);

    GalleryCanvas expanded;
    gallery::render(expanded,&data,0,&archival,mode,false,"");
    assert(expanded.imageDrawn&&expanded.image.y==0&&expanded.image.w==900*artHeight/575&&expanded.image.h==artHeight);

    GalleryCanvas emergency;
    gallery::render(emergency,&data,0,&portrait,mode,true,"12:34",false,false,true);
    assert(emergency.imageDrawn&&emergency.image.y==0&&emergency.image.h==artHeight-45&&emergency.image.w==(artHeight-45)*3/4);
    for(const auto& text:emergency.texts)assert(text.y<755);
    for(const auto& rect:emergency.rects)assert(rect.y+rect.h<=755);
  }

  assert(!gallery::sourceLink("javascript:invalid")&&!gallery::sourceLink("https:///no-host"));
  assert(gallery::sourceLink("https://museum.example/works/1"));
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
  assert(hasText(detail,"原題")&&hasText(detail,"作者")&&hasText(detail,"制作年")&&hasText(detail,"ライセンス"));
  assert(hasText(detail,"お気に入")&&hasText(detail,"作品を固定")&&hasText(detail,"今後非表示"));
  assert(hasText(detail,"企画展を選ぶ")&&hasText(detail,"履歴")&&hasText(detail,"前の作品")&&
         hasText(detail,"次の作品")&&hasText(detail,"閉じる"));
  assert(!hasText(detail,"PIXOVUE")&&!hasText(detail,"GALLERY"));
  const auto curator=std::find_if(detail.texts.begin(),detail.texts.end(),[](const auto& t){return t.text=="Example Artist";});
  assert(curator!=detail.texts.end());
  int lastTitleY=-1;for(const auto& text:detail.texts)if(text.y>=190&&text.y<330&&text.text.find("title")!=std::string::npos)lastTitleY=std::max(lastTitleY,text.y);
  if(lastTitleY>=0)assert(curator->y>lastTitleY);
  GalleryData longTitleData=data;
  copyText(longTitleData.artworks[0].titleJa,"日本語タイトルが長い作品名のレイアウト確認用合成文字列です東京富士美術館収蔵作品");
  GalleryCanvas longCurator;
  gallery::render(longCurator,&longTitleData,0,&landscape,GalleryViewMode::Curator,false,"");
  const auto makerLine=std::find_if(longCurator.texts.begin(),longCurator.texts.end(),[](const auto& t){return t.text.find("Example Artist")!=std::string::npos;});
  assert(makerLine!=longCurator.texts.end());
  int lastCuratorTitleY=-1;
  for(const auto& text:longCurator.texts)
    if(text.y>=101&&text.y<220&&text.text.find("日本語")!=std::string::npos)lastCuratorTitleY=std::max(lastCuratorTitleY,text.y);
  assert(lastCuratorTitleY>0&&makerLine->y>lastCuratorTitleY);
  auto overlaps=[](gallery::ButtonBounds a,gallery::ButtonBounds b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;};
  assert(!overlaps(gallery::exhibitionButton,gallery::favoritesFilterButton));
  assert(!overlaps(gallery::favoritesFilterButton,gallery::historyFilterButton));
  assert(!overlaps(gallery::historyFilterButton,gallery::actionBounds[0]));
  assert(!overlaps(gallery::actionBounds[0],gallery::actionBounds[1]));
  assert(!overlaps(gallery::actionBounds[1],gallery::actionBounds[2]));
  assert(!overlaps(gallery::closeDetailButton,gallery::previousButton));

  // Long provider strings must stay in the metadata column, clear the QR,
  // and leave an identical footer hit area whether an alert strip is active.
  GalleryData enriched=data;
  enriched.count=2;enriched.artworks[1]=enriched.artworks[0];
  auto& enrichedWork=enriched.artworks[0];
  copyText(enrichedWork.title,"A Very Long Roman Title That Would Previously Push Every Following Field Down The Page And Collide With The Fixed Description Area");
  copyText(enrichedWork.titleJa,"大変長い日本語の作品名でありQRコードの領域や下にある作者情報や解説の領域へはみ出さずに配置される必要があります");
  copyText(enrichedWork.creator,"非常に長い作者名と共同制作者名および工房名が連なっている場合でも列幅に収まるように表示されます");
  copyText(enrichedWork.descriptionJa,"長い作品解説です。作品の背景や所蔵情報について提供元の説明が続いているときでも、固定された説明領域の中で読みやすく折り返して表示します。長文であっても操作領域に重ならないことを確認します。");
  GalleryCanvas longDetail, alertedDetail;
  gallery::render(longDetail,&enriched,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true,false,false,false,{},false,&enrichedWork);
  gallery::render(alertedDetail,&enriched,0,nullptr,GalleryViewMode::Museum,false,"",false,false,true,true,false,false,false,{},false,&enrichedWork);
  assert(hasText(longDetail,"原典を開く")&&hasText(longDetail,"AI生成の解説"));
  assert(hasText(longDetail,"1  /  2")); // Enrichment does not replace navigation catalog.
  for(const auto& text:longDetail.texts) {
    if((text.x==620||text.x==1008)&&text.y>=148) {
      const auto metrics=aa::SmoothFont::measureScaled(text.text,text.px,aa::SmoothFont::kUiSize);
      const int width=metrics.complete?metrics.advance:uitext::conservativeTextAdvance(text.text,text.px);
      assert(text.x+width<=1212);
      assert(text.y<=672);
    }
  }
  const auto qrFrame=std::find_if(longDetail.rects.begin(),longDetail.rects.end(),[](const auto& r){
    return r.x>=72&&r.x<205&&r.y>=551&&r.y<=560&&r.w>=100&&r.h>=100;
  });
  assert(qrFrame!=longDetail.rects.end());
  assert(qrFrame->x+qrFrame->w<=224&&qrFrame->y+qrFrame->h<=694);
  assert(gallery::previousButton.y==710&&gallery::nextButton.y==710&&gallery::closeDetailButton.y==710);
  assert(gallery::previousButton.y+gallery::previousButton.h<=755&&gallery::nextButton.y+gallery::nextButton.h<=755);
  for(const auto& text:longDetail.texts)if(text.text.find("前の作品")!=std::string::npos||text.text.find("次の作品")!=std::string::npos||text.text=="閉じる")assert(text.y<755);
  for(const auto& text:alertedDetail.texts)if(text.text.find("前の作品")!=std::string::npos||text.text.find("次の作品")!=std::string::npos||text.text=="閉じる")assert(text.y<755);
  assert(hasText(longDetail,"1  /  2")&&hasText(alertedDetail,"1  /  2"));

  // The supported payload is capped at 512 UTF-8 bytes (about 170 full-width
  // Japanese characters). Both detail and Curator layouts must show it all.
  GalleryData fullDescription=data;
  std::string supportedJapaneseDescription;
  for(int i=0;i<170;++i)supportedJapaneseDescription+="展";
  copyText(fullDescription.artworks[0].descriptionJa,supportedJapaneseDescription.c_str());
  const auto descriptionBytes=std::strlen(fullDescription.artworks[0].descriptionJa);
  assert(descriptionBytes==510);
  GalleryCanvas fullDetail,fullCurator;
  gallery::render(fullDetail,&fullDescription,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true);
  gallery::render(fullCurator,&fullDescription,0,nullptr,GalleryViewMode::Curator,false,"",false,false,false);
  auto renderedBytes=[](const GalleryCanvas& canvas,int x,int firstY,int lastY) {
    size_t bytes=0;
    for(const auto& text:canvas.texts)if(text.x==x&&text.y>=firstY&&text.y<lastY)bytes+=text.text.size();
    return bytes;
  };
  const auto detailDescriptionLabel=std::find_if(fullDetail.texts.begin(),fullDetail.texts.end(),[](const auto& t){return t.text=="作品解説";});
  assert(detailDescriptionLabel!=fullDetail.texts.end());
  assert(renderedBytes(fullDetail,620,detailDescriptionLabel->y+20,672)==descriptionBytes);
  int curatorDividerY=-1;
  for(const auto& rect:fullCurator.rects)if(rect.x==784&&rect.w==436&&rect.h==1)curatorDividerY=rect.y;
  assert(curatorDividerY>=0);
  assert(renderedBytes(fullCurator,784,curatorDividerY+28,670)==descriptionBytes);
  assert(!hasText(fullCurator,"…"));

  GalleryData shortDetailData{};size_t shortDescriptionPages=0;
  GalleryCanvas shortPagedDetail;
  gallery::render(shortPagedDetail,&data,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true,
                  false,false,false,{},false,nullptr,&shortDetailData,0,&shortDescriptionPages);
  assert(shortDescriptionPages==1&&!hasText(shortPagedDetail,"解説 前へ")&&!hasText(shortPagedDetail,"解説 次へ"));

  GalleryData longDetailData{};
  std::string fiveHundredCharacters;
  for(int i=0;i<500;++i)fiveHundredCharacters+="展";
  std::strncpy(longDetailData.descriptionLong,fiveHundredCharacters.c_str(),sizeof(longDetailData.descriptionLong)-1);
  longDetailData.descriptionLongAi=true;
  size_t longDescriptionPages=0;
  GalleryCanvas firstLongPage;
  gallery::render(firstLongPage,&data,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true,
                  false,false,false,{},false,nullptr,&longDetailData,0,&longDescriptionPages);
  assert(longDescriptionPages>1&&hasText(firstLongPage,"解説 前へ")&&hasText(firstLongPage,"解説 次へ")&&
         hasText(firstLongPage,"AI生成の解説")&&hasText(firstLongPage,"解説 1 / "));
  assert(gallery::descriptionPageAt(gallery::descriptionPrevButton.x,gallery::descriptionPrevButton.y)==0);
  assert(gallery::descriptionPageAt(gallery::descriptionNextButton.x+gallery::descriptionNextButton.w-1,
                                    gallery::descriptionNextButton.y+gallery::descriptionNextButton.h-1)==1);
  assert(gallery::descriptionPageAt(gallery::descriptionPrevButton.x-1,gallery::descriptionPrevButton.y)==-1);
  assert(!overlaps(gallery::descriptionPrevButton,gallery::descriptionNextButton));
  assert(!overlaps(gallery::descriptionPrevButton,gallery::previousButton));
  assert(!overlaps(gallery::descriptionNextButton,gallery::nextButton));
  assert(gallery::portraitButtons[9].box.y+gallery::portraitButtons[9].box.h+48<=
         gallery::portraitButtons[6].box.y);
  assert(gallery::portraitButtons[6].box.y+gallery::portraitButtons[6].box.h<=1212);
  const auto portraitDescriptionAction=gallery::portraitAction(
      gallery::portraitButtons[10].box.x+gallery::portraitButtons[10].box.w-1,
      gallery::portraitButtons[10].box.y+gallery::portraitButtons[10].box.h-1);
  assert(gallery::descriptionNextButton.contains(portraitDescriptionAction.x,
                                                   portraitDescriptionAction.y));
  const std::string sentence="朝の光が山を照らし、山の向こうに光が広がります。";
  std::string paragraph;
  for(int i=0;i<20;++i)paragraph+=sentence;
  const auto breaks=gallery::descriptionBreaks(paragraph,592,20,9);
  assert(breaks.size()>2&&breaks.front()==0&&breaks.back()==paragraph.size());
  for(size_t i=1;i<breaks.size();++i){
    const auto page=paragraph.substr(breaks[i-1],breaks[i]-breaks[i-1]);
    assert(page.size()>=3&&page.substr(page.size()-3)=="。");
    assert(uitext::wrapPixels(page,592,20,1000).size()<=9);
  }
  const auto mixed=sentence+"\n\n朝\n"+paragraph+"\n最後のページ";
  const auto offsets=gallery::descriptionBreaks(mixed,296,20,4);
  assert(offsets.front()==0&&offsets.back()==mixed.size());
  for(size_t i=1;i<offsets.size();++i){
    assert(offsets[i]>offsets[i-1]);
    assert((static_cast<unsigned char>(mixed[offsets[i]])&0xc0)!=0x80);
    const auto slice=mixed.substr(offsets[i-1],offsets[i]-offsets[i-1]);
    assert(uitext::wrapPixels(slice,296,20,1000).size()<=4);
  }
  std::string renderedLongText;
  for(size_t page=0;page<longDescriptionPages;++page){
    GalleryCanvas pageCanvas;size_t reportedPages=0;
    gallery::render(pageCanvas,&data,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true,
                    false,false,false,{},false,nullptr,&longDetailData,page,&reportedPages);
    assert(reportedPages==longDescriptionPages);
    const auto pageLabel=std::find_if(pageCanvas.texts.begin(),pageCanvas.texts.end(),[](const auto& t){return t.text=="作品解説";});
    assert(pageLabel!=pageCanvas.texts.end());
    for(const auto& text:pageCanvas.texts)
      if(text.x==620&&text.y>pageLabel->y&&text.y<650){renderedLongText+=text.text;assert(text.text.find("…")==std::string::npos);}
  }
  assert(renderedLongText==fiveHundredCharacters);

  GalleryCanvas emptyDetail;
  gallery::render(emptyDetail,nullptr,0,nullptr,GalleryViewMode::Museum,false,"",false,false,false,true,false,true,true,{},true);
  assert(!emptyDetail.imageDrawn&&hasText(emptyDetail,"表示できる作品がありません"));
  assert(hasText(emptyDetail,"全作品")&&hasText(emptyDetail,"カタログ")&&hasText(emptyDetail,"閉じる"));
  std::cout<<"gallery layouts, no-main-controls, detail actions, and empty-filter recovery passed\n";
}
