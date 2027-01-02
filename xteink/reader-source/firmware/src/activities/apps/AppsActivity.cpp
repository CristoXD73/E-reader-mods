#include "AppsActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/battery/BatteryActivity.h"
#include "activities/books/BookSitesActivity.h"
#include "activities/cards/CardsActivity.h"
#include "activities/findmy/FindMyActivity.h"
#include "activities/manga/MangaActivity.h"
#include "activities/pins/PinBoardsActivity.h"
#include "activities/reader/ShowPlanes.h"
#include "activities/sleeppic/SleepPicturesActivity.h"
#include "activities/wordle/WordleActivity.h"
#include "activities/words/WordListActivity.h"
#include "fontIds.h"

namespace {
constexpr char FOLDER[] = "/.crosspoint/apps/";
constexpr char CHOSEN[] = "/.crosspoint/apps/chosen.txt";
constexpr size_t HEAD = 512, PLANE = 48000, FILE_SIZE = HEAD + 3 * PLANE, ZONE = 18;
constexpr int STATUS_ROWS = 40;  // rows at the top that belong to the clock and the battery

int number(const uint8_t* at) { return at[0] | at[1] << 8; }
}  // namespace

int AppsActivity::minuteNow() {
  struct tm now{};
  return halClock.localTime(now) && now.tm_year >= 125 ? now.tm_hour * 60 + now.tm_min : -1;
}

void AppsActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  showApps();
}

void AppsActivity::showApps() {
  choosing = false;
  std::string page = "1";
  if (Storage.exists(CHOSEN)) {
    const String text = Storage.readFile(CHOSEN);
    if (text.length() && text[0] >= '1' && text[0] <= '4') page = std::string(1, text[0]);
  }
  if (!load(page) && page != "1") load("1");
  requestUpdate();
}

bool AppsActivity::load(const std::string& page) {
  RenderLock lock;
  ready = false;
  zones.clear();
  onlyStatus = false;
  if (!picture) picture = HalMemory::allocatePsram(FILE_SIZE);
  if (!shown) shown = HalMemory::allocatePsram(3 * PLANE);
  if (!picture || !shown || display.getBufferSize() != PLANE) return false;
  const unsigned long from = millis();
  HalFile file;
  if (!Storage.openFileForRead("APPS", FOLDER + page + ".page", file)) return false;
  const bool whole = file.read(picture.get(), FILE_SIZE) == static_cast<int>(FILE_SIZE);
  file.close();
  const uint8_t* head = picture.get();
  if (!whole || memcmp(head, "X4P1", 4) != 0 || 8 + head[5] * ZONE > HEAD) {
    LOG_ERR("APPS", "%s.page is damaged", page.c_str());
    return false;
  }
  dark = head[4] != 0;
  for (int i = 0; i < head[5]; ++i) {
    const uint8_t* z = head + 8 + i * ZONE;
    const auto* name = reinterpret_cast<const char*>(z);
    zones.push_back({std::string(name, strnlen(name, 10)), number(z + 10), number(z + 12), number(z + 14), number(z + 16)});
  }
  LOG_INF("APPS", "%s.page read in %lu ms", page.c_str(), millis() - from);
  return ready = true;
}

void AppsActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (choosing) return showApps();
    return onGoHome();
  }
  int x, y;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (!ready) return onGoHome();
    for (const auto& z : zones) {
      if (x < z.x || x >= z.x + z.w || y < z.y || y >= z.y + z.h) continue;
      const std::string what = z.name;  // opening something may replace the list
      return open(what);
    }
  }
  if (ready && minuteNow() != minute) {
    onlyStatus = true;
    requestUpdate();
  }
}

void AppsActivity::open(const std::string& what) {
  LOG_INF("APPS", "Open %s", what.c_str());
  if (choosing) {
    if (what.size() == 1 && what[0] >= '1' && what[0] <= '4' && !Storage.writeFile(CHOSEN, String(what.c_str()) + "\n"))
      LOG_ERR("APPS", "Cannot keep the choice");
    return showApps();
  }
  std::unique_ptr<Activity> next;
  if (what == "wordle") next = std::make_unique<WordleActivity>(renderer, mappedInput);
  else if (what == "manga") next = std::make_unique<MangaActivity>(renderer, mappedInput);
  else if (what == "german") next = std::make_unique<CardsActivity>(renderer, mappedInput);
  else if (what == "words") next = std::make_unique<WordListActivity>(renderer, mappedInput);
  else if (what == "findmy") next = std::make_unique<FindMyActivity>(renderer, mappedInput);
  else if (what == "booksites") next = std::make_unique<BookSitesActivity>(renderer, mappedInput);
  else if (what == "battery") next = std::make_unique<BatteryActivity>(renderer, mappedInput);
  else if (what == "sleeppic") next = std::make_unique<SleepPicturesActivity>(renderer, mappedInput);
  else if (what == "pins") next = std::make_unique<PinBoardsActivity>(renderer, mappedInput);
  if (next) return startActivityForResult(std::move(next), [this](const ActivityResult&) { requestUpdate(); });
  if (what == "wallpaper") {
    choosing = load("choose");
    if (!choosing) return showApps();
    requestUpdate();
  } else if (what == "home") {
    onGoHome();
  } else if (what == "send") {
    activityManager.goToFileTransfer();
  } else if (what == "addons") {
    activityManager.goToPlugins();
  } else if (what == "library") {
    activityManager.goToLibrary();
  } else if (what == "files") {
    activityManager.goToFileBrowser();
  } else if (what == "settings") {
    activityManager.goToSettings();
  }
}

// The renderer draws black on white; what it drew then becomes white or black in all three planes.
void AppsActivity::compose() const {
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.clearScreen();
  const int top = 23 - renderer.getLineHeight(UI_10_FONT_ID) / 2;
  if (minute >= 0) {
    char text[12];
    const int hour = minute / 60;
    if (SETTINGS.clockFormat != 0) {
      snprintf(text, sizeof(text), "%d:%02d %s", hour % 12 ? hour % 12 : 12, minute % 60, hour < 12 ? "AM" : "PM");
    } else {
      snprintf(text, sizeof(text), "%02d:%02d", hour, minute % 60);
    }
    renderer.drawText(UI_10_FONT_ID, 26, top, text, true, EpdFontFamily::BOLD);
  }
  const int battery = std::min<int>(100, powerManager.getBatteryPercentage());
  char percent[8];
  snprintf(percent, sizeof(percent), "%d%%", battery);
  int x = 454 - renderer.getTextWidth(UI_10_FONT_ID, percent, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, x, top, percent, true, EpdFontFamily::BOLD);
  x -= 35;
  renderer.drawRoundedRect(x, 16, 24, 13, 2, 3, true);
  renderer.fillRect(x + 25, 20, 2, 5);
  renderer.fillRect(x + 4, 20, std::max(1, 16 * battery / 100), 5);
  if (WiFi.getMode() != WIFI_MODE_NULL && WiFi.status() == WL_CONNECTED) {
    constexpr uint16_t WIFI[] = {0x07E0, 0x1FF8, 0x7C3E, 0xF00F, 0x47E2, 0x1FF8, 0x1C38, 0x0000, 0x0180, 0x03C0, 0x0180};
    for (int row = 0; row < 11; ++row)
      for (int i = 0; i < 16; ++i)
        if (WIFI[row] >> (15 - i) & 1) renderer.drawPixel(x - 24 + i, 17 + row);
  }
  const uint8_t* frame = renderer.getFrameBuffer();
  const uint8_t* from = picture.get() + HEAD;
  uint8_t* to = shown.get();
  for (size_t i = 0; i < PLANE; ++i) {
    const uint8_t ink = static_cast<uint8_t>(~frame[i]);
    to[i] = dark ? from[i] | ink : from[i] & ~ink;
    to[i + PLANE] = from[i + PLANE] & ~ink;
    to[i + 2 * PLANE] = from[i + 2 * PLANE] & ~ink;
  }
}

void AppsActivity::render(RenderLock&&) {
  if (!ready) {
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 370, "The apps page is not on the card", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, 410, "Tap to go back");
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  minute = minuteNow();
  compose();
  if (onlyStatus.exchange(false)) {
    memcpy(renderer.getFrameBuffer(), shown.get(), PLANE);
    renderer.displayWindow(0, 0, renderer.getScreenWidth(), STATUS_ROWS);
    return;
  }
  const unsigned long from = millis();
  const uint8_t* p = shown.get();
  uint8_t* frame = renderer.getFrameBuffer();
  // One refresh for the whole picture. Black and white first and the greys on top took two.
  if (!renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Direct).supported() ||
      !renderer.displayGrayscaleBase(HalDisplay::GrayscaleMode::Direct)) {
    int untilFull = 1;
    showPlanes(renderer, p, PLANE, untilFull);
    return;
  }
  for (size_t i = 0; i < PLANE; ++i) frame[i] = p[i] | p[i + PLANE];
  renderer.copyGrayscaleLsbBuffers();
  for (size_t i = 0; i < PLANE; ++i) frame[i] = (p[i] | p[i + PLANE]) ^ p[i + 2 * PLANE];
  renderer.copyGrayscaleMsbBuffers();
  renderer.displayGrayBuffer();
  memcpy(frame, p, PLANE);
  renderer.cleanupGrayscaleWithFrameBuffer();
  LOG_INF("APPS", "Picture shown in %lu ms", millis() - from);
}