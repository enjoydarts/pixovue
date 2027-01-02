#pragma once
#include "HomeRender.hpp"
#include "ObservatoryStyle.hpp"
#include "SettingsStyle.hpp"

namespace pixovue {
struct DiagnosticInfo {
  int colorBits = 16;
  size_t framebufferBytes = 0, internalFree = 0, psramFree = 0, largest = 0, lastTransferBytes = 0;
  uint32_t frameMicros = 0, transferMicros = 0, frameCount = 0;
  float fps = 0;
  const char* mode = "Auto";
  const char* version = "unknown";
  bool dithering = true;
  const char* orientation = "未測定";
};
inline constexpr int kPortraitTravel=636;
inline constexpr Color kBg=rgb(0x0b1112),kPanel=rgb(0x111a1a),kRule=rgb(0x344540);
inline constexpr home::Rect portraitBenchmarkRegion(bool statistics){
  return {48,statistics?332:944,704,statistics?732:120};
}
inline constexpr home::Rect landscapeDiagnosticStatsRegion() { return {48,260,1184,118}; }

inline void portraitBenchmark(Canvas& c,int position){
  const auto r=portraitBenchmarkRegion(false);
  c.rect(r.x,r.y,r.w,r.h,kPanel);
  c.circle({r.x+34+position,r.y+r.h/2},30,observatory::palette(true).accent);
}

inline void diagnosticTiming(Canvas& c,const DiagnosticInfo& info,home::Rect area,int first,int stride) {
  c.rect(area.x,area.y,area.w,area.h,kBg);
  const bool measured=info.frameCount>0;
  const auto stat=[&](int y,std::string_view name,uint32_t micros){
    settings_style::row(c,y,name,measured?std::to_string(micros)+" us":"未測定",
        area.x,area.x+area.w,settings_style::muted);
  };
  stat(first,"描画時間",info.frameMicros);
  stat(first+stride,"転送時間",info.transferMicros);
}

inline std::string diagnosticRate(const DiagnosticInfo& info) {
  return info.frameCount>0?std::to_string(info.lastTransferBytes)+" B    "+
      number(info.fps,1)+" FPS  /  "+std::to_string(info.frameCount)+" frames":"転送量・FPS 未測定";
}

inline void portraitStats(Canvas& c,const DiagnosticInfo& info){
  diagnosticTiming(c,info,{48,332,704,151},368,87);
  c.rect(48,767,704,37,kBg);
  home::label(c,48,793,704,diagnosticRate(info),20,settings_style::muted);
}

inline void landscapeDiagnosticStats(Canvas& c,const DiagnosticInfo& info) {
  diagnosticTiming(c,info,landscapeDiagnosticStatsRegion(),293,56);
  c.rect(954,483,278,31,kBg);
  home::label(c,954,507,278,diagnosticRate(info),18,settings_style::muted);
}

inline void landscapeBenchmark(Canvas& c,int position,int left=40,int right=1240) {
  c.rect(left,520,right-left,112,kPanel);
  c.circle({75+position,575},32,settings_style::accent);
}

inline void diagnosticHeader(Canvas& c,int page) {
  constexpr const char* titles[]={"色と階調","文字と図形","システム"};
  settings_style::sectionHeader(c,"描画診断",titles[page]);
  c.text(c.width()-48,103,23,std::to_string(page+1)+" / 3",settings_style::muted,true);
  c.rect(48,c.height()-94,c.width()-96,1,kRule);
  c.text(48,c.height()-47,24,"タップで次へ　・　長押しで終了",settings_style::muted);
}

inline void diagnosticColor(Canvas& c,const DiagnosticInfo& info,bool portrait) {
  constexpr Color swatches[]={rgb(0xdc4848),rgb(0x4cb272),rgb(0x4e82cc),rgb(0xebe2cc),rgb(0x161d1d),rgb(0x8c9796)};
  const int width=c.width()-96, top=175, samples=portrait?294:218, steps=portrait?160:110;
  for(int i=0;i<6;++i){
    const int x=48+width*i/6;
    c.rect(x,top,48+width*(i+1)/6-x,samples,swatches[i]);
  }
  for(int i=0;i<32;++i){
    const int x=48+width*i/32;
    const auto gray=uint8_t((255*i+15)/31);
    c.rect(x,top+samples+23,48+width*(i+1)/32-x,steps,{gray,gray,gray});
  }
  const int y=top+samples+steps+66;
  c.text(48,y,25,"階調・色差　・　"+std::string(info.colorBits==24?"RGB888":"RGB565"),settings_style::muted);
  const int columns=portrait?2:6,gap=10,w=(width-(columns-1)*gap)/columns;
  const int groupHeight=portrait?111:91;
  constexpr const char* labels[]={"RGB565・8px帯","OKLab","ディザー OFF","Bayer 4×4","Bayer 8×8","Blue-noise-like"};
  for(int i=0;i<6;++i){
    GradientOptions o;
    o.horizontal=true;
    o.legacy=i==0;
    o.simulate565=i!=1;
    o.interpolation=int(quality::Interpolation::OKLab);
    if(i>=2)o.dither=i==2?int(quality::Dither::Off):i==3?int(quality::Dither::Bayer4):
            i==4?int(quality::Dither::Bayer8):int(quality::Dither::BlueNoiseLike8);
    const int x=48+(i%columns)*(w+gap),row=y+42+(i/columns)*groupHeight;
    home::label(c,x,row,w,labels[i],20,settings_style::ink);
    c.gradientRect(x,row+14,w,portrait?58:55,{{0,colorF(rgb(0x05070c))},{1,colorF(rgb(i<2?0xffffff:0x2c4559))}},o);
  }
}

inline void diagnosticGlyphs(Canvas& c,bool portrait) {
  using namespace settings_style;
  const int right=c.width()-48;
  c.text(48,202,48,"Aa  0123456789  日本語",ink);
  c.text(48,274,28,"Aa  0123456789  日本語",ink);
  c.text(48,332,18,"Aa  0123456789  日本語",ink);
  for(int i=0;i<6;++i)c.line({48,portrait?415+i*24:370+i*20},{right,portrait?415+i*24:370+i*20},accent,i+1);
  const int x=c.width()/2,y=portrait?692:590;
  c.circle({x,y},82,secondary);
  c.circle({x,y},80,kBg);
  c.line({x-54,y+44},{x+50,y-49},muted,3);
  const int sampleX=portrait?48:right-215,sampleY=portrait?830:507;
  GradientOptions radial;radial.radial=true;
  radial.interpolation=int(quality::Interpolation::OKLab);
  c.gradientRect(48,portrait?959:507,portrait?704:208,portrait?147:159,
      {{0,colorF(rgb(0xffd3a4))},{.5f,colorF(rgb(0x9c95ca))},{1,colorF(rgb(0x142d46))}},radial);
  for(int dy=0;dy<56;++dy)
    for(int dx=0;dx<112;++dx)c.rect(sampleX+dx,sampleY+dy,1,1,((dx+dy)&1)?ink:kBg);
  c.alphaRect(sampleX+(portrait?327:100),sampleY+39,100,72,secondary,170);
  c.alphaRect(sampleX+(portrait?387:134),sampleY+62,80,60,rgb(0xf99b80),130);
}

inline void diagnosticSystem(Canvas& c,const DiagnosticInfo& info,bool portrait) {
  using namespace settings_style;
  const auto memory=[](size_t bytes){return bytes?std::to_string(bytes)+" B":std::string("未測定");};
  const auto display=[&](int y,std::string_view name,std::string_view value){
    settings_style::row(c,y,name,value,48,c.width()-48,settings_style::muted);
  };
  const std::string_view orientation=info.orientation?info.orientation:"未測定";
  const std::string screen=std::to_string(c.width())+" × "+std::to_string(c.height())+" ・ "+std::string(orientation);
  display(portrait?194:181,"LCD出力",std::to_string(info.colorBits)+" bit");
  display(portrait?281:237,"回転・解像度",screen);
  display(portrait?542:405,"空きメモリ",info.internalFree||info.psramFree?
      memory(info.internalFree)+" / "+memory(info.psramFree):"未測定");
  display(portrait?629:461,"WDT / 再起動","未測定");
  const char* dither=info.dithering?(info.colorBits==16?"ON":"RGB888・不要"):"OFF";
  const std::string frameDetails="フレームバッファ "+memory(info.framebufferBytes)+"    PSRAM最大連続 "+memory(info.largest);
  const std::string drawDetails=std::string("描画設定 ")+info.mode+"    ディザー "+dither;
  if(portrait) {
    portraitStats(c,info);
    home::label(c,48,709,704,frameDetails,20,muted);
    home::label(c,48,751,704,drawDetails,20,muted);
    c.text(48,888,26,std::string("アプリ版 ")+(info.version?info.version:"未確認"),accent);
    portraitBenchmark(c,0);
  } else {
    landscapeDiagnosticStats(c,info);
    home::label(c,48,507,465,frameDetails,18,muted);
    home::label(c,525,507,420,drawDetails,18,muted);
    c.text(48,686,24,std::string("アプリ版 ")+(info.version?info.version:"未確認"),accent);
    landscapeBenchmark(c,0);
  }
  c.text(portrait?48:668,portrait?1144:686,24,"30 fps目標の部分更新ベンチマーク",muted);
}

inline void renderDiagnostic(Canvas& c,int page,int width,int height,const DiagnosticInfo& info) {
  const bool portrait=width<height;
  diagnosticHeader(c,page);
  if(page==0)diagnosticColor(c,info,portrait);
  else if(page==1)diagnosticGlyphs(c,portrait);
  else diagnosticSystem(c,info,portrait);
}
}  // namespace pixovue
