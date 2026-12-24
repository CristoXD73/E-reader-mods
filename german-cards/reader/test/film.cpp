// Plays one short session and keeps every picture the reader would show.
#include "host.h"
int main() {
  std::vector<std::vector<uint8_t>> film;
  MacHost h; h.film = &film; h.clock = 1798000000000LL;
  CardGame g(h);
  if (!g.begin()) { printf("problem: %s\n", g.problem()); return 1; }
  auto part = [&](const char* name, int cols) { sheet(film, std::string("out/") + name + ".bmp", cols); printf("%s: %zu pictures\n", name, film.size()); film.clear(); };
  part("0-home", 1);
  g.handle({Do::Idle}); part("1-idle", 4);
  g.handle({Do::Tap, 240, 300}); part("2-pack", 6);
  g.handle({Do::Tap, 240, 300}); part("3-turn", 5);
  g.handle({Do::Tap, 300, 740}); part("4-good", 6);
  g.handle({Do::Tap, 500 - 60, 740}); part("5-joker", 3);
  g.handle({Do::Next}); film.clear();
  g.handle({Do::Tap, 50, 740}); part("6-again", 6);
  g.handle({Do::Tap, 90, 30}); part("7-undo", 5);
  for (int i = 0; g.where() != CardGame::Scene::Receipt && i < 400; ++i) { film.clear(); g.handle({Do::Next}); if (g.cards().day(h.now()).best == 11 && h.failLog == false) { part("8-rocket", 6); h.failLog = true; } }
  part("9-done", 5);
  printf("memory %zu KB\n", h.used / 1024);
}
