#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the jellyfish by the indexers' button (ui/jelly.cpp, ui/jelly_draw.cpp,
# ui/jelly_large.cpp, gfx/gfx_vector.h): over an hour of its life, and a tenth of them once more with ASan and
# UBSan; no console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-jelly.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
compile() {
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g -O2 "${@:2}" \
        -I "$root/app/src" -I "$root/app/src/jf" -I "$root/app/src/seerr" -I "$root/app/engine/addons/include" \
        "$root"/app/src/ui/jelly{,_draw,_large}.cpp "$root/app/tests/host/jelly_test.cpp" \
        -o "$build/$1"
}
compile lives
compile checked -fsanitize=address,undefined -fno-omit-frame-pointer
"$build/lives"
"$build/checked" short
