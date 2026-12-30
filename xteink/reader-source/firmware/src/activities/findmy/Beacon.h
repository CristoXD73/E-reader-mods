#pragma once

#include <cstdint>

// The signal that iPhones nearby pass on (Apple's offline finding, as OpenHaystack uses it). Sent for a moment at a time
// while the reader sleeps. The reader only has the public half of the key; where it was seen can only be read with the
// private half, which stays on the owner's PC.
namespace findbeacon {

inline constexpr char KEY_PATH[] = "/.crosspoint/findmy.key";  // 28 bytes
inline constexpr uint32_t EVERY_S = 120;                       // seconds of sleep between two signals
inline constexpr uint32_t FOR_MS = 2000;

void loadKey();     // from the card into the memory that lasts through sleep; no file: no signal
bool ready();
uint32_t sent();    // signals since the reader was last off
// Blocks. False if the radio did not start. `stop` is asked all the time and ends it early. Listens for the PC meanwhile.
bool send(uint32_t ms, bool (*stop)());
// Only listens. Both end early when the PC calls.
bool listen(uint32_t ms, bool (*stop)());

// The doorbell: the PC (doorbell.py) sends "X4" and 8 bytes made with the key of the link. Any of these is a call.
inline constexpr int CALLS = 3;
void expectCall(const uint8_t (&calls)[CALLS][8]);
bool rung();
// An iPhone can only send the name of a service: 16 bytes made with the same key. One kind asks for the Wi-Fi like the
// PC does, the other for the whole reader.
void expectPhone(const uint8_t (&link)[CALLS][16], const uint8_t (&wake)[CALLS][16]);
bool wanted();

}  // namespace findbeacon