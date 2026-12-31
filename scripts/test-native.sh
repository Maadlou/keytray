#!/bin/bash
# Tests the native half: no windows, no key presses, nothing written to the pad.
# KEYTRAY_WATCH=10 scripts/test-native.sh also shows which pad keys you press for ten seconds.
set -e
cd "$(dirname "$0")/.."
root=$PWD; mkdir -p build; tmp=$(mktemp -d "$root/build/test.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
clang -g -fobjc-arc -Wall -Wextra -Werror -fsanitize=address,undefined native/{engine,act,link}.m native/pad.c native/tests/test.m -o build/test-native \
  -framework AppKit -framework ApplicationServices -framework Carbon -framework CoreAudio -framework IOKit -framework ServiceManagement
clang -g -Wall -Wextra -Werror -fsanitize=thread native/tests/pad.c -o build/test-pad -framework IOKit -framework CoreFoundation
build/test-pad
cd "$tmp"; "$root/build/test-native" "$@"
