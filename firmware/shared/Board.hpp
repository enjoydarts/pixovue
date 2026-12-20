#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <vector>

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif

#include "Selection.hpp"

namespace tab5 {

struct Point {
  int32_t day = 0;
  int64_t close = 0;
};
struct Quote {
  Symbol id = Symbol::N225;
  bool custom = false;
  char ticker[32]{};
  uint8_t kind = 0;     // 0 daily, 1 delayed, 2 missing
  uint8_t quality = 0;  // 0 ok, 1 stale, 2 missing
  uint8_t source = 0;   // 0 eodhd, 1 jquants, 2 fixture, 3 none
  bool hasDay = false, hasAsOf = false, hasFetchedAt = false;
  bool hasPrice = false, hasPrevious = false, hasChange = false;
  int32_t day = 0;
  int64_t asOf = 0, fetchedAt = 0, price = 0, previous = 0;
  int32_t changeBp = 0;
  Point series[60]{};
  uint8_t seriesCount = 0;
};

enum class SessionPhase : uint8_t { Unknown, Pre, Open, Break, Post, Closed };
enum class SessionEvent : uint8_t { Unknown, Open, Break, Resume, Close };

struct Session {
  int32_t day = 0;
  SessionPhase phase = SessionPhase::Unknown;
  SessionEvent nextEvent = SessionEvent::Unknown;
  int64_t nextAt = 0;
};

struct Board {
  bool valid = false;
  bool replay = false, extraUS = false;
  uint64_t sequence = 0;
  int64_t generatedAt = 0;
  Session jp, us;
  uint16_t pollSeconds = 300;
  Symbol focus = Symbol::GSPC;
  Quote quotes[10]{};
  uint8_t quoteCount = 0;
  int quoteIndex(Symbol id) const {
    for (uint8_t i = 0; i < quoteCount; ++i)
      if (quotes[i].id == id)
        return i;
    return -1;
  }
};

namespace detail {
#if defined(ARDUINO_ARCH_ESP32)
template <typename T>
class ParserAllocator {
 public:
  using value_type = T;

  ParserAllocator() = default;
  template <typename U>
  ParserAllocator(const ParserAllocator<U>&) noexcept {}

  T* allocate(size_t count) {
    if (count > SIZE_MAX / sizeof(T))
      std::abort();
    void* storage = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!storage)
      storage = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_8BIT);
    if (!storage)
      std::abort();
    return static_cast<T*>(storage);
  }

  void deallocate(T* storage, size_t) noexcept { heap_caps_free(storage); }

  template <typename U>
  bool operator==(const ParserAllocator<U>&) const noexcept {
    return true;
  }
  template <typename U>
  bool operator!=(const ParserAllocator<U>&) const noexcept {
    return false;
  }
};

template <typename T>
using JsonVector = std::vector<T, ParserAllocator<T>>;
#else
template <typename T>
using JsonVector = std::vector<T>;
#endif

struct Json {
  enum Type { Null, Bool, Number, String, Array, Object } type = Null;
  bool boolean = false;
  int64_t number = 0;
  std::string string;
  JsonVector<Json> array;
  JsonVector<std::pair<std::string, Json>> object;
  const Json* get(const char* key) const {
    if (type != Object)
      return nullptr;
    for (const auto& item : object)
      if (item.first == key)
        return &item.second;
    return nullptr;
  }
};

class Parser {
  const char* p_;
  const char* end_;
  unsigned nodes_ = 0;
  void ws() {
    while (p_ < end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t'))
      ++p_;
  }
  bool string(std::string& out) {
    if (p_ == end_ || *p_++ != '"')
      return false;
    while (p_ < end_ && *p_ != '"') {
      unsigned char c = static_cast<unsigned char>(*p_++);
      if (c < 0x20)
        return false;
      if (c != '\\') {
        out.push_back(static_cast<char>(c));
        continue;
      }
      if (p_ == end_)
        return false;
      char e = *p_++;
      switch (e) {
        case '"':
        case '\\':
        case '/':
          out.push_back(e);
          break;
        case 'b':
          out.push_back('\b');
          break;
        case 'f':
          out.push_back('\f');
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'u': {
          if (end_ - p_ < 4)
            return false;
          unsigned code = 0;
          for (int i = 0; i < 4; ++i) {
            char h = *p_++;
            code <<= 4;
            if (h >= '0' && h <= '9')
              code += h - '0';
            else if (h >= 'a' && h <= 'f')
              code += h - 'a' + 10;
            else if (h >= 'A' && h <= 'F')
              code += h - 'A' + 10;
            else
              return false;
          }
          if (code >= 0xd800 && code <= 0xdfff)
            return false;
          if (code < 0x80)
            out.push_back(static_cast<char>(code));
          else if (code < 0x800) {
            out.push_back(char(0xc0 | (code >> 6)));
            out.push_back(char(0x80 | (code & 63)));
          } else {
            out.push_back(char(0xe0 | (code >> 12)));
            out.push_back(char(0x80 | ((code >> 6) & 63)));
            out.push_back(char(0x80 | (code & 63)));
          }
          break;
        }
        default:
          return false;
      }
    }
    if (p_ == end_)
      return false;
    ++p_;
    return true;
  }
  bool value(Json& out, unsigned depth) {
    ws();
    if (p_ == end_ || depth > 8 || ++nodes_ > 5000)
      return false;
    if (*p_ == '{') {
      ++p_;
      out.type = Json::Object;
      ws();
      if (p_ < end_ && *p_ == '}') {
        ++p_;
        return true;
      }
      while (p_ < end_) {
        std::string key;
        if (!string(key))
          return false;
        ws();
        if (p_ == end_ || *p_++ != ':')
          return false;
        Json child;
        if (!value(child, depth + 1))
          return false;
        for (const auto& old : out.object)
          if (old.first == key)
            return false;
        out.object.emplace_back(std::move(key), std::move(child));
        ws();
        if (p_ == end_)
          return false;
        char c = *p_++;
        if (c == '}')
          return true;
        if (c != ',')
          return false;
        ws();
      }
      return false;
    }
    if (*p_ == '[') {
      ++p_;
      out.type = Json::Array;
      ws();
      if (p_ < end_ && *p_ == ']') {
        ++p_;
        return true;
      }
      while (p_ < end_) {
        Json child;
        if (!value(child, depth + 1))
          return false;
        out.array.push_back(std::move(child));
        ws();
        if (p_ == end_)
          return false;
        char c = *p_++;
        if (c == ']')
          return true;
        if (c != ',')
          return false;
      }
      return false;
    }
    if (*p_ == '"') {
      out.type = Json::String;
      return string(out.string);
    }
    if (end_ - p_ >= 4 && std::strncmp(p_, "null", 4) == 0) {
      p_ += 4;
      out.type = Json::Null;
      return true;
    }
    if (end_ - p_ >= 4 && std::strncmp(p_, "true", 4) == 0) {
      p_ += 4;
      out.type = Json::Bool;
      out.boolean = true;
      return true;
    }
    if (end_ - p_ >= 5 && std::strncmp(p_, "false", 5) == 0) {
      p_ += 5;
      out.type = Json::Bool;
      return true;
    }
    const char* start = p_;
    if (*p_ == '-')
      ++p_;
    if (p_ == end_ || *p_ < '0' || *p_ > '9')
      return false;
    if (*p_ == '0')
      ++p_;
    else
      while (p_ < end_ && *p_ >= '0' && *p_ <= '9')
        ++p_;
    if (p_ < end_ && (*p_ == '.' || *p_ == 'e' || *p_ == 'E'))
      return false;
    int64_t number;
    const auto parsed = std::from_chars(start, p_, number);
    if (parsed.ec != std::errc{} || parsed.ptr != p_)
      return false;
    out.type = Json::Number;
    out.number = number;
    return true;
  }

 public:
  Parser(const char* data, size_t size) : p_(data), end_(data + size) {}
  template <typename Callback>
  bool parseStreamingArrays(Json& out, const char* first, const char* second, Callback callback) {
    ws();
    if (p_ == end_ || *p_++ != '{') return false;
    out.type = Json::Object;
    ws();
    if (p_ < end_ && *p_ == '}') { ++p_; ws(); return p_ == end_; }
    while (p_ < end_) {
      std::string key;
      if (!string(key)) return false;
      for (const auto& old : out.object) if (old.first == key) return false;
      ws(); if (p_ == end_ || *p_++ != ':') return false;
      const bool streamed = key == first || key == second;
      Json child;
      if (streamed) {
        ws(); if (p_ == end_ || *p_++ != '[') return false;
        child.type = Json::Array;
        ws();
        if (p_ < end_ && *p_ == ']') ++p_;
        else while (p_ < end_) {
          Json row;
          nodes_ = 0;
          if (!value(row, 1) || !callback(key.c_str(), row)) return false;
          ws(); if (p_ == end_) return false;
          char c = *p_++;
          if (c == ']') break;
          if (c != ',') return false;
        }
      } else if (!value(child, 1)) return false;
      out.object.emplace_back(std::move(key), std::move(child));
      ws(); if (p_ == end_) return false;
      char c = *p_++;
      if (c == '}') break;
      if (c != ',') return false;
      ws();
    }
    ws(); return p_ == end_;
  }
  bool parse(Json& out) {
    if (!value(out, 0))
      return false;
    ws();
    return p_ == end_;
  }
};

inline bool exactKeys(const Json& j, std::initializer_list<const char*> keys) {
  if (j.type != Json::Object || j.object.size() != keys.size())
    return false;
  for (auto key : keys)
    if (!j.get(key))
      return false;
  return true;
}
inline bool number(const Json* j, int64_t& out) {
  if (!j || j->type != Json::Number)
    return false;
  out = j->number;
  return true;
}
inline bool text(const Json* j, const char*& out) {
  if (!j || j->type != Json::String)
    return false;
  out = j->string.c_str();
  return true;
}
inline bool date(const char* s, int32_t& out) {
  if (!s || std::strlen(s) != 10 || s[4] != '-' || s[7] != '-')
    return false;
  int v[3] = {0, 0, 0};
  const int starts[3] = {0, 5, 8}, lens[3] = {4, 2, 2};
  for (int k = 0; k < 3; ++k)
    for (int i = 0; i < lens[k]; ++i) {
      char c = s[starts[k] + i];
      if (c < '0' || c > '9')
        return false;
      v[k] = v[k] * 10 + c - '0';
    }
  if (v[1] < 1 || v[1] > 12)
    return false;
  static const int monthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int maxDay = monthDays[v[1] - 1];
  if (v[1] == 2 && ((v[0] % 4 == 0 && v[0] % 100 != 0) || v[0] % 400 == 0))
    maxDay = 29;
  if (v[2] < 1 || v[2] > maxDay)
    return false;
  out = v[0] * 10000 + v[1] * 100 + v[2];
  return true;
}
inline bool timestamp(const char* s, int64_t& out) {
  if (!s || std::strlen(s) != 20 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' ||
      s[16] != ':' || s[19] != 'Z')
    return false;
  char datePart[11];
  std::memcpy(datePart, s, 10);
  datePart[10] = 0;
  int32_t d;
  if (!date(datePart, d))
    return false;
  for (int i : {11, 12, 14, 15, 17, 18})
    if (s[i] < '0' || s[i] > '9')
      return false;
  int hh = (s[11] - '0') * 10 + s[12] - '0', mm = (s[14] - '0') * 10 + s[15] - '0',
      ss = (s[17] - '0') * 10 + s[18] - '0';
  if (hh > 23 || mm > 59 || ss > 59)
    return false;
  // Civil date to Unix-day conversion.
  int y = d / 10000, m = (d / 100) % 100, day = d % 100;
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = unsigned(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = int64_t(era) * 146097 + doe - 719468;
  out = days * 86400 + hh * 3600 + mm * 60 + ss;
  return true;
}
inline bool symbol(const char* s, Symbol& out) {
  static const char* ids[] = {"N225", "TOPX",   "GSPC", "IXIC", "SOX",
                              "VIX",  "USDJPY", "DJI",  "NDX",  "NYFANG"};
  for (int i = 0; i < 10; ++i)
    if (std::strcmp(s, ids[i]) == 0) {
      out = static_cast<Symbol>(i);
      return true;
    }
  return false;
}
template <typename Enum, size_t N>
inline bool parseEnum(const Json* input, const char* const (&names)[N], Enum& out) {
  const char* value;
  if (!text(input, value))
    return false;
  for (size_t i = 0; i < N; ++i) {
    if (std::strcmp(value, names[i]) == 0) {
      out = static_cast<Enum>(i);
      return true;
    }
  }
  return false;
}

inline bool parseSession(const Json* json, int64_t generatedAt, Session& out) {
  if (!json || !exactKeys(*json, {"day", "phase", "next_at", "next_event"}))
    return false;
  static const char* const phases[] = {"unknown", "pre", "open", "break", "post", "closed"};
  static const char* const events[] = {"unknown", "open", "break", "resume", "close"};
  const char* day;
  if (!text(json->get("day"), day) || !date(day, out.day) ||
      !parseEnum(json->get("phase"), phases, out.phase) ||
      !parseEnum(json->get("next_event"), events, out.nextEvent))
    return false;

  const Json* when = json->get("next_at");
  if (out.nextEvent == SessionEvent::Unknown)
    return when->type == Json::Null;
  const char* timestampText;
  return text(when, timestampText) && timestamp(timestampText, out.nextAt) && out.nextAt > generatedAt;
}
inline bool parseQuote(const Json& j, Quote& q, bool replay, int64_t generated,
                       bool allowCustom = false) {
  if (!exactKeys(j, {"id", "kind", "quality", "source", "day", "as_of", "fetched_at", "price_e4",
                     "prev_e4", "change_bp", "series"}))
    return false;
  const char* s;
  int64_t n;
  if (!text(j.get("id"), s))
    return false;
  if (!symbol(s, q.id)) {
    if (!allowCustom || !*s || std::strlen(s) >= sizeof(q.ticker))
      return false;
    for (const char* c = s; *c; ++c)
      if (!( (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
             *c == '.' || *c == '-' || *c == '^' || *c == '_'))
        return false;
    q.custom = true;
    std::strncpy(q.ticker, s, sizeof(q.ticker) - 1);
  } else {
    std::strncpy(q.ticker, s, sizeof(q.ticker) - 1);
  }
  if (!text(j.get("kind"), s))
    return false;
  if (!std::strcmp(s, "daily"))
    q.kind = 0;
  else if (!std::strcmp(s, "delayed"))
    q.kind = 1;
  else if (!std::strcmp(s, "missing"))
    q.kind = 2;
  else
    return false;
  if (!text(j.get("quality"), s))
    return false;
  if (!std::strcmp(s, "ok"))
    q.quality = 0;
  else if (!std::strcmp(s, "stale"))
    q.quality = 1;
  else if (!std::strcmp(s, "missing"))
    q.quality = 2;
  else
    return false;
  if (!text(j.get("source"), s))
    return false;
  if (!std::strcmp(s, "eodhd"))
    q.source = 0;
  else if (!std::strcmp(s, "jquants"))
    q.source = 1;
  else if (!std::strcmp(s, "fixture"))
    q.source = 2;
  else if (!std::strcmp(s, "none"))
    q.source = 3;
  else
    return false;
  const Json* v = j.get("day");
  if (v->type != Json::Null) {
    if (!text(v, s) || !date(s, q.day))
      return false;
    q.hasDay = true;
  }
  v = j.get("as_of");
  if (v->type != Json::Null) {
    if (!text(v, s) || !timestamp(s, q.asOf))
      return false;
    q.hasAsOf = true;
  }
  v = j.get("fetched_at");
  if (v->type != Json::Null) {
    if (!text(v, s) || !timestamp(s, q.fetchedAt))
      return false;
    q.hasFetchedAt = true;
  }
  v = j.get("price_e4");
  if (v->type != Json::Null) {
    if (!number(v, n) || n < 1 || n > 999999999999LL)
      return false;
    q.price = n;
    q.hasPrice = true;
  }
  v = j.get("prev_e4");
  if (v->type != Json::Null) {
    if (!number(v, n) || n < 1 || n > 999999999999LL)
      return false;
    q.previous = n;
    q.hasPrevious = true;
  }
  v = j.get("change_bp");
  if (v->type != Json::Null) {
    if (!number(v, n) || n < -10000 || n > 1000000)
      return false;
    q.changeBp = int32_t(n);
    q.hasChange = true;
  }
  v = j.get("series");
  if (v->type != Json::Array || v->array.size() > 60)
    return false;
  int32_t last = 0;
  for (const Json& item : v->array) {
    if (!exactKeys(item, {"d", "c"}) || !text(item.get("d"), s))
      return false;
    Point& p = q.series[q.seriesCount];
    if (!date(s, p.day) || p.day <= last || !number(item.get("c"), p.close) || p.close < 1 ||
        p.close > 999999999999LL)
      return false;
    last = p.day;
    ++q.seriesCount;
  }
  if (q.kind == 2) {
    if (q.quality != 2 || q.source != 3 || q.hasDay || q.hasAsOf || q.hasFetchedAt || q.hasPrice ||
        q.hasPrevious || q.hasChange || q.seriesCount)
      return false;
    return true;
  }
  if (q.quality == 2 || q.source == 3 || !q.hasDay || !q.hasFetchedAt || !q.hasPrice ||
      q.fetchedAt > generated || ((q.source == 2) != replay))
    return false;
  if (q.hasPrevious != q.hasChange)
    return false;
  if (q.source == 1 && ((!q.custom && q.id != Symbol::TOPX) || q.kind != 0))
    return false;
  if (q.hasPrevious) {
    int64_t delta = (q.price - q.previous) * 10000;
    bool negative = delta < 0;
    uint64_t magnitude = uint64_t(negative ? -delta : delta);
    int64_t rounded = int64_t((magnitude + uint64_t(q.previous / 2)) / uint64_t(q.previous));
    int64_t expected = negative ? -rounded : rounded;
    if (expected != q.changeBp)
      return false;
  }
  if (q.kind == 0) {
    if (q.hasAsOf || !q.seriesCount || q.series[q.seriesCount - 1].day != q.day ||
        q.series[q.seriesCount - 1].close != q.price)
      return false;
  } else if (!q.hasAsOf || q.asOf > q.fetchedAt ||
             (q.seriesCount && q.series[q.seriesCount - 1].day >= q.day))
    return false;
  return true;
}
}  // namespace detail

inline bool decodeBoardInto(const char* data, size_t size, Board& out) {
  // Construct directly in the caller-owned scratch object instead of reserving a full Board on the stack.
  out.~Board();
  new (&out) Board{};
  if (!data || !size || size > 32768)
    return false;
  detail::Json root;
  detail::Parser parser(data, size);
  if (!parser.parse(root))
    return false;
  using detail::Json;
  if (!detail::exactKeys(root, {"version", "seq", "mode", "generated_at", "calendar", "jp", "us",
                                "focus", "extra_us", "poll_s", "quotes"}))
    return false;
  int64_t n;
  if (!detail::number(root.get("version"), n) || n != 1)
    return false;
  if (!detail::number(root.get("seq"), n) || n < 0 || n > 9007199254740991LL)
    return false;
  out.sequence = uint64_t(n);
  const char* s;
  if (!detail::text(root.get("mode"), s))
    return false;
  if (!std::strcmp(s, "replay"))
    out.replay = true;
  else if (std::strcmp(s, "live"))
    return false;
  if (!detail::text(root.get("generated_at"), s) || !detail::timestamp(s, out.generatedAt))
    return false;
  if (!detail::text(root.get("calendar"), s) || !std::strlen(s) || std::strlen(s) > 32)
    return false;
  if (!detail::parseSession(root.get("jp"), out.generatedAt, out.jp) ||
      !detail::parseSession(root.get("us"), out.generatedAt, out.us))
    return false;
  if (!detail::text(root.get("focus"), s) || !detail::symbol(s, out.focus) ||
      (out.focus != Symbol::N225 && out.focus != Symbol::SOX && out.focus != Symbol::GSPC))
    return false;
  Symbol expectedFocus = Symbol::GSPC;
  if (out.us.phase != SessionPhase::Open) {
    if (out.jp.phase == SessionPhase::Open || out.jp.phase == SessionPhase::Break ||
        out.jp.phase == SessionPhase::Post) {
      expectedFocus = Symbol::N225;
    } else if (out.jp.phase == SessionPhase::Pre) {
      expectedFocus = Symbol::SOX;
    }
  }
  if (out.focus != expectedFocus)
    return false;
  const Json* flag = root.get("extra_us");
  if (flag->type != Json::Bool)
    return false;
  out.extraUS = flag->boolean;
  if (!detail::number(root.get("poll_s"), n) || (n != 30 && n != 60 && n != 300))
    return false;
  out.pollSeconds = uint16_t(n);
  const Json* quotes = root.get("quotes");
  if (quotes->type != Json::Array || quotes->array.size() != (out.extraUS ? 10u : 7u))
    return false;
  for (const Json& item : quotes->array) {
    Quote& q = out.quotes[out.quoteCount];
    if (!detail::parseQuote(item, q, out.replay, out.generatedAt) || int(q.id) != out.quoteCount)
      return false;
    ++out.quoteCount;
  }
  if (out.quoteIndex(out.focus) < 0 || out.quoteIndex(Symbol::USDJPY) < 0)
    return false;
  out.valid = true;
  return true;
}

inline bool decodeBoard(const char* data, size_t size, Board& out) {
  Board candidate;
  if (!decodeBoardInto(data, size, candidate))
    return false;
  out = candidate;
  return true;
}

// A restored live database can restart its sequence at an older value. Accept
// that restart only when the quotes still cover the latest observations.
inline bool acceptsBoard(const Board& previous, const Board& candidate, int64_t now) {
  if (!candidate.valid) return false;
  if (candidate.replay) return true;
  if (candidate.generatedAt < now - 120 || candidate.generatedAt > now + 120) return false;
  if (!previous.valid || previous.replay) return true;
  if (candidate.generatedAt < previous.generatedAt) return false;
  if (candidate.sequence >= previous.sequence) return true;

  for (uint8_t i = 0; i < previous.quoteCount; ++i) {
    const Quote& old = previous.quotes[i];
    if (!old.hasPrice) continue;
    const int index = candidate.quoteIndex(old.id);
    if (index < 0) return false;
    const Quote& current = candidate.quotes[index];
    if (!current.hasPrice || current.day < old.day) return false;
    if (current.day == old.day && current.hasAsOf &&
        (!old.hasAsOf || current.asOf < old.asOf)) return false;
  }
  return true;
}

}  // namespace tab5
