#include "Unpacker.h"

#include <MinizConfig.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {
constexpr size_t RING = TINFL_LZ_DICT_SIZE;
constexpr size_t PIECE = 16 * 1024;

uint32_t number(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
}  // namespace

// Memory of its own and not InflateStream: that one may borrow the drawing memory, which is only lent for as long as one
// chapter is built, and this goes on over many passes of the main loop.
Unpacker::~Unpacker() {
  source.close();
  target.close();
  free(state);
  free(window);
  free(input);
}

bool Unpacker::begin(const std::string& packed, const std::string& whole, const size_t wholeSize, ReadOld old) {
  size = wholeSize;
  readOld = std::move(old);
  state = static_cast<tinfl_decompressor*>(malloc(sizeof(tinfl_decompressor)));
  window = static_cast<uint8_t*>(malloc(RING));
  input = static_cast<uint8_t*>(malloc(PIECE));
  if (!state || !window || !input) return false;
  tinfl_init(state);
  return Storage.openFileForRead("UNPACK", packed, source) && Storage.openFileForWrite("UNPACK", whole, target);
}

bool Unpacker::step() {
  if (ended) return true;
  if (inputAt == inputEnd) {
    const int got = source.read(input, PIECE);
    if (got < 0) return false;
    inputAt = 0;
    inputEnd = static_cast<size_t>(got);
  }
  size_t used = inputEnd - inputAt, made = RING - windowAt;
  const bool more = source.position() < source.size();
  const auto status = tinfl_decompress(state, input + inputAt, &used, window, window + windowAt, &made,
                                       more ? TINFL_FLAG_HAS_MORE_INPUT : 0);
  inputAt += used;
  if (status < TINFL_STATUS_DONE) return false;
  if (status == TINFL_STATUS_NEEDS_MORE_INPUT && !more && inputAt == inputEnd && made == 0) return false;
  if (made > 0 && !take(window + windowAt, made)) return false;
  windowAt = (windowAt + made) & (RING - 1);
  if (status != TINFL_STATUS_DONE) return true;
  ended = true;
  source.close();
  return target.close() && out == size && headGot == 0 && add == 0 && extra == 0;
}

bool Unpacker::take(const uint8_t* data, size_t length) {
  if (!readOld) return put(data, length);
  uint8_t piece[512];
  while (length > 0) {
    if (add == 0 && extra == 0) {
      const size_t n = std::min(length, sizeof(head) - headGot);
      memcpy(head + headGot, data, n);
      headGot += n;
      data += n;
      length -= n;
      if (headGot < sizeof(head)) continue;
      add = number(head);
      extra = number(head + 4);
      from = number(head + 8);
      headGot = 0;
    } else if (add > 0) {
      const size_t n = std::min({length, sizeof(piece), static_cast<size_t>(add)});
      if (!readOld(from, piece, n)) return false;
      for (size_t i = 0; i < n; ++i) piece[i] = static_cast<uint8_t>(piece[i] + data[i]);
      if (!put(piece, n)) return false;
      add -= n;
      from += n;
      data += n;
      length -= n;
    } else {
      const size_t n = std::min(length, static_cast<size_t>(extra));
      if (!put(data, n)) return false;
      extra -= n;
      data += n;
      length -= n;
    }
  }
  return true;
}

bool Unpacker::put(const uint8_t* data, const size_t length) {
  if (length > size - out || target.write(data, length) != length) return false;
  out += length;
  return true;
}
