#!/bin/sh
# build.sh
# Made by Ring0 at 2026-12-23
# Updated at 2026-12-23

cd "$(dirname "$0")" || exit 1
for tool in sobercave badapple; do
    ${CXX:-clang++} -std=c++23 -O2 -Wall -Wextra -o "$tool.part" "$tool.cc" && mv "$tool.part" "$tool" || exit 1
done
