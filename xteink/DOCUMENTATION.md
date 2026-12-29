# How the reader software works

For whoever works on it next. To build it, start with [SOURCE.md](SOURCE.md). Paths below are inside `reader-source/firmware/src/` unless they say otherwise.

## Where things are

| On the reader | Code |
|---|---|
| Desk and Bookshelf | `components/CoverGridHomeUi`, `activities/home/HomeActivity` |
| Finished books | `activities/home/FinishedActivity` |
| Time left in a book | `util/BookPace` |
| Reading time this week | `util/ReadingDays` |
| Right authors | `util/BookAuthors`, `rightAuthor()` in `util/CoverSearch` |
| Covers, and changing them | `activities/home/CoverPickerActivity`, `util/CoverSearch`, `components/GreyCovers` |
| What counts as a book | `util/BookPlaces` |
| List of books on the shelf | `RecentBooksStore` |
| Manga | `manga/`, `activities/manga/` |
| Link to the computer and phone | `reader-source/link/MacLink.cpp` |
| Unpacking what was sent small | `util/Unpacker` |
| Update screen | `activities/transfer/TransferActivity` |
| Battery table | `util/BatteryLog` |

The program on the computer is `bin/x4`. `bin/x4small.py` makes files and updates smaller.

## Files the reader keeps

All of these are in `/.crosspoint` on its memory card.

| File | What is in it |
|---|---|
| `recent.json` | The books on the shelf, up to 10 |
| `reading_sessions.jsonl` | Every reading session: book, start, seconds, and where it began and ended. Time left and Finished come from here |
| `reading_days.bin` | Reading time per day, for "Read this week" |
| `authors.json` | Authors that were looked up, and the right name if the file had a wrong one |
| `epub_…/progress.bin`, `xtc_…/progress.bin` | The page each book is open at |

## Rules it follows

- **One page counts for three minutes at most.** Manga never counts.
- **Time left** needs five minutes of reading and one percent of progress in that book. The day it will be done comes from the last 14 days of reading.
- **A book is finished** when a reading session ends at 99.5 % or later. It then moves from the shelf to Finished. Reading an earlier part of it again brings it back.
- **An author is only changed when it is sure:** the Open Library has a book with exactly this title by one person with the same last name, and none by the name in the file. The book file itself is not changed.
- **A replaced book keeps its page.** If the new copy has different page numbers, the place can be off.

## Sending files

The reader listens on TCP port 8135. Both sides prove that they know the key, and every message carries a seal made with it. Requests are JSON, for example `{"do": "status"}`.

`put` sends a file: `path`, `size` and `sha256` of the whole file. If `status` says `"packed": true`, two more are allowed:

- `packed`: how many bytes really come over. They are the file, packed with raw deflate.
- `patch`: true when they are changes to the program the reader runs now. `image` in `status` says which one that is.

The reader unpacks next to the final place, reads the result back from the card and compares the SHA-256. Only then does it replace the old file. Programs that don't know `packed`, like the iPhone app, work as before.

EPUB and CBZ files are packed already, so they are sent as they are.

## Updates

`x4 update FILE` sends only what changed when it has a copy of the running version, and everything otherwise. It keeps a copy of what it installed in `installed/`, next to the file.

The reader has two places for its program. A new version goes to the one that is not in use, so the old one stays there until the update after it. If a new version keeps crashing, the reader goes back by itself.

## Traps

- **Without `link.key` the reader accepts nobody.** A build without it makes a new key, and then the next version has to go on by cable.
- **A sleeping reader has not loaded its lists.** Anything that changes one while it sleeps has to load it first. Leaving that out once emptied the shelf; see `ensureLoaded()` in `RecentBooksStore`.
- **Memory for something that takes longer than one pass of the main loop** must not come from `InflateStream`, which can borrow the drawing memory. `Unpacker` has its own.
- **Test in the simulator first.** The last step of an update, writing the new program, can only be tried on a real reader.
