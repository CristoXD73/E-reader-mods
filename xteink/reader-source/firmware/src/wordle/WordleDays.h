#pragma once

#include <string>

// The word of the day of the New York Times' Wordle, the one that everybody gets. It is asked for over Wi-Fi together
// with those of the coming week, and kept on the card, so that the game also works without a network.
namespace wordle {

struct Day {
  int day = 0;     // days since 1970
  int number = 0;  // as the newspaper counts them
  std::string word;
};

// All of these belong to the main loop.
bool today(int& day);  // by the reader's own clock; false while that is not set
bool wordOf(int day, Day& out);

// Every pass of the main loop while the Wi-Fi is up. Asks in the background, now and then.
void tick();
bool asking();
// Somebody waits for the word: ask now, and again soon when there is no answer.
void want(bool waiting);
bool wanted();
bool unanswered();  // the last try brought nothing

}  // namespace wordle
