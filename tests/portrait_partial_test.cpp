#define main pixovue_preview_original_main
#include "../tools/infra-preview.cpp"
#undef main
#include "FramebufferRegion.hpp"
#include "PortraitScenes.hpp"
#include "PortraitSettings.hpp"
#include "ObservatoryUpdate.hpp"
#include <array>
#include <cassert>
#include <cstring>

struct ClockCanvas final : Canvas {
  Preview image;
  std::vector<aa::Rgb> background;
  std::vector<home::Rect> cleared;
  int captures=0;
  explicit ClockCanvas(bool low,bool portrait):image(low,portrait){}
  int width()const override{return image.width();}
  int height()const override{return image.height();}
  void fill(Color c)override{image.fill(c);}
  void rect(int x,int y,int w,int h,Color c)override{cleared.push_back({x,y,w,h});image.rect(x,y,w,h,c);}
  void line(Point a,Point b,Color c,int w)override{image.line(a,b,c,w);}
  void circle(Point p,int r,Color c)override{image.circle(p,r,c);}
  void alphaRect(int x,int y,int w,int h,Color c,uint8_t a)override{image.alphaRect(x,y,w,h,c,a);}
  void text(int x,int y,int px,std::string_view s,Color c,bool right=false,bool center=false)override{image.text(x,y,px,s,c,right,center);}
  void clockBackdrop()override{++captures;background=image.pixels;}
};
size_t physicalIndex(int x,int y,DisplayOrientation orientation){
  int w=orientationWidth(orientation),h=orientationHeight(orientation),pw=1,ph=1;
  assert(nativeRegion(orientation,w,h,x,y,pw,ph));
  return size_t(w-x-pw)*h+y;
}
std::vector<uint8_t> encode(const std::vector<aa::Rgb>& logical,int bpp,DisplayOrientation o){
  std::vector<uint8_t> frame(size_t(800)*1280*bpp);
  const int width=orientationWidth(o),height=orientationHeight(o);
  for(int y=0;y<height;++y)for(int x=0;x<width;++x){
    const auto c=logical[size_t(y)*width+x]; const size_t i=physicalIndex(x,y,o)*bpp;
    if(bpp==3){frame[i]=c.r;frame[i+1]=c.g;frame[i+2]=c.b;}
    else {const uint16_t v=uint16_t((c.r*31+127)/255)<<11|uint16_t((c.g*63+127)/255)<<5|uint16_t((c.b*31+127)/255);frame[i]=v;frame[i+1]=v>>8;}
  }
  return frame;
}
void decode(Preview& canvas,const std::vector<uint8_t>& frame,int bpp,DisplayOrientation o){
  const int width=orientationWidth(o),height=orientationHeight(o);
  for(int y=0;y<height;++y)for(int x=0;x<width;++x){
    const auto i=physicalIndex(x,y,o)*bpp;
    if(bpp==3)canvas.pixels[size_t(y)*width+x]={frame[i],frame[i+1],frame[i+2]};
    else {const uint16_t v=frame[i]|uint16_t(frame[i+1])<<8;const int r=(v>>11)&31,g=(v>>5)&63,b=v&31;
      canvas.pixels[size_t(y)*width+x]={uint8_t((r*255+15)/31),uint8_t((g*255+31)/63),uint8_t((b*255+15)/31)};}
  }
}
void drawScene(ClockCanvas& c,const Data& data,bool portrait,bool night){
  if(portrait)portrait::classic(c,night?SceneId::Night:SceneId::Clock,data);
  else renderHome(c,night?SceneId::Night:SceneId::Clock,data);
}
void updateTime(ClockCanvas& c,const Data& data,bool portrait,bool night){
  if(portrait)portrait::drawClockTime(c,data,night);
  else if(night)drawNightTime(c,data,false);
  else drawHomeTime(c,data);
}
// Exercise every combination of the three independently changing areas.
// Only transfer the union, leaving the device status and alert strip intact.
void checkClockParts(DisplayOrientation orientation,int bpp) {
  using observatory::ClockKeys;
  const bool portrait=isPortrait(orientation);
  auto old=portrait_preview::classicData();
  old.theme=Theme::Dark;
  old.daylightKnown=true;old.daylight=false;
  const auto paint=[&](Preview& c,const Data& d){
    if(portrait)portrait::classic(c,SceneId::Clock,d,false,true);
    else renderHome(c,SceneId::Clock,d,true);
    StatusOverlayState status;
    status.home=true;status.wifiConnected=true;status.batteryPercent=79;
    drawStatusOverlay(c,status,c.width(),c.height());
    disaster_render::drawBanner(c,rgb(0xb64c40),"訓練　大雨警報",disaster_render::Reception::Receiving);
  };
  Preview start(bpp==2,portrait);
  paint(start,old);
  const auto initial=encode(start.pixels,bpp,orientation);
  for(unsigned mask=1;mask<8;++mask){
    auto d=old;
    ClockKeys next{};
    if(mask&1){
      d.date="12月21日　月曜日";
      d.time="00:00";
      d.minuteOfDay=0;
      next.time=1;
    }
    if(mask&2){
      d.weatherLocation=home::locationFreshness(d.nowEpoch,d.nowEpoch-4*3600);
      next.caption=1;
    }
    if(mask&4){
      d.nowEpoch=classic::nextHour(d.nowEpoch)+10*3600;
      d.weatherHours={};d.hours={};
      d.weatherHours[0]={"", -10,100,true,71,classic::nextHour(d.nowEpoch)};
      next.forecast=1;
    }
    Preview partial(bpp==2,portrait),full(bpp==2,portrait);
    partial.pixels=start.pixels;
    const auto box=observatory::clockPatch(partial,d,portrait,{},next);
    assert(box.w>0&&box.h>0&&box.y>=44&&box.y+box.h<=disaster_render::bannerTop(portrait));
    const auto physical=DisplayTransform(orientation).toPhysicalRect({box.x,box.y,box.w,box.h});
    assert((physical.x|physical.y|physical.w|physical.h)%4==0);
    const auto drawn=encode(partial.pixels,bpp,orientation);
    auto panel=initial;
    std::vector<uint8_t> transfer(size_t(box.w)*box.h*bpp);
    assert(captureFramebufferRegion(drawn.data(),partial.width(),partial.height(),bpp,
      box.x,box.y,box.w,box.h,transfer.data(),transfer.size(),orientation));
    assert(restoreFramebufferRegion(panel.data(),partial.width(),partial.height(),bpp,
      box.x,box.y,box.w,box.h,transfer.data(),transfer.size(),orientation));
    paint(full,d);
    assert(panel==drawn);
    assert(panel==encode(full.pixels,bpp,orientation));
  }
}

void checkSpaceUpdate(){
  for(bool low:{false,true})for(bool dark:{false,true}){
    spacehome::Model current{};
    current.primary.state=spacehome::ValueState::Current;
    std::strcpy(current.primary.value,"3.7");
    std::strcpy(current.primary.unit,"Kp");
    Preview partial(low),full(low);
    spacehome::render(partial,current,dark);
    const auto box=spacehome::bodyRegion;
    partial.rect(box.x,box.y,box.w,box.h,observatory::palette(dark).bg);
    const spacehome::Model missing{};
    spacehome::renderContent(partial,missing,dark,false);
    spacehome::render(full,missing,dark);
    assert(partial.pixels.size()==full.pixels.size());
    assert(!std::memcmp(partial.pixels.data(),full.pixels.data(),full.pixels.size()*sizeof(aa::Rgb)));
  }
}
int main(){
  checkSpaceUpdate();
  for(const auto orientation:kFixedOrientations)
    for(const int bpp:{2,3})checkClockParts(orientation,bpp);

  for(const auto orientation:kFixedOrientations)
  for(const int bpp:{2,3})for(const bool night:{false,true})for(const bool disconnected:{false,true}){
    const bool portraitDisplay=isPortrait(orientation);
    const auto box=night?(portraitDisplay?home::portraitNightTimeRect:home::landscapeNightTimeRect):
                         (portraitDisplay?home::portraitClockTimeRect:home::landscapeClockTimeRect);
    auto oldData=fixtureData();oldData.time="23:59";oldData.date="2026年12月31日";
    oldData.minuteOfDay=23*60+59;oldData.temperature=-14;oldData.nowEpoch=1798729140;
    if(disconnected){oldData.weatherValid=false;oldData.weatherLocation.expired=true;}
    ClockCanvas partial(bpp==2,portraitDisplay);
    drawScene(partial,oldData,portraitDisplay,night);
    assert(partial.captures==1&&!partial.background.empty());
    if(!night){
      const auto digits=portraitDisplay?home::portraitClockDigits:home::landscapeClockDigits;
      assert(std::any_of(partial.cleared.begin(),partial.cleared.end(),[&](const auto& r){
        return r.x==digits.x&&r.y==digits.y&&r.w==digits.w&&r.h==digits.h;
      }));
      const auto transfer=portraitDisplay?home::portraitClockTimeRect:home::landscapeClockTimeRect;
      assert(transfer.contains(digits.x,digits.y)&&transfer.contains(digits.x+digits.w-1,digits.y+digits.h-1));
    }
    std::array<Data,4> updates{oldData,oldData,oldData,oldData};
    if(night){updates[0].time="23:58";updates[0].minuteOfDay=23*60+58;updates[1]=updates[0];updates[1].time="23:59";updates[1].minuteOfDay=23*60+59;updates[2]=updates[1];updates[2].time="00:00";updates[2].date="2027年1月1日";updates[2].minuteOfDay=0;}
    else {
      updates[0].time="00:00";updates[0].date="2027年1月1日";updates[0].minuteOfDay=0;
      updates[1].time="01:23";updates[1].minuteOfDay=83;
      updates[2].time="01:24";updates[2].minuteOfDay=84;
      updates[3]=updates[2];updates[3].trusted=false;
    }
    int updateIndex=0;
    for(const auto& next:updates){
      const auto beforeTransfer=encode(partial.image.pixels,bpp,orientation);
      if(night){
        const auto background=encode(partial.background,bpp,orientation);
        std::vector<uint8_t> saved(size_t(box.w)*box.h*bpp);
        assert(captureFramebufferRegion(background.data(),orientationWidth(orientation),orientationHeight(orientation),
          bpp,box.x,box.y,box.w,box.h,saved.data(),saved.size(),orientation));
        auto restored=beforeTransfer;
        assert(restoreFramebufferRegion(restored.data(),orientationWidth(orientation),orientationHeight(orientation),
          bpp,box.x,box.y,box.w,box.h,saved.data(),saved.size(),orientation));
        decode(partial.image,restored,bpp,orientation);
      }
      const int captures=partial.captures;
      // The application invalidates the entire face when sync is lost.
      const bool fullUpdate=!night&&!observatory::clockSynced(next);
      if(fullUpdate)drawScene(partial,next,portraitDisplay,night);
      else updateTime(partial,next,portraitDisplay,night);
      if(!night)assert(partial.captures==captures);
      const auto rendered=encode(partial.image.pixels,bpp,orientation);
      std::vector<uint8_t> transfer(size_t(box.w)*box.h*bpp);
      assert(captureFramebufferRegion(rendered.data(),orientationWidth(orientation),orientationHeight(orientation),
        bpp,box.x,box.y,box.w,box.h,transfer.data(),transfer.size(),orientation));
      auto screen=fullUpdate?rendered:beforeTransfer;
      assert(restoreFramebufferRegion(screen.data(),orientationWidth(orientation),orientationHeight(orientation),
        bpp,box.x,box.y,box.w,box.h,transfer.data(),transfer.size(),orientation));
      ClockCanvas full(bpp==2,portraitDisplay);
      drawScene(full,next,portraitDisplay,night);
      const auto expected=encode(full.image.pixels,bpp,orientation);
      if(screen!=expected){
        size_t first=0;while(first<screen.size()&&screen[first]==expected[first])++first;
        std::cerr<<"clock patch mismatch orientation="<<int(orientation)<<" bpp="<<bpp
          <<" night="<<night<<" disconnected="<<disconnected<<" step="<<updateIndex
          <<" byte="<<first<<" actual="<<(first<screen.size()?int(screen[first]):-1)
          <<" expected="<<(first<expected.size()?int(expected[first]):-1)<<'\n';
      }
      assert(screen==expected);
      decode(partial.image,screen,bpp,orientation);
      ++updateIndex;
    }
  }

  for(const auto orientation:kFixedOrientations)
  for(const int bpp:{2,3}){
    const bool vertical=isPortrait(orientation);
    const int w=vertical?800:1280,h=vertical?1280:800;
    const auto check=[&](const auto& box,Preview& partial,const Preview& full,const auto& draw){
      const auto old=encode(partial.pixels,bpp,orientation);
      draw(partial);
      const auto rendered=encode(partial.pixels,bpp,orientation);
      auto screen=old;
      std::vector<uint8_t> region(size_t(box.w)*box.h*bpp);
      assert(captureFramebufferRegion(rendered.data(),w,h,bpp,box.x,box.y,box.w,box.h,region.data(),region.size(),orientation));
      assert(restoreFramebufferRegion(screen.data(),w,h,bpp,box.x,box.y,box.w,box.h,region.data(),region.size(),orientation));
      assert(screen==encode(full.pixels,bpp,orientation));
    };
    {
      Preview partial(bpp==2,vertical),full(bpp==2,vertical);
      const auto draw=vertical?portrait_settings::drawOtaInstall:observatory::drawOtaInstall;
      const auto box=vertical?portrait_settings::kOtaProgress:observatory::kOtaProgress;
      draw(partial,"2.0","ダウンロード中",8,true,true);
      draw(full,"2.0","検証中",100,false,true);
      check(box,partial,full,[&](Canvas& canvas){draw(canvas,"2.0","検証中",100,false,false);});
    }
    if(!vertical)continue;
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
