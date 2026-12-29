#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

struct tinfl_decompressor_tag;

// Turns a file that was sent small back into the whole one, a slice at a time so that the screen keeps answering.
// Zip:   the file, packed with raw deflate.
// Patch: the same around a list of steps that build the new file out of an old one. Each step is three little-endian
//        32-bit numbers (add, extra, from), then `add` bytes that are added one by one to the old file's bytes at
//        `from`, then `extra` bytes that are taken as they are. bin/x4 makes both.
// It does not check what comes out: the link compares the SHA-256 of the result, read back from the card.
class Unpacker {
 public:
  using ReadOld = std::function<bool(size_t at, uint8_t* out, size_t length)>;

  Unpacker() = default;
  ~Unpacker();
  Unpacker(const Unpacker&) = delete;
  Unpacker& operator=(const Unpacker&) = delete;

  // size: of the whole file. old: only for a patch.
  bool begin(const std::string& from, const std::string& to, size_t size, ReadOld old = nullptr);
  // One slice. False: it cannot be unpacked.
  bool step();
  bool finished() const { return ended; }
  size_t written() const { return out; }

 private:
  bool take(const uint8_t* data, size_t length);
  bool put(const uint8_t* data, size_t length);

  HalFile source, target;
  ReadOld readOld;
  size_t size = 0, out = 0;
  tinfl_decompressor_tag* state = nullptr;
  uint8_t* window = nullptr;
  uint8_t* input = nullptr;
  size_t windowAt = 0, inputAt = 0, inputEnd = 0;
  uint8_t head[12] = {};
  size_t headGot = 0;
  uint32_t add = 0, extra = 0, from = 0;
  bool ended = false;
};
