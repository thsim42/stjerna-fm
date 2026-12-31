#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Stjerna FM's own host tests: the player (tests/stj_render.c) and the screens (tests/stj_ui.c). Needs build/gen (./build.sh).
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host build/stj_ui
INC="-Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -Ifirmware/src -Ibuild/gen"
cc -O2 -w $INC -o build/host/stj_render tests/stj_render.c -lm
PIDS=
for i in 0 1 2 3 4 5 6; do build/host/stj_render --check $i & PIDS="$PIDS $!"; done
for i in $PIDS; do wait "$i"; done
if [ -f tests/stj_ui.c ]; then
    cc -O2 -w $INC -o build/host/stj_ui tests/stj_ui.c -lm
    build/host/stj_ui build/stj_ui
fi
