/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Settings. Audio/subtitle languages, subtitle mode and autoplay live on the
 * Jellyfin account (so every client agrees); the console-side ones (quality
 * cap, what to do at intros, credits and other segments, language, subtitle look) live in
 * /download0/jelly5/settings.json. The quality cap is kept per server (the
 * network to a server at home and one far away are not alike): max_mbps is
 * the current server's (use_server).
 */
#pragma once

#include "app/segments.h"
#include "jf/jf_client.h"

#include <functional>
#include <string>

namespace settings {

struct Local {
    int max_mbps = 0;            /* the current server's; 0 = no cap (direct play whatever the network allows) */
    std::string max_mbps_for;    /* the server max_mbps is (use_server); a copy for another is not saved as this one's */
    /* Per segment type (segments::Type): segments::Action. Older settings had only
     * "autoSkipIntro": on, the intro is skipped; off, asked about. */
    int segment[segments::TypeCount] = {segments::default_action(segments::Intro), segments::default_action(segments::Outro),
                                        segments::default_action(segments::Recap), segments::default_action(segments::Preview),
                                        segments::default_action(segments::Commercial)};
    int still_watching = 0;      /* "Spør om du fortsatt ser på": 0 off, 1 after 3 episodes, 2 after 2 hours */
    int language = 0;            /* i18n::Choice: 0 follow the PS5, 1 Norsk, 2 English */
    /* How text subtitles look (set in Innstillinger or in the player). */
    int sub_size = 100;          /* % */
    float sub_offset = 0;        /* % of the height, lift from the bottom */
    float sub_background = 0;    /* 0..1 box behind the text */
    bool sub_outline = true;
    bool refresh_120 = true;
    bool vr_ambilight = true;    /* PS VR2: the room lit by the picture's edges */
    int vr_film_size = 1;        /* PS VR2: a film's screen, 0 Liten 48, 1 Middels 64, 2 Stor 80, 3 Kino 96 degrees */
    bool vr_curved = true;       /* PS VR2: a curved screen (else flat) */
    bool vr_auto = true;         /* PS VR2: into VR when the headset goes on, back to the TV when it comes off */
    int vr_room = 1;             /* Jelly5-IPTV, JELLY5_HALL_V1: PS VR2: 0 the dim room, 1 the cinema of Atlantis (ui/hall.h) */
    int vr_softness = 1;         /* PS VR2: 0 Skarp, 1 Balansert, 2 Rolig (thin lines steady as the head moves) */
    bool home_posters = false;   /* Home's library rows as portrait posters (Latest, Recommended, genres, My List) */
    int upscale = 0;             /* EVO_AGC_UPSCALE_*: 0 off, 1 Skarp (FSR 1), 2 AI (Anime4K); video smaller than the screen, SDR only */
    int buffer_s = 30;           /* how far ahead a network stream reads (settings::kBufferChoices); memory caps it too */
    bool many_connections = true;   /* Jelly5-IPTV, JELLY5_MANYCONN_V1: a file one connection is too slow for is read over several (evo_file_io.h) */
    /* Jelly5-IPTV, JELLY5_QUICKSTART_V1: the server that was so the last time, what the file there
     * played at and what one connection brought (Mbit/s), and how many it came to (evo_file_io_recall). */
    std::string far_server;
    double far_file_mbps = 0, far_one_mbps = 0;
    int far_connections = 0;
    int audio_delay_ms = 0;      /* the sound system's delay: the picture waits this long (A/V sync) */
    bool night_mode = false;     /* compress loud and quiet together, dialogue lifted */
    bool hdmi_bitstream = false; /* Dolby Digital (Plus) and DTS to the TV/receiver undecoded (jelly5_bitstream) */
    bool theme_music = true;     /* a title's theme song, quietly, on its page */
    bool ask_version = false;    /* Play on the page of a title with several versions: the list of them first (off: the best plays) */
    bool check_updates = false;  /* opt-in: ask GitHub for a newer release at start */
    int live_remux_mode = 0;     /* Jelly5-IPTV: a channel as the server's HLS, its video copied (remux): 0 off, 1 when it keeps reconnecting, 2 always */
    int live_hold_s = 0;         /* Jelly5-IPTV: how much of a channel is held before it starts (settings::kLiveHoldChoices; live_cushion.h); 0 off */
    /* Jelly5-IPTV, JELLY5_THEMES_V1: ui/theme.h has what each means (theme::Choice). */
    int theme_day = 0, theme_night = 1, theme_when = 0, theme_from = 20 * 60, theme_to = 7 * 60;
    int theme_neon = 0, theme_life = 1, theme_mood = 1;
    bool theme_dim = true, theme_tube = false, theme_light_bar = true;
    int theme_season = 0;        /* ui::theme::Season: by the date, one of them, or none */
    std::string theme_sign;
    int theme_blocks = 1;        /* Jelly5-IPTV, JELLY5_ROOM_V1: how large the posters are in one: 0 as ever .. 2 small */
    int menu_music = 2, menu_sounds = 2; /* Jelly5-IPTV, JELLY5_SOUND_V1: 0 off .. 3 high (ui/sound.h) */
    int idle_minutes = 5;        /* Jelly5-IPTV, JELLY5_ADRIFT_V1: so long without a button, and the page goes adrift; 0 never */
    int arcade_best = 0;         /* the game in ui/adrift_arcade.cpp: the best score, */
    bool arcade_best_viewer = false;     /* and whether a viewer has it */
    bool diag_log = true;        /* Jelly5-IPTV, diagnostic builds: the log in /data/evoplayer (Diagnostikk) */
    int late_skip_mode = 1;      /* Jelly5-IPTV, diagnostic builds: the late-picture skip, 0 off, 1 live TV only, 2 every stream */     /* the display at 120 Hz when it can (smoother menus, 24p without judder) */
};

/* Innstillinger: Buffer, in seconds. */
constexpr int kBufferChoices[] = {30, 60, 120, 300};
/* Innstillinger, Direkte-TV: Direkte-TV-buffer, in seconds (0: off). Jelly5-IPTV, JELLY5_LIVEHOLD_V1. */
constexpr int kLiveHoldChoices[] = {0, 6, 12, 18, 24, 30};

struct All {
    Local local;
    jf::UserPrefs server;
};

/* The current settings (thread-safe copy). */
All get();
void load_local();
/* Saves the console's settings; max_mbps for the current server. */
void set_local(const Local &l);
/* The server signed in to (its Id, else its address): its quality cap from now on. */
void use_server(const std::string &key);
/* Reads the account's preferences (after sign-in); dropped unless current() still
 * says this account is the one in use. */
void load_server(jf::Client &c, const std::function<bool()> &current);
/* Changes the account's preferences (written in the background, once they were
 * read from this account: before that, on the console only). */
void set_server(jf::Client &c, const jf::UserPrefs &p);

} // namespace settings
