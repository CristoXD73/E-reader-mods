#pragma once

#include <GreyPress.h>

#include <string>

#include "activities/Activity.h"
#include "manga/Library.h"

// One book of the library: its cover, what it is about and whether it is free.
class LibraryBookActivity final : public Activity {
 public:
  LibraryBookActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, manga::library::Book book, std::string coverFile)
      : Activity("LibraryBook", renderer, mappedInput), book(std::move(book)), coverFile(std::move(coverFile)) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  manga::library::Book book;
  std::string coverFile;
  manga::Picture cover;
};
