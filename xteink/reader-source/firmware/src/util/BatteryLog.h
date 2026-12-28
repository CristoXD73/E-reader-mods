#pragma once

#include <cstdint>
#include <string>
#include <vector>

// What the battery was used for. The fuel gauge tells how much is gone, in steps of 1/256 %; every drop is shared out
// among everything that ran since the drop before, by how much current each of them needs (the table in the .cpp).
// So the sums are measured and the shares are estimates, and they get better the longer something runs by itself.
// Kept in the memory that lasts through sleep, and on the card in /.crosspoint/battery/: state.bin, past.bin and
// log.csv with the plain facts for the PC.
namespace batterylog {

// The order is that of the pictures in activities/battery/BatteryArt.h. New ones go before Count, and need VERSION + 1.
enum class User : uint8_t {
  Books, Manga, Wordle, German, Words, FindMy, Signal, Send, Addons, Web, Library, Home, Files, Settings, Battery, Update, PcLink, Asleep, Other, Count
};
enum class Part : uint8_t { Screen, Light, Wifi, Bluetooth, Processor, Sleep, Count };
inline constexpr int USERS = static_cast<int>(User::Count), PARTS = static_cast<int>(Part::Count);

const char* name(User user);
const char* name(Part part);
bool isExtra(User user);  // not what a reader for books does anyway

// Every start, before anything slow: the time asleep is over.
void begin();
// The card can be read: after a power cut the figures come from there.
void cardReady();

struct Now {
  const char* screen;    // Activity name
  uint32_t idleMs;       // since somebody touched it
  uint8_t light;         // 0-100
  bool fast;             // full clock
  bool wifi, wifiBusy;   // on; really sending
  bool remote;           // Bluetooth page turner
  bool charging, panelBusy, linkBusy, mangaLoading;
};
// Every pass of the main loop.
void tick(const Now& now);
// True every few seconds: call readLevel() when nobody else asks the gauge.
bool levelDue();
void readLevel(bool charging);

// A start without a person, by the timer: who it was for, and how long the radios were on.
void background(User user, bool charging, uint32_t bluetoothMs, uint32_t wifiMs);
// Right before deep sleep.
void asleep();
void save();

struct Row {
  int what;       // User or Part
  float used;     // % of the battery
  uint32_t seconds;
  uint32_t times;
  std::vector<std::pair<int, float>> shares;  // the other kind, most first
};
struct Past {
  uint32_t from = 0, to = 0;         // UTC
  float used = 0, extra = 0;         // % of the battery
  uint32_t bookSeconds = 0, awakeSeconds = 0;
};
struct Report {
  float level = 0;
  bool charging = false, fromCharge = false;
  uint32_t since = 0;  // UTC; 0: no clock yet
  float hours = 0, used = 0, extra = 0;
  float daysLeft = 0, daysLeftPlain = 0;  // 0: not known yet; plain: without the extras
  float bookPerHour = 0;                  // % an hour while reading; 0: not known yet
  std::vector<Row> users, parts;          // most first
  struct Hour {
    float level;
    bool awake;
  };
  std::vector<Hour> chart;  // oldest first
  std::vector<Past> past;   // newest first
};
Report report();

}  // namespace batterylog