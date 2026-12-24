#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of when what the screens show is asked for again (app/fresh.h) and of the
# server's LibraryChanged messages (app/remote.cpp), with ASan and UBSan; no console or
# server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-fresh.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
"${CC:-cc}" -g -O1 -w -fsanitize=address,undefined -I "$root/app/engine/addons/include" \
    -c "$root/app/engine/addons/src/cJSON.c" -o "$build/cJSON.o"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g -O1 \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I "$root/app/src" -I "$root/app/src/jf" -I "$root/app/engine/addons/include" -I "$root/app/engine/include" \
    -I "$root/app/engine/media/include" \
    "$root/app/src/app/remote.cpp" "$root/app/tests/host/fresh_test.cpp" "$build/cJSON.o" \
    -o "$build/fresh-test" -lpthread
"$build/fresh-test"
