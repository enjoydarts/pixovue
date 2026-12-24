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
enum class ApplyCode { Rejected, Applied, Duplicate, Stale, Conflict, Capacity };

// millis() is 32 bit on D1001. All local freshness windows are well below 2^31 ms.
inline uint32_t elapsedMs(uint32_t now, uint32_t then) { return now - then; }
inline bool withinMs(uint32_t now, uint32_t then, uint32_t limit) {
  return elapsedMs(now, then) <= limit;
}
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
 std::string eventId, telegramId; Kind kind=Kind::Warning; uint64_t serial=0; uint32_t receivedMs=0; int64_t reportEpoch=0;
 bool cancel=false, final=false, correction=false, trusted=false, live=true, training=false, test=false, history=false, reliable=true;
 Target target=Target::Unknown; std::string forecastIntensity,hypocenter;
};
struct Result {
 bool accepted=false,duplicate=false,canceled=false; Sound sound=Sound::None; uint8_t volume=0;
 ApplyCode code=ApplyCode::Rejected; uint64_t notificationId=0;
};
struct Version {
 uint64_t serial=0,pendingSerial=0,notifiedSerial=0,pendingNotificationId=0,notifiedNotificationId=0; int64_t reportEpoch=0; bool seen=false,active=false,displayEligible=false,final=false,correction=false,reliable=true,notified=false,muted=false,canceled=false,pending=false;
 Target target=Target::Unknown; uint32_t receivedMs=0; std::string forecastIntensity,hypocenter;
};
struct Event { std::string id; Version warning{},forecast{}; uint32_t lastMs=0; bool used=false; };
struct Tombstone { std::string id; Kind kind=Kind::Warning; uint64_t serial=0; int64_t reportEpoch=0; uint32_t receivedMs=0; bool used=false; };
struct Preferences {
 bool warning=true,forecast=true,night=false,nightWarning=true,nightForecast=false,unknownWarning=true,nationwideWarning=false;
 uint8_t warningDay=40,warningNight=25,forecastDay=20,forecastNight=20; int forecastThreshold=4;
};
struct Selection { bool valid=false; std::string eventId; Kind kind=Kind::Warning; Target target=Target::Unknown; int64_t reportEpoch=0; uint32_t receivedMs=0; size_t activeCount=0; std::string intensity,hypocenter; };

class State {
 public:
 static constexpr size_t MaxEvents=32, MaxTombstones=32;
 static constexpr uint32_t EventTtlMs=30u*60u*1000u;
 std::array<Event,MaxEvents> events{};
 std::array<Tombstone,MaxTombstones> tombstones{};
 uint32_t overflowCount=0;
 void clear(){events={};tombstones={};overflowCount=0;}
 void mute(const std::string& id){for(auto& e:events)if(e.used&&e.id==id){e.warning.muted=true;e.forecast.muted=true;}}
 bool wasCanceled(const std::string& id,Kind kind,int64_t reportEpoch) const {
   for(const auto& t:tombstones)if(t.used&&t.id==id&&t.kind==kind&&reportEpoch<=t.reportEpoch)return true;
   for(const auto& e:events)if(e.used&&e.id==id){const auto& v=kind==Kind::Warning?e.warning:e.forecast;if(v.canceled&&reportEpoch<=v.reportEpoch)return true;}
   return false;
 }
 Result apply(const Update& u,uint32_t nowMs,int64_t nowEpoch,const Preferences& p={}) {
  Result r;
  if(u.eventId.empty()||u.eventId.size()>40||u.telegramId.empty()||!u.serial||u.training||u.test||!u.live||u.history||u.reportEpoch<=0)return r;
  if(!u.trusted&&!u.cancel){r.code=ApplyCode::Stale;return r;}
  if(wasCanceled(u.eventId,u.kind,u.reportEpoch)&&!u.cancel){r.duplicate=true;r.code=ApplyCode::Stale;return r;}
  Event* e=find(u.eventId);
  if(u.cancel){
    if(auto* t=findTombstone(u.eventId,u.kind)){if(u.reportEpoch<=t->reportEpoch&&u.serial<=t->serial){r.duplicate=true;r.code=ApplyCode::Duplicate;return r;}t->reportEpoch=std::max(t->reportEpoch,u.reportEpoch);t->serial=std::max(t->serial,u.serial);t->receivedMs=u.receivedMs;}
    else if(auto* t=allocTombstone(nowMs)){*t=Tombstone{u.eventId,u.kind,u.serial,u.reportEpoch,u.receivedMs,true};}
    else if(!e){++overflowCount;r.code=ApplyCode::Capacity;return r;}
    else {++overflowCount;r.code=ApplyCode::Capacity;}
    if(e){auto& v=version(*e,u.kind);v.seen=true;v.serial=std::max(v.serial,u.serial);v.reportEpoch=std::max(v.reportEpoch,u.reportEpoch);v.active=false;v.displayEligible=false;v.canceled=true;}
    r.accepted=true;r.canceled=true;if(r.code!=ApplyCode::Capacity)r.code=ApplyCode::Applied;return r;
  }
  if(!e)e=allocEvent(nowMs);
  if(!e){++overflowCount;r.code=ApplyCode::Capacity;return r;}
  if(!e->used||e->id!=u.eventId){*e=Event{};e->used=true;e->id=u.eventId;}
  auto& v=version(*e,u.kind);
  if(v.seen&&(u.serial<v.serial||(u.serial==v.serial&&u.reportEpoch<v.reportEpoch))){r.duplicate=true;r.code=ApplyCode::Stale;return r;}
  if(v.seen&&u.serial==v.serial&&u.reportEpoch==v.reportEpoch){
    const bool same=v.target==u.target&&v.active&&!v.canceled&&v.forecastIntensity==u.forecastIntensity&&v.hypocenter==u.hypocenter&&v.final==u.final&&v.correction==u.correction&&v.reliable==u.reliable;
    if(u.correction&&!v.correction){}else{r.duplicate=same;r.code=same?ApplyCode::Duplicate:ApplyCode::Conflict;return r;}
  }
  const bool targetAdded=v.seen&&v.target!=Target::In&&u.target==Target::In;
  const bool intensityRaised=u.kind==Kind::Forecast&&v.seen&&intensityRank(u.forecastIntensity)>intensityRank(v.forecastIntensity);
  v.seen=true;v.serial=u.serial;v.reportEpoch=u.reportEpoch;v.target=u.target;v.receivedMs=u.receivedMs;v.forecastIntensity=u.forecastIntensity;v.hypocenter=u.hypocenter;v.final=u.final;v.correction=u.correction;v.reliable=u.reliable;v.active=true;v.displayEligible=u.trusted&&nowEpoch>=u.reportEpoch&&nowEpoch-u.reportEpoch<=15;v.canceled=false;e->lastMs=u.receivedMs;
  r.accepted=true;r.code=ApplyCode::Applied;
  if(!u.trusted||nowEpoch<u.reportEpoch||nowEpoch-u.reportEpoch>15||!withinMs(nowMs,u.receivedMs,1000))return r;
  if(u.kind==Kind::Warning){
    const bool eligible=u.target==Target::In||(u.target==Target::Unknown&&p.unknownWarning)||(u.target==Target::Out&&p.nationwideWarning);
    if(!eligible||!p.warning||(p.night&&!p.nightWarning)||v.muted||(v.notified&&!targetAdded)||(v.pending&&!targetAdded))return r;
    r.volume=p.night?p.warningNight:p.warningDay;r.sound=r.volume?Sound::Warning:Sound::None;
  }else{
    if(activeWarning(*e)||!u.reliable||u.target!=Target::In||intensityRank(u.forecastIntensity)<p.forecastThreshold||!p.forecast||(p.night&&!p.nightForecast)||((v.notified||v.pending)&&!intensityRaised)||v.muted)return r;
    r.volume=p.night?p.forecastNight:p.forecastDay;r.sound=r.volume?Sound::Forecast:Sound::None;
  }
  if(r.sound!=Sound::None)r.notificationId=notificationKey(u);
  return r;
 }
 // Called only by the audio owner after the physical output actually starts.
 bool markStarted(const std::string& id,Kind kind,uint64_t serial,uint64_t notificationId=0){auto* e=find(id);if(!e)return false;auto& v=version(*e,kind);if(!v.active||v.canceled||v.muted||!v.pending||v.pendingSerial!=serial||(notificationId&&v.pendingNotificationId!=notificationId))return false;v.notified=true;v.notifiedSerial=serial;v.notifiedNotificationId=notificationId?notificationId:v.pendingNotificationId;v.pending=false;return true;}
 bool markRequested(const std::string& id,Kind kind,uint64_t serial,uint64_t notificationId=0){auto* e=find(id);if(!e)return false;auto& v=version(*e,kind);if(!v.seen||v.serial!=serial)return false;v.pending=true;v.pendingSerial=serial;v.pendingNotificationId=notificationId;return true;}
 bool clearPending(const std::string& id,Kind kind,uint64_t serial,uint64_t notificationId=0){auto* e=find(id);if(!e)return false;auto& v=version(*e,kind);if(!v.pending||v.pendingSerial!=serial||(notificationId&&v.pendingNotificationId!=notificationId))return false;v.pending=false;return true;}
 Selection select(int64_t nowEpoch,uint32_t nowMs,const std::string& currentId={},Kind currentKind=Kind::Warning,bool retainManual=false) const {
  Selection best,current;
  for(const auto& e:events)if(e.used){
   consider(best,e,e.warning,Kind::Warning,nowEpoch,nowMs);consider(best,e,e.forecast,Kind::Forecast,nowEpoch,nowMs);
   if(e.id==currentId){consider(current,e,e.warning,Kind::Warning,nowEpoch,nowMs);consider(current,e,e.forecast,Kind::Forecast,nowEpoch,nowMs);}
  }
  Selection selected=current.valid&&current.kind==currentKind&&retainManual?current:best;
  selected.activeCount=0;for(const auto& e:events)if(e.used&&(fresh(e.warning,e,nowEpoch,nowMs)||(fresh(e.forecast,e,nowEpoch,nowMs)&&!activeWarning(e))))++selected.activeCount;
  return selected;
 }
 Selection selectNext(int64_t nowEpoch,uint32_t nowMs,const std::string& currentId,Kind currentKind) const {
  std::array<Selection,MaxEvents*2> choices{};size_t count=0,currentIndex=0;bool found=false;
  for(const auto& e:events)if(e.used){append(choices,count,e,e.warning,Kind::Warning,nowEpoch,nowMs);append(choices,count,e,e.forecast,Kind::Forecast,nowEpoch,nowMs);}
  if(!count)return {};
  for(size_t i=0;i<count;++i)if(choices[i].eventId==currentId&&choices[i].kind==currentKind){currentIndex=i;found=true;break;}
  Selection out=choices[found?(currentIndex+1)%count:0];out.activeCount=count;return out;
 }
 private:
 static uint64_t notificationKey(const Update& u){uint64_t h=1469598103934665603ull;for(unsigned char c:u.eventId){h^=c;h*=1099511628211ull;}h^=static_cast<uint8_t>(u.kind);h*=1099511628211ull;h^=u.serial;h*=1099511628211ull;h^=static_cast<uint64_t>(u.reportEpoch);h*=1099511628211ull;h^=static_cast<uint8_t>(u.target);h*=1099511628211ull;h^=static_cast<uint8_t>(std::max(0,intensityRank(u.forecastIntensity)));return h?h:1;}
 Event* find(const std::string& id){for(auto& e:events)if(e.used&&e.id==id)return &e;return nullptr;}
 Tombstone* findTombstone(const std::string& id,Kind k){for(auto& t:tombstones)if(t.used&&t.id==id&&t.kind==k)return &t;return nullptr;}
 Tombstone* allocTombstone(uint32_t now){for(auto& t:tombstones)if(!t.used||!withinMs(now,t.receivedMs,EventTtlMs))return &t;return nullptr;}
 Event* allocEvent(uint32_t now){for(auto& e:events)if(!e.used||!withinMs(now,e.lastMs,EventTtlMs))return &e;return nullptr;}
 static Version& version(Event& e,Kind k){return k==Kind::Warning?e.warning:e.forecast;}
 static bool activeWarning(const Event& e){return e.warning.active&&!e.warning.canceled;}
 static int targetRank(Target t){return t==Target::In?2:t==Target::Unknown?1:0;}
 static bool precedes(const Selection& a,const Selection& b){if(a.kind!=b.kind)return a.kind==Kind::Warning;if(targetRank(a.target)!=targetRank(b.target))return targetRank(a.target)>targetRank(b.target);if(a.reportEpoch!=b.reportEpoch)return a.reportEpoch>b.reportEpoch;return a.eventId<b.eventId;}
 static void append(std::array<Selection,MaxEvents*2>& out,size_t& count,const Event& e,const Version& v,Kind k,int64_t now,uint32_t mono){if(!fresh(v,e,now,mono)||(k==Kind::Forecast&&activeWarning(e)))return;Selection s;s.valid=true;s.eventId=e.id;s.kind=k;s.target=v.target;s.reportEpoch=v.reportEpoch;s.receivedMs=v.receivedMs;s.intensity=v.forecastIntensity;s.hypocenter=v.hypocenter;size_t at=count;while(at>0&&!precedes(s,out[at-1])){out[at]=out[at-1];--at;}out[at]=s;++count;}
 static bool fresh(const Version& v,const Event&,int64_t now,uint32_t mono){return v.active&&v.displayEligible&&!v.canceled&&now>=v.reportEpoch&&now-v.reportEpoch<=30&&withinMs(mono,v.receivedMs,30000);}
 static void consider(Selection& best,const Event& e,const Version& v,Kind k,int64_t now,uint32_t mono){
  if(!fresh(v,e,now,mono))return;
  if(k==Kind::Forecast&&activeWarning(e))return;
  Selection candidate{true,e.id,k,v.target,v.reportEpoch,v.receivedMs,0,v.forecastIntensity,v.hypocenter};
  if(!best.valid||precedes(candidate,best)){
   best.valid=true;best.eventId=e.id;best.kind=k;best.target=v.target;best.reportEpoch=v.reportEpoch;best.receivedMs=v.receivedMs;best.intensity=v.forecastIntensity;best.hypocenter=v.hypocenter;
  }
 }
};
}
