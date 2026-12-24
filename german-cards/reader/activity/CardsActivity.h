#pragma once

#include <HalStorage.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <memory>
#include <vector>

#include "CardGame.h"
#include "activities/Activity.h"

// The German card game on the reader's screen. loop() only collects touches; the game itself runs in render(), so an
// animation never keeps a touch waiting. It is no reader screen, so nothing here counts as reading time.
class CardsActivity final : public Activity, private cards::Host {
 public:
  static constexpr char GAME_PATH[] = "/Cards/German.cards";

  CardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~CardsActivity() override;

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool keepsColors() const override { return true; }
  void prepareForSleep() override { hurry = true; }
  bool handleHomeGesture() override {
    hurry = true;
    return false;
  }

 private:
  uint8_t* frame() override;
  void show(cards::Show how) override;
  uint32_t ms() override;
  int64_t now() override;
  bool waiting() override;
  void* memory(uint32_t bytes) override;
  bool read(uint32_t at, void* out, uint32_t bytes) override;
  uint32_t logBytes() override;
  bool readLog(uint32_t at, void* out, uint32_t bytes) override;
  bool addLog(const void* data, uint32_t bytes) override;

  void send(cards::Do what, int x = 0, int y = 0);
  void message(const char* text);

  std::unique_ptr<cards::CardGame> game;
  HalFile file, log;
  std::vector<void*> blocks;
  QueueHandle_t events = nullptr;
  std::atomic<bool> hurry{false}, busy{false}, leave{false}, wantsIdle{false};
  bool started = false;
  bool failed = false;
  uint32_t shown = 0;  // a checksum of the last picture: another screen may have been on top
  unsigned long lastTouch = 0, lastTap = 0;
  int tapX = 0, tapY = 0;
};
