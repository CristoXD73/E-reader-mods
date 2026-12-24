#include "CardPaint.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cards {
namespace {
// Two-byte UTF-8 is enough for German.
uint16_t nextCode(const char*& s) {
  const uint8_t a = static_cast<uint8_t>(*s++);
  if (a < 0x80 || !*s) return a;
  const uint8_t b = static_cast<uint8_t>(*s++);
  if (a < 0xE0) return (a & 31) << 6 | (b & 63);
  const uint8_t c = *s ? static_cast<uint8_t>(*s++) : 0;
  return (a & 15) << 12 | (b & 63) << 6 | (c & 63);
}
}  // namespace

void Paint::clip(const int top, const int bottom) {
  for (int b = 0; b < ROW; ++b) {
    uint8_t bits = 0;
    for (int i = 0; i < 8; ++i)
      if (b * 8 + i >= top && b * 8 + i < bottom) bits |= 128 >> i;
    allowed[b] = bits;
  }
}

void Paint::table(const Picture& p) {
  for (int x = 0; x < W; ++x) {
    const uint8_t* from = p.ink + x * ROW;
    uint8_t* to = row(x);
    for (int b = 0; b < ROW; ++b) to[b] = static_cast<uint8_t>(~from[b]);
  }
}

void Paint::column(const int x, const int y, const uint8_t* ink, const uint8_t* mask, const int h, const bool shadow) {
  if (x < 0 || x >= W) return;
  uint8_t* to = row(x);
  const auto put = [&](const int b, uint8_t m, const uint8_t k) {
    if (b < 0 || b >= ROW) return;
    m &= allowed[b];
    to[b] = static_cast<uint8_t>((to[b] & ~m) | (m & ~k));
  };
  const int stride = (h + 7) / 8, s = y & 7, first = y >> 3;
  const uint8_t tail = h & 7 ? static_cast<uint8_t>(0xFF00 >> (h & 7)) : 0xFF;
  for (int i = 0; i < stride; ++i) {
    uint8_t m = mask ? mask[i] : 0xFF;
    if (i == stride - 1) m &= tail;
    if (!m) continue;
    const uint8_t k = shadow ? m : ink[i];
    put(first + i, m >> s, k >> s);
    if (s) put(first + i + 1, static_cast<uint8_t>(m << (8 - s)), static_cast<uint8_t>(k << (8 - s)));
  }
}

void Paint::picture(const Picture& p, const int x, const int y, const int tilt, const bool shadow) {
  const int stride = p.stride();
  for (int c = 0; c < p.w; ++c)
    column(x + c, y + (tilt ? tilt * (2 * c - p.w) / (2 * p.w) : 0), p.ink + c * stride,
           p.mask ? p.mask + c * stride : nullptr, p.h, shadow);
}

void Paint::turned(const Picture& p, const int x, const int y, const float narrow, const float away) {
  const int w = std::max(6, static_cast<int>(p.w * narrow)), left = x + (p.w - w) / 2, stride = p.stride();
  for (int c = 0; c < w; ++c) {
    const int to = left + c;
    if (to < 0 || to >= W) continue;
    const float side = 2.0f * c / w - 1;  // -1 left edge, 1 right edge
    const float size = 1 - 0.16f * std::fabs(away) * (away > 0 ? 1 + side : 1 - side) / 2;
    const int h = static_cast<int>(p.h * size), top = y + (p.h - h) / 2;
    const uint8_t* ink = p.ink + static_cast<size_t>(c * p.w / w) * stride;
    // Two columns become one: where they differ every other dot stays black, so dotted shades keep their tone.
    const uint8_t* ink2 = w * 5 < p.w * 4 && c * p.w / w + 1 < p.w ? ink + stride : ink;
    const uint8_t* mask = p.mask ? p.mask + static_cast<size_t>(c * p.w / w) * stride : nullptr;
    uint8_t* out = row(to);
    const uint32_t step = (static_cast<uint32_t>(p.h) << 16) / h;
    uint32_t at = 0;
    for (int i = 0; i < h; ++i, at += step) {
      const int from = at >> 16, d = top + i;
      const uint8_t bit = 128 >> (from & 7);
      if (d < 0 || d >= H || (mask && !(mask[from >> 3] & bit))) continue;
      const uint8_t o = (128 >> (d & 7)) & allowed[d >> 3];
      const bool one = ink[from >> 3] & bit, two = ink2[from >> 3] & bit;
      if (one == two ? one : (to + d) & 1) out[d >> 3] &= ~o;
      else out[d >> 3] |= o;
    }
  }
}

void Paint::run(const int x, int y0, int y1, const Ink ink) {
  if (x < 0 || x >= W) return;
  y0 = std::max(y0, 0);
  y1 = std::min(y1, H);
  uint8_t* to = row(x);
  for (int b = y0 >> 3; b * 8 < y1; ++b) {
    uint8_t m = allowed[b];
    if (b * 8 < y0) m &= 0xFF >> (y0 - b * 8);
    if (b * 8 + 8 > y1) m &= static_cast<uint8_t>(0xFF00 >> (y1 - b * 8));
    if (ink == Ink::White) to[b] |= m;
    else to[b] &= ~m;
  }
}

void Paint::fill(const int x, const int y, const int w, const int h, const Ink ink) {
  for (int c = x; c < x + w; ++c) run(c, y, y + h, ink);
}

void Paint::round(const int x, const int y, const int w, const int h, const int r, const Ink ink) {
  for (int c = 0; c < w; ++c) {
    const int in = std::max({0, r - c, r - (w - 1 - c)});
    const int cut = in ? r - static_cast<int>(std::sqrt(static_cast<float>(r * r - in * in)) + 0.5f) : 0;
    run(x + c, y + cut, y + h - cut, ink);
  }
}

// A thick frame with a hard shadow; solid ones are the button to press first.
void Paint::box(const int x, const int y, const int w, const int h, const bool solid) {
  round(x + 3, y + 4, w, h, 10, Ink::Black);
  round(x, y, w, h, 10, Ink::Black);
  if (!solid) round(x + 4, y + 4, w - 8, h - 8, 7, Ink::White);
  else {
    round(x + 3, y + 3, w - 6, h - 6, 8, Ink::White);
    round(x + 5, y + 5, w - 10, h - 10, 6, Ink::Black);
  }
}

const Letter* Paint::letter(const int font, const uint16_t code) const {
  const Font& f = *fonts[font];
  if (code >= 32 && code < 127) return &f.letters[code - 32];
  for (int i = 95; i < f.count; ++i)
    if (f.letters[i].code == code) return &f.letters[i];
  return &f.letters['?' - 32];
}

int Paint::width(const int font, const char* s) const {
  int w = 0;
  while (*s) w += letter(font, nextCode(s))->w;
  return w;
}

void Paint::text(const int font, const char* s, int x, const int y, const Ink ink) {
  static const uint8_t none[32] = {};
  const int h = fonts[font]->h, stride = (h + 7) / 8;
  while (*s) {
    const Letter* l = letter(font, nextCode(s));
    for (int c = 0; c < l->w; ++c) {
      const uint8_t* bits = l->bits + c * stride;
      column(x + c, y, ink == Ink::Black ? bits : none, bits, h, false);
    }
    x += l->w;
  }
}

void Paint::middle(const int font, const char* s, const int x, const int y, const int w, const Ink ink) {
  text(font, s, x + (w - width(font, s)) / 2, y, ink);
}

}  // namespace cards
