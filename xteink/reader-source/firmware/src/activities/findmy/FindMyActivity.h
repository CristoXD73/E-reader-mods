#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"

// Find my: where the reader is, by its internet address and by the Wi-Fi heard around it.
// The last answer stays on the card, so a reader that is found or read out later still tells it.
class FindMyActivity final : public Activity {
 public:
  FindMyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("FindMy", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool keepsColors() const override { return true; }

  struct Fix {
    std::string place, city, region, country;
    double lat = 0, lon = 0;
    int64_t at = 0;
    int offset = 0;
    bool known() const { return !place.empty() || !city.empty(); }
  };
  struct Search;

 private:
  enum class View : uint8_t { Searching, Main, Names };
  struct Marked {
    std::string name;
    std::vector<std::string> networks;
  };

  void load();
  bool saveLast() const;
  bool savePlaces() const;
  const Marked* recognise() const;
  void find();
  void searchEnded();
  void mark(const char* name);
  void leave();
  void change(View next);

  void header(const char* title) const;
  void centered(int font, int y, const std::string& text, bool bold = false) const;
  void button(int y, const char* label, bool filled) const;
  void pin(int picture, bool whole) const;

  Fix last;
  std::vector<Marked> places;
  std::vector<std::string> around;  // the networks that the last search heard
  std::string problem;
  std::shared_ptr<Search> search;
  View view = View::Main;
  unsigned long startedAt = 0, lastPicture = 0;
  int pictures = 0;
  std::atomic<bool> drawn{false};
};