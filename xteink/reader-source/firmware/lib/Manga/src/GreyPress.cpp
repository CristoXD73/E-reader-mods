#include "GreyPress.h"

#include <algorithm>
#include <cstring>

namespace manga {

bool GreyPress::begin(const Box& source, const int width, const int height, const int black, const int white,
                      const uint8_t (&levels)[4]) {
  from = source;
  if (from.width <= 0 || from.height <= 0 || width <= 0 || height <= 0) return false;
  out = Picture{};
  out.width = width;
  out.height = height;
  out.rowBytes = (static_cast<size_t>(width) + 3) / 4;
  out.data = takeBytes(out.bytes());
  if (!out.data) return false;
  memset(out.data.get(), 0xFF, out.bytes());

  const int range = std::max(1, white - black);
  for (int i = 0; i < 256; ++i) tone[i] = static_cast<uint8_t>(std::clamp((i - black) * 255 / range, 0, 255));
  memcpy(greys, levels, sizeof(greys));
  for (int i = 0; i < 256; ++i) {
    int best = 0;
    for (int g = 1; g < 4; ++g)
      if (std::abs(greys[g] - i) < std::abs(greys[best] - i)) best = g;
    // Of two equal greys (plain black and white) the outer one is meant.
    if (greys[best] == 255) best = 3;
    if (greys[best] == 0) best = 0;
    nearest[i] = static_cast<uint8_t>(best);
  }

  columnAt.resize(width + 1);
  for (int x = 0; x <= width; ++x)
    columnAt[x] = static_cast<uint32_t>(static_cast<uint64_t>(x) * from.width * 256 / width);
  line.assign(width, 0);
  before.clear();
  sum.assign(width, 0);
  mix.assign(width, 0);
  weight = 0;
  for (auto& e : error) e.assign(width + 2, 0);
  rowStep = static_cast<uint32_t>((static_cast<uint64_t>(from.height) << 16) / height);
  sourceRow = -from.y;
  outRow = 0;
  return true;
}

// One source row to target width, values times 16.
void GreyPress::squeeze(const uint8_t* source, uint16_t* into) const {
  source += from.x;
  if (out.width >= from.width) {
    for (int x = 0; x < out.width; ++x) {
      // The middle of the target point, between the middles of two source points.
      const int at = static_cast<int>((columnAt[x] + columnAt[x + 1]) / 2) - 128;
      const int left = std::clamp(at >> 8, 0, from.width - 1), right = std::min(left + 1, from.width - 1);
      const int part = at < 0 ? 0 : at & 255;
      into[x] = static_cast<uint16_t>((tone[source[left]] * (256 - part) + tone[source[right]] * part) >> 4);
    }
    return;
  }
  for (int x = 0; x < out.width; ++x) {
    const uint32_t begin = columnAt[x], end = columnAt[x + 1];
    uint32_t i = begin >> 8;
    const uint32_t last = end >> 8;
    uint32_t total = tone[source[i]] * (256 - (begin & 255));
    for (++i; i < last; ++i) total += tone[source[i]] * 256u;
    if (end & 255) total += tone[source[last]] * (end & 255);
    into[x] = static_cast<uint16_t>(total * 16 / (end - begin));
  }
}

// Nearly white is paper and nearly black is ink: no specks around small letters. Values times 16.
static int crisp(const int value) { return std::clamp((value - 24 * 16) * 255 / (245 - 24), 0, 255 * 16); }

void GreyPress::emit(const uint16_t* values) {
  uint8_t* into = out.data.get() + out.rowBytes * outRow;
  memset(into, 0, out.rowBytes);
  int16_t* here = error[outRow & 1].data() + 1;
  int16_t* below = error[~outRow & 1].data() + 1;
  std::fill(error[~outRow & 1].begin(), error[~outRow & 1].end(), 0);
  // Back and forth, so the rounding makes no slanted stripes.
  const int step = outRow & 1 ? -1 : 1;
  for (int n = 0, x = step > 0 ? 0 : out.width - 1; n < out.width; ++n, x += step) {
    const int source = crisp(values[x]);
    const int want = std::clamp(source + here[x], 0, 255 * 16);
    const int grey = nearest[want >> 4];
    into[x / 4] |= static_cast<uint8_t>(grey << (6 - x % 4 * 2));
    // Clean paper and solid ink take no specks from their surroundings.
    const int off = source >= 252 * 16 || source <= 3 * 16 ? 0 : want - greys[grey] * 16;
    if (x + step >= 0 && x + step < out.width) here[x + step] += off * 7 / 16;
    below[x - step] += off * 3 / 16;
    below[x] += off * 5 / 16;
    below[x + step] += off / 16;
  }
  ++outRow;
}

void GreyPress::row(const uint8_t* source) {
  const int y = sourceRow++;
  if (y < 0 || y >= from.height || done()) return;
  if (out.height >= from.height) {
    std::swap(line, before);
    line.resize(out.width);
    squeeze(source, line.data());
    if (y == 0) before = line;
    // Every target row whose middle lies between the row above and this one; the last row serves the rest too.
    const int64_t here = static_cast<int64_t>(y) << 16;
    while (!done()) {
      const int64_t at = static_cast<int64_t>(rowStep) * outRow + rowStep / 2 - 32768;
      if (at > here && y < from.height - 1) return;
      const int part = static_cast<int>(std::clamp<int64_t>((at - here + 65536) >> 8, 0, 256));
      for (int x = 0; x < out.width; ++x) mix[x] = static_cast<uint16_t>((before[x] * (256 - part) + line[x] * part) >> 8);
      emit(mix.data());
    }
    return;
  }
  squeeze(source, line.data());
  // This row's share of the target row it falls in, and of the next one.
  uint64_t top = static_cast<uint64_t>(y) << 16;
  const uint64_t bottom = top + 65536;
  while (!done()) {
    const uint64_t end = outRow == out.height - 1 ? static_cast<uint64_t>(from.height) << 16
                                                  : static_cast<uint64_t>(rowStep) * (outRow + 1);
    const auto share = static_cast<uint32_t>((std::min(bottom, end) - top) >> 8);
    weight += share;
    for (int x = 0; x < out.width; ++x) sum[x] += line[x] * share;
    if (bottom < end) return;
    for (int x = 0; x < out.width; ++x) mix[x] = static_cast<uint16_t>(sum[x] / std::max<uint32_t>(1, weight));
    emit(mix.data());
    std::fill(sum.begin(), sum.end(), 0);
    weight = 0;
    top = end;
    if (top >= bottom) return;
  }
}

Picture GreyPress::finish() {
  for (auto& e : error) std::vector<int16_t>().swap(e);
  return std::move(out);
}

bool GreyPage::begin(const int w, const int h) {
  width = w;
  height = h;
  rows = 0;
  data = w > 0 && h > 0 ? takeBytes(static_cast<size_t>(w) * h) : Bytes();
  if (data) memset(data.get(), 0xFF, static_cast<size_t>(w) * h);
  return static_cast<bool>(data);
}

void GreyPage::row(const uint8_t* grey) {
  if (rows < height) memcpy(data.get() + static_cast<size_t>(width) * rows++, grey, width);
}

Box GreyPage::inside(const bool marks) const {
  // An edge is empty as long as nearly all of its points have the colour of the paper (or of a black border).
  const auto empty = [this](const int start, const int step, const int count) {
    const uint8_t* p = data.get() + start;
    int bright = 0, dark = 0;
    for (int i = 0; i < count; ++i, p += step) {
      bright += *p > 215;
      dark += *p < 30;
    }
    const int stray = std::max(1, count / 250);
    return bright >= count - stray || dark >= count - stray;
  };
  Box box{0, 0, width, height};
  const int mostX = width / 5, mostY = height / 5;
  while (box.y < mostY && empty(box.y * width, 1, width)) ++box.y;
  int bottom = height;
  while (height - bottom < mostY && empty((bottom - 1) * width, 1, width)) --bottom;
  // A page number or a sign of the scanners: low, narrow, and apart from the drawing.
  const auto isMark = [&](const int edge, const int step) {
    const int apart = height / 160 + 2;
    int rows = 0, gap = 0;
    std::vector<bool> inked(width);
    for (int y = edge; gap < apart; ++rows, y += step) {
      if (rows > height / 15 + apart) return 0;
      if (empty(y * width, 1, width)) {
        ++gap;
        continue;
      }
      gap = 0;
      const uint8_t* p = data.get() + static_cast<size_t>(y) * width;
      for (int x = 0; x < width; ++x)
        if (p[x] <= 215) inked[x] = true;
    }
    const auto points = [&](const int from, const int to) { return std::count(inked.begin() + from, inked.begin() + to, true); };
    const auto all = points(0, width);
    return all < width / 10 || (all < width * 2 / 5 && points(width * 2 / 5, width * 3 / 5) == 0) ? rows : 0;
  };
  const int mostMark = marks ? 0 : height / 8;
  for (int n = 0; n < 3; ++n) {
    if (const int rows = isMark(bottom - 1, -1); rows && height - bottom + rows < mostMark) bottom -= rows;
    while (height - bottom < mostY && empty((bottom - 1) * width, 1, width)) --bottom;
    if (const int rows = isMark(box.y, 1); rows && box.y + rows < mostMark) box.y += rows;
    while (box.y < mostY && empty(box.y * width, 1, width)) ++box.y;
  }
  const int rowsLeft = bottom - box.y;
  while (box.x < mostX && empty(box.y * width + box.x, width, rowsLeft)) ++box.x;
  int right = width;
  while (width - right < mostX && empty(box.y * width + right - 1, width, rowsLeft)) --right;
  // A picture that is empty up to the limit has no border: it is an empty page or a quiet drawing.
  const int spare = 2;
  const int x0 = std::max(0, box.x - spare), y0 = std::max(0, box.y - spare);
  return Box{x0, y0, std::min(width, right + spare) - x0, std::min(height, bottom + spare) - y0};
}

Box GreyPage::tight(Box box) const {
  const auto empty = [this](const int start, const int step, const int count) {
    int inked = 0;
    for (const uint8_t* p = data.get() + start; p < data.get() + start + static_cast<size_t>(step) * count; p += step) inked += *p <= 215;
    return inked <= std::max(1, count / 250);
  };
  const Box all = box;
  while (box.height > all.height * 2 / 3 && empty(box.y * width + box.x, 1, box.width)) ++box.y, --box.height;
  while (box.height > all.height * 2 / 3 && empty((box.y + box.height - 1) * width + box.x, 1, box.width)) --box.height;
  while (box.width > all.width * 2 / 3 && empty(box.y * width + box.x, width, box.height)) ++box.x, --box.width;
  while (box.width > all.width * 2 / 3 && empty(box.y * width + box.x + box.width - 1, width, box.height)) --box.width;
  return box;
}

int GreyPage::gap(const Box& box) const {
  int best = 0, nearest = box.height * 14 / 100;
  const int middle = box.y + box.height / 2;
  for (int y = middle - nearest; y <= middle + nearest; ++y) {
    const uint8_t* p = data.get() + static_cast<size_t>(y) * width + box.x;
    int bright = 0, dark = 0;
    for (int x = 0; x < box.width; ++x) bright += p[x] > 215, dark += p[x] < 30;
    const int most = box.width - box.width / 50;
    if ((bright >= most || dark >= most) && std::abs(y - middle) < nearest) best = y, nearest = std::abs(y - middle);
  }
  if (best) return best;
  // Panels that touch: along the straight line between them.
  const auto inked = [&](const int y) {
    const uint8_t* p = data.get() + static_cast<size_t>(y) * width + box.x;
    int dark = 0;
    for (int x = 0; x < box.width; ++x) dark += p[x] < 110;
    return dark;
  };
  int strongest = box.width / 5;
  for (int y = middle - nearest; y <= middle + nearest; ++y) {
    const int here = inked(y), step = here - std::min(inked(y - 5), inked(y + 5));
    if (here > box.width * 11 / 20 && step > strongest) best = y + 1, strongest = step;
  }
  return best;
}

void GreyPage::tones(const Box& box, int& black, int& white) const {
  uint32_t count[256] = {};
  uint32_t total = 0;
  for (int y = box.y; y < box.y + box.height; y += 3) {
    const uint8_t* p = data.get() + static_cast<size_t>(width) * y;
    for (int x = box.x; x < box.x + box.width; x += 3, ++total) ++count[p[x]];
  }
  black = 0;
  white = 255;
  if (!total) return;
  uint32_t seen = 0;
  while (black < 60 && (seen += count[black]) < total / 50) ++black;
  // The paper is the commonest bright grey; everything as bright as that is white.
  int paper = 255;
  uint32_t bright = 0;
  for (int i = 255; i >= 180; --i) {
    bright += count[i];
    if (count[i] > count[paper]) paper = i;
  }
  if (bright > total / 8) {
    white = std::max(190, paper - 12);
  } else {
    seen = 0;
    while (white > 190 && (seen += count[white]) < total / 50) --white;
  }
}

Picture GreyPage::press(const Box& box, const int w, const int h, const int black, const int white,
                        const uint8_t (&greys)[4]) const {
  GreyPress press;
  if (!press.begin(Box{box.x, 0, box.width, box.height}, w, h, black, white, greys)) return {};
  for (int y = box.y; y < box.y + box.height && !press.done(); ++y)
    press.row(data.get() + static_cast<size_t>(width) * y);
  return press.finish();
}

}  // namespace manga
