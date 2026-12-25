#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of the music and the sounds of the menus (ui/sound.h), as numbers: nobody has to listen;
# and a part of it once more with ASan and UBSan. No console or server needed.
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/places.sh"
build_test sound sound_test.cpp
"$build/sound-lives"
"$build/sound-checked" short
