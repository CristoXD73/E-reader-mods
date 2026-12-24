# When the X4 Pro arrives

**Arrived 2026-12-22. Steps 2 and 3 are done:** not locked (secure boot and encryption both off), full copy in
`backup/original.bin`, checked against the reader. It came with Xteink software 26102201. Instead of step 4
our own version went on (see "Our own version" below). Steps 1 to 3 change nothing on it.

`PORT` below is the name that step 2 shows.

1. **Look first.** Charge it, open a book, check the screen, light, touch and buttons. If anything
   is wrong, return it to Amazon before installing anything. Skip its software update for now:
   people disagree on whether a newer version makes unlocking easier or harder.
2. **Locked or not?** Wake it, snap on the magnetic charging adapter from the box (the
   X4 Pro has no USB-C port of its own), connect a USB-C *data* cable to it, then:

       ls /dev/cu.usb*
       venv/bin/esptool.py --chip esp32s3 --port PORT get_security_info

   A port and an answer: not locked, go on. No port: try another cable and port, and make sure it
   is awake and not in "USB Drive" mode. Still none: probably locked, go to "Locked".
3. **Full copy of what is on it** (16 MB). This is the way back, so nothing is written before it passes.

       mkdir -p backup
       venv/bin/esptool.py --chip esp32s3 --port PORT --baud 921600 read_flash 0x0 0x1000000 backup/original.bin
       venv/bin/esptool.py --chip esp32s3 --port PORT --baud 921600 verify_flash 0x0 backup/original.bin

   The connection drops easily when the magnetic plug moves, and the reader stays off USB after a check
   until its power button is pressed. Reading in 2 MB pieces worked. The copy can contain the Wi-Fi password, so it stays on this Mac (`backup/` is kept out of GitHub).
4. **Install CrossPoint.** Easiest: https://crosspointreader.com/#flash-tools in Chrome, choose X4 Pro.
   Or by cable, with the downloaded and checked file:

       venv/bin/esptool.py --chip esp32s3 --port PORT --baud 921600 write_flash 0x10000 release/crosspoint-2.1.0-x4pro.bin

   Never write this file at 0x0; the part that starts the device lives there.

   On our reader Xteink's software sits in the first of the two program slots (0x10000) and the second
   (0x7F0000) is empty, so this writes over Xteink's software. `backup/original.bin` is the way back.
   After an Xteink update it may run from the second slot. If it still starts after the write, clearing
   the slot choice should make it start the first (standard for this chip, not tried here):

       venv/bin/esptool.py --chip esp32s3 --port PORT erase_region 0xE000 0x2000

## Our own version, controlled over Wi-Fi

Installed 2026-12-22 by cable with `bin/x4install`: CrossPoint 2.1.0 plus a link to this Mac (`link/`).
It joined the Wi-Fi the reader already knew by itself; no password was typed. It went into the second
program slot, so Xteink's software stayed in the first **until the first `bin/x4 update`**, which writes there.

- `bin/x4 help`: files, books, wallpaper, screen pictures, taps, settings, sleep, wake, updates. No cable.
- `bin/x4build` makes a new version, `bin/x4 update` installs it over Wi-Fi.
- `--patient` waits until nobody has touched it for two minutes (five with a book open); `bin/x4 log` shows its latest messages.
- Files move in short slices, so taps still work meanwhile (they wait up to about 0.25 s). About 160 KB/s.
- Home has two pages like Xteink's (`CoverGridHomeUi` in `firmware-changes.diff`): the **Desk** (big clock, current
  book, minutes read this week, sunrise and sunset for the city of the clock's time zone) and the **Bookshelf**.
  Back goes book -> Bookshelf -> Desk. Reading time counts from 2026-12-22 on (`/.crosspoint/reading_days.bin`).
- The sleep button sleeps at once (`shortPwrBtn=1`, `doublePwrBtn=0`); pressing back twice has no meaning of its own
  (`homeButtonDoubleTapAction=1`). The light is in the panel that a swipe down from the top edge opens.
- Going to sleep used to take a 9 s screen measurement on the cable plus two extra refreshes. The measurement now
  only runs when it falls asleep by itself. `bin/x4 log` after waking shows how long each step took (`[SLP]`).
- The clock sets itself over Wi-Fi. Xteink's software had left local time in the clock chip, which looked 5 hours off.
- Asleep, it looks for this Mac about every 30 minutes (every 3 on the cable); `--wait 35` waits for that.
  Tried on the cable 2026-12-22: status, a delete and a full wake-up. Not tried on battery yet.
- `link/link.key` is the secret both sides share. `build/x4pro.bin` contains it too. Never publish either.
  Without the key the link is lost, and a new version has to go on by cable again.
- After a Wi-Fi update that keeps crashing at start, it goes back to the version before by itself (not tried).
- Off wallpaper: `/sleep.bmp` on the card, set with `bin/x4 wallpaper PICTURE`.

## Going back to Xteink's software

The first Wi-Fi update went on 2026-12-22 at 11:31 and wrote over the leftover copy, so `bin/x4install --back`
no longer brings Xteink's software back. The full copy below does, by cable.

The web page above also offers the official firmware. Or put the full copy back:

    venv/bin/esptool.py --chip esp32s3 --port PORT --baud 921600 write_flash 0x0 backup/original.bin

## Locked

Some units from other shops are locked against the cable. Then the way in is over Wi-Fi, with
CrossPoint's unlocker (https://crosspointreader.com/#unlock-tool, not downloaded yet).

- There is no full copy to go back to in this case.
- Put only CrossPoint on it first. Its makers warn that other firmware on a locked unit can break it
  for good. That includes our own version, until cable or SD card updates are shown to work.

## Books over Wi-Fi

`bin/x4link` sends EPUB books from this Mac with the reader's own **Calibre Transfer** screen, so Xteink's
software stays. Put books in `send-to-reader/`, run `bin/x4link`, then on the reader: Calibre Transfer >
Search > tap this Mac. Same Wi-Fi for both. Each book is read back and compared. It takes EPUB only: apps,
wallpapers and updates still need USB mode. Works on the real reader (2026-12-22:
test book sent, read back the same, removed). It saves to /Downloads/Calibre unless Save folder is changed.

Known trouble (2026-12-22): "No TF card" / "0 files" after USB mode. The card was fine on the Mac just before.

## The Art and Making of Control

- The scans are too big for the reader as an EPUB: 5 seconds a page, and page 15 stayed an empty frame (out of
  memory). So the book is an XTC file with ready-made sideways screens, read like a manga: the real page over the full
  width, top half, then bottom half (`tools/picturebook/`). 25 chapters, 847 screens, 81 MB. 0.66 s a page.
- Our program turns such books sideways, prepares the next screen ahead and never shows them as negatives.
- The place in it is kept in `/.crosspoint/xtc_.../progress.bin` (4 bytes, screen number from 0; page P starts at 2P-1).
- The original EPUB and PDF are in `~/Downloads`; the EPUB is off the reader since 2026-12-22.

## Words

- Hold a word in a book and let go: its meaning. It goes into **My Words** (first book icon on the home page, also
  in the menu of a book). Tap a word there to read it again, hold it to delete it. Hold and drag selects a passage.
- The dictionary is in `/.dictionaries/English` on the card (`tools/dictionary/`), the words in `/vocabulary.jsonl`.

## Manga

The app NoBoru from the Vita, made again for this reader (2026-12-22; nothing of its code is used). First icon on
the home page, or `bin/x4 open manga`.

- **Own manga:** one folder per manga in `/Manga`; chapters are folders of pictures or `.cbz`/`.zip` files (or one
  `.cbz` for a single one). JPG, PNG, GIF (first picture only), BMP. No WebP, no CBR. Page order is by number.
  `bin/x4 folder "/Manga/Title"`, then `bin/x4 put "Chapter 1.cbz" "/Manga/Title"`.
- **Online:** only "My own server" (OPDS: Komga, Kavita, Calibre). Its comics go to `/Manga`. The four free comics that
  were there at first came off on 2026-12-22 (the user did not want them). NoBoru's own sites are not connected: they
  are scan sites without permission of the makers.
- **Reading:** left tap goes on in Japanese order; middle: menu; double tap or hold: closer; three directions
  (downwards is an endless strip); upright or sideways; four sizes. Each manga can have its own choices.
- 0.8 s a page, 2.4 s for the first page. The next page is made ready ahead.
- What it remembers is in `/Manga/.data`; ready-made covers too.
- Code: `firmware/lib/Manga` (pictures, archives, layout), `firmware/src/manga` (library, network),
  `firmware/src/activities/manga` (screens). Texts of long lists use `manga::Text`, or Wi-Fi runs out of memory.

## Library (Libby)

- The add-on `libby` 1.0.2 (github.com/ruqqq/crosspoint-plugins) is in `/.crosspoint/plugins/libby` since 2026-12-22, with
  our change in `tools/libby/plugin.js`: both boxes empty = the book-lock service's own "anonymous" sign-in, so no
  ByteBooks account is needed. The reader is set up that way (`/.crosspoint/content.key`); its books open on it only.
- **Works:** borrow in Libby, there "Manage Loan > Read With > EPUB" gives a small `.acsm` file; put it into `/Libby`, then
  on `http://192.168.0.19/files?path=%2FLibby` choose it and press "Fetch selected book". The Tunnel came over that way.
- **Does not work:** "Send to device". Libby answers 403 (`missing_chip`, then `whoa`); known and open for others too.
  OverDrive forbids unofficial apps and warns of account suspension (README of hansen1015/crosspoint-libby-plugin).
  So no working around it, and no Libby app of our own on the reader.
- Most manga in the Ottawa library come only in Libby's own or Kobo's format: not for this reader, but for the Kobo.
  Of the 100 most popular ebooks 74 have an EPUB.
- Leaving File Transfer restarts the reader. On 2026-12-22 its list of Wi-Fi networks was empty afterwards; why is open.
- **Unlinked 2026-12-22 at the user's wish:** `/.crosspoint/libby.json` (the link to the Libby account) is deleted. The add-on,
  `/.crosspoint/content.key` and The Tunnel stay; without `content.key` the borrowed book no longer opens. Do not link again unasked.
- Never copy, print or send `/.crosspoint/content.key` (or `libby.json`, should it ever exist again).
- Listening on the cable: open the port with DTR and RTS both on; switching them off restarts the reader.

## Wordle

The New York Times' own word of the day, the same one everybody gets (2026-12-23). The black W on the home page, or
`bin/x4 open wordle`.

- The word comes over Wi-Fi from `https://www.nytimes.com/svc/wordle/v2/2026-12-23.json` (open to everybody, no account),
  together with those of the next 7 days, so it also works without Wi-Fi for a week. A new one at midnight by the reader's clock.
  It is not an official offer: if the newspaper changes it, only `ADDRESS` and `fetchDay` in `WordleDays.cpp` need a change.
- Black: right place. Grey: elsewhere in the word. White: not in it (its key goes away).
  The key to the colours stays above the tiles; no text comes closer to the edge than 24 pixels (both asked for by the user).
- Fetching: the newspaper's certificate takes tens of KB to check. `askTask` lets that go to the large memory; before, 2 KB were left.
- **Testing:** never type into the page on the reader, it is the user's own game of the day. `game.txt` can be put back.
- 14,537 guesses are accepted, made by `tools/wordle/words.py` from the reader's dictionary and macOS's word list. It is not the
  newspaper's list: a word it does not know can be used all the same by pressing Enter twice. The word of the day always counts.
- On the card in `/.crosspoint/wordle`: `days.txt` (the words, every letter 13 places off so nobody reads them by accident),
  `game.txt` (today's tries), `results.txt` (one line a day, 0 = not found). Not connected to a New York Times account.
- Code: `firmware/src/wordle` (rules, words, fetching), `firmware/src/activities/wordle` (the page), `tools/wordle`.

## Etch A Sketch

The home page draws itself (2026-12-23): two pens that are never lifted trace the live page, then the real page comes on.
It plays when the reader is switched on or woken to the home page, not on the way back from a book or an app, and with
`bin/x4 draw`. A tap or key ends it at once and opens nothing.

- `bin/x4 draw 30`: it takes 30 seconds from now on. `bin/x4 draw off`: only on command. Kept in `/.crosspoint/etch.txt`.
  8 and 20 seconds were too fast for the user, so 40 is the normal length.
- `firmware/src/etch/EtchSketch` works out the lines and knows nothing of the screen: dotted greys go, strokes are thinned to
  their middle line, solid areas to their outline; a pen finishes a shape, then takes the shortest way to the next, at the
  feet of the letters so that words stay readable. `EtchShow` plays it.
- About 3 to 4 pictures a second (5 drive frames each, `FREEINK_UC8279X4_DRAW_FRAMES`). `bin/x4 log` shows `[ETCH]` with the times.
- The idea of thinning first comes from TekaSketch (hackaday.com, 2025-09-29); no code was taken from anywhere.

## Place and clock

On Wi-Fi the reader asks ipapi.co (or ipwho.is) which town its internet address belongs to, and sets the time zone,
sunrise and sunset from that. `bin/x4 home CITY LAT LON` sets the home town: whatever is found within 250 km of it
counts as home. A time zone picked by hand stays until the reader turns up in another one.
