#pragma once

#include <cstring>
#include "GalleryData.hpp"
#include "GalleryQr.hpp"
#include "UiText.hpp"
#include "render.hpp"

namespace pixovue::gallery {

struct Image {
  std::shared_ptr<const uint8_t> pixels;
  size_t bytes = 0;
  uint16_t width = 0, height = 0;
  char id[65]{};
};
struct Compressed {
  std::shared_ptr<const uint8_t> bytes;
  size_t size = 0;
  char id[65]{};
};

struct ButtonBounds {
  int x,y,w,h;
  constexpr bool contains(int px,int py) const {return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
inline constexpr int kArtworkTopWithClock=56;
inline constexpr int kArtworkTopWithoutClock=24;
inline constexpr int kArtworkBottom=780;
inline constexpr ButtonBounds exhibitionButton{48,52,252,44};
inline constexpr ButtonBounds favoritesFilterButton{312,52,152,44};
inline constexpr ButtonBounds historyFilterButton{476,52,120,44};
inline constexpr ButtonBounds actionBounds[]={{720,52,176,44},{908,52,156,44},{1076,52,156,44}};
inline constexpr ButtonBounds previousButton{824,710,164,44};
inline constexpr ButtonBounds nextButton{1000,710,232,44};
inline constexpr ButtonBounds closeDetailButton{48,710,184,44};
inline constexpr ButtonBounds descriptionPrevButton{620,646,156,44};
inline constexpr ButtonBounds descriptionNextButton{1056,646,156,44};

inline bool ownsTap(SceneId scene,bool shortStationaryTap) {
  return scene==SceneId::Gallery&&shortStationaryTap;
}

inline int workActionAt(int x,int y) {
  for(size_t i=0;i<std::size(actionBounds);++i)if(actionBounds[i].contains(x,y))return int(i);
  return -1;
}

inline int descriptionPageAt(int x,int y) {
  if(descriptionPrevButton.contains(x,y))return 0;
  if(descriptionNextButton.contains(x,y))return 1;
  return -1;
}

// Prefer a Japanese sentence boundary near the foot of a page. The second
// page begins at the very next byte, even for an unusually long sentence.
inline std::vector<size_t> descriptionBreaks(std::string_view text,int width,int font,size_t linesPerPage){
  std::vector<size_t> breaks{0};
  const auto lines=uitext::wrapPixels(text,width,font,1000);
  size_t bytes=0,lastStop=0,linesAfterStop=0,used=0;
  for(size_t i=0;i<lines.size();++i){
    const auto& line=lines[i];
    const auto stop=line.rfind("。");
    if(stop!=std::string::npos){
      lastStop=bytes+stop+std::strlen("。");
      linesAfterStop=lastStop==bytes+line.size()?0:1;
    }else ++linesAfterStop;
    bytes+=line.size();
    if(++used==linesPerPage&&i+1<lines.size()){
      const bool canBreak=lastStop>breaks.back()&&linesAfterStop<=2&&linesAfterStop<linesPerPage;
      breaks.push_back(canBreak?lastStop:bytes);
      used=canBreak?linesAfterStop:0;
    }
  }
  breaks.push_back(text.size());
  return breaks;
}

inline const GalleryArtwork* selected(const GalleryData* data, size_t index) {
  return data && data->valid && index < data->count ? &data->artworks[index] : nullptr;
}

inline bool artwork(Canvas& c,const Image* image,const GalleryArtwork* work,int x,int y,int w,int h,
                    bool fullScreen=false) {
  if(!fullScreen)c.rect(x,y,w,h,rgb(0x19242a));
  if(!work||!image||!image->pixels||!image->id[0]||std::strcmp(image->id,work->imageId))return false;
  const int sourceW=image->width,sourceH=image->height;
  const int boundW=w-(fullScreen?0:16),boundH=h-(fullScreen?0:16);
  if(sourceW<=0||sourceH<=0||boundW<=0||boundH<=0)return false;
  int drawW=sourceW,drawH=sourceH;
  if(fullScreen||sourceW>boundW||sourceH>boundH){
    if(sourceW*boundH>=sourceH*boundW){
      drawW=boundW;
      drawH=std::max(1,sourceH*boundW/sourceW);
    }else{
      drawW=std::max(1,sourceW*boundH/sourceH);
      drawH=boundH;
    }
  }
  return c.imageRgb565(x+(w-drawW)/2,y+(h-drawH)/2,drawW,drawH,sourceW,sourceH,
                       image->pixels.get(),image->bytes);
}

inline std::string displayTitle(const GalleryArtwork& work) {
  std::string value=work.titleJa[0]?work.titleJa:work.title;
  const auto lines=wrap(value,27,2);
  if(lines.empty())return value;
  std::string result=lines.front();
  if(lines.size()>1){result+="\n";result+=lines[1];}
  return result;
}

inline void button(Canvas& c,ButtonBounds box,std::string_view label,Color color,int font=16) {
  c.rect(box.x,box.y,box.w,box.h,rgb(0x26343a));
  c.text(box.x+box.w/2,box.y+(box.h+font)/2,font,
         uitext::fitText(label,box.w-16,font,std::max(12,font-4),0).value,color,false,true);
}

inline void actionButtons(Canvas& c,bool favorite,bool pinned,bool hidden,Color secondary,Color accent) {
  const char* labels[]={favorite?"★ お気に入り":"☆ お気に入り",pinned?"固定中":"作品を固定",hidden?"非表示中":"今後非表示"};
  const bool active[]={favorite,pinned,hidden};
  for(size_t i=0;i<std::size(actionBounds);++i)button(c,actionBounds[i],labels[i],active[i]?accent:secondary);
}

inline void navigation(Canvas& c,size_t index,size_t count,Color foreground,Color secondary) {
  c.text(528,739,17,count?std::to_string(index+1)+"  /  "+std::to_string(count):"0  /  0",secondary,false,true);
  button(c,previousButton,"前の作品",foreground,18);
  button(c,nextButton,"次の作品",foreground,18);
}

inline void filterButtons(Canvas& c,bool favoritesOnly,bool historyMode,std::string_view exhibition,
                          Color secondary,Color accent) {
  const std::string exhibitionLabel=exhibition.empty()?"企画展を選ぶ":"企画展 · "+std::string(exhibition);
  button(c,exhibitionButton,exhibitionLabel,accent,15);
  button(c,favoritesFilterButton,favoritesOnly?"全作品":"お気に入り",favoritesOnly?accent:secondary,15);
  button(c,historyFilterButton,historyMode?"カタログ":"履歴",historyMode?accent:secondary,15);
}

inline void detailControls(Canvas& c,const GalleryData* data,bool favorite,bool pinned,bool hidden,
                           bool favoritesOnly,bool historyMode,std::string_view exhibition,
                           size_t index,Color foreground,Color secondary,Color accent) {
  // Keep filters visible when a filter returns no works so the user can leave it.
  filterButtons(c,favoritesOnly,historyMode,exhibition,secondary,accent);
  if(data&&selected(data,index))actionButtons(c,favorite,pinned,hidden,secondary,accent);
  else for(const auto bounds:actionBounds)button(c,bounds,"作品なし",secondary,15);
  button(c,closeDetailButton,"閉じる",foreground,18);
}

// Anchor at the first byte the reader selected. Reflow can change the page
// containing it, but repeated turns must not walk the anchor backwards.
struct ReadingPosition {
  size_t byte = SIZE_MAX, page = 0;
  size_t resolve(const std::vector<size_t>& breaks,size_t requested) {
    const size_t last = breaks.size()-2;
    if (byte == SIZE_MAX) byte=breaks[std::min(requested,last)];
    const auto end=std::upper_bound(breaks.begin(),breaks.end(),byte);
    page=std::min(last,size_t(end-breaks.begin()-1));
    return page;
  }
};

// Same actions and selected artwork as landscape. The filter and work
// toolbars sit above the artwork, leaving the bottom strip for navigation.
struct PortraitButton {
  ButtonBounds box, landscape;
};
inline constexpr PortraitButton portraitButtons[] = {
  {{36,48,300,62},exhibitionButton},{{348,48,214,62},favoritesFilterButton},
  {{574,48,190,62},historyFilterButton},{{36,128,234,62},actionBounds[0]},
  {{282,128,234,62},actionBounds[1]},{{528,128,236,62},actionBounds[2]},
  {{36,1144,202,64},closeDetailButton},{{368,1144,184,64},previousButton},
  {{564,1144,200,64},nextButton},{{36,1004,204,56},descriptionPrevButton},
  {{560,1004,204,56},descriptionNextButton}
};
inline Point portraitAction(int x,int y) {
  for(const auto& b:portraitButtons)
    if(b.box.contains(x,y))return {b.landscape.x+b.landscape.w/2,b.landscape.y+b.landscape.h/2};
  return {-1,-1};
}

inline void portraitArtwork(Canvas& c,const GalleryArtwork* work,const Image* image,
    size_t index,size_t count,GalleryViewMode mode,bool detail,bool showClock,std::string_view clock,
    bool favorite,bool pinned,bool hidden,bool favoritesOnly,bool historyMode,
    std::string_view exhibition,bool emptyFiltered,const GalleryData* detailData,
    size_t descriptionPage,size_t* descriptionPages,ReadingPosition* position) {
  const Color ink=rgb(0xf1eee5),muted=rgb(0xb9c1bd),gold=rgb(0xd7ad72);
  auto label=[&](int x,int y,int w,std::string_view value,int size,Color color){
    const auto t=uitext::fitText(value,w,size,std::min(18,size),0);
    c.text(x,y,t.size,t.value,color);
  };
  auto control=[&](int i,std::string_view text,bool selected=false){
    const auto rect=portraitButtons[i].box;
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    c.traceAction(rect.x,rect.y,rect.w,rect.h,text);
#endif
    button(c,rect,text,selected?gold:ink,23);
  };
  if(detail){
    control(0,exhibition.empty()?"展示を選ぶ":exhibition);
    control(1,favoritesOnly?"★ お気に入り":"すべての作品",favoritesOnly);
    control(2,historyMode?"履歴を表示中":"履歴",historyMode);
    if(work){
      control(3,favorite?"★ お気に入り":"☆ お気に入り",favorite);
      control(4,pinned?"固定中":"作品を固定",pinned);
      control(5,hidden?"非表示中":"今後非表示",hidden);
    }
    control(6,"閉じる");
    control(7,"前の作品");control(8,"次の作品");
    if(count){
      constexpr auto close=portraitButtons[6].box, previous=portraitButtons[7].box;
      constexpr int left=close.x+close.w, available=previous.x-left;
      const auto number=uitext::fitText(std::to_string(index+1)+" / "+std::to_string(count),available,21,16,12);
      c.text(left+available/2,close.y+(close.h+number.size)/2,number.size,number.value,muted,false,true);
    }
  }else{
    c.text(48,85,32,"GALLERY",gold);
    if(showClock)c.text(752,85,30,clock,muted,true);
  }
  if(!work){
    c.text(400,592,32,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",ink,false,true);
    c.text(400,650,24,emptyFiltered?"フィルターを解除してください":"通信が回復すると自動で取得します",muted,false,true);
    return;
  }
  const bool curator=!detail&&mode==GalleryViewMode::Curator;
  const bool historical=!detail&&mode==GalleryViewMode::Historical;
  const bool immersive=!detail&&mode==GalleryViewMode::Immersive;
  // Attribution has priority over the image. Keep every line even for the
  // longest accepted rights identifier and credit, including with a source QR.
  const int w=detail&&work->hasQr?548:704;
  const std::string credit=std::string(work->rightsIdentifier)+"　"+work->rightsAttribution;
  const auto rights=uitext::wrapPixels(credit,w,20,16);
  const int reserve=std::max(0,int(rights.size())-1)*25;
  const int top=detail?206:110;
  const int caption=detail?561:curator?694:historical?790:965;
  const int y=caption-reserve;
  const int height=y-top-(detail?48:60);
  if(!artwork(c,image,work,36,top,728,height,true))
    c.text(400,top+height/2,27,"作品画像を読み込み中",muted,false,true);
  const auto title=work->titleJa[0]?work->titleJa:work->title;
  const auto creator=work->creatorJa[0]?work->creatorJa:work->creator[0]?work->creator:"作者情報なし";
  const auto provider=work->institution[0]?work->institution:work->provider;
  label(48,y,w,title,detail?34:immersive?35:42,ink);
  label(48,y+42,w,std::string(creator)+"　"+work->creationDate,27,gold);
  label(48,y+78,w,provider,23,muted);
  for(size_t i=0;i<rights.size();++i)c.text(48,y+111+25*int(i),20,rights[i],muted);
  if(!detail){
    if(curator){
      c.text(36,874,22,work->descriptionAi?"AI生成の解説":"作品解説",gold);
      const auto description=work->descriptionJa[0]?work->descriptionJa:
          work->description[0]?work->description:"提供元の作品解説はありません";
      paragraph(c,36,921,26,728,4,description,ink);
    }else if(historical){
      label(36,996,728,std::string(work->country)+"　"+work->category,25,muted);
      if(work->titleJa[0]&&work->title[0])label(36,1052,728,std::string("原題　")+work->title,23,ink);
    }
    c.rect(48,1110,704,1,rgb(0x495253));
    c.text(48,1167,23,"タップで作品解説と操作を表示",muted);
    c.text(752,1167,23,std::to_string(index+1)+" / "+std::to_string(count),gold,true);
    return;
  }
  if(work->hasQr)renderSourceQr(c,612,518,152,work->qrSize,work->qrBits,(size_t(work->qrSize)*work->qrSize+7)/8);
  if(work->sourceUrl[0])label(36,709,728,work->sourceUrl,19,muted);
  const bool expanded=detailData&&detailData->descriptionLong[0];
  const std::string_view desc=expanded?detailData->descriptionLong:work->descriptionJa[0]?work->descriptionJa:
      work->description[0]?work->description:"提供元の作品解説はありません";
  c.rect(36,727,728,1,rgb(0x495253));
  c.text(36,765,22,expanded? "作品解説　全文":"作品解説",gold);
  if(expanded?detailData->descriptionLongAi:work->descriptionAi)c.text(764,765,20,"AI生成の解説",gold,true);
  const auto breaks=descriptionBreaks(desc,704,26,5);
  const size_t pages=breaks.size()-1;
  const size_t page=position?position->resolve(breaks,descriptionPage):std::min(descriptionPage,pages-1);
  if(descriptionPages)*descriptionPages=pages;
  int lineY=809;
  for(const auto& line:uitext::wrapPixels(desc.substr(breaks[page],breaks[page+1]-breaks[page]),704,26,5)){
    label(48,lineY,704,line,26,ink);lineY+=37;
  }
  if(pages>1){
    control(9,"解説　前へ");control(10,"解説　次へ");
    constexpr auto back=portraitButtons[9].box;
    c.text(400,back.y+(back.h+23)/2,23,std::to_string(page+1)+" / "+std::to_string(pages),muted,false,true);
  }
}

inline void render(Canvas& c,const GalleryData* data,size_t index,const Image* image,
                   GalleryViewMode mode,bool showClock,std::string_view clock,
                   bool favorite=false,bool pinned=false,bool notificationVisible=false,
                   bool detail=false,bool hidden=false,bool favoritesOnly=false,bool historyMode=false,
                   std::string_view exhibition={},bool emptyFiltered=false,
                   const GalleryArtwork* detailArtwork=nullptr,
                   const GalleryData* detailData=nullptr,size_t descriptionPage=0,
                   size_t* descriptionPages=nullptr,ReadingPosition* position=nullptr) {
  if(descriptionPages)*descriptionPages=1;
  const auto* work=selected(data,index);
  if(detail&&work&&detailArtwork&&detailArtwork->id[0]&&std::strcmp(work->id,detailArtwork->id)==0)
    work=detailArtwork;
  const Color bg=rgb(0x11191e), panel=rgb(0x19242a), foreground=rgb(0xf1eee5);
  const Color secondary=rgb(0xb9c1bd), accent=rgb(0xd7ad72);
  c.fill(bg);
  if(c.width()<c.height()){
    portraitArtwork(c,work,image,index,data?data->count:0,mode,detail,showClock,clock,favorite,pinned,
        hidden,favoritesOnly,historyMode,exhibition,emptyFiltered,detailData,descriptionPage,descriptionPages,position);
    return;
  }
  const bool imageFirst=!detail&&(mode==GalleryViewMode::Museum||mode==GalleryViewMode::Immersive);
  if(!imageFirst&&showClock&&!clock.empty())c.text(48,37,19,clock,secondary);

  if(detail){
    detailControls(c,data,favorite,pinned,hidden,favoritesOnly,historyMode,exhibition,index,foreground,secondary,accent);
    if(!work){
      c.rect(48,112,1184,548,panel);
      c.text(640,340,30,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",secondary,false,true);
      c.text(640,382,18,emptyFiltered?"上のフィルターを解除すると作品に戻れます":"通信が回復すると自動で取得します",secondary,false,true);
      navigation(c,0,data?data->count:0,foreground,secondary);
      if(notificationVisible)c.rect(0,796,1280,4,accent);
      return;
    }

    c.rect(48,112,1184,582,panel);
    const int imageBottom=work->hasQr?534:work->sourceUrl[0]?630:678;
    if(!artwork(c,image,work,64,124,520,imageBottom-124))
      c.text(324,(124+imageBottom)/2,22,"作品画像を読み込み中",secondary,false,true);
    c.rect(599,132,1,542,rgb(0x344148));

    if(work->hasQr){
      c.rect(72,542,504,1,rgb(0x344148));
      renderSourceQr(c,72,551,132,work->qrSize,work->qrBits,(size_t(work->qrSize)*work->qrSize+7)/8);
      c.text(224,602,19,"原典を開く",foreground);
      if(work->sourceUrl[0]){
        const auto url=uitext::fitText(work->sourceUrl,350,14,13,0);
        c.text(224,631,url.size,url.value,secondary);
      }
    }else if(work->sourceUrl[0]){
      const auto url=uitext::fitText(work->sourceUrl,504,15,13,0);
      c.text(72,664,url.size,url.value,secondary);
    }

    constexpr int metadataX=620,rightColumnX=1008,contentWidth=592;
    const auto print=[&](int x,int y,std::string_view text,int font,int width,Color color){
      const auto fitted=uitext::fitText(text,width,font,std::min(font,14),0);
      c.text(x,y,fitted.size,fitted.value,color);
    };
    const auto field=[&](int x,int y,int width,std::string_view label,std::string_view value){
      c.text(x,y,15,label,accent);
      print(x,y+25,value,18,width,foreground);
    };
    const bool translated=work->titleJa[0]&&std::strcmp(work->titleJa,work->title)!=0;
    const std::string_view title=work->titleJa[0]?work->titleJa:work->title;
    int y=165;
    for(const auto& line:uitext::wrapPixels(title,contentWidth,29,2)){
      print(metadataX,y,line,29,contentWidth,foreground);
      y+=34;
    }
    if(translated&&work->title[0]){
      const std::string original=std::string("原題  ")+work->title;
      for(const auto& line:uitext::wrapPixels(original,contentWidth,18,2)){
        print(metadataX,y,line,18,contentWidth,secondary);
        y+=24;
      }
    }
    y=std::max(256,y+12);
    field(metadataX,y,360,"作者",work->creatorJa[0]?work->creatorJa:work->creator[0]?work->creator:"作者情報なし");
    field(rightColumnX,y,204,"制作年",work->creationDate[0]?work->creationDate:"不詳");
    y+=53;
    field(metadataX,y,360,"所蔵・提供",work->institution[0]?work->institution:work->provider);
    std::string license=work->rightsIdentifier;
    if(work->rightsAttribution[0]){
      if(!license.empty())license+="  ";
      license+=work->rightsAttribution;
    }
    field(rightColumnX,y,204,"ライセンス",license);
    y+=43;
    c.rect(metadataX,y,contentWidth,1,rgb(0x344148));
    y+=25;
    c.text(metadataX,y,15,"作品解説",accent);
    const bool hasLongDescription=detailData&&detailData->descriptionLong[0];
    if(hasLongDescription?detailData->descriptionLongAi:work->descriptionAi)c.text(1212,y,14,"AI生成の解説",accent,true);
    const std::string_view description=hasLongDescription?detailData->descriptionLong:
      work->descriptionJa[0]?work->descriptionJa:
      (work->description[0]?work->description:"提供元の作品解説はありません");
    y+=26;
    const bool longText=hasLongDescription;
    const int descriptionFont=longText?20:18;
    const int descriptionLineHeight=longText?27:24;
    const size_t pageLineLimit=static_cast<size_t>(std::max(1,(641-y)/descriptionLineHeight+1));
    const auto breaks=descriptionBreaks(description,contentWidth,descriptionFont,pageLineLimit);
    const size_t pageCount=breaks.size()-1;
    if(descriptionPages)*descriptionPages=pageCount;
    const size_t page=position?position->resolve(breaks,descriptionPage):std::min(descriptionPage,pageCount-1);
    const auto pageText=description.substr(breaks[page],breaks[page+1]-breaks[page]);
    for(const auto& line:uitext::wrapPixels(pageText,contentWidth,descriptionFont,1000)){
      print(metadataX,y,line,descriptionFont,contentWidth,secondary);
      y+=descriptionLineHeight;
    }
    if(pageCount>1){
      button(c,descriptionPrevButton,"解説 前へ",page>0?foreground:secondary,16);
      button(c,descriptionNextButton,"解説 次へ",page+1<pageCount?foreground:secondary,16);
      c.text(916,676,16,"解説 "+std::to_string(page+1)+" / "+std::to_string(pageCount),secondary,false,true);
    }
    navigation(c,index,data?data->count:0,foreground,secondary);
    if(notificationVisible)c.rect(0,796,1280,4,accent);
    return;
  }

  if(imageFirst){
    const int imageBottom=notificationVisible?755:800;
    if(work){
      if(!artwork(c,image,work,0,0,1280,imageBottom,true))
        c.text(640,imageBottom/2,30,"作品画像を読み込み中",secondary,false,true);
      const char* title=work->titleJa[0]?work->titleJa:work->title;
      const auto label=uitext::fitText(title,820,26,18,0);
      const auto metrics=aa::SmoothFont::measureScaled(label.value,label.size,aa::SmoothFont::kUiSize);
      const int advance=metrics.complete?metrics.advance:uitext::conservativeTextAdvance(label.value,label.size);
      const int captionWidth=std::clamp(advance+36,120,856);
      const std::string_view provider=work->institution[0]?work->institution:work->provider;
      const bool showProvider=mode==GalleryViewMode::Museum&&!provider.empty();
      const int captionHeight=showProvider?64:44;
      const int captionTop=imageBottom-22-captionHeight;
      c.rect(24,captionTop,captionWidth,captionHeight,rgb(0x131a20));
      c.text(42,captionTop+31,label.size,label.value,foreground);
      if(showProvider){
        const auto credit=uitext::fitText(provider,captionWidth-36,15,13,0);
        c.text(42,captionTop+52,credit.size,credit.value,secondary);
      }
    }else{
      c.text(640,330,34,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",secondary,false,true);
      c.text(640,374,19,emptyFiltered?"お気に入り・履歴・非表示の設定を確認してください":"通信が回復すると自動で取得します",secondary,false,true);
    }
    if(showClock&&!clock.empty()){
      c.rect(1158,16,98,34,rgb(0x131a20));
      c.text(1207,40,19,clock,secondary,false,true);
    }
    return;
  }

  if(!work){
    c.text(640,330,34,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",secondary,false,true);
    c.text(640,374,19,emptyFiltered?"お気に入り・履歴・非表示の設定を確認してください":"通信が回復すると自動で取得します",secondary,false,true);
    if(notificationVisible)c.rect(0,796,1280,4,accent);
    return;
  }

  const char* title=work->titleJa[0]?work->titleJa:work->title;
  const char* creator=work->creatorJa[0]?work->creatorJa:work->creator;
  const char* institution=work->institution[0]?work->institution:work->provider;
  const char* description=work->descriptionJa[0]?work->descriptionJa:work->description;
  const std::string rights=std::string(work->provider)+"  ·  "+work->rightsIdentifier;
  const int artworkTop=showClock?kArtworkTopWithClock:kArtworkTopWithoutClock;
  const int creditBaseline=notificationVisible?742:760;

  if(mode==GalleryViewMode::Curator){
    // Exhibition label paired with an artwork-first column and a bounded copy column.
    const bool drawn=artwork(c,image,work,48,artworkTop,700,kArtworkBottom-artworkTop-36);
    if(!drawn)c.text(398,388,27,"作品画像を読み込み中",secondary,false,true);
    const auto titleLines=wrap(title,30,3);
    int y=101;for(const auto& line:titleLines){c.text(784,y,28,line,foreground);y+=35;}
    y+=10;
    c.text(784,y,19,uitext::fitText(creator[0]?creator:"作者情報なし",436,19,14,0).value,secondary);y+=31;
    c.text(784,y,17,uitext::fitText(work->creationDate[0]?work->creationDate:"制作年不詳",436,17,13,0).value,secondary);y+=29;
    c.text(784,y,17,uitext::fitText(institution,436,17,13,0).value,secondary);y+=20;
    c.rect(784,y,436,1,rgb(0x344148));y+=28;
    const std::string_view curatorDescription=description[0]?description:"提供元に日本語解説はありません";
    // Use the full vertical space above the fixed attribution footer. The
    // provider payload is bounded to 512 UTF-8 bytes, so this also leaves room
    // for the longest supported Japanese descriptions without a page control.
    const size_t descriptionLineLimit=static_cast<size_t>(std::max(1,(670-y)/28));
    const auto lines=wrap(curatorDescription,42,descriptionLineLimit);
    for(const auto& line:lines){c.text(784,y,18,uitext::fitText(line,436,18,14,0).value,secondary);y+=28;}
    c.text(784,702,15,work->descriptionAi?"AI生成の解説":"提供元の作品情報",accent);
    c.text(48,creditBaseline,15,uitext::fitText(rights,690,15,12,0).value,secondary);
  } else {
    // Year and place sit alongside the archival image; no auxiliary heading or buttons.
    const bool drawn=artwork(c,image,work,48,artworkTop,820,648-artworkTop);
    if(!drawn)c.text(458,380,27,"資料画像を読み込み中",secondary,false,true);
    c.text(920,94,18,"制作・撮影年",accent);
    const auto year=work->creationDate[0]?uitext::fitText(work->creationDate,300,46,10,0).value:"不詳";
    c.text(920,160,43,year,foreground);
    c.rect(920,190,300,1,rgb(0x344148));
    c.text(920,236,18,"地域",accent);
    c.text(920,278,24,uitext::fitText(work->country[0]?work->country:"地域不詳",300,24,14,0).value,foreground);
    c.text(920,342,18,"所蔵・提供",accent);
    int institutionY=380;for(const auto& line:wrap(institution,20,3)){c.text(920,institutionY,19,uitext::fitText(line,300,19,14,0).value,secondary);institutionY+=26;}
    const auto titleLines=wrap(title,70,2);int historicalTitleY=685;
    for(const auto& line:titleLines){c.text(48,historicalTitleY,25,line,foreground);historicalTitleY+=30;}
    c.text(48,creditBaseline,15,uitext::fitText(rights,690,15,12,0).value,secondary);
  }
  if(notificationVisible)c.rect(0,796,1280,4,accent);
}

}  // namespace pixovue::gallery
