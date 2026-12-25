/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_WAITING_V1: what there is to see while a channel or a film is on its way. A
 * channel takes the server a few seconds to open; they were a black screen with three dots. Now they
 * belong to the theme: the cinema's curtain is down with the channel's sign on it, the jellyfish at the
 * drowned station turns the aerial of an old set until the picture comes through, the arcade builds it
 * out of square dots, and down in the deep somebody comes up with a light.
 *
 * Nothing waits for it. As soon as there is a picture it is shown, under what is left of this, which
 * goes away in the theme's own way.
 */
#pragma once

#include <functional>
#include <string>

namespace ui {
namespace waiting {

struct What {
    std::string id;                     /* whose; another one begins anew */
    std::string name;                   /* a channel's, with its number; a title's is on its picture */
    std::string program;                /* what is on there now */
    std::string picture, hash;          /* of that: a wide one */
    std::string logo;
    bool live = false;
};

/* It is on its way; the same one again: it goes on, with what is known of it now. */
void begin(const What &w);
/* A channel, by the guide. */
What channel(const std::string &id, const std::string &fallback_name);
/* One frame of it, over what is there. come: there is a picture to see under it. */
void draw(bool come);
/* The picture has stopped, and will go on in a moment: one of them swims round where dots did. */
void draw_pause(double now, float dt, float a);
/* There is something of it to be seen still. */
bool on();
void end();
/* That is done on a thread of its own, and frames of it are drawn until it is; it returns then. Where
 * nothing has begun (music behind the menus) it is only done. */
void meanwhile(const std::function<void()> &job);

} // namespace waiting
} // namespace ui
