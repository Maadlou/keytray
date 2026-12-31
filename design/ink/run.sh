#!/bin/bash
# ./run.sh PAGE part.js [part.js…]  draws parts on a page of the open Ink document, one after another
cd "$(dirname "$0")"; DOC=b2b57815-79d6-43f4-b46f-ced5efbb0019; page=$1; shift
for f in "$@"; do cat lib.js "$f" > ".$f.tmp.js"
perl -e 'alarm 50; exec @ARGV' /Applications/Ink.app/Contents/MacOS/ink-cli -d $DOC -p "$page" -c ".run .$f.tmp.js" 2>&1 | grep -v "could not connect" | tr -d '\n' | sed 's/  */ /g' | cut -c1-900; echo "  <- $f"; rm -f ".$f.tmp.js"; done
