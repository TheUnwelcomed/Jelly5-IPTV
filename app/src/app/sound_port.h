/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_SOUND_V1: from ui/sound.h to the console's speakers. It has them only while there is
 * something to be heard, and never while anything plays: the player closes it before it opens its own.
 */
#pragma once

namespace sound_port {

/* Once, when the app is up. */
void start();
/* Something is about to play: it fades, its port is closed, and only then does this return: after some
 * 80 ms if there was anything to be heard, else at once, and never later than after 0.4 s. As often as
 * quiet() was called, over() has to be. */
void quiet();
void over();
struct Quiet {
    Quiet() { quiet(); }
    ~Quiet() { over(); }
    Quiet(const Quiet &) = delete;
    Quiet &operator=(const Quiet &) = delete;
};

} // namespace sound_port
