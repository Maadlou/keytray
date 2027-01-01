#!/bin/bash
# Packs build/Keytray.app into a disk image and a ZIP in build/release. Run scripts/bundle.sh first.
set -e
cd "$(dirname "$0")/.."
app=build/Keytray.app; out=build/release; name=Keytray-macOS-arm64
rm -rf "$out"; mkdir -p "$out"; tmp=$(mktemp -d "$PWD/build/package.XXXXXX")
unmount() { hdiutil detach "$tmp/volume" -quiet "$@" 2>/dev/null; }
trap 'unmount || { sleep 2; unmount -force; } || true; rm -rf "$tmp" || true' EXIT

codesign --verify --deep --strict "$app"
[ "$(lipo -archs "$app/Contents/MacOS/keytray")" = arm64 ] || { echo "Keytray isn't built for Apple silicon."; exit 1; }
ditto -c -k --keepParent "$app" "$out/$name.zip"

# Lays out the disk image's window. The two libraries are pinned by what's in them.
python3 -m venv "$tmp/python"
"$tmp/python/bin/pip" install -q --disable-pip-version-check --require-hashes --only-binary :all: -r scripts/disk-image.txt
"$tmp/python/bin/python" scripts/disk-image.py "$app" "$out/$name.dmg"

# The copies people download have to be whole too.
mkdir "$tmp/volume"
hdiutil attach "$out/$name.dmg" -quiet -readonly -nobrowse -mountpoint "$tmp/volume"
codesign --verify --deep --strict "$tmp/volume/Keytray.app"
ditto -x -k "$out/$name.zip" "$tmp/zip"
codesign --verify --deep --strict "$tmp/zip/Keytray.app"

(cd "$out" && shasum -a 256 "$name.dmg" "$name.zip" > SHA256SUMS.txt && cat SHA256SUMS.txt)
