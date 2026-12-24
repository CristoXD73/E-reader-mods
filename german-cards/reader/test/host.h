// The reader, pretended: a frame in memory, a clock that only moves when something is shown, files on the Mac.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "../src/CardGame.h"
using namespace cards;
struct MacHost : Host {
  uint8_t fb[48000];
  FILE* game = fopen("../German.cards", "rb");
  std::vector<uint8_t> log;
  std::vector<std::unique_ptr<uint8_t[]>> mem;
  size_t used = 0;
  uint32_t t = 5000, frameCost = 150;
  int64_t clock = 0;
  bool touch = false, failLog = false;
  int frames = 0, settles = 0, cleans = 0;
  std::vector<std::vector<uint8_t>>* film = nullptr;
  std::vector<Show>* kinds = nullptr;
  uint8_t* frame() override { return fb; }
  void show(Show how) override {
    ++(how == Show::Frame ? frames : how == Show::Settle ? settles : cleans);
    const uint32_t cost = how == Show::Frame ? frameCost : how == Show::Settle ? 420 : 1700;
    t += cost;
    if (clock) clock += cost;
    if (film) film->emplace_back(fb, fb + sizeof(fb));
    if (kinds) kinds->push_back(how);
  }
  uint32_t ms() override { return t; }
  int64_t now() override { return clock; }
  bool waiting() override { return touch; }
  void* memory(uint32_t n) override { used += n; mem.emplace_back(new uint8_t[n]); return mem.back().get(); }
  bool read(uint32_t at, void* out, uint32_t n) override { return game && !fseek(game, at, SEEK_SET) && fread(out, 1, n, game) == n; }
  uint32_t logBytes() override { return log.size(); }
  bool readLog(uint32_t at, void* out, uint32_t n) override { if (at + n > log.size()) return false; memcpy(out, &log[at], n); return true; }
  bool addLog(const void* d, uint32_t n) override { if (failLog) return false; auto p = static_cast<const uint8_t*>(d); log.insert(log.end(), p, p + n); return true; }
  ~MacHost() override { if (game) fclose(game); }
};
// Pictures side by side at half size, as a grey BMP.
inline void sheet(const std::vector<std::vector<uint8_t>>& f, const std::string& name, int cols, int k = 2) {
  const int rows = (f.size() + cols - 1) / cols, w = 480 / k + 8, h = 800 / k + 8, W = (cols * w + 3) & ~3, H = rows * h;
  std::vector<uint8_t> px(W * H, 120);
  for (size_t i = 0; i < f.size(); ++i) for (int y = 0; y < 800 / k; ++y) for (int x = 0; x < 480 / k; ++x) {
    int s = 0;
    for (int b = 0; b < k; ++b) for (int a = 0; a < k; ++a) { const int X = x * k + a, Y = y * k + b; s += f[i][(479 - X) * 100 + (Y >> 3)] >> (7 - (Y & 7)) & 1; }
    px[(i / cols * h + y) * W + i % cols * w + x] = s * 255 / (k * k);
  }
  uint8_t head[54 + 1024] = {'B', 'M'};
  auto u32 = [&](int o, uint32_t v) { memcpy(head + o, &v, 4); };
  u32(2, sizeof(head) + px.size()); u32(10, sizeof(head)); u32(14, 40); u32(18, W); u32(22, -H); u32(26, 1 | 8 << 16); u32(34, px.size());
  for (int i = 0; i < 256; ++i) head[54 + i * 4] = head[55 + i * 4] = head[56 + i * 4] = i;
  FILE* o = fopen(name.c_str(), "wb"); fwrite(head, 1, sizeof(head), o); fwrite(px.data(), 1, px.size(), o); fclose(o);
}
