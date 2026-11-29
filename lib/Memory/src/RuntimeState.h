#pragma once

#include <esp_heap_caps.h>

#include <memory>
#include <new>

template <typename T>
class RuntimeState {
 public:
  bool create() {
    if (value_) return true;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < sizeof(T)) return false;
    std::unique_ptr<void, decltype(&heap_caps_free)> storage(
        heap_caps_aligned_alloc(alignof(T), sizeof(T), MALLOC_CAP_8BIT), &heap_caps_free);
    if (!storage) return false;
    value_.reset(::new (storage.get()) T);
    storage.release();
    return true;
  }

  void reset() { value_.reset(); }
  explicit operator bool() const { return value_ != nullptr; }
  T* get() const { return value_.get(); }
  T* operator->() const { return value_.get(); }
  T& operator*() const { return *value_; }

 private:
  struct Deleter {
    void operator()(T* value) const {
      value->~T();
      heap_caps_free(value);
    }
  };
  std::unique_ptr<T, Deleter> value_;
};
