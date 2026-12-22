#!/bin/sh
# play.sh
# Made by Ring0 at 2026-12-23
# Updated at 2026-12-23

if [ $# -eq 0 ]; then
    echo 'usage: ./play.sh <video> [fps]' >&2
    exit 1
fi
here=$(dirname "$0")
[ -x "$here/sobercave" ] && [ -x "$here/badapple" ] || "$here/build.sh" || exit 1
"$here/badapple" "$@" | "$here/sobercave" --output --frames
