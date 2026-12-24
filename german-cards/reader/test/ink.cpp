// What the eye sees: a simple model of the ink (each frame of drive brings a dot 1/6 of the way to its colour),
// first with a push only for what changed since the last picture, then with AnimationInk. Pictures in out/ink-*.png.
#include <cmath>
#include "host.h"
#include "../ink/AnimationInk.h"
constexpr int DOTS = 48000 * 8, WORDS = 12000;
using Frame = std::vector<uint8_t>;
struct Panel {
  std::vector<float> x = std::vector<float>(DOTS, 1.0f);
  void push(const uint32_t* now, const uint32_t* drive, int frames) {
    const float left = std::pow(1 - 1 / 6.0f, frames);
    const auto n = reinterpret_cast<const uint8_t*>(now), d = reinterpret_cast<const uint8_t*>(drive);
    for (int i = 0; i < DOTS; ++i) if (d[i >> 3] >> (7 - (i & 7)) & 1) { const float to = n[i >> 3] >> (7 - (i & 7)) & 1; x[i] = to + (x[i] - to) * left; }
  }
  double wrong(const uint8_t* now) const { double s = 0; for (int i = 0; i < DOTS; ++i) s += std::fabs(x[i] - (now[i >> 3] >> (7 - (i & 7)) & 1)); return 100 * s / DOTS; }
};
static void save(const std::vector<std::vector<float>>& f, const std::string& name, int cols) {
  const int rows = (f.size() + cols - 1) / cols, W = cols * 488, H = rows * 808; std::vector<uint8_t> px(W * H, 120);
  for (size_t i = 0; i < f.size(); ++i) for (int y = 0; y < 800; ++y) for (int x = 0; x < 480; ++x) px[(i / cols * 808 + y) * W + i % cols * 488 + x] = 30 + 200 * f[i][(479 - x) * 800 + y];
  uint8_t head[1078] = {'B', 'M'}; auto u = [&](int o, uint32_t v) { memcpy(head + o, &v, 4); };
  u(2, 1078 + px.size()); u(10, 1078); u(14, 40); u(18, W); u(22, -H); u(26, 1 | 8 << 16); u(34, px.size());
  for (int i = 0; i < 256; ++i) head[54 + i * 4] = head[55 + i * 4] = head[56 + i * 4] = i;
  FILE* o = fopen(name.c_str(), "wb"); fwrite(head, 1, 1078, o); fwrite(px.data(), 1, px.size(), o); fclose(o);
}
int main() {
  std::vector<Frame> film; std::vector<Show> kinds;
  MacHost h; h.film = &film; h.kinds = &kinds; h.clock = 1798000000000LL; h.frameCost = 330;
  CardGame g(h); if (!g.begin()) return 1;
  std::vector<std::pair<std::string, size_t>> parts{{"home", 0}};
  auto play = [&](const char* name, Event e) { parts.push_back({name, film.size()}); g.handle(e); };
  play("pack", {Do::Tap, 240, 300}); play("turn", {Do::Tap, 240, 300}); play("good", {Do::Tap, 300, 740});
  play("turn2", {Do::Tap, 240, 300}); play("again", {Do::Tap, 50, 740}); parts.push_back({"", film.size()});
  Panel was, now; std::vector<uint32_t> last(WORDS), hi(WORDS), lo(WORDS), drive(WORDS), prev(WORDS), settled(WORDS);
  freeink::AnimationInk ink{last.data(), hi.data(), lo.data()};
  std::vector<std::vector<float>> a, b; double sumA = 0, sumB = 0, restA = 0, restB = 0; size_t part = 0; int moves = 0, rests = 0;
  for (size_t i = 0; i < film.size(); ++i) {
    const auto f = reinterpret_cast<const uint32_t*>(film[i].data());
    while (part + 1 < parts.size() && i >= parts[part + 1].second) ++part;
    if (kinds[i] == Show::Clean) { for (int d = 0; d < DOTS; ++d) was.x[d] = now.x[d] = film[i][d >> 3] >> (7 - (d & 7)) & 1; ink.start(f, WORDS); std::copy(f, f + WORDS, prev.begin()); settled = prev; }
    else {
      const bool rest = kinds[i] == Show::Settle; std::vector<uint32_t> d(WORDS);
      for (int w = 0; w < WORDS; ++w) d[w] = f[w] ^ (rest ? settled[w] : prev[w]);
      was.push(f, d.data(), rest ? 15 : 6); std::copy(f, f + WORDS, prev.begin()); if (rest) settled = prev;
      ink.next(f, drive.data(), WORDS, rest); now.push(f, drive.data(), rest ? 16 : 8);
      (rest ? restA : sumA) += was.wrong(film[i].data()); (rest ? restB : sumB) += now.wrong(film[i].data()); ++(rest ? rests : moves);
    }
    a.push_back(was.x); b.push_back(now.x);
    if (i + 1 == film.size() || i + 1 == parts[part + 1].second) {
      const std::string n = parts[part].first;
      std::vector<std::vector<float>> pair; for (size_t k = 0; k < a.size(); ++k) { pair.push_back(a[k]); } for (auto& x : b) pair.push_back(x);
      if (a.size() > 1) save(pair, "out/ink-" + n + ".bmp", a.size());
      a.clear(); b.clear();
    }
  }
  printf("ink still wrong while moving: before %.1f %%, now %.1f %%; at rest: before %.2f %%, now %.2f %%\n", sumA / moves, sumB / moves, restA / rests, restB / rests);
  return !(sumB < sumA && restB < restA);
}
