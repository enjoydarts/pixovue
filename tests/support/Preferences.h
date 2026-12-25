#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// Minimal in-memory Preferences API for testing interrupted and corrupted writes.
class Preferences {
 public:
  inline static std::map<std::string, std::vector<uint8_t>> values;
  inline static bool failCommit = false;
  inline static std::string failKey;
  inline static std::string failNextKey;

  std::string space;
  bool begin(const char* name, bool) {
    space = name;
    return true;
  }
  std::string key(const char* name) const { return space + "/" + name; }
  void end() {}

  uint8_t getUChar(const char* name, uint8_t fallback) const {
    const auto entry = values.find(key(name));
    return entry != values.end() && entry->second.size() == 1 ? entry->second[0] : fallback;
  }
  uint32_t getUInt(const char* name,uint32_t fallback)const{
    const auto entry=values.find(key(name));if(entry==values.end()||entry->second.size()!=sizeof(uint32_t))return fallback;
    uint32_t value=0;std::memcpy(&value,entry->second.data(),sizeof(value));return value;
  }

  size_t getBytesLength(const char* name) const {
    const auto entry = values.find(key(name));
    return entry == values.end() ? 0 : entry->second.size();
  }

  size_t getBytes(const char* name, void* buffer, size_t length) const {
    const auto entry = values.find(key(name));
    if (entry == values.end() || length < entry->second.size()) return 0;
    std::memcpy(buffer, entry->second.data(), entry->second.size());
    return entry->second.size();
  }

  bool isKey(const char* name) const {return values.find(key(name))!=values.end();}

  bool remove(const char* name) {
    if(failCommit||failKey==name)return false;
    values.erase(key(name));
    return true;
  }

  size_t putBytes(const char* name, const void* data, size_t length) {
    if(failCommit||failKey==name)return 0;
    if(failNextKey==name){failNextKey.clear();return 0;}
    const auto* bytes = static_cast<const uint8_t*>(data);
    values[key(name)].assign(bytes, bytes + length);
    return length;
  }

  size_t putUChar(const char* name, uint8_t value) {
    if (failCommit||failKey==name) return 0;
    if(failNextKey==name){failNextKey.clear();return 0;}
    values[key(name)] = {value};
    return 1;
  }
  size_t putUInt(const char* name,uint32_t value){if(failCommit||failKey==name)return 0;if(failNextKey==name){failNextKey.clear();return 0;}values[key(name)]=std::vector<uint8_t>(sizeof(value));std::memcpy(values[key(name)].data(),&value,sizeof(value));return sizeof(value);}

  bool clear() {
    for (auto it = values.begin(); it != values.end();) {
      if (it->first.rfind(space + "/", 0) == 0)
        it = values.erase(it);
      else
        ++it;
    }
    return true;
  }
};
