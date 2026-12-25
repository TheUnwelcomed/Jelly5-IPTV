#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of what the screens do when they are left alone (ui/adrift.h), of the game in one of them,
# of the evenings (ui/adrift_evening.cpp), and of what there is to see while something is on its way
# (ui/waiting.h): every scene several times over (LONG=1: many), and a part of it once more with ASan
# and UBSan. No console or server needed.
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/places.sh"
build_test adrift adrift_test.cpp "$ui"/adrift{,_props,_scenes,_golden,_rooms,_arcade,_evening}.cpp "$ui"/{jelly,smack,waiting}.cpp
"$build/adrift-lives"
"$build/adrift-checked" short
