#pragma once

#include <atomic>
#include <cstdint>

#include "activities/Activity.h"

// Settings > Network > Pair iPhone.
// Shows the reader's address and opens a pairing window. When an iPhone asks to pair,
// both screens show the same 4-digit number. Allow sends the link key to that iPhone,
// locked to this exchange. The key itself is never shown.
class PairPhoneActivity final : public Activity {
 public:
  explicit PairPhoneActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("PairPhone", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  uint32_t seenSerial = 0;
  int seenStage = -1;
  // The offer whose number is on the screen now. Only that one can be allowed.
  std::atomic<uint32_t> drawnOffer{0};
};
