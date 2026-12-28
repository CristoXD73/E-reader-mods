#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "WordList.h"

// The rules of the game, without screen, card or network.
namespace wordle {

inline constexpr int LETTERS = 5;
inline constexpr int ROWS = 6;

enum class Mark : uint8_t { None, Absent, Elsewhere, Right };

// A letter counts as often as the word has it: the right places first, then from left to right.
inline void judge(const char* guess, const char* word, Mark out[LETTERS]) {
  int left[26] = {};
  for (int i = 0; i < LETTERS; ++i) {
    out[i] = guess[i] == word[i] ? Mark::Right : Mark::Absent;
    if (out[i] != Mark::Right) ++left[word[i] - 'a'];
  }
  for (int i = 0; i < LETTERS; ++i)
    if (out[i] != Mark::Right && left[guess[i] - 'a'] > 0) {
      --left[guess[i] - 'a'];
      out[i] = Mark::Elsewhere;
    }
}

inline bool isWord(const char* text) {
  for (int i = 0; i < LETTERS; ++i)
    if (text[i] < 'a' || text[i] > 'z') return false;
  return text[LETTERS] == '\0';
}

inline bool listed(const char* text) {
  uint32_t wanted = 0;
  for (int i = 0; i < LETTERS; ++i) wanted = wanted * 26 + static_cast<uint32_t>(text[i] - 'a');
  int low = 0, high = list::MARK_COUNT - 1;
  while (low < high) {
    const int middle = (low + high + 1) / 2;
    if (list::MARKS[middle].word <= wanted) low = middle;
    else high = middle - 1;
  }
  uint32_t word = list::MARKS[low].word;
  size_t at = list::MARKS[low].at;
  const size_t end = low + 1 < list::MARK_COUNT ? list::MARKS[low + 1].at : list::BYTES;
  while (word < wanted && at < end) {
    uint32_t step = 0;
    for (int shift = 0;; shift += 7) {
      const uint8_t b = list::STEPS[at++];
      step |= static_cast<uint32_t>(b & 127) << shift;
      if (b < 128) break;
    }
    word += step;
  }
  return word == wanted;
}

// Days counted from 1970-01-01, and back to "2026-12-23".
inline int dayNumber(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = y / 400, yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
inline bool parseDate(const char* text, int& day) {
  int y, m, d;
  if (sscanf(text, "%4d-%2d-%2d", &y, &m, &d) != 3 || y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return false;
  day = dayNumber(y, m, d);
  return true;
}
inline void writeDate(const int day, char out[11]) {
  const int z = day + 719468, era = z / 146097, doe = z - era * 146097;
  const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  const int d = doy - (153 * mp + 2) / 5 + 1, m = mp + (mp < 10 ? 3 : -9), y = yoe + era * 400 + (m <= 2);
  snprintf(out, 11, "%04d-%02d-%02d", y % 10000, m % 100, d % 100);
}

struct Result {
  int day;
  int guesses;  // 0: not found
};
struct Score {
  int played = 0, won = 0, streak = 0, best = 0;
  int by[ROWS] = {};
};
// The results in the order of their days. A day without one ends a streak, as in the original.
inline Score count(const std::vector<Result>& results) {
  Score s;
  int run = 0, last = 0;
  for (const auto& r : results) {
    ++s.played;
    if (r.guesses < 1 || r.guesses > ROWS) {
      run = 0;
    } else {
      ++s.won;
      ++s.by[r.guesses - 1];
      run = run > 0 && r.day == last + 1 ? run + 1 : 1;
    }
    last = r.day;
    if (run > s.best) s.best = run;
  }
  s.streak = run;
  return s;
}

}  // namespace wordle
