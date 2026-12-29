#!/bin/sh
# Builds mac/build/InputHop.app. Needs only the Xcode Command Line Tools.
set -eu
cd "$(dirname "$0")"
swift build -c release --product InputHop
app=build/InputHop.app
rm -rf "$app"
mkdir -p "$app/Contents/MacOS"
cp "$(swift build -c release --show-bin-path)/InputHop" "$app/Contents/MacOS/"
cp Info.plist "$app/Contents/"
codesign --force --sign - "$app"
echo "Built $PWD/$app"
