#include "../firmware/shared/Board.hpp"
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
  assert(argc == 2);
  std::ifstream input(argv[1], std::ios::binary);
  std::string json((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  tab5::Board board;
  assert(tab5::decodeBoard(json.data(), json.size(), board));
  assert(board.valid && board.quoteCount == (board.extraUS ? 10 : 7));
  const auto originalCount = board.quoteCount;
  int index = board.quoteIndex(board.focus);
  assert(index >= 0);
  assert(board.quotes[index].hasPrice);
  std::string invalid = json;
  auto at = invalid.find("\"version\":1");
  assert(at != std::string::npos);
  invalid.replace(at, 11, "\"version\":2");
  assert(!tab5::decodeBoard(invalid.data(), invalid.size(), board));
  assert(board.valid && board.quoteCount == originalCount);
  invalid = json;
  auto invalidDate = invalid.find("2026-12-11");
  assert(invalidDate != std::string::npos);
  invalid.replace(invalidDate, 10, "2026-02-31");
  assert(!tab5::decodeBoard(invalid.data(), invalid.size(), board));
  assert(board.valid);

  tab5::Board previous = board;
  previous.replay = false;
  previous.sequence = 10;
  tab5::Board updated = previous;
  updated.sequence = 1;
  updated.generatedAt += 1;
  assert(tab5::acceptsBoard(previous, updated, updated.generatedAt));
  assert(!tab5::acceptsBoard(previous, updated, updated.generatedAt + 121));
  updated.quotes[index].day -= 1;
  assert(!tab5::acceptsBoard(previous, updated, updated.generatedAt));

  const std::string favorite = R"json({
    "id":"AAPL.US","kind":"delayed","quality":"ok","source":"fixture",
    "day":"2026-12-11","as_of":"2026-12-11T15:00:00Z","fetched_at":"2026-12-11T15:00:30Z",
    "price_e4":1050000,"prev_e4":1000000,"change_bp":500,
    "series":[{"d":"2026-12-10","c":1000000}]
  })json";
  tab5::detail::Json entry;
  tab5::detail::Parser parser(favorite.data(), favorite.size());
  assert(parser.parse(entry));
  int64_t generated;
  assert(tab5::detail::timestamp("2026-12-11T15:00:30Z", generated));
  tab5::Quote favoriteQuote;
  assert(!tab5::detail::parseQuote(entry, favoriteQuote, true, generated));
  assert(tab5::detail::parseQuote(entry, favoriteQuote, true, generated, true));
  assert(favoriteQuote.custom && std::string(favoriteQuote.ticker) == "AAPL.US");
  assert(favoriteQuote.price == 1050000 && favoriteQuote.seriesCount == 1);
}
