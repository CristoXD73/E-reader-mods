#pragma once

#include <ctime>
#include <string>

// Sunrise and sunset where the reader is (Whereabouts), else for the city the clock is set to.
namespace suntimes {
struct Sun {
  std::string city;
  int rise = -1;  // minutes after midnight, local; -1 = does not happen that day
  int set = -1;
};
// False when the time zone has no city here, or the clock is not known.
bool today(Sun& out);
}  // namespace suntimes
