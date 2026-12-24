/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_WHY_V1: why the server converts a title instead of sending its file, in the viewer's own
 * language: the server's TranscodeReasons ("ContainerBitrateExceedsLimit,
 * AudioCodecNotSupported") as the L3 panel's Hvorfor shows them.
 */
#pragma once

#include <string>

/* A line for each reason. `max_mbps`: Maks kvalitet as the title was asked for with (0:
 * Automatisk), named when it is the reason. A reason not known here is shown as it came. */
std::string transcode_why(const std::string &reasons, int max_mbps);
