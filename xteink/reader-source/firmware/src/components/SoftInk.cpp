#include "SoftInk.h"

#include <EpdFontData.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "ClockDigits.h"
#include "GreyCovers.h"

namespace softink {
namespace {

struct Part {
  uint16_t first, count, begin;  // glyphs of the font, and where they start in the list of places
};
struct Soft {
  const uint8_t* points;  // two bits a point: 0 none, 3 all ink
  const uint16_t* at;
  Part parts[2];
};
#include "SoftGlyphs.generated.inc"

const EpdFontData* fontOf[5] = {};
constexpr float COVER[4] = {0, 0.45f, 0.79f, 1};    // what the two bits stand for
constexpr float LIGHT[4] = {0, 0.17f, GREY, 1};     // black, the two greys, white, as measured on the panel

// Two bits for each point of the panel: 0 none, 1 dark grey, 2 light grey. In the panel's own colours, also in dark mode.
uint8_t* layer = nullptr;
uint8_t* seen = nullptr;  // the same of what the panel shows
size_t bytes = 0;
bool active = false, filled = false, seenFilled = false, dark = false;

uint8_t* room() {
  auto* p = static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM));
  if (p) memset(p, 0, bytes);
  return p;
}
uint8_t get(const uint8_t* from, const int at) { return from[at >> 2] >> (6 - (at & 3) * 2) & 3; }
void set(uint8_t* to, const int at, const uint8_t code) {
  const int shift = 6 - (at & 3) * 2;
  to[at >> 2] = static_cast<uint8_t>((to[at >> 2] & ~(3 << shift)) | code << shift);
}

void ink(uint8_t* frame, const int at, const float cover, const float light) {
  if (cover <= 0) return;
  const uint8_t mask = static_cast<uint8_t>(0x80 >> (at & 7));
  const uint8_t code = get(layer, at);
  const float below = code ? LIGHT[code] : ((frame[at >> 3] & mask) != 0) != dark ? 1.f : 0.f;
  const float now = below + ((dark ? 1 - light : light) - below) * std::min(cover, 1.f);
  const int level = now < 0.085f ? 0 : now < 0.33f ? 1 : now < 0.745f ? 2 : 3;
  set(layer, at, level == 1 || level == 2 ? level : 0);
  if ((level >= 2) != dark)
    frame[at >> 3] |= mask;
  else
    frame[at >> 3] &= static_cast<uint8_t>(~mask);
  filled = true;
}

// Calls with the place in the frame of each point of the box that is on the screen.
template <typename Each>
void box(const GfxRenderer& renderer, const int x, const int y, const int width, const int height, Each&& each) {
  const auto clip = renderer.getClipRect();
  const int left = std::max({x, 0, clip[0]}), top = std::max({y, 0, clip[1]});
  const int right = std::min({x + width, renderer.getScreenWidth(), clip[0] + clip[2]});
  const int bottom = std::min({y + height, renderer.getScreenHeight(), clip[1] + clip[3]});
  if (left >= right || top >= bottom) return;
  const auto way = greycovers::wayFor(renderer, left, top);
  for (int py = top; py < bottom; ++py) {
    int at = way.start + (py - top) * way.down;
    for (int px = left; px < right; ++px, at += way.right) each(px, py, at);
  }
}

bool glyph(const GfxRenderer& renderer, const EpdFontData* font, const uint32_t index, const int width, const int height,
           const int x, const int y, const bool black) {
  if (!active) return false;
  for (size_t f = 0; f < std::size(fontOf); ++f) {
    if (fontOf[f] != font) continue;
    for (const Part& part : SOFT[f].parts) {
      if (index < part.first || index >= part.first + part.count) continue;
      const uint8_t* points = SOFT[f].points + SOFT[f].at[part.begin + index - part.first];
      uint8_t* frame = renderer.getFrameBuffer();
      box(renderer, x, y, width, height, [&](const int px, const int py, const int at) {
        const int n = (py - y) * width + px - x;
        ink(frame, at, COVER[points[n >> 2] >> (6 - (n & 3) * 2) & 3], black ? 0 : 1);
      });
      return true;
    }
    return false;  // a letter that has no soft form
  }
  return false;
}

// A quarter of a circle around the middle of a point, as GfxRenderer draws its corners. stroke 0: filled.
bool arc(const GfxRenderer& renderer, const int cx, const int cy, const int xDir, const int yDir, const int radius,
         const int stroke, const bool black) {
  if (!active) return false;
  uint8_t* frame = renderer.getFrameBuffer();
  box(renderer, xDir > 0 ? cx : cx - radius, yDir > 0 ? cy : cy - radius, radius + 1, radius + 1,
      [&](const int px, const int py, const int at) {
        const float away = std::sqrt(static_cast<float>((px - cx) * (px - cx) + (py - cy) * (py - cy)));
        float cover = std::clamp(radius + 1 - away, 0.f, 1.f);
        if (stroke > 0) cover = std::min(cover, std::clamp(away - (radius - stroke), 0.f, 1.f));
        ink(frame, at, cover, black ? 0 : 1);
      });
  return true;
}

constexpr GfxRenderer::SoftInk HOOKS{glyph, arc};

// The digits of the clock: their edge steps are smoothed out over a few points.
struct Digit {
  int which = -1;
  uint8_t cover[clockdigits::WIDTH * clockdigits::HEIGHT];
};
constexpr int REACH = 4;

void smooth(const int which, uint8_t* out) {
  constexpr int W = clockdigits::WIDTH, H = clockdigits::HEIGHT;
  float weight[2 * REACH + 1], all = 0;
  for (int i = -REACH; i <= REACH; ++i) all += weight[i + REACH] = std::exp(-i * i / (2 * 1.6f * 1.6f));
  for (float& w : weight) w /= all;
  const uint8_t* bits = clockdigits::BITS[which];
  std::array<float, W> rows[2 * REACH + 1];  // the last rows, smoothed along the row
  const auto row = [&](const int y) {
    auto& to = rows[(y + REACH) % (2 * REACH + 1)];
    for (int x = 0; x < W; ++x) {
      to[x] = 0;
      if (y < 0 || y >= H) continue;
      for (int i = std::max(-REACH, -x); i <= std::min(REACH, W - 1 - x); ++i)
        if (bits[y * (W / 8) + ((x + i) >> 3)] >> (7 - ((x + i) & 7)) & 1) to[x] += weight[i + REACH];
    }
  };
  for (int y = -REACH; y < REACH; ++y) row(y);
  for (int y = 0; y < H; ++y) {
    row(y + REACH);
    for (int x = 0; x < W; ++x) {
      float sum = 0;
      for (int i = -REACH; i <= REACH; ++i) sum += weight[i + REACH] * rows[(y + i + REACH) % (2 * REACH + 1)][x];
      out[y * W + x] = static_cast<uint8_t>(std::clamp((sum - 0.5f) * 3.4f + 0.5f, 0.f, 1.f) * 255);
    }
  }
}
Digit* digits = nullptr;  // the four that were used last
int nextDigit = 0;

}  // namespace

void setFonts(const EpdFontData* const (&fonts)[5]) { std::copy(std::begin(fonts), std::end(fonts), fontOf); }

Scope::Scope(GfxRenderer& renderer) : renderer(renderer) {
  bytes = static_cast<size_t>(renderer.getDisplayWidthBytes()) * 8 * display.getDisplayHeight() / 4;
  filled = false;
  if (!renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Direct).supported()) return;
  if (!layer) layer = room();
  if (!seen) seen = room();
  if (!layer || !seen) {
    LOG_ERR("SOFT", "No memory for soft edges");
    return;
  }
  memset(layer, 0, bytes);
  dark = display.isInverted();
  active = true;
  renderer.setSoftInk(&HOOKS);
}

Scope::~Scope() {
  active = false;
  renderer.setSoftInk(nullptr);
}

bool on() { return active; }

void point(const GfxRenderer& renderer, const int x, const int y, const float cover, const float light) {
  if (!active) return;
  uint8_t* frame = renderer.getFrameBuffer();
  box(renderer, x, y, 1, 1, [&](int, int, const int at) { ink(frame, at, cover, light); });
}

void fill(const GfxRenderer& renderer, const int x, const int y, const int width, const int height, const float light) {
  if (!active) {
    renderer.fillRect(x, y, width, height, light < 0.5f);
    return;
  }
  uint8_t* frame = renderer.getFrameBuffer();
  box(renderer, x, y, width, height, [&](int, int, const int at) { ink(frame, at, 1, light); });
}

void disc(const GfxRenderer& renderer, const float x, const float y, const float radius, const float light) {
  if (!active) return;
  uint8_t* frame = renderer.getFrameBuffer();
  const int left = static_cast<int>(std::floor(x - radius)), top = static_cast<int>(std::floor(y - radius));
  const int size = static_cast<int>(std::ceil(2 * radius)) + 1;
  box(renderer, left, top, size, size, [&](const int px, const int py, const int at) {
    ink(frame, at, std::clamp(radius + 0.5f - std::hypot(px + 0.5f - x, py + 0.5f - y), 0.f, 1.f), light);
  });
}

void digit(const GfxRenderer& renderer, const int which, const int x, const int y) {
  if (!active || which < 0 || which > 9) return;
  if (!digits) {
    digits = static_cast<Digit*>(heap_caps_malloc(4 * sizeof(Digit), MALLOC_CAP_SPIRAM));
    if (!digits) return;
    for (int i = 0; i < 4; ++i) digits[i].which = -1;
  }
  int slot = 0;
  while (slot < 4 && digits[slot].which != which) ++slot;
  if (slot == 4) {
    slot = std::exchange(nextDigit, (nextDigit + 1) % 4);
    digits[slot].which = which;
    smooth(which, digits[slot].cover);
  }
  uint8_t* frame = renderer.getFrameBuffer();
  box(renderer, x, y, clockdigits::WIDTH, clockdigits::HEIGHT, [&](const int px, const int py, const int at) {
    ink(frame, at, digits[slot].cover[(py - y) * clockdigits::WIDTH + px - x] / 255.f, 0);
  });
}

void shadow(const GfxRenderer& renderer, const int x, const int y, const int width, const int height, const int radius,
            const int drop) {
  if (!active) return;
  uint8_t* frame = renderer.getFrameBuffer();
  const float r = radius + 0.5f;
  const auto cover = [&](const int px, const int py, const int down) {
    const float qx = std::max(std::fabs(px + 0.5f - x - width / 2.f) - width / 2.f + r, 0.f);
    const float qy = std::max(std::fabs(py + 0.5f - y - down - height / 2.f) - height / 2.f + r, 0.f);
    return std::clamp(r + 0.5f - std::hypot(qx, qy), 0.f, 1.f);
  };
  box(renderer, x, y + height - radius - 1, width, radius + 1 + drop, [&](const int px, const int py, const int at) {
    if (py < y + height && cover(px, py, 0) >= 0.5f) return;
    ink(frame, at, cover(px, py, drop), GREY);
  });
}

bool any() { return layer && filled; }

void draw(uint8_t* frame, const uint8_t look, const bool turned) {
  if (!any()) return;
  for (size_t i = 0; i < bytes; ++i) {
    if (!layer[i]) continue;
    for (int p = 0; p < 4; ++p) {
      const uint8_t code = layer[i] >> (6 - p * 2) & 3;
      if (!code) continue;
      const size_t at = i * 4 + p;
      const uint8_t mask = static_cast<uint8_t>(0x80 >> (at & 7));
      if ((look >> code & 1) != turned)
        frame[at >> 3] |= mask;
      else
        frame[at >> 3] &= static_cast<uint8_t>(~mask);
    }
  }
}

// Something else may be on the screen by now: then the greys are not black in the frame.
static bool stillThere(const uint8_t* frame, const bool isDark) {
  for (size_t at = 0; at < bytes * 4; ++at)
    if (get(layer, at) && ((frame[at >> 3] >> (7 - (at & 7)) & 1) != 0) != isDark) return false;
  return true;
}

void intoCopy(const uint8_t* frame, uint8_t* copy, const bool isDark) {
  if (!any() || !seenFilled) return;
  if (!stillThere(frame, isDark)) return;
  draw(copy, 0b0100, isDark);
}

bool intoPlanes(const uint8_t* frame, uint8_t* low, uint8_t* high, const bool isDark) {
  if (!any() || !seenFilled || !stillThere(frame, isDark)) return false;
  draw(low, 0b1010, isDark);
  draw(high, 0b1100, isDark);
  return true;
}

void shown() {
  if (!seen || !layer) return;
  if (filled)
    memcpy(seen, layer, bytes);
  else
    memset(seen, 0, bytes);
  seenFilled = filled;
}

void settle() {
  if (!any() || !seenFilled) return;
  // From full black, 3 short pushes towards white make the dark grey and 6 the light one, as in the panel's own tables.
  static constexpr int PUSHES[3] = {0, 3, 6};
  const int wide = display.getDisplayWidthBytes(), rows = display.getDisplayHeight();
  const uint8_t* frame = display.getFrameBuffer();
  const auto owed = [&](const size_t at) {
    const uint8_t want = get(layer, at), had = get(seen, at);
    if (want == had) return 0;
    // White now, or it was black or white before: the refresh has pushed it all the way.
    if (!want && ((frame[at >> 3] >> (7 - (at & 7)) & 1) != 0) != dark) return 0;
    return PUSHES[want] - PUSHES[had];
  };
  const unsigned long from = millis();
  int count = 0;
  for (const int push : {3, 6, -3, -6}) {
    int first = rows, last = -1;
    for (size_t i = 0; i < bytes; ++i) {
      if (layer[i] == seen[i]) continue;
      for (int p = 0; p < 4; ++p)
        if (owed(i * 4 + p) == push) {
          const int row = static_cast<int>(i * 4 / (wide * 8));
          first = std::min(first, row);
          last = std::max(last, row);
        }
    }
    if (last < first) continue;
    const size_t size = static_cast<size_t>(last - first + 1) * wide;
    auto* dots = static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM));
    if (!dots) break;
    memset(dots, 0, size);
    const size_t start = static_cast<size_t>(first) * wide * 8;
    for (size_t at = start; at < start + size * 8; ++at)
      if (owed(at) == push) {
        dots[(at - start) >> 3] |= static_cast<uint8_t>(0x80 >> (at & 7));
        ++count;
      }
    const bool done = display.pushEdge(dots, static_cast<uint16_t>(first), static_cast<uint16_t>(last - first + 1), push > 0,
                                       static_cast<uint8_t>(std::abs(push)));
    heap_caps_free(dots);
    if (!done) break;  // another panel: these edges stay black until the page is drawn again
  }
  if (count) LOG_INF("SOFT", "%d points put right in %lu ms", count, millis() - from);
  shown();
}

void leave() {
  heap_caps_free(layer);
  heap_caps_free(seen);
  heap_caps_free(digits);
  layer = seen = nullptr;
  digits = nullptr;
  filled = seenFilled = false;
}

}  // namespace softink