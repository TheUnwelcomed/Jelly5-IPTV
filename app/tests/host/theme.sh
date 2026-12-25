#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the themes (ui/theme.cpp and what lives in them): a good while of each (LONG=1:
# hours), the change from day to night, and a viewer who cannot decide; and a part of it once more
# with ASan and UBSan. No console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-theme.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
ui=$root/app/src/ui
compile() {
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g -O2 "${@:2}" \
        -I "$root/app/src" -I "$root/app/src/jf" -I "$root/app/src/seerr" -I "$root/app/engine/addons/include" \
        "$ui/theme.cpp" "$ui/sign.cpp" "$ui/brood.cpp" "$ui/shoal.cpp" "$ui/seasons.cpp" "$ui/station.cpp" "$ui/jelly_draw.cpp" \
        "$ui"/world_{sea,premiere,arcade,abyss}.cpp "$root/app/tests/host/theme_test.cpp" -o "$build/$1"
}
compile lives
compile checked -fsanitize=address,undefined -fno-omit-frame-pointer
"$build/lives"
"$build/checked" short
