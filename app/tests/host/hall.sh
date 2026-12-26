#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the cinema of Atlantis in PS VR2 (ui/hall.h, ui/company.h): the file of what is where,
# whole and damaged; what each eye is shown, wherever the head is; the lights; and those who are there,
# for half an hour. A part of it once more with ASan and UBSan. No console, headset or server needed.
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/places.sh"
cd "$root"
export HALL_TEST=1
build_test hall hall_test.cpp "$ui"/jelly.cpp
"$build/hall-lives"
"$build/hall-checked" short
