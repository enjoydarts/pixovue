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
inline constexpr ButtonBounds exhibitionButton{48,52,260,44};
inline constexpr ButtonBounds favoritesFilterButton{320,52,140,44};
inline constexpr ButtonBounds historyFilterButton{472,52,116,44};
inline constexpr ButtonBounds actionBounds[]={{600,52,154,44},{766,52,128,44},{906,52,128,44}};
inline constexpr ButtonBounds previousButton{856,741,156,45};
inline constexpr ButtonBounds nextButton{1024,741,208,45};
inline constexpr ButtonBounds closeDetailButton{1030,675,185,45};

inline int workActionAt(int x,int y) {
  for(size_t i=0;i<std::size(actionBounds);++i)if(actionBounds[i].contains(x,y))return int(i);
  return -1;
}

inline const GalleryArtwork* selected(const GalleryData* data, size_t index) {
  return data && data->valid && index < data->count ? &data->artworks[index] : nullptr;
}

inline int fitSize(int source, int bound, int otherSource, int otherBound) {
  if (source <= 0 || bound <= 0 || otherSource <= 0 || otherBound <= 0) return 0;
  const double scale = std::min(1.0, std::min(double(bound) / source, double(otherBound) / otherSource));
  return std::max(1, int(source * scale));
}

inline bool artwork(Canvas& c,const Image* image,const GalleryArtwork* work,int x,int y,int w,int h) {
  c.rect(x,y,w,h,rgb(0x19242a));
  if(!work||!image||!image->pixels||!image->id[0]||std::strcmp(image->id,work->imageId))return false;
  const int drawW=fitSize(image->width,w-16,image->height,h-16);
  const int drawH=fitSize(image->height,h-16,image->width,w-16);
  if(drawW<=0||drawH<=0)return false;
  return c.imageRgb565(x+(w-drawW)/2,y+(h-drawH)/2,drawW,drawH,image->width,image->height,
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
  c.text(820,771,17,count?std::to_string(index+1)+"  /  "+std::to_string(count):"0  /  0",secondary,false,true);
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

inline void render(Canvas& c,const GalleryData* data,size_t index,const Image* image,
                   GalleryViewMode mode,bool showClock,std::string_view clock,
                   bool favorite=false,bool pinned=false,bool notificationVisible=false,
                   bool detail=false,bool hidden=false,bool favoritesOnly=false,bool historyMode=false,
                   std::string_view exhibition={},bool emptyFiltered=false) {
  const auto* work=selected(data,index);
  const Color bg=rgb(0x11191e), panel=rgb(0x19242a), foreground=rgb(0xf1eee5);
  const Color secondary=rgb(0xb9c1bd), accent=rgb(0xd7ad72);
  c.fill(bg);
  // System status owns the top 48 pixels; the optional Gallery clock lives there.
  if(showClock&&!clock.empty())c.text(48,37,19,clock,secondary);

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

    c.rect(48,112,1184,548,panel);
    const bool drawn=artwork(c,image,work,64,128,552,516);
    if(!drawn)c.text(340,390,24,"作品画像を読み込み中",secondary,false,true);
    int y=156;
    c.text(648,y,17,"作品名",accent);y+=34;
    const auto originalTitle=wrap(work->title,38,2);
    for(const auto& line:originalTitle){c.text(648,y,25,line,foreground);y+=32;}
    if(work->titleJa[0]&&std::strcmp(work->titleJa,work->title)){
      y+=5;c.text(648,y,15,"日本語名",accent);y+=25;
      for(const auto& line:wrap(work->titleJa,38,2)){c.text(648,y,20,line,foreground);y+=27;}
    }
    y+=8;c.text(648,y,17,"作者・制作年",accent);y+=28;
    std::string maker=work->creator[0]?work->creator:"作者情報なし";
    if(work->creationDate[0])maker+="  ·  "+std::string(work->creationDate);
    c.text(648,y,18,uitext::fitText(maker,560,18,14,0).value,secondary);y+=38;
    c.text(648,y,17,"所蔵・提供",accent);y+=27;
    c.text(648,y,18,uitext::fitText(work->institution[0]?work->institution:work->provider,560,18,14,0).value,secondary);y+=38;
    c.text(648,y,17,"ライセンス",accent);y+=27;
    std::string license=work->rightsIdentifier;
    if(work->rightsAttribution[0])license+=" · "+std::string(work->rightsAttribution);
    c.text(648,y,17,uitext::fitText(license,560,17,14,0).value,secondary);
    c.text(648,516,17,"作品解説",accent);
    const auto description=wrap(work->descriptionJa[0]?work->descriptionJa:(work->description[0]?work->description:"提供元の作品解説はありません"),45,4);
    int descriptionY=544;
    for(const auto& line:description){c.text(648,descriptionY,17,uitext::fitText(line,560,17,14,0).value,secondary);descriptionY+=26;}
    if(work->descriptionAi)c.text(648,636,14,"AI生成の解説",accent);
    if(work->hasQr){renderSourceQr(c,1020,184,170,work->qrSize,work->qrBits,(size_t(work->qrSize)*work->qrSize+7)/8);
      c.text(1105,382,14,"原典を開く",secondary,false,true);}
    else c.text(1105,280,15,"原典QRコードなし",secondary,false,true);
    if(work->sourceUrl[0])c.text(64,695,14,uitext::fitText(work->sourceUrl,920,14,12,0).value,secondary);
    navigation(c,index,data?data->count:0,foreground,secondary);
    if(notificationVisible)c.rect(0,796,1280,4,accent);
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

  if(mode==GalleryViewMode::Immersive){
    // Image-first presentation with no on-canvas operation buttons.
    const bool drawn=artwork(c,image,work,24,56,1232,558);
    if(!drawn)c.text(640,380,30,"作品画像を読み込み中",secondary,false,true);
    c.rect(24,630,1232,140,panel);
    const auto lines=wrap(title,48,2);
    int y=667;for(const auto& line:lines){c.text(54,y,28,line,foreground);y+=34;}
    c.text(54,731,18,uitext::fitText(creator[0]?creator:"作者情報なし",740,18,14,0).value,secondary);
    c.text(1228,756,15,uitext::fitText(rights,650,15,12,0).value,secondary,true);
  } else if(mode==GalleryViewMode::Curator){
    // Exhibition label paired with an artwork-first column and a bounded copy column.
    const bool drawn=artwork(c,image,work,48,56,700,684);
    if(!drawn)c.text(398,388,27,"作品画像を読み込み中",secondary,false,true);
    const auto titleLines=wrap(title,30,3);
    int y=101;for(const auto& line:titleLines){c.text(784,y,28,line,foreground);y+=35;}
    y+=10;
    c.text(784,y,19,uitext::fitText(creator[0]?creator:"作者情報なし",436,19,14,0).value,secondary);y+=31;
    c.text(784,y,17,uitext::fitText(work->creationDate[0]?work->creationDate:"制作年不詳",436,17,13,0).value,secondary);y+=29;
    c.text(784,y,17,uitext::fitText(institution,436,17,13,0).value,secondary);y+=20;
    c.rect(784,y,436,1,rgb(0x344148));y+=28;
    const auto lines=wrap(description[0]?description:"提供元に日本語解説はありません",42,8);
    for(const auto& line:lines){c.text(784,y,18,uitext::fitText(line,436,18,14,0).value,secondary);y+=28;}
    c.text(784,702,15,work->descriptionAi?"AI生成の解説":"提供元の作品情報",accent);
    c.text(48,760,15,uitext::fitText(rights,690,15,12,0).value,secondary);
  } else if(mode==GalleryViewMode::Historical){
    // Year and place sit alongside the archival image; no auxiliary heading or buttons.
    const bool drawn=artwork(c,image,work,48,56,820,592);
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
    c.text(48,760,15,uitext::fitText(rights,690,15,12,0).value,secondary);
  } else {
    // Museum label: quiet border, generous image area, clear caption below.
    const bool drawn=artwork(c,image,work,24,56,1232,546);
    if(!drawn)c.text(640,350,30,"作品画像を読み込み中",secondary,false,true);
    const auto titleLines=wrap(title,48,2);
    int y=638;for(const auto& line:titleLines){c.text(56,y,30,line,foreground);y+=36;}
    c.text(56,711,19,uitext::fitText(creator[0]?creator:"作者情報なし",740,19,14,0).value,secondary);
    c.text(56,744,17,uitext::fitText(institution,740,17,13,0).value,secondary);
    c.text(1224,774,14,uitext::fitText(rights,650,14,12,0).value,secondary,true);
  }
  if(notificationVisible)c.rect(0,796,1280,4,accent);
}

}  // namespace pixovue::gallery
