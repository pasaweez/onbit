#!/bin/bash
# Run the Mac side under launchd until logout. It is not a login item.
# launchd may not read ~/Documents, so it runs a copy. Run this again after an edit.
# Stop it: launchctl remove onbit
S="$(cd "$(dirname "$0")" && pwd)"
APP="$HOME/Library/Application Support/onbit"
LOG="$HOME/Library/Logs/onbit.log"
launchctl remove onbit 2>/dev/null
pkill -f "onbit/status.py"; sleep 2
mkdir -p "$APP" && cp -R "$S/status.py" "$S/fonts" "$APP/"
launchctl submit -l onbit -o "$LOG" -e "$LOG" -- "$(command -v uv)" run "$APP/status.py"
