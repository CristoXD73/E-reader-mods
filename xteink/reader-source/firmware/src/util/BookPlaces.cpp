#include "BookPlaces.h"

#include <HalStorage.h>
#include <LibraryBuilder.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "CrossPointSettings.h"

namespace bookplaces {
namespace {

// A new kind of book gets its folder here. An app does not have to be named anywhere.
constexpr const char* FOLDERS[] = {"books", "downloads", "libby"};
constexpr char RULE_FILE[] = "/.crosspoint/library.places";

}  // namespace

void apply() {
  std::vector<std::string> folders(std::begin(FOLDERS), std::end(FOLDERS));
  // The owner may have catalogs put their books somewhere else.
  std::string own = SETTINGS.opdsDownloadFolder;
  own.erase(0, own.find_first_not_of('/'));
  own.resize(std::min(own.size(), own.find('/')));
  std::transform(own.begin(), own.end(), own.begin(), [](const unsigned char c) { return static_cast<char>(tolower(c)); });
  if (!own.empty() && std::find(folders.begin(), folders.end(), own) == folders.end()) folders.push_back(own);

  std::string rule;
  for (const auto& folder : folders) rule += folder + "\n";
  library::setBookPlaces(std::move(folders));
  if (Storage.exists(RULE_FILE) && rule == Storage.readFile(RULE_FILE).c_str()) return;
  library::markLibraryIndexDirty();
  Storage.writeFile(RULE_FILE, String(rule.c_str()));
}

}  // namespace bookplaces
