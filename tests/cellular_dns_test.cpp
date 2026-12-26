#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <vector>

#include "../firmware/pixovue/CellularDns.hpp"

using namespace pixovue::cellular::dns;

namespace {

constexpr uint16_t id = 0xbeef;
constexpr std::string_view host = "api.pixovue.example";

std::vector<uint8_t> baseResponse(unsigned answers) {
  std::array<uint8_t, maxPacket> query{};
  const size_t size = makeQuery(host, id, query.data(), query.size());
  assert(size == host.size() + 18);
  std::vector<uint8_t> result(query.begin(), query.begin() + size);
  result[2] = 0x81;
  result[3] = 0x80;
  result[7] = static_cast<uint8_t>(answers);
  return result;
}

Result parse(const std::vector<uint8_t>& response, uint16_t transaction = id, std::string_view name = host) {
  return parseAnswer(response.data(), response.size(), transaction, name);
}

void record(std::vector<uint8_t>& response, uint8_t pointer, uint8_t type, std::initializer_list<uint8_t> data) {
  response.insert(response.end(), {0xc0, pointer, 0, type, 0, 1, 0, 0, 0, 60, 0, static_cast<uint8_t>(data.size())});
  response.insert(response.end(), data);
}

void queryEncodingAndValidation() {
  std::array<uint8_t, maxPacket> query{};
  const auto size = makeQuery("Api.Example.COM", 0x1234, query.data(), query.size());
  constexpr std::array<uint8_t, 33> expected {{
    0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 3, 'a', 'p', 'i',
    7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1
  }};
  assert(size == expected.size() && std::equal(expected.begin(), expected.end(), query.begin()));
  assert(makeQuery("host.", id, query.data(), query.size()) == 0);
  assert(makeQuery("a..host", id, query.data(), query.size()) == 0);
  assert(makeQuery("-a.host", id, query.data(), query.size()) == 0);
  assert(makeQuery("https://host", id, query.data(), query.size()) == 0);
  assert(makeQuery("api.example.com", id, query.data(), size - 1) == 0);
  assert(makeQuery("api.example.com", id, nullptr, query.size()) == 0);
}

void responses() {
  auto direct = baseResponse(1);
  record(direct, 12, 1, {1, 1, 1, 1});
  assert(parse(direct).status == Status::Address && parse(direct).address == 0x01010101);
  assert(parse(direct, id, "API.PIXOVUE.EXAMPLE").status == Status::Address);
  assert(parse(direct, id + 1).status == Status::Invalid);
  assert(parse(direct, id, "other.example").status == Status::Invalid);
  for (size_t size = 0; size < direct.size(); ++size)
    assert(parseAnswer(direct.data(), size, id, host).status == Status::Invalid);

  auto privateAddress = baseResponse(2);
  record(privateAddress, 12, 1, {9, 9, 9, 9});
  record(privateAddress, 12, 1, {192, 168, 1, 1});
  assert(parse(privateAddress).status == Status::PrivateAddress);
  auto absent = baseResponse(0);
  assert(parse(absent).status == Status::NoAddress);
  absent[3] = 0x83;
  assert(parse(absent).status == Status::NoAddress);
  absent[2] |= 2;
  assert(parse(absent).status == Status::Invalid);

  const auto querySize = baseResponse(0).size();
  auto aliased = baseResponse(2);
  record(aliased, 12, 5, {4, 'e', 'd', 'g', 'e', 0xc0, 16});
  const auto aliasOffset = static_cast<uint8_t>(querySize + 12);
  record(aliased, aliasOffset, 1, {8, 8, 4, 4});
  assert(parse(aliased).status == Status::Address && parse(aliased).address == 0x08080404);

  auto unrelated = baseResponse(1);
  record(unrelated, 16, 1, {8, 8, 4, 4});
  assert(parse(unrelated).status == Status::NoAddress);
  auto forwardPointer = baseResponse(1);
  record(forwardPointer, static_cast<uint8_t>(querySize), 1, {8, 8, 4, 4});
  assert(parse(forwardPointer).status == Status::Invalid);
  auto aliasCycle = baseResponse(1);
  record(aliasCycle, 12, 5, {0xc0, 12});
  assert(parse(aliasCycle).status == Status::Invalid);
  auto invalidCname = baseResponse(1);
  record(invalidCname, 12, 5, {4, 'e', 'd', 'g', 'e', 0, 0});
  assert(parse(invalidCname).status == Status::Invalid);
}

} // namespace

int main() {
  queryEncodingAndValidation();
  responses();
}
