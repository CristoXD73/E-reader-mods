#pragma once

#include "util/BatteryLog.h"

class GfxRenderer;

// Draws the Battery page; knows nothing of the reader around it, so it can be looked at on the PC (try_battery_look.cpp).
namespace batterypage {

struct View {
  enum class Tab : uint8_t { Apps, Hardware, Earlier };
  Tab tab = Tab::Apps;
  int page = 0;
  int opened = -1;  // place in the list of the tab; -1: the list
};
inline constexpr int ROWS = 5, ROW_Y = 446, ROW_H = 64, TABS_Y = 392, TABS_H = 46;

int pages(const batterylog::Report& report, View::Tab tab);
bool onBack(int x, int y);
void draw(const GfxRenderer& renderer, const batterylog::Report& report, const View& view);

}  // namespace batterypage