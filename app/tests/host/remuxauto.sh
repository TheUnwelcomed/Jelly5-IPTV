#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the automatic live remux's rule (src/live_remux.h) with ASan and
# UBSan: splices at given times, no console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-remuxauto.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g -O1 \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I "$root/app/src" "$root/app/tests/host/remuxauto_test.cpp" \
    -o "$build/remuxauto-test"
"$build/remuxauto-test"
