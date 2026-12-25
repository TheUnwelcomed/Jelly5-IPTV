#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of what the screens do when they are left alone (ui/adrift.h), and of the game in one
# of them: every scene several times over (LONG=1: many), and a part of it once more with ASan and
# UBSan. No console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-adrift.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
ui=$root/app/src/ui
compile() {
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g -O2 "${@:2}" \
        -I "$root/app/src" -I "$root/app/src/jf" -I "$root/app/src/seerr" -I "$root/app/engine/addons/include" \
        "$ui"/adrift{,_props,_scenes,_golden,_rooms,_arcade}.cpp "$ui"/jelly{,_draw,_large}.cpp "$ui/sign.cpp" \
        "$root/app/tests/host/adrift_test.cpp" -o "$build/$1"
}
compile lives
compile checked -fsanitize=address,undefined -fno-omit-frame-pointer
"$build/lives"
"$build/checked" short
