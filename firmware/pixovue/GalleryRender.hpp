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

inline void actionButtons(Canvas& c,bool favorite,bool pinned,bool hidden,bool detail,Color secondary,Color accent) {
  constexpr int xs[]={520,650,780,910};
  const char* labels[]={favorite?"★ お気に入り":"☆ お気に入り",pinned?"固定中":"作品を固定",hidden?"非表示中":"今後非表示",detail?"閉じる":"作品詳細"};
  const bool active[]={favorite,pinned,hidden,detail};
  for(size_t i=0;i<4;++i){c.rect(xs[i],28,120,38,rgb(0x26343a));
    c.text(xs[i]+60,54,15,labels[i],active[i]?accent:secondary,false,true);}
}

inline void navigation(Canvas& c,size_t index,size_t count,Color foreground,Color secondary) {
  c.text(640,779,17,count?std::to_string(index+1)+"  /  "+std::to_string(count):"0  /  0",secondary,false,true);
  c.rect(858,740,150,44,rgb(0x26343a));c.rect(1020,740,196,44,rgb(0x26343a));
  c.text(933,769,19,"前の作品",foreground,false,true);
  c.text(1118,769,19,"次の作品",foreground,false,true);
}

inline void render(Canvas& c,const GalleryData* data,size_t index,const Image* image,
                   GalleryViewMode mode,bool showClock,std::string_view clock,
                   bool favorite=false,bool pinned=false,bool notificationVisible=false,
                   bool detail=false,bool hidden=false,bool favoritesOnly=false,bool historyMode=false,
                   std::string_view exhibition={},bool emptyFiltered=false) {
  const auto* work=selected(data,index);
  const Color bg=rgb(0x11191e), panel=rgb(0x19242a), foreground=rgb(0xf1eee5);
  const Color secondary=rgb(0xb9c1bd), accent=rgb(0xd7ad72);
  const char* modeName[]={"MUSEUM VIEW","IMMERSIVE VIEW","CURATOR VIEW","HISTORICAL VIEW"};
  const unsigned modeIndex=std::min<unsigned>(3,static_cast<unsigned>(mode));
  c.fill(bg);
  if(mode!=GalleryViewMode::Immersive){
    c.rect(0,0,1280,5,accent);
    c.text(64,48,23,"PIXOVUE  /  GALLERY",secondary);
    c.text(1216,48,19,modeName[modeIndex],secondary,true);
    actionButtons(c,favorite,pinned,hidden,detail,secondary,accent);
    if(showClock&&!clock.empty())c.text(1125,82,20,clock,secondary,true);
  }
  if(!work){
    c.text(640,330,34,emptyFiltered?"表示できる作品がありません":"作品を読み込み中",secondary,false,true);
    c.text(640,374,19,emptyFiltered?"お気に入り・履歴・非表示の設定を確認してください":"通信が回復すると自動で取得します",secondary,false,true);
    if(data&&data->exhibitionCount&&mode!=GalleryViewMode::Immersive){
      const std::string label=exhibition.empty()?"企画展を選ぶ":"企画展 · "+std::string(exhibition);
      c.rect(64,68,390,25,rgb(0x26343a));c.text(259,86,13,uitext::fitText(label,360,13,38,0).value,accent,false,true);
    }
    c.text(64,765,16,"Galleryの取得中も緊急情報の表示を優先します",secondary);
    if(notificationVisible)c.rect(0,796,1280,4,accent);
    return;
  }

  if(detail){
    c.rect(0,0,1280,5,accent);c.text(64,48,23,"PIXOVUE  /  GALLERY  /  作品詳細",secondary);
    c.rect(48,86,1184,654,panel);c.text(80,130,18,"作品名",accent);
    int y=177;for(const auto& line:wrap(work->title,34,3)){c.text(80,y,27,line,foreground);y+=36;}
    if(work->titleJa[0]){c.text(80,y+10,16,"日本語名",accent);y+=42;for(const auto& line:wrap(work->titleJa,34,2)){c.text(80,y,23,line,foreground);y+=31;}}
    y+=15;c.text(80,y,18,"作者・制作年",accent);y+=34;
    std::string maker=std::string(work->creator[0]?work->creator:"作者不詳");if(work->creationDate[0])maker+="  ·  "+std::string(work->creationDate);
    c.text(80,y,20,uitext::fitText(maker,590,20,40,0).value,secondary);y+=44;
    c.text(80,y,18,"所蔵・提供",accent);y+=32;c.text(80,y,19,uitext::fitText(work->institution[0]?work->institution:work->provider,590,19,48,0).value,secondary);y+=44;
    c.text(80,y,18,"ライセンス",accent);y+=31;std::string license=work->rightsIdentifier;if(work->rightsAttribution[0])license+=" · "+std::string(work->rightsAttribution);
    c.text(80,y,18,uitext::fitText(license,590,18,54,0).value,secondary);
    if(work->sourceUrl[0]){c.text(80,680,15,"原典",accent);c.text(126,680,15,uitext::fitText(work->sourceUrl,590,15,76,0).value,secondary);}
    if(work->hasQr)renderSourceQr(c,870,150,300,work->qrSize,work->qrBits,(size_t(work->qrSize)*work->qrSize+7)/8);
    else c.text(1020,300,18,"原典QRコードはありません",secondary,false,true);
    c.text(1020,490,17,"QRコードを読み取ると",secondary,false,true);c.text(1020,520,17,"所蔵機関の原典を開けます",secondary,false,true);
    c.rect(1030,675,160,42,rgb(0x26343a));c.text(1110,703,17,"詳細を閉じる",foreground,false,true);
    if(notificationVisible)c.rect(0,796,1280,4,accent);
    return;
  }

  const char* title=work->titleJa[0]?work->titleJa:work->title;
  const char* creator=work->creatorJa[0]?work->creatorJa:work->creator;
  const char* institution=work->institution[0]?work->institution:work->provider;
  const char* description=work->descriptionJa[0]?work->descriptionJa:work->description;
  const std::string rights=std::string(work->provider)+"  ·  "+work->rightsIdentifier;

  if(mode==GalleryViewMode::Immersive){
    // Image-first, with only a restrained caption and source strip.
    const bool drawn=artwork(c,image,work,24,24,1232,698);
    if(!drawn)c.text(640,380,30,"作品画像を読み込み中",secondary,false,true);
    c.rect(24,722,1232,66,panel);
    const auto lines=wrap(title,38,1);
    if(!lines.empty())c.text(54,764,26,lines.front(),foreground);
    c.text(1228,765,16,uitext::fitText(rights,680,16,42,0).value,secondary,true);
    if(showClock&&!clock.empty())c.text(1218,54,20,clock,foreground,true);
    c.rect(1080,28,150,38,rgb(0x26343a));
    c.text(1155,54,15,"作品詳細",foreground,false,true);
    c.rect(858,740,150,44,rgb(0x26343a));c.rect(1020,740,196,44,rgb(0x26343a));
    c.text(933,769,19,"前の作品",foreground,false,true);c.text(1118,769,19,"次の作品",foreground,false,true);
  } else if(mode==GalleryViewMode::Curator){
    // Exhibition label paired with the artwork, with a dedicated copy column.
    const bool drawn=artwork(c,image,work,48,84,700,616);
    if(!drawn)c.text(398,388,27,"作品画像を読み込み中",secondary,false,true);
    c.text(800,112,18,"作品解説",accent);
    int curatorTitleY=165;for(const auto& line:wrap(title,25,3)){c.text(800,curatorTitleY,31,line,foreground);curatorTitleY+=39;}
    c.text(800,254,20,creator[0]?creator:"作者情報なし",secondary);
    c.text(800,287,18,work->creationDate[0]?work->creationDate:"制作年不詳",secondary);
    c.text(800,333,18,institution,secondary);
    c.rect(800,360,420,1,rgb(0x344148));
    const auto lines=wrap(description[0]?description:"提供元に日本語解説はありません",38,7);
    int y=400;for(const auto& line:lines){c.text(800,y,20,line,secondary);y+=31;}
    if(work->descriptionAi)c.text(800,680,16,"AI生成の解説",accent);
    else c.text(800,680,16,"提供元の作品情報",accent);
    c.text(48,744,16,uitext::fitText(rights,690,16,42,0).value,secondary);
    navigation(c,index,data?data->count:0,foreground,secondary);
  } else if(mode==GalleryViewMode::Historical){
    // Year and place take equal visual weight with the archival image.
    const bool drawn=artwork(c,image,work,48,84,820,566);
    if(!drawn)c.text(458,380,27,"資料画像を読み込み中",secondary,false,true);
    c.text(920,122,18,"制作・撮影年",accent);
    const auto year=work->creationDate[0]?uitext::fitText(work->creationDate,300,46,10,0).value:"不詳";
    c.text(920,206,46,year,foreground);
    c.rect(920,238,300,1,rgb(0x344148));
    c.text(920,290,18,"地域",accent);
    c.text(920,333,25,work->country[0]?work->country:"地域不詳",foreground);
    c.text(920,401,18,"所蔵・提供",accent);
    int institutionY=444;for(const auto& line:wrap(institution,18,3)){c.text(920,institutionY,19,line,secondary);institutionY+=26;}
    int historicalTitleY=696;for(const auto& line:wrap(title,28,2)){c.text(48,historicalTitleY,28,line,foreground);historicalTitleY+=34;}
    c.text(48,765,16,uitext::fitText(rights,690,16,42,0).value,secondary);
    navigation(c,index,data?data->count:0,foreground,secondary);
  } else {
    // Museum label: quiet border, generous image area, clear caption below.
    const bool drawn=artwork(c,image,work,64,94,1152,520);
    if(!drawn)c.text(640,350,30,"作品画像を読み込み中",secondary,false,true);
    const auto titleLines=wrap(title,34,1);
    if(!titleLines.empty())c.text(64,656,34,titleLines.front(),foreground);
    c.text(64,702,21,creator[0]?creator:"作者情報なし",secondary);
    c.text(64,736,18,uitext::fitText(institution,690,18,38,0).value,secondary);
    c.text(1210,763,16,uitext::fitText(rights,680,16,42,0).value,secondary,true);
    navigation(c,index,data?data->count:0,foreground,secondary);
  }
  if(mode!=GalleryViewMode::Immersive){
    c.rect(520,68,155,25,rgb(0x26343a));
    c.text(597,86,13,favoritesOnly?"全作品":"お気に入り",favoritesOnly?accent:secondary,false,true);
    c.rect(687,68,130,25,rgb(0x26343a));
    c.text(752,86,13,historyMode?"カタログ":"履歴",historyMode?accent:secondary,false,true);
    if(data&&data->exhibitionCount){c.rect(64,68,390,25,rgb(0x26343a));
      const std::string label=exhibition.empty()?"企画展を選ぶ":"企画展 · "+std::string(exhibition);
      c.text(259,86,13,uitext::fitText(label,360,15,30,0).value,accent,false,true);}
  }
  if(notificationVisible)c.rect(0,796,1280,4,accent);
}

}  // namespace pixovue::gallery
