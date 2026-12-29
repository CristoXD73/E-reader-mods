#include "BookAuthors.h"

#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <algorithm>
#include <vector>

namespace bookauthors {
namespace {

constexpr char FILE_PATH[] = "/.crosspoint/authors.json";
constexpr size_t MOST = 100;

struct Entry {
  std::string path, was, right;
};
std::vector<Entry> entries;
bool loaded = false;

void load() {
  if (loaded) return;
  loaded = true;
  JsonDocument doc;
  if (!PersistableStoreBase::readDocFromFile(FILE_PATH, doc)) return;
  for (const JsonObjectConst book : doc["books"].as<JsonArrayConst>())
    entries.push_back({book["path"] | "", book["was"] | "", book["right"] | ""});
}

// The name in the file, or the right one that already stands in its place on the shelf.
const Entry* find(const std::string& path, const std::string& author) {
  load();
  const auto entry = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) {
    return e.path == path && (e.was == author || (!e.right.empty() && e.right == author));
  });
  return entry == entries.end() ? nullptr : &*entry;
}

}  // namespace

bool checked(const std::string& path, const std::string& author) { return find(path, author) != nullptr; }

void remember(const std::string& path, const std::string& author, const std::string& right) {
  load();
  entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.path == path; }), entries.end());
  entries.push_back({path, author, right});
  if (entries.size() > MOST) entries.erase(entries.begin());
  JsonDocument doc;
  const JsonArray list = doc["books"].to<JsonArray>();
  for (const Entry& e : entries) {
    const JsonObject book = list.add<JsonObject>();
    book["path"] = e.path;
    book["was"] = e.was;
    book["right"] = e.right;
  }
  PersistableStoreBase::writeDocToFile(FILE_PATH, doc);
}

void fix(const std::string& path, std::string& author) {
  const Entry* entry = find(path, author);
  if (entry && !entry->right.empty()) author = entry->right;
}

}  // namespace bookauthors
