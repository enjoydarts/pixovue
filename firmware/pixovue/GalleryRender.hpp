#pragma once

#include <cstring>
#include "GalleryData.hpp"
#include "GalleryQr.hpp"
#include "UiText.hpp"
#include "ObservatoryStyle.hpp"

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
  linesPerPage=std::max<size_t>(1,linesPerPage);
  size_t pos=0;
  while(pos<text.size()){
    size_t lastStop=0,stopLine=0;
    for(size_t line=0;line<linesPerPage&&pos<text.size();++line){
      const auto end=uitext::lineEnd(text,pos,width,font);
      const auto stop=text.substr(pos,end-pos).rfind("。");
      if(stop!=std::string_view::npos){
        lastStop=pos+stop+std::strlen("。");
        stopLine=line;
      }
      pos=end;
      if(pos<text.size()&&text[pos]=='\n'){
        if(lastStop==pos)++lastStop;
        ++pos;
      }
    }
    if(pos<text.size()&&lastStop>breaks.back()&&stopLine+3>=linesPerPage)pos=lastStop;
    breaks.push_back(pos);
  }
  if(breaks.size()==1)breaks.push_back(0);
  return breaks;
}

inline const GalleryArtwork* selected(const GalleryData* data, size_t index) {
  return data && data->valid && index < data->count ? &data->artworks[index] : nullptr;
}

inline bool artwork(Canvas& c,const Image* image,const GalleryArtwork* work,int x,int y,int w,int h,
                    bool fullScreen=true) {

  if(!work||!image||!image->pixels||!image->id[0]||std::strcmp(image->id,work->imageId))return false;
  const int sourceW=image->width,sourceH=image->height;
  const int boundW=w,boundH=h;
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
  c.rect(box.x,box.y,box.w,box.h,rgb(0x20302b));
  const int size=std::max(19,font);
  observatory::label(c,box.x+6,box.y+(box.h+size)/2,box.w-12,label,size,color,true);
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
  const std::string exhibitionLabel=exhibition.empty()?"企画展を選ぶ":"企画展 ・ "+std::string(exhibition);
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

inline bool sourceLink(std::string_view url) {
  if(url.substr(0,8)=="https://")url.remove_prefix(8);
  else if(url.substr(0,7)=="http://")url.remove_prefix(7);
  else return false;
  const auto host=url.substr(0,url.find_first_of("/?#"));
  if(host.empty()||host.front()=='.'||host.back()=='.'||host.find('@')!=host.npos)return false;
  return std::none_of(url.begin(),url.end(),[](unsigned char ch){return ch<=32||ch==127||ch==92;});
}

// Reserve only the type area. Fit the original image once and never paint
// decoration, status or the credit over the artwork.
inline void exhibitionView(Canvas& c,const GalleryArtwork* work,const Image* image,
    GalleryViewMode mode,bool showClock,std::string_view clock,bool pinned,bool banner,
    bool filtered,size_t index,size_t count) {
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height(),immersive=mode==GalleryViewMode::Immersive;
  const int w=c.width(),bottom=portrait?1220:banner?755:800,top=portrait?46:0;
  const int textWidth=w-96;
  if(!work) {
    observatory::label(c,48,bottom/2,textWidth,filtered?"表示できる作品がありません":"作品を読み込み中",46,p.ink);
    c.rect(48,bottom/2+36,textWidth,1,p.rule);
    observatory::label(c,48,bottom/2+91,textWidth,filtered?"フィルターを解除してください":"通信が回復すると自動で取得します",24,p.muted);
    return;
  }
  const auto title=work->titleJa[0]?work->titleJa:work->title;
  const auto creator=work->creatorJa[0]?work->creatorJa:work->creator;
  const std::string credit=std::string(creator)+"　"+work->creationDate+"　"+
    (work->institution[0]?work->institution:work->provider);
  const std::string rights=std::string(work->rightsIdentifier)+"　"+work->rightsAttribution;
  const int lineWidth=textWidth-((portrait||showClock||pinned)?146:0);
  const auto lines=uitext::wrapPixels(rights,textWidth,17,10);
  const int reserve=int(lines.size())*22;
  const int base=bottom-reserve-18;
  const int imageBottom=base-(immersive?(portrait?63:36):108);
  if(!artwork(c,image,work,0,top,w,imageBottom-top,true))
    observatory::label(c,48,(top+imageBottom)/2,textWidth,"作品画像を読み込み中",30,p.muted,true);
  const int titleY=base-(immersive?(portrait?30:0):48);
  if(immersive&&!portrait)observatory::label(c,48,titleY,lineWidth,std::string(title)+"　"+credit,20,p.muted);
  else{
    observatory::label(c,48,titleY,lineWidth,title,immersive?23:42,p.ink);
    observatory::label(c,48,base,lineWidth,credit,immersive?18:22,p.muted);
  }
  if(showClock&&!clock.empty())observatory::label(c,w-182,titleY,134,clock,immersive?21:28,p.ink,false,true);
  if((pinned&&!immersive)||portrait)observatory::label(c,w-182,base,134,pinned?"固定中":
      std::to_string(index+1)+" / "+std::to_string(count),19,p.accent,false,true);
  for(size_t i=0;i<lines.size();++i)
    observatory::label(c,48,base+25+22*int(i),textWidth,lines[i],17,p.faint);
}

inline void portraitArtwork(Canvas& c,const GalleryArtwork* work,const Image* image,
    size_t index,size_t count,GalleryViewMode mode,bool detail,bool showClock,std::string_view clock,
    bool favorite,bool pinned,bool hidden,bool favoritesOnly,bool historyMode,
    std::string_view exhibition,bool emptyFiltered,const GalleryData* detailData,
    size_t descriptionPage,size_t* descriptionPages,ReadingPosition* position) {
  const Color ink=rgb(0xf1f0e9),muted=rgb(0xbcc7c1),gold=rgb(0xd4b887);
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
    c.text(48,85,32,mode==GalleryViewMode::Curator?"作品解説":"歴史資料",ink);
    c.rect(48,123,704,1,rgb(0x344540));
    if(showClock)c.text(752,85,30,clock,muted,true);
  }
  if(!work){
    c.text(400,592,32,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",ink,false,true);
    c.text(400,650,24,emptyFiltered?"フィルターを解除してください":"通信が回復すると自動で取得します",muted,false,true);
    return;
  }
  const bool curator=!detail&&mode==GalleryViewMode::Curator;
  const bool historical=!detail&&mode==GalleryViewMode::Historical;

  // Attribution has priority over the image. Keep every line even for the
  // longest accepted rights identifier and credit, including with a source QR.
  const int w=detail&&(work->hasQr&&sourceLink(work->sourceUrl))?548:704;
  const std::string credit=std::string(work->rightsIdentifier)+"　"+work->rightsAttribution;
  const auto rights=uitext::wrapPixels(credit,w,20,16);
  const int reserve=std::max(0,int(rights.size())-1)*25;
  const int top=detail?206:150;
  const int caption=detail?561:curator?774:historical?870:1045;
  const int y=caption-reserve;
  const int height=y-top-(detail?48:60);
  const int imageInset=detail?36:48;
  if(!artwork(c,image,work,imageInset,top,c.width()-2*imageInset,height,true))
    c.text(400,top+height/2,27,"作品画像を読み込み中",muted,false,true);
  const auto title=work->titleJa[0]?work->titleJa:work->title;
  const auto creator=work->creatorJa[0]?work->creatorJa:work->creator[0]?work->creator:"作者情報なし";
  const auto provider=work->institution[0]?work->institution:work->provider;
  label(48,y,w,title,detail?34:42,ink);
  label(48,y+42,w,std::string(creator)+"　"+work->creationDate,27,gold);
  label(48,y+78,w,provider,23,muted);
  for(size_t i=0;i<rights.size();++i)c.text(48,y+111+25*int(i),20,rights[i],muted);
  if(!detail){
    if(curator){
      c.text(36,954,22,work->descriptionAi?"AI生成の解説":"作品解説",gold);
      const auto description=work->descriptionJa[0]?work->descriptionJa:
          work->description[0]?work->description:"提供元の作品解説はありません";
      paragraph(c,36,1001,26,728,4,description,ink);
    }else if(historical){
      label(36,1076,728,std::string(work->country)+"　"+work->category,25,muted);
      if(work->titleJa[0]&&work->title[0])label(36,1132,728,std::string("原題　")+work->title,23,ink);
    }
    c.text(752,1196,23,std::to_string(index+1)+" / "+std::to_string(count),gold,true);
    return;
  }
  if((work->hasQr&&sourceLink(work->sourceUrl)))renderSourceQr(c,612,518,152,work->qrSize,work->qrBits,(size_t(work->qrSize)*work->qrSize+7)/8);
  if(sourceLink(work->sourceUrl))label(36,709,728,work->sourceUrl,19,muted);
  const bool expanded=detailData&&detailData->descriptionLong[0];
  const std::string_view desc=expanded?detailData->descriptionLong:work->descriptionJa[0]?work->descriptionJa:
      work->description[0]?work->description:"提供元の作品解説はありません";
  c.rect(36,727,728,1,rgb(0x344540));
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
  const Color bg=rgb(0x0b1112), foreground=rgb(0xf1f0e9);
  const Color secondary=rgb(0xbcc7c1), accent=rgb(0xd4b887);
  c.fill(bg);
  if(!detail&&(mode==GalleryViewMode::Museum||mode==GalleryViewMode::Immersive))
    return exhibitionView(c,work,image,mode,showClock,clock,pinned,notificationVisible,emptyFiltered,index,data?data->count:0);
  if(c.width()<c.height()){
    portraitArtwork(c,work,image,index,data?data->count:0,mode,detail,showClock,clock,favorite,pinned,
        hidden,favoritesOnly,historyMode,exhibition,emptyFiltered,detailData,descriptionPage,descriptionPages,position);
    return;
  }
  if(showClock&&!clock.empty())c.text(48,37,19,clock,secondary);

  if(detail){
    detailControls(c,data,favorite,pinned,hidden,favoritesOnly,historyMode,exhibition,index,foreground,secondary,accent);
    if(!work){

      c.text(640,340,30,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",secondary,false,true);
      c.text(640,382,18,emptyFiltered?"上のフィルターを解除すると作品に戻れます":"通信が回復すると自動で取得します",secondary,false,true);
      navigation(c,0,data?data->count:0,foreground,secondary);

      return;
    }

    c.rect(48,111,1184,1,rgb(0x344540));
    const int imageBottom=(work->hasQr&&sourceLink(work->sourceUrl))?534:sourceLink(work->sourceUrl)?630:678;
    if(!artwork(c,image,work,48,124,536,imageBottom-124))
      c.text(324,(124+imageBottom)/2,22,"作品画像を読み込み中",secondary,false,true);
    c.rect(599,132,1,542,rgb(0x344540));

    if((work->hasQr&&sourceLink(work->sourceUrl))){
      c.rect(72,542,504,1,rgb(0x344540));
      renderSourceQr(c,72,551,132,work->qrSize,work->qrBits,(size_t(work->qrSize)*work->qrSize+7)/8);
      c.text(224,602,19,"原典を開く",foreground);
      if(sourceLink(work->sourceUrl)){
        const auto url=uitext::fitText(work->sourceUrl,350,14,13,0);
        c.text(224,631,url.size,url.value,secondary);
      }
    }else if(sourceLink(work->sourceUrl)){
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
    int y=168;
    for(const auto& line:uitext::wrapPixels(title,contentWidth,35,2)){
      print(metadataX,y,line,35,contentWidth,foreground);
      y+=42;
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
    c.rect(metadataX,y,contentWidth,1,rgb(0x344540));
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

    return;
  }


  if(!work){
    c.text(640,330,34,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",secondary,false,true);
    c.text(640,374,19,emptyFiltered?"お気に入り・履歴・非表示の設定を確認してください":"通信が回復すると自動で取得します",secondary,false,true);

    return;
  }

  const char* title=work->titleJa[0]?work->titleJa:work->title;
  const char* creator=work->creatorJa[0]?work->creatorJa:work->creator;
  const char* institution=work->institution[0]?work->institution:work->provider;
  const char* description=work->descriptionJa[0]?work->descriptionJa:work->description;
  const std::string rights=std::string(work->provider)+"  ・  "+work->rightsIdentifier;
  const int artworkTop=150;
  c.text(48,91,32,mode==GalleryViewMode::Curator?"作品解説":"歴史資料",foreground);
  c.rect(48,123,1184,1,rgb(0x344540));
  const int creditBaseline=notificationVisible?742:760;

  if(mode==GalleryViewMode::Curator){
    // Exhibition label paired with an artwork-first column and a bounded copy column.
    const bool drawn=artwork(c,image,work,48,artworkTop,700,515);
    if(!drawn)c.text(398,388,27,"作品画像を読み込み中",secondary,false,true);
    const auto titleLines=uitext::wrapPixels(title,436,34,3);
    int y=192;for(const auto& line:titleLines){observatory::label(c,784,y,436,line,34,foreground);y+=40;}
    y+=10;
    c.text(784,y,19,uitext::fitText(creator[0]?creator:"作者情報なし",436,19,14,0).value,secondary);y+=31;
    c.text(784,y,17,uitext::fitText(work->creationDate[0]?work->creationDate:"制作年不詳",436,17,13,0).value,secondary);y+=29;
    c.text(784,y,17,uitext::fitText(institution,436,17,13,0).value,secondary);y+=20;
    c.rect(784,y,436,1,rgb(0x344540));y+=28;
    const std::string_view curatorDescription=description[0]?description:"提供元に日本語解説はありません";
    // Use the full vertical space above the fixed attribution footer. The
    // provider payload is bounded to 512 UTF-8 bytes, so this also leaves room
    // for the longest supported Japanese descriptions without a page control.
    const size_t descriptionLineLimit=static_cast<size_t>(std::max(1,(670-y)/28+1));
    const auto lines=wrap(curatorDescription,42,descriptionLineLimit);
    for(const auto& line:lines){c.text(784,y,18,uitext::fitText(line,436,18,14,0).value,secondary);y+=28;}
    c.text(784,702,15,work->descriptionAi?"AI生成の解説":"提供元の作品情報",accent);
    c.text(48,creditBaseline,15,uitext::fitText(rights,690,15,12,0).value,secondary);
  } else {
    if(!artwork(c,image,work,48,artworkTop,700,515))
      c.text(398,388,27,"資料画像を読み込み中",secondary,false,true);
    int y=192;
    for(const auto& line:uitext::wrapPixels(title,447,36,2)){
      observatory::label(c,785,y,447,line,36,foreground);
      y+=44;
    }
    observatory::label(c,785,y+10,447,creator,23,secondary);
    y+=53;
    const auto field=[&](std::string_view name,std::string_view value){
      c.rect(785,y,447,1,rgb(0x344540));
      observatory::label(c,785,y+35,447,name,20,accent);
      observatory::label(c,785,y+82,447,value,32,foreground);
      y+=112;
    };
    field("制作・撮影年",work->creationDate[0]?work->creationDate:"不詳");
    field("地域",work->country[0]?work->country:"地域不詳");
    field("所蔵・提供",institution);
    observatory::label(c,48,creditBaseline,1184,rights,17,secondary);
  }

}

}  // namespace pixovue::gallery
