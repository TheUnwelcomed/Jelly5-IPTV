#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of JELLY5_VDECROOM_V1 (evo_vdec_native.c): a 4K decoder gets its memory at every
# playback of an evening, with the console's memory and decoder calls played by the test.
# Needs FFmpeg's development files, from pkg-config or FFMPEG_DIR: exits 77 without them.
# ASan and UBSan.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-vdecroom.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
static=()
if [[ -n "${FFMPEG_DIR:-}" ]]; then
    export PKG_CONFIG_PATH="$FFMPEG_DIR/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    static=(--static)
fi
libs="libavcodec libavutil"
# shellcheck disable=SC2086
if ! command -v pkg-config >/dev/null || ! pkg-config --exists $libs || ! pkg-config --atleast-version=60 libavcodec; then
    echo "vdecroom: not run (FFmpeg 6's development files are not on this machine)"
    exit 77
fi
# shellcheck disable=SC2086
read -ra cflags <<< "$(pkg-config --cflags $libs)"
# shellcheck disable=SC2086
read -ra ldlibs <<< "$(pkg-config "${static[@]}" --libs $libs)"
"${CC:-cc}" -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-deprecated-declarations -g -O1 \
    -fsanitize=address,undefined -fno-omit-frame-pointer -DEVO_APP_MODULE \
    -I "$root/app/engine/media/include" -I "$root/app/engine/media/src" -I "$root/app/engine/include" \
    -I "$root/app/engine/pp/include" -I "$root/app/engine/core/include" -I "$root/app/src" "${cflags[@]}" \
    "$root/app/engine/media/src/evo_vdec_native.c" "$root/app/tests/host/vdecroom_test.c" -o "$build/vdecroom-test" \
    "${ldlibs[@]}" -lpthread -lm
"$build/vdecroom-test"
