#pragma once

#include <HalStorage.h>

#include <string>
#include <string_view>
#include <vector>

#include "RowSink.h"

namespace manga {

bool isPictureName(std::string_view name);
bool isArchiveName(std::string_view name);  // .cbz, .zip

// The pages of one chapter, in reading order: a folder with pictures or a CBZ/ZIP archive.
class PageFiles {
 public:
  bool open(const std::string& path);
  int count() const { return static_cast<int>(pages.size()); }
  // The whole file of a page; empty when it cannot be read.
  Bytes read(int page, size_t& size);

  // A page file nothing sensible is larger than.
  static constexpr size_t MOST_BYTES = 6 * 1024 * 1024;

 private:
  struct Page {
    std::string name;  // folder: the file; archive: only until they are sorted
    uint32_t at = 0;
    uint32_t packed = 0;
    uint32_t size = 0;
    uint16_t method = 0;
  };
  bool openFolder();
  bool openArchive();

  std::string path;
  bool archive = false;
  std::vector<Page> pages;
};

}  // namespace manga
