/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of app/transcode_why.cpp: every reason a server gives is a line in words.
 * T() is the source text here; that English has each of them is checked by the script.
 */
#include "app/transcode_why.h"

#include <cstdio>
#include <cstring>
#include <set>

const char *T(const char *nb) { return nb; }

static int failures;
static void check(bool ok, const char *what)
{
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        failures++;
    }
}

int main()
{
    /* Jellyfin 10.11's TranscodeReason (MediaBrowser.Model/Session/TranscodeReason.cs) */
    static const char *const all[] = {
        "ContainerNotSupported", "VideoCodecNotSupported", "AudioCodecNotSupported", "SubtitleCodecNotSupported",
        "AudioIsExternal", "SecondaryAudioNotSupported", "StreamCountExceedsLimit", "VideoProfileNotSupported",
        "VideoRangeTypeNotSupported", "VideoCodecTagNotSupported", "VideoLevelNotSupported",
        "VideoResolutionNotSupported", "VideoBitDepthNotSupported", "VideoFramerateNotSupported",
        "RefFramesNotSupported", "AnamorphicVideoNotSupported", "InterlacedVideoNotSupported",
        "AudioChannelsNotSupported", "AudioProfileNotSupported", "AudioSampleRateNotSupported",
        "AudioBitDepthNotSupported", "ContainerBitrateExceedsLimit", "VideoBitrateNotSupported",
        "AudioBitrateNotSupported", "UnknownVideoStreamInfo", "UnknownAudioStreamInfo", "DirectPlayError"};
    std::set<std::string> lines;
    for (const char *why : all) {
        const std::string line = transcode_why(why, 0);
        check(!line.empty() && line != why && line.find('\n') == std::string::npos, why);
        lines.insert(line);
    }
    check(lines.size() == sizeof all / sizeof *all - 1, "each in words of its own (the two bitrate reasons share theirs)");
    check(transcode_why("", 0).empty(), "no reason: nothing");
    check(transcode_why("ContainerBitrateExceedsLimit", 20) == "Over Maks kvalitet (20 Mbit/s)", "the setting is named, with its value");
    check(transcode_why("ContainerBitrateExceedsLimit", 0) == "Bitraten er for høy", "...when there is one");
    check(transcode_why("VideoCodecNotSupported,AudioCodecNotSupported", 0) == "Videoformatet støttes ikke\nLydformatet støttes ikke", "two reasons: two lines");
    check(transcode_why("VideoCodecNotSupported%2CAudioCodecNotSupported%2c%20", 0).find("Lydformatet") != std::string::npos, "escaped commas");
    check(transcode_why("ContainerBitrateExceedsLimit,VideoBitrateNotSupported", 40) == "Over Maks kvalitet (40 Mbit/s)", "the same thing twice: once");
    check(transcode_why("SomethingNew, VideoLevelNotSupported", 0) == "SomethingNew\nVideonivået er for høyt", "a reason not known here: as it came");
    if (failures)
        return 1;
    std::printf("transcodewhy: ok\n");
    return 0;
}
