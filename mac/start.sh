#!/bin/bash
# Run the Mac side under launchd until logout. It is not a login item.
# launchd may not read ~/Documents, so it runs a copy. Run this again after an edit.
# Stop it: launchctl remove faotoh
S="$(cd "$(dirname "$0")" && pwd)"
APP="$HOME/Library/Application Support/faotoh"
LOG="$HOME/Library/Logs/faotoh.log"
launchctl remove faotoh 2>/dev/null
pkill -f "faotoh/status.py"; sleep 2
mkdir -p "$APP" && cp "$S/status.py" "$APP/status.py"
launchctl submit -l faotoh -o "$LOG" -e "$LOG" -- "$(command -v uv)" run "$APP/status.py"
