#pragma once

#include <HalMemory.h>

#include <atomic>
#include <string>
#include <vector>

#include "activities/Activity.h"

// The apps page: a picture in four greys from the card (/.crosspoint/apps/1..4.page) with named places to tap.
// The same screen shows choose.page, where one of the four pictures is picked.
class AppsActivity final : public Activity {
 public:
  AppsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Apps", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool keepsColors() const override { return true; }

 private:
  struct Zone {
    std::string name;
    int x, y, w, h;
  };

  bool load(const std::string& page);
  void showApps();
  void open(const std::string& what);
  void compose() const;  // the picture with the clock, Wi-Fi and battery on it, into `shown`
  static int minuteNow();

  HalMemory::PsramBuffer picture, shown;
  std::vector<Zone> zones;
  bool dark = false, choosing = false, ready = false;
  int minute = -1;
  std::atomic<bool> onlyStatus{false};
};