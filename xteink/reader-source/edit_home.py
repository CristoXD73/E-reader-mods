
from pathlib import Path
p = Path("/root/x4-opt/firmware/src/components/CoverGridHomeUi.cpp")
s = p.read_text()
old = """void CoverGridHomeUi::refreshCoverPaths() {
  coverCache.invalidate();
  for (size_t i = 0; i < books->size() && i < MAX_BOOKS; ++i) refreshCoverPath(i);
  coverPaths[BAR_COVER] = barThumbHeight > 0 && !books->empty()
                              ? UITheme::getCoverThumbPath(books->front().coverBmpPath, barThumbHeight)
                              : std::string();
}

void CoverGridHomeUi::refreshCoverPath(size_t index) {
  if (index >= books->size() || index >= coverPaths.size()) return;
  coverCache.invalidate(index);
  coverPaths[index] =
      thumbHeight > 0 ? UITheme::getCoverThumbPath((*books)[index].coverBmpPath, thumbHeight) : std::string();
}
"""
new = """void CoverGridHomeUi::refreshCoverPaths() {
  // Do not drop every snapshot here. HomeCoverCache::paint() redraws a slot only
  // when its path, file size, rectangle, orientation or night mode changed, so
  // unchanged covers stay cached across redraws and across visits to Home.
  for (size_t i = 0; i < books->size() && i < MAX_BOOKS; ++i) refreshCoverPath(i);
  coverPaths[BAR_COVER] = barThumbHeight > 0 && !books->empty()
                              ? UITheme::getCoverThumbPath(books->front().coverBmpPath, barThumbHeight)
                              : std::string();
}

void CoverGridHomeUi::refreshCoverPath(size_t index) {
  if (index >= books->size() || index >= coverPaths.size()) return;
  coverPaths[index] =
      thumbHeight > 0 ? UITheme::getCoverThumbPath((*books)[index].coverBmpPath, thumbHeight) : std::string();
}
"""
if old not in s:
    raise SystemExit("pattern not found")
p.write_text(s.replace(old, new, 1))
print("updated")
