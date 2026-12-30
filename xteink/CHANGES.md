# What changed

The newest version is on top.

## 2.1.0-ours6, build 1229.2044

- The PC may open the screen that waits for a library book (link command open, what=librarycard).
- PC app: a new .acsm file in Downloads goes to the reader by itself. The app wakes the reader, waits while somebody reads, has it get the book and leads it back home or to sleep. Each file is taken once and stays in Downloads.
- iPhone app: built on a Mac at GitHub, from Windows. See iphone-app/WINDOWS.md.

## PC app, 2026-12-29

- The PC app Send to Xteink is in the repo now, in pc-app/send-to-xteink, with x4wifi.py next to it. The simulator tests are in simulator-tests. Folders in the user's home are written as YOU.
- New page Library card: takes the .acsm file from Libby and has the reader get the book.
- My card on that page: number and PIN, typed in by the user, encrypted by Windows, kept in box/card.bin, given out only on this PC. The box folder never goes into the repo.

## 2.1.0-ours6, build 1229.1949

- Library card opens the public catalogue of a library that lends with Libby, on the reader itself: lists and search as covers, and a page for each book with what it is about and whether it is free. No sign-in. The library's address is in /.crosspoint/library.txt, or is asked for the first time. Only EPUB books are shown, and only the first page of a list, because further pages are closed to programs. Borrowing stays in Libby.
- The screen that waits for a borrowed book from the PC app is now under Lists, Get a book I borrowed.

## 2.1.0-ours6, build 1229.1859

- Book sites has a Library card entry: the reader joins the Wi-Fi and waits for a book borrowed in Libby. The PC app (Book Store, Library card) sends the .acsm file from Libby, and the Libby add-on on the reader gets the book. The screen says when it is there. Borrowing itself stays in Libby.

## 2.1.0-ours6, build 1229.1845

- Asleep, the light follows the charger at once: the charge signal (GPIO21) wakes the reader, and the light comes on before anything else. When charging stops, because the cable is out or the battery is full, it goes off within a tenth of a second. This replaces the rule below that kept it on when full.
- If the charge signal wakes the reader for nothing three times in a row, it is ignored until the next look for the computer, so that it cannot drain the battery.

## 2.1.0-ours6, build 1229.1758

- The Desk and the Bookshelf have soft edges: letters, clock digits, corners and icons use the screen's real greys, also in dark mode.
- Swipe left: from the Desk to the Bookshelf, then to the next six books. Swipe right goes back. Dots show the page.
- The shelf remembers 30 books instead of 10.
- Asleep on the cable: the light also comes on when the cable is put in during sleep (within about two minutes), and stays on when the battery is full.

## 2.1.0-ours6, build 1229.1651

- New app "Book sites" on the Apps page: the websites where you read books. Add one in Send to Xteink on the PC (Resources, Custom book sites) or type it in on the reader.
- On a website: lists of books, search, EPUB files to download, and books that are read online chapter by chapter, which become one EPUB in the library (all of it, 25 chapters, or one).
- OPDS catalogs open from there too. A website that lets no apps in, wants a sign-in or checks for a person is left alone, and says so.
- Page turner: a press turns the page the moment the button goes down, not when it is let go.
- Page turner: two quick presses (within 0.4 seconds) go to the previous page. Map Buttons shows this as "x2".
- Presses that come while a page is being drawn are no longer lost.
- The day a book will be done is written "Jan 5" instead of "Jan 05".

## 2.1.0-ours6, build 1229.1517

- Updates send only what changed, and large files are packed on the way.
- The Desk and the Bookshelf show how much time is left in the current book, and the day it will be done.
- Finished books have their own page, with the date and the hours read.
- Wrong author names are put right when it is sure.
- A book that is sent again keeps its page.
- Books sent while the reader sleeps no longer empty the shelf.

## 2.1.0-ours6, build 1229.0606

- Hold a book to change its cover. Covers come from Google Books, the Open Library and Apple Books, or from your own pictures in `/Covers`.
- Covers have real greys, also in dark mode.
- Only books show up as books. Files that belong to apps stay out.
- Books sent from the computer or the phone go straight on the shelf.
- Titles that were file names are tidied.
- A table of what uses the battery.
