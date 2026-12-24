#!/bin/bash
# Double-click me. Closing this window stops the app.
cd "$(dirname "$0")" || exit 1
( sleep 1; open http://localhost:8420 ) &
exec python3 server.py
