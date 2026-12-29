# What counts as a book

The Library, the Bookshelf and the list of recent books show **books only**. One rule decides it for all three:

| Where the file is | Is it a book? |
| --- | --- |
| In `/Books`, `/Downloads` or `/Libby`, at any depth | Yes: EPUB, XTC, TXT and MD |
| In the folder chosen for catalog (OPDS) downloads | Yes, the same |
| Directly on the card, in no folder | EPUB and XTC only |
| In any other folder | No |

Hidden and system folders are never searched. Everything stays reachable in the file browser, and opening such a file
works; it just does not get onto the shelf.

## Why it is a list of places and not a list of exceptions

The Library used to search the whole card and leave out a few known folders. Every app that wrote a `.txt` then put
something into the owner's Library: on 2026-12-29 the shelf offered "Last known location" from Find my as a book. A list
of exceptions has to be right for every app that is ever added. The list of places does not: **a new app needs no entry
anywhere.** It should keep its files in a folder of its own.

## In the code

- `src/util/BookPlaces.cpp`: the folders. The only place to change when a new kind of book gets a folder.
- `library::setBookPlaces()` and `library::isLibraryBookFile()` in `lib/LibraryIndex`: the rule itself.
- `RecentBooksStore`: asks the same function when it is loaded and when a file is opened.
- `/.crosspoint/library.places` on the card notes the rule the index was made by. When it changes, the index is made
  again the next time the Library is opened.
- The shelf is not filled up from the card any more; it shows what the owner opened (`HomeActivity::onEnter`).
- A book that arrives from the iPhone app, the PC or a catalog goes on the shelf at once, behind the one that is being
  read (`RecentBooksStore::addArrived`). The iPhone app sends books to `/Books`, comics to `/Manga` and pictures to
  `/wallpapers`; only the first are books.
- Tests: `test/library_builder/LibraryBuilderTest.cpp`, the ones named `BookPlaces`.
