#!/bin/sh
# Screen Saver menu for Kobo (run by NickelMenu, and by ss-watch after each sleep).
# One picture at a time sits in .kobo/screensaver; that is the next one to show.
# The rest wait in .adds/screensaver/pictures with ".off" added, so the Kobo
# doesn't import them as books.
# Rules: every picture shows once before any repeats, never the same one twice in
# a row, and never two of one family in a row. A family is the part of the name
# before the first "-": dune-red.png and dune-cover.png are both "dune".
# At least three other pictures come between two showings of the same one.
PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin:$PATH"
ROOT="${SS_ROOT:-/mnt/onboard}"
RUN="${SS_RUN:-/tmp}"
ON="$ROOT/.kobo/screensaver"
HOME_="$ROOT/.adds/screensaver"
OFF="$HOME_/pictures"
DECK="$HOME_/deck"      # pictures still to come this round
SHOWN="$HOME_/shown"    # the last three pictures really on screen, newest last
LOG="$HOME_/log"
MODE="$HOME_/mode"      # shuffle, keep or cover
PID="$RUN/ss-watch.pid"

[ -d "$ROOT/.kobo" ] && [ -d "$HOME_" ] || exit 0    # storage is away (USB)
mkdir -p "$OFF" || { echo "Could not open the picture folder."; exit 0; }

i=0; while ! mkdir "$RUN/ss.lock" 2>/dev/null; do i=$((i+1)); [ $i -ge 3 ] && break; sleep 1; done
trap 'rmdir "$RUN/ss.lock" 2>/dev/null' EXIT
[ -d "$ON" ] && rm -f "$ON"/._* "$ON"/.DS_Store

pretty() { n="${1%.*}"; echo "$n" | tr '_-' '  '; }
say()  { [ "$QUIET" = 1 ] || echo "$*"; }
get()  { [ -f "$1" ] && cat "$1"; }
last() { [ -f "$SHOWN" ] && tail -n 1 "$SHOWN"; }
note() { { [ -f "$LOG" ] && tail -n 60 "$LOG"; echo "$(date "+%m-%d %H:%M:%S") $*"; } > "$LOG.tmp" && mv "$LOG.tmp" "$LOG"; }
armed() { c=0; a=""; for f in "$ON"/*; do [ -f "$f" ] && { c=$((c+1)); a="${f##*/}"; }; done; [ $c = 1 ] && echo "$a"; }
pool() {
    for f in "$ON"/*; do [ -f "$f" ] && echo "${f##*/}"; done
    for f in "$OFF"/*.off; do [ -f "$f" ] && { b="${f##*/}"; echo "${b%.off}"; }; done
}
running() { p="$(get "$PID")"; [ -n "$p" ] && kill -0 "$p" 2>/dev/null && { [ ! -d /proc/self ] || grep -q ss-watch "/proc/$p/cmdline" 2>/dev/null; }; }
start() {
    running && return 0
    # Run from memory, so it never holds the storage open when you plug in USB.
    cp "$HOME_/ss-watch" "$RUN/ss-watch" && chmod 755 "$RUN/ss-watch" || return 1
    rm -f "$PID"
    "$RUN/ss-watch" "$ON" "$HOME_/screensaver.sh" "$PID" </dev/null >/dev/null 2>&1
    i=0; while [ $i -lt 2 ]; do running && return 0; sleep 1; i=$((i+1)); done
    running
}
stop() { running && kill "$(get "$PID")"; rm -f "$PID"; }

rest_all() {   # put every picture in use back to rest, never overwriting one
    for f in "$ON"/*; do
        [ -f "$f" ] || continue
        b="${f##*/}"; t="$b"; i=2
        while [ -e "$OFF/$t.off" ]; do t="${b%.*}-$i.${b##*.}"; i=$((i+1)); done
        mv "$f" "$OFF/$t.off" || return 1
    done
}
arm() { mkdir -p "$ON" && mv "$OFF/$1.off" "$ON/$1"; }

# deal SHOWN SKIPPED : put the next picture in place and save what is left.
deal() {
    rest_all || return 1
    pool > "$RUN/ss.pool"; [ -s "$RUN/ss.pool" ] || return 1
    [ -f "$DECK" ] || : > "$DECK"
    SEED=$(( ( $(date +%s) ^ ($$ * 7919) ) & 1073741823 ))
    SSHOWN="$1" SSKIP="$2" awk -v seed="$SEED" -v poolf="$RUN/ss.pool" -v deckf="$DECK" -v recentf="$SHOWN" '
        function fam(s) { s = tolower(s); sub(/\.[^.]*$/, "", s); sub(/-.*/, "", s); return s }
        # One random order of set[1..n]; level 0 keeps every rule, higher ones relax.
        function order(n, level,   i, j, t, prev) {
            for (i = n; i > 1; i--) { j = int(rand() * i) + 1; t = set[i]; set[i] = set[j]; set[j] = t }
            if (level < 2 && skip != "" && set[1] == skip) return 0
            if (level < 3 && n > 1 && set[1] == shown) return 0
            if (gap > 0)
                for (i = 1; i <= gap && i <= n; i++)
                    for (j = 0; j <= gap - i; j++) if (nr - j >= 1 && recent[nr - j] == set[i]) return 0
            if (level < 1 || level == 2) {
                prev = shown
                for (i = 1; i <= n; i++) { if (prev != "" && fam(prev) == fam(set[i])) return 0; prev = set[i] }
            }
            return 1
        }
        function try(n, level,   k) { for (k = 0; k < 400; k++) if (order(n, level)) return 1; return 0 }
        function load_pool(   i) { for (i = 1; i <= np; i++) set[i] = pool[i]; return np }
        BEGIN {
            shown = ENVIRON["SSHOWN"]; skip = ENVIRON["SSKIP"]
            srand(seed); for (i = 0; i < 20; i++) rand()
            while ((getline line < poolf) > 0) { pool[++np] = line; have[line] = 1 }
            while ((getline line < recentf) > 0) recent[++nr] = line
            gap = 3; n = 0
            while ((getline line < deckf) > 0) {
                if (line ~ /^#all /) { known[substr(line, 6)] = 1; nk++ }
                else if ((line in have) && !(line in dup)) { set[++n] = line; dup[line] = 1 }
            }
            # A picture added since the round began joins this round.
            for (i = 1; i <= np; i++) if (!(pool[i] in known) && !(pool[i] in dup) && nk > 0) { set[++n] = pool[i]; dup[pool[i]] = 1 }
            if ((skip != "") && (skip in have) && !(skip in dup)) set[++n] = skip
            ok = (n > 0) && try(n, 0)
            if (!ok) { n = load_pool(); ok = try(n, 0) }
            if (!ok) { gap = 0; ok = try(n, 0) }
            for (lv = 2; !ok && lv >= 1; lv--) ok = try(n, lv)
            if (!ok) order(n, 3)
            for (i = 1; i <= n; i++) print set[i]
        }' > "$RUN/ss.new"
    # Never leave the screen without a picture, even if the shuffle step failed.
    [ -s "$RUN/ss.new" ] || { grep -vxF -e "$1" "$RUN/ss.pool" || cat "$RUN/ss.pool"; } > "$RUN/ss.new"
    pick="$(head -n 1 "$RUN/ss.new")"; [ -n "$pick" ] || return 1
    { sed 1d "$RUN/ss.new"; sed 's/^/#all /' "$RUN/ss.pool"; } > "$DECK.tmp" && mv "$DECK.tmp" "$DECK" || return 1
    rm -f "$RUN/ss.new" "$RUN/ss.pool"
    arm "$pick"
}

case "$1" in
auto)   # ss-watch: the picture in place has just been shown
    QUIET=1
    [ "$(get "$MODE")" = shuffle ] || exit 0
    now="$(armed)"; [ -n "$now" ] && { { [ -f "$SHOWN" ] && tail -n 2 "$SHOWN"; echo "$now"; } > "$SHOWN.tmp"; mv "$SHOWN.tmp" "$SHOWN"; }
    deal "$(last)" ""; note "shown: $now, next: $(armed)" ;;
shuffle)
    [ -n "$(pool)" ] || { echo "No pictures yet. Add some to .kobo/screensaver from your computer."; exit 0; }
    if [ "$(get "$MODE")" != shuffle ] || [ -z "$(armed)" ]; then
        deal "$(last)" "" || { echo "Could not set up the pictures."; exit 0; }
    fi
    echo shuffle > "$MODE"
    if start; then note "shuffle on, helper $(get "$PID"), next: $(armed)"; echo "Shuffle is on: $(pool | wc -l | tr -d ' ') pictures, a new one each sleep."
    else note "helper did not start"; echo "The pictures are ready, but shuffle could not start."; fi ;;
next)
    deal "$(last)" "$(armed)" || { echo "No pictures yet. Add some to .kobo/screensaver from your computer."; exit 0; }
    [ "$(get "$MODE")" = shuffle ] && start
    [ "$(get "$MODE")" = cover ] && echo keep > "$MODE"
    echo "Next sleep: $(pretty "$(armed)")" ;;
keep)
    stop; echo keep > "$MODE"; s="$(last)"
    if [ -n "$s" ] && [ -f "$OFF/$s.off" ]; then rest_all && arm "$s"; fi
    if [ -n "$(armed)" ]; then echo "Keeping: $(pretty "$(armed)"). Tap Shuffle to mix again."
    else echo "Tap Shuffle first, then pick one to keep."; fi ;;
cover)
    stop; echo cover > "$MODE"
    rest_all || { echo "Could not move the pictures."; exit 0; }
    if [ -d "$ON" ] && ! rmdir "$ON" 2>/dev/null; then echo "Could not turn off the screen saver."
    else echo "Showing book covers. Your pictures are saved."; fi ;;
status)
    t=$(pool | wc -l | tr -d ' ')
    case "$(get "$MODE")" in
        shuffle) if start; then echo "Shuffle is on: $t pictures. Next sleep: $(pretty "$(armed)")."
                 else echo "Shuffle could not start. Tap Shuffle to try again."; fi ;;
        cover)   echo "Showing book covers. $t picture(s) saved." ;;
        *)       echo "Keeping: $(pretty "$(armed)"). $t picture(s) in total." ;;
    esac ;;
*) echo "Unknown choice." ;;
esac
sync
exit 0
