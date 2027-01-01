#!/bin/bash
# Tests the native half: no windows, no key presses, nothing written to the pad.
# On a Mac, KEYTRAY_WATCH=10 scripts/test-native.sh also shows which pad keys you press for ten seconds.
set -e
cd "$(dirname "$0")/.."
root=$PWD; mkdir -p build
if [ "$OS" = Windows_NT ]; then
  flags=(-std=c23 -g -Wall -Wextra -Werror -DWIN32_LEAN_AND_MEAN -DUNICODE -D_UNICODE -DCOBJMACROS -D_CRT_SECURE_NO_WARNINGS -Inative/win)
  libs=(-lsetupapi -lhid -luser32 -lgdi32 -lshell32 -lshlwapi -lole32 -loleaut32 -ladvapi32 -luuid -lwtsapi32 -lpropsys -ld3d11 -ld3dcompiler -lwindowscodecs)
  app=(native/win/{engine,act,link,pad,scene}.c)
  clang "${flags[@]}" native/win/tests/pad.c -o build/test-pad.exe "${libs[@]}" & one=$!
  clang "${flags[@]}" native/win/tests/test.c "${app[@]}" -o build/test-native.exe "${libs[@]}" & two=$!
  clang "${flags[@]}" -O2 native/win/tests/scene.c "${app[@]}" -o build/test-scene.exe "${libs[@]}" & three=$!
  wait $one; wait $two; wait $three
  build/test-pad.exe; build/test-native.exe; build/test-scene.exe assets
  exit
fi
tmp=$(mktemp -d "$root/build/test.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
clang -g -fobjc-arc -Wall -Wextra -Werror -fsanitize=address,undefined native/{engine,act,link}.m native/pad.c native/tests/test.m -o build/test-native \
  -framework AppKit -framework ApplicationServices -framework Carbon -framework CoreAudio -framework IOKit -framework ServiceManagement
clang -g -Wall -Wextra -Werror -fsanitize=thread native/tests/pad.c -o build/test-pad -framework IOKit -framework CoreFoundation
build/test-pad
cd "$tmp"; "$root/build/test-native" "$@"
