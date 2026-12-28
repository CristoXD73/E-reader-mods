#include "PreparePage.h"

#include "Pictures.h"

#include <cstring>

namespace manga {
namespace {

// The most grey points kept at once: a page twice as wide as it is shown.
constexpr int64_t MOST_POINTS = 3500 * 1000;

// Makes a large picture smaller by a whole number on its way.
class Shrinker final : public RowSink {
 public:
  Shrinker(RowSink& next, const int by) : next(next), by(by) {}
  bool begin(const int w, const int h) override {
    width = w / by;
    height = h / by;
    if (width < 1 || height < 1) return false;
    if (by > 1) {
      sum.assign(width, 0);
      line.resize(width);
    }
    return next.begin(width, height);
  }
  void row(const uint8_t* grey) override {
    if (by == 1) return next.row(grey);
    if (done >= height) return;
    for (int x = 0; x < width; ++x)
      for (int i = 0; i < by; ++i) sum[x] += *grey++;
    if (++rows < by) return;
    for (int x = 0; x < width; ++x) line[x] = static_cast<uint8_t>(sum[x] / (by * by));
    next.row(line.data());
    sum.assign(width, 0);
    rows = 0;
    ++done;
  }

 private:
  RowSink& next;
  const int by;
  int width = 0, height = 0, rows = 0, done = 0;
  std::vector<uint32_t> sum;
  std::vector<uint8_t> line;
};

// Straight from the file to the panel's greys, for strips that are too long to keep.
class Straight final : public RowSink {
 public:
  Straight(const Extent size, const uint8_t (&greys)[4]) : size(size), greys(greys) {}
  bool begin(const int w, const int h) override {
    started = press.begin(Box{0, 0, w, h}, size.width, size.height, 12, 240, greys);
    return started;
  }
  void row(const uint8_t* grey) override {
    if (!press.done()) press.row(grey);
  }
  Picture finish() { return started ? press.finish() : Picture{}; }

 private:
  GreyPress press;
  const Extent size;
  const uint8_t (&greys)[4];
  bool started = false;
};

// The upper half over the lower one, each as large as the screen allows.
Picture halves(const GreyPage& grey, const Box& page, const Extent screen, const int black, const int white, const uint8_t (&greys)[4]) {
  Picture both;
  both.width = screen.width;
  both.height = screen.height * 2;
  both.rowBytes = (static_cast<size_t>(both.width) + 3) / 4;
  both.data = takeBytes(both.bytes());
  if (!both.data) return {};
  memset(both.data.get(), 0xFF, both.bytes());
  // Where no gap parts the panels, both halves show a little of the middle.
  const int cut = grey.gap(page), middle = page.y + page.height / 2, shared = cut ? 0 : page.height / 28;
  const int upTo = (cut ? cut : middle) + shared, from = (cut ? cut : middle) - shared;
  for (int i = 0; i < 2; ++i) {
    const Box half = grey.tight(i == 0 ? Box{page.x, page.y, page.width, upTo - page.y}
                                       : Box{page.x, from, page.width, page.y + page.height - from});
    const double scale = std::min(static_cast<double>(screen.width) / half.width, static_cast<double>(screen.height) / half.height);
    // Up to a twentieth wider or higher where that fills the screen: nobody sees it.
    const int w = std::min(screen.width, static_cast<int>(half.width * scale * 1.06)), h = std::min(screen.height, static_cast<int>(half.height * scale * 1.05));
    const Picture part = grey.press(half, std::max(8, w & ~3), std::max(8, h), black, white, greys);
    if (!part) return {};
    const size_t left = (both.rowBytes - part.rowBytes) / 2;
    uint8_t* into = both.data.get() + both.rowBytes * (screen.height * i + (screen.height - part.height) / 2) + left;
    for (int y = 0; y < part.height; ++y, into += both.rowBytes) memcpy(into, part.data.get() + part.rowBytes * y, part.rowBytes);
  }
  return both;
}

}  // namespace

Picture preparePage(const uint8_t* data, const size_t size, const Wish& wish) {
  PictureInfo info;
  if (!probePicture(data, size, info) || info.width < 1 || info.height < 1) return {};
  const uint8_t(&greys)[4] = wish.inkOnly ? PANEL_INK : PANEL_GREYS;
  const Extent page{info.width, info.height};
  const auto target = [&](const Extent from) {
    return wish.fill ? wish.screen : fitPage(from, wish.screen, wish.view, wish.closer);
  };
  const Extent whole = target(page);
  // Trimmed, less of the page fills the same space.
  int wanted = whole.width + (wish.trim ? whole.width / 7 : 0);
  if (wish.fill) wanted = std::max(wanted, static_cast<int>(static_cast<int64_t>(whole.height) * page.width / page.height));

  if (!wish.fill && page.height > 3 * page.width) {
    Straight straight(whole, greys);
    if (!decodePicture(data, size, info, whole.width, straight)) return {};
    return straight.finish();
  }

  // The size the picture will come in; JPEGs shrink by themselves while they are read.
  int by = 1;
  if (info.kind == PictureInfo::Kind::Jpeg)
    while (by < 8 && page.width / (by * 2) >= wanted) by *= 2;
  int shrink = std::max(1, page.width / by / std::max(1, wanted));
  while (static_cast<int64_t>(page.width / by / shrink) * (page.height / by / shrink) > MOST_POINTS) ++shrink;

  GreyPage grey;
  Shrinker shrinker(grey, shrink);
  if (!decodePicture(data, size, info, wanted, shrinker)) return {};
  Box box = wish.trim ? grey.inside(wish.closer) : Box{0, 0, grey.width, grey.height};
  int black = 0, white = 255;
  grey.tones(box, black, white);
  if (wish.fill) {
    const int width = static_cast<int>(static_cast<int64_t>(box.height) * wish.screen.width / wish.screen.height);
    if (width < box.width) {
      box.x += (box.width - width) * wish.cutAt / 100;
      box.width = std::max(1, width);
    } else {
      const int height = static_cast<int>(static_cast<int64_t>(box.width) * wish.screen.height / wish.screen.width);
      box.y += (box.height - height) / 2;
      box.height = std::max(1, height);
    }
  }
  if (wish.view.zoom == Zoom::Bigger && !wish.fill && !wish.closer && wish.view.direction != Direction::Down &&
      wish.screen.width > wish.screen.height && box.height * 10 > box.width * 9)
    return halves(grey, box, wish.screen, black, white, greys);
  Extent out = target({box.width, box.height});
  if (!wish.fill && !wish.closer && wish.trim && out.height < wish.screen.height && out.height > wish.screen.height * 3 / 4)
    out.height = std::min(wish.screen.height, out.height * 21 / 20);
  return grey.press(box, out.width, out.height, black, white, greys);
}

}  // namespace manga
