#!/bin/bash
# Builds build/Keytray.app, signed with your Apple Development certificate when you have one. KEYTRAY_SIGN picks another
# identity, and KEYTRAY_SIGN=- signs it just for this Mac.
set -e
cd "$(dirname "$0")/.."
export PATH=$HOME/.local/blood:$PATH
app=build/Keytray.app; tmp=$PWD/build/bundle; new=$tmp/Keytray.app
rm -rf build/bundle; mkdir -p "$new/Contents/MacOS" "$new/Contents/Resources"

blood build keytray.main --release -o "$new/Contents/MacOS/keytray"
strip -S "$new/Contents/MacOS/keytray"
cp -R assets "$new/Contents/Resources/assets"

clang -fobjc-arc -framework AppKit scripts/icon.m -o build/bundle/icon
build/bundle/icon build/bundle/Keytray.iconset
iconutil -c icns build/bundle/Keytray.iconset -o "$new/Contents/Resources/Keytray.icns"

version=$(sed -n 's/^ *version: "\(.*\)"/\1/p' package.blood | head -1)
build=$(git rev-list --count HEAD 2>/dev/null || echo "$version")
cat > "$new/Contents/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleIdentifier</key><string>app.keytray.mac</string>
  <key>CFBundleName</key><string>Keytray</string>
  <key>CFBundleDisplayName</key><string>Keytray</string>
  <key>CFBundleExecutable</key><string>keytray</string>
  <key>CFBundleIconFile</key><string>Keytray</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$version</string>
  <key>CFBundleVersion</key><string>$build</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>CFBundleDevelopmentRegion</key><string>en</string>
  <key>LSMinimumSystemVersion</key><string>15.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
  <key>LSMultipleInstancesProhibited</key><true/>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSSupportsAutomaticGraphicsSwitching</key><true/>
  <key>NSAppleEventsUsageDescription</key><string>Keytray runs the Shortcuts you put on your keys.</string>
</dict></plist>
P
plutil -lint "$new/Contents/Info.plist" >/dev/null

# macOS ties the Accessibility permission and opening at login to the identifier and who signed. A certificate keeps both the
# same after every build. Without one, naming the app by its identifier alone does.
sign=${KEYTRAY_SIGN:-$(security find-identity -v -p codesigning | awk '/"Apple Development: /{print $2; exit}')}
rule=(--options runtime --timestamp=none)
[ "${sign:--}" != - ] || { sign=-; rule=(-r='designated => identifier "app.keytray.mac"'); }
codesign --force --sign "$sign" --identifier app.keytray.mac "${rule[@]}" "$new" 2>/dev/null || { echo "Signing didn't work. Try KEYTRAY_SIGN=- scripts/bundle.sh"; exit 1; }
codesign --verify --strict "$new"

# The finished app has to work from any folder, with only what's inside it.
run() { (cd / && env -i HOME="$tmp" KEYTRAY_PAD=off "$new/Contents/MacOS/keytray" "$@" </dev/null >/dev/null 2>&1); }
run --mcp || { echo "The agent server in the app doesn't start."; exit 1; }
run --shot keys "$tmp/keys.png" 960 640 && [ -s "$tmp/keys.png" ] || { echo "The app can't draw its own screens."; exit 1; }

rm -rf "$app"; mv "$new" "$app"; rm -rf build/bundle
echo "$PWD/$app, $(du -sh "$app" | cut -f1 | tr -d ' ')"
