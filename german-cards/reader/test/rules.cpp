// Prints a long random game; rules.mjs plays the same one with the desk app's rules and compares.
#include <cstdio>
#include <random>
#include "../src/CardRules.h"
using namespace cards;
int main() {
  std::mt19937 rnd(7);
  std::vector<char> g(120);
  for (auto& c : g) c = "mfnp\0"[rnd() % 5];
  Deck d; d.setWords(g.data(), g.size());
  int64_t t = 1798000000000LL; int last = 0, row = 0;
  printf("{\"genders\":["); for (size_t i = 0; i < g.size(); ++i) printf("%s%d", i ? "," : "", g[i]); printf("],\"steps\":[");
  for (int i = 0; i < 6000; ++i) {
    t += rnd() % 40 == 0 ? (rnd() % 9 + 1) * 33333333LL : rnd() % 90000 + 1000;
    if (rnd() % 60 == 0) d.addMore(t);
    const Counts c = d.counts(t); const int n = d.pick(last, t);
    int r = rnd() % 10; r = r < 2 ? 1 : r < 4 ? 2 : r < 8 ? 3 : 4;
    const int dir = d.daysInARow(t), extra = d.day(t).extra;
    printf("%s[%lld,%d,%d,%d,%d,%d,%d,%d,%d,%d", i ? ",\n" : "\n", (long long)t, extra, n, r, row, c.learning, c.review, c.fresh, dir, (int)d.undoable() > 0);
    if (!n) { printf("]"); t += 30000000; continue; }
    char w[16]; const Award a = d.record(n, r, row, t); waitText(d.card(n), t, w, sizeof w);
    bool back = rnd() % 15 == 0; const Day day = d.day(t);
    printf(",%d,%d,%.9g,%.9g,%lld,%d,\"%s\",%d,%d,%d,%d,%d]", a.points, a.row, d.card(n).s, d.card(n).d, (long long)d.card(n).due, (int)d.card(n).stage, w, day.fresh, day.done, day.right, day.best, back);
    if (back) { int m, q; d.undo(m, q); row = q; last = 0; } else { row = a.row; last = n; }
  }
  printf("]}\n");
}
