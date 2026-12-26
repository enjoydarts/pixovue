#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "CellularPolicy.hpp"

namespace pixovue::cellular::dns {

constexpr size_t maxPacket = 512;

enum class Status : uint8_t { Invalid, NoAddress, PrivateAddress, Address };
struct Result {
  Status status = Status::Invalid;
  uint32_t address = 0;  // Host byte order.
};

inline size_t makeQuery(std::string_view host, uint16_t id, uint8_t* data, size_t capacity) {
  if (!data || host.empty() || host.size() > 253 || capacity < host.size() + 18) return 0;
  for (size_t i = 0; i < 12; ++i) data[i] = 0;
  data[0] = static_cast<uint8_t>(id >> 8);
  data[1] = static_cast<uint8_t>(id);
  data[2] = 1;  // Recursion desired.
  data[5] = 1;  // One question.
  size_t cursor = 12;
  while (!host.empty()) {
    const auto point = host.find('.');
    const auto label = host.substr(0, point);
    if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') return 0;
    data[cursor++] = static_cast<uint8_t>(label.size());
    for (const char ch : label) {
      if (!detail::alpha(ch) && !detail::digit(ch) && ch != '-') return 0;
      data[cursor++] = static_cast<uint8_t>(detail::lower(ch));
    }
    if (point == std::string_view::npos) break;
    host.remove_prefix(point + 1);
    if (host.empty()) return 0;
  }
  data[cursor++] = 0;  // Root label.
  data[cursor++] = 0;
  data[cursor++] = 1;  // A.
  data[cursor++] = 0;
  data[cursor++] = 1;  // IN.
  return cursor;
}

namespace wire {

inline uint16_t word(const uint8_t* data, size_t at) {
  return static_cast<uint16_t>(uint16_t(data[at]) << 8 | data[at + 1]);
}

struct Name {
  std::array<char, 253> text{};
  size_t size = 0;
  std::string_view view() const { return {text.data(), size}; }
};

inline bool equal(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
      std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return detail::lower(x) == detail::lower(y); });
}

inline bool readName(const uint8_t* data, size_t size, size_t& cursor, Name& name) {
  name.size = 0;
  size_t pos = cursor;
  bool jumped = false;
  unsigned links = 0;
  while (pos < size) {
    const uint8_t label = data[pos++];
    if ((label & 0xc0) == 0xc0) {
      if (pos >= size || ++links > 24) return false;
      const size_t target = (size_t(label & 63) << 8) | data[pos++];
      if (target < 12 || target >= pos - 2) return false;
      if (!jumped) cursor = pos;
      jumped = true;
      pos = target;
    } else if (label == 0) {
      if (!jumped) cursor = pos;
      return true;
    } else {
      if (label > 63 || pos + label > size || name.size + (name.size != 0) + label > name.text.size()) return false;
      if (name.size) name.text[name.size++] = '.';
      for (unsigned i = 0; i < label; ++i) {
        const char ch = static_cast<char>(data[pos++]);
        if (!detail::alpha(ch) && !detail::digit(ch) && ch != '-' && ch != '_') return false;
        name.text[name.size++] = detail::lower(ch);
      }
    }
  }
  return false;
}

} // namespace wire

inline Result parseAnswer(const uint8_t* data, size_t size, uint16_t id, std::string_view host) {
  if (!data || size < 12 || size > maxPacket || wire::word(data, 0) != id ||
      wire::word(data, 4) != 1 || (wire::word(data, 2) & 0xfa00) != 0x8000) return {};
  const unsigned answers = wire::word(data, 6);
  const uint8_t rcode = data[3] & 15;
  size_t questionEnd = 12;
  wire::Name current, owner, alias;
  if (!wire::readName(data, size, questionEnd, current) || !wire::equal(current.view(), host) ||
      questionEnd + 4 > size || wire::word(data, questionEnd) != 1 ||
      wire::word(data, questionEnd + 2) != 1) return {};
  if (rcode) return {Status::NoAddress, 0};
  questionEnd += 4;

  for (unsigned depth = 0; depth < 8; ++depth) {
    size_t pos = questionEnd;
    bool hasAlias = false;
    uint32_t address = 0;
    for (unsigned i = 0; i < answers; ++i) {
      if (!wire::readName(data, size, pos, owner) || pos + 10 > size) return {};
      const auto rrType = wire::word(data, pos);
      const auto rrClass = wire::word(data, pos + 2);
      const size_t rdataSize = wire::word(data, pos + 8);
      pos += 10;
      const size_t rdataEnd = pos + rdataSize;
      if (rdataEnd > size) return {};
      if (rrClass == 1 && wire::equal(owner.view(), current.view())) {
        if (rrType == 1) {
          if (rdataSize != 4) return {};
          const uint32_t value = uint32_t(data[pos]) << 24 | uint32_t(data[pos + 1]) << 16 |
              uint32_t(data[pos + 2]) << 8 | uint32_t(data[pos + 3]);
          if (!lteAllowsIpv4(value)) return {Status::PrivateAddress, 0};
          if (!address) address = value;
        } else if (rrType == 5) {
          if (hasAlias || !wire::readName(data, size, pos, alias) || pos != rdataEnd || alias.size == 0) return {};
          hasAlias = true;
        }
      }
      pos = rdataEnd;
    }
    if (address) return hasAlias ? Result{} : Result{Status::Address, address};
    if (!hasAlias) return {Status::NoAddress, 0};
    current = alias;
  }
  return {};
}

} // namespace pixovue::cellular::dns
