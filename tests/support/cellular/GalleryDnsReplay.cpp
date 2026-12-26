#include <atomic>
#include <cassert>
#include <functional>
#include <vector>
#include "CellularPolicy.hpp"
#include "CellularDns.hpp"
#define PX_TIME(x)
#define PX_DIAG(x)
#define pdMS_TO_TICKS(x) (x)
#define pdTRUE 1
using esp_http_client_method_t = int;
static bool locked=false;
static std::function<void()> onLease;
static int millis(){return 0;}
struct Backend {
  bool called=false;
  unsigned calls=0;
  uint32_t galleryIp=0;
};
static Backend backend;
namespace pixovue::cellular {
struct Binding { LinkSnapshot link; int iface; uint32_t epoch, dns, backupDns; };
static Binding current{};
static bool switching=false;
static Binding binding(){return current;}
static bool valid(uint32_t n){return !switching && current.epoch==n;}
static bool can(RequestClass type){return valid(current.epoch)&&current.link.canFetch(type);}
static uint32_t generation(){return current.epoch;}
static uint32_t failureEpoch=0, successEpoch=0;
struct ProbeJob { int targets[2]; int iface; };
static bool makeProbeTarget(const char*,int&){return true;}
namespace probe {
static std::vector<uint32_t> attempts;
static std::function<dns::Result(bool&,uint32_t)> replies;
static dns::Result resolveOn(const ProbeJob& job,int,bool& bound,uint32_t address) {
  assert(job.iface==71 && !locked);
  attempts.push_back(address);
  return replies(bound,address);
}
}
}
namespace cellular=pixovue::cellular;
namespace miruba {
enum class FetchError { None, Network, Timeout, Deferred, Protocol };
static FetchError backendResult=FetchError::None;
namespace transport { enum class ContentMode { Json }; }
struct DeviceConfig { const char* origin=nullptr; };
struct ConditionalFetch {};
struct FetchResult { FetchError error=FetchError::Network; int status=0; };
static FetchResult fetchApi(const DeviceConfig&,const char* path,int,uint8_t*,size_t,int,
    transport::ContentMode,char*,const std::atomic<bool>*,ConditionalFetch,uint32_t galleryAddress) {
  assert(locked);
  ++backend.calls;
  backend.called=true;
  if (cellular::classifyRequest(path)==cellular::RequestClass::Gallery) backend.galleryIp=galleryAddress;
  return {backendResult,backendResult==FetchError::None ? 200 : 0};
}
}
struct App {
  std::atomic<bool> galleryForeground_{true},galleryRequestCancel_{false},night_{false},ambientAuthBlocked_{false},
    eewApiPriority_{false},otaBusy_{false};
  std::atomic<uint32_t> ambientGeneration_{0},homePermissionGeneration_{0},ambientEnabledMask_{0};
  cellular::GalleryLteRetry galleryLteRetry_{};
  int apiMutex_=1;
  static int takeMutex(int,int){if(onLease)onLease(); if(locked)return 0; locked=true; return 1;}
  struct ApiLease { explicit ApiLease(App&){} ~ApiLease(){locked=false;} };
#include "GalleryMethodsUnderTest.hpp"
};
using E=miruba::FetchError;
using S=cellular::dns::Status;
constexpr auto gallery="/v1/pixovue/scenes/gallery";
constexpr auto disaster="/v1/pixovue/dmdata/socket";
static void reset(){
  cellular::current={};
  cellular::current.link.route=cellular::Route::Lte;
  cellular::current.link.state=cellular::LinkState::Ready;
  cellular::current.iface=71; cellular::current.epoch=9; cellular::current.dns=101; cellular::current.backupDns=102;
  cellular::switching=false; cellular::failureEpoch=cellular::successEpoch=0;
  backend={}; miruba::backendResult=E::None; onLease={}; cellular::probe::attempts.clear();
}
int main(){
  uint8_t output[1]{};
  const auto queue=[&](App& app,const char* path,bool prefetch=false) {
    return app.fetchApiGated({},path,0,output,1,5000,miruba::transport::ContentMode::Json,
                             nullptr,false,nullptr,{},0,0,0,prefetch).error;
  };
  reset();
  App hidden;
  cellular::probe::replies=[](bool&,uint32_t)->cellular::dns::Result { assert(false); return {}; };
  hidden.galleryForeground_=false;
  assert(queue(hidden,gallery)==E::Deferred && !backend.called && cellular::probe::attempts.empty());
  hidden.galleryForeground_=true;
  assert(queue(hidden,gallery,true)==E::Deferred && !backend.called && cellular::probe::attempts.empty());

  reset();
  App leaveDuringDns;
  cellular::probe::replies=[&](bool& bound,uint32_t) {
    bound=true;
    leaveDuringDns.galleryForeground_=false;
    return cellular::dns::Result{S::Address,0x08080808};
  };
  assert(queue(leaveDuringDns,gallery)==E::Deferred && !backend.called);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101}));

  reset();
  App leaveBeforeHttp;
  cellular::probe::replies=[](bool& bound,uint32_t) { bound=true; return cellular::dns::Result{S::Address,0x08080808}; };
  onLease=[&] {leaveBeforeHttp.galleryForeground_=false;};
  assert(queue(leaveBeforeHttp,gallery)==E::Deferred && !backend.called && !locked);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101}));

  reset();
  App prefetchDuringHandover;
  cellular::current.link.route=cellular::Route::Wifi;
  onLease=[] {cellular::current.link.route=cellular::Route::Lte; ++cellular::current.epoch;};
  assert(queue(prefetchDuringHandover,gallery,true)==E::Deferred && !backend.called && !locked);
  assert(cellular::probe::attempts.empty());

  reset();
  App fallback;
  cellular::probe::replies=[](bool& bound,uint32_t server){bound=true; return server==101 ? cellular::dns::Result{} : cellular::dns::Result{S::Address,0x08080808};};
  assert(queue(fallback,gallery)==E::None);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101,102})&&backend.galleryIp==0x08080808);
  reset();
  App blackhole;
  cellular::probe::replies=[](bool& bound,uint32_t){bound=true; return cellular::dns::Result{};};
  assert(queue(blackhole,gallery)==E::Network && !backend.called && cellular::failureEpoch==0);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101,102}));
  reset();
  App urgent;
  cellular::probe::replies=[&](bool& bound,uint32_t){bound=true;urgent.eewApiPriority_=true;urgent.galleryRequestCancel_=true;
    assert(urgent.fetchApiGated({},disaster,0,output,1,5000,miruba::transport::ContentMode::Json,nullptr,true).error==E::None);
    return cellular::dns::Result{};
  };
  assert(queue(urgent,gallery)==E::Deferred && backend.calls==1 && cellular::failureEpoch==0);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101}));
  reset();
  App stale;
  cellular::probe::replies=[](bool& bound,uint32_t){bound=true; ++cellular::current.epoch; return cellular::dns::Result{S::Address,0x08080808};};
  assert(queue(stale,gallery)==E::Deferred && !backend.called);
  reset();
  App staleBackup;
  cellular::probe::replies=[](bool& bound,uint32_t server){bound=true;if(server==101)return cellular::dns::Result{}; ++cellular::current.epoch;return cellular::dns::Result{S::Address,0x08080808};};
  assert(queue(staleBackup,gallery)==E::Deferred && !backend.called);
  reset();
  App lease;
  cellular::probe::replies=[](bool& bound,uint32_t){bound=true; return cellular::dns::Result{S::Address,0x08080808};};
  onLease=[] {++cellular::current.epoch;};
  assert(queue(lease,gallery)==E::Deferred && !backend.called && !locked);
  reset();
  App duplicate;
  cellular::current.backupDns=101;
  cellular::probe::replies=[](bool& bound,uint32_t){bound=true; return cellular::dns::Result{};};
  assert(queue(duplicate,gallery)==E::Network);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101}));
  reset();
  App unbound;
  cellular::probe::replies=[](bool& bound,uint32_t) { bound=false; return cellular::dns::Result{S::Address,0x08080808}; };
  assert(queue(unbound,gallery)==E::Network && !backend.called);
  assert((cellular::probe::attempts==std::vector<uint32_t>{101}));

  for(auto status:{S::NoAddress,S::PrivateAddress}){
    reset();App negative;
    cellular::probe::replies=[&](bool& bound,uint32_t){bound=true;return cellular::dns::Result{status,0};};
    assert(queue(negative,gallery)==E::Network && !backend.called);
    assert((cellular::probe::attempts==std::vector<uint32_t>{101}));
  }
  reset();
  App reports;
  cellular::probe::replies=[](bool& bound,uint32_t){bound=true;return cellular::dns::Result{S::Address,0x08080808};};
  miruba::backendResult=E::Timeout;
  assert(queue(reports,gallery)==E::Timeout && cellular::failureEpoch==0);
  assert(queue(reports,"/v1/pixovue/scenes/weather")==E::Timeout && cellular::failureEpoch==9);
}
