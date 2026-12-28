#pragma once

#include "BatteryPage.h"
#include "activities/Activity.h"

// What used the battery since it was last charged. The measuring is done by util/BatteryLog.
class BatteryActivity final : public Activity {
 public:
  BatteryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Battery", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void show(const batterypage::View& next, bool clean = false);
  void refresh();
  void turnPage(int by);

  batterylog::Report report;
  batterypage::View view;
  unsigned long readAt = 0;
  bool cleanFirst = true;
};