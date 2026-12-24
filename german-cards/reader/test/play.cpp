// Months of wild tapping: nothing may crash, leave the frame, lose an answer or get stuck.
#include <random>
#include "host.h"
static int bad = 0;
#define CHECK(c, ...) do { if (!(c)) { ++bad; printf("WRONG: " __VA_ARGS__); printf("\n"); } } while (0)
static bool same(const Deck& a, const Deck& b, int64_t t) {
  for (int n = 1; n <= a.words(); ++n) if (a.card(n).due != b.card(n).due || a.card(n).stage != b.card(n).stage || a.card(n).s != b.card(n).s) return false;
  const Day x = a.day(t), y = b.day(t);
  return x.points == y.points && x.done == y.done && x.fresh == y.fresh && x.extra == y.extra && x.best == y.best && a.daysInARow(t) == b.daysInARow(t);
}
int main() {
  std::mt19937 rnd(3);
  { MacHost h; h.clock = 1798000000000LL; fclose(h.game); h.game = nullptr; CardGame g(h); CHECK(!g.begin() && *g.problem(), "no message without the file"); }
  std::vector<uint8_t> log; int64_t clock = 1798000000000LL; int answers = 0, receipts = 0, seen = 0; uint32_t slowest = 0;
  for (int day = 0; day < 25; ++day) {
    MacHost h; h.clock = clock; h.log = log; h.frameCost = 60 + rnd() % 400;
    CardGame g(h);
    CHECK(g.begin(), "does not start: %s", g.problem());
    bool in = true;
    for (int i = 0; i < 260 && in; ++i) {
      Event e; const int k = rnd() % 12;
      e.what = k < 5 ? Do::Tap : k < 9 ? Do::Next : k == 9 ? Do::Previous : k == 10 ? Do::Idle : rnd() % 9 ? Do::Up : Do::Back;
      e.x = rnd() % 480; e.y = rnd() % 800;
      h.touch = rnd() % 3 == 0;
      const uint32_t t = h.t; const size_t was = h.log.size(); const auto scene = g.where();
      in = g.handle(e);
      const uint32_t took = h.t - t; if (!h.touch) slowest = std::max(slowest, took * 300 / std::max(300u, h.frameCost));
      h.clock += rnd() % 20000; h.t += rnd() % 5000;
      CHECK(took < 25 * h.frameCost + 2200, "%u ms for one touch at %u a picture", took, h.frameCost);
      CHECK(!h.touch || took < 420 * 3 + h.frameCost * 14 + 1700, "a waiting touch did not hurry it (%u)", took);
      answers += h.log.size() > was; receipts += scene != CardGame::Scene::Receipt && g.where() == CardGame::Scene::Receipt;
      seen = std::max(seen, g.cardNow());
    }
    MacHost h2; h2.clock = h.clock; h2.log = h.log; if (day % 3 == 0) h2.log.insert(h2.log.end(), 7, 0x55);   // switched off while writing
    CardGame again(h2); CHECK(again.begin(), "does not start again"); CHECK(same(g.cards(), again.cards(), h.clock), "progress differs after a restart, day %d", day);
    log = h.log; clock = h.clock + 86400000LL * (rnd() % 2 + 1);
  }
  { MacHost h; h.log = log; CardGame g(h); CHECK(g.begin(), "no clock"); g.handle({Do::Next}); g.handle({Do::Next}); g.handle({Do::Next}); CHECK(h.log.size() == log.size() + 16, "no clock: answer not written"); }
  { MacHost h; h.clock = clock; h.log = log; h.log[5 * 16 + 9] ^= 1; CardGame g(h); CHECK(g.begin(), "a damaged line stops the game"); }
  printf("longest touch %u ms at the real screen's 300 ms a picture\n", slowest);
  printf("%d answers in 25 days, %d receipts, up to word %d; %s\n", answers, receipts, seen, bad ? "PROBLEMS" : "no problems");
  return bad != 0;
}
