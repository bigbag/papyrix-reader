// Mock esp_heap_caps.h for desktop testing
// Delegates to platform_stubs.h to avoid redefinition
#pragma once

#include <cstdlib>

#include "platform_stubs.h"
#ifdef _WIN32
#include <malloc.h>
#endif

inline void* heap_caps_malloc(size_t size, uint32_t caps) {
  if ((caps & MALLOC_CAP_SPIRAM) && testPsramAllocationFailure()) return nullptr;
  if (size > heap_caps_get_free_size(caps) || size > heap_caps_get_largest_free_block(caps)) return nullptr;
#ifdef _WIN32
  return _aligned_malloc(size, alignof(std::max_align_t));
#else
  return std::malloc(size);
#endif
}
inline bool& testHeapCapsAlignedAllocationFailure() {
  static bool fail = false;
  return fail;
}
inline void* heap_caps_aligned_alloc(size_t alignment, size_t size, uint32_t caps) {
  if (testHeapCapsAlignedAllocationFailure() || ((caps & MALLOC_CAP_SPIRAM) && testPsramAllocationFailure()))
    return nullptr;
  if (size > heap_caps_get_free_size(caps) || size > heap_caps_get_largest_free_block(caps)) return nullptr;
  alignment = std::max(alignment, sizeof(void*));
#ifdef _WIN32
  return _aligned_malloc(size, alignment);
#else
  void* ptr = nullptr;
  return posix_memalign(&ptr, alignment, size) == 0 ? ptr : nullptr;
#endif
}
inline size_t& testHeapCapsFreeCount() {
  static size_t count = 0;
  return count;
}
inline void heap_caps_free(void* ptr) {
  if (ptr) ++testHeapCapsFreeCount();
#ifdef _WIN32
  _aligned_free(ptr);
#else
  std::free(ptr);
#endif
}
