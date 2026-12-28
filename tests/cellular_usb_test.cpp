// The Arduino compatibility header defines this macro before the App includes the protocol.
#define word(...) incompatibleArduinoWord(__VA_ARGS__)
#include "CellularUsbProtocol.hpp"
#undef word

#include <cassert>
#include <vector>

using namespace pixovue::cellular_usb;

namespace {
std::vector<uint8_t> configuration() {
  std::vector<uint8_t> bytes{9, 2, 0, 0, 4, 1, 0, 0x80, 1};
  for (uint8_t iface = 0; iface < 4; ++iface) {
    bytes.insert(bytes.end(), {9, 4, iface, 0, 2, 0xff, 0xff, 0xff, 0});
    bytes.insert(bytes.end(), {7, 5, static_cast<uint8_t>(0x81 + iface), 2, 0, 2, 0});
    bytes.insert(bytes.end(), {7, 5, static_cast<uint8_t>(1 + iface), 2, 0, 2, 0});
  }
  bytes[2] = static_cast<uint8_t>(bytes.size());
  return bytes;
}

Descriptor describe(const std::vector<uint8_t>& bytes, uint16_t device = 0x0121) {
  return parseDescriptor(0x2c7c, device, bytes.data(), bytes.size());
}
}  // namespace

int main() {
  const auto bytes = configuration();
  const auto descriptor = describe(bytes);
  assert(descriptor.complete && descriptor.ec21Candidate());
  assert(descriptor.find(2)->in.address == 0x83 && descriptor.find(2)->out.address == 3);
  assert(descriptor.find(3)->in.packetSize == 512 && descriptor.find(3)->out.packetSize == 512);
  assert(!describe(bytes, 0x0125).ec21Candidate());
  const auto fingerprint = profileFingerprint(descriptor, "EC21J", "EC21J_FAKE");
  assert(fingerprint && fingerprint == profileFingerprint(describe(bytes), "EC21J", "EC21J_FAKE"));
  assert(fingerprint != profileFingerprint(descriptor, "EC21J", "EC21J_TEST"));
  assert(profileFingerprint(descriptor, {}, "EC21J_FAKE") == 0);

  auto changed = bytes;
  const size_t modem = 9 + 3 * (9 + 14);
  changed[modem + 9 + 2] = 0x85;
  assert(describe(changed).ec21Candidate());
  assert(fingerprint != profileFingerprint(describe(changed), "EC21J", "EC21J_FAKE"));
  changed[modem + 9 + 2] = 0x83;  // Shared AT and modem endpoint.
  assert(!describe(changed).ec21Candidate());
  changed[modem + 9 + 2] = 4;  // Duplicate OUT, missing IN.
  assert(!describe(changed).complete);
  changed = bytes;
  changed[modem + 5] = 2;  // CDC rather than vendor serial.
  assert(!describe(changed).ec21Candidate());
  changed = bytes;
  changed[modem + 2] = 2;  // Duplicate alternate-zero interface.
  assert(!describe(changed).complete);
  changed = bytes;
  changed[modem + 9] = 0;  // Zero-length descriptor must terminate parsing.
  assert(!describe(changed).complete);
  for (size_t limit = 0; limit < bytes.size(); ++limit)
    assert(!parseDescriptor(0x2c7c, 0x0121, bytes.data(), limit).complete);

  assert(validApn("vmobile.jp") && validApn("private-one.example"));
  for (std::string_view invalid : {"", ".example", "a..b", "a b", "a\"b", "a\rb", "a/b"})
    assert(!validApn(invalid));
  assert(registration("+CEREG: 0,1") == 1);
  assert(registration("+CEREG: 2,5,\"01\",\"1234\",7") == 5);
  assert(registration("+CEREG: 5") == -1);  // Unsolicited status, not a query response.
  assert(signal("+CSQ: 0,0") == 0);
  assert(signal("+CSQ: 31,99") == 31);
  assert(signal("+CSQ: 99,99") == -1);
  assert(signal("+CSQ: 13") == -1);
  assert(signal("+CSQ: 13,8") == -1);
  assert(inService(registration("+CEREG: 0,1")));
  assert(inService(registration("+CEREG: 0,5")));
  assert(!inService(registration("+CEREG: 0,2")));
  assert(!inService(registration("+CEREG: 5")));

  assert(operatorName("+COPS: 0,0,\"JP DOCOMO\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"NTTDoCoMo\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"NTT DOCOMO\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"NTT DOCOMO NTT DOCOMO\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"NTT DOCOMONTT DOCOMO\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"NTT DOCOMO NTT DOCOMO NTT DOCOMO\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"nTt dOcOmO ntt docomo\",7") == "docomo");
  assert(operatorName("+COPS: 0,0,\"JP DOCOMOJP DOCOMO\",7") == "docomo");
  assert(operatorName("+COPS: 1,1,\"DoCoMo\"") == "docomo");
  assert(operatorName("+COPS: 4,0,\"SoftBank Corp.\",7") == "SoftBank");
  assert(operatorName("+COPS: 0,2,\"44010\",7") == "docomo");
  assert(operatorName("+COPS: 0,2,\"44011\",7") == "Rakuten");
  assert(operatorName("+COPS: 0,2,\"44020\",7") == "SoftBank");
  assert(operatorName("+COPS: 0,2,\"44050\",7") == "au");
  assert(operatorName("+COPS: 0,0,\"44051\",7") == "au");
  assert(operatorName("+COPS: 0,1,\" Example, Co. \",7") == "Example, Co.");
  assert(operatorName("+COPS: 0,0,\"Example, Co. Example, Inc.\",7") == "Example, Co. Example, Inc.");
  for (const auto invalid : {"+COPS: 0", "+COPS: 2,0,\"NTT DOCOMO\",7",
                            "+COPS: 0,2,\"99999\",7", "+COPS: 0,2,\"docomo\",7",
                            "+COPS: 0,0,\"\",7", "+COPS: 0,0,\"docomo\",2",
                            "+COPS: (2,\"docomo\",\"docomo\",\"44010\",7)",
                            "+COPS: 0,0,\"docomo,7", "+COPS: 0,0,\"docomo\",7,0",
                            "+COPS: 0,0,\"bad\rname\",7",
                            "+COPS: 0,0,\"0123456789abcdefghijklmnopqrstuvwxyz\",7"})
    assert(operatorName(invalid).empty());

  const OperationFence fence{7, UINT32_MAX};
  assert(!fence.disconnected(7) && fence.disconnected(8));
  assert(!fence.cancelled(UINT32_MAX) && fence.cancelled(0));
  assert(!deadlineReached(UINT32_MAX - 10, 20));
  assert(!deadlineReached(19, 20));
  assert(deadlineReached(20, 20) && deadlineReached(21, 20));

  TransferState rx, tx;
  assert(rx.submit() && tx.submit());
  assert(!rx.submit());  // A pending transfer still owns its buffer.
  assert(rx.complete() && !rx.pending());
  assert(!rx.complete());  // A duplicate completion does not recycle it.
  assert(tx.pending());   // Disconnect can release buffers only after both callbacks.
  assert(tx.complete() && !rx.pending() && !tx.pending());
  rx.consume();
  tx.consume();
  assert(!rx.ready() && !tx.ready());
  assert(rx.submit());
  rx.rejected();  // Submit failed and no callback will follow.
  assert(!rx.pending() && !rx.ready());

  TransmitGate gate;
  constexpr size_t transferBytes = 2048;
  std::vector<uint32_t> packets;
  const auto enqueue = [&](uint32_t generation) {
    if (packets.size() == 2) return false;
    packets.push_back(generation);
    return true;
  };
  assert(!gate.enqueue(100, transferBytes, enqueue));
  assert(packets.empty() && gate.drops() == 0);
  gate.enable(true);
  assert(!gate.enqueue(0, transferBytes, enqueue));
  assert(!gate.enqueue(transferBytes + 1, transferBytes, enqueue));
  assert(gate.enqueue(transferBytes, transferBytes, enqueue));
  assert(gate.enqueue(30, transferBytes, enqueue));
  assert(!gate.enqueue(60, transferBytes, enqueue));
  assert(gate.drops() == 1 && gate.current(packets[0]) && gate.current(packets[1]));

  const uint32_t old = packets[0];
  packets.clear();
  assert(gate.enqueue(10, transferBytes, [&](uint32_t generation) {
    // The old lwIP sender resumes after disconnect and a new PPP session.
    gate.enable(false);
    gate.enable(true);
    return enqueue(generation);
  }));
  assert(packets[0] == old && !gate.current(packets[0]));
  assert(gate.enqueue(10, transferBytes, enqueue) && gate.current(packets[1]));

  LineReader reader;
  int error = -1;
  const auto feed = [&](std::string_view data) {
    std::vector<Terminal> results;
    for (auto value : data)
      if (reader.push(static_cast<uint8_t>(value))) results.push_back(terminal(reader.value(), error));
    return results;
  };
  assert(feed("\r\n+CP").empty());
  const auto first = feed("IN: READY\r\n+CREG: 1\r\nOK\r\n");
  assert((first == std::vector<Terminal>{Terminal::None, Terminal::None, Terminal::Ok}));
  assert(simStatus("+CPIN: READY", -1) == Sim::Ready);
  assert(feed("+CME ERROR: operation not supported\r\n").front() == Terminal::Error && error == 4);
  assert(feed("+CME ERROR: Not fixed now\r\n").front() == Terminal::Error && error == 516);
  assert(feed("+CME ERROR: 516\r\n").front() == Terminal::Error && error == 516);
  assert(feed("+CME ERROR: SIM not inserted\r\n").front() == Terminal::Error);
  assert(simStatus({}, error) == Sim::Missing);
  assert(feed("CONNECT 115200\r").front() == Terminal::Connect);
  for (size_t i = 0; i < reader.line.size() + 1; ++i) assert(!reader.push('A'));
  assert(feed("\r\nNO CARRIER\r\n").front() == Terminal::NoCarrier);
}
