/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * transcode_why.h
 */
#include "app/transcode_why.h"
#include "app/i18n.h"

#include <algorithm>
#include <cstdio>

/* One reason (Jellyfin 10.11's TranscodeReason; Emby has the same names). */
static std::string words_for(const std::string &why, int max_mbps)
{
    if ((why == "ContainerBitrateExceedsLimit" || why == "VideoBitrateNotSupported") && max_mbps > 0) {
        char b[96];
        std::snprintf(b, sizeof b, T("Over Maks kvalitet (%d Mbit/s)"), max_mbps);
        return b;
    }
    if (why == "ContainerBitrateExceedsLimit" || why == "VideoBitrateNotSupported") return T("Bitraten er for høy");
    if (why == "ContainerNotSupported") return T("Filformatet støttes ikke");
    if (why == "VideoCodecNotSupported") return T("Videoformatet støttes ikke");
    if (why == "AudioCodecNotSupported") return T("Lydformatet støttes ikke");
    if (why == "SubtitleCodecNotSupported") return T("Undertekstene må brennes inn");
    if (why == "AudioIsExternal") return T("Lyden er en egen fil");
    if (why == "SecondaryAudioNotSupported") return T("Ikke filens første lydspor");
    if (why == "StreamCountExceedsLimit") return T("For mange spor i filen");
    if (why == "VideoProfileNotSupported") return T("Videoprofilen støttes ikke");
    if (why == "VideoRangeTypeNotSupported") return T("HDR-typen støttes ikke");
    if (why == "VideoCodecTagNotSupported") return T("Videoens formatmerke støttes ikke");
    if (why == "VideoLevelNotSupported") return T("Videonivået er for høyt");
    if (why == "VideoResolutionNotSupported") return T("Oppløsningen er for høy");
    if (why == "VideoBitDepthNotSupported") return T("Bitdybden støttes ikke");
    if (why == "VideoFramerateNotSupported") return T("Bildefrekvensen er for høy");
    if (why == "RefFramesNotSupported") return T("For mange referansebilder");
    if (why == "AnamorphicVideoNotSupported") return T("Anamorf video");
    if (why == "InterlacedVideoNotSupported") return T("Linjeflettet video");
    if (why == "AudioChannelsNotSupported") return T("For mange lydkanaler");
    if (why == "AudioProfileNotSupported") return T("Lydprofilen støttes ikke");
    if (why == "AudioSampleRateNotSupported") return T("Lydens samplingsfrekvens støttes ikke");
    if (why == "AudioBitDepthNotSupported") return T("Lydens bitdybde støttes ikke");
    if (why == "AudioBitrateNotSupported") return T("Lydens bitrate er for høy");
    if (why == "UnknownVideoStreamInfo") return T("Serveren kjenner ikke videoen");
    if (why == "UnknownAudioStreamInfo") return T("Serveren kjenner ikke lyden");
    /* nothing had to change, but the app asked for neither direct path: a live channel's remux */
    if (why == "DirectPlayError") return T("Pakk om på serveren");
    return why;
}

std::string transcode_why(const std::string &reasons, int max_mbps)
{
    std::string list = reasons, out;
    for (size_t at; (at = std::min(list.find("%2C"), list.find("%2c"))) != std::string::npos;)
        list.replace(at, 3, ",");
    for (size_t at = 0; at < list.size();) {
        const size_t end = std::min(list.find(',', at), list.size());
        std::string why = list.substr(at, end - at);
        at = end + 1;
        while (!why.empty() && (why.front() == ' ' || why.front() == '+'))
            why.erase(0, 1);
        if (why.empty())
            continue;
        const std::string line = words_for(why, max_mbps);
        if (("\n" + out + "\n").find("\n" + line + "\n") != std::string::npos)
            continue;   /* (two bitrate reasons are one to the viewer) */
        out += (out.empty() ? "" : "\n") + line;
    }
    return out;
}
