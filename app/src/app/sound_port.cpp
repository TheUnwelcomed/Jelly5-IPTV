/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_SOUND_V1: see sound_port.h.
 */
#include "app/sound_port.h"
#include "app/spawn.h"
#include "evo_boot_trace.h"
#include "jelly5_bitstream.h"
#include "ui/sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <unistd.h>

extern "C" {
int sceAudioOutInit(void);
int sceAudioOutOpen(int user, int type, int index, unsigned int frames, unsigned int rate, unsigned int format);
int sceAudioOutOutput(int handle, const void *samples);
int sceAudioOutClose(int handle);
}

namespace sound_port {
namespace {

constexpr int kFrames = 512;            /* at a time: about a hundredth of a second */
constexpr int kFloat = 4, kShort = 1;   /* two channels, 32 bits of float or 16 of integer */

std::atomic<int> s_quiet{0};
std::atomic<bool> s_open{false}, s_started{false};

void run()
{
    alignas(64) static float out[2 * kFrames];
    alignas(64) static int16_t small[2 * kFrames];
    int handle = -1, waits = 0;
    bool is_float = true;
    sceAudioOutInit();
    for (;;) {
        if (handle < 1) {
            if (s_quiet > 0 || !ui::sound::wanted() || waits > 0) {
                waits -= waits > 0;
                usleep(12 * 1000);
                continue;
            }
            jelly5_bs_settle();         /* (right after a bitstream the receiver needs a moment) */
            s_open = true;              /* (said before it is so: who is told that it is closed can rely on it) */
            if (s_quiet > 0) {
                s_open = false;
                continue;
            }
            is_float = true;
            handle = sceAudioOutOpen(0xFF, 0, 0, kFrames, 48000, kFloat);
            if (handle < 1) {
                is_float = false;
                handle = sceAudioOutOpen(0xFF, 0, 0, kFrames, 48000, kShort);
            }
            if (handle < 1) {           /* somebody else has it, or there is none: again in a while */
                evo_bt("jelly5: no port for the sound of the menus (0x%08x)", (unsigned)handle);
                s_open = false;
                waits = 400;
                continue;
            }
        }
        const bool ends = s_quiet > 0 || !ui::sound::wanted();
        ui::sound::render(out, kFrames);
        if (is_float) {
            sceAudioOutOutput(handle, out);
        } else {
            for (int i = 0; i < 2 * kFrames; i++)
                small[i] = (int16_t)std::lround(32000 * std::max(-1.f, std::min(1.f, out[i])));
            sceAudioOutOutput(handle, small);
        }
        static int left = 0;            /* (so many more, until it has faded) */
        left = ends ? left + 1 : 0;
        if (ends && (left > (s_quiet > 0 ? 5 : 900) || (s_quiet <= 0 && ui::sound::silent()))) {      /* (64 ms are enough to fade) */
            sceAudioOutOutput(handle, nullptr);     /* what is on its way is heard out */
            sceAudioOutClose(handle);
            handle = -1, left = 0;
            s_open = false;
        }
    }
}

} // namespace

void start()
{
    if (s_started.exchange(true))
        return;
    if (!jelly5::spawn(run))
        evo_bt("jelly5: no thread for the sound of the menus");
}

void quiet()
{
    s_quiet++;
    ui::sound::hush(true);
    for (int i = 0; i < 100 && s_open; i++)
        usleep(4 * 1000);
}

void over()
{
    if (--s_quiet <= 0)
        ui::sound::hush(false);
}

} // namespace sound_port
