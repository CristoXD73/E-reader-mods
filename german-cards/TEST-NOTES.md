# Test notes, 22 December 2026

Every button, switch, list and key was pressed on a separate copy, at desk, phone and Xteink size.

## Found and fixed

| # | Where | What was wrong | Now |
|---|---|---|---|
| 1 | Settings | After another window saved, a changed setting was lost | Kept, and the page shows the other window's change |
| 2 | Last card of a pack | Pressing a key again very quickly counted extra answers | Counts once |
| 3 | Music button | The Music switch in Settings did not follow it | Both always agree |
| 4 | Answer buttons | A double click also turned the next card and showed its answer | The second click is ignored |
| 5 | Xteink page | Undo disappeared after one undo | Stays while there is something to undo |
| 6 | Xteink page | The next-page key did nothing on "Learn 10 more words" | It starts the ten words |
| 7 | Xteink page | Waited for the joker picture before showing anything (up to 2.4 s) | Shows at once, jokers follow |
| 8 | Start page left open overnight | "Learn 10 more words" was written to yesterday | Uses today, and the page renews itself |
| 9 | Logo | A bit too low to tap easily | 40 px high |
| 10 | Jokers | Their rules only showed when hovering with a mouse | Written out on the start page |
| 11 | Music button | "Music off" could mean two things | "Music: off" and "Music: on" |

## Code

- Unchanged files are no longer sent again on every visit (`server.py`).
- Words and progress load at the same time.
- Rules that existed twice (desk and Xteink page) live once in `deck.js`, with tests.
- Unused sound, styles and picture entries removed.
- Tried and dropped: hiding list rows instead of rebuilding them. Measured slower (4.9 against 2.5 ms).
