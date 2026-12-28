#!/bin/sh
# Direct launcher for kTerm (useful for debugging or --probe / --rotate / --no-grab)
# Usage inside kTerm: sh /mnt/us/games/kindle-tictactoe/kterm_run.sh [--rotate] [--probe]

APP_DIR="/mnt/us/games/kindle-tictactoe"
SRC_BIN="$APP_DIR/kindle_tictactoe"
RUN_BIN="/var/tmp/kindle_tictactoe"

if command -v killall >/dev/null 2>&1; then
    killall kindle_tictactoe 2>/dev/null || true
fi
rm -f "$RUN_BIN" 2>/dev/null || true
cp -f "$SRC_BIN" "$RUN_BIN" || { RUN_BIN="/tmp/kindle_tictactoe"; rm -f "$RUN_BIN" 2>/dev/null || true; cp -f "$SRC_BIN" "$RUN_BIN"; }
chmod +x "$RUN_BIN"

lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null || true
trap 'lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null || true' EXIT INT TERM

cd "$APP_DIR" || exit 1
exec "$RUN_BIN" "$@"
