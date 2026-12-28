#pragma once

#include <ArduinoJson.h>

#include <cstdlib>
#include <string>
#include <string_view>

#ifndef SIMULATOR
#include <esp_heap_caps.h>
#endif

// Libraries are thousands of short texts. By itself every small piece of memory comes from the small internal
// memory, which Wi-Fi needs; these types take theirs from the large one.
namespace manga {

inline void* takeBig(const size_t size) {
#ifndef SIMULATOR
  if (void* got = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return got;
#endif
  return malloc(size);
}

template <typename T>
struct BigAllocator {
  using value_type = T;
  BigAllocator() = default;
  template <typename U>
  BigAllocator(const BigAllocator<U>&) {}
  T* allocate(const size_t count) {
    void* got = takeBig(count * sizeof(T));
    if (!got) abort();  // as new does without exceptions
    return static_cast<T*>(got);
  }
  void deallocate(T* at, size_t) { free(at); }
  template <typename U>
  bool operator==(const BigAllocator<U>&) const { return true; }
  template <typename U>
  bool operator!=(const BigAllocator<U>&) const { return false; }
};

// A std::string in the large memory, and as good as one everywhere.
class Text : public std::basic_string<char, std::char_traits<char>, BigAllocator<char>> {
  using Base = std::basic_string<char, std::char_traits<char>, BigAllocator<char>>;

 public:
  Text() = default;
  Text(const char* text) : Base(text) {}
  Text(const std::string& text) : Base(text.data(), text.size()) {}
  operator std::string() const { return std::string(data(), size()); }
  std::string str() const { return std::string(data(), size()); }
  std::string_view view() const { return std::string_view(data(), size()); }
};

inline bool operator==(const Text& a, const Text& b) { return a.view() == b.view(); }
inline bool operator==(const Text& a, const std::string& b) { return a.view() == b; }
inline bool operator==(const std::string& a, const Text& b) { return a == b.view(); }
inline bool operator==(const Text& a, const char* b) { return a.view() == b; }
inline bool operator!=(const Text& a, const Text& b) { return !(a == b); }
inline bool operator!=(const Text& a, const std::string& b) { return !(a == b); }
inline bool operator!=(const std::string& a, const Text& b) { return !(a == b); }
inline bool operator!=(const Text& a, const char* b) { return !(a == b); }
inline bool operator<(const Text& a, const Text& b) { return a.view() < b.view(); }
inline std::string operator+(const Text& a, const std::string& b) { return a.str() + b; }
inline std::string operator+(const Text& a, const char* b) { return a.str() + b; }
inline std::string operator+(const Text& a, const char b) { return a.str() + b; }
inline std::string operator+(const Text& a, const Text& b) { return a.str() + b.str(); }
inline std::string operator+(const std::string& a, const Text& b) { return a + b.str(); }
inline std::string operator+(const char* a, const Text& b) { return a + b.str(); }

class BigJson final : public ArduinoJson::Allocator {
 public:
  void* allocate(const size_t size) override { return takeBig(size); }
  void deallocate(void* at) override { free(at); }
  void* reallocate(void* at, const size_t size) override {
#ifndef SIMULATOR
    if (void* got = heap_caps_realloc(at, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return got;
#endif
    return realloc(at, size);
  }
  static BigJson* instance() {
    static BigJson one;
    return &one;
  }
};

}  // namespace manga
