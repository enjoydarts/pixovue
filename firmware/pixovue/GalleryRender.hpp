#pragma once

#define PIXOVUE_GALLERY_EDITORIAL 1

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
inline constexpr ButtonBounds actionBounds[]={{284,639,237,61},{521,639,237,61},{758,639,237,61}};
inline constexpr ButtonBounds previousButton{48,700,394,55};
inline constexpr ButtonBounds nextButton{837,700,395,55};
inline constexpr ButtonBounds closeDetailButton{995,639,237,61};

inline bool ownsTap(SceneId scene,bool shortStationaryTap) {
  return scene==SceneId::Gallery&&shortStationaryTap;
}

inline int workActionAt(int x,int y) {
  for(size_t i=0;i<std::size(actionBounds);++i)if(actionBounds[i].contains(x,y))return int(i);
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

inline bool sourceLink(std::string_view url) {
  if(url.substr(0,8)=="https://")url.remove_prefix(8);
  else if(url.substr(0,7)=="http://")url.remove_prefix(7);
  else return false;
  const auto host=url.substr(0,url.find_first_of("/?#"));
  if(host.empty()||host.front()=='.'||host.back()=='.'||host.find('@')!=host.npos)return false;
  return std::none_of(url.begin(),url.end(),[](unsigned char ch){return ch<=32||ch==127||ch==92;});
}

enum class BrowseMode { None, Favorites, History, Hidden, Exhibition, Masterpieces };

struct BrowseRow {
  std::string title, detail, value, id;
};

struct BrowseList {
  BrowseMode mode=BrowseMode::None;
  std::vector<BrowseRow> rows;
  size_t selected=0;
};

inline std::string_view browseTitle(BrowseMode mode) {
  switch(mode){
    case BrowseMode::Favorites:return "お気に入り";
    case BrowseMode::History:return "履歴";
    case BrowseMode::Hidden:return "非表示管理";
    case BrowseMode::Exhibition:return "展示選択";
    case BrowseMode::Masterpieces:return "名画";
    default:return {};
  }
}

inline ButtonBounds stripButton(bool portrait,int index,int columns=3,int top=-1) {
  const int width=portrait?704:1184;
  const int x=48+index*width/columns;
  return {x,top<0?(portrait?1112:661):top,48+(index+1)*width/columns-x,top==700?55:62};
}

inline void strip(Canvas& c,bool portrait,std::initializer_list<std::string_view> labels,
                  std::initializer_list<bool> enabled,int top=-1) {
  const auto p=observatory::palette(true);
  const int columns=int(labels.size());
  const auto first=stripButton(portrait,0,columns,top);
  c.rect(first.x,first.y,c.width()-96,1,p.rule);
  int i=0;
  for(const auto caption:labels) {
    const auto box=stripButton(portrait,i,columns,top);
    if(i)c.rect(box.x,box.y+12,1,36,p.rule);
    observatory::label(c,box.x+6,box.y+41,box.w-12,caption,23,*(enabled.begin()+i)?p.accent:p.faint,true);
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    if(*(enabled.begin()+i))c.traceAction(box.x,box.y,box.w,box.h,caption);
#endif
    ++i;
  }
}

inline constexpr size_t browsePageSize=4;
inline ButtonBounds browseRowBox(bool portrait,int index) {
  return {portrait?48:640,(portrait?610:165)+index*100,portrait?704:592,100};
}

inline void browseView(Canvas& c,const GalleryArtwork* work,const Image* image,const BrowseList& list,bool banner) {
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height();
  const auto title=browseTitle(list.mode);
  observatory::header(c,p,portrait,"ギャラリー",std::string(title));
  artwork(c,image,work,48,169,portrait?704:530,portrait?390:450);
  const size_t first=list.selected/browsePageSize*browsePageSize;
  for(size_t i=first;i<list.rows.size()&&i<first+browsePageSize;++i) {
    const auto box=browseRowBox(portrait,int(i-first));
    const auto& row=list.rows[i];
    c.rect(box.x,box.y,box.w,1,p.rule);
    if(i==list.selected)c.rect(box.x,box.y+15,3,62,p.accent);
    observatory::label(c,box.x+12,box.y+39,box.w-235,row.title,27,p.ink);
    observatory::label(c,box.x+12,box.y+72,box.w-235,row.detail,22,p.muted);
    observatory::label(c,box.x+box.w-206,box.y+45,198,row.value,25,
        i==list.selected?p.accent:p.ink,false,true);
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    c.traceAction(box.x,box.y,box.w,box.h,row.title);
#endif
  }
  if(list.rows.empty()){
    const auto box=browseRowBox(portrait,0);
    observatory::label(c,box.x,box.y+55,box.w,"登録された項目がありません",28,p.muted);
  }
  strip(c,portrait,{"前へ","戻る","選択"},{list.rows.size()>1,true,!list.rows.empty()});
  observatory::footer(c,p,portrait,banner,"Gallery");
}

inline void emptyView(Canvas& c,bool portrait,bool banner,bool loading,bool filtered,bool controls) {
  const auto p=observatory::palette(true);
  observatory::header(c,p,portrait,"ギャラリー",filtered?"絞り込み結果なし":loading?"画像待機":"作品なし");
  const auto title=filtered?"条件に一致する作品なし":loading?"作品を取得中":"作品がありません";
  const auto note=filtered?"お気に入り・履歴・展示の絞り込み条件を確認してください":
      loading?"取得した作品は準備ができ次第表示します":"選択中の展示に表示できる作品はありません";
  observatory::emptyState(c,p,portrait,title,note);
  if(controls)strip(c,portrait,{"前の作品","戻る",filtered?"条件変更":"次の作品"},{false,true,true});
  observatory::footer(c,p,portrait,banner,"Gallery");
}

inline std::string attribution(const GalleryArtwork& work) {
  std::string credit;
  for(const auto text:{work.institution[0]?work.institution:work.provider,work.rightsIdentifier,work.rightsAttribution})
    if(text[0]){if(!credit.empty())credit+="　";credit+=text;}
  return credit;
}

inline void readerView(Canvas& c,const GalleryArtwork& work,const GalleryData* detailData,
                       bool banner,size_t requested,size_t* pageCount,ReadingPosition* position) {
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height();
  const int width=c.width()-96,lineStep=59;
  const std::string credit=attribution(work);
  const auto creditLines=uitext::wrapPixels(credit,width,16,12);
  const int extra=std::max(0,int(creditLines.size())-2)*18;
  const int bodyY=365+extra;
  const int rows=std::min(portrait?12:5,1+(stripButton(portrait,0).y-24-bodyY)/lineStep);
  const bool expanded=detailData&&detailData->descriptionLong[0];
  const std::string_view desc=expanded?detailData->descriptionLong:work.descriptionJa[0]?work.descriptionJa:
      work.description[0]?work.description:"提供元の作品解説はありません";
  const bool ai=expanded?detailData->descriptionLongAi:work.descriptionAi;
  constexpr int bodyFont=36;
  const auto breaks=descriptionBreaks(desc,width,bodyFont,rows);
  const size_t pages=breaks.size()-1;
  const size_t page=position?position->resolve(breaks,requested):std::min(requested,pages-1);
  if(pageCount)*pageCount=pages;
  const std::string counter=std::to_string(page+1)+" / "+std::to_string(pages);
  observatory::header(c,p,portrait,"ギャラリー","作品解説　"+counter+(ai?"　AI生成の解説":""));
  const auto title=work.titleJa[0]?work.titleJa:work.title;
  const auto author=work.creatorJa[0]?work.creatorJa:work.creator;
  observatory::label(c,48,212,width,title,56,p.ink);
  std::string caption(author);
  if(work.creationDate[0])caption+="　"+std::string(work.creationDate);
  if(work.institution[0]||work.provider[0])
    caption+="　"+std::string(work.institution[0]?work.institution:work.provider);
  observatory::label(c,48,268,width,caption,24,p.muted);
  const auto text=desc.substr(breaks[page],breaks[page+1]-breaks[page]);
  if(creditLines.size()>1)
    for(size_t i=0;i<creditLines.size();++i)
      observatory::label(c,48,300+int(i)*18,width,creditLines[i],16,p.faint);
  const auto lines=uitext::wrapPixels(text,width,bodyFont,rows);
  for(size_t i=0;i<lines.size();++i)
    observatory::label(c,48,bodyY+int(i)*lineStep,width,lines[i],bodyFont,p.ink);
  strip(c,portrait,{"前へ","戻る","次へ"},{page>0,true,page+1<pages});
  if(creditLines.size()<=1)observatory::footer(c,p,portrait,banner,credit);
}


inline int detailActionAt(bool portrait,int x,int y) {
  for(int index=0;index<5;++index)
    if(stripButton(portrait,index,5,portrait?1070:639).contains(x,y))return index;
  return -1;
}

inline ButtonBounds filterBox(bool portrait,int index) {
  const int left=48,width=portrait?704:1184;
  const int x=left+index*width/4;
  return {x,126,left+(index+1)*width/4-x,46};
}

inline void detailView(Canvas& c,const GalleryArtwork& work,const Image* image,
                       bool favorite,bool pinned,bool hidden,bool banner,
                       std::string_view exhibition,size_t index,size_t count,bool canBrowse) {
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height();
  observatory::header(c,p,portrait,"ギャラリー","作品情報");
  const std::string_view filters[]={"展示選択","お気に入り一覧","履歴","非表示管理"};
  for(int i=0;i<4;++i) {
    const auto box=filterBox(portrait,i);
    observatory::label(c,box.x,box.y+31,box.w,filters[i],20,p.accent,true);
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    c.traceAction(box.x,box.y,box.w,box.h,filters[i]);
#endif
  }
  const auto credit=uitext::wrapPixels(attribution(work),c.width()-96,20,10);
  const int extra=portrait?std::max(0,int(credit.size())-2)*22:0;
  if(!artwork(c,image,&work,48,181,portrait?704:638,portrait?430-extra:390))
    observatory::label(c,48,portrait?380:358,portrait?704:638,"作品を取得中",28,p.muted,true);
  const int x=portrait?48:722,w=portrait?704:510;
  const int y=portrait?678-extra:237;
  const auto author=work.creatorJa[0]?work.creatorJa:work.creator;
  observatory::label(c,x,y,w,work.titleJa[0]?work.titleJa:work.title,54,p.ink);
  observatory::label(c,x,y+55,w,std::string(author)+"　"+work.creationDate,26,p.muted);

  const bool qr=work.hasQr&&sourceLink(work.sourceUrl);
  const int fieldsW=w-(qr?154:0);
  const auto row=[&](int rowIndex,std::string_view name,std::string_view value) {
    const int top=y+80+rowIndex*(portrait?63:62);
    c.rect(x,top,fieldsW,1,p.rule);
    observatory::label(c,x,top+39,98,name,23,p.muted);
    observatory::label(c,x+108,top+39,fieldsW-108,value.empty()?"—":value,24,p.ink,false,true);
  };
  row(0,"出典",work.institution[0]?work.institution:work.provider);
  row(1,"権利",work.rightsIdentifier);
  row(2,"展示",exhibition.empty()?work.category:exhibition);
  if(qr) {
    renderSourceQr(c,x+w-132,y+88,130,work.qrSize,work.qrBits,(size_t(work.qrSize)*work.qrSize+7)/8);
    observatory::label(c,x+w-140,y+246,140,"原典を開く",17,p.muted,true);
  }
  if(sourceLink(work.sourceUrl))observatory::label(c,x,y+291,w,work.sourceUrl,17,p.muted);
  for(size_t line=0;line<credit.size();++line)
    observatory::label(c,48,(portrait?1051:620)-22*int(credit.size()-1-line),c.width()-96,credit[line],20,p.muted);
  strip(c,portrait,{"解説",favorite?"お気に入り解除":"お気に入り",pinned?"固定解除":"固定",
      hidden?"表示に戻す":"非表示","戻る"},{true,true,true,true,true},portrait?1070:639);
  if(canBrowse)strip(c,portrait,{"前の作品",count?std::to_string(index+1)+" / "+std::to_string(count):"", "次の作品"},
      {canBrowse,false,canBrowse},portrait?1138:700);
  observatory::footer(c,p,portrait,banner,"作品情報");
}

inline void exhibitionView(Canvas& c,const GalleryArtwork& work,const Image* image,
    GalleryViewMode mode,bool showClock,std::string_view clock,bool pinned,bool banner) {
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height(), immersive=mode==GalleryViewMode::Immersive;
  const int w=c.width(), bottom=portrait?(banner?1220:1280):banner?755:800, top=portrait?46:0;
  const int width=w-96;
  const auto title=work.titleJa[0]?work.titleJa:work.title;
  const auto creator=work.creatorJa[0]?work.creatorJa:work.creator;
  const auto rights=uitext::wrapPixels(attribution(work),width,17,12);
  const int extra=22*std::max(0,int(rights.size())-1);
  const int caption=bottom-(portrait?110:74)-extra;
  const int imageBottom=bottom-(immersive?(rights.empty()?40:64):portrait?176:128)-extra;
  artwork(c,image,&work,0,top,w,imageBottom-top,false);
  const int titleY=immersive?bottom-22-extra-(rights.empty()?0:22):caption;
  const int creditY=caption+(portrait?43:34);
  if(immersive){
    const std::string text=std::string(title)+"　"+creator;
    observatory::label(c,48,titleY,width-(showClock?145:0),text,17,p.muted);
  }else{
    observatory::label(c,48,titleY,width-145,title,43,p.ink);
    observatory::label(c,48,creditY,width-145,std::string(creator)+"　"+work.creationDate,21,p.muted);
  }
  if(showClock&&!clock.empty())observatory::label(c,w-182,titleY,134,clock,immersive?19:28,p.muted,false,true);
  if(pinned&&!immersive)observatory::label(c,w-182,creditY,134,"固定中",22,p.accent,false,true);
  for(size_t i=0;i<rights.size();++i)
    observatory::label(c,48,bottom-17-extra+22*int(i),width,rights[i],17,p.faint);
}

inline void editorialView(Canvas& c,const GalleryArtwork& work,const Image* image,GalleryViewMode mode,
                          bool showClock,std::string_view clock,bool banner) {
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height(),historical=mode==GalleryViewMode::Historical;
  const std::string heading=historical?"歴史資料":"作品解説";
  observatory::header(c,p,portrait,"ギャラリー",heading);
  if(showClock)observatory::label(c,c.width()-180,102,132,clock,24,p.muted,false,true);
  artwork(c,image,&work,48,150,portrait?704:700,portrait?590:515);
  const int x=portrait?48:785,w=portrait?704:447,y=portrait?840:226;
  const auto title=work.titleJa[0]?work.titleJa:work.title;
  const auto creator=work.creatorJa[0]?work.creatorJa:work.creator;
  observatory::label(c,x,y,w,title,44,p.ink);
  observatory::label(c,x,y+58,w,std::string(creator)+"　"+work.creationDate,24,p.muted);
  const std::string_view desc=work.descriptionJa[0]?work.descriptionJa:work.description[0]?work.description:
      historical?"提供元の資料解説はありません":"提供元の作品解説はありません";
  const auto credit=uitext::wrapPixels(attribution(work),c.width()-96,17,12);
  const int creditLast=portrait?(banner?1211:1232):748;
  const int creditFirst=creditLast-22*std::max(0,int(credit.size())-1);
  const int first=y+113,limit=std::min(portrait?1144:650,creditFirst-82);
  int size=25,step=size+12;
  auto body=uitext::wrapPixels(desc,w,size,64);
  while(size>17&&first+(int(body.size())-1)*step>limit){
    --size;step=size+10;body=uitext::wrapPixels(desc,w,size,64);
  }
  for(size_t i=0;i<body.size()&&first+int(i)*step<=limit;++i)
    observatory::label(c,x,first+int(i)*step,w,body[i],size,p.ink);
  if(work.descriptionAi)observatory::label(c,x,creditFirst-24,w,"AI生成の解説",17,p.accent);
  if(historical&&(work.country[0]||work.category[0])) {
    const int metaY=std::min(limit,first+std::max(0,int(body.size())-1)*step)+35;
    observatory::label(c,x,metaY,w,std::string(work.country)+"　"+work.category,20,p.muted);
  }
  for(size_t i=0;i<credit.size();++i)
    observatory::label(c,48,creditFirst+int(i)*22,c.width()-96,credit[i],17,p.faint);
}

inline void render(Canvas& c,const GalleryData* data,size_t index,const Image* image,
                   GalleryViewMode mode,bool showClock,std::string_view clock,
                   bool favorite=false,bool pinned=false,bool notificationVisible=false,
                   bool detail=false,bool hidden=false,bool favoritesOnly=false,bool historyMode=false,
                   std::string_view exhibition={},bool emptyFiltered=false,
                   const GalleryArtwork* detailArtwork=nullptr,
                   const GalleryData* detailData=nullptr,size_t descriptionPage=0,
                   size_t* descriptionPages=nullptr,ReadingPosition* position=nullptr,
                   bool reading=false,const BrowseList* list=nullptr) {
  if(descriptionPages)*descriptionPages=1;
  const auto* work=selected(data,index);
  if(detail&&work&&detailArtwork&&detailArtwork->id[0]&&std::strcmp(work->id,detailArtwork->id)==0)
    work=detailArtwork;
  const auto p=observatory::palette(true);
  const bool portrait=c.width()<c.height();
  if(list&&list->mode!=BrowseMode::None)return browseView(c,work,image,*list,notificationVisible);
  if(!work||!image||!image->pixels||std::strcmp(image->id,work->imageId)) {
    if(!work||!detail) {
      const bool filtered=emptyFiltered||favoritesOnly||historyMode;
      const bool loading=work||!data||!data->valid;
      return emptyView(c,portrait,notificationVisible,loading,filtered,true);
    }
  }
  c.fill(p.bg);
  if(detail) {
    if(reading)return readerView(c,*work,detailData,notificationVisible,descriptionPage,descriptionPages,position);
    return detailView(c,*work,image,favorite,pinned,hidden,notificationVisible,exhibition,index,data->count,
        favoritesOnly||historyMode||(!pinned&&data->count>1));
  }
  if(mode==GalleryViewMode::Museum||mode==GalleryViewMode::Immersive)
    return exhibitionView(c,*work,image,mode,showClock,clock,pinned,notificationVisible);
  editorialView(c,*work,image,mode,showClock,clock,notificationVisible);
}

}  // namespace pixovue::gallery
