/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_HALL_V1: hall.h: where the hall meets the rest of the app: whether it is wanted, and what is on its
 * screen while there is no film.
 */
#include "app/settings.h"
#include "evo_boot_trace.h"
#include "gfx/art.h"
#include "gfx/gfx.h"
#include "jelly5_vr.h"
#include "ui/anim.h"
#include "ui/cinema.h"
#include "ui/hall.h"
#include "ui/screen.h"
#include "ui/theme.h"

namespace ui {
namespace hall {

static Programme s_programme(1920, 1080);
static Anim s_read, s_words;            /* 1: there is a page before it to read; and it is about what the screen shows */

void frame(float dt, bool film, bool page, float asleep, bool still)
{
    static float rested = 0;            /* (a short pause changes nothing) */
    rested = film && still ? rested + dt : 0;
    Now n;
    n.now = art::now(), n.dt = dt;
    n.wanted = jelly5_vr_active() && settings::get().local.vr_room == 1;
    n.film = film, n.page = page, n.asleep = asleep, n.rests = rested > 2.5f;
    for (int i = 0; i < 3; i++)
        n.screen[i] = s_programme.light((float)i / 2);
    /* (A title is no film: they stay up. And they go down only a little for the house's own.) */
    n.lamps = 0.66f + 0.34f * (s_programme.house() + (1 - s_programme.house()) * s_programme.titled());
    s_read.to(page && asleep < 0.5f ? 1.f : 0.f), s_read.step(dt, 4.f);
    tick(n);
    gfx::vr_pane(on() ? 0xb80f0c12u : 0);
    if (const char *line = news())
        evo_bt("%s", line);
}

void show(double now, float dt)
{
    World::See s = theme::seen();
    s.now = now, s.dt = dt;
    s_programme.live(s);
    const float x0 = -gfx::margin_x(), y0 = -gfx::margin_y(), x1 = gfx::W - x0, y1 = gfx::H - y0;
    const gfx::Point corner[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    gfx::push_plain();
    s_programme.draw(s, corner);
    /* A title's words float before its picture, on the left and low down: it is darker there, as on the TV.
     * Behind rows and rows of posters all of it is. */
    s_words.to(s.title && s.title->words ? 1.f : 0.f), s_words.step(dt, 5.f);
    const float read = smoothstep(s_read.value), a = read * s_programme.titled() * s_words.value, w = x1 - x0, h = y1 - y0;
    gfx::fill({x0, y0, w, h}, alpha(0xff000000u, read * (s_programme.titled() * 0.50f * (1 - s_words.value) + (1 - s_programme.titled()) * 0.30f)));
    if (a > 0.01f) {
        gfx::fill_hgradient({x0, y0, 0.30f * w, h}, alpha(0xff000000u, 0.62f * a), alpha(0xff000000u, 0.46f * a));
        gfx::fill_hgradient({x0 + 0.30f * w, y0, 0.32f * w, h}, alpha(0xff000000u, 0.46f * a), 0);
        gfx::fill_vgradient({x0, y0 + 0.45f * h, w, 0.55f * h}, 0, alpha(0xff000000u, 0.55f * a));
    }
    gfx::pop_plain();
    gfx::vr_world();
}

} // namespace hall
} // namespace ui
