#pragma once

#include <cstdint>
#include <string>
#include <vector>

// How fast each book is read, and which ones are finished. Everything comes from the log of reading sessions
// (sync/ReadingSessionLog.h), so books that were read before this existed count too.
namespace bookpace {

struct Book {
  std::string path;
  std::string title;
  uint32_t seconds = 0;       // read in all
  uint32_t movedSeconds = 0;  // of these, in sessions that got further in the book
  uint32_t moved = 0;         // how far those got, in hundredths of a percent
  uint16_t at = 0;            // where the last session ended, 0..10000
  int64_t last = 0;           // when it ended
  bool finished() const { return at >= 9950; }
};

// Reads the log again only when it has changed. Newest first.
const std::vector<Book>& books();
const Book* find(const std::string& path);

// Seconds left in the book; 0 when too little of it was read to tell.
uint32_t secondsLeft(const std::string& path, int percent);

// "about 2 h 10 left", and in day "Done Thursday at your pace". Both are empty as long as they are not known.
std::string timeLeft(const std::string& path, int percent, std::string& day);

// "45 min", "2 h 10", "11 h"
std::string spoken(uint32_t seconds);

}  // namespace bookpace
