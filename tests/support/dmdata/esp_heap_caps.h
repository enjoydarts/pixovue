#pragma once
#include <cstdlib>
#include <cstddef>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
inline size_t fail_psram_size = 0;
inline int live_psram_blocks = 0;
inline void* heap_caps_malloc(size_t size, int caps) {
  if (!(caps & MALLOC_CAP_SPIRAM) || size == fail_psram_size) return nullptr;
  auto* ptr = std::malloc(size);
  if (ptr) ++live_psram_blocks;
  return ptr;
}
inline void heap_caps_free(void* pointer) { if (pointer) --live_psram_blocks; std::free(pointer); }
