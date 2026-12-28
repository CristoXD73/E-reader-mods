#include "BatteryActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include "MappedInputManager.h"

using batterypage::View;

void BatteryActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  refresh();
  show(View{}, true);
}

void BatteryActivity::refresh() {
  RenderLock lock;
  report = batterylog::report();
  readAt = millis();
}

void BatteryActivity::show(const View& next, const bool clean) {
  {
    RenderLock lock;
    view = next;
    cleanFirst |= clean;
  }
  requestUpdate(true);
}

void BatteryActivity::turnPage(const int by) {
  if (view.opened >= 0) return;
  const int count = batterypage::pages(report, view.tab);
  View next = view;
  next.page = (view.page + by + count) % count;
  if (next.page != view.page) show(next);
}

void BatteryActivity::loop() {
  using Button = MappedInputManager::Button;
  int x = 0, y = 0;
  const bool tapped = mappedInput.wasScreenTapped(x, y);
  if (mappedInput.wasReleased(Button::Back) || (tapped && batterypage::onBack(x, y))) {
    if (view.opened >= 0) {
      View list = view;
      list.opened = -1;
      return show(list, true);
    }
    if (activityManager.somethingBehind()) return finish();
    return onGoHome();
  }
  const auto swipe = mappedInput.wasSwipe();
  if (mappedInput.wasReleased(Button::PageForward) || swipe == MappedInputManager::SwipeDir::Left) return turnPage(1);
  if (mappedInput.wasReleased(Button::PageBack) || swipe == MappedInputManager::SwipeDir::Right) return turnPage(-1);
  if (tapped && view.opened < 0) {
    if (y >= batterypage::TABS_Y && y < batterypage::TABS_Y + batterypage::TABS_H) {
      const int count = report.past.empty() ? 2 : 3;
      const auto tab = static_cast<View::Tab>(std::min(count - 1, x * count / renderer.getScreenWidth()));
      if (tab != view.tab) show(View{tab, 0, -1});
      return;
    }
    if (y >= batterypage::ROW_Y && y < batterypage::ROW_Y + batterypage::ROWS * batterypage::ROW_H && view.tab != View::Tab::Earlier) {
      const int row = view.page * batterypage::ROWS + (y - batterypage::ROW_Y) / batterypage::ROW_H;
      const auto& rows = view.tab == View::Tab::Apps ? report.users : report.parts;
      if (row < static_cast<int>(rows.size())) show(View{view.tab, view.page, row}, true);
      return;
    }
  }
  // Not while a row is open: the order of the list may change under it.
  if (view.opened < 0 && millis() - readAt > 60000) {
    refresh();
    show(View{view.tab, std::min(view.page, batterypage::pages(report, view.tab) - 1), -1});
  }
}

void BatteryActivity::render(RenderLock&&) {
  batterypage::draw(renderer, report, view);
  renderer.displayBuffer(cleanFirst ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  cleanFirst = false;
}