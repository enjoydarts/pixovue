#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace pixovue::cellular_usb {

struct BulkEndpoint {
  uint8_t address = 0;
  uint16_t packetSize = 0;
};

struct Interface {
  uint8_t number = 0, alternate = 0, deviceClass = 0, subclass = 0, protocol = 0;
  uint8_t endpoints = 0, bulkInputs = 0, bulkOutputs = 0;
  BulkEndpoint in{}, out{};
};

struct Descriptor {
  static constexpr size_t maxInterfaces = 12;
  uint16_t vid = 0, pid = 0;
  uint8_t configuration = 0, declaredInterfaces = 0, count = 0;
  bool complete = false;
  std::array<Interface, maxInterfaces> interfaces{};

  const Interface* find(uint8_t number) const {
    const Interface* found = nullptr;
    for (size_t index = 0; index < count; ++index) {
      const auto& item = interfaces[index];
      if (item.number != number || item.alternate != 0) continue;
      if (found) return nullptr;
      found = &item;
    }
    return found;
  }

  bool ec21Candidate() const {
    if (!complete || vid != 0x2c7c || pid != 0x0121 || configuration != 1 || declaredInterfaces < 4)
      return false;
    const auto* at = find(2);
    const auto* modem = find(3);
    const auto serial = [](const Interface* interface) {
      return interface && interface->deviceClass == 0xff &&
             interface->bulkInputs == 1 && interface->bulkOutputs == 1;
    };
    return find(0) && find(1) && serial(at) && serial(modem) &&
           at->in.address != modem->in.address && at->out.address != modem->out.address;
  }
};

// Stable configuration fingerprint for explicit board approval. No USB strings or
// per-device IDs are available to this function. This is an identity check, not authentication.
inline uint64_t profileFingerprint(const Descriptor& descriptor, std::string_view model, std::string_view revision) {
  if (!descriptor.ec21Candidate() || model.empty() || revision.empty()) return 0;
  uint64_t checksum = 14695981039346656037ULL;
  const auto byte = [&checksum](uint8_t value) {
    checksum = (checksum ^ value) * 1099511628211ULL;
  };
  const auto appendWord = [&byte](uint16_t value) { byte(value & 0xff); byte(value >> 8); };
  appendWord(descriptor.vid);
  appendWord(descriptor.pid);
  byte(descriptor.configuration);
  byte(descriptor.declaredInterfaces);
  byte(descriptor.count);
  for (size_t index = 0; index < descriptor.count; ++index) {
    const auto& item = descriptor.interfaces[index];
    byte(item.number);
    byte(item.alternate);
    byte(item.deviceClass);
    byte(item.subclass);
    byte(item.protocol);
    byte(item.endpoints);
    byte(item.bulkInputs);
    byte(item.bulkOutputs);
    byte(item.in.address);
    appendWord(item.in.packetSize);
    byte(item.out.address);
    appendWord(item.out.packetSize);
  }
  for (char character : model) byte(static_cast<uint8_t>(character));
  byte(0);
  for (char character : revision) byte(static_cast<uint8_t>(character));
  return checksum;
}

inline uint16_t usbUint16(const uint8_t* bytes) {
  return static_cast<uint16_t>(bytes[0] | (static_cast<unsigned>(bytes[1]) << 8));
}

inline Descriptor parseDescriptor(uint16_t vid, uint16_t pid, const uint8_t* data, size_t available) {
  Descriptor output{};
  output.vid = vid;
  output.pid = pid;
  if (!data || available < 9 || data[0] != 9 || data[1] != 2) return output;
  const size_t length = usbUint16(data + 2);
  if (length < 9 || length > available || length > 4096) return output;
  output.declaredInterfaces = data[4];
  output.configuration = data[5];
  Interface* newInterface = nullptr;
  unsigned unique = 0, endpointCount = 0;
  uint32_t endpointAddresses = 0;
  for (size_t cursor = 9; cursor < length;) {
    if (length - cursor < 2) return output;
    const uint8_t* item = data + cursor;
    if (item[0] < 2 || item[0] > length - cursor) return output;
    cursor += item[0];
    if (item[1] == 4) {
      if (item[0] < 9 || output.count == output.interfaces.size() ||
          (newInterface && newInterface->endpoints != endpointCount)) return output;
      for (size_t index = 0; index < output.count; ++index)
        if (output.interfaces[index].number == item[2] && output.interfaces[index].alternate == item[3])
          return output;
      if (item[3] == 0) ++unique;
      newInterface = &output.interfaces[output.count++];
      *newInterface = {item[2], item[3], item[5], item[6], item[7], item[4]};
      endpointCount = 0;
      endpointAddresses = 0;
    } else if (item[1] == 5) {
      if (!newInterface || item[0] < 7) return output;
      ++endpointCount;
      const uint8_t address = item[2];
      const bool input = address & 0x80;
      const uint8_t number = address & 0x0f;
      const uint32_t bit = uint32_t(1) << (number + (input ? 16 : 0));
      if (!number || (address & 0x70) || (endpointAddresses & bit)) return output;
      endpointAddresses |= bit;
      if ((item[3] & 3) != 2) continue;
      const uint16_t packet = usbUint16(item + 4);
      if (packet != 8 && packet != 16 && packet != 32 && packet != 64 && packet != 512) return output;
      auto& ep = input ? newInterface->in : newInterface->out;
      auto& count = input ? newInterface->bulkInputs : newInterface->bulkOutputs;
      ++count;
      if (count == 1) ep = {address, packet};
    }
  }
  output.complete = newInterface && newInterface->endpoints == endpointCount && unique == output.declaredInterfaces;
  return output;
}

inline bool deadlineReached(uint32_t now, uint32_t deadline) {
  return static_cast<int32_t>(now - deadline) >= 0;
}

struct OperationFence {
  uint32_t deviceGeneration;
  uint32_t cancellationGeneration;

  bool disconnected(uint32_t generation) const { return deviceGeneration != generation; }
  bool cancelled(uint32_t generation) const { return cancellationGeneration != generation; }
};

// Owned by the USB client task. Disconnect may flush a submitted transfer but
// the buffer stays live until the client consumes the completion callback.
class TransferState {
 public:
  bool pending() const { return state_ == Pending; }
  bool ready() const { return state_ == Ready; }

  bool submit() {
    if (pending()) return false;
    state_ = Pending;
    return true;
  }

  bool complete() {
    if (!pending()) return false;
    state_ = Ready;
    return true;
  }

  void consume() { if (ready()) state_ = Idle; }
  void rejected() { state_ = Idle; }

 private:
  enum Phase { Idle, Pending, Ready };
  Phase state_ = Idle;
};

// The lwIP task may only copy bytes into a bounded queue. Queue saturation must
// be reported as backpressure, rather than pretending those bytes reached USB.
class TransmitGate {
 public:
  // Only the USB worker changes this generation. Odd values permit TX.
  void enable(bool value) {
    if (enabled() != value) ++generation_;
  }
  bool enabled() const { return generation_.load() & 1u; }
  bool current(uint32_t generation) const { return (generation & 1u) && generation == generation_.load(); }
  uint32_t drops() const { return drops_.load(); }

  template <typename Enqueue>
  bool enqueue(size_t length, size_t capacity, Enqueue push) {
    const uint32_t generation = generation_.load();
    if (!(generation & 1u) || length == 0 || length > capacity) return false;
    if (push(generation)) return true;
    ++drops_;
    return false;
  }

 private:
  std::atomic<uint32_t> generation_{0};
  std::atomic<uint32_t> drops_{0};
};

enum class Sim : uint8_t { Unknown, Ready, Missing, Pin, Puk, Error };

inline int unsignedNumber(std::string_view value) {
  if (value.empty() || value.size() > 4) return -1;
  int result = 0;
  for (char ch : value) {
    if (ch < '0' || ch > '9') return -1;
    result = result * 10 + (ch - '0');
  }
  return result;
}

inline std::string_view trim(std::string_view value) {
  const auto first = value.find_first_not_of(" \t");
  return first == std::string_view::npos ? std::string_view{} :
      value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

inline int registration(std::string_view reply) {
  constexpr std::string_view prefix = "+CEREG:";
  if (reply.substr(0, prefix.size()) != prefix) return -1;
  const auto data = reply.substr(prefix.size());
  const auto comma = data.find(',');
  if (comma == std::string_view::npos || unsignedNumber(trim(data.substr(0, comma))) < 0) return -1;
  const auto fields = data.substr(comma + 1);
  const auto status = unsignedNumber(trim(fields.substr(0, fields.find(','))));
  return status <= 10 ? status : -1;
}

inline int signal(std::string_view reply) {
  constexpr std::string_view prefix = "+CSQ:";
  if (reply.substr(0, prefix.size()) != prefix) return -1;
  const auto data = reply.substr(prefix.size());
  const int rssi = unsignedNumber(trim(data.substr(0, data.find(','))));
  return rssi <= 31 ? rssi : -1;
}

inline Sim simStatus(std::string_view reply, int cmeError) {
  if (reply == "+CPIN: READY") return Sim::Ready;
  if (reply == "+CPIN: SIM PIN" || cmeError == 11) return Sim::Pin;
  if (reply == "+CPIN: SIM PUK" || cmeError == 12) return Sim::Puk;
  if (reply == "+CPIN: NOT INSERTED" || cmeError == 10) return Sim::Missing;
  return cmeError >= 0 ? Sim::Error : Sim::Unknown;
}

inline bool validApn(std::string_view apn) {
  if (apn.empty() || apn.size() > 63 || apn.front() == '.' || apn.back() == '.') return false;
  for (const char character : apn) {
    if ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
        (character >= '0' && character <= '9') || character == '-' || character == '.') continue;
    return false;
  }
  return apn.find("..") == std::string_view::npos;
}

enum class Terminal : uint8_t { None, Ok, Error, Connect, NoCarrier, PoweredDown };

// A completed command owns its line only until the next byte that starts a line.
struct LineReader {
  std::array<char, 384> line{};
  size_t used = 0;
  bool overflow = false;

  bool push(uint8_t ch) {
    if (ch == '\r' || ch == '\n') {
      if (overflow || used == 0) {
        clear();
        return false;
      }
      line[used] = 0;
      used = 0;
      return true;
    }
    if (ch < 32 || ch > 126 || used >= line.size() - 1) {
      overflow = true;
      return false;
    }
    if (!overflow) line[used++] = static_cast<char>(ch);
    return false;
  }

  void clear() { used = 0; overflow = false; line[0] = 0; }
  std::string_view value() const { return trim(line.data()); }
};

inline Terminal terminal(std::string_view line, int& cmeError) {
  if (line == "OK") return Terminal::Ok;
  if (line == "CONNECT" || line.substr(0, 8) == "CONNECT ") return Terminal::Connect;
  if (line == "NO CARRIER") return Terminal::NoCarrier;
  if (line == "POWERED DOWN") return Terminal::PoweredDown;
  if (line.substr(0, 11) == "+CME ERROR:") {
    const auto message = trim(line.substr(11));
    cmeError = unsignedNumber(message);
    if (message == "operation not supported" || message == "Operation not supported") cmeError = 4;
    if (message == "Not fixed now" || message == "not fixed now") cmeError = 516;
    if (message == "SIM not inserted") cmeError = 10;
    if (message == "SIM PIN required") cmeError = 11;
    if (message == "SIM PUK required") cmeError = 12;
    return Terminal::Error;
  }
  if (line == "ERROR" || line == "BUSY" || line == "NO ANSWER" || line.substr(0, 11) == "+CMS ERROR:")
    return Terminal::Error;
  return Terminal::None;
}

}  // namespace pixovue::cellular_usb
