#!/bin/bash
# Run the Mac side under launchd until logout. It is not a login item.
# launchd may not read ~/Documents, so it runs a copy. Run this again after an edit.
# Stop it: launchctl remove wanderbit
S="$(cd "$(dirname "$0")" && pwd)"
APP="$HOME/Library/Application Support/wanderbit"
LOG="$HOME/Library/Logs/wanderbit.log"
launchctl remove wanderbit 2>/dev/null
pkill -f "wanderbit/status.py"; sleep 2
mkdir -p "$APP" && cp -R "$S/status.py" "$S/fonts" "$APP/"
launchctl submit -l wanderbit -o "$LOG" -e "$LOG" -- "$(command -v uv)" run "$APP/status.py"
