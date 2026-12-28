#pragma once

#include <string>

// Saved reading percentage, or -1 when unavailable. Never builds reading caches.
int loadBookProgress(const std::string& path);

// Same result as loadBookProgress(), reused from a small static cache while the
// book's progress.bin and metadata cache are unchanged since the last call.
int loadBookProgressCached(const std::string& path);
