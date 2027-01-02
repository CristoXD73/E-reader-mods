#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "components/GreyCovers.h"

// Public Pinterest boards and profiles, by the feed that Pinterest itself offers for each of them: the newest pins, no
// account. Its search and private boards are closed to apps and are left alone. What takes time here belongs on the
// manga worker's task.
namespace pins {

struct Board {
  std::string feed;  // the address of the feed
  std::string name;
};
struct Pin {
  std::string title;
  std::string picture;  // the address of the small one
};

// "name", "@name", "name/board" or an address copied from the website. Empty when it is none of these.
std::string feedOf(std::string typed);
std::string nameOf(const std::string& feed);

std::vector<Board> boards();
bool add(const Board& board);
void drop(const std::string& feed);

std::vector<Pin> parse(const std::string& xml);
// What was there the last time, for when there is no Wi-Fi.
std::vector<Pin> kept(const std::string& feed);
bool load(const std::string& feed, std::vector<Pin>& out, std::string& why);

// stop: nobody waits for it any more, and what does come next should not have to wait for it either.
greycovers::Cover small(const Pin& pin, int width, int height, const std::atomic<bool>& stop);
// Gets the large picture, unless it is there. Empty: it did not come.
std::string large(const Pin& pin);
// Puts the large picture with the owner's own ones, in /wallpapers.
bool save(const Pin& pin);
bool saved(const Pin& pin);

}  // namespace pins
