#!/usr/bin/env bash
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Host test of those who live behind the pages (ui/friends.h, ui/medusa.h): what is kept of them,
# how often the rare ones come, and every kind there is, swimming; and a part of it once more with
# ASan and UBSan. No console or server needed.
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/places.sh"
build_test friends friends_test.cpp
"$build/friends-lives"
"$build/friends-checked" short
