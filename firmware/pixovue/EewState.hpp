#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace pixovue::eew {
enum class Target { Unknown, Out, In };
enum class Kind { Warning, Forecast };
enum class Sound { None, Warning, Forecast };
inline int intensityRank(std::string_view text) {
 constexpr std::string_view names[]={"0","1","2","3","4","5弱","5強","6弱","6強","7"};
 for(int i=0;i<10;++i)if(names[i]==text)return i;
 if(text=="5-")return 5;
 if(text=="5+")return 6;
 if(text=="6-")return 7;
 if(text=="6+")return 8;
 return -1;
}
struct Update {
 std::string eventId, telegramId; Kind kind=Kind::Warning; uint64_t serial=0, receivedMs=0; int64_t reportEpoch=0;
 bool cancel=false, final=false, trusted=false, live=true, training=false, test=false, history=false, reliable=true;
 Target target=Target::Unknown; std::string forecastIntensity;
};
struct Result {bool accepted=false,duplicate=false,canceled=false;Sound sound=Sound::None;uint8_t volume=0;};
struct Version {uint64_t serial=0;int64_t reportEpoch=0;bool seen=false,active=false,notified=false,muted=false,canceled=false;Target target=Target::Unknown;};
struct Event {std::string id;Version warning{},forecast{};uint64_t lastMs=0;bool used=false;};
struct Preferences {bool warning=true,forecast=true,night=false,nightWarning=true,nightForecast=false,unknownWarning=true,nationwideWarning=false;uint8_t warningDay=40,warningNight=25,forecastDay=20,forecastNight=20;int forecastThreshold=4;};
class State {
 public:
 static constexpr size_t MaxEvents=8;
 std::array<Event,MaxEvents> events{};
 void clear(){events={};}
 void mute(const std::string& id){for(auto& e:events)if(e.used&&e.id==id){e.warning.muted=true;e.forecast.muted=true;}}
 Result apply(const Update& u,uint64_t nowMs,int64_t nowEpoch,const Preferences& p={}){
  Result r;if(u.eventId.empty()||u.eventId.size()>40||u.telegramId.empty()||!u.serial||u.training||u.test||!u.live||u.history||u.reportEpoch<=0)return r;
  Event* e=nullptr;for(auto& a:events)if(a.used&&a.id==u.eventId){e=&a;break;}
  if(!e){for(auto& a:events)if(!a.used){e=&a;break;}}
  if(!e){for(auto& a:events)if(nowMs>=a.lastMs&&nowMs-a.lastMs>1800000){e=&a;break;}}
  if(!e)return r;
  if(!e->used||e->id!=u.eventId){*e=Event{};e->used=true;e->id=u.eventId;}
  auto& version=u.kind==Kind::Warning?e->warning:e->forecast;
  if(u.cancel){
    if(version.canceled){r.duplicate=true;return r;}
    version.seen=true;version.serial=std::max(version.serial,u.serial);version.reportEpoch=std::max(version.reportEpoch,u.reportEpoch);version.active=false;version.canceled=true;e->lastMs=u.receivedMs;r.accepted=true;r.canceled=true;return r;
  }
  if(version.canceled||(version.seen&&(u.serial<version.serial||(u.serial==version.serial&&u.reportEpoch<=version.reportEpoch)))){r.duplicate=true;return r;}
  const bool targetAdded=version.seen&&version.target!=Target::In&&u.target==Target::In;
  version.seen=true;version.serial=u.serial;version.reportEpoch=u.reportEpoch;version.target=u.target;e->lastMs=u.receivedMs;r.accepted=true;
  version.active=true;
  if(!u.trusted||nowEpoch<u.reportEpoch||nowEpoch-u.reportEpoch>15||nowMs<u.receivedMs||nowMs-u.receivedMs>1000)return r;
  if(u.kind==Kind::Warning){
    const bool eligible=u.target==Target::In||(u.target==Target::Unknown&&p.unknownWarning)||(u.target==Target::Out&&p.nationwideWarning);
    if(!eligible||!p.warning||(p.night&&!p.nightWarning)||version.muted||(version.notified&&!targetAdded))return r;
    r.volume=p.night?p.warningNight:p.warningDay;
    if(r.volume){version.notified=true;version.muted=false;r.sound=Sound::Warning;}
  }else{
    if(e->warning.active||!u.reliable||u.target!=Target::In||intensityRank(u.forecastIntensity)<p.forecastThreshold||!p.forecast||(p.night&&!p.nightForecast)||version.notified||version.muted)return r;
    r.volume=p.night?p.forecastNight:p.forecastDay;if(r.volume){version.notified=true;r.sound=Sound::Forecast;}
  }
  return r;
 }
};
}
