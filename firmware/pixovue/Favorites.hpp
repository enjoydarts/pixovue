#pragma once

#include "generated/Board.hpp"

#include <algorithm>
#include <cstring>

namespace miruba {

struct FavoriteItem {
  char ticker[32]{};
  char name[64]{};
};

struct FavoritesData {
  // Four pages hold the initial watchlist and room for user additions.
  FavoriteItem items[32]{};
  uint8_t count = 0;
};

struct FavoriteSummaryItem {
  char ticker[32]{};
  char name[64]{};
  int32_t day = 0;
  int64_t asOf = 0;
  int64_t priceE4 = 0;
  int32_t changeBp = 0;
  uint8_t kind = 2;     // 0 daily, 1 delayed, 2 missing
  uint8_t quality = 2;  // 0 ok, 1 stale, 2 missing
  bool hasPrice = false;
  bool hasChange = false;
  bool hasDay = false;
  bool hasAsOf = false;
};

struct FavoriteSummaryData {
  FavoriteSummaryItem items[32]{};
  uint8_t count = 0;
};

inline void copyUtf8(char* target, size_t capacity, const char* source) {
  if (!capacity) return;
  size_t length = std::strlen(source);
  size_t count = std::min(length, capacity - 1);
  while (count && (static_cast<unsigned char>(source[count]) & 0xC0) == 0x80)
    --count;
  std::memcpy(target, source, count);
  target[count] = 0;
}

inline bool parseFavorites(const char* data, size_t size, FavoritesData& result) {
  using namespace tab5::detail;
  Json root;
  Parser parser(data, size);
  if (!parser.parse(root) || !exactKeys(root, {"items"}))
    return false;
  const auto* items = root.get("items");
  if (!items || items->type != Json::Array || items->array.size() > 32)
    return false;
  FavoritesData parsed;
  for (const auto& item : items->array) {
    const char* ticker;
    const char* name;
    if (!exactKeys(item, {"ticker", "name"}) || !text(item.get("ticker"), ticker) ||
        !text(item.get("name"), name) || !*ticker || std::strlen(ticker) >= sizeof(parsed.items[0].ticker) ||
        !*name)
      return false;
    for (const char* c = ticker; *c; ++c)
      if (!( (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
             *c == '.' || *c == '-' || *c == '^' || *c == '_'))
        return false;
    for (uint8_t i = 0; i < parsed.count; ++i)
      if (std::strcmp(parsed.items[i].ticker, ticker) == 0)
        return false;
    std::strncpy(parsed.items[parsed.count].ticker, ticker, sizeof(parsed.items[0].ticker) - 1);
    copyUtf8(parsed.items[parsed.count].name, sizeof(parsed.items[0].name), name);
    ++parsed.count;
  }
  result = parsed;
  return true;
}

inline bool parseFavoriteSummary(const char* data, size_t size,
                                 FavoriteSummaryData& summary, FavoritesData& favorites) {
  using namespace tab5::detail;
  Json root;
  Parser parser(data, size);
  if (!parser.parse(root) || !exactKeys(root, {"items"})) return false;
  const Json* items = root.get("items");
  if (!items || items->type != Json::Array || items->array.size() > 32) return false;
  FavoriteSummaryData parsed;
  FavoritesData parsedFavorites;
  static const char* const kinds[] = {"daily", "delayed", "missing"};
  static const char* const qualities[] = {"ok", "stale", "missing"};
  for (const Json& item : items->array) {
    if (!exactKeys(item, {"ticker", "name", "price_e4", "change_bp", "kind", "quality", "day", "as_of"}))
      return false;
    const char *ticker, *name;
    if (!text(item.get("ticker"), ticker) || !text(item.get("name"), name) ||
        !*ticker || !*name || std::strlen(ticker) >= sizeof(parsed.items[0].ticker)) return false;
    for (const char* c = ticker; *c; ++c)
      if (!( (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
             *c == '.' || *c == '-' || *c == '^' || *c == '_')) return false;
    for (uint8_t i = 0; i < parsed.count; ++i)
      if (std::strcmp(parsed.items[i].ticker, ticker) == 0) return false;
    auto& out = parsed.items[parsed.count];
    std::strncpy(out.ticker, ticker, sizeof(out.ticker) - 1);
    copyUtf8(out.name, sizeof(out.name), name);
    const Json* price = item.get("price_e4");
    const Json* change = item.get("change_bp");
    int64_t numberValue;
    if (!price || (price->type != Json::Null &&
        (!number(price, numberValue) || numberValue < 0))) return false;
    if (price->type == Json::Number) { out.hasPrice = true; out.priceE4 = price->number; }
    if (!change || (change->type != Json::Null &&
        (!number(change, numberValue) || numberValue < INT32_MIN || numberValue > INT32_MAX))) return false;
    if (change->type == Json::Number) { out.hasChange = true; out.changeBp = int32_t(change->number); }
    if (!parseEnum(item.get("kind"), kinds, out.kind) ||
        !parseEnum(item.get("quality"), qualities, out.quality)) return false;
    const Json* day = item.get("day");
    const Json* asOf = item.get("as_of");
    const char* value;
    if (!day || (day->type != Json::Null &&
        (!text(day, value) || !date(value, out.day)))) return false;
    out.hasDay = day->type == Json::String;
    if (!asOf || (asOf->type != Json::Null &&
        (!text(asOf, value) || !timestamp(value, out.asOf)))) return false;
    out.hasAsOf = asOf->type == Json::String;
    std::strncpy(parsedFavorites.items[parsedFavorites.count].ticker, ticker,
                 sizeof(parsedFavorites.items[0].ticker) - 1);
    copyUtf8(parsedFavorites.items[parsedFavorites.count].name, sizeof(parsedFavorites.items[0].name), name);
    ++parsed.count;
    ++parsedFavorites.count;
  }
  summary = parsed;
  favorites = parsedFavorites;
  return true;
}

inline bool parseFavoriteQuote(const char* data, size_t size, const char* expectedTicker,
                               bool replay, int64_t now, char* name, size_t nameSize,
                               tab5::Quote& quote) {
  using namespace tab5::detail;
  Json root;
  Parser parser(data, size);
  const char* ticker;
  const char* label;
  if (!parser.parse(root) || !exactKeys(root, {"ticker", "name", "quote"}) ||
      !text(root.get("ticker"), ticker) || !text(root.get("name"), label) ||
      std::strcmp(ticker, expectedTicker) != 0 || !*label)
    return false;
  tab5::Quote parsed;
  if (!parseQuote(*root.get("quote"), parsed, replay, now, true) || !parsed.custom ||
      std::strcmp(parsed.ticker, expectedTicker) != 0)
    return false;
  copyUtf8(name, nameSize, label);
  quote = parsed;
  return true;
}

}  // namespace miruba
