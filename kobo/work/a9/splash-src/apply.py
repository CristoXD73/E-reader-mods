#!/usr/bin/env python3
"""apply.py A9SCREEN.C : put the loading screen into a9screen.c (edits it in place; changes nothing unless every spot is found once).
Copy splash.h and splash_data.h next to it. The old text view stays: it is used if the animation cannot start."""
import sys
p = sys.argv[1]; s = open(p).read()
if '#include "splash.h"' in s: sys.exit("already in there")
aw = "volatile sig_atomic_t away" in s                      # versions with show/hide: let the reader have the screen
for a, b in [
    ("static int bf; static char *bm;", ("static volatile sig_atomic_t away;\n#define SPLASH_AWAY away\n" if aw else "") + '#include "splash.h"\nstatic int splash; /* 1: the loading screen is playing */\nstatic int bf; static char *bm;'),
    ("fbopen(); view(); }", "fbopen(); splash=splash_start(); if(!splash) view(); }"),
    ("int tmo=windows||live?-1:400;", "int tmo=windows||live||splash?-1:400;"),
    ("if(!windows&&!live) view();", "if(!windows&&!live&&!splash) view();"),
    ("if(!fb) return; if(!cv&&", "if(!fb) return; if(splash){ splash_stop(); splash=0; } if(!cv&&"),
]:
    if s.count(a) != 1: sys.exit(f"stopped, nothing changed: expected once, found {s.count(a)} times: {a}")
    s = s.replace(a, b)
open(p, "w").write(s); print("done")
