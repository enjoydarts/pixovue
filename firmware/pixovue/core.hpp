#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "CellularSettings.hpp"
#include "DisplayOrientation.hpp"
#include "Quality.hpp"

namespace pixovue {

inline std::string marketDate(int32_t day) {
  const std::string digits = std::to_string(day);
  if (digits.size() != 8 || day < 10000101) return "—";
  return digits.substr(0, 4) + "/" + digits.substr(4, 2) + "/" + digits.substr(6, 2);
}

enum class SceneId { Clock=0, Weather=1, Forecast=2, Markets=3, Indoor=4, News=5, Journey=6, Traffic=7, Astronomy=8, Cost=9, Night=10, Infra=11, InfraWorld=12, InternetHealth=13, Earth=14, AirQuality=15, SpaceWeather=16, Transit=17, FuelPrices=18, CostOfLiving=19, OutdoorConditions=20, Satellite=21, DayNight=22, Gallery=23, MyInfra=24 };
inline constexpr size_t kSceneCount = static_cast<size_t>(SceneId::MyInfra)+1;
static_assert(kSceneCount<=32,"Scene masks are 32-bit");
inline constexpr size_t kRotationCount = kSceneCount - 1;
enum class GallerySettingAction : uint8_t { None, ToggleEnabled, NextTheme, NextViewMode, NextInterval, ToggleTranslation, ToggleAiDescription, ToggleClock, ToggleProvider0, ToggleProvider1, ToggleProvider2, ToggleProvider3, ToggleProvider4, ToggleProvider5, ToggleProvider6, ToggleProvider7 };
namespace settings_navigation {
inline constexpr int kMenuPage=12;
inline constexpr int kCommunicationPage=15;
inline constexpr int kLocationPage=16;
inline constexpr std::array<int,16> kPageOrder{0,11,1,2,8,9,10,3,4,5,6,13,14,kCommunicationPage,kLocationPage,7};
constexpr int menuPageAt(size_t index){return index<kPageOrder.size()?kPageOrder[index]:-1;}
struct MenuTile {int x=0,y=0,w=0,h=0; constexpr bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}};
constexpr MenuTile menuTile(size_t index){
  if(index>=kPageOrder.size())return {};
  const bool lastUnpaired=index+1==kPageOrder.size()&&index%2==0;
  return {56+int(index%2)*600,145+int(index/2)*74,lastUnpaired?1168:568,index/2==7?56:60};
}
constexpr int menuItemAt(int x,int y){
  if(y<145)return -1;
  const int row=(y-145)/74;
  const auto left=static_cast<size_t>(row)*2;
  if(menuTile(left).contains(x,y))return static_cast<int>(left);
  if(menuTile(left+1).contains(x,y))return static_cast<int>(left+1);
  return -1;
}
inline constexpr int kRowsPerPage=(kRotationCount+1)/2;
constexpr int rotationRowHeight(int height){
  if(height<=200)return 1;
  const int value=(height-200)/kRowsPerPage;
  if(value<1)return 1;
  return value<60?value:60;
}
constexpr int rotationRowAt(int y,int height,bool secondPage){
  const int rowHeight=rotationRowHeight(height);
  if(y<120)return -1;
  const int local=(y-120)/rowHeight;
  const int index=(secondPage?kRowsPerPage:0)+local;
  return local<kRowsPerPage&&index<int(kRotationCount)?index:-1;
}
enum class RotationAction : uint8_t { None, Toggle, Decrease, Increase, MoveUp, MoveDown };
constexpr GallerySettingAction gallerySettingActionAt(int x,int y) {
  if(x<56||x>1224)return GallerySettingAction::None;
  if(x>=640){
    const int row=(y-160)/78;
    if(y<160||row>=4)return GallerySettingAction::None;
    const int provider=row*2+(x>=930?1:0);
    return static_cast<GallerySettingAction>(static_cast<unsigned>(GallerySettingAction::ToggleProvider0)+provider);
  }
  if(y>=140&&y<208)return GallerySettingAction::ToggleEnabled;
  if(y>=215&&y<283)return GallerySettingAction::NextTheme;
  if(y>=290&&y<358)return GallerySettingAction::NextViewMode;
  if(y>=365&&y<433)return GallerySettingAction::NextInterval;
  if(y>=440&&y<508)return GallerySettingAction::ToggleTranslation;
  if(y>=515&&y<583)return GallerySettingAction::ToggleAiDescription;
  if(y>=590&&y<658)return GallerySettingAction::ToggleClock;
  return GallerySettingAction::None;
}
struct RotationRect { int x=0,y=0,w=0,h=0; constexpr bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;} };
constexpr RotationRect rotationActionRect(RotationAction action,int row,int height){
  if(row<0||row>=int(kRotationCount))return {};
  const int rh=rotationRowHeight(height),local=row%kRowsPerPage,y=120+local*rh+std::max(3,(rh-44)/2),h=std::clamp(rh-6,24,44);
  switch(action){
    case RotationAction::Toggle:return {292,y,92,h};
    case RotationAction::Decrease:return {700,y,82,h};
    case RotationAction::Increase:return {804,y,82,h};
    case RotationAction::MoveUp:return {970,y,72,h};
    case RotationAction::MoveDown:return {1080,y,72,h};
    default:return {};
  }
}
struct RotationHit { int row=-1; RotationAction action=RotationAction::None; };
constexpr RotationHit rotationActionAt(int x,int y,int height,bool secondPage){
  const int row=rotationRowAt(y,height,secondPage);if(row<0)return {};
  for(const auto action:{RotationAction::Toggle,RotationAction::Decrease,RotationAction::Increase,RotationAction::MoveUp,RotationAction::MoveDown})
    if(rotationActionRect(action,row,height).contains(x,y))return {row,action};
  return {};
}
inline constexpr std::array<int,5> kFooterX{56,293,530,767,1004};
inline constexpr int kFooterWidth=220,kFooterTopOffset=80,kFooterHeight=64;
constexpr int footerActionAt(int x,int y,int height){
  if(y<height-kFooterTopOffset||y>=height-kFooterTopOffset+kFooterHeight)return -1;
  for(size_t i=0;i<kFooterX.size();++i)if(x>=kFooterX[i]&&x<kFooterX[i]+kFooterWidth)return static_cast<int>(i);
  return -1;
}
constexpr int adjacent(int page,int direction){
  size_t index=0;while(index<kPageOrder.size()&&kPageOrder[index]!=page)++index;
  if(index==kPageOrder.size())return kMenuPage;
  if(direction<0)return index==0?page:kPageOrder[index-1];
  return index+1==kPageOrder.size()?page:kPageOrder[index+1];
}
}
enum class Theme { Auto, Light, Dark };
struct SpaceWeatherAlertSettings { bool pollingEnabled=false,visualInterruptEnabled=false,nightPolling=false,soundEnabled=false;uint8_t soundVolumePct=20,nightVolumePct=0; };
enum class GalleryTheme : uint8_t { FineArt, TimeTravel, HistoricalAtlas, NaturalHistory, VintageDesign, JapaneseHeritage, Mixed, Masterpieces };
enum class GalleryViewMode : uint8_t { Museum, Immersive, Curator, Historical };
struct GallerySettings {
  bool enabled=false;
  GalleryTheme theme=GalleryTheme::Mixed;
  GalleryViewMode viewMode=GalleryViewMode::Museum;
  uint32_t artworkIntervalSeconds=900;
  bool translateJapanese=true;
  bool aiDescription=false;
  bool showClock=true;
  uint8_t providerMask=0xff; // All eight supported providers
};
enum class Motion { Off, Gentle };
enum class Gesture { None, Next, Previous, TogglePause, OpenSettings };

struct RotationEntry {
  SceneId id;
  bool enabled;
  uint16_t seconds;
};
enum class SmartReason : uint8_t {
  Unknown, ServiceOutage, Precipitation, AirQuality, EarthEvent, SpaceWeather,
  RegionalRailDisruption, NationwideRailUpdate, FuelPriceUpdate, CostUpdate,
  OutdoorAlert, ExtremeHeat, OutdoorForecast, Profile, OwnService, UsageAlert
};
inline const char* smartReasonLabel(SmartReason reason) {
  switch(reason) {
    case SmartReason::ServiceOutage:return "通信障害";
    case SmartReason::Precipitation:return "降水予報";
    case SmartReason::AirQuality:return "AQI上昇";
    case SmartReason::EarthEvent:return "自然現象新着";
    case SmartReason::SpaceWeather:return "宇宙天気";
    case SmartReason::RegionalRailDisruption:return "地域鉄道情報";
    case SmartReason::NationwideRailUpdate:return "全国鉄道情報";
    case SmartReason::FuelPriceUpdate:return "燃料価格更新";
    case SmartReason::CostUpdate:return "物価更新";
    case SmartReason::OutdoorAlert:return "屋外警戒情報";
    case SmartReason::ExtremeHeat:return "暑熱環境";
    case SmartReason::OutdoorForecast:return "暑熱予報";
    case SmartReason::Profile:return "プロファイル";
    case SmartReason::OwnService:return "自分のサービス";
    case SmartReason::UsageAlert:return "費用の確認";
    case SmartReason::Unknown:return "";
  }
  return "";
}
struct HeaderUiRect { int x; int y; int width; int height; };
inline constexpr HeaderUiRect kSmartReasonRect{650,8,180,38};
constexpr bool headerRectsOverlap(HeaderUiRect left,HeaderUiRect right){
  return left.x<right.x+right.width&&right.x<left.x+left.width&&
         left.y<right.y+right.height&&right.y<left.y+left.height;
}
enum class SmartProfile : uint8_t { Automatic, Morning, Work, Travel, Holiday, Evening, Night };
inline const char* profileLabel(SmartProfile p){
  constexpr const char* names[]={"自動","朝","仕事中","移動中","休日","就寝前","夜間"};
  return static_cast<unsigned>(p)<std::size(names)?names[static_cast<unsigned>(p)]:"未確認";
}
struct SmartRotationConfig {
  bool profilesEnabled=false,automatic=true;
  SmartProfile profile=SmartProfile::Automatic;
  uint32_t untilEpoch=0;
  bool enabled = false;
  bool quietAtNight = true, showReason = true;
  uint8_t maxPriorityConsecutive = 2;
  uint16_t maxStarvationSec = 600;
  uint16_t minSwitchIntervalSec = 30;
  uint16_t cooldownSec = 300;
  bool precipitation = true, journey = true, marketSession = true, infraAnomaly = true;
  bool airQuality = true, spaceWeather = true, earthEvent = false;
  bool transitDisruption = true, nationwideRailDisruption = false;
  bool fuelUpdated = true, livingPriceUpdated = true, outdoorExtreme = true, outdoorForecast = false;
  uint8_t outdoorForecastThreshold = 28;
};
struct SmartRotationInput {
  std::array<uint8_t, kSceneCount> priority{};
  std::array<uint32_t, kSceneCount> evidence{};
  std::array<SmartReason, kSceneCount> reason{};
  bool suppressed = false;
};
// The caller supplies a trusted UTC clock. Manual expiry survives reboot.
inline SmartProfile activeProfile(const SmartRotationConfig& c,uint32_t now,bool moving,bool night){
  if(!c.enabled||!c.profilesEnabled||!now)return SmartProfile::Automatic;
  if(night)return SmartProfile::Night;
  if(c.profile!=SmartProfile::Automatic&&c.untilEpoch>now&&c.untilEpoch-now<=86400)return c.profile;
  if(!c.automatic)return SmartProfile::Automatic;
  if(moving&&c.journey)return SmartProfile::Travel;
  const uint64_t jst=uint64_t(now)+9u*3600;
  const unsigned hour=(jst/3600)%24,weekday=(jst/86400+4)%7;
  if(hour>=20)return SmartProfile::Evening;
  if(hour>=5&&hour<9)return SmartProfile::Morning;
  if(weekday==0||weekday==6)return SmartProfile::Holiday;
  return hour>=9&&hour<18?SmartProfile::Work:SmartProfile::Automatic;
}
struct MotionEvidence {
  uint32_t sample=0,day=0,segments=0;
  uint8_t changes=0;
  bool moving=false;
  void update(uint32_t stamp,uint32_t date,uint32_t accepted,bool fresh){
    if(!fresh||!stamp){*this={};return;}
    if(stamp==sample)return;
    if(!sample||date!=day||stamp<sample||stamp-sample>2100||accepted<segments){
      changes=0;moving=false;
    }else if((accepted>segments)!=moving){
      if(++changes>=2){moving=!moving;changes=0;}
    }else changes=0;
    sample=stamp;day=date;segments=accepted;
  }
};
inline void weightProfile(SmartRotationInput& in,SmartProfile profile,uint32_t now,const SmartRotationConfig& config){
  if(!config.enabled||!config.profilesEnabled||!now||in.suppressed)return;
  auto promote=[&](SceneId scene){
    const auto id=static_cast<size_t>(scene);
    if(id>=kSceneCount||in.priority[id])return;
    // Always below an existing event. The controller applies the real
    // enabled mask, minimum duration, cooldown, streak and starvation rules.
    in.priority[id]=1;
    in.evidence[id]=0x80000000u|(static_cast<uint32_t>(profile)<<26)|
      ((now/std::max<uint16_t>(30,config.cooldownSec))&0x03ffffffu);
    in.reason[id]=SmartReason::Profile;
  };
  switch(profile){
    case SmartProfile::Morning:promote(SceneId::Weather);promote(SceneId::OutdoorConditions);promote(SceneId::Transit);promote(SceneId::News);break;
    case SmartProfile::Work:promote(SceneId::MyInfra);promote(SceneId::Cost);promote(SceneId::Markets);promote(SceneId::Indoor);break;
    case SmartProfile::Travel:promote(SceneId::Journey);promote(SceneId::Traffic);promote(SceneId::FuelPrices);break;
    case SmartProfile::Holiday:promote(SceneId::Gallery);promote(SceneId::Earth);promote(SceneId::Astronomy);promote(SceneId::SpaceWeather);break;
    case SmartProfile::Evening:promote(SceneId::Forecast);promote(SceneId::Indoor);promote(SceneId::Astronomy);break;
    default:break;
  }
}
// A time tag can contribute only once. CAMS global's native model interval is
// three hours, even when hourly interpolated values are returned.
struct AqiPriority {
  int64_t lastBucket = -1;
  uint8_t high = 0, low = 0;
  bool active = false;
  bool update(int64_t validAt, float aqi) {
    if (validAt <= 0 || !std::isfinite(aqi) || aqi < 0 || aqi > 500) return active;
    const int64_t bucket = validAt / 10800;
    if (bucket <= lastBucket) return active;
    if (lastBucket >= 0 && bucket != lastBucket + 1) {high = low = 0;active = false;}
    lastBucket = bucket;
    high = aqi >= 101 ? std::min<uint8_t>(2, high + 1) : 0;
    low = aqi <= 90 ? std::min<uint8_t>(2, low + 1) : 0;
    if (high == 2) active = true;
    if (low == 2) active = false;
    return active;
  }
};
struct ChimeConfig {
  bool enabled = false;
  uint8_t volumePct = 10;
  uint16_t fromMinute = 540;
  uint16_t untilMinute = 1260;
};
namespace audio_controls {
struct Rect {
  int x = 0, y = 0, width = 0, height = 0;
  constexpr bool contains(int px, int py) const {
    return px >= x && px < x + width && py >= y && py < y + height;
  }
};
inline constexpr int buttonWidth = 120, buttonHeight = 74;
inline constexpr int rowY[2] = {205, 287};
inline constexpr int minusX[2] = {350, 930}, plusX[2] = {490, 1070};
inline constexpr Rect button(bool plus, int column, int row) {
  if (column < 0 || column > 1 || row < 0 || row > 1) return {};
  return {plus ? plusX[column] : minusX[column], rowY[row], buttonWidth, buttonHeight};
}
struct Hit {
  int delta = 0, column = -1, row = -1;
  constexpr explicit operator bool() const { return delta != 0; }
};
inline constexpr Hit hitAt(int x, int y) {
  for (int row = 0; row < 2; ++row) for (int column = 0; column < 2; ++column) {
    if (button(false, column, row).contains(x, y)) return {-5, column, row};
    if (button(true, column, row).contains(x, y)) return {5, column, row};
  }
  return {};
}
inline constexpr uint8_t adjustPercent(uint8_t value, int delta) {
  return static_cast<uint8_t>(std::clamp<int>(static_cast<int>(value) + delta, 0, 100));
}
}
struct DisasterConfig {
  bool weatherAlertsEnabled = true;
  bool alertInterruptEnabled = true;
  bool alertNightPolling = true;
  bool eewEnabled = false;
  bool warningSound = true, forecastSound = true;
  bool nightWarning = true, nightForecast = false;
  bool nationwideWarning = false;
  uint8_t warningDay = 40, warningNight = 25, forecastDay = 20, forecastNight = 20;
  bool tsunamiWarningSound = false, tsunamiAdvisorySound = false;
  uint8_t tsunamiWarningDay = 40, tsunamiWarningNight = 25, tsunamiAdvisoryDay = 20, tsunamiAdvisoryNight = 15;
  uint8_t forecastThreshold = 4;
};
// A private installation can supply a confirmed default for its first boot.
// Saving the on-device setting takes precedence over this build default.
#if __has_include("HomeSite.local.hpp")
#include "HomeSite.local.hpp"
#endif
#ifndef PIXOVUE_CONFIRMED_INDOOR_SITE
#define PIXOVUE_CONFIRMED_INDOOR_SITE false
#endif
struct DailyMonitorSettings {
  bool transitAutoRegion=true,showNationwide=true,departuresEnabled=false,vehiclesEnabled=false,commercialProviderEnabled=false;
  char transitFixedRegion[3]{};
  char favoriteRouteIds[8][65]{};
  uint8_t favoriteRouteCount=0;
  bool fuelAutoPrefecture=true;
  char fuelFixedPrefecture[3]{};
  uint8_t fuelProduct=0;
  bool costShowNational=true;
  char costSeriesId[97]{};
  bool wbgtEnabled=true;
  bool indoorWeatherSameSite=PIXOVUE_CONFIRMED_INDOOR_SITE;
  char indoorSiteId[17]{};
};
struct Settings {
  uint16_t schemaVersion = 1;
  DisplayOrientation displayOrientation = DisplayOrientation::Auto;
  Theme theme = Theme::Auto;
  Motion motion = Motion::Gentle;
  quality::RenderQuality renderQuality = quality::RenderQuality::Auto;
  bool dithering = true;
  uint8_t brightnessPct = 55;
  uint16_t transitionMs = 450;
  uint16_t resumeAfterSec = 120;
  std::array<RotationEntry, kRotationCount> rotation{{{SceneId::Clock, true, 60},
                                         {SceneId::Weather, true, 45},
                                         {SceneId::Forecast, true, 30},
                                         {SceneId::Markets, true, 40},
                                         {SceneId::Indoor, true, 30},
                                         {SceneId::News, true, 35},
                                         {SceneId::Journey, false, 45},
                                         {SceneId::Traffic, false, 30},
                                         {SceneId::Astronomy, true, 30},
                                         {SceneId::Cost, true, 30},
                                         {SceneId::Infra, true, 30},
                                         {SceneId::InfraWorld, true, 30},
                                         {SceneId::InternetHealth, false, 30},
                                         {SceneId::Earth, false, 30},
                                         {SceneId::AirQuality, false, 30},
                                         {SceneId::SpaceWeather, false, 30},
                                         {SceneId::Transit, false, 40},
                                         {SceneId::FuelPrices, false, 30},
                                         {SceneId::CostOfLiving, false, 40},
                                         {SceneId::OutdoorConditions, false, 30},
                                         {SceneId::Satellite, false, 30},
                                         {SceneId::DayNight, false, 30},
                                         {SceneId::Gallery, false, 30},
                                         {SceneId::MyInfra, false, 30}}};
  bool journeyExtras=false,journeyElevation=false;
  uint16_t costBudgetUsd=0;
  SmartRotationConfig smartRotation{};
  DailyMonitorSettings daily{};
  bool nightEnabled = true;
  uint16_t nightFromMinute = 1380;
  uint16_t nightUntilMinute = 420;
  uint8_t nightBrightnessPct = 5;
  ChimeConfig chime{};
  DisasterConfig disaster{};
  GallerySettings gallery{};
  cellular::Config cellular{};
  SpaceWeatherAlertSettings spaceWeatherAlerts{};
  bool allowHeadlines = true;
  bool hidePreciseLocation = true;
};

inline void applyGallerySettingAction(Settings& settings,GallerySettingAction action) {
  static constexpr uint32_t intervals[]={60,300,900,1800,3600,10800,86400};
  auto& gallery=settings.gallery;
  switch(action){
    case GallerySettingAction::ToggleEnabled:
      gallery.enabled=!gallery.enabled;
      if(gallery.enabled)for(auto& entry:settings.rotation)
        if(entry.id==SceneId::Gallery){entry.enabled=true;break;}
      break;
    case GallerySettingAction::NextTheme:gallery.theme=static_cast<GalleryTheme>((static_cast<unsigned>(gallery.theme)+1)%8);break;
    case GallerySettingAction::NextViewMode:gallery.viewMode=static_cast<GalleryViewMode>((static_cast<unsigned>(gallery.viewMode)+1)%4);break;
    case GallerySettingAction::NextInterval:{size_t i=0;while(i<6&&intervals[i]!=gallery.artworkIntervalSeconds)++i;gallery.artworkIntervalSeconds=intervals[(i+1)%7];break;}
    case GallerySettingAction::ToggleTranslation:gallery.translateJapanese=!gallery.translateJapanese;break;
    case GallerySettingAction::ToggleAiDescription:gallery.aiDescription=!gallery.aiDescription;break;
    case GallerySettingAction::ToggleClock:gallery.showClock=!gallery.showClock;break;
    case GallerySettingAction::ToggleProvider0:case GallerySettingAction::ToggleProvider1:
    case GallerySettingAction::ToggleProvider2:case GallerySettingAction::ToggleProvider3:
    case GallerySettingAction::ToggleProvider4:case GallerySettingAction::ToggleProvider5:
    case GallerySettingAction::ToggleProvider6:case GallerySettingAction::ToggleProvider7:{
      const unsigned bit=static_cast<unsigned>(action)-static_cast<unsigned>(GallerySettingAction::ToggleProvider0);
      gallery.providerMask^=static_cast<uint8_t>(1u<<bit);break;
    }
    case GallerySettingAction::None:break;
  }
}
namespace settings_navigation {
inline void applyGallerySettingAction(Settings& settings,GallerySettingAction action) {
  pixovue::applyGallerySettingAction(settings,action);
}
}

inline bool valid(const Settings& s) {
  if (static_cast<unsigned>(s.theme) > 2 || static_cast<unsigned>(s.motion) > 1 ||
      static_cast<unsigned>(s.gallery.theme)>static_cast<unsigned>(GalleryTheme::Masterpieces) ||
      static_cast<unsigned>(s.gallery.viewMode)>static_cast<unsigned>(GalleryViewMode::Historical) ||
      (s.gallery.artworkIntervalSeconds!=60&&s.gallery.artworkIntervalSeconds!=300&&s.gallery.artworkIntervalSeconds!=900&&s.gallery.artworkIntervalSeconds!=1800&&s.gallery.artworkIntervalSeconds!=3600&&s.gallery.artworkIntervalSeconds!=10800&&s.gallery.artworkIntervalSeconds!=86400) ||
      static_cast<unsigned>(s.renderQuality) > 3 || !s.hidePreciseLocation ||
      s.spaceWeatherAlerts.soundVolumePct>100 || s.spaceWeatherAlerts.nightVolumePct>100)
    return false;
  const auto terminated=[](const auto& text){return std::find(text,text+sizeof(text),'\0')!=text+sizeof(text);};
  if(s.daily.favoriteRouteCount>8||s.daily.fuelProduct>3||
     !terminated(s.daily.costSeriesId)||!terminated(s.daily.indoorSiteId))return false;
  if (s.daily.indoorSiteId[0] && (!s.daily.indoorWeatherSameSite ||
      !std::all_of(s.daily.indoorSiteId,s.daily.indoorSiteId+16,[](char ch){
        return (ch>='0'&&ch<='9')||(ch>='a'&&ch<='f');
      }))) return false;
  auto validCode=[](const char (&code)[3]){return !code[0]||(code[2]=='\0'&&code[0]>='0'&&code[0]<='9'&&code[1]>='0'&&code[1]<='9'&&((code[0]-'0')*10+code[1]-'0')>=1&&((code[0]-'0')*10+code[1]-'0')<=47);};
  if(!validCode(s.daily.transitFixedRegion)||!validCode(s.daily.fuelFixedPrefecture))return false;
  for(size_t i=0;i<s.daily.favoriteRouteCount;++i)if(!s.daily.favoriteRouteIds[i][0]||
    !terminated(s.daily.favoriteRouteIds[i]))return false;
  if (!cellular::valid(s.cellular) || s.schemaVersion != 1 || s.brightnessPct < 1 || s.brightnessPct > 100 || s.nightBrightnessPct < 1 ||
      s.nightBrightnessPct > 100 || s.resumeAfterSec < 10 || s.resumeAfterSec > 600 ||
      s.transitionMs > 5000 || s.nightFromMinute >= 1440 || s.nightUntilMinute >= 1440 ||
      s.nightFromMinute == s.nightUntilMinute || s.chime.volumePct > 100 || s.chime.fromMinute >= 1440 ||
      s.chime.untilMinute >= 1440 || s.chime.fromMinute == s.chime.untilMinute ||
      s.disaster.warningDay > 100 || s.disaster.warningNight > 100 || s.disaster.forecastDay > 100 ||
      s.disaster.forecastNight > 100 || s.disaster.tsunamiWarningDay > 100 || s.disaster.tsunamiWarningNight > 100 ||
      s.disaster.tsunamiAdvisoryDay > 100 || s.disaster.tsunamiAdvisoryNight > 100 || s.disaster.forecastThreshold < 3 || s.disaster.forecastThreshold > 9)
    return false;
  if(static_cast<unsigned>(s.smartRotation.profile)>static_cast<unsigned>(SmartProfile::Evening)||s.costBudgetUsd>10000)return false;
  if (s.smartRotation.maxPriorityConsecutive < 1 || s.smartRotation.maxPriorityConsecutive > 5 ||
      s.smartRotation.maxStarvationSec < 60 || s.smartRotation.maxStarvationSec > 3600 ||
      s.smartRotation.minSwitchIntervalSec < 10 || s.smartRotation.minSwitchIntervalSec > 600 ||
      s.smartRotation.cooldownSec < 30 || s.smartRotation.cooldownSec > 3600) return false;
  std::array<bool, kSceneCount> seen{};
  for (const auto& e : s.rotation) {
    const auto id = static_cast<unsigned>(e.id);
    if (id >= seen.size() || e.id == SceneId::Night || seen[id] || e.seconds < 10 || e.seconds > 600) return false;
    if (e.id == SceneId::News && e.enabled != s.allowHeadlines) return false;
    seen[id] = true;
  }
  return true;
}

inline bool inWindow(uint16_t minute, uint16_t from, uint16_t until) {
  return from < until ? minute >= from && minute < until : minute >= from || minute < until;
}
inline bool isNight(const Settings& s, uint16_t minute) {
  return s.nightEnabled && inWindow(minute, s.nightFromMinute, s.nightUntilMinute);
}
inline Theme resolveTheme(Theme theme, uint16_t minute) {
  if (theme != Theme::Auto) return theme;
  if (minute < 360 || minute >= 1200) return Theme::Dark;
  if (minute < 600) return Theme::Light;
  if (minute < 1020) return Theme::Light;
  return Theme::Dark;
}

// Transport scheduling is independent of scene visits and uses a monotonic clock.
inline uint32_t retryDelayMs(bool ok, int status, uint32_t retryAfterSeconds, uint32_t& failures,
                             uint32_t normal, uint32_t jitter) {
  if (ok) {
    failures = 0;
    return normal;
  }
  failures = std::min<uint32_t>(failures + 1, 7);
  if (status == 401 || status == 403) return 3600000;
  const auto delay = std::min<uint32_t>(300000, 5000u << std::min<uint32_t>(failures, 6));
  return std::max<uint32_t>(delay + jitter % 3000, std::min<uint32_t>(retryAfterSeconds, 86400) * 1000u);
}

class Controller {
 public:
  explicit Controller(Settings settings = {}) : settings_(valid(settings) ? settings : Settings{}) {}
  SceneId scene() const { return scene_; }
  bool paused() const { return paused_; }
  bool night() const { return night_; }
  bool scheduledNight() const { return scheduledNight_; }
  bool smartNightBlocked() const { return night_ || (scheduledNight_ && settings_.smartRotation.quietAtNight); }
  bool manual() const { return manual_; }
  uint8_t smartPriority() const { return smartPriority_; }
  uint32_t smartEvidence() const { return smartEvidence_; }
  SmartReason smartReason() const { return smartPriority_?smartReason_:SmartReason::Unknown; }
  uint32_t lastShownAt(SceneId id) const {return lastShownAt_[static_cast<size_t>(id)];}
  uint32_t smartStarvationSec(const bool* available = nullptr) const {
    uint32_t cycle = 0;
    for (const auto& entry : settings_.rotation) if (entry.enabled && allowed(entry.id, available))
      cycle += std::max<uint16_t>(entry.seconds,settings_.smartRotation.minSwitchIntervalSec);
    return std::max<uint32_t>(settings_.smartRotation.maxStarvationSec,cycle);
  }
  bool chimeDue() const { return chimeDue_; }
  bool ready() const { return trusted_; }
  size_t infraPage() const { return infraPage_; }
  void setInfraPageCount(size_t pages) {
    infraPages_=std::max<size_t>(1,pages);
    if(infraPage_>=infraPages_)infraPage_=0;
  }
  uint8_t brightness() const {
    return !trusted_ ? 5 : night_ && !wakeBoost() ? settings_.nightBrightnessPct : settings_.brightnessPct;
  }
  bool wakeBoost() const { return awake_ && lastNow_ - wakeAt_ < 30000u; }
  bool apply(const Settings& settings) {
    if (!valid(settings)) return false;
    settings_ = settings;
    reset(lastNow_);
    return true;
  }
  // Request another page only at the normal rotation deadline. The application
  // knows the current screen width and the position in the selected article.
  template<class ContinueNews = bool(*)()>
  void tick(uint32_t now, uint16_t minute, bool trustedTime, bool chimeCapable,
            const bool* available = nullptr, int64_t epochMinute = -1,
            const SmartRotationInput* smartInput = nullptr, bool holdScene = false,
            ContinueNews continueNews = []{return false;}) {
    lastNow_ = now;
    chimeDue_ = false;
    const bool wasTrusted = trusted_;
    trusted_ = trustedTime;
    const bool wasNight = night_;
    const bool wasScheduledNight = scheduledNight_;
    const bool scheduledNight = trusted_ && isNight(settings_, minute);
    scheduledNight_ = scheduledNight;
    if (dayOverride_ &&
        (!trusted_ || !scheduledNight || now - dayOverrideAt_ >= kDayOverrideDurationMs))
      dayOverride_ = false;
    night_ = scheduledNight && !dayOverride_;
    if (awake_ && now - wakeAt_ >= 30000u) awake_ = false;
    if (!trusted_) {
      reset(now);
      previousEpoch_ = -1;
      return;
    }
    if (!wasTrusted || wasNight != night_) reset(now);
    if (!smartHistoryReady_) {
      lastShownAt_.fill(now);
      smartHistoryReady_ = true;
    }
    // Require a natural one-minute boundary and monotonic elapsed time. Never play on first sync.
    const int64_t clock = epochMinute >= 0 ? epochMinute : minute;
    if (previousEpoch_ != clock) {
      const bool continuous = previousEpoch_ >= 0 && clock == previousEpoch_ + 1 &&
                              now - previousChange_ >= 50000u && now - previousChange_ <= 65000u;
      if (continuous && !scheduledNight_ && !wasScheduledNight && chimeCapable && settings_.chime.enabled && minute % 60 == 0 &&
          inWindow(minute, settings_.chime.fromMinute, settings_.chime.untilMinute) && clock > lastChime_) {
        chimeDue_ = true;
        lastChime_ = clock;
      }
      previousEpoch_ = clock;
      previousChange_ = now;
    }
    if (night_) {
      scene_ = SceneId::Night;
      return;
    }
    if (scene_ != SceneId::Clock && (!allowed(scene_, available) || !enabled(scene_))) {
      advance(1, available);
      started_ = now;
    }
    if (holdScene) return;
    if (paused_) return;
    const bool smartActive = settings_.smartRotation.enabled && smartInput && !smartInput->suppressed &&
                             !smartNightBlocked();
    const uint32_t dwell=1000u*(manual_?settings_.resumeAfterSec:
      smartActive?std::max<uint16_t>(duration(),settings_.smartRotation.minSwitchIntervalSec):duration());
    // The overview and incidents share the scene's time budget. A busy scene
    // can run longer so that every incident has at least six seconds on screen.
    const bool paged=scene_==SceneId::Infra&&infraPages_>1;
    const uint32_t interval=paged?std::max<uint32_t>(6000u,dwell/infraPages_):dwell;
    if(now-started_<interval)return;
    if(scene_==SceneId::News&&continueNews()){
      started_=now;
      return;
    }
    if(paged&&infraPage_+1<infraPages_){
      ++infraPage_;
      started_=now;
      return;
    }
    if (manual_) {
      manual_ = false;
      smartPriority_ = 0; smartEvidence_ = 0;
      advance(1, available);
      started_ = now;
      return;
    }
    if (smartActive) advanceSmart(now, available, *smartInput);
    else {
      smartPriority_ = 0; smartEvidence_ = 0;
      if (smartHistoryReady_) lastShownAt_[static_cast<size_t>(scene_)] = now;
      advance(1, available);
      if (smartHistoryReady_) lastShownAt_[static_cast<size_t>(scene_)] = now;
    }
    started_ = now;
  }
  void next(uint32_t now, const bool* available = nullptr) { step(1, now, available); }
  void previous(uint32_t now, const bool* available = nullptr) { step(-1, now, available); }
  void holdCurrent(uint32_t now) {
    if(night_||!trusted_)return;
    manual_=true;
    smartPriority_ = 0; smartEvidence_ = 0;
    started_=now;
  }
  void restartSceneTimer(uint32_t now) { started_=now; }
  void returnToClock(uint32_t now, bool wasPaused) {
    scene_ = SceneId::Clock;
    infraPage_ = 0;
    started_ = now;
    manual_ = false;
    awake_ = false;
    paused_ = wasPaused;
    smartPriority_ = 0; smartEvidence_ = 0;
  }
  bool beginDayOverride(uint32_t now) {
    if (!trusted_ || !night_) return false;
    dayOverride_ = true;
    dayOverrideAt_ = now;
    night_ = false;
    returnToClock(now, false);
    return true;
  }
  bool dayOverride() const { return dayOverride_; }
  void togglePause(uint32_t now) {
    if (night_) {
      awake_ = true;
      wakeAt_ = now;
      return;
    }
    paused_ = !paused_;
    started_ = now;
  }
  Gesture touch(uint32_t down, uint32_t up, int dx, int dy) const {
    if (std::abs(dx) < 24 && std::abs(dy) < 24)
      return up - down >= 800 ? Gesture::OpenSettings : Gesture::TogglePause;
    if (std::abs(dx) > 64 && std::abs(dx) > std::abs(dy)) return dx > 0 ? Gesture::Previous : Gesture::Next;
    return Gesture::None;
  }

 private:
  Settings settings_;
  SceneId scene_ = SceneId::Clock;
  size_t infraPage_=0,infraPages_=1;
  uint32_t started_ = 0, lastNow_ = 0, wakeAt_ = 0, previousChange_ = 0;
  static constexpr uint32_t kDayOverrideDurationMs = 5u * 60u * 1000u;
  uint32_t dayOverrideAt_ = 0;
  int64_t previousEpoch_ = -1, lastChime_ = -1;
  bool trusted_ = false, paused_ = false, manual_ = false, night_ = false, scheduledNight_ = false, chimeDue_ = false, awake_ = false, dayOverride_ = false;
  std::array<uint32_t, kSceneCount> lastShownAt_{};
  std::array<uint32_t, kSceneCount> lastPriorityAt_{};
  std::array<uint32_t, kSceneCount> lastPriorityEvidence_{},lastProfileAt_{},lastProfileEvidence_{};
  uint8_t priorityStreak_ = 0;
  uint8_t smartPriority_ = 0;
  uint32_t smartEvidence_ = 0;
  SmartReason smartReason_ = SmartReason::Unknown;
  bool smartHistoryReady_ = false;
  void reset(uint32_t now) {
    scene_ = SceneId::Clock;
    infraPage_=0;
    started_ = now;
    lastShownAt_.fill(now);
    lastPriorityAt_.fill(0);
    lastPriorityEvidence_.fill(0);
    lastProfileAt_.fill(0);lastProfileEvidence_.fill(0);
    priorityStreak_ = 0;
    smartPriority_ = 0; smartEvidence_ = 0;
    smartHistoryReady_ = false;
    paused_ = false;
    manual_ = false;
    awake_ = false;
    dayOverride_ = false;
  }
  size_t index() const {
    for (size_t i = 0; i < settings_.rotation.size(); ++i)
      if (settings_.rotation[i].id == scene_) return i;
    return 0;
  }
  uint16_t duration() const { return settings_.rotation[index()].seconds; }
  bool enabled(SceneId id) const {
    for (auto e : settings_.rotation)
      if (e.id == id) return e.enabled;
    return false;
  }
  void advanceSmart(uint32_t now, const bool* availability, const SmartRotationInput& input) {
    const auto current = static_cast<size_t>(scene_);
    if (current < kSceneCount) lastShownAt_[current] = now;
    infraPage_ = 0;
    size_t chosen = settings_.rotation.size();
    bool starvationForced = false;
    uint32_t oldestAge = 0;
    const uint32_t starvationMs = smartStarvationSec(availability) * 1000u;
    for (size_t i = 0; i < settings_.rotation.size(); ++i) {
      const auto& entry = settings_.rotation[i];
      const auto id = static_cast<size_t>(entry.id);
      if (!entry.enabled || !allowed(entry.id, availability) || entry.id == scene_) continue;
      const uint32_t age = now - lastShownAt_[id];
      if (age >= starvationMs &&
          (chosen == settings_.rotation.size() || age > oldestAge)) {
        chosen = i;
        oldestAge = age;
        starvationForced = true;
      }
    }
    if (chosen == settings_.rotation.size()) {
      chosen = settings_.rotation.size();
      uint8_t bestPriority = 0;
      uint32_t bestAge = 0;
      if (priorityStreak_ < settings_.smartRotation.maxPriorityConsecutive) {
        for (size_t i = 0; i < settings_.rotation.size(); ++i) {
          const auto& entry = settings_.rotation[i];
          const auto id = static_cast<size_t>(entry.id);
          if (!entry.enabled || !allowed(entry.id, availability) || entry.id == scene_) continue;
          const uint8_t priority = input.priority[id];
          if (!priority || !input.evidence[id]) continue;
          // A profile is a preference, never evidence that an incident was shown.
          const bool profile=input.reason[id]==SmartReason::Profile;
          const auto last=profile?lastProfileAt_[id]:lastPriorityAt_[id];
          const auto evidence=profile?lastProfileEvidence_[id]:lastPriorityEvidence_[id];
          const auto cooldown=uint32_t(settings_.smartRotation.cooldownSec)*1000u;
          if(last && (input.evidence[id]==evidence || now-last<cooldown))continue;
          if(profile && lastPriorityAt_[id] && now-lastPriorityAt_[id]<cooldown)continue;
          const uint32_t age = now - lastShownAt_[id];
          if (chosen == settings_.rotation.size() || priority > bestPriority || (priority == bestPriority && age > bestAge)) {
            chosen = i;
            bestPriority = priority;
            bestAge = age;
          }
        }
      }
    }
    if (chosen == settings_.rotation.size()) {
      advance(1, availability);
      priorityStreak_ = 0;
      smartPriority_ = 0; smartEvidence_ = 0;
      return;
    }
    const auto id = static_cast<size_t>(settings_.rotation[chosen].id);
    if (!starvationForced && input.priority[id]) {
      ++priorityStreak_;
      if(input.reason[id]==SmartReason::Profile){
        lastProfileAt_[id]=now;
        lastProfileEvidence_[id]=input.evidence[id];
      }else{
        lastPriorityAt_[id]=now;
        lastPriorityEvidence_[id]=input.evidence[id];
      }
      smartPriority_ = input.priority[id]; smartEvidence_ = input.evidence[id]; smartReason_ = input.reason[id];
    } else {
      priorityStreak_ = 0;
      smartPriority_ = 0; smartEvidence_ = 0;
    }
    scene_ = settings_.rotation[chosen].id;
    lastShownAt_[id] = now;
  }
  static bool allowed(SceneId id, const bool* availability) {
    return static_cast<unsigned>(id)<kSceneCount && (!availability || availability[static_cast<unsigned>(id)]);
  }
  void step(int direction, uint32_t now, const bool* availability) {
    if (night_ || !trusted_) return;
    if (!smartHistoryReady_) {
      lastShownAt_.fill(now);
      smartHistoryReady_ = true;
    }
    lastShownAt_[static_cast<size_t>(scene_)] = now;
    advance(direction, availability);
    lastShownAt_[static_cast<size_t>(scene_)] = now;
    started_ = now;
    manual_ = true;
    smartPriority_ = 0; smartEvidence_ = 0;
  }
  void advance(int direction, const bool* availability) {
    infraPage_=0;
    const int n = settings_.rotation.size();
    const int start = index();
    for (int count = 1; count <= n; ++count) {
      const auto& e = settings_.rotation[(start + n + direction * count) % n];
      if (e.enabled && allowed(e.id, availability)) {
        scene_ = e.id;
        return;
      }
    }
    scene_ = SceneId::Clock;
  }
};

}  // namespace pixovue
