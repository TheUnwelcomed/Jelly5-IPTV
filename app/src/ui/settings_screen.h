/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Settings, opened from the avatar in the top bar: account (switch user,
 * sign out), playback (quality cap, audio and subtitle language, subtitle
 * mode, autoplay, what to do at each kind of segment: intro, credits ...), Seerr (on, its address, how it
 * signs in, the session, where its pictures come from, a connection test), the server, and
 * about. A list in the Apple TV style: value on the right, Left/Right or
 * Cross changes it. Seerr's rows other than "on" show only when it is on.
 */
#pragma once

#include "ui/screen.h"

#include <string>
#include <vector>

namespace ui {

class SettingsScreen : public Screen {
public:
    enum Row {
        SwitchUser, SignOut,
        Quality, Version, Upscale, Buffer, Connections, AudioLang, SubMode, SubLang, SubSize, SubBackground, Autoplay, StillWatching, AudioDelay, NightMode, Bitstream,
        ThemeMusic,
        SkipIntro, SkipOutro, SkipRecap, SkipPreview, SkipCommercial,   /* "Hopp over": in segments::Type order */
        LiveRemux, LiveHold, LateSkip,   /* Jelly5-IPTV: "Direkte-TV" */
        SeerrOn, SeerrUrl, SeerrAuth, SeerrAccount, SeerrImages, SeerrTest,
        Themes,   /* Jelly5-IPTV, JELLY5_THEMES_V1 */
        AppLanguage, HomePosters, Refresh, VrAuto, VrRoom, VrAmbilight, VrSoftness, Updates, Together, ServerInfo,
        DiagLog, DiagMark, DiagClear,   /* Jelly5-IPTV: "Diagnostikk", a diagnostic build only */
        About, RowCount
    };
    explicit SettingsScreen(jf::Client &client) : m_client(client) {}
    ~SettingsScreen() override;   /* the keyboard's callback points here */

    void set_server_info(const std::string &name, const std::string &version)
    {
        m_server_name = name;
        m_server_version = version;
    }
    void activate() override;
    Action input(uint32_t pressed) override;
    void draw(double now, float dt) override;
    bool animating() const override { return m_animating; }
    float nav_alpha() const override { return m_scroll.value < 1.f ? 1.f : 0.f; }

private:
    void change(Row r, int dir);
    std::string value(Row r) const;
    bool shown(int r) const;
    void seerr_account();            /* Cross on the Seerr account: sign in or out */

    std::string m_seerr_email;       /* a local Seerr account: the e-mail, then the password */
    bool m_want_password = false;
    bool m_signout_armed = false;    /* Seerr's account row: the first ✕ asks, the second signs out */
    int m_marks = 0;                 /* Jelly5-IPTV: marks put in the diagnostic log */
    int m_cleared = 0;               /* Jelly5-IPTV: the log was just emptied (1), or could not be (-1) */

    jf::Client &m_client;
    int m_row = 0;
    Anim m_scroll;
    Lifts m_lifts;
    Drop m_drop;                        /* the focus */
    bool m_animating = false;
    std::string m_server_name, m_server_version;
};

} // namespace ui
