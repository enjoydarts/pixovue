#pragma once
#include "HomeRender.hpp"
#include "ObservatoryStyle.hpp"

namespace pixovue {
struct DiagnosticInfo {
  int colorBits = 16;
  size_t framebufferBytes = 0, internalFree = 0, psramFree = 0, largest = 0, lastTransferBytes = 0;
  uint32_t frameMicros = 0, transferMicros = 0, frameCount = 0;
  float fps = 0;
  const char* mode = "Auto";
  const char* version = "unknown";
  bool dithering = true;
};
inline constexpr int kPortraitTravel=636;
inline constexpr Color kBg=rgb(0x0b1112),kPanel=rgb(0x111a1a),kRule=rgb(0x344540);
inline constexpr home::Rect portraitBenchmarkRegion(bool statistics){
  return {48,statistics?595:944,704,statistics?469:120};
}
inline void portraitBenchmark(Canvas& c,int position){
  const auto r=portraitBenchmarkRegion(false);
  c.rect(r.x,r.y,r.w,r.h,kPanel);
  c.circle({r.x+34+position,r.y+r.h/2},30,observatory::palette(true).accent);
}
inline void portraitStats(Canvas& c,const DiagnosticInfo& info){
  c.rect(48,595,704,240,kPanel);
  c.text(48,640,30,"描画 "+std::to_string(info.frameMicros)+" us",home::ink);
  c.text(48,693,30,"転送 "+std::to_string(info.transferMicros)+" us",home::ink);
  c.text(48,746,30,"更新 "+std::to_string(info.lastTransferBytes)+" B",home::ink);
  c.text(48,799,30,"FPS "+number(info.fps,1)+" / frames "+std::to_string(info.frameCount),home::normal);
}
inline void portraitDiagnostic(Canvas& c,int page,const DiagnosticInfo& info){
  const auto ink=home::ink, accent=home::normal;
  c.fill(kBg);
  c.text(48,85,39,"描画品質診断",ink);
  c.rect(48,122,704,1,kRule);
  c.text(752,85,28,std::to_string(page+1)+" / 3",accent,true);
  c.text(48,1204,24,"タップで次へ　長押しで閉じる",home::muted);
  if(page==0){
    const char* labels[]={"RGB565・8px帯","OKLab","OFF","Bayer 4×4","Bayer 8×8","Blue-noise-like"};
    for(int i=0;i<6;++i){
      GradientOptions option;
      option.horizontal=true;option.legacy=i==0;option.simulate565=i!=1;
      option.interpolation=int(quality::Interpolation::OKLab);
      if(i>=2)option.dither=i==2?int(quality::Dither::Off):i==3?int(quality::Dither::Bayer4):
                          i==4?int(quality::Dither::Bayer8):int(quality::Dither::BlueNoiseLike8);
      const int y=176+i*161;
      c.text(48,y,28,labels[i],ink);
      c.gradientRect(48,y+18,704,88,{{0,colorF(rgb(0x05070c))},{1,colorF(rgb(i<2?0xffffff:0x2c4559))}},option);
    }
  }else if(page==1){
    GradientOptions radial;radial.radial=true;
    c.gradientRect(48,153,704,314,{{0,colorF(rgb(0xffd3a4))},{1,colorF(rgb(0x142d46))}},radial);
    c.text(48,550,46,"日本語　時刻と天気",ink);
    c.text(48,738,162,"07:24",ink);
    c.text(48,832,45,"-14.5°  156.42",accent);
    c.circle({143,998},90,accent);
    c.circle({270,998},66,rgb(0xf5ce84));
    c.line({42,1112},{364,914},ink,5);
    for(int y=0;y<80;++y)for(int x=0;x<160;++x)c.rect(420+x,910+y,1,1,((x+y)&1)?ink:rgb(0x101418));
    c.alphaRect(440,1020,188,86,accent,170);
    c.alphaRect(524,1056,194,80,rgb(0xf99b80),130);
  }else{
    const std::string rows[]={"解像度　800 × 1280","描画・LCD出力　"+std::to_string(info.colorBits)+"bit",
      "フレームバッファ　"+std::to_string(info.framebufferBytes)+" B",
      "空き内部RAM　"+std::to_string(info.internalFree)+" B","空きPSRAM　"+std::to_string(info.psramFree)+" B",
      "PSRAM最大連続　"+std::to_string(info.largest)+" B",std::string("モード　")+info.mode,
      std::string("背景ディザー　")+(info.dithering?(info.colorBits==16?"ON":"RGB888・不要"):"OFF")};
    for(int i=0;i<8;++i)c.text(48,163+56*i,29,rows[i],ink);
    portraitStats(c,info);
    c.text(48,888,26,std::string("アプリ版　")+(info.version?info.version:"unknown"),accent);
    portraitBenchmark(c,0);
    c.text(48,1140,24,"30fps目標の部分更新ベンチマーク",home::muted);
  }
}
inline void renderDiagnostic(Canvas& c, int page, int width, int height, const DiagnosticInfo& info) {
  if(width<height)return portraitDiagnostic(c,page,info);
  const auto black = kBg, white = observatory::palette(true).ink, muted = observatory::palette(true).muted,
             accent = observatory::palette(true).accent;
  c.fill(black);
  c.rect(32,25,5,34,accent);
  c.text(56, 58, 36, "描画品質診断", white);
  c.text(312, 56, 24, std::to_string(page + 1) + " / 3", accent);
  c.text(width - 40, 58, 23, "タップで次へ　長押しで閉じる", muted, true);
  auto band = [&](int x, int y, int w, int h, Color a, Color b, GradientOptions o) {
    c.gradientRect(x, y, w, h, {{0, colorF(a)}, {1, colorF(b)}}, o);
  };
  if (page == 0) {
    const int w = (width - 104) / 2;
    c.text(40, 107, 26, "従来 RGB565・8px帯", white);
    c.text(64 + w, 107, 26, "高精度 OKLab", white);
    GradientOptions base;
    base.legacy = true;
    base.simulate565 = true;
    base.horizontal = true;
    GradientOptions enhanced;
    enhanced.horizontal = true;
    enhanced.interpolation = int(quality::Interpolation::OKLab);
    band(40, 122, w, 105, rgb(0x000000), rgb(0xffffff), base);
    band(64 + w, 122, w, 105, rgb(0x000000), rgb(0xffffff), enhanced);
    c.text(40, 261, 26, "暗色グラデーション", white);
    band(40, 276, w, 90, rgb(0x05070c), rgb(0x253c52), base);
    band(64 + w, 276, w, 90, rgb(0x05070c), rgb(0x253c52), enhanced);
    const int columns = (width - 100) / 3;
    for (int i = 0; i < 3; ++i)
      band(40 + i * (columns + 10), 382, columns, 70, rgb(0),
           rgb(i == 0   ? 0xff0000
               : i == 1 ? 0x00ff00
                        : 0x0000ff),
           enhanced);
    c.text(40, 494, 28, "RGB565最終変換・ディザリング比較", white);
    const int dw = (width - 112) / 4;
    const char* names[] = {"OFF", "Bayer 4×4", "Bayer 8×8", "Blue-noise-like"};
    for (int i = 0; i < 4; ++i) {
      GradientOptions o;
      o.simulate565 = true;
      o.horizontal = true;
      o.interpolation = int(quality::Interpolation::OKLab);
      o.dither = i == 0   ? int(quality::Dither::Off)
                 : i == 1 ? int(quality::Dither::Bayer4)
                 : i == 2 ? int(quality::Dither::Bayer8)
                          : int(quality::Dither::BlueNoiseLike8);
      int x = 40 + i * (dw + 10);
      c.text(x, 536, 24, names[i], white);
      band(x, 548, dw, 94, rgb(0x05070c), rgb(0x2c4559), o);
    }
    c.text(40, height - 40, 25, "固定ディザー・背景のみ　出力 " + std::to_string(info.colorBits) + "bit",
           muted);
    return;
  }
  if (page == 1) {
    GradientOptions radial;
    radial.radial = true;
    radial.interpolation = int(quality::Interpolation::OKLab);
    c.gradientRect(40, 95, 400, 250,
                   {{0, colorF(rgb(0xffd3a4))}, {.5f, colorF(rgb(0x9c95ca))}, {1, colorF(rgb(0x142d46))}},
                   radial);
    c.text(465, 130, 28, "日本語　情報と時間", white);
    c.text(465, 183, 40, "日本語　情報と時間", white);
    c.text(465, 253, 62, "時刻と天気", white);
    c.circle({140, 480}, 90, accent);
    c.circle({270, 480}, 66, rgb(0xf5ce84));
    c.line({45, 620}, {430, 400}, white, 5);
    c.line({130, 620}, {440, 530}, rgb(0xf99b80), 11);
    c.text(475, 490, 140, "07:24", white);
    c.text(475, 555, 42, "-14.5°  156.42", accent);
    for (int y = 0; y < 80; ++y)
      for (int x = 0; x < 160; ++x) c.rect(480 + x, 580 + y, 1, 1, ((x + y) & 1) ? white : black);
    c.alphaRect(740, 580, 200, 86, rgb(0x73e2bf), 170);
    c.alphaRect(815, 610, 200, 72, rgb(0xf99b80), 130);
    c.text(40, height - 38, 24, "Radial / グリフ / 曲線・斜線 / 1px / Alpha", muted);
    return;
  }
  c.text(40, 115, 31, "実測レンダリング・メモリ", white);
  c.text(40, 170, 30, "解像度　" + std::to_string(width) + " × " + std::to_string(height), white);
  c.text(40, 218, 30, "描画・LCD出力　" + std::to_string(info.colorBits) + "bit", white);
  c.text(40, 266, 30, "フレームバッファ　" + std::to_string(info.framebufferBytes) + " B", white);
  c.text(40, 314, 30, "空き内部RAM　" + std::to_string(info.internalFree) + " B", white);
  c.text(40, 362, 30, "空きPSRAM　" + std::to_string(info.psramFree) + " B", white);
  c.text(40, 410, 30, "PSRAM最大連続　" + std::to_string(info.largest) + " B", white);
  c.text(660, 170, 30, std::string("モード  ") + info.mode, accent);
  c.text(660, 218, 30,
         std::string("背景ディザー ") +
             (info.dithering ? (info.colorBits == 16 ? "ON" : "RGB888・不要") : "OFF"),
         white);
  c.text(660, 266, 30, "描画 " + std::to_string(info.frameMicros) + " us", white);
  c.text(660, 314, 30, "転送 " + std::to_string(info.transferMicros) + " us", white);
  c.text(660, 362, 30, "更新 " + std::to_string(info.lastTransferBytes) + " B", white);
  c.text(660, 410, 30, "FPS " + number(info.fps, 1) + " / frames " + std::to_string(info.frameCount), accent);
  c.text(40, 458, 24, std::string("アプリ版 ") + (info.version ? info.version : "unknown"), accent);
  c.rect(40, 500, width - 80, 150, kPanel);
  c.text(40, height - 38, 24, "30fps目標の部分更新ベンチマーク", muted);
}
}  // namespace pixovue
