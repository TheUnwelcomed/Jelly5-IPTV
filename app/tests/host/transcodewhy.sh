#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of why the server converts a title, in words (app/transcode_why.cpp), with
# ASan and UBSan, and that English has every line of it; no console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-transcodewhy.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g -O1 \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I "$root/app/src" "$root/app/src/app/transcode_why.cpp" "$root/app/tests/host/transcodewhy_test.cpp" \
    -o "$build/transcodewhy-test"
missing=0
while IFS= read -r text; do
    grep -qF -- "{\"$text\", \"" "$root/app/src/app/i18n.cpp" || { echo "FAIL: no English for \"$text\""; missing=1; }
done < <(grep -o 'T("[^"]*")' "$root/app/src/app/transcode_why.cpp" | sed 's/^T("//; s/")$//' | sort -u)
"$build/transcodewhy-test"
exit $missing
