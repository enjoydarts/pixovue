#define main pixovue_preview_original_main
#include "../tools/infra-preview.cpp"
#undef main
#include "FramebufferRegion.hpp"
#include "PortraitScenes.hpp"
#include <array>
#include <cassert>
#include <cstring>

struct ClockCanvas final : Canvas {
  Preview image;
  std::vector<aa::Rgb> background;
  explicit ClockCanvas(bool low):image(low,true){}
  int width()const override{return 800;}
  int height()const override{return 1280;}
  void fill(Color c)override{image.fill(c);}
  void rect(int x,int y,int w,int h,Color c)override{image.rect(x,y,w,h,c);}
  void line(Point a,Point b,Color c,int w)override{image.line(a,b,c,w);}
  void circle(Point p,int r,Color c)override{image.circle(p,r,c);}
  void alphaRect(int x,int y,int w,int h,Color c,uint8_t a)override{image.alphaRect(x,y,w,h,c,a);}
  void text(int x,int y,int px,std::string_view s,Color c,bool right=false,bool center=false)override{image.text(x,y,px,s,c,right,center);}
  void clockBackdrop()override{background=image.pixels;}
};
size_t physicalIndex(int x,int y,DisplayOrientation orientation){
  int w=800,h=1280,pw=1,ph=1;
  assert(nativeRegion(orientation,w,h,x,y,pw,ph));
  return size_t(w-x-pw)*h+y;
}
std::vector<uint8_t> encode(const std::vector<aa::Rgb>& logical,int bpp,DisplayOrientation o){
  std::vector<uint8_t> frame(size_t(800)*1280*bpp);
  for(int y=0;y<1280;++y)for(int x=0;x<800;++x){
    const auto c=logical[size_t(y)*800+x]; const size_t i=physicalIndex(x,y,o)*bpp;
    if(bpp==3){frame[i]=c.r;frame[i+1]=c.g;frame[i+2]=c.b;}
    else {const uint16_t v=uint16_t((c.r*31+127)/255)<<11|uint16_t((c.g*63+127)/255)<<5|uint16_t((c.b*31+127)/255);frame[i]=v;frame[i+1]=v>>8;}
  }
  return frame;
}
void decode(Preview& canvas,const std::vector<uint8_t>& frame,int bpp,DisplayOrientation o){
  for(int y=0;y<1280;++y)for(int x=0;x<800;++x){
    const auto i=physicalIndex(x,y,o)*bpp;
    if(bpp==3)canvas.pixels[size_t(y)*800+x]={frame[i],frame[i+1],frame[i+2]};
    else {const uint16_t v=frame[i]|uint16_t(frame[i+1])<<8;const int r=(v>>11)&31,g=(v>>5)&63,b=v&31;
      canvas.pixels[size_t(y)*800+x]={uint8_t((r*255+15)/31),uint8_t((g*255+31)/63),uint8_t((b*255+15)/31)};}
  }
}
int main(){

  for(const auto orientation:{DisplayOrientation::Portrait90,DisplayOrientation::Portrait270})
  for(const int bpp:{2,3})for(const bool night:{false,true})for(const bool disconnected:{false,true}){
    const auto box=night?home::portraitNightTimeRect:home::portraitClockTimeRect;
    auto oldData=fixtureData();oldData.time="23:59";oldData.temperature=-14;
    if(disconnected){oldData.weatherValid=false;oldData.weatherLocation.expired=true;}
    auto next=oldData;next.time="00:00";
    ClockCanvas old(bpp==2),full(bpp==2);
    portrait::clock(old,oldData,night);
    assert(!old.background.empty());
    auto frame=encode(old.image.pixels,bpp,orientation);
    const auto before=encode(old.background,bpp,orientation);
    std::vector<uint8_t> saved(size_t(box.w)*box.h*bpp);
    assert(captureFramebufferRegion(before.data(),800,1280,bpp,box.x,box.y,box.w,box.h,saved.data(),saved.size(),orientation));
    assert(restoreFramebufferRegion(frame.data(),800,1280,bpp,box.x,box.y,box.w,box.h,saved.data(),saved.size(),orientation));
    decode(old.image,frame,bpp,orientation);
    portrait::drawClockTime(old,next,night);
    portrait::clock(full,next,night);
    assert(encode(old.image.pixels,bpp,orientation)==encode(full.image.pixels,bpp,orientation));
  }

  for(const auto orientation:{DisplayOrientation::Portrait90,DisplayOrientation::Portrait270})
  for(const int bpp:{2,3}){
    const auto check=[&](const auto& box,Preview& partial,const Preview& full,const auto& draw){
      const auto old=encode(partial.pixels,bpp,orientation);
      draw(partial);
      const auto rendered=encode(partial.pixels,bpp,orientation);
      auto screen=old;
      std::vector<uint8_t> region(size_t(box.w)*box.h*bpp);
      assert(captureFramebufferRegion(rendered.data(),800,1280,bpp,box.x,box.y,box.w,box.h,region.data(),region.size(),orientation));
      assert(restoreFramebufferRegion(screen.data(),800,1280,bpp,box.x,box.y,box.w,box.h,region.data(),region.size(),orientation));
      assert(screen==encode(full.pixels,bpp,orientation));
    };
    {
      Preview partial(bpp==2,true),full(bpp==2,true);
      portrait_settings::drawOtaInstall(partial,"2.0","ダウンロード中",8,true,true);
      portrait_settings::drawOtaInstall(full,"2.0","検証中",100,false,true);
      check(portrait_settings::kOtaProgress,partial,full,[](Canvas& canvas){
        portrait_settings::drawOtaInstall(canvas,"2.0","検証中",100,false,false);
      });
    }
    for(bool stats:{false,true}){
      Preview partial(bpp==2,true),full(bpp==2,true);
      DiagnosticInfo info;
      renderDiagnostic(partial,2,800,1280,info);
      portraitBenchmark(partial,kPortraitTravel-4);
      if(stats){info.fps=29.9;info.frameCount=100;}
      renderDiagnostic(full,2,800,1280,info);
      portraitBenchmark(full,4);
      check(portraitBenchmarkRegion(stats),partial,full,[&](Canvas& canvas){
        portraitBenchmark(canvas,4);
        if(stats)portraitStats(canvas,info);
      });
    }
    for(bool settings:{false,true}){
      Preview partial(bpp==2,true),full(bpp==2,true);
      StatusOverlayState prior;
      prior.settingsHeader=settings;prior.home=!settings;
      prior.showTime=true;prior.time="23:59";prior.wifiConnected=true;prior.batteryPercent=99;
      auto fresh=prior;
      fresh.time="00:00";fresh.lte=true;fresh.wifiConnected=false;
      fresh.cellularSignalVisible=true;fresh.cellularSignalBars=3;fresh.batteryPercent=8;
      const auto r=statusOverlayRect(800,1280,!settings,settings);
      const auto base=[&](Canvas& c){
        if(settings)portrait_settings::header(c,1);
        else portrait::weather(c,fixtureData());
      };
      base(partial);base(full);
      const auto saved=encode(partial.pixels,bpp,orientation);
      std::vector<uint8_t> cache(size_t(r.w)*r.h*bpp);
      assert(captureFramebufferRegion(saved.data(),800,1280,bpp,r.x,r.y,r.w,r.h,cache.data(),cache.size(),orientation));
      drawStatusOverlay(partial,prior,800,1280);
      drawStatusOverlay(full,fresh,800,1280);
      check(r,partial,full,[&](Preview& c){
        auto framebuffer=encode(c.pixels,bpp,orientation);
        assert(restoreFramebufferRegion(framebuffer.data(),800,1280,bpp,r.x,r.y,r.w,r.h,cache.data(),cache.size(),orientation));
        decode(c,framebuffer,bpp,orientation);
        drawStatusOverlay(c,fresh,800,1280);
      });

      // Exercise repeated partial status redraws with operator labels that
      // enter and leave the fixed carrier row. Each result must equal a clean
      // full overlay draw over the same scene pixels, with no stale glyphs.
      auto longCarrier = fresh;
      longCarrier.cellularCarrier = "Long mobile network operator";
      longCarrier.cellularSignalVisible = true;
      longCarrier.cellularSignalBars = 3;
      auto shortCarrier = longCarrier;
      shortCarrier.cellularCarrier = "au";
      auto hiddenCarrier = shortCarrier;
      hiddenCarrier.cellularSignalVisible = false;
      hiddenCarrier.cellularSignalBars = -1;
      hiddenCarrier.lte = false;
      hiddenCarrier.dataWarning = false;
      hiddenCarrier.limited = false;
      auto lteReappears = hiddenCarrier;
      lteReappears.lte = true;
      lteReappears.cellularSignalVisible = true;
      lteReappears.cellularSignalBars = 2;
      lteReappears.cellularCarrier.clear();

      Preview statusSequence(bpp==2,true);
      base(statusSequence);
      const auto scenePixels = statusSequence.pixels;
      const auto sceneFrame = encode(scenePixels,bpp,orientation);
      std::vector<uint8_t> statusCache(size_t(r.w)*r.h*bpp);
      assert(captureFramebufferRegion(sceneFrame.data(),800,1280,bpp,r.x,r.y,r.w,r.h,
                                      statusCache.data(),statusCache.size(),orientation));
      const std::array<StatusOverlayState,4> transitions{{longCarrier,shortCarrier,hiddenCarrier,lteReappears}};
      bool firstStatus = true;
      for(const auto& state:transitions){
        if(!firstStatus){
          auto framebuffer=encode(statusSequence.pixels,bpp,orientation);
          assert(restoreFramebufferRegion(framebuffer.data(),800,1280,bpp,r.x,r.y,r.w,r.h,
                                          statusCache.data(),statusCache.size(),orientation));
          decode(statusSequence,framebuffer,bpp,orientation);
        }
        drawStatusOverlay(statusSequence,state,800,1280);
        Preview cleanStatus(bpp==2,true);
        base(cleanStatus);
        drawStatusOverlay(cleanStatus,state,800,1280);
        assert(encode(statusSequence.pixels,bpp,orientation)==encode(cleanStatus.pixels,bpp,orientation));
        firstStatus=false;
      }
    }
  }
}
