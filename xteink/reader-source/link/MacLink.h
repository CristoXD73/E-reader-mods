#pragma once

#include <cstdint>

class GfxRenderer;
class MappedInputManager;

// MacLink: lets the owner's Mac run this reader over Wi-Fi (xteink/bin/x4).
//
// The reader listens on TCP 8135. Both sides prove that they know a secret key made on
// the Mac and built into this program; every message after that carries a seal made with a
// key for that one connection, and a running number, so nothing can be forged, changed or
// replayed. Contents are not encrypted beyond the Wi-Fi's own encryption.
//
// Awake: the Wi-Fi is kept up and the link is served from the main loop.
// Asleep: a timer starts the chip every NAP_MINUTES without touching the screen. It joins
// the Wi-Fi, calls out, and sleeps again unless the Mac has something to do.
namespace maclink {

inline constexpr uint16_t PORT = 8135;       // TCP: the link. UDP: "are you there?"
inline constexpr uint16_t MAC_PORT = 8136;   // UDP: the reader calls out here
inline constexpr uint32_t NAP_MINUTES = 30;
inline constexpr uint32_t CABLE_MINUTES = 3;  // on the cable the battery does not matter
inline constexpr uint32_t AWAY_MINUTES = 120;  // after several naps without the Wi-Fi

// First thing in setup(): after an update that keeps crashing, start the previous program.
void guardUpdate();
// True on the first start after an update, so the boot logo can stay hidden.
bool bootedFromUpdate();

// True when the timer started the chip, not a person.
bool isNapWake();

// Serves the Mac during a nap, then goes back to sleep; does not return, except when
// somebody pressed the power button or the Mac asked for a full start (returns true once,
// after a restart, so setup() treats the start as a power-button wake).
void nap();
// The same start by the timer, before anything slow: sends the signal for iPhones and sleeps again, unless a nap is due.
void beaconWake();
bool wokenFromNap();

// Arms the timer for the next nap. Call right before deep sleep.
void armNapTimer();

// Before the memory card stops for a sleep: the page of a manga that is on its way ends first.
void settleDownloads();
// The memory card did not start: the link still answers, without files.
void setCardMissing(bool missing);

// Every pass of the main loop.
void tick(GfxRenderer& renderer, MappedInputManager& input);

// True while the Mac is doing something, or shortly after: no auto-sleep, no slow clock.
bool busy();

// Woken by a call and the caller is still here: the Bluetooth page turner leaves the radio to the Wi-Fi.
bool wifiFirst();

// Somebody touched the screen or pressed a key (not the Mac).
void personHere();

// Gives up a file that is on its way. Call before the memory card stops or goes to somebody else.
const char* build();  // the number of this program
void letGoOfCard();

// What is arriving, for the screen that shows it (activities/transfer).
struct Arrival {
  enum class Stage : uint8_t { Receiving, Ready, Installing, Restarting, Done, Failed };
  Stage stage;
  int percent;
  bool update;  // a new version of the program, not a file
  bool over;    // time to go back to the page underneath
  char name[96];
};
Arrival arrival();
void hideArrival();    // the person wants to read on; the file keeps coming
void arrivalClosed();  // the screen is gone

// The Mac asked the reader to go to sleep. Reading it clears it.
bool sleepRequested();

// An update that comes by the cable: "<bytes> <sha256>" starts it, cableStep() takes the next pieces every pass of the main
// loop and is true as long as the cable carries the file and not commands.
void cableUpdate(const char* what);
bool cableStep();

// Pair iPhone: while the pairing screen is open, an iPhone app can ask for the link key.
// The key goes out only after Allow is pressed on the reader, locked to that one exchange.
struct PairView {
  uint8_t stage;  // 0 closed, 1 no Wi-Fi, 2 waiting for the iPhone, 3 check the number, 4 paired, 5 failed
  uint32_t serial;
  char address[16];
  char code[5];
};
void beginPairing();
void endPairing();
void allowPairing();
void denyPairing();
PairView pairView();

}  // namespace maclink
