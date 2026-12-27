#pragma once

#include <cstdint>
#include "CellularUsbProtocol.hpp"

struct esp_netif_obj;
typedef struct esp_netif_obj esp_netif_t;

namespace pixovue::d1001 {

class CellularUsb {
 public:
  enum class Operation : uint8_t { None, Enumerate, Probe, Sim, Start, Stop, At, PowerOff };
  enum class AtCommand : uint8_t { GpsCapabilities, GpsState, GpsStart, GpsLocation, GpsStop, GpsStartWithSky };
  enum class Result : uint8_t {
    None, Ok, Unavailable, Busy, Cancelled, Power, UsbHost, UsbTimeout, Disconnected,
    UnknownProfile, NotApproved, BadCredentials, UsbTransfer, AtTimeout, AtError,
    SimNotReady, Registration, Pdp, Auth, Dial, PppTimeout, Ppp
  };
  // Stable numeric stages for status. No command text or payloads.
  enum class TransferStep : uint8_t { None, Claim, Allocate, Submit, Receive, Transmit };
  enum class Auth : uint8_t { None, Pap, Chap, PapOrChap };

  struct Credentials {
    char apn[64]{}, username[64]{}, password[64]{};
    Auth auth = Auth::None;
    bool allowDial = false, allowRoaming = false;
    bool usernameSet = false, passwordSet = false;
  };

  struct Snapshot {
    cellular_usb::Descriptor descriptor{};
    Operation operation = Operation::None;
    Result result = Result::None;
    TransferStep usbStep = TransferStep::None;
    int32_t usbError = 0;
    uint32_t generation = 0, elapsedMs = 0, dials = 0, txQueueDrops = 0;
    uint64_t receivedBytes = 0, sentBytes = 0, profileFingerprint = 0;
#if PIXOVUE_EC21J_TEST_ONLY
    // IF1 is RX-only. No NMEA text or satellite identifiers in a snapshot.
    uint32_t nmeaValid = 0, gsvValid = 0;
    uint8_t gsvState = 0, gsvViewPeak = 0, gsvSnrPeak = 0;
#endif
    int16_t signal = -1, registration = -1;  // Signal is fresh CSQ (0–31), or -1 when unavailable.
    char operatorName[33]{};  // Display label for the current LTE network, or empty.
    cellular_usb::Sim sim = cellular_usb::Sim::Unknown;
    bool powered = false, enumerated = false, atReady = false, profileApproved = false;
    bool pppStarted = false, pppOnline = false;
    char identification[64]{}, revision[64]{};
  };

  struct Completion {
    uint32_t id = 0, generation = 0, elapsedMs = 0;
    Operation operation = Operation::None;
    AtCommand atCommand = AtCommand::GpsState;
    Result result = Result::None;
    int16_t cmeError = -1;
    // For AT operations only. Treat it as private and wipe it after use.
    char response[384]{};
  };

  // One request and completion at a time; these methods never wait on USB or the network.
  bool requestEnumerate(uint32_t id);
  bool requestProbe(uint32_t id);
  bool requestSim(uint32_t id);
  bool requestStart(uint32_t id, const Credentials& credentials);
  bool requestStop(uint32_t id);
  bool requestPowerOff(uint32_t id);
  bool requestAt(uint32_t id, AtCommand command);
  void cancel();
  bool takeCompletion(Completion& completion);
  Snapshot snapshot() const;
  esp_netif_t* netif() const;
};

}  // namespace pixovue::d1001
