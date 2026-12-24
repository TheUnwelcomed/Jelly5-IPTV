#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of a file read over one connection and over several, through FFmpeg's own
# demuxers (evo_stream_io.c, evo_file_io.c, evo_range_io.c), against a server of its own
# on this machine (rangeio_server.py). Needs FFmpeg's development files with OpenSSL and
# the mpeg2video and ac3 encoders, 6.0 or newer, from pkg-config or FFMPEG_DIR (an install
# prefix with static libraries), and python3: exits 77 without them. ASan and UBSan; TSAN=1
# checks the threads instead.
#
#   fileio.sh [mkv|mp4|ts]...   which containers (all three)
#   fileio.sh play              80 s of film at 40 Mbit/s in real time over a line that carries
#                               26 Mbit/s a connection (512 KB a round trip of 160 ms), over one
#                               connection and over several: how often each stops to buffer
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
here="$root/app/tests/host"
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-fileio.XXXXXX")
pids=()
stop() { for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill "$p" 2>/dev/null; done; wait 2>/dev/null || true; pids=(); }
trap 'stop; rm -rf -- "$build"' EXIT

static=()
if [[ -n "${FFMPEG_DIR:-}" ]]; then
    export PKG_CONFIG_PATH="$FFMPEG_DIR/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    static=(--static)
fi
libs="libavformat libavcodec libavutil"
# shellcheck disable=SC2086
if ! command -v pkg-config >/dev/null || ! pkg-config --exists $libs || ! pkg-config --atleast-version=60 libavformat ||
        ! command -v python3 >/dev/null || ! command -v openssl >/dev/null; then
    echo "fileio: not run (FFmpeg 6's development files, python3 or openssl are not on this machine)"
    exit 77
fi
# shellcheck disable=SC2086
read -ra cflags <<< "$(pkg-config --cflags $libs)"
# shellcheck disable=SC2086
read -ra ldlibs <<< "$(pkg-config "${static[@]}" --libs $libs)"
# evo_bt's lines, for the test to look at
printf '#pragma once\nvoid test_bt(const char *fmt, ...);\n#define evo_bt(...) test_bt(__VA_ARGS__)\n' > "$build/evo_boot_trace.h"
san=(-fsanitize=address,undefined)
[[ -n "${TSAN:-}" ]] && san=(-fsanitize=thread)
"${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-stringop-truncation -g -O1 "${san[@]}" -fno-omit-frame-pointer -DNUVIO_APP \
    -I "$build" -I "$root/app/engine/media/include" -I "$root/app/engine/include" "${cflags[@]}" \
    "$root/app/engine/media/src/evo_stream_io.c" "$root/app/engine/media/src/evo_file_io.c" \
    "$root/app/engine/media/src/evo_range_io.c" "$here/fileio_test.c" -o "$build/fileio-test" \
    "${ldlibs[@]}" -lssl -lcrypto -lpthread -lm
[[ "${1:-}" == play ]] || "$build/fileio-test" make "$build/film.mkv" "$build/film.mp4" "$build/film.ts"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=localhost \
    -keyout "$build/key.pem" -out "$build/cert.pem" >/dev/null 2>&1
rc=0
if [[ "${1:-}" == play ]]; then
    "$build/fileio-test" film 80 6.7 "$build/film.mkv"
    for many in 0 1; do
        python3 "$here/rangeio_server.py" --file "$build/film.mkv" --rtt 160 --window 524288 \
            --cert "$build/cert.pem" --key "$build/key.pem" > "$build/p$many" & pids+=($!)
        for _ in $(seq 100); do [[ -s "$build/p$many" ]] && break; sleep 0.05; done
        "$build/fileio-test" play "https://127.0.0.1:$(head -1 "$build/p$many")/ok?static=true" 41900000 $many "${@:2}" \
            > "$build/play$many" & players[many]=$!
    done
    wait "${players[@]}" || rc=1
    echo "over one connection:"; cat "$build/play0"
    echo "over several:"; cat "$build/play1"
    exit $rc
fi
for kind in "${@:-mkv mp4 ts}"; do
    for one in $kind; do
        python3 "$here/rangeio_server.py" --file "$build/film.$one" > "$build/http" & pids+=($!)
        python3 "$here/rangeio_server.py" --file "$build/film.$one" --rtt 5 --cert "$build/cert.pem" --key "$build/key.pem" > "$build/https" & pids+=($!)
        for f in http https; do
            for _ in $(seq 100); do [[ -s "$build/$f" ]] && break; sleep 0.05; done
        done
        "$build/fileio-test" run "$build/film.$one" "$(head -1 "$build/http")" "$(head -1 "$build/https")" || rc=1
        stop
    done
done
exit $rc
