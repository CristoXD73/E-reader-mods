#include "SeenGreys.h"

#include <esp_heap_caps.h>

#include <cstring>

namespace seengreys {
namespace {

enum class State : uint8_t { None, Coming, Shown };
State state = State::None;
uint8_t* planes = nullptr;  // low, then high
size_t stride = 0, size = 0;
bool whole = false;     // absolute: the planes say everything; otherwise only where the grey letters' edges are
uint8_t arrived = 0;

}  // namespace

void begin(const bool absolute, const size_t rowBytes, const size_t rows) {
  state = State::None;
  if (planes && size != rowBytes * rows) {
    heap_caps_free(planes);
    planes = nullptr;
  }
  stride = rowBytes;
  size = rowBytes * rows;
  if (!planes) planes = static_cast<uint8_t*>(heap_caps_malloc(size * 2, MALLOC_CAP_SPIRAM));
  if (!planes) return;
  memset(planes, 0, size * 2);
  whole = absolute;
  arrived = 0;
  state = State::Coming;
}

void plane(const bool lowOne, const uint8_t* points, const size_t y, const size_t count, const size_t rowBytes, const size_t rows) {
  if (state != State::Coming) begin(false, rowBytes, rows);
  if (state != State::Coming || !points || (y + count) * stride > size) return;
  memcpy(planes + (lowOne ? 0 : size) + y * stride, points, count * stride);
  arrived |= lowOne ? 1 : 2;
}

void done(const uint8_t* frame, const bool inverted) {
  if (state != State::Coming) return;
  state = State::None;
  if (arrived != 3 || (!whole && (inverted || !frame))) return;
  if (!whole) {
    // Both bits: dark grey. Only the high one: light grey. None: as in the frame.
    for (size_t i = 0; i < size; ++i) {
      const uint8_t l = planes[i], h = planes[size + i], plain = static_cast<uint8_t>(~(l | h));
      planes[i] = static_cast<uint8_t>((l & h) | (plain & frame[i]));
      planes[size + i] = static_cast<uint8_t>((h & ~l) | (plain & frame[i]));
    }
  }
  state = State::Shown;
}

void gone() { state = State::None; }

void part(const uint8_t* frame, const bool inverted, const size_t x, const size_t y, const size_t width, const size_t height) {
  if (state != State::Shown || !frame) return;
  const uint8_t turn = inverted ? 0xFF : 0;
  for (size_t row = y; row < y + height && (row + 1) * stride <= size; ++row)
    for (size_t b = x / 8; b < (x + width + 7) / 8 && b < stride; ++b)
      planes[row * stride + b] = planes[size + row * stride + b] = static_cast<uint8_t>(frame[row * stride + b] ^ turn);
}

const uint8_t* low() { return state == State::Shown ? planes : nullptr; }
const uint8_t* high() { return state == State::Shown ? planes + size : nullptr; }

}  // namespace seengreys
