#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

namespace manga {

struct FreeMemory {
  void operator()(void* p) const { free(p); }
};
using Bytes = std::unique_ptr<uint8_t, FreeMemory>;
inline Bytes takeBytes(const size_t size) { return Bytes(static_cast<uint8_t*>(malloc(size ? size : 1))); }

// Takes a picture as grey rows (0 black, 255 white), top to bottom.
class RowSink {
 public:
  virtual ~RowSink() = default;
  virtual bool begin(int width, int height) = 0;
  virtual void row(const uint8_t* grey) = 0;
};

}  // namespace manga
