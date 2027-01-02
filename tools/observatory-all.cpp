// Compile both revisions against the same upstream fixtures. The review only
// calls Canvas paths and contains no device, radio or storage initialization.
#define PIXOVUE_ALL_SCREENS 1
#include "observatory-preview.cpp"
#include <set>
#include "WifiSettings.hpp"
#ifdef PIXOVUE_OBSERVATORY_AFTER
#include "ObservatoryUpdate.hpp"
#endif
#if !defined(PIXOVUE_REVIEW_CORE)
#include "observatory-settings-preview.hpp"
#include "observatory-monitor-preview.hpp"
#include "observatory-service-preview.hpp"
#endif

namespace demo {
namespace pd=disaster_render::portrait;
using namespace disaster_render;
constexpr bool portraitDisplay(){return false;}
inline void warnings(Canvas& c,const ambient::WeatherAlerts& a,bool fresh,int page,std::string (*stamp)(time_t)) {
  if(c.width()==800)return pd::warnings(c,a,fresh,page,stamp);
  renderWeatherAlert(c,800,a,fresh,page,stamp);
}
inline void eewDetail(Canvas& c,const EewNotice& e,bool live,bool major,const std::string& stamp,bool gap){
  if(c.width()==800)return pd::eewDetail(c,e,live,major,stamp,gap);
  renderEewDetail(c,800,e,live,major,stamp,gap);
}
template<class... Args> void quake(Canvas& c,Args&&... args){
  if(c.width()==800)return pd::quake(c,args...);
  renderQuakeMap(c,args...);
}
template<class... Args> void tsunami(Canvas& c,Args&&... args){
  if(c.width()==800)return pd::tsunami(c,args...);
  renderTsunamiMap(c,args...);
}
template<class Stamp>
void historyList(Canvas& c,const history::Page* shownHistoryPage_,Stamp historyTime,unsigned historyOffset_,
    bool historyCursorIndex_,bool historyNew_,int historyDays_,bool historyLocal_,int historyMinimum_,
    bool historyBusy_,bool historyFailed_){
  if(c.width()==800)return pd::historyList(c,shownHistoryPage_,historyTime,historyOffset_,historyCursorIndex_,
      historyNew_,historyDays_,historyLocal_,historyMinimum_,historyBusy_,historyFailed_);
  constexpr int tab=2;
#include "drawHistoryList.inc"
}
template<class Stamp>
void tsunamiHistory(Canvas& c,const history::TsunamiPage* shownTsunamiHistory_,Stamp historyTime,
   unsigned tsunamiHistoryOffset_,bool historyBusy_,bool historyFailed_){
  if(c.width()==800)return pd::tsunamiHistory(c,shownTsunamiHistory_,historyTime,tsunamiHistoryOffset_,historyBusy_,historyFailed_);
  constexpr int tab=3;
#include "drawTsunamiHistory.inc"
}
void tsunamiAreas(Canvas& c,const ambient::Tsunami* rows,size_t n,unsigned tsunamiAreaOffset_,BulletinCoverage tsunamiCoverage_){
  if(c.width()==800)return pd::tsunamiAreas(c,rows,n,tsunamiAreaOffset_,tsunamiCoverage_);
  struct Ledger{const ambient::Tsunami* areas;size_t areaCount;} entry{rows,n};
  auto* displayedLiveTsunami_=&entry;
  constexpr int tab=3;
#include "drawTsunamiAreas.inc"
}
void weatherArea(Canvas& c,const ambient::WeatherAlerts& displayedAlerts_,bool disasterFresh_,const char* area,
    const disaster_map::Viewport& view,const disaster_map::GeoPoint* place,uint32_t region,int level) {
  if(c.width()==800)return pd::weatherArea(c,displayedAlerts_,disasterFresh_,area,view,place,region,level);
  struct Area{const char* areaName;const char* weatherCode;} displayedRegion_{area,"0"};
  const auto mapRepresentative=[&](disaster_map::GeoPoint& dest){if(place)dest=*place;return place!=nullptr;};
  constexpr int tab=0;
#include "drawWeatherMap.inc"
}
template<class Stamp>
void typhoon(Canvas& c,const ambient::TyphoonStorm* selected,Stamp historyTime,bool typhoonMap_){
  if(c.width()==800)return pd::typhoon(c,selected,historyTime,typhoonMap_);
  const auto drawTyphoonMap=[&](Canvas& screen,const ambient::TyphoonStorm& s){renderTyphoonMap(screen,s,historyTime);};
  const int disasterPage_=0;
  const bool fresh=true;
  struct Storms{const ambient::TyphoonStorm* storms;size_t count;bool complete;size_t activeCount;} list{selected,1,true,1};
  const auto* data=&list;
#ifdef PIXOVUE_OBSERVATORY_AFTER
  const auto ink=rgb(0xf1f0e9),sub=rgb(0xbcc7c1),accent=rgb(0xe8c18d);
#else
  const auto ink=home::ink,sub=home::muted,accent=home::caution;
#endif
  if(!typhoonMap_)home::sectionTitle(c,"気象庁　台風情報");
#include "typhoon.inc"
  c.text(70,710,22,"補助表示　気象庁の公式情報を確認してください",sub);
  disaster_render::navigation(c,1);
}
}

static void showClassic(Canvas& c,SceneId scene,const Data& data,bool detail=false,bool banner=false) {
  if(c.width()==800){portrait::classic(c,scene,data,detail,banner);return;}
  if(!detail){renderHome(c,scene,data,banner);return;}
#ifdef PIXOVUE_OBSERVATORY_AFTER
  observatory::traffic(c,data,false,banner,true);
#else
  render(c,scene,data,1280,800,banner);
#endif
}
template<class Save> void fixtures(Save save,bool vertical,bool low) {
  using namespace portrait_preview;
#include "classic-cases.inc"
#include "alert-cases.inc"
  for(const char* name:{"cellular-status-home","status-charging","status-capped","lte-carrier-long-home"})
    save(name,[&](Canvas& c){showClassic(c,SceneId::Weather,classic);});
  auto wake=classic;
  wake.minuteOfDay=134;wake.time="02:14";
#ifdef PIXOVUE_OBSERVATORY_AFTER
  wake.nightWake=true;
#endif
  save("night-wake",[&](Canvas& c){showClassic(c,SceneId::Night,wake);});
  for(std::string_view id:{"startup-initial","startup-saved","startup-time","startup-offline"}){
    save(std::string(id),[&](Canvas& c){
      auto stage=id=="startup-initial"?portrait::Startup::Initial:id=="startup-time"?
        portrait::Startup::WaitingForTime:portrait::Startup::Connecting;
#ifdef PIXOVUE_OBSERVATORY_AFTER
      if(id=="startup-offline")stage=portrait::Startup::Offline;
      portrait::startup(c,stage,vertical);
#else
      // The old app rendered this interstitial on portrait hardware only.
      if(vertical)portrait::startup(c,stage);
#endif
    });
  }
  for(int i=0;i<3;++i)save("diagnostic-"+std::to_string(i+1),[&](Canvas& c){
    DiagnosticInfo info;
    info.colorBits=low?16:24;
    info.framebufferBytes=800*1280*(low?2:3);
    renderDiagnostic(c,i,c.width(),c.height(),info);
  });
  if(vertical){
    portraitSettingsPreviews([&](const std::string& name,auto renderPage){
      save(name,renderPage);
      if(name=="settings-15")save("settings-cellular-status",renderPage);
    },low);
    portraitScenePreviews(save,[](const std::string&,auto){});
#ifndef PIXOVUE_REVIEW_CORE
    observatoryExtraSettingsPortrait(save);
    observatoryExtraMonitorPortrait(save);
#endif
  }else{
#ifndef PIXOVUE_REVIEW_CORE
    for(bool downloading:{true,false})
      save(downloading?"settings-ota-install":"settings-ota-verify",[&](Canvas& canvas){
        const unsigned percent=downloading?46:100;
#ifdef PIXOVUE_OBSERVATORY_AFTER
        observatory::drawOtaInstall(canvas,"2.16.0",downloading?"ダウンロード・書き込み中":"イメージを検証中",
                                     percent,downloading,true);
#else
#include "ota-legacy.inc"
#endif
      });
    for(std::string_view id:{"list","no-networks","connecting","keyboard","symbols"}){
      save("settings-wifi-"+std::string(id),[&](Canvas& c){
        lgfx::LGFXBase display{c};
        miruba::WifiSettings wifi;
        wifi.setScreen(tab5::d1001Screen,false);
        constexpr miruba::WifiAccessPoint nets[]={{"Pixovue Home",-45,true,true},{"Studio Guest",-67,true,false},
          {"Legacy Setup",-72,false,false,true},{"Workshop",-79,true,false},{"Public Wi-Fi",-84,true,false}};
        std::copy(std::begin(nets),std::end(nets),wifi.networks);
        wifi.count=id=="no-networks"?0:std::size(nets);
        wifi.showList();
        if(id=="connecting")wifi.page=miruba::WifiSettings::Page::Connecting;
        if(id=="keyboard"||id=="symbols"){
          wifi.choose(0);
          for(int i=0;i<10;++i)wifi.keyEvent(4,0);
#ifdef PIXOVUE_OBSERVATORY_AFTER
          const auto option=miruba::portrait_wifi::optionRect(false,id=="symbols"?0:1,4);
          wifi.tap(option.x+option.w/2,option.y+option.h/2);
#else
          wifi.tap(80,id=="symbols"?598:521);
#endif
        }
        wifi.draw(display,c);
      });
    }
    observatorySettingsPreviews(save);
    observatoryMonitorPreviews(save);
    observatoryServicePreviews(save);
#endif
  }
}

int main(int argc,char** argv){
  if(argc!=2)return 2;
  std::filesystem::path root=argv[1];
  std::ofstream stats(root/"timings.csv");
  stats<<"id,layout,depth,host_us\n";
  for(const bool vertical:{false,true})for(const bool low:{false,true}){
    const auto layout=vertical?"portrait":"landscape",depth=low?"rgb565":"rgb888";
    const auto dir=root/depth/layout;
    std::filesystem::create_directories(dir);
    std::set<std::string> seen;
    const auto save=[&](const std::string& name,auto paint){
      if(!seen.insert(name).second)return;
      Preview canvas(low,vertical);
      canvas.tracing=true;
      const bool detail=name.find("-detail")!=std::string::npos;
      const bool settings=name.rfind("settings-",0)==0;
      const bool night=name=="night"||name=="night-wake";
      const bool startup=name.rfind("startup-",0)==0;
      const bool disaster=name.rfind("tsunami-",0)==0||name.rfind("quake",0)==0||
          name.rfind("earthquake-",0)==0||name.rfind("typhoon",0)==0||name=="weather-alert"||name=="weather-map";
      const auto t=std::chrono::steady_clock::now();
      if(disaster){
#ifdef PIXOVUE_OBSERVATORY_AFTER
        canvas.fill(rgb(0x0b1112));
#else
        home::background(canvas,home::Tone::Blue,true);
#endif
      }
      paint(canvas);
      bool externalClose=detail;
#ifdef PIXOVUE_OBSERVATORY_AFTER

#endif
      if(externalClose){
        if(vertical){disaster_render::portrait::drawBack(canvas);canvas.action(disaster_render::portrait::detailBack,"return");}
        else {home::drawClose(canvas);canvas.action(home::closeRegion,"return");}
      }
      if(disaster&&name.rfind("earthquake-",0)!=0)
        canvas.text(48,28,17,"訓練・合成データ",rgb(0xe8c18d));
      if(!night&&!startup&&name.rfind("diagnostic-",0)!=0&&name!="settings-ota-install"&&name!="settings-ota-verify"){
        StatusOverlayState s;
        s.home=!detail&&!settings&&!disaster;
        s.detail=detail;s.settingsHeader=settings;
        s.showTime=name.rfind("clock",0)!=0;
        s.time="13:41";s.wifiConnected=true;s.wifiBars=3;s.batteryPercent=86;
        if(name=="status-charging"){s.charging=true;s.batteryPercent=99;}
        if(name=="status-capped"){s.wifiConnected=false;s.cappedOffline=true;s.batteryPercent=-1;}
        if(name=="cellular-status-home"||name=="lte-carrier-long-home"||name=="settings-cellular-status"){
          s.lte=true;s.dataWarning=name!="cellular-status-home";s.cellularSignalVisible=true;s.cellularSignalBars=3;
          s.cellularCarrier=name=="lte-carrier-long-home"?"Long Carrier Network":"SoftBank";
        }
        drawStatusOverlay(canvas,s,canvas.width(),canvas.height());
      }
      if(vertical)tracePortraitControls(canvas,name);
      const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-t).count();
      stats<<name<<','<<layout<<','<<depth<<','<<elapsed<<'\n';
      if(!canvas.save((dir/(name+".png")).string()))throw std::runtime_error(name);
    };
    fixtures(save,vertical,low);
    // Keep the exact fixture inputs from the approved pilot screens.
    for(const auto& sample:cases){
      Preview c(low,vertical);c.tracing=true;
      draw(c,sample,reviewData(sample.id),vertical);
      if(!c.save((dir/(std::string(sample.id)+".png")).string()))return 2;
    }
    if(!galleryScreenshots(dir.string(),vertical,low,true))return 3;
  }
  return stats?0:1;
}
