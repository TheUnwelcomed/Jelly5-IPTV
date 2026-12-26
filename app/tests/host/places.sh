#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Not a test: for those of the places behind the pages (theme.sh, adrift.sh, friends.sh, sound.sh), which
# all need the same forty files. build_test puts a test and those together, once as they are and once
# with ASan and UBSan. JELLY5_TEST_OBJECTS=<folder> keeps what is compiled there for the next of them.
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-places.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
objects=${JELLY5_TEST_OBJECTS:-$build}
ui=app/src/ui
places=("$ui"/{theme,sign,brood,medusa,friends,set_game,small_console,tides,passing,shoal,seasons,station,sound}.cpp
        "$ui"/{jelly_draw,jelly_large,attic,hermit,cinema,cinema_films}.cpp "$ui"/world_{sea,premiere,arcade,abyss}.cpp)

# $1: what it is to be called; $2: its own file here; the rest: what it needs beside the places
build_test() {
    local name=$1 test=$2 kind f o jobs
    shift 2
    jobs=$(nproc 2>/dev/null || echo 2)
    for kind in lives checked; do
        local flags=(-g -O2) all=()
        [[ $kind == checked ]] && flags+=(-fsanitize=address,undefined -fno-omit-frame-pointer)
        mkdir -p "$objects/$kind"
        rm -f "$objects/$kind/failed"
        for f in "${places[@]}" "$@" "app/tests/host/$test" app/engine/addons/src/cJSON.c; do
            o=$objects/$kind/${f//\//_}.o
            all+=("$o")
            [[ -s $o && $o -nt $root/$f && $f != app/tests/* ]] && continue
            (
                cd "$root"
                if [[ $f == *.c ]]; then
                    "${CC:-cc}" -w "${flags[@]}" -I app/engine/addons/include -c "$f" -o "$o"
                else
                    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror "${flags[@]}" -I app/src -I app/src/jf -I app/src/seerr \
                        -I app/engine/addons/include -I app/engine/include -I app/engine/media/include -c "$f" -o "$o"
                fi
            ) || { rm -f "$o"; touch "$objects/$kind/failed"; } &
            while (( $(jobs -rp | wc -l) >= jobs )); do wait -n || true; done
        done
        wait
        [[ ! -e $objects/$kind/failed ]] || return 1
        "${CXX:-c++}" "${flags[@]}" "${all[@]}" -o "$build/$name-$kind" -lpthread
    done
}
