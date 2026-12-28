#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct VocabularyContext {
  std::string title;
  std::string author;
  std::string series;
  std::optional<float> seriesIndex;
  std::string chapter;
  uint16_t page = 0;
  uint16_t spine = 0;
  uint32_t startOffset = UINT32_MAX;
};

// One collected word: where its latest record starts, and a hash of the word itself.
struct VocabularyWord {
  uint32_t offset = 0;
  uint32_t hash = 0;
};

struct VocabularyEntry {
  std::string headword;
  std::string definition;
  std::string title;
};

class VocabularyStore {
 public:
  static constexpr const char* FILE_PATH = "/vocabulary.jsonl";

  // A failed export must never prevent a successful dictionary lookup.
  static bool append(const VocabularyContext& context, const std::string& word, const std::string& headword,
                     const std::string& definition, bool htmlDefinition);

  static constexpr size_t MAX_LISTED = 1000;
  // Every collected word once, the latest first; the file keeps more than MAX_LISTED.
  static bool list(std::vector<VocabularyWord>& out);
  static bool read(uint32_t offset, VocabularyEntry& entry);
  // Takes a word off the list, with all its records.
  static bool remove(uint32_t hash);
};
