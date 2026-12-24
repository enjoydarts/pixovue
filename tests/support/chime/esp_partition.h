#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
struct esp_partition_t {size_t size;};
inline std::vector<uint8_t> syntheticPartition;
constexpr int ESP_PARTITION_TYPE_DATA=1,ESP_PARTITION_SUBTYPE_ANY=0,ESP_OK=0;
inline const esp_partition_t* esp_partition_find_first(int,int,const char*) {
  static esp_partition_t part;
  if(syntheticPartition.empty())return nullptr;
  part.size=syntheticPartition.size();return &part;
}
inline int esp_partition_read(const esp_partition_t* part,size_t offset,void* out,size_t size) {
  if(offset>part->size||size>part->size-offset)return -1;
  memcpy(out,syntheticPartition.data()+offset,size);return ESP_OK;
}
