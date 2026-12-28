#pragma once

#include <cctype>
#include <string_view>

namespace manga {

// "Chapter 2" before "Chapter 10", without looking at capitals.
inline bool naturalLess(const std::string_view a, const std::string_view b) {
  size_t i = 0, j = 0;
  const auto digit = [](const char c) { return c >= '0' && c <= '9'; };
  while (i < a.size() && j < b.size()) {
    if (digit(a[i]) && digit(b[j])) {
      while (i < a.size() && a[i] == '0') ++i;
      while (j < b.size() && b[j] == '0') ++j;
      size_t iEnd = i, jEnd = j;
      while (iEnd < a.size() && digit(a[iEnd])) ++iEnd;
      while (jEnd < b.size() && digit(b[jEnd])) ++jEnd;
      if (iEnd - i != jEnd - j) return iEnd - i < jEnd - j;
      for (; i < iEnd; ++i, ++j)
        if (a[i] != b[j]) return a[i] < b[j];
      continue;
    }
    // A folder's own pages come before those of the folder "name 2".
    const auto rank = [](const char c) { return c == '/' ? 0 : std::tolower(static_cast<unsigned char>(c)); };
    const int x = rank(a[i]), y = rank(b[j]);
    if (x != y) return x < y;
    ++i;
    ++j;
  }
  if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j;
  return a < b;
}

}  // namespace manga
