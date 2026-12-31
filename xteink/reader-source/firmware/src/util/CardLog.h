#pragma once
#include <cstdint>

// What the reader did, on the card: /.crosspoint/logs/log.txt, and the older ones log-1.txt (newest) to log-19.txt.
namespace cardlog {
void cardReady(const char* build);
void zoneReady();  // the time zone is set
void tick(const char* screen);
void save();  // now: before sleep
// A page turn, and who asked for it.
void turned(const char* who, bool forward);
// A press of the clicker. False: it presses by itself and is not listened to.
bool clicker(const char* what);
bool takePaused();  // once, when it was paused
}  // namespace cardlog
