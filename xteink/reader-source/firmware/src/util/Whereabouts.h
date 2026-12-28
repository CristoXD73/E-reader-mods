#pragma once

#include <cstdint>
#include <string>

// Where the reader is, roughly: the town its internet connection belongs to. It sets the clock's zone and
// gives sunrise and sunset their place. Asked over Wi-Fi, remembered on the card.
namespace whereabouts {
struct Place {
  std::string city;
  float lat = 0;
  float lon = 0;
  uint8_t zone = 255;  // index into timezones::table()
};
// The last known place; false when there is none, or another time zone was picked by hand since.
bool here(Place& out);
// The town its owner lives in. An internet address is often registered in the next big city, so whatever is
// found within a day's trip of home counts as home. An empty name forgets it.
bool setHome(const Place& place);
// Call every loop pass while the Wi-Fi is up: asks in the background, once per network and then every six hours.
// True when something on the screen may have changed.
bool tick();
bool asking();  // right now
// The connection is gone; the next one may be somewhere else.
void offline();
}  // namespace whereabouts
