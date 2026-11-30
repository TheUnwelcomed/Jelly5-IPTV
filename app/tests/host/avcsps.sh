#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the H.264 SPS reader (evo_avc_sps.h) with ASan and UBSan; no
# console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-avcsps.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
"${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -g -O1 \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I "$root/app/engine/media/include" "$root/app/tests/host/avcsps_test.c" \
    -o "$build/avcsps-test"
"$build/avcsps-test"
