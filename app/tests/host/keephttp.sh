#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the app's own requests over kept connections (app/src/keep_http.c), against a
# server of its own on this machine (keephttp_server.py). Needs a C compiler, OpenSSL's and zlib's
# development files, python3 and openssl: exits 77 without them. ASan and UBSan; TSAN=1 checks the
# threads instead.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
here="$root/app/tests/host"
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-keephttp.XXXXXX")
pids=()
trap 'for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill "$p" 2>/dev/null; done; wait 2>/dev/null || true; rm -rf -- "$build"' EXIT
cc=${CC:-cc}
if ! printf '#include <openssl/ssl.h>\n#include <zlib.h>\nint main(void){return !SSL_CTX_new(TLS_client_method());}\n' |
        "$cc" -x c - -o "$build/have" -lssl -lcrypto -lz 2>/dev/null ||
        ! command -v python3 >/dev/null || ! command -v openssl >/dev/null; then
    echo "keephttp: not run (OpenSSL's or zlib's development files, python3 or openssl are missing)"
    exit 77
fi
san=(-fsanitize=address,undefined)
[[ -n "${TSAN:-}" ]] && san=(-fsanitize=thread)
"$cc" -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Werror -g -O1 "${san[@]}" -fno-omit-frame-pointer \
    -I "$root/app/src" "$root/app/src/keep_http.c" "$here/keephttp_test.c" -o "$build/keephttp-test" \
    -lssl -lcrypto -lz -lpthread
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=localhost \
    -keyout "$build/key.pem" -out "$build/cert.pem" >/dev/null 2>&1
python3 "$here/keephttp_server.py" > "$build/http" & pids+=($!)
python3 "$here/keephttp_server.py" --cert "$build/cert.pem" --key "$build/key.pem" > "$build/https" & pids+=($!)
for f in http https; do
    for _ in $(seq 100); do [[ -s "$build/$f" ]] && break; sleep 0.05; done
done
at=("http://127.0.0.1:$(cat "$build/http")" "https://127.0.0.1:$(cat "$build/https")")
"$build/keephttp-test" "${at[@]}"
# as the console's build is made (the sanitizers have frames of their own)
"$cc" -std=gnu11 -D_GNU_SOURCE -O2 -I "$root/app/src" "$root/app/src/keep_http.c" "$here/keephttp_test.c" \
    -o "$build/keephttp-stack" -lssl -lcrypto -lz -lpthread
"$build/keephttp-stack" --stack "${at[@]}"
