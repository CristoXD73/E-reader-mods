#pragma once

#include <array>
#include <cstdint>

// How long books were read on each day, for the home page. Kept on the card for two weeks.
namespace readingdays {
// Every turn of the main loop: whether a book is open and somebody is reading it, and which page is shown (0: not known).
// One page counts for three minutes at most, also when it is opened again on the same day.
void tick(bool reading, uint32_t page);
// Puts what is not on the card yet there: before sleep.
void save();
// Seconds from Monday to Sunday of the week the given local time is in; false without a clock.
bool thisWeek(std::array<uint32_t, 7>& seconds);
}  // namespace readingdays
