#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the server's Unwelcomed Search as Jelly5 asks it (jf/indexers.cpp), against
# answers in memory, with ASan and UBSan, and that English has every text of its sheet; no
# console or server needed.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/jelly5-indexers.XXXXXX")
trap 'rm -rf -- "$build"' EXIT
san=(-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
"${CC:-cc}" "${san[@]}" -c "$root/app/engine/addons/src/cJSON.c" -I "$root/app/engine/addons/include" -o "$build/cJSON.o"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror "${san[@]}" -I "$root/app/src/jf" -I "$root/app/engine/addons/include" \
    -c "$root/app/src/jf/indexers.cpp" -o "$build/indexers.o"
"${CXX:-c++}" -std=c++17 -Wall "${san[@]}" -I "$root/app/src/jf" -I "$root/app/engine/addons/include" \
    "$root/app/src/jf/jf_client.cpp" "$root/app/tests/host/indexers_test.cpp" "$build/indexers.o" "$build/cJSON.o" \
    -o "$build/indexers-test"
missing=0
while IFS= read -r text; do
    grep -qF -- "{\"$text\", \"" "$root/app/src/app/i18n.cpp" ||
        grep -qF -- "{\"$text\"," "$root/app/src/app/i18n.cpp" || { echo "FAIL: no English for \"$text\""; missing=1; }
done < <(grep -oE '\bT\("[^"]*"\)' "$root/app/src/ui/indexer_sheet.cpp" | sed 's/^T("//; s/")$//' |
         sed 's/\\xC2\\xAB/«/g; s/\\xC2\\xBB/»/g; s/\\xE2\\x80\\xA6/…/g' | sort -u)
"$build/indexers-test"
exit $missing
