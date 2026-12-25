#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the themes (ui/theme.cpp and what lives in them): a good while of each (LONG=1:
# hours), the change from day to night, and a viewer who cannot decide; and a part of it once more
# with ASan and UBSan. No console or server needed.
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/places.sh"
build_test theme theme_test.cpp
"$build/theme-lives"
"$build/theme-checked" short
