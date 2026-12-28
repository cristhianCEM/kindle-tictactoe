#!/bin/sh
# Name: 3 en Raya
# Author: Kindle Classic Suite
# Icon: data:image/png;base64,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
# DontUseFBInk

# Scriptlet launcher for modern Kindle jailbreaks (5.16.3+ / Universal Hotfix / Jobman).
# Place this file in /mnt/us/documents/TicTacToe.sh and the folder in /mnt/us/games/kindle-tictactoe/

APP_DIR="/mnt/us/games/kindle-tictactoe"
SRC_BIN="$APP_DIR/kindle_tictactoe"
RUN_BIN="/var/tmp/kindle_tictactoe"

if [ ! -f "$SRC_BIN" ]; then
    echo "Missing binary: $SRC_BIN" > /tmp/kindle_tictactoe.log
    eips 2 2 "3 en Raya: falta $SRC_BIN" 2>/dev/null || true
    exit 0
fi

# Kill any stale previous instance so EVIOCGRAB can never remain stuck
if command -v killall >/dev/null 2>&1; then
    killall kindle_tictactoe 2>/dev/null || true
else
    for p in $(pidof kindle_tictactoe 2>/dev/null); do
        kill "$p" 2>/dev/null || true
    done
fi
sleep 0 2>/dev/null || true

# /mnt/us is mounted noexec on modern Kindle firmware (5.16+), so run from /var/tmp
rm -f "$RUN_BIN" 2>/dev/null || true
cp -f "$SRC_BIN" "$RUN_BIN" || { RUN_BIN="/tmp/kindle_tictactoe"; rm -f "$RUN_BIN" 2>/dev/null || true; cp -f "$SRC_BIN" "$RUN_BIN"; }
chmod +x "$RUN_BIN"

# Prevent Kindle screensaver while playing (restored on exit)
PREV_SS="$(lipc-get-prop com.lab126.powerd preventScreenSaver 2>/dev/null || echo 0)"
lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null || true

cleanup() {
    lipc-set-prop com.lab126.powerd preventScreenSaver "${PREV_SS:-0}" 2>/dev/null || true
    lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null || true
}
trap cleanup EXIT INT TERM

cd "$APP_DIR" || exit 0
"$RUN_BIN" > /tmp/kindle_tictactoe.log 2>&1
exit 0
