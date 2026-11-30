/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Every request the client makes, against a fake server that records them:
 * no network. Prints one "METHOD path" line per request. routes.sh builds it
 * against main's client too and compares the Jellyfin lines, so a change for
 * Emby that alters a Jellyfin request shows up here; the Emby lines are
 * checked against what Emby 4.10 answers (tests/host/run.sh emby).
 * ROUTES_LIVE_REMUX (this tree only): Jelly5-IPTV's live remux asks PlaybackInfo for
 * neither direct path, and its HLS answer reads as a direct stream for H.264 only.
 */
#include "jf_client.h"
#include "jf_http.h"

#include <cstdio>
#include <string>
#include <vector>

namespace jf {

static std::string s_server = "http://srv";
static std::string s_body;                     /* the last request's (ROUTES_LIVE_REMUX) */
static std::string s_remux_codec = "h264";     /* the channel's video in the remux answer */

/* A JSON answer good enough for the parsers: a user, a playable item, else {}. */
HttpResponse http_request(const std::string &method, const std::string &url, const std::vector<std::string> &,
                          const std::string &body, int)
{
    const std::string path = url.rfind(s_server, 0) == 0 ? url.substr(s_server.size()) : url;
    std::printf("%s %s\n", method.c_str(), path.c_str());
    s_body = body;
    HttpResponse r;
    r.status = 200;
    if (path.find("/PlaybackInfo") != std::string::npos && body.find("\"EnableDirectPlay\":false") != std::string::npos)
        /* Jellyfin 10.11.4's answer to a channel that needs nothing changed */
        r.body = R"({"PlaySessionId":"ps2","MediaSources":[{"Id":"ms1","SupportsDirectPlay":false,"LiveStreamId":"ls1",)"
                 R"("TranscodingUrl":"/videos/ch1/master.m3u8?MediaSourceId=ms1&VideoCodec=h264,hevc&)"
                 R"(TranscodeReasons=DirectPlayError&ApiKey=TOKEN","TranscodingSubProtocol":"hls",)"
                 R"("MediaStreams":[{"Type":"Video","Codec":")" + s_remux_codec + R"(","Height":1080,"Index":0}]}]})";
    else if (path.find("/PlaybackInfo") != std::string::npos)
        r.body = R"({"PlaySessionId":"ps1","MediaSources":[{"Id":"ms1","SupportsDirectPlay":true,)"
                 R"("MediaStreams":[{"Type":"Video","Codec":"hevc","Height":2160,"Index":0}]}]})";
    else if (path.rfind("/Users/Me", 0) == 0 || path.rfind("/Users/u1", 0) == 0)
        r.body = R"({"Name":"u","Configuration":{"AudioLanguagePreference":"nor","SubtitleMode":"Default"},"Policy":{}})";
    else if (path.find("/Lyrics") != std::string::npos || path.find("/ThumbnailSet") != std::string::npos)
        r.status = 404;
    else
        r.body = "{}";
    return r;
}

} // namespace jf

static void run(jf::Client &c)
{
    c.set_session("TOKEN", "u1", "u");
    std::string s;
    c.public_info(&s, &s);
    c.validate();
    jf::UserPrefs p;
    c.get_prefs(&p);
    c.set_prefs(p);
    c.public_users();
    c.resume(12);
    c.resume(12, "p1");
    c.next_up(12);
    c.next_up(1, "s1");
    c.views();
    c.featured(6);
    c.latest("v1", 20);
    c.episodes("s1", "se1");
    c.library("v1", "Movie", "SortName", false, 0, 50, "&Filters=IsFavorite");
    c.album_artists("v1", "SortName", false, 0, 50);
    c.genres_in("v1", "Movie");
    c.count_before("v1", "Movie", "", "M");
    c.home_sections();
    c.playlist_items("pl1");
    c.lyrics("a1");
    c.search("test", "Movie,Series", 10);
    c.recommendations(4, 10);
    c.genres();
    c.genre_items("Drama", 10);
    c.special_features("i1");
    c.theme_songs("i1");
    jf::Item it;
    jf::Detail d;
    c.item("i1", &it, &d);
    c.seasons("s1");
    c.similar("i1", 6);
    c.person_items("pe1", "Movie", 10);
    c.set_favorite("i1", true);
    c.set_favorite("i1", false);
    c.local_trailers("i1");
    c.set_played("i1", true);
    c.set_played("i1", false);
    c.clear_position("i1");
    c.favorites(30);
    c.children("b1", "SortName", 100);
    std::vector<jf::Chapter> ch;
    jf::Trickplay tp;
    c.media_extras("i1", "ms1", &ch, &tp);
    c.segments("i1");
    jf::Playback pb;
    c.playback_info("i1", 0, -1, -2, &pb);
    std::printf("URL %s\n", pb.url.substr(jf::s_server.size()).c_str());
    c.report_start(pb, 0);
    c.report_progress(pb, 10, false);
    c.report_stopped(pb, 20);
    c.instant_mix("a1", 50);
    c.post_capabilities();
    std::printf("IMAGE %s\n", c.image_url("i1", "Primary", "t1", 300).substr(jf::s_server.size()).c_str());
    std::printf("AUTH %s\n", c.auth_header().c_str());
}

int main()
{
    std::printf("== jellyfin\n");
    jf::Client jelly(jf::s_server, "dev1", "PS5");
    run(jelly);
#ifdef ROUTES_EMBY
    std::printf("== emby\n");
    jf::Client emby(jf::s_server, "dev1", "PS5");
    emby.set_kind(jf::Kind::Emby);
    run(emby);
    emby.logout();   /* (new: into run() once main has it, for Jellyfin's line too) */
    std::printf("SOCKET %s\n", emby.socket_url().substr(jf::s_server.size()).c_str());
#endif
#ifdef ROUTES_LIVE_REMUX
    std::printf("== live remux\n");
    jf::Client tv(jf::s_server, "dev1", "PS5");
    tv.set_session("TOKEN", "u1", "u");
    auto has = [](const char *f) { return jf::s_body.find(f) != std::string::npos; };
    jf::Playback pb;
    tv.playback_info("ch1", 0, -1, -2, &pb, 0, std::string(), true);
    const bool plain = has("\"EnableDirectPlay\":true") && has("\"EnableDirectStream\":true") && pb.play_method == "DirectPlay";
    tv.playback_info("ch1", 0, -1, -2, &pb, 0, std::string(), true, std::string(), true);
    const bool asked = has("\"EnableDirectPlay\":false") && has("\"EnableDirectStream\":false") &&
                       has("\"EnableTranscoding\":true") && has("\"AllowVideoStreamCopy\":true") &&
                       has("\"AllowAudioStreamCopy\":true");
    const bool copied = pb.play_method == "DirectStream" && pb.url.find("/master.m3u8?") != std::string::npos &&
                        pb.transcode_reasons == "DirectPlayError" && pb.live_stream_id == "ls1";
    /* JELLY5_LIVEREMUX_V6: Maks kvalitet's cap (8 Mbit/s here) stays on a channel played
     * directly, and a channel's remux is asked for without it */
    tv.playback_info("ch1", 0, -1, -2, &pb, 8000000, std::string(), true);
    const bool capped = has("\"MaxStreamingBitrate\":8000000");
    tv.playback_info("ch1", 0, -1, -2, &pb, 8000000, std::string(), true, std::string(), true);
    const bool uncapped = !has("8000000") && has("\"MaxStreamingBitrate\":200000000") &&
                          has("\"MaxStaticBitrate\": 200000000") && pb.play_method == "DirectStream";
    jf::s_remux_codec = "mpeg2video";   /* HLS does not carry it: the server encodes */
    tv.playback_info("ch1", 0, -1, -2, &pb, 0, std::string(), true, std::string(), true);
    const bool encoded = pb.play_method == "Transcode";
    std::printf("REMUX plain %d asked %d copied %d capped %d uncapped %d encoded %d\n", plain, asked, copied,
                capped, uncapped, encoded);
    if (!plain || !asked || !copied || !capped || !uncapped || !encoded) {
        std::printf("FAIL: the live remux's request or its answer\n");
        return 1;
    }
#endif
    return 0;
}
