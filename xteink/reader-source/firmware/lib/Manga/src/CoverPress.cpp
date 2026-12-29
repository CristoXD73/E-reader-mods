#include "CoverPress.h"

#include "Pictures.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace manga {
namespace {

using Floats = std::unique_ptr<float, FreeMemory>;

Floats takeFloats(const size_t count) {
  Floats got(static_cast<float*>(malloc(count * sizeof(float))));
  if (got) std::fill(got.get(), got.get() + count, 0.0f);
  return got;
}

// Shrinks the rows on their way, so the large picture is never kept.
class Average final : public RowSink {
 public:
  Average(const int width, const int height) : width(width), height(height) {}

  bool begin(const int w, const int h) override {
    if (w < 1 || h < 1) return false;
    sourceWidth = w;
    sourceHeight = h;
    const double have = static_cast<double>(w) / h, want = static_cast<double>(width) / height;
    double cutWidth = w, cutHeight = h;
    drawnWidth = width;
    drawnHeight = height;
    // It always fills the cover, without bars. Up to a twentieth is stretched, which nobody sees; the rest is cut off.
    if (have > want)
      cutWidth = std::min<double>(w, h * want * 1.05);
    else
      cutHeight = std::min<double>(h, w / want * 1.05);
    left = (w - cutWidth) / 2;
    top = (h - cutHeight) / 2;
    stepX = cutWidth / drawnWidth;
    stepY = cutHeight / drawnHeight;
    out = takeFloats(static_cast<size_t>(drawnWidth) * drawnHeight);
    line.assign(drawnWidth, 0);
    return static_cast<bool>(out);
  }

  void row(const uint8_t* grey) override {
    const int y = at++;
    const double from = (y - top) / stepY, to = (y + 1 - top) / stepY;
    if (y >= sourceHeight || to <= 0 || from >= drawnHeight) return;
    for (int x = 0; x < drawnWidth; ++x) {
      const float a = static_cast<float>(left + x * stepX), b = static_cast<float>(left + (x + 1) * stepX);
      float sum = 0, weight = 0;
      for (int i = std::max(0, static_cast<int>(a)); i < sourceWidth && i < b; ++i) {
        const float part = std::min(b, static_cast<float>(i + 1)) - std::max(a, static_cast<float>(i));
        if (part <= 0) continue;
        sum += part * grey[i];
        weight += part;
      }
      line[x] = weight > 0 ? sum / weight : 255;
    }
    for (int i = std::max(0, static_cast<int>(from)); i < drawnHeight && i < to; ++i) {
      const float part = static_cast<float>(std::min(to, i + 1.0) - std::max(from, static_cast<double>(i)));
      if (part <= 0) continue;
      float* into = out.get() + static_cast<size_t>(drawnWidth) * i;
      for (int x = 0; x < drawnWidth; ++x) into[x] += part * line[x];
    }
  }

  const int width, height;
  int drawnWidth = 0, drawnHeight = 0;
  Floats out;

 private:
  int sourceWidth = 0, sourceHeight = 0, at = 0;
  double left = 0, top = 0, stepX = 1, stepY = 1;
  std::vector<float> line;
};

}  // namespace

Picture pressCover(const uint8_t* data, const size_t size, const int width, const int height) {
  PictureInfo info;
  if (width < 8 || height < 8 || !probePicture(data, size, info) || info.width < 1 || info.height < 1) return {};
  // At least as large as it is shown in both directions, also where a part is cut off.
  const int wanted = std::max(width, static_cast<int>(static_cast<int64_t>(height) * info.width / info.height));
  Average small(width, height);
  if (!decodePicture(data, size, info, wanted, small) || !small.out) return {};
  const int w = small.drawnWidth, h = small.drawnHeight;
  const size_t points = static_cast<size_t>(w) * h;
  float* grey = small.out.get();

  // The darkest and the brightest hundredth become black and white.
  uint32_t count[256] = {};
  for (size_t i = 0; i < points; ++i) ++count[std::clamp(static_cast<int>(grey[i] + 0.5f), 0, 255)];
  int black = 0, white = 255;
  for (size_t seen = count[0]; black < 70 && seen < points / 100; seen += count[++black]) {
  }
  for (size_t seen = count[255]; white > 170 && seen < points / 100; seen += count[--white]) {
  }

  Floats sharp = takeFloats(points);
  if (!sharp) return {};
  for (int y = 0; y < h; ++y) {
    const float* rows[3] = {grey + w * std::max(0, y - 1), grey + w * y, grey + w * std::min(h - 1, y + 1)};
    for (int x = 0; x < w; ++x) {
      const int l = std::max(0, x - 1), r = std::min(w - 1, x + 1);
      const float soft = (rows[0][l] + rows[0][r] + rows[2][l] + rows[2][r] + 2 * (rows[0][x] + rows[2][x] + rows[1][l] + rows[1][r]) +
                          4 * rows[1][x]) / 16;
      const float value = rows[1][x] + 0.7f * (rows[1][x] - soft);
      sharp.get()[static_cast<size_t>(w) * y + x] = std::clamp((value - black) * 255 / (white - black), 0.0f, 255.0f);
    }
  }

  Picture made;
  made.width = width;
  made.height = height;
  made.rowBytes = (static_cast<size_t>(width) + 3) / 4;
  made.data = takeBytes(made.bytes());
  if (!made.data) return {};
  memset(made.data.get(), 0xFF, made.bytes());
  const int atX = (width - w) / 2, atY = (height - h) / 2;
  std::vector<float> error(w + 2, 0), next(w + 2, 0);
  for (int y = 0; y < h; ++y) {
    uint8_t* into = made.data.get() + made.rowBytes * (atY + y);
    const float* from = sharp.get() + static_cast<size_t>(w) * y;
    // To the right and back again: always the same way draws worms.
    const int way = y % 2 ? -1 : 1;
    for (int i = 0, x = way > 0 ? 0 : w - 1; i < w; ++i, x += way) {
      const float value = std::clamp(from[x] + error[x + 1], -40.0f, 295.0f);
      int best = 0;
      for (int g = 1; g < 4; ++g)
        if (std::fabs(PANEL_GREYS[g] - value) < std::fabs(PANEL_GREYS[best] - value)) best = g;
      const float rest = value - PANEL_GREYS[best];
      if (x + 1 + way >= 0 && x + 1 + way < w + 2) error[x + 1 + way] += rest * 7 / 16;
      next[x + 1 - way] += rest * 3 / 16;
      next[x + 1] += rest * 5 / 16;
      next[x + 1 + way] += rest * 1 / 16;
      const int shift = 6 - (atX + x) % 4 * 2;
      uint8_t& four = into[(atX + x) / 4];
      four = static_cast<uint8_t>((four & ~(3 << shift)) | best << shift);
    }
    error.swap(next);
    std::fill(next.begin(), next.end(), 0.0f);
  }
  return made;
}

CoverLook coverLook(const Picture& cover) {
  CoverLook look;
  constexpr int W = CoverLook::WIDE, H = CoverLook::TALL;
  if (!cover.data || cover.width < W || cover.height < H) return look;
  uint32_t sum[W * H] = {}, count[W * H] = {};
  for (int y = 0; y < cover.height; ++y) {
    const uint8_t* row = cover.data.get() + cover.rowBytes * y;
    for (int x = 0; x < cover.width; ++x) {
      const int cell = y * H / cover.height * W + x * W / cover.width;
      sum[cell] += PANEL_GREYS[row[x / 4] >> (6 - x % 4 * 2) & 3];
      ++count[cell];
    }
  }
  for (int i = 0; i < W * H; ++i) look.cells[i] = static_cast<uint8_t>(sum[i] / count[i]);
  return look;
}

// Real covers of four books: the same one 0.92 and more, two with the same picture and other lettering 0.83, all others
// below 0.7. One cell of shift is allowed, because they are cut differently.
bool sameCover(const CoverLook& a, const CoverLook& b) {
  constexpr int W = CoverLook::WIDE, H = CoverLook::TALL;
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx) {
      float n = 0, sa = 0, sb = 0, aa = 0, bb = 0, ab = 0;
      for (int y = std::max(0, dy); y < H + std::min(0, dy); ++y)
        for (int x = std::max(0, dx); x < W + std::min(0, dx); ++x) {
          const float p = a.cells[y * W + x], q = b.cells[(y - dy) * W + x - dx];
          ++n;
          sa += p;
          sb += q;
          aa += p * p;
          bb += q * q;
          ab += p * q;
        }
      const float va = aa - sa * sa / n, vb = bb - sb * sb / n;
      if (va > 100 && vb > 100 && ab - sa * sb / n > 0.88f * std::sqrt(va) * std::sqrt(vb)) return true;
    }
  return false;
}

}  // namespace manga
