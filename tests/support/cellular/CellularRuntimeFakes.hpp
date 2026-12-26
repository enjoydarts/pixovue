#pragma once

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "CellularPolicy.hpp"
#include "CellularGnss.hpp"
#include "CellularUsb.hpp"

using portMUX_TYPE = int;
#define portMUX_INITIALIZER_UNLOCKED 0
inline void portENTER_CRITICAL(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL(portMUX_TYPE*) {}
#include "CellularRoute.hpp"

inline constexpr int ESP_OK = 0;
inline constexpr int ESP_FAIL = -1;
inline constexpr int ESP_ERR_NVS_NOT_FOUND = 1;
inline constexpr int ESP_IPADDR_TYPE_V4 = 0;
inline constexpr int ESP_NETIF_DNS_MAIN = 0, ESP_NETIF_DNS_BACKUP = 1;
inline constexpr int ERR_OK = 0;
inline constexpr int pdTRUE = 1;
inline constexpr int pdPASS = 1;
inline constexpr int portMAX_DELAY = -1;
inline constexpr int tskNO_AFFINITY = -1;
inline constexpr unsigned MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2, MALLOC_CAP_INTERNAL = 4, MALLOC_CAP_DMA = 8;

struct FakeClock {
  uint32_t now = 0;
  std::time_t utc = 1798257600;
};
struct esp_netif_obj {
  char name[6]{};
  uint32_t ip = 0;
  uint32_t dns = 0, backup = 0;
};
struct esp_netif_ip_info_t { struct { uint32_t addr = 0; } ip; };
struct esp_netif_dns_info_t {
  struct {
    struct { struct { uint32_t addr = 0; } ip4; } u_addr;
    int type = ESP_IPADDR_TYPE_V4;
  } ip;
};
struct FakeQueue {
  size_t capacity, itemSize;
  std::deque<std::vector<unsigned char>> items;
};
using QueueHandle_t = FakeQueue*;
using TaskHandle_t = void*;
using nvs_handle_t = int;
inline constexpr int NVS_READONLY = 0, NVS_READWRITE = 1;

namespace cellular_test {
using Usb = pixovue::d1001::CellularUsb;
struct UsbWork {
  Usb::Operation op = Usb::Operation::None;
  uint32_t id = 0;
  Usb::AtCommand at = Usb::AtCommand::GpsState;
  bool allowDial = false;
};
struct Fakes {
  FakeClock clock{};
  Usb::Snapshot modem{};
  esp_netif_t wifi{"st0", 0, 0x01010101};
  esp_netif_t ppp{"pp0", 0, 0x08080808};
  esp_netif_t* defaultNetif = nullptr;
  std::vector<esp_netif_t*> routeChanges;
  std::vector<std::unique_ptr<FakeQueue>> queues;
  std::vector<UsbWork> usbHistory;
  std::optional<UsbWork> pending;
  std::optional<Usb::Completion> completed;
  std::vector<unsigned char> storedUsage, stagedUsage;
  unsigned cancellations = 0, dnsClears = 0, nvsWrites = 0;
  bool failNvsWrites = false;
};
inline Fakes fake{};

inline void reset() {
  fake = Fakes{};
  wifiConnected = false;
  using namespace pixovue::cellular;
  active = {};
  epoch = 1;
  socketActive = switching = wifiJoin = false;
  successEpoch = failureEpoch = 0;
}

inline bool usbSubmit(Usb::Operation op, uint32_t id, Usb::AtCommand at = Usb::AtCommand::GpsState,
                      bool allowDial = false) {
  if (fake.pending || fake.completed) return false;
  fake.pending = UsbWork{op, id, at, allowDial};
  fake.usbHistory.push_back(*fake.pending);
  return true;
}

inline void usbComplete(Usb::Result result, std::string_view response = {}, int16_t cme = -1,
                        std::optional<uint32_t> generation = std::nullopt) {
  assert(fake.pending && !fake.completed);
  const auto work = *fake.pending;
  fake.pending.reset();
  Usb::Completion done{};
  done.id = work.id;
  done.generation = generation.value_or(fake.modem.generation);
  done.operation = work.op;
  done.atCommand = work.at;
  done.result = result;
  done.cmeError = cme;
  assert(response.size() < sizeof done.response);
  if (!response.empty()) std::memcpy(done.response, response.data(), response.size());
  fake.completed = done;
}

inline unsigned requests(Usb::Operation op) {
  return static_cast<unsigned>(std::count_if(fake.usbHistory.begin(), fake.usbHistory.end(),
      [op](const UsbWork& work) { return work.op == op; }));
}

inline void setWifi(uint32_t ip) {
  wifiConnected = ip != 0;
  fake.wifi.ip = ip;
}

}  // namespace cellular_test

inline uint32_t millis() { return cellular_test::fake.clock.now; }
inline std::time_t time(std::nullptr_t) { return cellular_test::fake.clock.utc; }
inline uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 1024; }
inline uint32_t heap_caps_get_minimum_free_size(unsigned) { return 32768; }
inline uint32_t heap_caps_get_largest_free_block(unsigned) { return 16384; }
inline int pdMS_TO_TICKS(int ms) { return ms; }
inline void vTaskDelay(int) { assert(false && "drive tick directly in host tests"); }
inline int xTaskCreatePinnedToCore(void (*)(void*), const char*, unsigned, void*, int, TaskHandle_t* task, int) {
  *task = &cellular_test::fake;
  return pdPASS;
}
inline int xTaskCreatePinnedToCoreWithCaps(void (*callback)(void*), const char* name, unsigned bytes,
    void* arg, int priority, TaskHandle_t* task, int core, unsigned) {
  return xTaskCreatePinnedToCore(callback, name, bytes, arg, priority, task, core);
}

inline QueueHandle_t xQueueCreate(size_t capacity, size_t itemSize) {
  auto queue = std::make_unique<FakeQueue>(FakeQueue{capacity, itemSize, {}});
  auto* handle = queue.get();
  cellular_test::fake.queues.push_back(std::move(queue));
  return handle;
}
inline int xQueueSend(QueueHandle_t queue, const void* data, int) {
  if (queue->items.size() >= queue->capacity) return 0;
  const auto* bytes = static_cast<const unsigned char*>(data);
  queue->items.emplace_back(bytes, bytes + queue->itemSize);
  return pdTRUE;
}
inline int xQueueReceive(QueueHandle_t queue, void* data, int) {
  if (queue->items.empty()) return 0;
  std::memcpy(data, queue->items.front().data(), queue->itemSize);
  queue->items.pop_front();
  return pdTRUE;
}
inline int xQueueOverwrite(QueueHandle_t queue, const void* data) {
  assert(queue->capacity == 1);
  queue->items.clear();
  return xQueueSend(queue, data, 0);
}

inline esp_netif_t* esp_netif_get_handle_from_ifkey(const char* key) {
  return std::string_view(key) == "WIFI_STA_DEF" ? &cellular_test::fake.wifi : nullptr;
}
inline int esp_netif_get_ip_info(esp_netif_t* iface, esp_netif_ip_info_t* info) {
  info->ip.addr = iface->ip;
  return ESP_OK;
}
inline int esp_netif_get_netif_impl_name(esp_netif_t* iface, char* name) {
  std::strcpy(name, iface->name);
  return ESP_OK;
}
inline int esp_netif_get_dns_info(esp_netif_t* iface, int slot, esp_netif_dns_info_t* info) {
  info->ip.u_addr.ip4.addr = slot == ESP_NETIF_DNS_MAIN ? iface->dns : iface->backup;
  return ESP_OK;
}
inline int esp_netif_set_default_netif(esp_netif_t* iface) {
  cellular_test::fake.defaultNetif = iface;
  cellular_test::fake.routeChanges.push_back(iface);
  return ESP_OK;
}
inline int tcpip_callback_wait(void (*callback)(void*), void* arg) {
  callback(arg);
  return ERR_OK;
}
inline void dns_clear_cache() { ++cellular_test::fake.dnsClears; }

inline int nvs_open(const char*, int mode, nvs_handle_t* handle) {
  if (mode == NVS_READONLY && cellular_test::fake.storedUsage.empty()) return ESP_ERR_NVS_NOT_FOUND;
  *handle = mode;
  return ESP_OK;
}
inline int nvs_get_blob(nvs_handle_t, const char*, void* data, size_t* size) {
  auto& source = cellular_test::fake.storedUsage;
  if (source.size() > *size) return ESP_FAIL;
  std::memcpy(data, source.data(), source.size());
  *size = source.size();
  return ESP_OK;
}
inline int nvs_set_blob(nvs_handle_t, const char*, const void* data, size_t size) {
  if (cellular_test::fake.failNvsWrites) return ESP_FAIL;
  const auto* bytes = static_cast<const unsigned char*>(data);
  cellular_test::fake.stagedUsage.assign(bytes, bytes + size);
  return ESP_OK;
}
inline int nvs_commit(nvs_handle_t) {
  auto& fake = cellular_test::fake;
  fake.storedUsage = fake.stagedUsage;
  ++fake.nvsWrites;
  return ESP_OK;
}
inline void nvs_close(nvs_handle_t) {}

namespace pixovue {
struct SettingsStore {
  cellular::Credentials loadCellularCredentials() const { return {}; }
};
}  // namespace pixovue

namespace pixovue::d1001 {
inline bool CellularUsb::requestEnumerate(uint32_t id) { return cellular_test::usbSubmit(Operation::Enumerate, id); }
inline bool CellularUsb::requestProbe(uint32_t id) { return cellular_test::usbSubmit(Operation::Probe, id); }
inline bool CellularUsb::requestSim(uint32_t id) { return cellular_test::usbSubmit(Operation::Sim, id); }
inline bool CellularUsb::requestStart(uint32_t id, const Credentials& credentials) {
  return cellular_test::usbSubmit(Operation::Start, id, AtCommand::GpsState, credentials.allowDial);
}
inline bool CellularUsb::requestStop(uint32_t id) { return cellular_test::usbSubmit(Operation::Stop, id); }
inline bool CellularUsb::requestPowerOff(uint32_t id) { return cellular_test::usbSubmit(Operation::PowerOff, id); }
inline bool CellularUsb::requestAt(uint32_t id, AtCommand command) {
  return cellular_test::usbSubmit(Operation::At, id, command);
}
inline void CellularUsb::cancel() { ++cellular_test::fake.cancellations; }
inline bool CellularUsb::takeCompletion(Completion& completion) {
  auto& ready = cellular_test::fake.completed;
  if (!ready) return false;
  completion = *ready;
  ready.reset();
  return true;
}
inline CellularUsb::Snapshot CellularUsb::snapshot() const { return cellular_test::fake.modem; }
inline esp_netif_t* CellularUsb::netif() const { return &cellular_test::fake.ppp; }
}  // namespace pixovue::d1001

namespace pixovue::cellular {
struct ProbeTarget { char host[161]{}; uint16_t port = 443; };
struct ProbeJob {
  ProbeTicket ticket{};
  struct ifreq iface{};
  uint32_t dns = 0, backup = 0;
  ProbeTarget targets[2]{};
  bool trusted = false;
};
struct ProbeAnswer { ProbeTicket ticket{}; ProbeResult result{}; bool bound = false, independent = false; };
inline bool makeProbeTarget(const char* origin, ProbeTarget& target) {
  target = {};
  if (!origin || !lteAllowsOrigin(origin)) return false;
  const auto url = std::string_view(origin).substr(8);
  const auto host = url.substr(0, url.find_first_of(":/"));
  if (host.size() >= sizeof target.host) return false;
  std::memcpy(target.host, host.data(), host.size());
  return true;
}
inline ProbeAnswer runProbe(const ProbeJob&) {
  assert(false && "inject probe answers in host tests");
  return {};
}
}  // namespace pixovue::cellular
