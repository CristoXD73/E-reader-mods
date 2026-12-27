# Xteink X4 Pro firmware optimizations

Test copy only. The changes below are in `/root/x4-opt/firmware` (WSL), copied from `/root/x4-new/firmware`. The original firmware tree and `new-software/x4pro.bin` were not changed. Nothing was sent to the reader, and no OTA or control command was run.

The firmware is CrossPoint 2.1.0 (`67cd59b`, 2026-12-15) with our own changes, built as `x4pro_ours`. The freeink-sdk submodule is pinned at `f588436`. The custom UC8279 panel driver changes are still in the test copy.

Built image: `new-software-opt/x4pro-opt.bin`. That image is a local build output. Do not publish it.

## Flash and RAM

| | Flash used | Share of 6,553,600 | RAM used | Share of 327,680 |
|---|---:|---:|---:|---:|
| Before (`new-software/x4pro.bin`, all languages) | 6,298,658 B | 96.1% | 117,868 B | 36.0% |
| After (test build, six changes) | 5,879,382 B | 89.7% | 118,908 B | 36.3% |
| Change | −419,276 B | −6.4 points | +1,040 B | +0.3 points |

The image files are 6,304,272 bytes before and 5,884,992 bytes after. The flash saving is almost entirely the language limit. The other five changes add code, and together they cost about 1 KB of RAM. Flash was not measured one change at a time.

## Local commits

Each change is its own commit in the test copy. Nothing was pushed. The commits sit on a local baseline, `c5afb31` ("Custom firmware as it was before the optimizations"), which records the custom tree as it was before this work, so each commit contains only that one change. The earlier custom edits, including the panel driver, stay as they were and are not part of these commits.

| Commit | Change |
|---|---|
| `ac04db1` | SD card read-ahead. The SDK commit inside `freeink-sdk` is `5a98c18`. |
| `82da035` | Memory / heap fragmentation fix |
| `3535ce5` | Prepare the next page early |
| `91b5b8d` | Faster cover thumbnails |
| `79a4001` | Menus limited to English, French, Spanish and German |
| `3fbc59a` | Home screen rereads |

## 1. SD card read-ahead

Source: [Free-Ink/freeink-sdk#246](https://github.com/Free-Ink/freeink-sdk/pull/246), merged 2026-12-27.

Why: SdFat reads a folder one sector at a time, so a path lookup is a run of single-sector card commands. The X4 Pro uses native SDMMC.

What changed: a single-sector read that misses the read-ahead window reads up to eight sectors in one command and serves the following reads from that window. The window uses the existing 4 KiB DMA bounce buffer. A write, a multi-sector read, `begin()` and `end()` drop the window. A failed run is retried as the one sector that was asked for.

Files: `freeink-sdk/libs/hardware/SDCardManager/src/SdmmcBlockDevice.cpp`, `SdmmcBlockDevice.h`, new `SectorReadAhead.h`, and the SDK host tests. The production files applied cleanly. The host stub `test/host/stubs/BoardConfig.h` did not apply, because our stub already differs. `uint8_t busWidth = 1;` and `powerCycleOnMount = false` were added there by hand.

Upstream measurements, not measured on this firmware: on an X4 Pro, a lookup under a long `/.crosspoint` folder went from 17 ms to 9 ms (42 card commands to 7), and a book's first-open indexing read went from 988 ms to 646 ms (2,567 read commands to 541). Those figures are from the Witch Reader fork, 2026-11-16, as quoted in the pull request.

## 2. Memory / heap fragmentation fix

Source: [crosspoint-reader/crosspoint-reader#4954](https://github.com/crosspoint-reader/crosspoint-reader/pull/4954), merged.

Why: small allocations made while a book opens stayed in the middle of the largest free internal heap block, so later large allocations could fail even when total free memory looked sufficient.

What changed:

- The status bar prints the book percentage as an integer instead of `%.0f`, because newlib keeps the buffers of a float conversion for the life of the task.
- `HalClock::begin()` reads the clock once at startup, so ESP-IDF's permanent time locks are allocated before the heap fills up.
- `Epub` releases the stylesheet list and TOC paths after indexing.
- `BookFontSystem` and `ClippingStore` swap their buffers away when a book closes, instead of `clear()`, which kept the capacity.

Files: `lib/Epub/Epub.cpp`, `lib/Epub/Epub.h`, `lib/hal/HalClock.cpp`, `src/BookFontSystem.cpp`, `src/ClippingStore.cpp`, `src/components/themes/BaseTheme.cpp`. The patch applied cleanly. `HalClock.cpp` already had our own `storeSystemTime()`; that stayed.

Upstream measurements, not measured on this firmware: largest free internal block on a Metalio E-Ink4-Plus, tracing build, 32,756 bytes to 55,284 bytes, both on Home after closing a book and while reading a newly indexed book. The pull request says this was not measured on ESP32-S3, which is the X4 Pro's chip.

## 3. Prepare the next page early

Source: [crosspoint-reader/crosspoint-reader#4518](https://github.com/crosspoint-reader/crosspoint-reader/pull/4518), merged.

Why: about 600 ms of a page turn is the panel refresh. The next page can be rendered during that time.

What changed: while the text waveform of a page turn drives the panel, the reader renders the page the next turn is most likely to land on. A later turn that lands on that page skips the render. The prerender is used only by the render right after a page turn, and only if the spine, page, font, margins, layout, orientation and buffer size still match. Any other repaint drops it. Pages with images are never prerendered. It only helps when text anti-aliasing is on, because that is the refresh that returns while the waveform is still running.

On this X4 Pro the UC8279 driver returns from the one-pass text refresh while the waveform runs (`grayRefreshInFlight`). The idle hook is implemented only by the EEGO A4 driver, so the prerender runs from the fallback: after `displayGrayBuffer` returns, if `isRefreshPending()` is true. The new `displayGrayBuffer` overload was added beside our animation and `pushEdge` additions in `HalDisplay.h`. Those were kept.

Files: `lib/GfxRenderer/GfxRenderer.cpp`, `GfxRenderer.h`, `lib/hal/HalDisplay.cpp`, `HalDisplay.h`, `src/activities/reader/EpubReaderActivity.cpp`, `EpubReaderActivity.h`, `test/test_page_prerender_invalidation.py`, `test/test_clipping_selection_text.py`, `test/CMakeLists.txt`.

Upstream measurements, not measured on this firmware: X4 Pro with a UC8279 panel, text anti-aliasing on, debug-log builds, 15 December. Prerendered turns 654–674 ms (21 turns, median 656 ms), turns that were not prerendered 707 and 728 ms, about 50–70 ms saved per turn. The prerender itself took 99–150 ms, inside the refresh. One prerendered X4 Pro turn took 1011 ms; the author saw that once in 22 turns.

## 4. Faster cover thumbnails

Source: [crosspoint-reader/crosspoint-reader#4979](https://github.com/crosspoint-reader/crosspoint-reader/pull/4979), still open when checked.

Why: JPEG cover and thumbnail generation always decoded at full resolution and slept on a fixed read counter.

What changed: baseline JPEGs use the coarsest DCT scale (1/8, 1/4, 1/2 or 1/1) whose decoded grid still covers the output size. Progressive JPEGs keep the old 1/8 path. Yields are time-based (250 ms) instead of counter-based. Unsupported subsampling is rejected before decode.

Files: `lib/JpegToBmpConverter/JpegToBmpConverter.cpp` and new `test/jpeg_to_bmp/`. The patch did not apply to `test/CMakeLists.txt`, so `add_subdirectory(jpeg_to_bmp)` was added by hand after `png_to_bmp`.

Upstream measurements, not measured on this firmware: X4 Pro / ESP32-S3, develop `a7821a2` against the pull request. A 1600×2400 JPEG (209 KB) to a 145×218 thumbnail went from 1498 ms to 668 ms. A 498×751 JPEG went from 456 ms to 409–410 ms. Peak heap for the 1600×2400 thumbnail buffer went from 25,600 B to 400 B.

## 5. Menus limited to four languages

Source: our own earlier measurement, not an upstream pull request. CrossPoint already supports `custom_i18n_builtin_langs`.

Why: flash was 96.1% full with every language built in.

What changed: in the test copy only, `platformio.ini` changed from `custom_i18n_builtin_langs = all` to `en,fr,es,de`. English is always included. A saved language that is not built in falls back to English. The original tree still says `all`.

Earlier measurement on this firmware, before this test build: limiting the menus to these four languages saved 424 KB. That was measured separately and was not built in at the time. The combined test build saved 419,276 B of flash, which is consistent with that, minus the code added by the other changes.

## 6. Home screen rereads

Source: our own change, from the earlier speed notes. Not an upstream pull request.

Why: every visit to Home read the progress of every recent book, and `refreshCoverPaths()` cleared the cover snapshots, so covers were decoded again on every return. `HomeActivity` recreates `CoverGridHomeUi` on `onEnter` and resets it on `onExit`, so a cache stored on the object died when leaving Home.

What changed:

- Cover snapshots and their bookkeeping are now static, so they survive leaving Home. `begin()` keeps an existing buffer instead of allocating again.
- `refreshCoverPaths()` and `refreshCoverPath()` no longer invalidate the snapshots.
- `paint()` reuses a snapshot only when the slot rectangle, the thumbnail path, and the thumbnail file size still match. A placeholder is drawn again once its file appears. Orientation and night mode still clear the cache, as before.
- Progress is still shown on the shelf. `loadBookProgressCached()` remembers up to 8 results, keyed by the book path, the bytes and size of `progress.bin`, and the size of `book.bin` (for XTC, the book file size). It recomputes when those change.

Files: `src/components/CoverGridHomeUi.cpp`, `src/components/HomeCoverCache.cpp`, `src/components/HomeCoverCache.h`, `src/util/BookProgress.cpp`, `src/util/BookProgress.h`.

Limits: a thumbnail regenerated with the same path and the same file size, but different pixels, would keep the old snapshot. A `book.bin` rewritten at the same size would keep the old progress. The static cover buffer stays allocated in PSRAM after leaving Home. None of this was timed on the device.

## Test results

| Check | Result |
|---|---|
| Firmware build, `x4pro_ours`, test copy | Succeeded in 9 min 35 s. Output `new-software-opt/x4pro-opt.bin`. |
| SD card host tests, `freeink-sdk/libs/hardware/SDCardManager/test/host/run.sh` | Passed, including the new read-ahead tests. |
| `python3 test/test_page_prerender_invalidation.py` | Passed. |
| `python3 test/test_clipping_selection_text.py` | Passed. |
| JPEG host tests, `test/jpeg_to_bmp` | Not run. They need CMake and GoogleTest, which are not installed in this WSL. |
| PC simulator | Not run. It is a windowed app built inside the existing `/root/x4-sim` tree, and building it there would disturb that tree. |
| Device timing, heap trace, reader install | Not done. Nothing was flashed or sent to the reader. |

The speed figures above are upstream measurements, or the earlier language measurement. They are not measurements of this test build.
