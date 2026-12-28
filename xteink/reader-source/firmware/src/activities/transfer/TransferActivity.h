#pragma once

#include <atomic>

#include "activities/Activity.h"

// In front while something arrives over the link: a new version of the program, or a big file.
// The page underneath stays as it was and comes back by itself.
class TransferActivity final : public Activity {
  // Written by the drawing task, read by the main loop.
  std::atomic<bool> drawn{false};
  std::atomic<int> drawnPercent{-1};
  std::atomic<int> drawnStage{-1};
  unsigned long startedAt = 0, lastPicture = 0;

  void picture(int number) const;
  void words(const char* title, const char* line, const char* name, int percent) const;
  // Upright the scan stands above the words, sideways next to them.
  bool upright() const;
  int scanX() const { return upright() ? 60 : 32; }
  int scanY() const { return upright() ? 104 : 43; }
 public:
  TransferActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Transfer", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }
  bool keepsColors() const override { return true; }
  bool handleHomeGesture() override;
};