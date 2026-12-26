#pragma once
#include "CellularPolicy.hpp"
#include <WiFi.h>
#include <atomic>
#include <lwip/sockets.h>

namespace pixovue::cellular {
struct Binding {
  LinkSnapshot link{};
  struct ifreq iface{};
  uint32_t epoch=0;
  uint32_t dns=0, backupDns=0; // Network byte order on the selected interface.
  bool allows(RequestClass request) const { return link.canFetch(request); }
};
#if PIXOVUE_CELLULAR
// Only the link worker publishes. No I/O or callbacks inside this critical section.
inline portMUX_TYPE routeMux=portMUX_INITIALIZER_UNLOCKED;
inline Binding active{};
// Time from the first closed gate, including intermediate offline states.
// The socket owner closes the previous client before the new route can publish.
struct Recovery {
  enum Step { Subscribed, FirstData, Reconciled };
  uint32_t started=0;
  uint32_t elapsed[3]{UINT32_MAX,UINT32_MAX,UINT32_MAX};
  bool active=false;
};
inline Recovery handover{};
inline void startHandover(uint32_t now, bool hadRoute) {
  portENTER_CRITICAL(&routeMux);
  if (hadRoute || !handover.active) {
    handover={};
    handover.started=now;
    handover.active=true;
  }
  portEXIT_CRITICAL(&routeMux);
}
inline Recovery recovery() {
  portENTER_CRITICAL(&routeMux);
  const auto copy=handover;
  portEXIT_CRITICAL(&routeMux);
  return copy;
}
inline std::atomic<uint32_t> epoch{1};
inline std::atomic<bool> socketActive{false}, switching{false}, wifiJoin{false};
inline std::atomic<uint32_t> successEpoch{}, failureEpoch{};
inline Binding binding() {
  portENTER_CRITICAL(&routeMux);
  const Binding result=active;
  portEXIT_CRITICAL(&routeMux);
  return result;
}
inline void publish(const Binding& next) {
  portENTER_CRITICAL(&routeMux);
  active=next;
  portEXIT_CRITICAL(&routeMux);
}
inline bool valid(uint32_t observed) {return !switching.load() && epoch.load()==observed;}
inline void recordRecovery(Recovery::Step step,uint32_t now) {
  portENTER_CRITICAL(&routeMux);
  if (!switching && handover.active && active.link.route!=Route::None &&
      handover.elapsed[step]==UINT32_MAX) handover.elapsed[step]=now-handover.started;
  portEXIT_CRITICAL(&routeMux);
}
inline bool can(RequestClass request) {
  const auto b=binding();
  return valid(b.epoch) && b.allows(request);
}
inline bool isLte(){ return binding().link.route==Route::Lte; }
inline uint32_t generation(){return epoch.load();}
#else
inline bool can(RequestClass) { return WiFi.status()==WL_CONNECTED; }
inline bool isLte(){return false;}
inline uint32_t generation(){return 0;}
inline bool valid(uint32_t){return true;}
#endif
inline bool wifiOnly(){return can(RequestClass::WifiOnly);}
inline bool light(){return can(RequestClass::LightJson);}
inline bool disaster(){return can(RequestClass::Disaster);}
inline uint32_t interval(const char* path,uint32_t previous) {
  return isLte()?requestIntervalMs(classifyRequest(path),previous):previous;
}
} // namespace pixovue::cellular
