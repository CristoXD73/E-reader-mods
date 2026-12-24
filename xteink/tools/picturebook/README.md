# Scanned picture books for the X4 Pro

Turns a book of scanned pages (`page-001.jpeg` ...) into an XTC file with ready-made 800 x 480 screens in four greys,
read like a manga: the real page, as wide as the sideways screen, in two steps (top half, bottom half). Paper is made
white, the shadow by the spine is taken out, letters get solid strokes, pictures keep their greys. The reader shows
such books sideways, prepares the next screen ahead (0.66 s a page, measured), and never turns them into negatives in
dark mode (`XtcReaderActivity`, `SidewaysPage.h` in `firmware-changes.diff`).

    swiftc -O book.swift -o book
    GREYS=0,43,125,255 ./book PAGES manga.lst OUT.xtc [PREVIEW FOLDER]

The greys are in `bin/x4 status`. `manga.lst`: page, kind; `#c`, page, chapter name. It is for The Art and Making of
Control: 423 pages, 847 screens, 81 MB, made in 7 seconds, copied in 8 minutes.

Kinds: `wide` two steps; `whole` the page in one screen; `read` the page, then its text set again in large letters.
**The user did not like `read`** ("looks like crap needs to read like a manga", 2026-12-22). It needs `ocr.swift`,
`sort.py`, `blocks.py` and `list.py`, kept in case a zoom for the text is wanted.
