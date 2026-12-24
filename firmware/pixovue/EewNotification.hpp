#pragma once
#include <array>
#include <cstdint>

namespace pixovue::eew {
enum class Delivery : uint8_t { Empty, Requested, Queued, Starting, Started, Completed, Failed, Interrupted, Expired, Canceled, Unknown, Coalesced };
struct Intent {
 uint64_t id=0,serial=0;
 uint32_t requestedMs=0,requestDeadlineMs=0,deadlineMs=0;
 uint8_t priority=0;
 Delivery state=Delivery::Empty;
 bool used=false,startedEver=false;
};
struct DeliveryCounts { uint32_t requested=0,queued=0,starting=0,started=0,completed=0,failed=0,expired=0,interrupted=0,unknown=0,coalesced=0,canceled=0; };

class NotificationState {
 public:
  static constexpr size_t Capacity=64;
  static constexpr uint32_t StartWindowMs=1000,PlaybackWindowMs=30000;
  std::array<Intent,Capacity> intents{};
  DeliveryCounts counts{};
  bool request(uint64_t,uint64_t,uint32_t,uint8_t=0);
  bool queued(uint64_t,uint32_t);
  bool starting(uint64_t,uint32_t);
  bool retry(uint64_t,uint32_t);
  bool started(uint64_t,uint32_t);
  bool completed(uint64_t);
  bool failed(uint64_t);
  bool interrupted(uint64_t);
  bool canceled(uint64_t);
  bool unknown(uint64_t);
  bool coalesced(uint64_t);
  bool expire(uint64_t,uint32_t);
  const Intent* get(uint64_t) const;
 private:
  static bool due(uint32_t,uint32_t);
  Intent* find(uint64_t);
  Intent* slot(uint32_t);
  bool transition(uint64_t,Delivery,Delivery,uint32_t);
  bool terminal(uint64_t,Delivery,uint32_t&);
};
inline bool NotificationState::due(uint32_t now,uint32_t deadline){return static_cast<int32_t>(now-deadline)>=0;}
inline Intent* NotificationState::find(uint64_t id){for(auto& intent:intents)if(intent.used&&intent.id==id)return &intent;return nullptr;}
inline Intent* NotificationState::slot(uint32_t now){for(auto& intent:intents)if(!intent.used||(intent.state!=Delivery::Requested&&intent.state!=Delivery::Queued&&intent.state!=Delivery::Starting&&intent.state!=Delivery::Started&&due(now,intent.deadlineMs)))return &intent;return nullptr;}
inline bool NotificationState::request(uint64_t id,uint64_t serial,uint32_t now,uint8_t priority){
 if(!id||find(id))return false;
 auto* intent=slot(now);if(!intent)return false;
 *intent=Intent{id,serial,now,now+StartWindowMs,now+StartWindowMs,priority,Delivery::Requested,true,false};++counts.requested;return true;
}
inline bool NotificationState::queued(uint64_t id,uint32_t now){return transition(id,Delivery::Requested,Delivery::Queued,now);}
inline bool NotificationState::starting(uint64_t id,uint32_t now){
 auto* intent=find(id);if(!intent||intent->state!=Delivery::Queued)return false;
 if(due(now,intent->requestDeadlineMs)){intent->state=Delivery::Expired;++counts.expired;return false;}
 intent->state=Delivery::Starting;++counts.starting;return true;
}
inline bool NotificationState::retry(uint64_t id,uint32_t now){
 auto* intent=find(id);if(!intent||intent->state!=Delivery::Failed||intent->startedEver||due(now,intent->requestDeadlineMs))return false;
 intent->state=Delivery::Requested;++counts.requested;return true;
}
inline bool NotificationState::started(uint64_t id,uint32_t now){
 auto* intent=find(id);if(!intent||(intent->state!=Delivery::Requested&&intent->state!=Delivery::Queued&&intent->state!=Delivery::Starting))return false;
 if(due(now,intent->requestDeadlineMs)){intent->state=Delivery::Expired;++counts.expired;return false;}
 intent->state=Delivery::Started;intent->startedEver=true;intent->deadlineMs=now+PlaybackWindowMs;++counts.started;return true;
}
inline bool NotificationState::completed(uint64_t id){auto* intent=find(id);if(!intent||intent->state!=Delivery::Started)return false;intent->state=Delivery::Completed;++counts.completed;return true;}
inline bool NotificationState::failed(uint64_t id){
 auto* intent=find(id);if(!intent||(intent->state!=Delivery::Requested&&intent->state!=Delivery::Queued&&intent->state!=Delivery::Starting&&intent->state!=Delivery::Started))return false;
 intent->state=Delivery::Failed;++counts.failed;return true;
}
inline bool NotificationState::interrupted(uint64_t id){auto* intent=find(id);if(!intent||intent->state!=Delivery::Started)return false;intent->state=Delivery::Interrupted;++counts.interrupted;return true;}
inline bool NotificationState::canceled(uint64_t id){
 auto* intent=find(id);if(!intent||(intent->state!=Delivery::Requested&&intent->state!=Delivery::Queued&&intent->state!=Delivery::Starting))return false;
 intent->state=Delivery::Canceled;++counts.canceled;return true;
}
inline bool NotificationState::unknown(uint64_t id){return terminal(id,Delivery::Unknown,counts.unknown);}
inline bool NotificationState::coalesced(uint64_t id){return terminal(id,Delivery::Coalesced,counts.coalesced);}
inline bool NotificationState::expire(uint64_t id,uint32_t now){
 auto* intent=find(id);if(!intent||!due(now,intent->deadlineMs)||(intent->state!=Delivery::Requested&&intent->state!=Delivery::Queued&&intent->state!=Delivery::Starting&&intent->state!=Delivery::Started))return false;
 intent->state=Delivery::Expired;++counts.expired;return true;
}
inline const Intent* NotificationState::get(uint64_t id)const{for(const auto& intent:intents)if(intent.used&&intent.id==id)return &intent;return nullptr;}
inline bool NotificationState::transition(uint64_t id,Delivery from,Delivery to,uint32_t now){
 auto* intent=find(id);if(!intent||intent->state!=from)return false;
 if(due(now,intent->requestDeadlineMs)){intent->state=Delivery::Expired;++counts.expired;return false;}
 intent->state=to;++counts.queued;return true;
}
inline bool NotificationState::terminal(uint64_t id,Delivery to,uint32_t& count){
 auto* intent=find(id);if(!intent||intent->state==Delivery::Completed||intent->state==Delivery::Failed||intent->state==Delivery::Interrupted||intent->state==Delivery::Expired||intent->state==Delivery::Canceled||intent->state==Delivery::Unknown||intent->state==Delivery::Coalesced)return false;
 intent->state=to;++count;return true;
}
}
