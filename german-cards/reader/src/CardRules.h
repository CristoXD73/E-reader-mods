#pragma once

#include <cstdint>
#include <vector>

// The rules of the German card game: when a word comes back (FSRS), points, and which card is next.
// The same rules as the desk app (app/js/srs.js, score.js, deck.js); tests/rules compares the two.
// Nothing in here touches the screen, the card or the clock.
namespace cards {

constexpr int AGAIN = 1, HARD = 2, GOOD = 3, EASY = 4;
constexpr int PER_DAY = 15, ROW_FULL = 10;

enum class Stage : uint8_t { New, Learn, Review, Relearn };

struct Card {
  double s = 0;  // stability in days
  double d = 0;  // difficulty 1-10
  int64_t at = 0;   // last answer, ms since 1970
  int64_t due = 0;
  Stage stage = Stage::New;
};

struct Day {
  int32_t day = 0;  // days since 1970, local
  int fresh = 0, done = 0, right = 0, extra = 0, points = 0, best = 0;
};

struct Counts {
  int learning = 0, review = 0, fresh = 0, unseen = 0, left = 0;
};

struct Award {
  int points = 0, row = 0;
  int article = 0;   // which article's joker pays: 1 der, 2 die, 3 das, 0 none
  bool fresh = false;
  int tenths = 10;   // the multiplier times ten
};

int32_t dayNumber(int64_t now);             // the local day
int64_t inDays(int64_t now, double days);   // the start of a local day that many days ahead
Card answer(const Card& card, int rating, int64_t now);
void waitText(const Card& card, int64_t now, char* out, int size);  // "5 min", "3 days"
int multiplier(int row);                    // times ten
Award award(int rating, bool fresh, int row, char gender);

class Deck {
 public:
  void setWords(const char* genders, int count);
  int words() const { return static_cast<int>(cardList.size()); }
  const Card& card(int n) const { return cardList[n - 1]; }
  char gender(int n) const { return gender_[n - 1]; }

  Award record(int n, int rating, int row, int64_t now);
  bool undo(int& n, int& row);              // takes the last answer back; false when there is none left
  int undoable() const { return static_cast<int>(past.size()); }
  void forgetPast() { past.clear(); }
  void addMore(int64_t now, int n = 10);

  Day day(int64_t now) const;
  Counts counts(int64_t now) const;
  int daysInARow(int64_t now) const;
  int pick(int last, int64_t now) const;    // 0: nothing left

 private:
  struct Past {
    int n = 0, row = 0;
    Card card;
    Day day;
  };
  Day* find(int32_t day);
  Day& open(int64_t now);
  std::vector<Card> cardList;
  std::vector<char> gender_;
  std::vector<Day> days;  // oldest first
  std::vector<Past> past;
};

}  // namespace cards
