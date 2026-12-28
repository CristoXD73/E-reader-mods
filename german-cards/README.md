# Karteikasten: German flash cards

The 1,000 most common German words as a card game. It runs on your own computer, in the browser.

**To start:** run `python3 server.py` in this folder, then open <http://localhost:8420>. On a Mac you can double-click `Learn German.command` instead. It needs Python 3 and nothing else.

- Not in this repo: the card artwork and music, `reader/German.cards` and `xteink-books/`. They contain art I can't share, so the cards look plainer.
- Xteink version (480 x 800, black and white): http://localhost:8420/x4.html, same words and same progress.
- Your progress is one file: `data/progress.json`. Copy it to back it up, delete it to start over.
- More words: download the `.apkg` from the German Frequency Deck releases, then
  `python3 -I build_deck.py german-frequency-deck-v2.1.apkg 2000`. Only the first 1,000 were proofread.
- Where everything comes from: `LICENSES.md`.

## Inside

| File in `app/js` | Does |
|---|---|
| `srs.js` | when a card comes back |
| `score.js` | points: the Joker, the article's joker, the new-word egg, then the rocket multiplies |
| `deck.js` | the card box: what is due, what is next, recording and undoing an answer |
| `store.js` | loading and saving, also with two windows open |
| `faces.js`, `sprites.js` | what is on a card; which joker, pack or tarot card is used where |
| `main.js`, `home.js`, `study.js`, `words.js`, `settings.js` | the desk pages |
| `x4.js`, `x4face.js` | the Xteink page and its cards |
| `sound.js`, `crt.js` | effects, honks, speech and music; the swirling paint and the old television glass |

`tests/run.sh` checks the rules. `TEST-NOTES.md` lists what the last full button test found. To try changes without touching real progress, start a second copy:
`PORT=8421 GERMAN_CARDS_DATA=/tmp/cards-test python3 server.py`

## The game on the real Xteink

The reader has its own version of the game (the two-cards button on the Desk), written in C++: tap turns the card, four
buttons rate it, jokers count the points, and words come back when they are due. It is not a book and adds no reading time.

| | |
|---|---|
| `reader/src/` | the game: rules (the same as the desk page), drawing, scenes and animations; knows nothing about the reader |
| `reader/activity/` | the reader's side: touch, screen, files |
| `reader/add_to_firmware.py` | puts it all into `../xteink/firmware`; run it after every change here |
| `reader/test/run.sh` | tests on this Mac: rules against the desk page, 25 days of wild tapping, pictures of every animation in `test/out` |
| `reader/German.cards` | all card pictures, made by `tools/make_reader_game.py` (open http://localhost:8423/gamefile.html?make). Private: never publish |

After a change: `reader/test/run.sh`, `reader/add_to_firmware.py`, `../xteink/bin/x4build`, `../xteink/bin/x4 --patient update`.
New pictures: `../xteink/bin/x4 put reader/German.cards /Cards`. Answers are kept on the reader in `/Cards/progress.bin`;
they are separate from the desk page's progress.
Speed: put an empty `timing.txt` in `/Cards`; closing the game adds the time per picture to it. Remove it afterwards.

## Card books for the Xteink

`xteink-books/` holds ten books of 100 cards: next page turns the card, next again is the next card.
To make them again: run `python3 tools/make_xteink_books.py` and open http://localhost:8422/books.html?make=all.
They are no longer on the reader (removed 2026-12-22, the game replaced them). To send them again: `../xteink/bin/x4 put xteink-books/*.xtc /Books/Deutsch`.
The reader's books do not report answers back; points and spacing live on the localhost page.
