#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Stjerna FM's own host tests: the player (tests/stj_render.c) and the screens (tests/stj_ui.c). Needs build/gen (./build.sh).
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host build/stj_ui
INC="-Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -Ifirmware/src -Ibuild/gen"
cc -O2 -w $INC -o build/host/stj_render tests/stj_render.c -lm
PIDS=
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for i in 0 1 2 3 4 5 6 7 8 9; do build/host/stj_render --check $i > "$T/$i" & PIDS="$PIDS $!"; done
BAD=0
for i in $PIDS; do wait "$i" || BAD=1; done
cat "$T"/*
[ $BAD = 0 ]
# the keys, over all the moods (6 .. 9 have a quarter each): 97 % of the notes added are heard
awk '/^keys:/ {h += $2; a += $4} END {printf "keys: %d of %d in all\n", h, a; exit !(a && h * 100 >= a * 97)}' "$T"/*
if [ -f tests/stj_ui.c ]; then
    cc -O2 -w $INC -o build/host/stj_ui tests/stj_ui.c -lm
    build/host/stj_ui build/stj_ui
fi
