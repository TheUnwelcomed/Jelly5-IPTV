/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "app/settings.h"
#include "app/i18n.h"
#include "app/spawn.h"
#include "jf/json_num.h"

#include <algorithm>

#include "evo_boot_trace.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <sys/stat.h>
#include <thread>

extern "C" {
#include "cJSON.h"
}

namespace settings {
namespace {

constexpr const char *kFile = "/download0/jelly5/settings.json";
std::mutex s_lock;
All s_all;
/* Quality caps per server; a server without one gets the cap kept from before
 * they were per server (the old "maxMbps"), so an update changes nothing. */
std::map<std::string, int> s_quality;
int s_quality_default = 0;
std::string s_server;
/* Saving to the server reads the whole configuration and posts it back: one save
 * at a time, and only the latest change, so an older one cannot land last. */
std::mutex s_save_lock;
std::atomic<unsigned> s_save_gen{0};
/* The account s_all.server was read from (null: not read yet, or it failed).
 * Only its client writes them back: before that they are the defaults, not
 * the account's, and set_prefs would put all of them on its server. */
const jf::Client *s_prefs_of = nullptr;

} // namespace

All get()
{
    std::lock_guard<std::mutex> g(s_lock);
    return s_all;
}

void load_local()
{
    std::string body;
    if (FILE *f = std::fopen(kFile, "rb")) {
        char buf[1024];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
            body.append(buf, n);
        std::fclose(f);
    }
    cJSON *j = cJSON_Parse(body.c_str());
    if (!j)
        return;
    std::lock_guard<std::mutex> g(s_lock);
    /* cJSON_GetNumberValue gives NaN for a missing key: to_int makes it 0. */
    s_quality_default =
        std::max(0, jf::to_int<int>(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "maxMbps"))));
    s_quality.clear();
    const cJSON *q;
    cJSON_ArrayForEach(q, cJSON_GetObjectItemCaseSensitive(j, "maxMbpsByServer"))
        if (q->string && cJSON_IsNumber(q))
            s_quality[q->string] = std::max(0, jf::to_int<int>(q->valuedouble));
    auto at = s_quality.find(s_server);
    s_all.local.max_mbps = at != s_quality.end() ? at->second : s_quality_default;
    s_all.local.max_mbps_for = s_server;
    /* Each segment type's choice; missing (older settings): the default, or what
     * the old "autoSkipIntro" switch did (on: every segment with a skip button,
     * intro, recap and preview, was skipped). */
    {
        const cJSON *seg = cJSON_GetObjectItemCaseSensitive(j, "segments");
        const bool old_auto = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "autoSkipIntro"));
        for (int t = 0; t < segments::TypeCount; t++) {
            int a = segments::migrated_action(t, old_auto);
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(seg, segments::key_of(t));
            if (cJSON_IsString(v))
                a = segments::action_of(v->valuestring, a);
            s_all.local.segment[t] = a;
        }
    }
    /* Missing (older settings) or unknown: off. */
    s_all.local.still_watching =
        jf::to_int<int>(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "stillWatching")));
    if (s_all.local.still_watching < 0 || s_all.local.still_watching > 2)
        s_all.local.still_watching = 0;
    s_all.local.language = jf::to_int<int>(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "language")));
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "nightMode"))
        s_all.local.night_mode = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "hdmiBitstream"))
        s_all.local.hdmi_bitstream = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "themeMusic"))
        s_all.local.theme_music = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "askVersion"))
        s_all.local.ask_version = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "checkUpdates"))
        s_all.local.check_updates = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "manyConnections"))   /* Jelly5-IPTV, JELLY5_MANYCONN_V1 */
        s_all.local.many_connections = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "farServer")) {   /* Jelly5-IPTV, JELLY5_QUICKSTART_V1 */
        const cJSON *u = cJSON_GetObjectItemCaseSensitive(v, "server");
        const auto number = [&](const char *name) {
            const double d = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(v, name));
            return d > 0 && d < 1e5 ? d : 0;   /* (a missing one is NaN) */
        };
        if (cJSON_IsString(u) && number("file") > 0) {
            s_all.local.far_server = u->valuestring;
            s_all.local.far_file_mbps = number("file");
            s_all.local.far_one_mbps = number("one");
            s_all.local.far_connections = (int)std::min(64.0, number("connections"));
        }
    }
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "liveRemux")) {   /* Jelly5-IPTV (6c9c47b: true, always) */
        const int m = cJSON_IsBool(v) ? (cJSON_IsTrue(v) ? 2 : 0) : jf::to_int<int>(cJSON_GetNumberValue(v));
        s_all.local.live_remux_mode = m >= 0 && m <= 2 ? m : 0;
    }
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "liveHoldSeconds")) {   /* Jelly5-IPTV, JELLY5_LIVEHOLD_V1 */
        const int h = jf::to_int<int>(cJSON_GetNumberValue(v));
        for (int c : kLiveHoldChoices)   /* (missing or not a choice: the default) */
            if (c == h)
                s_all.local.live_hold_s = c;
    }
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "diagLog"))   /* Jelly5-IPTV */
        s_all.local.diag_log = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "lateSkipMode")) {
        const int m = jf::to_int<int>(cJSON_GetNumberValue(v));
        s_all.local.late_skip_mode = m >= 0 && m <= 2 ? m : 1;
    }
    const int delay = jf::to_int<int>(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "audioDelayMs")));
    s_all.local.audio_delay_ms = std::max(-500, std::min(500, delay));
    s_all.local.upscale = jf::to_int<int>(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "upscale")));
    if (s_all.local.upscale < 0 || s_all.local.upscale > 2)
        s_all.local.upscale = 0;
    const int buffer = jf::to_int<int>(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "bufferSeconds")));
    s_all.local.buffer_s = 30;   /* (missing or not a choice: the old fixed 30 s) */
    for (int c : kBufferChoices)
        if (c == buffer)
            s_all.local.buffer_s = c;
    if (const cJSON *hz = cJSON_GetObjectItemCaseSensitive(j, "refresh120"))
        s_all.local.refresh_120 = cJSON_IsTrue(hz);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "vrAmbilight"))
        s_all.local.vr_ambilight = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "vrFilmSize"))
        s_all.local.vr_film_size = std::clamp(jf::to_int<int>(cJSON_GetNumberValue(v)), 0, 3);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "vrCurved"))
        s_all.local.vr_curved = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "vrAuto"))
        s_all.local.vr_auto = cJSON_IsTrue(v);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "vrRoom"); cJSON_IsNumber(v))
        s_all.local.vr_room = std::clamp(jf::to_int<int>(cJSON_GetNumberValue(v)), 0, 1);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "vrSoftness"))
        s_all.local.vr_softness = std::clamp(jf::to_int<int>(cJSON_GetNumberValue(v)), 0, 2);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "homePosters"))
        s_all.local.home_posters = cJSON_IsTrue(v);
    if (const cJSON *t = cJSON_GetObjectItemCaseSensitive(j, "theme")) {   /* Jelly5-IPTV, JELLY5_THEMES_V1 */
        Local &l = s_all.local;
        const auto number = [&](const char *key, int least, int most, int *to) {
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(t, key);
            if (cJSON_IsNumber(v) && v->valuedouble >= least && v->valuedouble <= most)
                *to = jf::to_int<int>(v->valuedouble);
        };
        const auto yes = [&](const char *key, bool *to) {
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(t, key);
            if (cJSON_IsBool(v))
                *to = cJSON_IsTrue(v);
        };
        number("day", 0, 5, &l.theme_day), number("night", 0, 5, &l.theme_night), number("when", 0, 2, &l.theme_when);
        number("from", 0, 1439, &l.theme_from), number("to", 0, 1439, &l.theme_to);
        bool seasons = true;                /* (how that was kept once: with them, or without) */
        yes("seasons", &seasons);
        l.theme_season = seasons ? 0 : 4;
        number("season", 0, 4, &l.theme_season);
        number("blocks", 0, 2, &l.theme_blocks), number("music", 0, 3, &l.menu_music), number("sounds", 0, 3, &l.menu_sounds);
        number("neon", 0, 6, &l.theme_neon), number("life", 0, 2, &l.theme_life), number("mood", 0, 2, &l.theme_mood);
        yes("dim", &l.theme_dim), yes("tube", &l.theme_tube), yes("lightBar", &l.theme_light_bar);
        const cJSON *sign = cJSON_GetObjectItemCaseSensitive(t, "sign");
        if (cJSON_IsString(sign))
            l.theme_sign = std::string(sign->valuestring).substr(0, 64);
    }
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "idleMinutes"))   /* Jelly5-IPTV */
        s_all.local.idle_minutes = std::clamp(jf::to_int<int>(cJSON_GetNumberValue(v)), 0, 120);
    if (const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "arcadeBest"))
        s_all.local.arcade_best = std::clamp(jf::to_int<int>(cJSON_GetNumberValue(v)), 0, 999999);
    s_all.local.arcade_best_viewer = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "arcadeBestViewer"));
    if (const cJSON *st = cJSON_GetObjectItemCaseSensitive(j, "subtitles")) {
        Local &l = s_all.local;
        const cJSON *v;
        if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(st, "size")))
            l.sub_size = std::max(50, std::min(200, jf::to_int<int>(v->valuedouble)));
        if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(st, "offset")))
            l.sub_offset = (float)std::max(0.0, std::min(40.0, v->valuedouble));
        if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(st, "background")))
            l.sub_background = (float)std::max(0.0, std::min(1.0, v->valuedouble));
        if (cJSON_IsBool(v = cJSON_GetObjectItemCaseSensitive(st, "outline")))
            l.sub_outline = cJSON_IsTrue(v);
    }
    if (s_all.local.language < 0 || s_all.local.language >= i18n::ChoiceCount)
        s_all.local.language = 0;
    cJSON_Delete(j);
}

void set_local(const Local &l)
{
    std::map<std::string, int> quality;
    int quality_default;
    {
        std::lock_guard<std::mutex> g(s_lock);
        const int current = s_all.local.max_mbps;
        s_all.local = l;
        if (l.max_mbps_for != s_server) {   /* read for another server (it changed since): keep this one's */
            s_all.local.max_mbps = current;
            s_all.local.max_mbps_for = s_server;
        } else if (!s_server.empty()) {
            s_quality[s_server] = l.max_mbps;
        } else {
            s_quality_default = l.max_mbps;
        }
        quality = s_quality;
        quality_default = s_quality_default;
    }
    mkdir("/download0/jelly5", 0777);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "maxMbps", quality_default);
    cJSON *by = cJSON_CreateObject();
    for (const auto &kv : quality)
        cJSON_AddNumberToObject(by, kv.first.c_str(), kv.second);
    cJSON_AddItemToObject(j, "maxMbpsByServer", by);
    /* "autoSkipIntro" too, for an older Jelly5 reading this file. */
    cJSON_AddBoolToObject(j, "autoSkipIntro", l.segment[segments::Intro] == segments::Skip);
    cJSON *seg = cJSON_CreateObject();
    for (int t = 0; t < segments::TypeCount; t++)
        cJSON_AddStringToObject(seg, segments::key_of(t), segments::action_key(l.segment[t]));
    cJSON_AddItemToObject(j, "segments", seg);
    cJSON_AddNumberToObject(j, "stillWatching", l.still_watching);
    cJSON_AddNumberToObject(j, "language", l.language);
    cJSON_AddBoolToObject(j, "refresh120", l.refresh_120);
    cJSON_AddBoolToObject(j, "vrAmbilight", l.vr_ambilight);
    cJSON_AddNumberToObject(j, "vrSoftness", l.vr_softness);
    cJSON_AddNumberToObject(j, "vrRoom", l.vr_room);
    cJSON_AddBoolToObject(j, "vrAuto", l.vr_auto);
    cJSON_AddNumberToObject(j, "vrFilmSize", l.vr_film_size);
    cJSON_AddBoolToObject(j, "vrCurved", l.vr_curved);
    cJSON_AddBoolToObject(j, "homePosters", l.home_posters);
    cJSON_AddNumberToObject(j, "upscale", l.upscale);
    cJSON_AddNumberToObject(j, "bufferSeconds", l.buffer_s);
    cJSON_AddNumberToObject(j, "audioDelayMs", l.audio_delay_ms);
    cJSON_AddBoolToObject(j, "nightMode", l.night_mode);
    cJSON_AddBoolToObject(j, "hdmiBitstream", l.hdmi_bitstream);
    cJSON_AddBoolToObject(j, "themeMusic", l.theme_music);
    cJSON_AddBoolToObject(j, "askVersion", l.ask_version);
    cJSON_AddBoolToObject(j, "checkUpdates", l.check_updates);
    cJSON_AddBoolToObject(j, "manyConnections", l.many_connections);   /* Jelly5-IPTV */
    if (!l.far_server.empty()) {
        cJSON *f = cJSON_CreateObject();
        cJSON_AddStringToObject(f, "server", l.far_server.c_str());
        cJSON_AddNumberToObject(f, "file", l.far_file_mbps);
        cJSON_AddNumberToObject(f, "one", l.far_one_mbps);
        cJSON_AddNumberToObject(f, "connections", l.far_connections);
        cJSON_AddItemToObject(j, "farServer", f);
    }
    cJSON_AddNumberToObject(j, "liveRemux", l.live_remux_mode);   /* Jelly5-IPTV */
    cJSON_AddNumberToObject(j, "liveHoldSeconds", l.live_hold_s);   /* Jelly5-IPTV */
    cJSON *t = cJSON_CreateObject();   /* Jelly5-IPTV, JELLY5_THEMES_V1 */
    cJSON_AddNumberToObject(t, "day", l.theme_day);
    cJSON_AddNumberToObject(t, "night", l.theme_night);
    cJSON_AddNumberToObject(t, "when", l.theme_when);
    cJSON_AddNumberToObject(t, "from", l.theme_from);
    cJSON_AddNumberToObject(t, "to", l.theme_to);
    cJSON_AddNumberToObject(t, "neon", l.theme_neon);
    cJSON_AddNumberToObject(t, "life", l.theme_life);
    cJSON_AddNumberToObject(t, "mood", l.theme_mood);
    cJSON_AddBoolToObject(t, "dim", l.theme_dim);
    cJSON_AddBoolToObject(t, "tube", l.theme_tube);
    cJSON_AddNumberToObject(t, "season", l.theme_season);
    cJSON_AddBoolToObject(t, "lightBar", l.theme_light_bar);
    cJSON_AddStringToObject(t, "sign", l.theme_sign.c_str());
    cJSON_AddNumberToObject(t, "blocks", l.theme_blocks);
    cJSON_AddNumberToObject(t, "music", l.menu_music);
    cJSON_AddNumberToObject(t, "sounds", l.menu_sounds);
    cJSON_AddItemToObject(j, "theme", t);
    cJSON_AddNumberToObject(j, "idleMinutes", l.idle_minutes);   /* Jelly5-IPTV */
    cJSON_AddNumberToObject(j, "arcadeBest", l.arcade_best);
    cJSON_AddBoolToObject(j, "arcadeBestViewer", l.arcade_best_viewer);
    cJSON_AddBoolToObject(j, "diagLog", l.diag_log);   /* Jelly5-IPTV */
    cJSON_AddNumberToObject(j, "lateSkipMode", l.late_skip_mode);
    cJSON *st = cJSON_CreateObject();
    cJSON_AddNumberToObject(st, "size", l.sub_size);
    cJSON_AddNumberToObject(st, "offset", l.sub_offset);
    cJSON_AddNumberToObject(st, "background", l.sub_background);
    cJSON_AddBoolToObject(st, "outline", l.sub_outline);
    cJSON_AddItemToObject(j, "subtitles", st);
    char *text = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!text)
        return;
    /* Beside and whole, then renamed over: a crash or a full disk mid-write keeps the
     * old settings instead of truncating them to defaults. (No fsync: this runs on
     * the render thread at every change, and a sync can take tens of ms.) */
    const std::string tmp = std::string(kFile) + ".tmp";
    const size_t n = std::strlen(text);
    bool ok = false;
    if (FILE *f = std::fopen(tmp.c_str(), "wb")) {
        ok = std::fwrite(text, 1, n, f) == n && std::fflush(f) == 0;
        ok = std::fclose(f) == 0 && ok;
    }
    if (!ok || std::rename(tmp.c_str(), kFile) != 0) {
        std::remove(tmp.c_str());
        evo_bt("settings: cannot write %s", kFile);
    }
    std::free(text);
}

void use_server(const std::string &key)
{
    std::lock_guard<std::mutex> g(s_lock);
    s_server = key;
    s_all.server = jf::UserPrefs();   /* the last account's are not this one's */
    s_prefs_of = nullptr;
    auto at = s_quality.find(key);
    s_all.local.max_mbps = at != s_quality.end() ? at->second : s_quality_default;
    s_all.local.max_mbps_for = key;
}

void load_server(jf::Client &c, const std::function<bool()> &current)
{
    jf::UserPrefs p;
    if (!c.get_prefs(&p))
        return;
    std::lock_guard<std::mutex> g(s_lock);
    if (!current())
        return;   /* the account changed while it was read */
    s_all.server = p;
    s_prefs_of = &c;
}

void set_server(jf::Client &c, const jf::UserPrefs &p)
{
    {
        std::lock_guard<std::mutex> g(s_lock);
        s_all.server = p;
        if (s_prefs_of != &c) {
            evo_bt("settings: the account's preferences were never read; kept on the console only");
            return;
        }
    }
    jf::Client *cp = &c;
    const unsigned gen = ++s_save_gen;
    if (!jelly5::spawn([cp, p, gen] {
            std::lock_guard<std::mutex> g(s_save_lock);
            if (gen != s_save_gen)
                return;   /* a newer change posts instead */
            if (!cp->set_prefs(p))
                evo_bt("settings: saving to the server failed: %s", cp->last_error().c_str());
        }))
        evo_bt("settings: saving to the server failed: no thread");
}

} // namespace settings
