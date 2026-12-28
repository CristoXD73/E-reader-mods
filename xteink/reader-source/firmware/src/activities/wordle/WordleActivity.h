#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "wordle/WordleRules.h"

// The daily Wordle: six tries, a keyboard, and what the tries came to. On paper black stands for the right place, grey for
// a letter that belongs elsewhere, white for one that is not in the word.
class WordleActivity final : public Activity {
 public:
  WordleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Wordle", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool keepsColors() const override { return true; }

 private:
  enum class Phase : uint8_t { NoClock, NoWord, Playing, Won, Lost };
  struct Board {
    Phase phase = Phase::NoWord;
    int day = 0;
    int number = 0;
    char word[wordle::LETTERS + 1] = {};
    char tries[wordle::ROWS][wordle::LETTERS + 1] = {};
    int used = 0;
    char entry[wordle::LETTERS + 1] = {};
    int typed = 0;
    std::string note;
    wordle::Score score;
  };
  struct Box {
    int x, y, w, h;
  };

  // Main loop
  void openToday();
  void lookForWord();
  void press(char key);
  void enter();
  void finishGame(bool won);
  void saveGame() const;
  void leave();
  void change(const Board& next);

  // Render task
  void drawTiles(const Board& b) const;
  void drawTile(const Box& box, char letter, wordle::Mark mark, bool active) const;
  void drawKeys(const Board& b) const;
  void drawScore(const Board& b) const;
  void drawColours() const;
  void centered(int font, const Box& box, const char* text, bool black, bool bold) const;
  // In the largest of the small fonts that leaves the given space free on both sides.
  void fitted(const Box& box, int space, const char* text, bool bold) const;
  Box tileBox(int row, int column) const;
  Box keyBox(int index) const;
  int bodyTop() const;

  // Changed by the main loop only. The render lock would keep it from seeing touches while the panel is busy.
  Board board;
  std::mutex guard;
  std::vector<wordle::Result> results;
  std::string doubted;  // a word that is not in the list; pressing Enter once more takes it all the same
  std::atomic<bool> online{false};
  unsigned long lookedAt = 0;
};
