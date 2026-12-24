#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the reader that fetches a file over several connections
# (engine/media/src/evo_range_io.c), against a server of its own on this machine that
# is a round trip away (rangeio_server.py). With ASan and UBSan; TSAN=1 checks the
# threads instead. Needs OpenSSL's headers and python3: exits 77 without them.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
here="$root/app/tests/host"
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-rangeio.XXXXXX")
pids=()
trap 'for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill "$p" 2>/dev/null; done; rm -rf -- "$build"' EXIT

cc="${CC:-cc}"
if ! printf '#include <openssl/ssl.h>\nint main(void){return SSL_CTX_new(TLS_client_method()) == 0;}\n' |
        "$cc" -x c - -o "$build/have-ssl" -lssl -lcrypto >/dev/null 2>&1; then
    echo "rangeio: not run (OpenSSL's headers are not on this machine)"
    exit 77
fi
command -v python3 >/dev/null && command -v openssl >/dev/null || { echo "rangeio: not run (python3 or openssl is missing)"; exit 77; }

san=(-fsanitize=address,undefined)
[[ -n "${TSAN:-}" ]] && san=(-fsanitize=thread)
"$cc" -std=gnu11 -Wall -Wextra -Werror -g -O1 "${san[@]}" -fno-omit-frame-pointer \
    -I "$root/app/engine/media/include" "$root/app/engine/media/src/evo_range_io.c" \
    "$here/rangeio_test.c" -o "$build/rangeio-test" -lssl -lcrypto -lpthread

bytes=48000123
"$build/rangeio-test" make "$build/file" "$bytes"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=localhost \
    -keyout "$build/key.pem" -out "$build/cert.pem" >/dev/null 2>&1
python3 "$here/rangeio_server.py" --file "$build/file" > "$build/http" & pids+=($!)
python3 "$here/rangeio_server.py" --file "$build/file" --rtt 5 --cert "$build/cert.pem" --key "$build/key.pem" > "$build/https" & pids+=($!)
for f in http https; do
    for _ in $(seq 100); do [[ -s "$build/$f" ]] && break; sleep 0.05; done
done
"$build/rangeio-test" run "$bytes" "$(head -1 "$build/http")" "$(head -1 "$build/https")"
