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

// True when the timer started the chip, not a person.
bool isNapWake();

// Serves the Mac during a nap, then goes back to sleep; does not return, except when
// somebody pressed the power button or the Mac asked for a full start (returns true once,
// after a restart, so setup() treats the start as a power-button wake).
void nap();
bool wokenFromNap();

// Arms the timer for the next nap. Call right before deep sleep.
void armNapTimer();

// The memory card did not start: the link still answers, without files.
void setCardMissing(bool missing);

// Every pass of the main loop.
void tick(GfxRenderer& renderer, MappedInputManager& input);

// True while the Mac is doing something, or shortly after: no auto-sleep, no slow clock.
bool busy();

// Somebody touched the screen or pressed a key (not the Mac).
void personHere();

// Gives up a file that is on its way. Call before the memory card stops or goes to somebody else.
void letGoOfCard();

// The Mac asked the reader to go to sleep. Reading it clears it.
bool sleepRequested();

}  // namespace maclink
