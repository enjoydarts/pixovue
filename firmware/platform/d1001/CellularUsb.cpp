#include "CellularUsb.hpp"

#if PIXOVUE_CELLULAR && !defined(PIXOVUE_FIXTURE)

#include <algorithm>
#include <atomic>
#include <cstdio>
#include "esp32_p4_re_terminal_d1001.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_netif_ppp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "lwip/priv/tcpip_priv.h"
#include "netif/ppp/ppp.h"
#include "usb/usb_host.h"
#if PIXOVUE_EC21J_TEST_ONLY
#include "CellularGsv.hpp"
#endif

extern "C" esp_err_t bsp_pixovue_lte_set_level(uint32_t mask, uint8_t level);

namespace pixovue::d1001 {
namespace {

using Usb = CellularUsb;
using Result = Usb::Result;
using Operation = Usb::Operation;
using Terminal = cellular_usb::Terminal;

constexpr size_t bulkBytes = 2048;
constexpr uint32_t usbWaitMs = 20000;
constexpr uint32_t atWaitMs = 2500;
constexpr uint32_t portQuietMs = 300;
constexpr uint32_t pppPollMs = 200;
constexpr uint32_t radioWaitMs = 750;
constexpr uint32_t radioPollMs = 5000;
constexpr uint32_t radioStaleMs = 15000;
// The pinned lwIP allows two six-second LCP termination intervals.
constexpr uint32_t pppStopMs = 13000;

uint32_t millisNow() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

bool reached(uint32_t deadline) {
  return cellular_usb::deadlineReached(millisNow(), deadline);
}

void wipe(void* value, size_t length) {
  auto* bytes = static_cast<volatile unsigned char*>(value);
  while (length--) *bytes++ = 0;
}

bool ec21jIdentity(std::string_view model, std::string_view revision) {
  constexpr std::string_view label = "Revision:";
  if (revision.substr(0, label.size()) == label) revision.remove_prefix(label.size());
  model = cellular_usb::trim(model);
  revision = cellular_usb::trim(revision);
  return (model == "EC21" || model.substr(0, 5) == "EC21J") && revision.substr(0, 5) == "EC21J";
}

struct PppObservation : tcpip_api_call_data {
  esp_netif_t* interface = nullptr;
  bool dead = false, ipv4 = false;
  int error = PPPERR_NONE;
};

err_t observeOnTcpip(tcpip_api_call_data* data) {
  auto& observation = *static_cast<PppObservation*>(data);
  // In the pinned SDK ppp_new attaches its PCB as the lwIP netif state.
  const auto* interface = static_cast<const netif*>(esp_netif_get_netif_impl(observation.interface));
  if (!interface || !interface->state) return ERR_IF;
  const auto& pcb = *static_cast<const ppp_pcb*>(interface->state);
  observation.dead = pcb.phase == PPP_PHASE_DEAD;
  observation.ipv4 = pcb.phase == PPP_PHASE_RUNNING && pcb.if4_up &&
                     !ip4_addr_isany_val(*netif_ip4_addr(interface));
  observation.error = pcb.err_code;
  return ERR_OK;
}

template <size_t N>
void copy(char (&destination)[N], std::string_view source) {
  const size_t length = std::min(source.size(), N - 1);
  if (length) std::memcpy(destination, source.data(), length);
  destination[length] = 0;
}

struct Request {
  uint32_t id = 0, cancellation = 0;
  Operation operation = Operation::None;
  Usb::AtCommand atCommand = Usb::AtCommand::GpsState;
  Usb::Credentials credentials{};
};

struct Transfer {
  usb_transfer_t* handle = nullptr;
  cellular_usb::TransferState state{};
};

struct Port {
  Transfer rx{}, tx{};
  cellular_usb::LineReader lines{};
  uint32_t resumeAt = 0;
  uint8_t number = 0, in = 0, out = 0;
  bool claimed = false, fault = false, quarantine = false;
};

struct Reply {
  Terminal result = Terminal::None;
  int cmeError = -1;
  bool identity = false;
  int identityFormat = 0;
  std::string_view prefix{};
  char body[384]{};
};

struct State {
  portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
  TaskHandle_t worker = nullptr;
  bool launching = false, pending = false, working = false, completed = false;
  std::atomic<uint32_t> cancellation{0};
  Request request{};
  Usb::Completion completion{};
  Usb::Snapshot published{}, live{};
  bool hostInstalled = false, gone = false, closing = false, haltIssued = false;
  usb_host_client_handle_t client = nullptr;
  usb_device_handle_t device = nullptr;
  Port at{}, modem{};
#if PIXOVUE_EC21J_TEST_ONLY
  // Kept separate from AT and PPP. There is deliberately no TX transfer on IF1.
  Transfer nmea{};
  cellular_usb::GsvMonitor sky{};
  bool nmeaClaimed = false, nmeaStopping = false, nmeaFlushed = false;
#endif
  Reply reply{};
  Port* active = nullptr;
  uint32_t activeCancellation = 0;
  enum class ModemMode : uint8_t { Command, Dialling, Data, AwaitCarrier };
  ModemMode modemMode = ModemMode::Command;
  bool dialLineEnding = false, packetTx = false;
  size_t rxOffset = 0;
  uint32_t countersAt = 0;
  std::atomic<esp_netif_t*> ppp{nullptr};
  RingbufHandle_t packets = nullptr;
  cellular_usb::TransmitGate transmitGate{};
  uint32_t pppPolledAt = 0;
  bool gotIp = false, pppDead = true, pppStopping = false;
  int pppError = PPPERR_NONE;
  Usb::Credentials sessionCredentials{};
  enum class RadioQuery : uint8_t { Registration, Signal, Operator };
  RadioQuery radioQuery = RadioQuery::Registration;
  bool radioPolled = false;
  uint32_t radioPolledAt = 0, signalAt = 0, operatorAt = 0;

  void publish() {
    portENTER_CRITICAL(&lock);
    published = live;
    portEXIT_CRITICAL(&lock);
  }

  bool cancelled() const { return cancellation.load() != activeCancellation; }

  bool clearRadio() {
    const bool changed = live.signal >= 0 || live.operatorName[0];
    live.signal = -1;
    live.operatorName[0] = 0;
    radioQuery = RadioQuery::Registration;
    radioPolled = false;
    return changed;
  }

  bool expireRadio(uint32_t now) {
    bool changed = false;
    if (live.signal >= 0 && now - signalAt >= radioStaleMs) {
      live.signal = -1;
      changed = true;
    }
    if (live.operatorName[0] && now - operatorAt >= radioStaleMs) {
      live.operatorName[0] = 0;
      changed = true;
    }
    return changed;
  }

  static void transferComplete(usb_transfer_t* handle) {
    auto& transfer = *static_cast<Transfer*>(handle->context);
    transfer.state.complete();
  }

  static void clientEvent(const usb_host_client_event_msg_t* event, void* context) {
    auto& state = *static_cast<State*>(context);
    if (event->event == USB_HOST_CLIENT_EVENT_DEV_GONE && event->dev_gone.dev_hdl == state.device)
      state.gone = true;
  }

  static void hostLoop(void*) {
    while (true) {
      uint32_t flags = 0;
      if (usb_host_lib_handle_events(portMAX_DELAY, &flags) != ESP_OK) vTaskDelay(1);
    }
  }

  bool startHost() {
    if (!hostInstalled) {
      const usb_host_config_t config{};
      if (usb_host_install(&config) != ESP_OK) return false;
      if (xTaskCreate(hostLoop, "pixovue-usb", 4096, nullptr, 3, nullptr) != pdPASS) {
        usb_host_uninstall();
        return false;
      }
      hostInstalled = true;
    }
    if (client) return true;
    usb_host_client_config_t config{};
    config.max_num_event_msg = 8;
    config.async.client_event_callback = clientEvent;
    config.async.callback_arg = this;
    return usb_host_client_register(&config, &client) == ESP_OK;
  }

  void openDevice() {
    if (!live.powered || device) return;
    uint8_t addresses[4]{};
    int count = 0;
    if (usb_host_device_addr_list_fill(4, addresses, &count) != ESP_OK || count != 1 ||
        usb_host_device_open(client, addresses[0], &device) != ESP_OK) return;
    live.descriptor = {};
    live.enumerated = true;
    ++live.generation;
    const usb_device_desc_t* identity = nullptr;
    const usb_config_desc_t* config = nullptr;
    if (usb_host_get_device_descriptor(device, &identity) == ESP_OK && identity) {
      live.descriptor.vid = identity->idVendor;
      live.descriptor.pid = identity->idProduct;
      if (usb_host_get_active_config_descriptor(device, &config) == ESP_OK && config)
        live.descriptor = cellular_usb::parseDescriptor(identity->idVendor, identity->idProduct,
            reinterpret_cast<const uint8_t*>(config), config->wTotalLength);
    }
    publish();
  }

  bool failTransfer(Usb::TransferStep step, int32_t error) {
    live.usbStep = step;
    live.usbError = error;
    return false;
  }

  bool allocate(Transfer& transfer, uint8_t address) {
    const auto error = usb_host_transfer_alloc(bulkBytes, 0, &transfer.handle);
    if (error != ESP_OK) return failTransfer(Usb::TransferStep::Allocate, error);
    transfer.handle->device_handle = device;
    transfer.handle->bEndpointAddress = address;
    transfer.handle->context = &transfer;
    transfer.handle->callback = transferComplete;
    return true;
  }

  bool submit(Transfer& transfer, size_t length) {
    if (!transfer.state.submit()) return failTransfer(Usb::TransferStep::Submit, ESP_ERR_INVALID_STATE);
    transfer.handle->num_bytes = length;
    const auto error = usb_host_transfer_submit(transfer.handle);
    if (error == ESP_OK) return true;
    transfer.state.rejected();
    return failTransfer(Usb::TransferStep::Submit, error);
  }

  bool claim(Port& port, uint8_t number) {
    if (port.claimed) {
      if (!port.fault) return true;
      if (live.pppStarted || pppStopping || port.rx.state.pending() || port.tx.state.pending() ||
          !release(port)) return false;
      if (&port == &modem) {
        packetTx = dialLineEnding = false;
        rxOffset = 0;
      }
    }
    const auto* interface = live.descriptor.find(number);
    if (!interface) return failTransfer(Usb::TransferStep::Claim, ESP_ERR_NOT_FOUND);
    const auto error = usb_host_interface_claim(client, device, number, 0);
    if (error != ESP_OK) return failTransfer(Usb::TransferStep::Claim, error);
    port.claimed = true;
    port.number = number;
    port.in = interface->in.address;
    port.out = interface->out.address;
    const bool opened = allocate(port.rx, port.in) && allocate(port.tx, port.out) && submit(port.rx, bulkBytes);
    if (opened) port.tx.handle->flags = USB_TRANSFER_FLAG_ZERO_PACK;
    else {
      port.fault = true;
      release(port);
    }
    return opened;
  }

  static esp_err_t transmit(void* context, void* buffer, size_t length) {
    auto& state = *static_cast<State*>(context);
    const bool queued = state.transmitGate.enqueue(length, bulkBytes, [&](uint32_t generation) {
      void* item = nullptr;
      if (xRingbufferSendAcquire(state.packets, &item, sizeof(generation) + length, 0) != pdTRUE) return false;
      auto* bytes = static_cast<uint8_t*>(item);
      std::memcpy(bytes, &generation, sizeof(generation));
      std::memcpy(bytes + sizeof(generation), buffer, length);
      return xRingbufferSendComplete(state.packets, item) == pdTRUE;
    });
    return queued ? ESP_OK : ESP_FAIL;
  }

  bool observePpp(bool force = false) {
    if (!ppp.load()) return true;
    const uint32_t now = millisNow();
    if (!force && now - pppPolledAt < pppPollMs) return true;
    pppPolledAt = now;
    PppObservation observation{};
    observation.interface = ppp.load();
    // Read actual state in the TCP/IP core. The SDK event queue can drop events
    // and its PPP notifications do not carry a connection generation.
    if (tcpip_api_call(observeOnTcpip, &observation) != ERR_OK) {
      gotIp = false;
      return false;
    }
    pppDead = observation.dead;
    gotIp = live.pppStarted && !pppStopping && observation.ipv4;
    if (live.pppStarted && !pppStopping && pppDead && pppError == PPPERR_NONE)
      pppError = observation.error == PPPERR_NONE ? PPPERR_CONNECT : observation.error;
    if (pppStopping && pppDead) {
      pppStopping = false;
      live.pppStarted = live.pppOnline = false;
      transmitGate.enable(false);
      discardPackets();
      clearAuth();
      publish();
    }
    return true;
  }

  void beginPppStop() {
    if (pppStopping || !live.pppStarted) return;
    pppStopping = true;
    live.pppOnline = gotIp = false;
    publish();
    esp_netif_action_stop(ppp.load(), IP_EVENT, 0, nullptr);
  }

  bool initPpp() {
    if (ppp.load()) return true;
    if (!packets) packets = xRingbufferCreate(8192, RINGBUF_TYPE_NOSPLIT);
    if (!packets) return false;
    esp_netif_inherent_config_t base = ESP_NETIF_INHERENT_DEFAULT_PPP();
    base.flags = ESP_NETIF_FLAG_IS_PPP;
    base.if_key = "PIXOVUE_PPP";
    base.if_desc = "ec21j";
    esp_netif_config_t config = ESP_NETIF_DEFAULT_PPP();
    config.base = &base;
    auto* netif = esp_netif_new(&config);
    if (!netif) return false;
    esp_netif_driver_ifconfig_t driver{};
    driver.handle = this;
    driver.transmit = transmit;
    if (esp_netif_set_driver_config(netif, &driver) != ESP_OK) {
      esp_netif_destroy(netif);
      return false;
    }
    ppp = netif;  // Retained through reconnects so routing never sees freed memory.
    return true;
  }

  bool release(Port& port) {
    if (port.claimed) {
      if (usb_host_interface_release(client, device, port.number) != ESP_OK) return false;
      port.claimed = false;
    }
    for (auto* transfer : {&port.rx, &port.tx}) {
      if (!transfer->handle) continue;
      if (usb_host_transfer_free(transfer->handle) != ESP_OK) return false;
      transfer->handle = nullptr;
    }
    port = {};
    return true;
  }

  void flush(Port& port) {
    if (!port.claimed) return;
    if (port.rx.state.pending()) {
      usb_host_endpoint_halt(device, port.in);
      usb_host_endpoint_flush(device, port.in);
    }
    if (port.tx.state.pending()) {
      usb_host_endpoint_halt(device, port.out);
      usb_host_endpoint_flush(device, port.out);
    }
  }

  void discardPackets() {
    if (!packets) return;
    size_t length = 0;
    while (void* data = xRingbufferReceive(packets, &length, 0)) vRingbufferReturnItem(packets, data);
  }

#if PIXOVUE_EC21J_TEST_ONLY
  // Only the USB worker owns the transfer. Wait for the cancellation callback
  // before freeing its buffer. Do not block the other ports or GNSS polling.
  bool stopSky() {
    nmeaStopping = true;
    if (nmea.state.pending()) {
      if (!nmeaFlushed) {
        const auto endpoint = nmea.handle->bEndpointAddress;
        usb_host_endpoint_halt(device, endpoint);
        nmeaFlushed = usb_host_endpoint_flush(device, endpoint) == ESP_OK;
      }
      return false;
    }
    if (nmea.handle) {
      wipe(nmea.handle->data_buffer, nmea.handle->data_buffer_size);
      if (usb_host_transfer_free(nmea.handle) != ESP_OK) return false;
      nmea = {};
    }
    if (nmeaClaimed && usb_host_interface_release(client, device, 1) != ESP_OK) return false;
    nmeaClaimed = nmeaStopping = nmeaFlushed = false;
    sky = {};
    return true;
  }

  void beginSky() {
    const auto* port = live.descriptor.find(1);
    if (!live.profileApproved || live.pppStarted || pppStopping || !port ||
        port->deviceClass != 0xff || port->bulkInputs != 1 ||
        port->in.packetSize != 512 || port->in.address != 0x82) {
      live.gsvState = 2;
      return;
    }
    live.gsvState = 3;
    if (!stopSky() || usb_host_interface_claim(client, device, 1, 0) != ESP_OK) return;
    nmeaClaimed = true;
    if (!allocate(nmea, port->in.address) || !submit(nmea, port->in.packetSize)) {
      stopSky();
      return;
    }
    live.gsvState = 1;
  }

  void receiveSky() {
    if (!nmeaClaimed) return;
    if (nmeaStopping || live.gsvState != 1) {
      stopSky();
      return;
    }
    if (!nmea.state.ready()) return;
    auto* packet = nmea.handle;
    if (packet->status == USB_TRANSFER_STATUS_COMPLETED &&
        packet->actual_num_bytes >= 0 && packet->actual_num_bytes <= 512) {
      for (int i = 0; i < packet->actual_num_bytes; ++i) sky.feed(packet->data_buffer[i]);
      wipe(packet->data_buffer, packet->actual_num_bytes);
      live.nmeaValid = sky.sentences;
      live.gsvValid = sky.gsv;
      live.gsvViewPeak = sky.peakView;
      live.gsvSnrPeak = sky.peakSnr;
      if (submit(nmea, 512)) return;
    }
    live.gsvState = 3;
    stopSky();
  }
#endif

  void closeDevice() {
    if (!device) return;
    if (!haltIssued) {
      transmitGate.enable(false);
      beginPppStop();
      discardPackets();
      haltIssued = true;
    }
#if PIXOVUE_EC21J_TEST_ONLY
    const bool skyClosed = stopSky();
#endif
    if (at.rx.state.pending() || at.tx.state.pending() || modem.rx.state.pending() || modem.tx.state.pending()) {
      flush(at);
      flush(modem);
      return;
    }
#if PIXOVUE_EC21J_TEST_ONLY
    if (!skyClosed) return;
#endif
    if (!release(modem) || !release(at)) return;
    if (usb_host_device_close(client, device) != ESP_OK) return;
    device = nullptr;
    closing = gone = haltIssued = false;
    modemMode = ModemMode::Command;
    packetTx = dialLineEnding = false;
    rxOffset = 0;
    live.atReady = live.enumerated = live.profileApproved = false;
    live.profileFingerprint = 0;
    live.sim = cellular_usb::Sim::Unknown;
    clearRadio();
    live.registration = -1;
    live.identification[0] = live.revision[0] = 0;
    ++live.generation;
    publish();
  }

  void takeLine(Port& port) {
    const std::string_view line = port.lines.value();
    int cme = -1;
    const auto end = cellular_usb::terminal(line, cme);
    if (&port == &modem && end == Terminal::NoCarrier && modemMode == ModemMode::AwaitCarrier)
      modemMode = ModemMode::Command;
    if (active != &port || reply.result != Terminal::None) return;
    if (end != Terminal::None) {
      reply.result = end;
      reply.cmeError = cme;
      if (&port == &modem && end == Terminal::Connect && modemMode == ModemMode::Dialling) {
        modemMode = ModemMode::Data;
        dialLineEnding = true;
      }
      return;
    }
    if (!reply.prefix.empty()) {
      if (line.substr(0, reply.prefix.size()) == reply.prefix) copy(reply.body, line);
      return;
    }
    // ATI/CGMR output is restricted to model and revision lines. Never copy arbitrary URCs.
    if (reply.identity && (line.find("EC21") != std::string_view::npos) &&
        line.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _:-.") == std::string_view::npos &&
        (!reply.body[0] || reply.identityFormat == 2)) copy(reply.body, line);
  }

  void receive(Port& port) {
    if (!port.rx.state.ready()) return;
    auto* transfer = port.rx.handle;
    if (transfer->status != USB_TRANSFER_STATUS_COMPLETED) {
      failTransfer(Usb::TransferStep::Receive, transfer->status);
      port.rx.state.consume();
      port.fault = true;
      return;
    }
    size_t cursor = &port == &modem ? rxOffset : 0;
    const size_t length = transfer->actual_num_bytes;
    if (&port == &modem) rxOffset = 0;
    if (port.quarantine && length) {
      const uint32_t quietDeadline = millisNow() + portQuietMs;
      if (static_cast<int32_t>(quietDeadline - port.resumeAt) > 0) port.resumeAt = quietDeadline;
    }
    while (cursor < length && !port.quarantine) {
      const uint8_t byte = transfer->data_buffer[cursor];
      if (&port == &modem && modemMode == ModemMode::Data) {
        if (dialLineEnding && byte == '\n') {
          dialLineEnding = false;
          ++cursor;
          continue;
        }
        dialLineEnding = false;
        if (!live.pppStarted) {
          // Keep early PPP input from the same transfer as CONNECT until esp-netif starts.
          rxOffset = cursor;
          return;
        }
        const std::string_view received(reinterpret_cast<const char*>(transfer->data_buffer + cursor), length - cursor);
        if (received == "\r\nNO CARRIER\r\n") {
          modemMode = ModemMode::Command;
          pppError = PPPERR_CONNECT;
          gotIp = false;
        } else {
          // IDF pppos_input_tcpip_as_ram_pbuf copies into its own buffer before returning.
          esp_netif_receive(ppp.load(), transfer->data_buffer + cursor, length - cursor, nullptr);
          live.receivedBytes += length - cursor;
        }
        break;
      }
      ++cursor;
      if (port.lines.push(byte)) takeLine(port);
    }
    if (!submit(port.rx, bulkBytes)) port.fault = true;
  }

  void transmitPackets() {
    if (modem.tx.state.ready() && packetTx) {
      modem.tx.state.consume();
      packetTx = false;
      if (modem.tx.handle->status == USB_TRANSFER_STATUS_COMPLETED)
        live.sentBytes += modem.tx.handle->actual_num_bytes;
      else modem.fault = true;
    }
    if (!transmitGate.enabled() || modem.tx.state.pending() || modem.fault || !modem.tx.handle) return;
    size_t length = 0;
    while (auto* item = xRingbufferReceive(packets, &length, 0)) {
      const auto* bytes = static_cast<const uint8_t*>(item);
      uint32_t generation = 0;
      std::memcpy(&generation, bytes, sizeof(generation));
      if (!transmitGate.current(generation)) {
        vRingbufferReturnItem(packets, item);
        continue;
      }
      const size_t payloadLength = length - sizeof(generation);
      std::memcpy(modem.tx.handle->data_buffer, bytes + sizeof(generation), payloadLength);
      vRingbufferReturnItem(packets, item);
      packetTx = submit(modem.tx, payloadLength);
      if (!packetTx) modem.fault = true;
      break;
    }
  }

  void service(TickType_t ticks = 1) {
    if (!client) { vTaskDelay(std::max<TickType_t>(ticks, 1)); return; }
    usb_host_client_handle_events(client, ticks);
    if (pppStopping || live.pppStarted) observePpp();
    if (gone || closing) {
      if (clearRadio()) publish();
      closeDevice();
      return;
    }
    if (!device) { openDevice(); return; }
    receive(at);
    receive(modem);
#if PIXOVUE_EC21J_TEST_ONLY
    receiveSky();
#endif
    transmitPackets();
    const bool online = live.pppStarted && !pppStopping && gotIp && !modem.fault;
    const auto now = millisNow();
    const bool radioChanged = (live.pppOnline && !online) || at.fault ? clearRadio() : expireRadio(now);
    if (online != live.pppOnline || radioChanged || now - countersAt >= 1000) {
      live.pppOnline = online;
      live.txQueueDrops = transmitGate.drops();
      countersAt = now;
      publish();
    }
  }

  Result powerOn() {
    if (live.powered) return Result::Ok;
    if (!startHost()) return Result::UsbHost;
    if (bsp_pixovue_lte_set_level(BSP_LTE_AIRPLANE_MODE, 0) != ESP_OK ||
        bsp_pixovue_lte_set_level(BSP_LTE_RESET, 1) != ESP_OK ||
        bsp_pixovue_lte_set_level(BSP_LTE_DTR, 0) != ESP_OK ||
        bsp_pixovue_lte_set_level(BSP_LTE_PWR_EN, 1) != ESP_OK) return Result::Power;
    live.powered = true;
    publish();
    return Result::Ok;
  }

  Result enumerate() {
    const auto result = powerOn();
    if (result != Result::Ok) return result;
    const uint32_t deadline = millisNow() + usbWaitMs;
    while (!live.enumerated && !cancelled() && !reached(deadline)) service();
    if (cancelled()) return Result::Cancelled;
    return live.enumerated ? Result::Ok : Result::UsbTimeout;
  }

  Result command(Port& port, const char* commandText, std::string_view prefix = {},
                 uint32_t timeout = atWaitMs, int identityFormat = 0) {
    wipe(&reply, sizeof(reply));
    reply = {};
    if (!device || gone || closing) return Result::Disconnected;
    if (!port.claimed || !port.tx.handle || port.fault) return Result::UsbTransfer;
    if (cancelled()) return Result::Cancelled;
    const cellular_usb::OperationFence fence{live.generation, activeCancellation};
    if (port.quarantine) {
      const uint32_t limit = millisNow() + atWaitMs;
      while (!gone && !closing && !cancelled() && !port.fault && !fence.disconnected(live.generation) &&
             (!reached(port.resumeAt) || port.tx.state.pending()) && !reached(limit)) service();
      if (cancelled()) return Result::Cancelled;
      if (!device || gone || closing || fence.disconnected(live.generation)) return Result::Disconnected;
      if (!port.claimed || !port.tx.handle || port.fault) return Result::UsbTransfer;
      if (port.tx.state.pending() || !reached(port.resumeAt)) return Result::AtTimeout;
      port.quarantine = false;
    }
    port.lines.clear();
    auto* transfer = port.tx.handle;
    const size_t length = std::strlen(commandText);
    if (length >= bulkBytes - 1 || port.tx.state.pending()) return Result::UsbTransfer;
    std::memcpy(transfer->data_buffer, commandText, length);
    transfer->data_buffer[length] = '\r';
    if (!submit(port.tx, length + 1)) return Result::UsbTransfer;
    reply.prefix = prefix;
    reply.identity = identityFormat != 0;
    reply.identityFormat = identityFormat;
    active = &port;
    const uint32_t deadline = millisNow() + timeout;
    while (!fence.cancelled(cancellation.load()) && !reached(deadline) && !gone &&
           !fence.disconnected(live.generation) && !port.fault) {
      service();
      if (port.tx.state.ready() && port.tx.handle) {
        port.tx.state.consume();
        if (port.tx.handle->status != USB_TRANSFER_STATUS_COMPLETED) {
          failTransfer(Usb::TransferStep::Transmit, port.tx.handle->status);
          port.fault = true;
        }
      }
      if (reply.result != Terminal::None && !port.tx.state.pending()) break;
    }
    active = nullptr;
    reply.prefix = {};
    if (fence.disconnected(live.generation) || gone) return Result::Disconnected;
    if (port.fault) return Result::UsbTransfer;
    if (cancelled() || reply.result == Terminal::None) {
      port.lines.clear();
      // Delayed replies are untagged. Drain an additional command deadline before reusing this port.
      port.quarantine = true;
      port.resumeAt = millisNow() + atWaitMs;
      if (port.tx.state.pending()) {
        usb_host_endpoint_halt(device, port.out);
        usb_host_endpoint_flush(device, port.out);
        if (usb_host_endpoint_clear(device, port.out) != ESP_OK) port.fault = true;
      }
      return cancelled() ? Result::Cancelled : Result::AtTimeout;
    }
    if (reply.result == Terminal::Ok || reply.result == Terminal::Connect || reply.result == Terminal::PoweredDown)
      return Result::Ok;
    return Result::AtError;
  }

  Result identify(Port& port, char (&model)[64], char (&revision)[64]) {
    auto result = command(port, "AT");
    if (result != Result::Ok || reply.result != Terminal::Ok) return result == Result::Ok ? Result::AtError : result;
    result = command(port, "ATI", {}, atWaitMs, 1);
    if (result != Result::Ok) return result;
    copy(model, reply.body);
    result = command(port, "AT+CGMR", {}, atWaitMs, 2);
    if (result != Result::Ok) return result;
    copy(revision, reply.body);
    if (!model[0] || !revision[0]) return Result::UnknownProfile;
    result = command(port, "ATE0");
    if (result != Result::Ok) return result;
    return command(port, "AT+CMEE=2");
  }

  Result probe() {
    auto result = enumerate();
    if (result != Result::Ok) return result;
    if (!live.descriptor.ec21Candidate()) return Result::UnknownProfile;
    if (live.atReady && at.claimed && !at.fault) return Result::Ok;
    live.atReady = live.profileApproved = false;
    live.profileFingerprint = 0;
    publish();
    if (!claim(at, 2)) return Result::UsbTransfer;
    result = identify(at, live.identification, live.revision);
    if (result != Result::Ok) return result;
    live.atReady = true;
    live.profileFingerprint = cellular_usb::profileFingerprint(live.descriptor, live.identification, live.revision);
#if PIXOVUE_EC21J_DIAL_APPROVED && defined(PIXOVUE_EC21J_PROFILE_FINGERPRINT)
    constexpr uint64_t approved = PIXOVUE_EC21J_PROFILE_FINGERPRINT;
    live.profileApproved = approved != 0 && approved == live.profileFingerprint &&
        ec21jIdentity(live.identification, live.revision);
#endif
    publish();
    return Result::Ok;
  }

  bool radioReply(Result result) const {
    return result == Result::Ok && reply.result == Terminal::Ok && !cancelled() && !gone && !closing;
  }

  void recordSignal(Result result) {
    live.signal = radioReply(result) ? static_cast<int16_t>(cellular_usb::signal(reply.body)) : -1;
    signalAt = millisNow();
  }

  void readOperator() {
    const auto result = command(at, "AT+COPS?", "+COPS:", radioWaitMs);
    if (!radioReply(result)) return;
    const auto name = cellular_usb::operatorName(reply.body);
    if (name.empty()) return;
    copy(live.operatorName, name);
    operatorAt = millisNow();
  }

  Result sim(bool diagnostic = false) {
    auto result = probe();
    if (result != Result::Ok) return result;
    result = command(at, "AT+CPIN?", "+CPIN:");
    live.sim = cellular_usb::simStatus(reply.body, reply.cmeError);
    bool registered = false;
    if (result == Result::Ok || result == Result::AtError) {
      result = command(at, "AT+CEREG?", "+CEREG:");
      live.registration = static_cast<int16_t>(cellular_usb::registration(reply.body));
      registered = radioReply(result) && cellular_usb::inService(live.registration);
      if (result == Result::Ok || result == Result::AtError) {
        result = command(at, "AT+CSQ", "+CSQ:");
        if (registered) {
          recordSignal(result);
          if (diagnostic && (result == Result::Ok || result == Result::AtError) &&
              ec21jIdentity(live.identification, live.revision)) readOperator();
        }
      }
    }
    if (!registered || cancelled() || gone || closing) clearRadio();
    publish();
    return result;
  }

  void pollRadio() {
    if (!live.pppOnline || !live.atReady || at.fault || gone || closing ||
        (at.quarantine && (!reached(at.resumeAt) || at.tx.state.pending()))) return;
    const auto now = millisNow();
    if (radioPolled && now - radioPolledAt >= radioStaleMs) radioQuery = RadioQuery::Registration;
    if (radioQuery == RadioQuery::Registration && radioPolled && now - radioPolledAt < radioPollMs) return;
    // A foreground request can queue at any time. Run only one query before checking it again.
    portENTER_CRITICAL(&lock);
    const bool idle = !pending && !completed;
    const auto pollCancellation = cancellation.load();
    portEXIT_CRITICAL(&lock);
    if (!idle) return;
    const auto workCancellation = activeCancellation;
    activeCancellation = pollCancellation;
    const auto query = radioQuery;
    switch (query) {
      case RadioQuery::Registration: {
        const auto result = command(at, "AT+CEREG?", "+CEREG:", radioWaitMs);
        const int registration = radioReply(result) ? cellular_usb::registration(reply.body) : -1;
        if (cellular_usb::inService(registration)) radioQuery = RadioQuery::Signal;
        else if (registration >= 0) clearRadio();
        // An unreadable reply leaves the previous observation to expire normally.
        // Throttle the next poll even when registration was lost.
        radioPolled = true;
        radioPolledAt = now;
        break;
      }
      case RadioQuery::Signal: {
        const auto result = command(at, "AT+CSQ", "+CSQ:", radioWaitMs);
        recordSignal(result);
        radioQuery = RadioQuery::Operator;
        break;
      }
      case RadioQuery::Operator:
        readOperator();
        radioQuery = RadioQuery::Registration;
        break;
    }
    if (!live.pppOnline || cancelled() || at.fault || gone || closing) clearRadio();
    activeCancellation = workCancellation;
    publish();
  }

  bool configureAuth(const Usb::Credentials& credentials) {
    const auto username = std::string_view(credentials.username, strnlen(credentials.username, sizeof(credentials.username)));
    const auto password = std::string_view(credentials.password, strnlen(credentials.password, sizeof(credentials.password)));
    if (username.size() == sizeof(credentials.username) || password.size() == sizeof(credentials.password))
      return false;
    if (credentials.auth != Usb::Auth::None && credentials.auth != Usb::Auth::Pap &&
        credentials.auth != Usb::Auth::Chap && credentials.auth != Usb::Auth::PapOrChap) return false;
    if (!pppDead) return false;
    sessionCredentials = credentials;
    const auto auth = static_cast<esp_netif_auth_type_t>(credentials.auth);
    const char* user = credentials.usernameSet ? sessionCredentials.username : "";
    const char* pass = credentials.passwordSet ? sessionCredentials.password : "";
    return esp_netif_ppp_set_auth(ppp.load(), auth, user, pass) == ESP_OK;
  }

  void clearAuth() {
    // lwIP keeps pointers to these arrays through the PPP session.
    if (ppp.load() && pppDead && !live.pppStarted) {
      esp_netif_ppp_set_auth(ppp.load(), NETIF_PPP_AUTHTYPE_NONE, "", "");
      wipe(&sessionCredentials, sizeof(sessionCredentials));
    }
  }

  Result stop(bool radioOff) {
    if (radioOff && clearRadio()) publish();
    const bool hadDataMode = live.pppStarted || modemMode != ModemMode::Command;
    if (live.pppStarted || pppStopping) {
      beginPppStop();
      const uint32_t deadline = millisNow() + pppStopMs;
      while (pppStopping && !reached(deadline)) service();
      if (pppStopping) return Result::Busy;
    }
    transmitGate.enable(false);
    gotIp = false;
    discardPackets();
    clearAuth();
    if (modemMode != ModemMode::Command) {
      modemMode = ModemMode::AwaitCarrier;
      modem.lines.clear();
    }
    if (hadDataMode && active == nullptr && live.atReady && !at.fault && !cancelled() &&
        modemMode == ModemMode::AwaitCarrier) {
      // Deactivate only the PDP context this adapter dialled. Leave the AT/GNSS port in command mode.
      if (command(at, "AT+CGACT=0,1") == Result::Ok && reply.result == Terminal::Ok &&
          modemMode == ModemMode::AwaitCarrier && modem.claimed && !modem.fault) {
        // The modem can have already emitted NO CARRIER across several USB packets.
        // Once PPP is dead and the PDP context is off, confirm command mode before allowing a new dial.
        if (command(modem, "AT") == Result::Ok && reply.result == Terminal::Ok)
          modemMode = ModemMode::Command;
      }
    }
    if (radioOff && live.powered && bsp_pixovue_lte_set_level(BSP_LTE_AIRPLANE_MODE, 0) != ESP_OK)
      return Result::Power;
    publish();
    return Result::Ok;
  }

  Result start(const Usb::Credentials& credentials) {
    if (!credentials.allowDial) return Result::NotApproved;
#if PIXOVUE_EC21J_TEST_ONLY
    if (nmeaClaimed || live.dials != 0 || credentials.allowRoaming) return Result::NotApproved;
#endif
#if !PIXOVUE_EC21J_DIAL_APPROVED
    return Result::NotApproved;
#endif
    const auto apn = std::string_view(credentials.apn, strnlen(credentials.apn, sizeof(credentials.apn)));
    if (!cellular_usb::validApn(apn)) return Result::BadCredentials;
    if (!observePpp(true) || pppStopping) return Result::Busy;
    if (live.pppOnline) return Result::Ok;
    if (live.pppStarted || !pppDead) return Result::Busy;
    auto result = probe();
    if (result != Result::Ok) return result;
    if (!live.profileApproved || cancelled()) return cancelled() ? Result::Cancelled : Result::NotApproved;
    if (bsp_pixovue_lte_set_level(BSP_LTE_AIRPLANE_MODE, 1) != ESP_OK) return Result::Power;
    result = sim();
    if (result != Result::Ok) return result;
    if (live.sim != cellular_usb::Sim::Ready) return Result::SimNotReady;
    if (live.registration != 1 && !(live.registration == 5 && credentials.allowRoaming))
      return Result::Registration;
    if (!claim(modem, 3)) return Result::UsbTransfer;
    if (modemMode != ModemMode::Command) return Result::Dial;
    char model[64]{}, revision[64]{};
    result = identify(modem, model, revision);
    if (result != Result::Ok) return result;
    if (!ec21jIdentity(model, revision) ||
        cellular_usb::profileFingerprint(live.descriptor, model, revision) != live.profileFingerprint)
      return Result::UnknownProfile;
    result = command(at, "AT+CGDCONT?", "+CGDCONT:");
    if (result != Result::Ok) return Result::Pdp;
    char context[94]{};
    std::snprintf(context, sizeof(context), "AT+CGDCONT=1,\"IP\",\"%s\"", credentials.apn);
    result = command(at, context);
    wipe(context, sizeof(context));
    if (result != Result::Ok) return result == Result::Cancelled ? result : Result::Pdp;
    if (!initPpp()) return Result::Ppp;
    if (!observePpp(true) || !pppDead) return Result::Busy;
    if (!configureAuth(credentials)) return Result::Auth;
    if (cancelled()) { clearAuth(); return Result::Cancelled; }
    modemMode = ModemMode::Dialling;
    ++live.dials;
    publish();
    result = command(modem, "ATD*99***1#", {}, 10000);
    if (result != Result::Ok || modemMode != ModemMode::Data) {
      const bool definitelyRejected = result == Result::AtError;
      modemMode = definitelyRejected ? ModemMode::Command : ModemMode::AwaitCarrier;
      clearAuth();
      return result == Result::Cancelled || result == Result::Disconnected ? result : Result::Dial;
    }
    gotIp = false;
    pppError = PPPERR_NONE;
    pppDead = false;
    discardPackets();
    transmitGate.enable(true);
    live.pppStarted = true;
    publish();
    esp_netif_action_start(ppp.load(), IP_EVENT, 0, nullptr);
    observePpp(true);
    const uint32_t deadline = millisNow() + 30000;
    const uint32_t generation = live.generation;
    while (!live.pppOnline && !pppError && !modem.fault && generation == live.generation &&
           !cancelled() && !reached(deadline)) service();
    if (live.pppOnline && !cancelled()) return Result::Ok;
    const auto failure = cancelled() ? Result::Cancelled : generation != live.generation ? Result::Disconnected :
        pppError == PPPERR_AUTHFAIL ? Result::Auth :
        reached(deadline) ? Result::PppTimeout : Result::Ppp;
    stop(true);
    return failure;
  }

  Result runAt(Usb::AtCommand action, Usb::Completion& output) {
    auto result = probe();
    if (result != Result::Ok) return result;
#if PIXOVUE_EC21J_TEST_ONLY
    if (action == Usb::AtCommand::GpsCapabilities) {
      live.nmeaValid = live.gsvValid = 0;
      live.gsvState = live.gsvViewPeak = live.gsvSnrPeak = 0;
    }
    if (action == Usb::AtCommand::GpsStop) stopSky();
#endif
    switch (action) {
      case Usb::AtCommand::GpsCapabilities: result = command(at, "AT+QGPS=?", "+QGPS:"); break;
      case Usb::AtCommand::GpsState: result = command(at, "AT+QGPS?", "+QGPS:"); break;
#if PIXOVUE_EC21J_TEST_ONLY
      case Usb::AtCommand::GpsStartWithSky:
#endif
      case Usb::AtCommand::GpsStart: result = command(at, "AT+QGPS=1"); break;
      case Usb::AtCommand::GpsLocation: result = command(at, "AT+QGPSLOC=2", "+QGPSLOC:"); break;
      case Usb::AtCommand::GpsStop: result = command(at, "AT+QGPSEND"); break;
      default: return Result::AtError;
    }
#if PIXOVUE_EC21J_TEST_ONLY
    if (action == Usb::AtCommand::GpsStartWithSky && result == Result::Ok) beginSky();
#endif
    output.cmeError = static_cast<int16_t>(reply.cmeError);
    if (result == Result::Ok) copy(output.response, reply.body);
    wipe(reply.body, sizeof(reply.body));
    wipe(at.lines.line.data(), at.lines.line.size());
    at.lines.clear();
    return result;
  }

  Result powerOff() {
    if (!live.powered) return Result::Ok;
    const auto result = stop(true);
    if (result != Result::Ok) return result;
    if (live.atReady && !at.fault) {
      const auto instructed = command(at, "AT+QPOWD=1", {}, 3000);
      if (instructed == Result::Cancelled) return instructed;
      if (instructed == Result::Ok && reply.result != Terminal::PoweredDown) {
        const uint32_t deadline = millisNow() + 10000;
        while (device && !gone && !cancelled() && !reached(deadline)) service();
      }
    }
    if (cancelled()) return Result::Cancelled;
    if (bsp_pixovue_lte_set_level(BSP_LTE_PWR_EN, 0) != ESP_OK) return Result::Power;
    live.powered = false;
    closing = device != nullptr;
    publish();
    return Result::Ok;
  }

  static void task(void* context) { static_cast<State*>(context)->run(); }

  void run() {
    Request work{};
    Usb::Completion output{};
    while (true) {
      bool startWork = false;
      portENTER_CRITICAL(&lock);
      if (pending) {
        work = request;
        wipe(&request, sizeof(request));
        pending = false;
        working = startWork = true;
      }
      portEXIT_CRITICAL(&lock);
      if (!startWork) {
        service(pdMS_TO_TICKS(20));
        if (live.pppStarted && !pppStopping && (pppError || modem.fault)) stop(true);
        else pollRadio();
        continue;
      }
      const uint32_t began = millisNow();
      activeCancellation = work.cancellation;
      live.operation = work.operation;
      live.usbStep = Usb::TransferStep::None;
      live.usbError = 0;
      publish();
      output = {};
      output.id = work.id;
      output.operation = work.operation;
      output.atCommand = work.atCommand;
      Result result = Result::Cancelled;
      const bool hadPpp = live.pppStarted;
      if (!cancelled()) switch (work.operation) {
        case Operation::Enumerate: result = enumerate(); break;
        case Operation::Probe: result = probe(); break;
        case Operation::Sim: result = sim(true); break;
        case Operation::Start: result = start(work.credentials); break;
        case Operation::Stop: result = stop(true); break;
        case Operation::At: result = runAt(work.atCommand, output); break;
        case Operation::PowerOff: result = powerOff(); break;
        default: result = Result::Unavailable; break;
      }
      if (cancelled()) {
        result = Result::Cancelled;
        wipe(output.response, sizeof(output.response));
      }
      if (work.operation == Operation::Start && !hadPpp && result != Result::Registration &&
          result != Result::Ok && result != Result::NotApproved && result != Result::BadCredentials)
        stop(true);
      output.generation = live.generation;
      output.elapsedMs = millisNow() - began;
      output.result = result;
      live.result = result;
      live.elapsedMs = output.elapsedMs;
      live.operation = Operation::None;
      wipe(&work, sizeof(work));
      portENTER_CRITICAL(&lock);
      published = live;
      completion = output;
      completed = true;
      working = false;
      portEXIT_CRITICAL(&lock);
      wipe(output.response, sizeof(output.response));
    }
  }

  bool queue(Operation operation, uint32_t id, Usb::AtCommand command = Usb::AtCommand::GpsState,
             const Usb::Credentials* credentials = nullptr) {
    portENTER_CRITICAL(&lock);
    if (working || pending || completed || launching) {
      portEXIT_CRITICAL(&lock);
      return false;
    }
    request = {};
    request.id = id;
    request.operation = operation;
    request.atCommand = command;
    request.cancellation = cancellation.load();
    if (credentials) request.credentials = *credentials;
    pending = true;
    const bool needsWorker = !worker;
    launching = needsWorker;
    portEXIT_CRITICAL(&lock);
    if (!needsWorker) return true;
    TaskHandle_t handle = nullptr;
    // Keep internal DMA-capable RAM available for USB host and network control.
    // This worker owns no NVS/flash operations. The host event task stays internal.
    const bool started = xTaskCreatePinnedToCoreWithCaps(task, "pixovue-cellular", 10240, this, 2, &handle,
        tskNO_AFFINITY, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    portENTER_CRITICAL(&lock);
    worker = handle;
    launching = false;
    if (!started) {
      pending = false;
      wipe(&request, sizeof(request));
    }
    portEXIT_CRITICAL(&lock);
    return started;
  }
};

State state;

}  // namespace

bool CellularUsb::requestEnumerate(uint32_t id) { return state.queue(Operation::Enumerate, id); }
bool CellularUsb::requestProbe(uint32_t id) { return state.queue(Operation::Probe, id); }
bool CellularUsb::requestSim(uint32_t id) { return state.queue(Operation::Sim, id); }
bool CellularUsb::requestStart(uint32_t id, const Credentials& credentials) {
  return state.queue(Operation::Start, id, AtCommand::GpsState, &credentials);
}
bool CellularUsb::requestStop(uint32_t id) { return state.queue(Operation::Stop, id); }
bool CellularUsb::requestPowerOff(uint32_t id) { return state.queue(Operation::PowerOff, id); }
bool CellularUsb::requestAt(uint32_t id, AtCommand command) { return state.queue(Operation::At, id, command); }
void CellularUsb::cancel() { ++state.cancellation; }

bool CellularUsb::takeCompletion(Completion& completion) {
  portENTER_CRITICAL(&state.lock);
  const bool done = state.completed;
  if (done) {
    completion = state.completion;
    wipe(&state.completion, sizeof(state.completion));
    state.completed = false;
  }
  portEXIT_CRITICAL(&state.lock);
  return done;
}

CellularUsb::Snapshot CellularUsb::snapshot() const {
  portENTER_CRITICAL(&state.lock);
  const auto result = state.published;
  portEXIT_CRITICAL(&state.lock);
  return result;
}

esp_netif_t* CellularUsb::netif() const { return state.ppp.load(); }

}  // namespace pixovue::d1001

#endif  // PIXOVUE_CELLULAR && !PIXOVUE_FIXTURE
