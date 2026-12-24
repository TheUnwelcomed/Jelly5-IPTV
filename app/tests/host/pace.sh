#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the pictures' own refreshes (JELLY5_PACE_V1: app/engine/pp/src/pp_pace.c and what
# uses it in pp_playback.c and pp_clock.c). Needs a C compiler only. ASan and UBSan; TSAN=1 checks
# the threads instead.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-pace.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
san=(-fsanitize=address,undefined)
[[ -n "${TSAN:-}" ]] && san=(-fsanitize=thread)
"${CC:-cc}" -std=gnu11 -Wall -Wextra -g -O2 "${san[@]}" -fno-omit-frame-pointer \
    -I "$root/app/engine/pp/include" -I "$root/app/engine/include" -I "$root/app/engine/media/include" \
    "$root/app/engine/pp/src/pp_pace.c" "$root/app/engine/pp/src/pp_clock.c" "$root/app/engine/pp/src/pp_playback.c" \
    "$root/app/tests/host/pace_test.c" -o "$build/pace-test" -lpthread -lm
"$build/pace-test"
