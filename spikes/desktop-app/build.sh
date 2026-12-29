#!/bin/bash
# Builds scratch/desktop-app/Bit.app. Needs the Xcode command line tools.
set -e
D="$(cd "$(dirname "$0")" && pwd)"; OUT="$D/../../scratch/desktop-app"; APP="$OUT/Bit.app/Contents"
mkdir -p "$APP/MacOS"
clang++ -std=c++17 -O2 -I "$D/../../tools/sim" -c "$D/bit.cpp" -o "$OUT/bit.o"
swiftc -O -swift-version 5 -import-objc-header "$D/bit.h" "$D/main.swift" "$OUT/bit.o" -lc++ -o "$APP/MacOS/Bit"
cat > "$APP/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>Bit</string>
<key>CFBundleIdentifier</key><string>io.github.pasaweez.bit-spike</string>
<key>CFBundleName</key><string>Bit</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>LSUIElement</key><true/>
</dict></plist>
P
codesign -s - --force "$OUT/Bit.app"
du -sh "$OUT/Bit.app"
