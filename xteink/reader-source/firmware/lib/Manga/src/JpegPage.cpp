#include "JpegPage.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace manga {
namespace {

constexpr uint8_t ZIGZAG[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                                41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                                30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

struct Huffman {
  uint16_t quick[512];  // for codes of up to 9 bits: length << 8 | value
  int32_t maxCode[18];
  int32_t offset[17];
  uint8_t values[256];
  bool set = false;

  bool build(const uint8_t* counts, const uint8_t* list, const int total) {
    memset(quick, 0, sizeof(quick));
    memset(values, 0, sizeof(values));
    memcpy(values, list, total);
    int code = 0, k = 0;
    for (int length = 1; length <= 16; ++length) {
      offset[length] = k - code;
      for (int i = 0; i < counts[length - 1]; ++i, ++k, ++code) {
        if (code >= 1 << length) return false;
        if (length > 9) continue;
        const int first = code << (9 - length);
        for (int j = 0; j < 1 << (9 - length); ++j) quick[first + j] = static_cast<uint16_t>(length << 8 | values[k]);
      }
      maxCode[length] = counts[length - 1] ? code - 1 : -1;
      code <<= 1;
    }
    set = true;
    return true;
  }
};

struct Component {
  int id = 0, h = 1, v = 1, quant = 0;
  int blocksWide = 0, blocksHigh = 0;  // of the picture itself, for scans of this component alone
  int prediction = 0;
  int dcTable = 0, acTable = 0;
};

class Decoder {
 public:
  Decoder(const uint8_t* bytes, const size_t length) : data(bytes), size(length) {}

  bool run(int wantedWidth, RowSink& sink);

 private:
  int word(const size_t p) const { return p + 1 < size ? data[p] << 8 | data[p + 1] : 0; }

  void fill() {
    while (bitCount <= 24) {
      int byte = 0;
      if (at < size && !stopped) {
        byte = data[at];
        if (byte == 0xFF) {
          const int next = at + 1 < size ? data[at + 1] : 0xD9;
          if (next == 0) {
            at += 2;
          } else {
            stopped = true;  // a marker: zeros from here on
            byte = 0;
          }
        } else {
          ++at;
        }
      }
      bits |= static_cast<uint32_t>(byte) << (24 - bitCount);
      bitCount += 8;
    }
  }
  int get(const int n) {
    if (n == 0) return 0;
    if (bitCount < n) fill();
    const int value = static_cast<int>(bits >> (32 - n));
    bits <<= n;
    bitCount -= n;
    return value;
  }
  int symbol(const Huffman& table) {
    if (bitCount < 16) fill();
    const uint16_t entry = table.quick[bits >> 23];
    if (entry) {
      bits <<= entry >> 8;
      bitCount -= entry >> 8;
      return entry & 255;
    }
    for (int length = 10; length <= 16; ++length) {
      const auto code = static_cast<int32_t>(bits >> (32 - length));
      if (table.maxCode[length] >= 0 && code <= table.maxCode[length]) {
        bits <<= length;
        bitCount -= length;
        return table.values[(code + table.offset[length]) & 255];
      }
    }
    broken = true;
    return 0;
  }
  int extend(const int n) {
    if (n == 0) return 0;
    const int value = get(n);
    return value < 1 << (n - 1) ? value - (1 << n) + 1 : value;
  }

  bool tables(size_t p, size_t end);
  bool quantizers(size_t p, size_t end);
  bool frame(size_t p, int wantedWidth);
  bool scan(size_t p, RowSink& sink);
  void ordinaryScan(const int* chosen, int count, RowSink& sink);
  void ordinaryBlock(Component& c, size_t block, bool keep);
  void restart();
  void dcBlock(Component& c, size_t block, bool keep);
  void acFirst(size_t block);
  void acRefine(size_t block);
  bool startOutput(RowSink& sink);
  void outputRow(int row, int storedRow, RowSink& sink);

  void set(const size_t block, const int place, const int value) {
    mask()[block] |= uint64_t{1} << place;
    const int u = place & 7, v = place >> 3;
    if (u < kept && v < kept) kernel(block)[v * kept + u] = static_cast<int16_t>(value);
  }
  void refine(const size_t block, const int place) {
    const int u = place & 7, v = place >> 3;
    if (u >= kept || v >= kept) return;
    int16_t& value = kernel(block)[v * kept + u];
    value = static_cast<int16_t>(value + (value >= 0 ? 1 << low : -(1 << low)));
  }
  uint64_t* mask() const { return reinterpret_cast<uint64_t*>(masks.get()); }
  int16_t* kernel(const size_t block) const { return reinterpret_cast<int16_t*>(kernels.get()) + block * kept * kept; }

  const uint8_t* data;
  size_t size;
  size_t at = 0;
  uint32_t bits = 0;
  int bitCount = 0;
  bool stopped = false;
  bool broken = false;

  std::vector<Huffman> dc, ac;
  uint16_t quant[4][64] = {};
  std::vector<Component> parts;
  int luma = 0;
  int width = 0, height = 0;
  int mcusWide = 0, mcusHigh = 0;
  int storedWide = 0, storedHigh = 0;
  int kept = 0;  // coefficients kept in each direction: also the size of a finished block
  Bytes masks, kernels;
  int restartEvery = 0;
  bool progressive = false;
  bool finished = false;
  int32_t wave[8][8];
  Bytes strip;

  int first = 0, last = 0, high = 0, low = 0;  // the running scan
  int empty = 0;                               // blocks still to come without anything new
  const Huffman* acNow = nullptr;
};

bool Decoder::tables(size_t p, const size_t end) {
  while (p + 17 <= end) {
    const int info = data[p];
    int total = 0;
    for (int i = 1; i <= 16; ++i) total += data[p + i];
    if (total > 256 || p + 17 + total > end || (info & 15) > 3) return false;
    auto& set = info >> 4 ? ac : dc;
    if (!set[info & 15].build(data + p + 1, data + p + 17, total)) return false;
    p += 17 + total;
  }
  return true;
}

bool Decoder::quantizers(size_t p, const size_t end) {
  while (p < end) {
    const int info = data[p++];
    const bool wide = info >> 4;
    if ((info & 15) > 3 || p + (wide ? 128 : 64) > end) return false;
    for (int i = 0; i < 64; ++i, p += wide ? 2 : 1)
      quant[info & 15][ZIGZAG[i]] = static_cast<uint16_t>(wide ? word(p) : data[p]);
  }
  return true;
}

bool Decoder::frame(const size_t p, const int wantedWidth) {
  if (!parts.empty() || p + 6 > size || data[p] != 8) return false;
  height = word(p + 1);
  width = word(p + 3);
  const int count = data[p + 5];
  if (!width || !height || count < 1 || count > 4 || p + 6 + count * 3 > size) return false;
  int hMost = 1, vMost = 1;
  for (int i = 0; i < count; ++i) {
    Component c;
    c.id = data[p + 6 + i * 3];
    c.h = data[p + 7 + i * 3] >> 4;
    c.v = data[p + 7 + i * 3] & 15;
    c.quant = data[p + 8 + i * 3] & 3;
    if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4) return false;
    hMost = std::max(hMost, c.h);
    vMost = std::max(vMost, c.v);
    parts.push_back(c);
  }
  if (count == 1) parts[0].h = parts[0].v = hMost = vMost = 1;
  // The first part is the brightness; it has every point in all files that are in use.
  if (parts[luma].h != hMost || parts[luma].v != vMost) return false;
  mcusWide = (width + 8 * hMost - 1) / (8 * hMost);
  mcusHigh = (height + 8 * vMost - 1) / (8 * vMost);
  for (auto& c : parts) {
    c.blocksWide = ((width * c.h + hMost - 1) / hMost + 7) / 8;
    c.blocksHigh = ((height * c.v + vMost - 1) / vMost + 7) / 8;
  }
  storedWide = mcusWide * hMost;
  storedHigh = mcusHigh * vMost;
  // An ordinary file needs one row of them at a time.
  const size_t blocks = static_cast<size_t>(storedWide) * (progressive ? storedHigh : vMost);
  masks = takeBytes(blocks * sizeof(uint64_t));
  if (!masks) return false;
  memset(masks.get(), 0, blocks * sizeof(uint64_t));
  kept = 1;
  while (kept < 8 && (width * kept + 7) / 8 < wantedWidth) kept *= 2;
  for (; kept; kept /= 2) {
    kernels = takeBytes(blocks * kept * kept * sizeof(int16_t));
    if (!kernels) continue;
    memset(kernels.get(), 0, blocks * kept * kept * sizeof(int16_t));
    return true;
  }
  return false;
}

void Decoder::restart() {
  bits = 0;
  bitCount = 0;
  stopped = false;
  empty = 0;
  for (auto& c : parts) c.prediction = 0;
  while (at + 1 < size && !(data[at] == 0xFF && data[at + 1] >= 0xD0 && data[at + 1] <= 0xD7)) {
    if (data[at] == 0xFF && data[at + 1] != 0 && data[at + 1] != 0xFF) return;  // another marker: the scan is over
    ++at;
  }
  at += 2;
}

void Decoder::dcBlock(Component& c, const size_t block, const bool keep) {
  if (high == 0) {
    c.prediction += extend(symbol(dc[c.dcTable]) & 15);
    if (keep) set(block, 0, c.prediction * (1 << low));
  } else if (get(1) && keep) {
    kernel(block)[0] = static_cast<int16_t>(kernel(block)[0] | 1 << low);
  }
}

void Decoder::acFirst(const size_t block) {
  if (empty) {
    --empty;
    return;
  }
  for (int k = first; k <= last && !broken; ++k) {
    const int both = symbol(*acNow), run = both >> 4, length = both & 15;
    if (length) {
      k += run;
      const int value = extend(length);
      if (k <= 63) set(block, ZIGZAG[k], value * (1 << low));
    } else if (run == 15) {
      k += 15;
    } else {
      empty = (1 << run) - 1 + get(run);
      return;
    }
  }
}

void Decoder::acRefine(const size_t block) {
  const uint64_t known = mask()[block];
  int k = first;
  if (!empty) {
    for (; k <= last && !broken; ++k) {
      const int both = symbol(*acNow);
      int run = both >> 4;
      int fresh = 0;
      if (both & 15) {
        fresh = get(1) ? 1 << low : -(1 << low);
      } else if (run < 15) {
        empty = (1 << run) + get(run);
        break;
      }
      for (; k <= last; ++k) {
        const int place = ZIGZAG[k];
        if (known >> place & 1) {
          if (get(1)) refine(block, place);
        } else if (run-- == 0) {
          if (fresh) set(block, place, fresh);
          break;
        }
      }
    }
  }
  if (empty) {
    for (; k <= last; ++k)
      if (known >> ZIGZAG[k] & 1 && get(1)) refine(block, ZIGZAG[k]);
    --empty;
  }
}

void Decoder::ordinaryBlock(Component& c, const size_t block, const bool keep) {
  c.prediction += extend(symbol(dc[c.dcTable]) & 15);
  if (keep) set(block, 0, c.prediction);
  const Huffman& table = ac[c.acTable];
  for (int k = 1; k <= 63 && !broken; ++k) {
    const int both = symbol(table), length = both & 15;
    if (!length) {
      if (both != 0xF0) return;
      k += 15;
      continue;
    }
    k += both >> 4;
    const int value = extend(length);
    if (keep && k <= 63) set(block, ZIGZAG[k], value);
  }
}

// Brightness and colours in one go, a strip of blocks at a time.
void Decoder::ordinaryScan(const int* chosen, const int count, RowSink& sink) {
  Component& c = parts[luma];
  const int high1 = count == 1 ? 1 : c.v;
  const int wide = count == 1 ? c.blocksWide : mcusWide, rows = count == 1 ? c.blocksHigh : mcusHigh;
  const size_t stored = static_cast<size_t>(storedWide) * high1;
  int untilRestart = restartEvery;
  for (int my = 0; my < rows; ++my) {
    memset(masks.get(), 0, stored * sizeof(uint64_t));
    memset(kernels.get(), 0, stored * kept * kept * sizeof(int16_t));
    for (int mx = 0; mx < wide; ++mx) {
      if (count == 1) {
        ordinaryBlock(c, mx, true);
      } else {
        for (int i = 0; i < count; ++i) {
          Component& part = parts[chosen[i]];
          for (int v = 0; v < part.v; ++v)
            for (int h = 0; h < part.h; ++h)
              ordinaryBlock(part, static_cast<size_t>(v) * storedWide + mx * part.h + h, chosen[i] == luma);
        }
      }
      if (restartEvery && --untilRestart == 0) {
        restart();
        broken = false;
        untilRestart = restartEvery;
      }
    }
    for (int v = 0; v < high1 && my * high1 + v < c.blocksHigh; ++v) outputRow(my * high1 + v, v, sink);
  }
}

bool Decoder::scan(size_t p, RowSink& sink) {
  if (parts.empty() || p >= size) return false;
  const int count = data[p++];
  if (count < 1 || count > 4 || p + count * 2 + 3 > size) return false;
  int chosen[4];
  for (int i = 0; i < count; ++i, p += 2) {
    chosen[i] = -1;
    for (size_t c = 0; c < parts.size(); ++c)
      if (parts[c].id == data[p]) chosen[i] = static_cast<int>(c);
    if (chosen[i] < 0) return false;
    parts[chosen[i]].dcTable = data[p + 1] >> 4 & 3;
    parts[chosen[i]].acTable = data[p + 1] & 3;
  }
  first = data[p];
  last = data[p + 1];
  high = data[p + 2] >> 4;
  low = data[p + 2] & 15;
  at = p + 3;
  if (!progressive) {
    first = high = low = 0;
    last = 63;
  } else if (first > last || last > 63 || low > 13 || (first > 0 && count > 1) || (first == 0 && last > 0)) return false;
  // The colours are of no use here: on to the next marker.
  if (std::find(chosen, chosen + count, luma) == chosen + count) return true;

  bits = 0;
  bitCount = 0;
  stopped = false;
  empty = 0;
  for (auto& c : parts) c.prediction = 0;
  acNow = &ac[parts[chosen[0]].acTable];
  for (int i = 0; i < count; ++i)
    if (first == 0 && high == 0 && !dc[parts[chosen[i]].dcTable].set) return false;
  if (first > 0 && !acNow->set) return false;
  if (!progressive) {
    for (int i = 0; i < count; ++i)
      if (!ac[parts[chosen[i]].acTable].set) return false;
    if (!startOutput(sink)) return false;
    ordinaryScan(chosen, count, sink);
    finished = true;
    return true;
  }

  int untilRestart = restartEvery;
  const auto step = [&] {
    if (restartEvery && --untilRestart == 0) {
      restart();
      untilRestart = restartEvery;
    }
  };
  if (count == 1) {
    Component& c = parts[luma];
    for (int y = 0; y < c.blocksHigh && !broken; ++y) {
      for (int x = 0; x < c.blocksWide && !broken; ++x) {
        const size_t block = static_cast<size_t>(y) * storedWide + x;
        if (first == 0)
          dcBlock(c, block, true);
        else if (high == 0)
          acFirst(block);
        else
          acRefine(block);
        step();
      }
    }
  } else {
    for (int my = 0; my < mcusHigh && !broken; ++my) {
      for (int mx = 0; mx < mcusWide && !broken; ++mx) {
        for (int i = 0; i < count; ++i) {
          Component& c = parts[chosen[i]];
          for (int v = 0; v < c.v; ++v)
            for (int h = 0; h < c.h; ++h)
              dcBlock(c, static_cast<size_t>(my * c.v + v) * storedWide + mx * c.h + h, chosen[i] == luma);
        }
        step();
      }
    }
  }
  broken = false;  // a damaged scan costs detail, not the page
  return true;
}

bool Decoder::startOutput(RowSink& sink) {
  const int n = kept;
  if (!sink.begin((width * n + 7) / 8, (height * n + 7) / 8)) return false;
  // Waves for n points, times 4096. Each direction carries the root of n/8.
  for (int x = 0; x < n; ++x)
    for (int u = 0; u < n; ++u)
      wave[x][u] = static_cast<int32_t>(std::lround(4096 * std::sqrt(n / 8.0) * std::sqrt((u ? 2.0 : 1.0) / n) *
                                                    std::cos((2 * x + 1) * u * M_PI / (2 * n))));
  strip = takeBytes(static_cast<size_t>(storedWide) * n * n);
  return static_cast<bool>(strip);
}

void Decoder::outputRow(const int row, const int storedRow, RowSink& sink) {
  const int n = kept;
  const int outHeight = (height * n + 7) / 8;
  const uint16_t* q = quant[parts[luma].quant];
  const size_t stride = static_cast<size_t>(storedWide) * n;
  for (int bx = 0; bx < parts[luma].blocksWide; ++bx) {
    const size_t block = static_cast<size_t>(storedRow) * storedWide + bx;
    const int16_t* k = kernel(block);
    uint8_t* into = strip.get() + static_cast<size_t>(bx) * n;
    if (!(mask()[block] & ~uint64_t{1})) {
      const int even = std::clamp((k[0] * q[0] + 4) / 8 + 128, 0, 255);
      for (int y = 0; y < n; ++y) memset(into + y * stride, even, n);
      continue;
    }
    int32_t half[8][8];
    int deepest = 0;
    for (int v = 0; v < n; ++v) {
      int32_t c[8];
      int most = -1;
      for (int u = 0; u < n; ++u) {
        c[u] = k[v * n + u] * q[v * 8 + u];
        if (c[u]) most = u;
      }
      if (most >= 0) deepest = v;
      for (int x = 0; x < n; ++x) {
        int32_t total = 0;
        for (int u = 0; u <= most; ++u) total += c[u] * wave[x][u];
        half[v][x] = (total + 128) >> 8;
      }
    }
    for (int y = 0; y < n; ++y) {
      uint8_t* line = into + y * stride;
      for (int x = 0; x < n; ++x) {
        int32_t total = 1 << 13;
        for (int v = 0; v <= deepest; ++v) total += half[v][x] * (wave[y][v] >> 2);
        line[x] = static_cast<uint8_t>(std::clamp<int32_t>(total >> 14, -128, 127) + 128);
      }
    }
  }
  for (int y = 0; y < n && row * n + y < outHeight; ++y) sink.row(strip.get() + y * stride);
}

bool Decoder::run(const int wantedWidth, RowSink& sink) {
  if (word(0) != 0xFFD8) return false;
  dc.resize(4);
  ac.resize(4);
  at = 2;
  bool seen = false;
  while (at + 3 < size) {
    if (data[at] != 0xFF || data[at + 1] == 0 || data[at + 1] == 0xFF || (data[at + 1] >= 0xD0 && data[at + 1] <= 0xD7)) {
      ++at;
      continue;
    }
    const int marker = data[at + 1];
    if (marker == 0xD9) break;
    const size_t p = at + 4, end = at + 2 + word(at + 2);
    if (end > size) break;
    at = end;
    if (marker == 0xC4) {
      if (!tables(p, end)) return false;
    } else if (marker == 0xDB) {
      if (!quantizers(p, end)) return false;
    } else if (marker == 0xDD) {
      restartEvery = word(p);
    } else if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2) {
      progressive = marker == 0xC2;
      if (!frame(p, wantedWidth)) return false;
    } else if ((marker >= 0xC3 && marker <= 0xCF && marker != 0xC8 && marker != 0xCC)) {
      return false;
    } else if (marker == 0xDA) {
      if (!scan(p, sink)) break;
      if (finished) return true;
      seen = true;
    }
  }
  if (!seen || !progressive || !startOutput(sink)) return false;
  for (int by = 0; by < parts[luma].blocksHigh; ++by) outputRow(by, by, sink);
  return true;
}

}  // namespace

bool JpegPage::decode(const uint8_t* data, const size_t size, const int wantedWidth, RowSink& sink) {
  auto decoder = std::unique_ptr<Decoder>(new (std::nothrow) Decoder(data, size));
  return decoder && decoder->run(wantedWidth, sink);
}

bool JpegPage::probe(const uint8_t* data, const size_t size, int& width, int& height) {
  if (size < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
  for (size_t at = 2; at + 9 < size;) {
    if (data[at] != 0xFF) {
      ++at;
      continue;
    }
    const int marker = data[at + 1];
    if (marker == 0xFF || marker == 0 || marker == 1 || (marker >= 0xD0 && marker <= 0xD8)) {
      at += marker == 0xFF ? 1 : 2;
      continue;
    }
    if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) {
      height = data[at + 5] << 8 | data[at + 6];
      width = data[at + 7] << 8 | data[at + 8];
      return width > 0 && height > 0;
    }
    at += 2 + (data[at + 2] << 8 | data[at + 3]);
  }
  return false;
}

}  // namespace manga
