#include "Pictures.h"

#include <InflateStream.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "JpegPage.h"

namespace manga {
namespace {

uint8_t grey(const int r, const int g, const int b) { return static_cast<uint8_t>((r * 77 + g * 150 + b * 29) >> 8); }
uint8_t onPaper(const int value, const int alpha) { return static_cast<uint8_t>((value * alpha + 255 * (255 - alpha)) / 255); }
uint32_t big32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint32_t little32(const uint8_t* p) { return uint32_t(p[3]) << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
int little16(const uint8_t* p) { return p[1] << 8 | p[0]; }

// ---- PNG ----

class Png {
 public:
  Png(const uint8_t* bytes, const size_t length) : data(bytes), size(length) {}

  bool run(RowSink& sink) {
    if (size < 33) return false;
    width = static_cast<int>(big32(data + 16));
    height = static_cast<int>(big32(data + 20));
    depth = data[24];
    type = data[25];
    const bool woven = data[28] != 0;
    static constexpr int CHANNELS[7] = {1, 0, 3, 1, 2, 0, 4};
    if (type > 6 || !CHANNELS[type] || data[26] || data[27] || data[28] > 1) return false;
    if (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16) return false;
    channels = CHANNELS[type];
    for (int i = 0; i < 256; ++i) shade[i] = 0;
    if (!findPieces()) return false;
    InflateStream stream;
    if (!stream.init(true)) return false;
    stream.setFill([](void* self, const uint8_t** out) { return static_cast<Png*>(self)->next(out); }, this);
    stream.setZlibWrapped(InflateStream::Adler32::Skip);
    if (!sink.begin(width, height)) return false;
    line.resize(width);
    if (!woven) return pass(stream, width, height, [&](int, const uint8_t* row) { sink.row(row); });

    // Seven passes over the picture, each finer than the one before.
    Bytes whole = takeBytes(static_cast<size_t>(width) * height);
    if (!whole) return false;
    memset(whole.get(), 255, static_cast<size_t>(width) * height);
    static constexpr int X0[] = {0, 4, 0, 2, 0, 1, 0}, Y0[] = {0, 0, 4, 0, 2, 0, 1};
    static constexpr int DX[] = {8, 8, 4, 4, 2, 2, 1}, DY[] = {8, 8, 8, 4, 4, 2, 2};
    for (int p = 0; p < 7; ++p) {
      const int w = (width - X0[p] + DX[p] - 1) / DX[p], h = (height - Y0[p] + DY[p] - 1) / DY[p];
      if (w <= 0 || h <= 0) continue;
      if (!pass(stream, w, h, [&](const int y, const uint8_t* row) {
            uint8_t* into = whole.get() + static_cast<size_t>(Y0[p] + y * DY[p]) * width + X0[p];
            for (int x = 0; x < w; ++x) into[x * DX[p]] = row[x];
          }))
        break;
    }
    for (int y = 0; y < height; ++y) sink.row(whole.get() + static_cast<size_t>(y) * width);
    return true;
  }

 private:
  bool findPieces() {
    for (size_t p = 8; p + 12 <= size;) {
      const uint32_t length = big32(data + p);
      const uint8_t* body = data + p + 8;
      if (length > size - p - 12) return !pieces.empty();
      if (!memcmp(data + p + 4, "PLTE", 4)) {
        for (uint32_t i = 0; i < std::min<uint32_t>(length / 3, 256); ++i)
          shade[i] = grey(body[i * 3], body[i * 3 + 1], body[i * 3 + 2]);
      } else if (!memcmp(data + p + 4, "tRNS", 4)) {
        if (type == 3)
          for (uint32_t i = 0; i < std::min<uint32_t>(length, 256); ++i) shade[i] = onPaper(shade[i], body[i]);
        else if (type == 0 && length >= 2)
          clear = body[0] << 8 | body[1];
      } else if (!memcmp(data + p + 4, "IDAT", 4)) {
        pieces.push_back({body, length});
      } else if (!memcmp(data + p + 4, "IEND", 4)) {
        break;
      }
      p += 12 + static_cast<size_t>(length);
    }
    return !pieces.empty();
  }
  size_t next(const uint8_t** out) {
    if (piece >= pieces.size()) return 0;
    *out = pieces[piece].first;
    return pieces[piece++].second;
  }

  template <typename Take>
  bool pass(InflateStream& stream, const int w, const int h, Take&& take) {
    const size_t bits = static_cast<size_t>(w) * channels * depth, stride = (bits + 7) / 8;
    const size_t back = std::max(1, channels * depth / 8);
    std::vector<uint8_t> now(stride + 1), above(stride + 1, 0);
    for (int y = 0; y < h; ++y) {
      if (!stream.read(now.data(), stride + 1)) return y > 0;  // the rest of a cut-off file stays white
      uint8_t* p = now.data() + 1;
      const uint8_t* up = above.data() + 1;
      switch (now[0]) {
        case 1:
          for (size_t i = back; i < stride; ++i) p[i] += p[i - back];
          break;
        case 2:
          for (size_t i = 0; i < stride; ++i) p[i] += up[i];
          break;
        case 3:
          for (size_t i = 0; i < stride; ++i) p[i] += static_cast<uint8_t>(((i >= back ? p[i - back] : 0) + up[i]) / 2);
          break;
        case 4:
          for (size_t i = 0; i < stride; ++i) {
            const int a = i >= back ? p[i - back] : 0, b = up[i], c = i >= back ? up[i - back] : 0;
            const int da = std::abs(b - c), db = std::abs(a - c), dc = std::abs(a + b - 2 * c);
            p[i] += static_cast<uint8_t>(da <= db && da <= dc ? a : db <= dc ? b : c);
          }
          break;
        default: break;
      }
      convert(p, w);
      take(y, line.data());
      std::swap(now, above);
    }
    return true;
  }

  void convert(const uint8_t* p, const int w) {
    const int bytes = depth == 16 ? 2 : 1;
    for (int x = 0; x < w; ++x) {
      switch (type) {
        case 2: line[x] = grey(p[0], p[bytes], p[2 * bytes]); p += 3 * bytes; break;
        case 4: line[x] = onPaper(p[0], p[bytes]); p += 2 * bytes; break;
        case 6: line[x] = onPaper(grey(p[0], p[bytes], p[2 * bytes]), p[3 * bytes]); p += 4 * bytes; break;
        default: {
          if (depth >= 8) {
            const int value = p[0], full = bytes == 2 ? value << 8 | p[1] : value;
            line[x] = type == 3 ? shade[value] : full == clear ? 255 : value;
            p += bytes;
          } else {
            const int value = p[x * depth / 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1);
            line[x] = type == 3 ? shade[value] : value == clear ? 255 : value * 255 / ((1 << depth) - 1);
          }
        }
      }
    }
  }

  const uint8_t* data;
  size_t size;
  int width = 0, height = 0, depth = 0, type = 0, channels = 0;
  int clear = -1;
  uint8_t shade[256];
  std::vector<std::pair<const uint8_t*, uint32_t>> pieces;
  size_t piece = 0;
  std::vector<uint8_t> line;
};

// ---- GIF: the first picture of it ----

bool decodeGif(const uint8_t* data, const size_t size, RowSink& sink) {
  const int width = little16(data + 6), height = little16(data + 8);
  uint8_t shade[256] = {};
  const auto palette = [&](const size_t p, const int count) {
    for (int i = 0; i < count && p + i * 3 + 2 < size; ++i) shade[i] = grey(data[p + i * 3], data[p + i * 3 + 1], data[p + i * 3 + 2]);
  };
  size_t p = 13;
  if (data[10] & 0x80) {
    palette(p, 2 << (data[10] & 7));
    p += 3 * (2 << (data[10] & 7));
  }
  int clear = -1;
  while (p < size && data[p] == 0x21) {
    if (p + 7 < size && data[p + 1] == 0xF9 && data[p + 3] & 1) clear = data[p + 6];
    p += 2;
    while (p < size && data[p]) p += data[p] + 1;
    ++p;
  }
  if (p + 10 >= size || data[p] != 0x2C) return false;
  const int left = little16(data + p + 1), top = little16(data + p + 3), w = little16(data + p + 5), h = little16(data + p + 7);
  const int flags = data[p + 9];
  p += 10;
  if (flags & 0x80) {
    palette(p, 2 << (flags & 7));
    p += 3 * (2 << (flags & 7));
  }
  if (p >= size || !w || !h || left + w > width || top + h > height) return false;
  if (clear >= 0) shade[clear] = 255;
  Bytes whole = takeBytes(static_cast<size_t>(width) * height);
  if (!whole) return false;
  memset(whole.get(), 255, static_cast<size_t>(width) * height);

  const int start = data[p++];
  if (start < 2 || start > 11) return false;
  struct Table {
    uint16_t before[4096];
    uint8_t value[4096];
    uint8_t stack[4097];
  };
  auto table = std::unique_ptr<Table>(new (std::nothrow) Table);
  if (!table) return false;
  const int reset = 1 << start, end = reset + 1;
  for (int i = 0; i < reset; ++i) table->value[i] = static_cast<uint8_t>(i);
  int length = start + 1, next = end + 1, last = -1, first = 0;
  uint32_t bits = 0;
  int count = 0;
  size_t left1 = 0;  // bytes left in the current piece
  int x = 0, y = 0, step = flags & 0x40 ? 8 : 1, round = 0;
  const auto put = [&](const uint8_t value) {
    if (y >= h) return;
    whole.get()[static_cast<size_t>(top + y) * width + left + x] = shade[value];
    if (++x < w) return;
    x = 0;
    y += step;
    while (y >= h && flags & 0x40 && round < 3) {
      ++round;
      y = 8 >> round;
      step = 16 >> round;
    }
  };
  while (y < h) {
    while (count < length) {
      if (!left1) {
        if (p >= size || !data[p]) goto finished;
        left1 = data[p++];
      }
      if (p >= size) goto finished;
      bits |= static_cast<uint32_t>(data[p++]) << count;
      count += 8;
      --left1;
    }
    int code = static_cast<int>(bits & ((1u << length) - 1));
    bits >>= length;
    count -= length;
    if (code == end) break;
    if (code == reset) {
      length = start + 1;
      next = end + 1;
      last = -1;
      continue;
    }
    if (code > next || (code == next && last < 0)) break;
    const int now = code;
    int depth = 0;
    if (code == next) {
      table->stack[depth++] = static_cast<uint8_t>(first);
      code = last;
    }
    while (code >= reset && depth < 4096) {
      table->stack[depth++] = table->value[code];
      code = table->before[code];
    }
    first = table->value[code];
    put(static_cast<uint8_t>(first));
    while (depth) put(table->stack[--depth]);
    if (last >= 0 && next < 4096) {
      table->before[next] = static_cast<uint16_t>(last);
      table->value[next] = static_cast<uint8_t>(first);
      if (++next == 1 << length && length < 12) ++length;
    }
    last = now;
  }
finished:
  if (!sink.begin(width, height)) return false;
  for (int row = 0; row < height; ++row) sink.row(whole.get() + static_cast<size_t>(row) * width);
  return true;
}

// ---- BMP ----

bool decodeBmp(const uint8_t* data, const size_t size, const PictureInfo& info, RowSink& sink) {
  const uint32_t pixels = little32(data + 10), header = little32(data + 14);
  const int depth = little16(data + 28);
  const uint32_t packed = little32(data + 30);
  const bool fromTop = static_cast<int32_t>(little32(data + 22)) < 0;
  if ((packed && packed != 3) || (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 24 && depth != 32)) return false;
  uint8_t shade[256] = {};
  if (depth <= 8)
    for (int i = 0; i < 1 << depth && 14 + header + i * 4 + 2 < size; ++i) {
      const uint8_t* c = data + 14 + header + i * 4;
      shade[i] = grey(c[2], c[1], c[0]);
    }
  const size_t stride = (static_cast<size_t>(info.width) * depth + 31) / 32 * 4;
  if (pixels + stride * info.height > size || !sink.begin(info.width, info.height)) return false;
  std::vector<uint8_t> line(info.width);
  for (int y = 0; y < info.height; ++y) {
    const uint8_t* p = data + pixels + stride * (fromTop ? y : info.height - 1 - y);
    for (int x = 0; x < info.width; ++x) {
      if (depth <= 8)
        line[x] = shade[p[x * depth / 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1)];
      else
        line[x] = grey(p[x * depth / 8 + 2], p[x * depth / 8 + 1], p[x * depth / 8]);
    }
    sink.row(line.data());
  }
  return true;
}

}  // namespace

bool probePicture(const uint8_t* data, const size_t size, PictureInfo& info) {
  using Kind = PictureInfo::Kind;
  info = {};
  if (size < 30) return false;
  if (data[0] == 0xFF && data[1] == 0xD8) {
    if (!JpegPage::probe(data, size, info.width, info.height)) return false;
    info.kind = Kind::Jpeg;
  } else if (!memcmp(data, "\x89PNG", 4)) {
    info = {Kind::Png, static_cast<int>(big32(data + 16)), static_cast<int>(big32(data + 20))};
  } else if (!memcmp(data, "GIF8", 4)) {
    info = {Kind::Gif, little16(data + 6), little16(data + 8)};
  } else if (!memcmp(data, "BM", 2)) {
    info = {Kind::Bmp, static_cast<int>(little32(data + 18)), std::abs(static_cast<int32_t>(little32(data + 22)))};
  } else if (!memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBP", 4)) {
    info.kind = Kind::Webp;
    return false;
  }
  return info.kind != Kind::Unknown && info.width > 0 && info.height > 0 && info.width <= 20000 && info.height <= 100000;
}

bool decodePicture(const uint8_t* data, const size_t size, const PictureInfo& info, const int wantedWidth, RowSink& sink) {
  using Kind = PictureInfo::Kind;
  switch (info.kind) {
    case Kind::Jpeg: return JpegPage::decode(data, size, wantedWidth, sink);
    case Kind::Png: {
      auto png = std::unique_ptr<Png>(new (std::nothrow) Png(data, size));
      return png && png->run(sink);
    }
    case Kind::Gif: return decodeGif(data, size, sink);
    case Kind::Bmp: return decodeBmp(data, size, info, sink);
    default: return false;
  }
}

}  // namespace manga
