/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRIENDS_V1: medusa.h has what this is.
 */
#include "ui/medusa.h"
#include "gfx/gfx_vector.h"
#include "ui/anim.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <iterator>
#include <utility>

namespace ui {

using gfx::Inked;
using gfx::Point;
using gfx::Tinted;
using jelly::clamp01;
using jelly::cross;
using jelly::dot;
using jelly::drift;
using jelly::kPi;
using jelly::mix;
using jelly::unit;
using Vec = jelly::Vec;

/* --- the kinds ---------------------------------------------------------------------------------- */

/* key; name; words
 * how rare, season; size; dome, blunt, pull, tall, wide; lobes, scallop, square; ribs; threads; arms; fringe; how it swims */
static constexpr Kind kKinds[Kind::Kinds] = {
    {"wire", "Kretsmanet", "Den første av dem, tegnet i tråd. Den vil helst ha en konsoll i nærheten.",
     Kind::Common, 0, 26, 70, 1.50f, 1.0f, 0.42f, 1, 1, 10, 0.055f, 0, 10, 8, 1.15f, Kind::Circuit, 2, 1.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0.26f},
    {"moon", "Glassmanet", "De fire ringene er magene dens. Resten er nesten bare vann.",
     Kind::Common, 0, 38, 84, 1.02f, 1.15f, 0.80f, 1, 1, 8, 0.020f, 0, 16, 0, 0, Kind::Thread, 4, 0.62f, 44, 0.85f, 1.1f, 0.8f, 0.80f, 0.34f},
    {"nettle", "Kompassmanet", "Den lar seg synke med armene ute og tar det den møter.",
     Kind::Common, 0, 44, 96, 1.42f, 1.10f, 0.42f, 1, 1, 16, 0.035f, 0, 0, 8, 2.1f, Kind::Thread, 4, 2.3f, 0, 0.95f, 1.0f, 1.0f, 0.75f, 0.30f},
    {"thimble", "Fingerbølmanet", "Ikke større enn et fingerbøl, og alltid på farten.",
     Kind::Common, 0, 13, 27, 1.60f, 1.9f, 0.28f, 1, 1, 8, 0.05f, 0, 8, 8, 0.42f, Kind::Thread, 0, 0, 0, 1.35f, 0.9f, 1.2f, 1.45f, 0.28f},
    {"cannonball", "Kanonkulemanet", "Den slår hardest av dem alle, og kjører rett fram.",
     Kind::Common, 0, 28, 58, 2.02f, 0.85f, 0.26f, 1, 1, 16, 0.020f, 0, 0, 0, 0, Kind::Thread, 8, 0.36f, 0, 1.35f, 0.85f, 1.1f, 1.25f, 0.30f},
    {"spotted", "Prikkmanet", "Prikkene er ikke like på to av dem.",
     Kind::Common, 0, 40, 82, 1.58f, 1.05f, 0.40f, 1, 1, 14, 0.030f, 0, 0, 6, 0.95f, Kind::Thread, 6, 0.62f, 0, 1.0f, 1.0f, 1.0f, 0.95f, 0.30f},
    {"blue", "Blå brennmanet", "Løvemankens lille slektning, blå som en gassflamme.",
     Kind::Common, 0, 34, 70, 1.05f, 1.35f, 0.72f, 1, 1, 8, 0.10f, 0, 16, 9, 1.6f, Kind::Thread, 2, 0.9f, 0, 0.9f, 1.0f, 0.95f, 0.85f, 0.32f},
    {"blubber", "Soppmanet", "Den ligner en sopp, og bryr seg ikke om det.",
     Kind::Common, 0, 32, 66, 1.80f, 0.95f, 0.30f, 1, 1, 12, 0.025f, 0, 0, 0, 0, Kind::Thread, 8, 0.72f, 0, 1.1f, 0.95f, 1.1f, 1.1f, 0.30f},

    {"upside", "Opp-ned-maneten", "Den ligger på ryggen hele dagen og soler seg.",
     Kind::Uncommon, 0, 46, 86, 0.95f, 1.20f, 0.50f, 1, 1, 16, 0.035f, 0, 16, 0, 0, Kind::Thread, 8, 0.70f, 0, 0.9f, 1.05f, 1.2f, 1.05f, 0.32f},
    {"box", "Kubemanet", "Den har øyne, og svømmer dit den ser.",
     Kind::Uncommon, 0, 24, 48, 1.57f, 2.6f, 0.20f, 1, 1, 4, 0.03f, 1, 4, 8, 1.8f, Kind::Thread, 0, 0, 0, 1.5f, 0.75f, 1.0f, 1.35f, 0.30f},
    {"comb", "Ribbemanet", "Den slår aldri. Åtte rader med små kammer bærer den, og de bryter lyset.",
     Kind::Uncommon, 0, 26, 60, 3.00f, 0.95f, 0.03f, 1, 1, 0, 0, 0, 8, 2, 2.1f, Kind::Beads, 0, 0, 0, 0.55f, 1.3f, 0.15f, 0, 0.5f},
    {"lantern", "Lyktemanet", "Den tennes når det mørkner, og de andre samler seg om den.",
     Kind::Uncommon, 0, 40, 74, 1.95f, 0.80f, 0.22f, 1, 1, 0, 0, 0, 0, 4, 0.95f, Kind::Beads, 1, 0.75f, 0, 0.8f, 1.1f, 0.6f, 0.75f, 0.34f, 0.55f},
    {"striped", "Purpurstripet manet", "Unge krabber haiker med den.",
     Kind::Uncommon, 0, 46, 92, 1.46f, 1.05f, 0.42f, 1, 1, 16, 0.030f, 0, 0, 8, 1.7f, Kind::Thread, 4, 2.0f, 0, 0.95f, 1.0f, 0.95f, 0.8f, 0.30f},
    {"immortal", "Den udødelige", "Når den blir gammel, begynner den på nytt.",
     Kind::Uncommon, 0, 14, 28, 1.72f, 1.25f, 0.28f, 1.15f, 1, 0, 0, 0, 4, 0, 0, Kind::Thread, 0, 0, 40, 1.2f, 0.95f, 0.9f, 1.3f, 0.28f},
    {"crown", "Kronemanet", "Den bærer kronen sin selv.",
     Kind::Uncommon, 0, 48, 92, 1.10f, 1.5f, 0.60f, 1, 1, 16, 0.05f, 0, 0, 4, 1.3f, Kind::Thread, 8, 0.6f, 0, 0.9f, 1.05f, 0.95f, 0.85f, 0.32f},
    {"redeye", "Rødøyemanet", "De røde prikkene kan skille lys fra skygge.",
     Kind::Uncommon, 0, 22, 46, 1.62f, 1.45f, 0.26f, 1.42f, 1, 0, 0, 0, 4, 10, 1.1f, Kind::Thread, 0, 0, 0, 1.2f, 0.95f, 1.0f, 1.2f, 0.28f},
    {"paper", "Papirmanet", "Brettet av ett eneste ark.",
     Kind::Uncommon, 0, 30, 64, 1.40f, 0.95f, 0.50f, 1, 1, 0, 0, 0, 0, 6, 1.25f, Kind::Folded, 0, 0, 0, 0.9f, 1.15f, 0.7f, 0.95f, 0.28f},
    {"balloon", "Ballongmanet", "Den vil se stedet ovenfra.",
     Kind::Uncommon, 0, 40, 78, 2.72f, 0.80f, 0.10f, 1.05f, 1, 0, 0, 0, 0, 4, 0.62f, Kind::Thread, 1, 0.62f, 0, 0.7f, 1.2f, 0.1f, 0.6f, 0.34f, 0.90f},

    {"alien", "Romvesenmanet", "Den kom utenfra. Ingen har fått et ordentlig svar.",
     Kind::Rare, 0, 40, 76, 1.52f, 0.92f, 0.12f, 1.50f, 1, 3, 0.15f, 0, 0, 6, 1.75f, Kind::Loose, 0, 0, 0, 1.0f, 1.0f, 0, 0, 0.5f, 0.86f},

    {"mane", "Løvemanke", "Trådene kan bli lengre enn en blåhval.",
     Kind::Rare, 0, 96, 172, 0.98f, 1.4f, 0.80f, 1, 1, 8, 0.11f, 0, 16, 10, 2.5f, Kind::Thread, 2, 1.2f, 0, 0.75f, 1.0f, 0.9f, 0.60f, 0.34f},
    {"static", "Støymanet", "Den har svømt gjennom en kanal som ikke lenger sender.",
     Kind::Rare, 0, 36, 68, 1.52f, 1.7f, 0.34f, 1, 1, 6, 0.04f, 0, 0, 6, 1.15f, Kind::Antenna, 0, 0, 0, 1.0f, 1.0f, 1.0f, 1.1f, 0.22f},
    {"crystal", "Krystallmanet", "Lyset i den var verdt en nobelpris.",
     Kind::Rare, 0, 28, 62, 1.36f, 0.85f, 0.45f, 1, 1, 8, 0.05f, 0, 8, 6, 1.35f, Kind::Dots, 0, 0, 0, 0.95f, 1.0f, 1.0f, 0.95f, 0.26f},
    {"record", "Platemanet", "Den går rundt med 33 og en tredel.",
     Kind::Rare, 0, 46, 78, 0.86f, 1.6f, 0.70f, 1, 1, 0, 0, 0, 0, 6, 1.1f, Kind::Thread, 0, 0, 0, 0.8f, 1.1f, 0.8f, 0.8f, 0.34f},
    {"flower", "Blomsterhattmanet", "Tynne striper, og tupper som lyser.",
     Kind::Rare, 0, 40, 76, 1.38f, 1.2f, 0.50f, 1, 1, 0, 0, 0, 26, 9, 0.7f, Kind::Vine, 0, 0, 26, 0.95f, 1.0f, 1.1f, 0.9f, 0.30f},
    {"alarm", "Alarmmanet", "Blir den skremt, går det blålys rundt den.",
     Kind::Rare, 0, 34, 70, 1.12f, 1.9f, 0.55f, 1, 1, 20, 0.035f, 0, 20, 9, 1.2f, Kind::Thread, 0, 0, 0, 1.0f, 1.0f, 0.9f, 0.95f, 0.28f},
    {"helmet", "Hjelmmanet", "Den bor dypt nede og tåler ikke sollys.",
     Kind::Rare, 0, 34, 70, 1.38f, 0.42f, 0.30f, 1.10f, 1, 12, 0.05f, 0, 12, 8, 1.05f, Kind::Raised, 0, 0, 0, 0.9f, 1.05f, 0.8f, 0.8f, 0.30f},
    {"sail", "Portugisisk krigsskip", "Ikke ett dyr, men en hel koloni som er blitt enige.",
     Kind::Rare, 0, 44, 86, 2.90f, 0.85f, 0.04f, 0.62f, 1.35f, 0, 0, 0, 0, 9, 3.0f, Kind::Beads, 0, 0, 0, 0.4f, 1.3f, 0.0f, 0, 0.5f, 0.93f},
    {"neon", "Neonmanet", "Den summer litt når det er stille.",
     Kind::Rare, 0, 36, 74, 1.52f, 1.1f, 0.40f, 1, 1, 6, 0.06f, 0, 6, 6, 1.2f, Kind::Circuit, 0, 0, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0.26f},
    {"lava", "Lavalampemanet", "Se på den lenge nok, så glemmer du filmen.",
     Kind::Rare, 0, 42, 78, 1.92f, 0.9f, 0.24f, 1.18f, 1, 0, 0, 0, 0, 5, 0.9f, Kind::Beads, 0, 0, 0, 0.7f, 1.2f, 0.6f, 0.6f, 0.36f, 0.60f},
    {"tape", "Kassettmanet", "Den må spoles tilbake med blyant.",
     Kind::Rare, 0, 44, 76, 1.50f, 2.0f, 0.24f, 0.90f, 1.12f, 0, 0, 0.7f, 0, 5, 1.7f, Kind::Ribbon, 0, 0, 0, 0.95f, 1.0f, 1.0f, 0.95f, 0.28f, 0.72f},
    {"plan", "Arbeidstegningen", "Noen holdt på å finne opp en manet.",
     Kind::Rare, 0, 46, 82, 1.50f, 1.0f, 0.42f, 1, 1, 8, 0.05f, 0, 8, 6, 1.2f, Kind::Thread, 0, 0, 0, 0.9f, 1.05f, 0.9f, 0.85f, 0.28f, 0.35f},

    {"testcard", "Prøvebildemanet", "Den våkner når sendingene er slutt for kvelden.",
     Kind::Epic, 0, 42, 74, 1.50f, 1.45f, 0.38f, 1, 1, 7, 0.05f, 0, 0, 7, 1.3f, Kind::Thread, 0, 0, 0, 1.0f, 1.0f, 1.0f, 0.95f, 0.28f, 0.35f},
    {"stars", "Stjernebildet", "Bare punkter. Resten tegner du selv.",
     Kind::Epic, 0, 74, 150, 1.40f, 1.0f, 0.42f, 1, 1, 8, 0.05f, 0, 8, 6, 1.7f, Kind::Dots, 0, 0, 0, 0.8f, 1.1f, 0.6f, 0.60f, 0.32f},
    {"ghost", "Gjenferdet", "Se rett på det, og det er borte.",
     Kind::Epic, 0, 64, 134, 1.46f, 0.9f, 0.42f, 1, 1, 9, 0.09f, 0, 0, 6, 2.2f, Kind::Thread, 4, 1.7f, 0, 0.75f, 1.1f, 0.4f, 0.55f, 0.34f},
    {"disco", "Diskomanet", "Den går aldri hjem først.",
     Kind::Epic, 0, 42, 76, 2.60f, 0.92f, 0.08f, 1, 1, 0, 0, 0, 0, 6, 1.1f, Kind::Dots, 0, 0, 0, 0.9f, 1.05f, 0.8f, 0.9f, 0.30f},
    {"clock", "Klokkemanet", "Den går riktig.",
     Kind::Epic, 0, 50, 88, 1.70f, 1.0f, 0.22f, 1, 1, 12, 0.03f, 0, 0, 6, 1.4f, Kind::Beads, 0, 0, 0, 0.85f, 1.1f, 0.8f, 0.5f, 0.24f, 0.80f},
    {"storm", "Uværsmanet", "Den har sitt eget vær.",
     Kind::Epic, 0, 72, 140, 1.25f, 1.5f, 0.45f, 0.85f, 1.15f, 0, 0, 0, 0, 10, 1.9f, Kind::Rain, 0, 0, 0, 0.7f, 1.1f, 0.3f, 0.55f, 0.32f, 0.75f},
    {"glitch", "Feilen", "Den skulle ikke ha vært her.",
     Kind::Epic, 0, 40, 78, 1.50f, 1.2f, 0.42f, 1, 1, 10, 0.05f, 0, 10, 7, 1.3f, Kind::Circuit, 0, 0, 0, 1.1f, 0.95f, 1.0f, 1.2f, 0.24f},
    {"burst", "Fyrverkerimanet", "I mørket vet ingen at den er der. I lys eksploderer den.",
     Kind::Epic, 0, 54, 104, 1.95f, 0.95f, 0.22f, 0.92f, 1, 0, 0, 0, 0, 0, 0, Kind::Thread, 0, 0, 60, 0.7f, 1.1f, 0.6f, 0.55f, 0.34f},
    {"mended", "Gullsprekkmanet", "Den gikk i stykker en gang, og ble vakrere.",
     Kind::Epic, 0, 44, 82, 1.55f, 1.1f, 0.36f, 1, 1, 10, 0.045f, 0, 0, 7, 1.5f, Kind::Thread, 0, 0, 0, 0.95f, 1.0f, 1.0f, 0.85f, 0.28f},

    {"ticket", "Gullbillettmaneten", "Den slipper deg inn hvor som helst.",
     Kind::Legendary, 0, 28, 58, 1.50f, 1.05f, 0.40f, 1, 1, 10, 0.05f, 0, 10, 5, 2.0f, Kind::Tickets, 0, 0, 0, 1.0f, 1.0f, 0.9f, 1.0f, 0.26f},
    {"aurora", "Nordlysmaneten", "Den kommer langt nordfra når det er kaldt og klart.",
     Kind::Legendary, 0, 200, 320, 1.12f, 1.1f, 0.60f, 1, 1, 12, 0.03f, 0, 12, 10, 1.9f, Kind::Curtain, 0, 0, 0, 0.7f, 1.1f, 0.4f, 0.42f, 0.36f},
    {"eclipse", "Formørkelsen", "Ikke se for lenge.",
     Kind::Legendary, 0, 90, 160, 2.30f, 0.92f, 0.14f, 1, 1, 0, 0, 0, 0, 8, 1.8f, Kind::Thread, 0, 0, 0, 0.7f, 1.1f, 0.5f, 0.42f, 0.34f, 0.45f},
    {"phantom", "Fantommaneten", "Sett rundt hundre ganger på over hundre år.",
     Kind::Legendary, 0, 130, 210, 1.22f, 1.5f, 0.50f, 0.95f, 1, 0, 0, 0, 0, 0, 0, Kind::Thread, 4, 4.2f, 0, 0.6f, 1.1f, 0.5f, 0.40f, 0.36f},
    {"chain", "Den lange kjeden", "Kanskje det lengste dyret som finnes.",
     Kind::Legendary, 0, 34, 52, 2.10f, 0.9f, 0.20f, 1.25f, 1, 0, 0, 0, 6, 1, 15.0f, Kind::Links, 0, 0, 0, 0.9f, 0.9f, 0.05f, 1.0f, 0.30f},

    {"sky", "Himmelbæreren", "Den har en hel himmel i seg. Alle de andre følger etter.",
     Kind::Mythical, 0, 560, 760, 1.36f, 1.2f, 0.34f, 1, 1, 18, 0.025f, 0, 18, 8, 1.7f, Kind::Dots, 4, 1.8f, 0, 0.7f, 1.1f, 0.3f, 0.26f, 0.38f},

    {"snow", "Julelysmanet", "Den kommer i desember, med lys i trådene.",
     Kind::Rare, 1, 36, 74, 1.32f, 1.0f, 0.45f, 1, 1, 12, 0.05f, 0, 6, 8, 1.5f, Kind::Bulbs, 0, 0, 0, 0.95f, 1.0f, 1.0f, 0.9f, 0.28f},
    {"pumpkin", "Gresskarmanet", "Den modnes sent i oktober.",
     Kind::Rare, 2, 40, 84, 1.98f, 0.72f, 0.26f, 1, 1, 0, 0, 0, 10, 5, 1.05f, Kind::Vine, 0, 0, 0, 0.9f, 1.1f, 1.0f, 0.85f, 0.30f, 0.45f},
    {"spark", "Stjerneskuddmanet", "Den varer så lenge festen gjør.",
     Kind::Rare, 3, 34, 64, 1.50f, 1.0f, 0.42f, 1, 1, 8, 0.05f, 0, 8, 6, 1.1f, Kind::Sparks, 0, 0, 0, 1.1f, 0.95f, 1.0f, 1.15f, 0.26f},
};

/* None has more to hang from it than there is room for, and none has been left out of the table. */
static constexpr bool all_fit()
{
    for (const Kind &k : kKinds)
        if (!k.key || !k.name || !k.words || k.threads + k.arms > Medusa::kRopes || k.large < k.small || k.small <= 0)
            return false;
    return true;
}
static_assert(all_fit(), "a kind has more ropes than Medusa::kRopes, or is missing from kKinds");

const Kind &kind_of(int id) { return kKinds[id >= 0 && id < Kind::Kinds ? id : 0]; }

int kind_kept_as(const std::string &key)
{
    for (int i = 0; i < Kind::Kinds; i++)
        if (key == kKinds[i].key)
            return i;
    return -1;
}

int any_of(Kind::Rarity rarity, float chance)
{
    int n = 0, first = 0;
    for (int i = 0; i < Kind::Kinds; i++)
        if (kKinds[i].rarity == rarity && !kKinds[i].season)
            first = n++ ? first : i;
    int left = std::max(0, std::min(n - 1, (int)(chance * (float)n)));
    for (int i = first; i < Kind::Kinds; i++)
        if (kKinds[i].rarity == rarity && !kKinds[i].season && left-- == 0)
            return i;
    return first;
}

/* --- what they wear ------------------------------------------------------------------------------ */

static const uint32_t kBars[7] = {0xffe9e9e9u, 0xffe8e23cu, 0xff3fe0e0u, 0xff46d84au, 0xffdd49d6u, 0xffe23b3bu, 0xff3c55e6u};
static const uint32_t kLabels[5] = {0xffd8402eu, 0xff1fa39bu, 0xffe8a02au, 0xff6a58d8u, 0xffd84f8cu};
static const uint32_t kBulbs[5] = {0xffff4a4au, 0xffffc83cu, 0xff4be070u, 0xff4aa8ffu, 0xffff7ad0u};

Coat own_coat(int kind, uint32_t own)
{
    switch (kind) {
    case Kind::Moon: return {0xffdbe8ffu, 0xffb4c8ffu, 0.10f, 0.56f, 0xffe6efffu, 0.42f, 0xffd9a4eau, 0xffb4ccffu, 0.8f, 0xffe6eeffu, 0xffffffffu, 0xfff3e8ffu};
    case Kind::Nettle: return {0xffffcd7cu, 0xffd2742cu, 0.34f, 0.86f, 0xffb0501cu, 0.75f, 0xfffff0cfu, 0xffffa850u, 0.7f, 0xff96331eu, 0xffd05a34u, 0xffffe9d0u};
    case Kind::Cannonball: return {0xffeef0e2u, 0xffb8947au, 0.62f, 0.92f, 0xffd9c8a8u, 0.6f, 0xfffff4d8u, 0xffffe8c0u, 0.4f, 0xffe8dcc0u, 0xff9a6a4eu, 0xffe6d4bcu};
    case Kind::Spotted: return {0xff6f86c8u, 0xff3f5698u, 0.50f, 0.86f, 0xffb8c8f4u, 0.55f, 0xffffffffu, 0xff8fa8ffu, 0.6f, 0xffa8b8ecu, 0xffdfe8ffu, 0xffe8e2d2u};
    case Kind::Blue: return {0xff3f7de0u, 0xff6fc0ffu, 0.36f, 0.82f, 0xff9fd8ffu, 0.6f, 0xff2a4fb0u, 0xff4aa8ffu, 0.9f, 0xff5aa8f8u, 0xffb0e4ffu, 0xff7f9cf0u};
    case Kind::Blubber: return {0xffcfe0f8u, 0xff88a8e0u, 0.66f, 0.94f, 0xffe4f0ffu, 0.5f, 0xffffffffu, 0xffa8c8ffu, 0.4f, 0xffd4e4ffu, 0xff6f8cd8u, 0xffc4d4f4u};
    case Kind::Striped: return {0xfff6f0ffu, 0xffe0d0f4u, 0.40f, 0.86f, 0xff7a3aa8u, 0.7f, 0xffffe8ffu, 0xffc8a0ffu, 0.6f, 0xff8a4ab8u, 0xffc890e8u, 0xfff8f0ffu};
    case Kind::Immortal: return {0xffe8f6ffu, 0xffc4e2ffu, 0.14f, 0.60f, 0xffe0f2ffu, 0.6f, 0xffff3a3au, 0xffff7a6au, 1.0f, 0xfff4faffu, 0xffffffffu, 0xffffffffu};
    case Kind::Crown: return {0xff7a4ac8u, 0xffb48af0u, 0.60f, 0.92f, 0xffdcc4ffu, 0.6f, 0xffe8d0ffu, 0xffa878ffu, 0.8f, 0xffc8a8f4u, 0xfff0e4ffu, 0xffd8b8f4u};
    case Kind::Redeye: return {0xffe4f4ffu, 0xffb4dcf4u, 0.10f, 0.58f, 0xffd8f0ffu, 0.5f, 0xffd8b090u, 0xffb8e0ffu, 0.6f, 0xffe0f0ffu, 0xffffffffu, 0xffffffffu};
    case Kind::Paper: return {0xfffaf6ecu, 0xffe8dcc8u, 0.95f, 0.98f, 0xffc8b8a0u, 0.8f, 0xffffffffu, 0xfffff4e0u, 0.45f, 0xfffaf2e4u, 0xffe84a3cu, 0xffffffffu};
    case Kind::Balloon: return {0xffff6a4au, 0xffffc84au, 0.92f, 0.97f, 0xfffff0d8u, 0.8f, 0xffffffffu, 0xffffa85au, 0.5f, 0xffd8c8b0u, 0xffd8c8b0u, 0xff9a6a3au};
    case Kind::Flower: return {0xffe8f8f0u, 0xffbfeedau, 0.12f, 0.58f, 0xff2c4a5cu, 0.75f, 0xffff6ac0u, 0xffa8ffd8u, 0.8f, 0xff4adf8au, 0xffff4ab0u, 0xffffffffu};
    case Kind::Alarm: return {0xff7a1418u, 0xffb02420u, 0.62f, 0.92f, 0xffe0503cu, 0.7f, 0xffff7050u, 0xff2a7cffu, 0.5f, 0xffc83a30u, 0xffff8a70u, 0xffffffffu};
    case Kind::Helmet: return {0xffa80f1cu, 0xff5a0610u, 0.72f, 0.95f, 0xffff5a4au, 0.7f, 0xffffa070u, 0xffff4a3au, 0.6f, 0xffd83a34u, 0xffffb8a0u, 0xffffffffu};
    case Kind::Sail: return {0xff7a6af0u, 0xff3fa8f0u, 0.40f, 0.84f, 0xffd8c8ffu, 0.8f, 0xffff8ad8u, 0xff8a8affu, 0.8f, 0xff2f6ae8u, 0xff5ac8ffu, 0xffffffffu};
    case Kind::Neon: return own % 2 ? Coat{0xff200818u, 0xff300c24u, 0.10f, 0.20f, 0xffff4ad8u, 1.2f, 0xffffd0f4u, 0xffff2ac8u, 1.6f, 0xff3ae8ffu, 0xff3ae8ffu, 0xffffffffu} : Coat{0xff08201cu, 0xff0c3028u, 0.10f, 0.20f, 0xff4affb0u, 1.2f, 0xffd8fff0u, 0xff2affa0u, 1.6f, 0xffffc83au, 0xffffc83au, 0xffffffffu};
    case Kind::Lava: return {0xff5a2a9cu, 0xff8a3ab0u, 0.40f, 0.78f, 0xffe0a8ffu, 0.6f, 0xffff7a2au, 0xffff8a4au, 1.1f, 0xffff9a4au, 0xffffc070u, 0xffffffffu};
    case Kind::Tape: return {0xff3a3c44u, 0xff24262cu, 0.80f, 0.94f, 0xffa8acb8u, 0.8f, 0xfff2ead8u, 0xffd8c8a0u, 0.4f, 0xff5a3420u, 0xff8a5230u, 0xffffffffu};
    case Kind::Plan: return {0xff1c4fa8u, 0xff143c88u, 0.62f, 0.74f, 0xffe4f0ffu, 0.9f, 0xffffffffu, 0xff5a98ffu, 0.6f, 0xffd8e8ffu, 0xffffffffu, 0xffffffffu};
    case Kind::Disco: return {0xffb8c4d8u, 0xff8894acu, 0.96f, 0.98f, 0xfff0f4ffu, 0.5f, 0xffffffffu, 0xffffffffu, 0.9f, 0xffe0e8ffu, 0xffffffffu, 0xffffffffu};
    case Kind::Clock: return {0xffd8b870u, 0xff9a7430u, 0.30f, 0.82f, 0xffffe6a8u, 0.8f, 0xfffff8e8u, 0xffffd890u, 0.8f, 0xffe0b860u, 0xffffe0a0u, 0xffffffffu};
    case Kind::Storm: return {0xff5a6478u, 0xff2c3444u, 0.88f, 0.95f, 0xff8a98b0u, 0.3f, 0xffd8ecffu, 0xff9ac4ffu, 0.8f, 0xff8ab0e0u, 0xffc8e0ffu, 0xffffffffu};
    case Kind::Glitch: return {0xff202028u, 0xff30303cu, 0.40f, 0.62f, 0xffffffffu, 1.0f, 0xffffffffu, 0xffffffffu, 0.6f, 0xffffffffu, 0xffffffffu, 0xffffffffu};
    case Kind::Burst: return {0xff140a30u, 0xff2a1450u, 0.10f, 0.36f, 0xffc8a8ffu, 0.5f, 0xfffff0a0u, 0xffff9ae0u, 1.0f, 0xffffd890u, 0xffff8ac8u, 0xffffffffu};
    case Kind::Mended: return {0xff1c2024u, 0xff0c0e12u, 0.95f, 0.98f, 0xffe8b84au, 0.6f, 0xffffe08au, 0xffffc44au, 0.7f, 0xffd8a83au, 0xffffe6a0u, 0xffffffffu};
    case Kind::Eclipse: return {0xff000000u, 0xff020104u, 1.0f, 1.0f, 0xffffe0b0u, 0.5f, 0xffffffffu, 0xffffa040u, 1.4f, 0xffffb050u, 0xffff5a20u, 0xffffffffu};
    case Kind::Phantom: return {0xff4a0a1cu, 0xff7a1a30u, 0.80f, 0.95f, 0xffc84a5au, 0.5f, 0xffe8889au, 0xffa83048u, 0.6f, 0xff8a2438u, 0xffc85a6cu, 0xffa02c44u};
    case Kind::Chain: return {0xffffe0b8u, 0xffff9a5au, 0.20f, 0.70f, 0xffffd8a8u, 0.7f, 0xffffffffu, 0xffff8a4au, 1.1f, 0xffff9a5au, 0xff6ad8ffu, 0xffffffffu};
    case Kind::Thimble: return {0xffe2fff4u, 0xff8fe6c6u, 0.20f, 0.80f, 0xffbff7e2u, 0.8f, 0xffffa93cu, 0xffa8ffdcu, 0.9f, 0xffb6f4dcu, 0xffeafff7u, 0xffffffffu};
    case Kind::Upside: return {0xffa88f68u, 0xffe6d8b8u, 0.80f, 0.95f, 0xfffaf0d8u, 0.5f, 0xffd8c8a0u, 0xff6ad0d8u, 0.45f, 0xffe8dcc0u, own % 4 == 0 ? 0xff1fa8d8u : own % 4 == 1 ? 0xff3fc48au : own % 4 == 2 ? 0xff9a5cf0u : 0xff3a74f0u, 0xffb89c78u};
    case Kind::Alien: return {0xff38ff9cu, 0xff8a4affu, 0.34f, 0.80f, 0xff9affd0u, 0.9f, 0xffd8fff0u, 0xff3affa8u, 1.0f, 0xff5affb0u, 0xffb06affu, 0xffffffffu};
    case Kind::Box: return {0xffd2efffu, 0xff9fd6ffu, 0.12f, 0.62f, 0xffdcf4ffu, 0.9f, 0xff8fdcffu, 0xff9fdcffu, 0.8f, 0xffffb9d6u, 0xffff8fbcu, 0xffffffffu};
    case Kind::Comb: return {0xffdceeffu, 0xffcfe6ffu, 0.09f, 0.50f, 0xffe4f2ffu, 0.35f, 0xffffffffu, 0xffbcd8ffu, 0.6f, 0xffffd0a8u, 0xffffe8d0u, 0xffffffffu};
    case Kind::Lantern: return {0xffff7a24u, 0xffffb445u, 0.62f, 0.90f, 0xff7a2a0cu, 0.8f, 0xfffff2b0u, 0xffff9a34u, 1.5f, 0xffd9622au, 0xffffd070u, 0xffc8321eu};
    case Kind::Mane: return {0xff9c3318u, 0xffe08a3cu, 0.50f, 0.92f, 0xffc85a26u, 0.6f, 0xff7a2410u, 0xffff8a44u, 0.6f, 0xffd66428u, 0xffffb870u, 0xffa03a20u};
    case Kind::Static: return {0xff9a9ca4u, 0xff70727au, 0.80f, 0.92f, 0xfff2f4ffu, 0.9f, 0xffffffffu, 0xffd8dcffu, 0.9f, 0xffb8bcc8u, 0xffffffffu, 0xffffffffu};
    case Kind::Crystal: return {0xffd8f6ffu, 0xff8fd6ffu, 0.34f, 0.80f, 0xffffffffu, 0.9f, 0xfff4fdffu, 0xffa8e8ffu, 1.0f, 0xffd4f4ffu, 0xffffffffu, 0xffffffffu};
    case Kind::Record: return {0xff16161cu, 0xff0c0c10u, 0.94f, 0.98f, 0xff54545eu, 0.9f, kLabels[own % 5], 0xffb8b8d0u, 0.35f, 0xff6a6a78u, 0xffc8c8d8u, 0xffffffffu};
    case Kind::TestCard: return {0xffffffffu, 0xffffffffu, 0.88f, 0.96f, 0xfff4f4f4u, 0.9f, 0xffffffffu, 0xffffffffu, 0.55f, 0xffffffffu, 0xffffffffu, 0xffffffffu};
    case Kind::Stars: return {0xff1a2450u, 0xff2a3a78u, 0.05f, 0.22f, 0xffaec4ffu, 0.35f, 0xffffffffu, 0xff8fa8ffu, 0.7f, 0xffc4d4ffu, 0xffffffffu, 0xffffffffu};
    case Kind::Ghost: return {0xfff4f8ffu, 0xffe4ecffu, 0.05f, 0.50f, 0xfff6faffu, 0.45f, 0xffffffffu, 0xffdfe8ffu, 0.8f, 0xffeaf0ffu, 0xffffffffu, 0xfff0f4ffu};
    case Kind::Ticket: return {0xffffe9a0u, 0xffd9921eu, 0.40f, 0.86f, 0xfffff0b8u, 0.9f, 0xfffff6d0u, 0xffffbe3cu, 1.3f, 0xffffd870u, 0xffd9921eu, 0xfffff3cfu};
    case Kind::Aurora: return {0xff2affa8u, 0xff6affd8u, 0.05f, 0.40f, 0xffb0ffe0u, 0.5f, 0xffd8fff0u, 0xff36ffb4u, 1.2f, 0xff36ffa8u, 0xff9a5cffu, 0xffffffffu};
    case Kind::Sky: return {0xff0b0a2cu, 0xff2c1c66u, 0.86f, 0.95f, 0xffc8b8ffu, 0.5f, 0xffffffffu, 0xff8a78ffu, 1.2f, 0xffb0a0ffu, 0xffffffffu, 0xffe8e0ffu};
    case Kind::Snow: return {0xfff4fbffu, 0xffa6d8ffu, 0.26f, 0.76f, 0xffffffffu, 0.95f, 0xffffffffu, 0xffbfe4ffu, 1.0f, 0xff2f7a4cu, 0xff2f7a4cu, 0xffffffffu};
    case Kind::Pumpkin: return {0xffffa02eu, 0xffd2560cu, 0.80f, 0.95f, 0xff8a3206u, 0.95f, 0xffffe070u, 0xffff8a24u, 1.2f, 0xff5f9a3cu, 0xff9ac85au, 0xffffffffu};
    case Kind::Spark: return {0xff3a2a6cu, 0xff6a3a9au, 0.42f, 0.84f, 0xffffdf90u, 0.95f, 0xfffff0c0u, 0xffffc860u, 1.1f, 0xffd8b060u, 0xfffff4d0u, 0xffffffffu};
    default: return {0xffa8202eu, 0xffd8323eu, 0.36f, 0.72f, 0xffff4a55u, 1.0f, 0xffff9a8cu, 0xffff4a55u, 0.7f, 0xffff4a55u, 0xffff4a55u, 0xfffff4ecu};
    }
}

Coat lit_coat(uint32_t line, uint32_t deep, uint32_t core, uint32_t pale, float glow)
{
    return {deep, blend(deep, line, 0.45f), 0.40f, 0.72f, line, 1.0f, core, line, glow, line, line, pale};
}

Coat between(const Coat &a, const Coat &b, float t)
{
    if (t <= 0)
        return a;
    if (t >= 1)
        return b;
    const auto m = [t](float x, float y) { return x + (y - x) * t; };
    return {blend(a.top, b.top, t), blend(a.rim, b.rim, t), m(a.thin, b.thin), m(a.thick, b.thick), blend(a.line, b.line, t), m(a.wire, b.wire),
            blend(a.inner, b.inner, t), blend(a.light, b.light, t), m(a.glow, b.glow), blend(a.thread, b.thread, t), blend(a.tip, b.tip, t), blend(a.arm, b.arm, t)};
}

/* --- its shape -------------------------------------------------------------------------------------- */

float Medusa::s_closer = 1;
bool Medusa::s_round = false;
Medusa::Eye Medusa::s_eye;
static int s_part = 0;                  /* one of the three that make a glitch */

namespace {

constexpr float kSin = 0.342f, kCos = 0.940f;           /* it is seen from a little above */
constexpr int kDown = 12, kRound = 32;
constexpr int kBends = 12;                              /* pieces of the sheet, from its top to its edge */

float ease(float v, float to, float rate, float dt) { return v + (to - v) * (1 - std::exp(-rate * dt)); }
float hash(uint32_t v)
{
    v = (v ^ v >> 15) * 2246822519u;
    v = (v ^ v >> 13) * 3266489917u;
    return (float)((v ^ v >> 16) & 0xffffff) / 16777216.f;
}

/* How the sheet lies at v of the way from its top, 0 flat .. half a turn upside down; at rest. */
float lies(int kind, float v)
{
    const Kind &k = kind_of(kind);
    if (kind == Kind::Alien)            /* a tall flask that opens again at its mouth */
        return v < 0.76f ? 1.62f * std::pow(v / 0.76f, 0.85f) : 1.62f - 1.10f * smoothstep((v - 0.76f) / 0.24f);
    return k.dome * std::pow(v, k.blunt);
}

/* What does not change of each kind. */
struct Sheet {
    float at_rest[kBends];              /* how its pieces lie */
    float piece = 0.1f;                 /* how long each is, for the whole to be one wide */
    float high = 0.5f;                  /* and how high it is then */
};
const Sheet &sheet_of(int kind)
{
    static Sheet all[Kind::Kinds];
    static bool made = false;
    if (!made) {
        made = true;
        for (int k = 0; k < Kind::Kinds; k++) {
            float r = 0, h = 0, most = 0;
            for (int i = 0; i < kBends; i++) {
                all[k].at_rest[i] = lies(k, ((float)i + 0.5f) / kBends);
                r += std::cos(all[k].at_rest[i]), h += std::sin(all[k].at_rest[i]);
                most = std::max(most, r);
            }
            all[k].piece = 0.5f / most;
            all[k].high = h * all[k].piece;
        }
    }
    return all[kind >= 0 && kind < Kind::Kinds ? kind : 0];
}

/* A cube's sides instead of a circle: how far out it is that way. */
float squared(float c, float s)
{
    const float a = c * c, b = s * s;
    return 1 / std::pow(a * a * a + b * b * b, 1 / 6.f);
}

Point spline(const Point *p, int n, float k)
{
    const int i = std::max(0, std::min(n - 2, (int)k));
    const float t = clamp01(k - (float)i), t2 = t * t, t3 = t2 * t;
    const Point b = p[i], c = p[i + 1], a = i > 0 ? p[i - 1] : Point{2 * b.x - c.x, 2 * b.y - c.y}, d = i + 2 < n ? p[i + 2] : Point{2 * c.x - b.x, 2 * c.y - b.y};
    const auto one = [&](float a, float b, float c, float d) { return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3); };
    return {one(a.x, b.x, c.x, d.x), one(a.y, b.y, c.y, d.y)};
}

void disc(gfx::Drawing &d, Point c, float r, uint32_t in, uint32_t out)
{
    Point p[28];
    const float seen = r * Medusa::s_closer;
    const int n = seen < 5 ? 8 : seen < 11 ? 12 : seen < 24 ? 18 : 28;
    for (int i = 0; i < n; i++) {
        const float a = 2 * kPi * ((float)i + 0.5f) / (float)n;
        p[i] = {c.x + r * std::cos(a), c.y + r * std::sin(a)};
    }
    d.shape(p, n, c, in, out);
}

/* Any colour of the rainbow. */
uint32_t hue(float h)
{
    const auto one = [h](float at) { return clamp01(0.5f + 0.62f * std::cos(2 * kPi * (h - at))); };
    return 0xff000000u | (uint32_t)(255 * one(0)) << 16 | (uint32_t)(255 * one(0.333f)) << 8 | (uint32_t)(255 * one(0.667f));
}

} // namespace

/* The sheet as it is bent just now, in bells, from the middle of its rim. */
struct Medusa::Shape {
    int down = 0, round = 0;
    float r[kDown + 1][kRound + 1], h[kDown + 1][kRound + 1], lie[kDown + 1][kRound + 1];
    Vec n[kDown + 1][kRound + 1];       /* which way it looks there, in the room */
    float facing[kDown + 1][kRound + 1];
    Point q[kDown + 1][kRound + 1];     /* and where that is on the screen */
    Vec side, up, b;
    float square = 0, top = 0, wide = 1;
    const Medusa *of = nullptr;

    Vec place(float radius, float high, float angle) const
    {
        const float c = std::cos(angle), s = std::sin(angle), k = square > 0 ? 1 + square * (0.92f * squared(c, s) - 1) : 1;
        return (side * (c * radius * k * wide) + b * (s * radius * k) + up * high) * of->s();
    }
    /* v down it, that way round: `drop` further down, `out` further out. */
    Vec on(float v, float angle, float drop = 0, float out = 0) const
    {
        const float f = clamp01(v) * (float)down, a = angle / (2 * kPi), g = (a - std::floor(a)) * (float)round;
        const int j = std::min(down - 1, (int)f), i = std::min(round - 1, (int)g);
        const float t = f - (float)j, u = g - (float)i;
        const auto at = [&](const float (&m)[kDown + 1][kRound + 1]) { return (m[j][i] * (1 - u) + m[j][i + 1] * u) * (1 - t) + (m[j + 1][i] * (1 - u) + m[j + 1][i + 1] * u) * t; };
        return place(at(r) + out, at(h) - drop, angle);
    }
    float faces(float v, float angle) const
    {
        const float a = angle / (2 * kPi);
        const int j = std::min(down, (int)(clamp01(v) * (float)down + 0.5f)), i = std::min(round, (int)((a - std::floor(a)) * (float)round + 0.5f));
        return facing[j][i];
    }
    Point seen(float v, float angle, float drop = 0, float out = 0) const { return of->seen(on(v, angle, drop, out)); }
};

Point Medusa::seen(Vec p) const
{
    if (s_eye.on) {                     /* (on a picture that stands right before that eye) */
        const float l = std::max(1.f, dot(s_eye.from, s_eye.to)), k = l / std::max(0.15f * l, l - dot(p, s_eye.to));
        const Vec q = s_eye.from + (p - s_eye.from) * k;
        return {at.x + dot(q, s_eye.right), at.y - dot(q, s_eye.up)};
    }
    const float S = s(), k = 4.4f * S / std::max(1.3f * S, 4.4f * S - dot(p, s_eye.to));
    return {at.x + p.x * k, at.y - (p.y * kCos - p.z * kSin) * k};
}

Point Medusa::on(float x, float y) const
{
    const float S = s(), l = std::hypot(up.x, up.y);
    const Point u = l > 1e-3f ? Point{up.x / l, up.y / l} : Point{0, 1};
    return {at.x + S * (x * u.y + y * up.x), at.y - S * (y * up.y - x * u.x)};
}

void Medusa::shape(Shape &o, int down, int round) const
{
    const Kind &k = kind_of(kind);
    const Sheet &sheet = sheet_of(kind);
    o.of = this;
    o.down = std::min(down, kDown), o.round = std::min(round, kRound);
    o.side = m_side, o.up = up, o.b = cross(m_side, up);
    o.square = k.square, o.wide = k.wide;
    const float px = dot(m_pull, m_side), pz = dot(m_pull, o.b);
    float tall = 0;
    for (int i = 0; i <= o.round; i++) {
        const float a = 2 * kPi * (float)i / (float)o.round, c = std::cos(a), s = std::sin(a);
        const float q = m_q * (1 + px * c + pz * s);
        float r = 0, h = 0;
        int next = 0;
        for (int j = 0; j <= kBends; j++) {
            /* (its rings are some of the sheet's own joints) */
            while (next <= o.down && j * o.down >= next * kBends) {
                o.r[next][i] = r, o.h[next][i] = h;
                next++;
            }
            if (j == kBends)
                break;
            const float v = ((float)j + 0.5f) / kBends, soft = clamp01((v - 0.72f) / 0.28f);
            const float lie = sheet.at_rest[j] * (1 + k.pull * q) + m_curl * soft * soft;
            r += std::cos(lie) * sheet.piece, h -= std::sin(lie) * sheet.piece;
        }
        tall -= i < o.round ? h / (float)o.round : 0;
        for (int j = 0; j <= o.down; j++) {
            const int before = std::max(0, j - 1), after = std::min(o.down, j + 1);
            o.lie[j][i] = std::atan2(o.h[before][i] - o.h[after][i], o.r[after][i] - o.r[before][i] + 1e-6f);
        }
    }
    /* what it grows by goes some up, some down */
    o.top = (sheet.high + 0.4f * (tall - sheet.high)) * k.tall;
    for (int i = 0; i <= o.round; i++) {
        const float a = 2 * kPi * (float)i / (float)o.round;
        float c = std::cos(a), s = std::sin(a);
        if (k.square > 0) {
            c = c * c * c * c * c, s = s * s * s * s * s;
            const float l = std::max(1e-4f, std::hypot(c, s));
            c /= l, s /= l;
        }
        for (int j = 0; j <= o.down; j++) {
            o.h[j][i] = o.h[j][i] * k.tall + o.top;
            const float t = o.lie[j][i];
            o.n[j][i] = (o.side * c + o.b * s) * std::sin(t) + o.up * std::cos(t);
            o.facing[j][i] = dot(o.n[j][i], s_eye.to);
            o.q[j][i] = seen(o.place(o.r[j][i], o.h[j][i], a));
        }
    }
}

int Medusa::ropes() const { return kind_of(kind).threads + kind_of(kind).arms; }

float Medusa::long_(int rope) const
{
    static const float part[10] = {1.0f, 0.78f, 1.12f, 0.86f, 1.06f, 0.72f, 0.95f, 1.15f, 0.82f, 1.02f};
    const Kind &k = kind_of(kind);
    if (rope >= k.threads)
        return k.arm * (0.9f + 0.2f * hash(own * 31 + (uint32_t)rope)) * (0.75f + 0.25f * reach);
    return k.thread * (k.hangs == Kind::Tickets || k.hangs == Kind::Curtain ? 0.9f + 0.1f * part[rope % 10] : part[(rope + (int)(own % 7)) % 10]) * reach;
}

/* Where a rope hangs from, from its middle, and which way it goes from there. */
Vec Medusa::root(int rope, Vec *way) const
{
    const Kind &k = kind_of(kind);
    const Sheet &sheet = sheet_of(kind);
    const Vec b = cross(m_side, up);
    if (rope >= k.threads) {            /* from under its middle */
        const int n = rope - k.threads;
        const float a = 2 * kPi * ((float)n + 0.5f) / (float)std::max(1, k.arms), far = k.arms == 1 ? 0.f : k.arms > 4 ? 0.19f : 0.10f;
        *way = unit(up * -1 + (m_side * std::cos(a) + b * std::sin(a)) * (k.arms > 4 ? 0.55f : 0.16f));
        return (m_side * (std::cos(a) * far) + b * (std::sin(a) * far) + up * (kind == Kind::Lantern || kind == Kind::Balloon ? -0.02f : 0.16f * sheet.high)) * s();
    }
    float a = 2 * kPi * ((float)rope + 0.5f) / (float)std::max(1, k.threads);
    if (k.square > 0)                   /* two at each corner */
        a = kPi / 4 + kPi / 2 * (float)(rope / 2) + (rope % 2 ? 0.11f : -0.11f);
    const float c = std::cos(a), sn = std::sin(a), q = m_q * (1 + dot(m_pull, m_side) * c + dot(m_pull, b) * sn);
    float r = 0, h = 0, lie = 0;
    const int stop = kind == Kind::Comb || kind == Kind::Sail ? kBends * 3 / 4 : k.dome > 2.2f ? kBends - 1 : kBends;
    for (int j = 0; j < stop; j++) {
        const float v = ((float)j + 0.5f) / kBends, soft = clamp01((v - 0.72f) / 0.28f);
        lie = sheet.at_rest[j] * (1 + k.pull * q) + m_curl * soft * soft;
        r += std::cos(lie) * sheet.piece, h -= std::sin(lie) * sheet.piece;
    }
    const Vec out = m_side * c + b * sn;
    *way = unit(out * std::cos(lie) + up * (-std::sin(lie) - 0.4f));
    const float wide = k.square > 0 ? 1 + k.square * (0.92f * squared(c, sn) - 1) : 1;
    const Vec far = m_side * (c * k.wide) + b * sn;
    return (far * (0.97f * r * wide) + up * ((h + sheet.high + 0.1f * m_q) * k.tall)) * s();
}

/* --- how it gets about --------------------------------------------------------------------------------- */

void Medusa::put(Point there, float deep, uint32_t seed)
{
    at = there, z = deep;
    own = seed ? seed : 1;
    v = {0, 0, 0};
    up = unit({0.3f * (hash(own) - 0.5f), 1, 0.3f * (hash(own + 1) - 0.5f)});
    const float a = 2 * kPi * hash(own + 2);
    const Vec x = unit(Vec{1, 0, 0} - up * up.x);
    m_side = x * std::cos(a) + cross(x, up) * std::sin(a);
    m_turning = m_pull = {0, 0, 0};
    beat = hash(own + 3);
    m_hung = false;
    for (Crumb &c : m_crumb)
        c.t = c.lasts = 1;
}

/* Pulled in quickly and let out slowly, and a little wider than it was; and the push of it. */
static float squeeze_at(float beat, float close)
{
    if (beat < close)
        return smoothstep(beat / close);
    const float t = (beat - close) / (1 - close);
    return 1 - smoothstep(std::min(1.f, t * 1.25f)) - 0.10f * std::sin(kPi * clamp01((t - 0.55f) / 0.45f));
}
static float push_at(float beat, float close)
{
    const float a = 0.1f * close, b = 1.2f * close;
    if (beat < a || beat > b)
        return 0;
    const float s = std::sin(kPi * (beat - a) / (b - a));
    return s * s * 2 / (b - a);         /* one over the whole beat */
}

/* All it can do is turn, and beat: harder and quicker the more there is to do. */
void Medusa::swim(Point there, float deep, float pace, float hurry, bool held, Point current, double now, float dt)
{
    if (!(dt > 1e-4f))                      /* no time has gone */
        return;
    const Kind &k = kind_of(kind);
    if (kind == Kind::Alien) {
        dart(there, deep, pace, held, current, now, dt);
        return;
    }
    const float S = s();
    const Vec far{there.x - at.x, at.y - there.y, (deep - z) * kDeep};
    const float d = jelly::size(far) / S;
    /* the speed it would like, in bells a second, and what is missing of it */
    const Vec want = unit(far) * (std::min(pace, 0.9f * d) * S), miss = want - v;
    Vec lean = miss * (1 / S) + Vec{0, (0.55f + 0.25f * asleep) * std::max(0.35f, k.sink), 0};
    lean.x += 0.10f * drift(now * 0.31, 50 + own), lean.z += 0.10f * drift(now * 0.27, 90 + own);
    if (held)
        lean = {0.12f * drift(now * 0.31, 50 + own), 1, 0.12f + 0.12f * drift(now * 0.27, 90 + own)};
    if (lies && d < 1.4f)               /* on its back */
        lean = {0.10f * drift(now * 0.21, 50 + own), -1, -0.10f + 0.08f * drift(now * 0.17, 90 + own)}, held = held || d < 0.7f;
    const Vec aim = unit(lean), to = k.upright > 0 ? unit(mix(aim, {0, 1, 0}, k.upright)) : aim;
    const float need = clamp01(jelly::size(miss) / S / 2.2f + (miss.y > 0.1f * S ? 0.22f : 0.f)) * (1 - 0.85f * asleep) * (held ? 0.25f : 1.f);
    effort = ease(effort, need, need > effort ? 5 : 1.6f, dt);
    /* the small ones beat quicker */
    const float quick = std::sqrt(46 / std::max(14.f, real())) * std::max(0.05f, k.quick);
    const float every = std::max(0.34f, (3.4f - 2.6f * effort) * (1 + 1.3f * asleep) / quick);
    if (k.quick > 0) {
        beat += dt * haste / every;
        if (beat >= 1) {
            beat -= std::floor(beat);
            haste = 0.78f + 0.50f * hash(own * 7 + (uint32_t)(int64_t)(now * 977));
            depth = std::min(1.35f, (0.42f + 0.85f * effort) * (0.8f + 0.4f * hash(own * 13 + (uint32_t)(int64_t)(now * 991))) * (1 - 0.4f * asleep));
        }
    }
    const int steps = std::max(1, (int)std::ceil(dt * 90));
    const float h = dt / (float)steps, beats = haste / every, was = S;
    const Vec flow{current.x, -current.y, 0};
    for (int i = 0; i < steps; i++) {
        const float push = k.quick > 0 ? push_at(beat, k.close) * beats * depth : 0.9f * effort;       /* over a beat: its depth */
        /* It turns by what it pulls with, so most while it closes. */
        const float stiff = (3.2f + 9 * effort + 5 * std::min(2.f, push)) * hurry;
        Vec axis = cross(up, to);
        const float sine = jelly::size(axis), cosine = dot(up, to);
        axis = sine > 1e-4f ? axis * (std::atan2(sine, cosine) / sine) : cosine < 0 ? m_side * kPi : Vec{0, 0, 0};
        m_turning = m_turning + (axis * stiff - m_turning * 3.4f) * h;
        up = unit(up + cross(m_turning, up) * h);
        v = v + (k.upright > 0 ? unit(mix(up, aim, k.upright)) : up) * (1.75f * S * k.power * push * h);
        v.y -= 0.30f * S * k.sink * h * (1 - 0.8f * asleep) * (held ? 0.f : 1.f);      /* it sinks */
        /* the water holds it more across than along, and takes it with it */
        const Vec by = v - flow;
        const float along = dot(by, up);
        const Vec across = by - up * along;
        v = flow + up * (along * std::exp(-0.95f * k.hold * h)) + across * std::exp(-(2.6f - 1.4f * k.upright) * k.hold * h);
        if (held)                       /* it has something to hold on to */
            v = v + (far * 9.f - v * 5.f) * h;
        at.x += v.x * h, at.y -= v.y * h, z += v.z * h / kDeep;
    }
    z = std::max(s_round ? kLeast : -0.1f, std::min(1.5f, z));
    /* about itself; and across it stays across */
    const float spin = spinning * dt, cs = std::cos(spin), sn = std::sin(spin);
    m_side = unit(m_side - up * dot(m_side, up));
    m_side = m_side * cs + cross(m_side, up) * sn;
    if (kind == Kind::Record)
        spinning = ease(spinning, 3.49f, 0.5f, dt);
    else if (kind == Kind::Sail)        /* its broad side to the viewer, more or less */
        spinning = ease(spinning, -1.4f * (m_side.z + 0.35f * drift(now * 0.10, 70 + own)), 2, dt);
    else
        spinning = ease(spinning, 0.25f * drift(now * 0.11, 70 + own), 0.5f, dt);
    /* how far closed it is, and its soft edge behind that; the outer side of a turn pulls harder */
    const float q = k.quick > 0 ? squeeze_at(beat, k.close) * depth : 0.3f * drift(now * 0.7, 30 + own);
    const float dq = dt > 1e-4f ? (q - m_q) / dt : 0;
    m_q = q;
    m_curl = ease(m_curl, std::max(-0.75f, std::min(0.75f, -0.17f * dq)), 11, dt);
    const Vec away = to - up * dot(to, up);
    m_pull = m_pull + (jelly::at_most(away * -0.9f, 0.5f) - m_pull) * (1 - std::exp(-5 * dt));
    flash = ease(flash, 0, 2.6f, dt);
    trail(was, current, now, h, steps);
    shed(now, dt);
}

/* How the strange one goes about: it stands quite still, and is off in a straight line, and stands
 * still again. What moves it nobody can see. */
void Medusa::dart(Point there, float deep, float pace, bool held, Point current, double now, float dt)
{
    const float S = s(), was = S;
    const Vec far{there.x - at.x, at.y - there.y, (deep - z) * kDeep};
    const float d = jelly::size(far) / S;
    const int64_t leg = (int64_t)((now + own % 100 * 0.13) / 1.10);
    const float turn = (float)std::fmod(now + own % 100 * 0.7, 21.0);
    const bool shows = turn < 6.5f && d < 9 && pace < 2.2f;      /* it has stopped to shine at something */
    if (leg != m_leg) {
        m_leg = leg;
        const uint32_t n = own * 11 + (uint32_t)leg;
        const bool goes = !shows && d > 0.45f && (hash(n) > 0.40f || d > 7 || pace > 2);
        Vec way = unit(far);
        if (goes && d > 3)                  /* not always straight there */
            way = unit(way + Vec{hash(n + 1) - 0.5f, hash(n + 2) - 0.5f, 0.4f * (hash(n + 3) - 0.5f)} * 1.3f);
        m_dart = goes ? way * (S * std::min(2.6f * std::max(0.6f, pace), 1.7f * d)) : Vec{0, 0, 0};
    }
    if (dot(m_dart, far) < 0)
        m_dart = {0, 0, 0};
    const Vec hover{0, 0.055f * S * (float)std::sin(now * 1.9 + own % 7), 0};
    const Vec want = held ? far * 6 + hover : m_dart + hover;
    v = v + (want - v) * (1 - std::exp(-13 * dt));
    at.x += v.x * dt, at.y -= v.y * dt, z = std::max(s_round ? kLeast : -0.1f, std::min(1.5f, z + v.z * dt / kDeep));
    up = unit(up + (unit(Vec{0.16f * v.x / S, 1, 0.10f + 0.16f * v.z / S}) - up) * (1 - std::exp(-7 * dt)));
    m_side = unit(m_side - up * dot(m_side, up));
    const float spin = 0.55f * dt, cs = std::cos(spin), sn = std::sin(spin);
    m_side = m_side * cs + cross(m_side, up) * sn;
    effort = ease(effort, clamp01(jelly::size(v) / S / 4), 6, dt);
    m_q = 0.35f * (float)std::sin(now * 1.1 + own % 5), m_curl = 0, m_pull = {0, 0, 0};
    m_beam = ease(m_beam, shows && turn > 0.8f && turn < 5.6f && jelly::size(v) < 0.6f * S && asleep < 0.4f ? 1.f : 0.f, 3.2f, dt);
    flash = ease(flash, 0, 2.6f, dt);
    trail(was, current, now, dt, 1);
    shed(now, dt);
}

float Medusa::high() const { return sheet_of(kind).high * kind_of(kind).tall * s(); }

/* What hangs from it: ropes in the water, that slip along themselves and drag across. */
void Medusa::trail(float was, Point current, double now, float h, int steps)
{
    const Kind &k = kind_of(kind);
    const float S = s(), grown = was > 1 ? S / was : 1;
    const Vec mid = middle(), flow{current.x, -current.y, 0};
    const bool heavy = k.hangs == Kind::Loose || k.hangs == Kind::Tickets || k.hangs == Kind::Bulbs || k.hangs == Kind::Beads || k.hangs == Kind::Vine || k.hangs == Kind::Folded;
    const float slip = std::exp(-1.3f * h), drag = std::exp(-(heavy ? 3.4f : 4.6f) * h);
    const float jet = k.quick > 0 ? push_at(beat, k.close) * depth : 0;
    const int n = ropes();
    for (int r = 0; r < n; r++) {
        Vec way;
        const Vec there = root(r, &way);
        Vec *p = m_rope[r], *u = m_rope_v[r];
        const float link = long_(r) * S / (kKnots - 1);
        if (!m_hung) {
            for (int j = 0; j < kKnots; j++)
                p[j] = mid + there + mix(way, {0, -1, 0}, std::min(1.f, 0.35f * (float)j)) * (link * (float)j), u[j] = v;
            continue;
        }
        if (grown != 1)                 /* it is nearer: so are they */
            for (int j = 0; j < kKnots; j++)
                p[j] = mid + (p[j] - mid) * grown;
        const Vec from = p[0], to = mid + there;
        const bool arm = r >= k.threads;
        const float weight = kind == Kind::Upside ? -1.6f : k.hangs == Kind::Raised && !arm ? -1.5f : k.hangs == Kind::Rain ? 3.2f : heavy ? 1.7f : arm ? 1.0f : 0.8f;
        for (int i = 1; i <= steps; i++) {
            Vec x[kKnots];
            x[0] = mix(from, to, (float)i / (float)steps);
            for (int j = 1; j < kKnots; j++) {
                const float t = (float)j / (kKnots - 1);
                Vec a{0, -weight * S, 0};
                const uint32_t id = 200 + 40 * (own & 0xffff) + 3 * (uint32_t)r;
                a = a + Vec{drift(now * 0.5 + t * 0.8, id), 0.4f * drift(now * 0.45 + t * 0.8, id + 1), 0.8f * drift(now * 0.4 + t * 0.8, id + 2)} * (1.9f * S * t * (1 - 0.7f * asleep));
                a = a - up * (0.16f * S * jet * (1 - 0.6f * t));
                const Vec along = unit(p[j] - p[j - 1]), by = u[j] - flow;
                const float l = dot(by, along);
                u[j] = flow + along * (l * slip) + (by - along * l) * drag + a * h;
                x[j] = p[j] + u[j] * h;
            }
            for (int pass = 0; pass < 3; pass++) {
                x[1] = mix(x[1], x[0] + way * link, 0.22f);
                for (int j = 1; j < kKnots; j++) {
                    const Vec d = x[j] - x[j - 1];
                    const float l = std::max(1e-3f, jelly::size(d));
                    const Vec fix = d * ((l - link) / l * (j == 1 ? 1.f : 0.5f));
                    x[j] = x[j] - fix;
                    if (j > 1)
                        x[j - 1] = x[j - 1] + fix;
                }
            }
            for (int j = 1; j < kKnots; j++) {
                u[j] = jelly::at_most((x[j] - p[j]) * (1 / h), 14 * S);
                p[j] = x[j];
            }
            p[0] = x[0];
        }
    }
    m_hung = true;
}

/* Some leave something behind them in the water. */
void Medusa::shed(double now, float dt)
{
    const Kind &k = kind_of(kind);
    const float rate = kind == Kind::Ticket ? 5.f : k.hangs == Kind::Sparks ? 26.f : kind == Kind::Snow ? 3.f : kind == Kind::Lantern ? 2.2f : kind == Kind::Sky ? 6.f : 0.f;
    for (Crumb &c : m_crumb) {
        if (c.t >= c.lasts)
            continue;
        c.t += dt;
        const float hold = std::exp(-1.6f * dt);
        c.v = {c.v.x * hold, c.v.y * hold + (kind == Kind::Lantern ? -14.f : k.hangs == Kind::Sparks ? 60.f : 9.f) * dt};
        c.at = {c.at.x + c.v.x * dt, c.at.y + c.v.y * dt};
    }
    if (rate <= 0)
        return;
    m_crumbs += dt * rate * (1 - 0.8f * asleep);
    if (m_crumbs < 1)
        return;
    m_crumbs -= std::floor(m_crumbs);
    for (Crumb &c : m_crumb)
        if (c.t >= c.lasts) {
            const uint32_t n = own * 17 + (uint32_t)(int64_t)(now * 1000);
            const float a = 2 * kPi * hash(n), S = s();
            const int rope = k.threads ? (int)(hash(n + 1) * (float)k.threads) % k.threads : 0;
            const bool sparks = k.hangs == Kind::Sparks;
            c.at = k.threads ? knot(rope, sparks ? kKnots - 1 : 1 + (int)(hash(n + 2) * (kKnots - 2))) : at;
            c.v = {(sparks ? 1.6f : 0.10f) * S * std::cos(a) + 0.3f * v.x, (sparks ? 1.6f : 0.10f) * S * std::sin(a) - 0.3f * v.y};
            c.t = 0, c.lasts = (sparks ? 0.35f : 1.6f) * (0.7f + 0.8f * hash(n + 3)), c.r = 0.6f + 0.8f * hash(n + 4);
            break;
        }
}

/* --- what it looks like ----------------------------------------------------------------------------------- */

/* The wall of its bell: the half that looks at the viewer, or the other, seen through that. */
template <typename Tint> static void wall(gfx::Drawing &d, const Point (&q)[kDown + 1][kRound + 1], const float (&facing)[kDown + 1][kRound + 1], int down, int round, bool near, bool flat, Tint tint)
{
    static Tinted p[4 * kDown * kRound];
    static uint16_t t[6 * kDown * kRound];
    int n = 0, m = 0;
    if (flat) {                         /* each piece has one colour */
        for (int j = 0; j < down; j++)
            for (int i = 0; i < round; i++) {
                if ((facing[j][i] + facing[j][i + 1] + facing[j + 1][i] + facing[j + 1][i + 1] > 0) != near)
                    continue;
                const uint32_t c = tint(j, i, true);
                const Point e[4] = {q[j][i], q[j][i + 1], q[j + 1][i + 1], q[j + 1][i]};
                for (const int k : {0, 1, 2, 0, 2, 3})
                    t[m++] = (uint16_t)(n + k);
                for (const Point &o : e)
                    p[n++] = {o.x, o.y, c};
            }
    } else {
        for (int j = 0; j <= down; j++)
            for (int i = 0; i <= round; i++)
                p[n++] = {q[j][i].x, q[j][i].y, tint(j, i, false)};
        for (int j = 0; j < down; j++)
            for (int i = 0; i < round; i++) {
                if ((facing[j][i] + facing[j][i + 1] + facing[j + 1][i] + facing[j + 1][i + 1] > 0) != near)
                    continue;
                const int a = j * (round + 1) + i, b = a + 1, c = a + round + 1, e = c + 1;
                if (j)
                    t[m++] = (uint16_t)a, t[m++] = (uint16_t)b, t[m++] = (uint16_t)c;
                t[m++] = (uint16_t)b, t[m++] = (uint16_t)e, t[m++] = (uint16_t)c;
            }
    }
    if (m)
        d.surface(p, n, t, m);
}

/* What hangs below a balloon: its four corners, from the left above, round. */
Medusa::Basket Medusa::basket() const
{
    const float S = s(), half = 0.13f * S, high = 0.15f * S;
    Point m = knot(kind_of(kind).threads, kKnots - 1);
    const Point top = knot(kind_of(kind).threads, 0), u = gfx::mesh_unit(m.x - top.x, m.y - top.y), side{u.y, -u.x};
    return {{{m.x - side.x * half, m.y - side.y * half}, {m.x + side.x * half, m.y + side.y * half}, {m.x + side.x * 0.8f * half + u.x * high, m.y + side.y * 0.8f * half + u.y * high}, {m.x - side.x * 0.8f * half + u.x * high, m.y - side.y * 0.8f * half + u.y * high}}};
}

void Medusa::draw_rope(gfx::Drawing &d, gfx::Drawing &light, const Coat &c, int rope, float a, double now) const
{
    const Kind &k = kind_of(kind);
    const float S = s(), w = std::max(0.85f, S * 0.022f);
    Point r[kKnots];
    for (int j = 0; j < kKnots; j++)
        r[j] = knot(rope, j);
    const int n = S * s_closer < 34 ? 10 : S * s_closer < 80 ? 16 : 24;
    Inked p[40];
    const auto put = [&](int i, Point q, float wide, uint32_t col) { p[i] = {q.x, q.y, wide, col}; };
    uint32_t root_c = c.thread, tip_c = c.tip;
    if (kind == Kind::TestCard)
        root_c = tip_c = kBars[rope % 7];
    if (kind == Kind::Clock || kind == Kind::Balloon)
        root_c = tip_c = c.thread;
    if (kind == Kind::Eclipse)          /* (nothing is seen in front of it) */
        root_c = 0xff100400u;
    if (kind == Kind::Balloon) {        /* to a corner of the basket */
        const Basket b = basket();
        const Point from = r[0], to = b.corner[rope % 4 == 1 || rope % 4 == 2 ? 0 : 1];
        put(0, from, 0.8f * w, alpha(root_c, 0.9f * a)), put(1, to, 0.8f * w, alpha(root_c, 0.9f * a));
        d.line(p, 2);
        return;
    }
    switch (k.hangs) {
    case Kind::Circuit: {               /* down, and square across at its bends */
        const float jog = 0.05f * S * (rope % 2 ? 1 : -1);
        const auto off = [&](float t) { return t < 0.24f + 0.03f * (float)(rope % 3) ? 0.f : t < 0.60f ? jog : t < 0.84f ? -0.6f * jog : 0.3f * jog; };
        int m = 0;
        float was = 0;
        for (int i = 0; i < n && m < 38; i++) {
            const float t = (float)i / (float)(n - 1), o = off(t);
            const Point q = spline(r, kKnots, t * (kKnots - 1)), e = spline(r, kKnots, t * (kKnots - 1) + 0.2f), f = spline(r, kKnots, t * (kKnots - 1) - 0.2f);
            const Point u = gfx::mesh_unit(e.x - f.x, e.y - f.y);
            const uint32_t col = alpha(blend(root_c, tip_c, t), a * (1 - 0.35f * t));
            if (o != was)
                put(m++, {q.x - u.y * was - u.x * 0.02f * S, q.y + u.x * was - u.y * 0.02f * S}, w * 1.2f * (1 - 0.35f * t), col);
            put(m++, {q.x - u.y * o, q.y + u.x * o}, w * 1.2f * (1 - 0.35f * t), col);
            was = o;
        }
        d.line(p, m);
        disc(d, {p[m - 1].x, p[m - 1].y}, 1.5f * w, alpha(tip_c, a), alpha(tip_c, a));
        return;
    }
    case Kind::Tickets: {               /* a strip of them, that turns as it hangs: gold on the one side, darker on the other */
        const int many = std::max(4, (int)std::lround(long_(rope) / 0.150f));
        const float wide = 0.066f * S;
        for (int i = 0; i < many; i++) {
            const float t0 = ((float)i + 0.06f) / (float)many, t1 = ((float)i + 0.94f) / (float)many, tm = (t0 + t1) / 2;
            const Point u = spline(r, kKnots, t0 * (kKnots - 1)), v2 = spline(r, kKnots, t1 * (kKnots - 1));
            const Point along = gfx::mesh_unit(v2.x - u.x, v2.y - u.y), side{-along.y, along.x};
            const float turn = std::cos(0.9f * drift(now * 0.23 + tm * 1.2, 5000 + own * 3 + (uint32_t)rope) * 2.2f + 0.5f * (float)rope), half = wide * std::max(0.16f, std::fabs(turn));
            const float shine = std::pow(clamp01(0.5f + 0.5f * std::sin(8 * tm - (float)now * 2.4f + (float)rope)), 6.f);
            const uint32_t gold = blend(turn > 0 ? 0xffffcf58u : 0xffb3761cu, 0xfffff8dcu, 0.60f * shine);
            const Point q[4] = {{u.x - side.x * half, u.y - side.y * half}, {u.x + side.x * half, u.y + side.y * half}, {v2.x + side.x * half, v2.y + side.y * half}, {v2.x - side.x * half, v2.y - side.y * half}};
            const Point mid{(u.x + v2.x) / 2, (u.y + v2.y) / 2};
            d.shape(q, 4, mid, alpha(gold, 0.94f * a), alpha(blend(gold, 0xff9a5a10u, 0.45f), 0.94f * a));
            if (S > 60)
                disc(d, mid, 0.34f * half, alpha(0xff7a4410u, 0.75f * a), alpha(0xff7a4410u, 0.75f * a));
        }
        return;
    }
    case Kind::Folded: {                /* a strip of paper, back and forth */
        const int many = std::max(5, (int)std::lround(long_(rope) / 0.10f));
        const float wide = 0.055f * S;
        for (int i = 0; i < many; i++) {
            const Point u = spline(r, kKnots, (float)i / (float)many * (kKnots - 1)), v2 = spline(r, kKnots, (float)(i + 1) / (float)many * (kKnots - 1));
            const Point along = gfx::mesh_unit(v2.x - u.x, v2.y - u.y), side{-along.y, along.x};
            const float a0 = i % 2 ? 0.5f : -0.5f, a1 = -a0, half = wide * (1 - 0.5f * (float)i / (float)many);
            const Point q[4] = {{u.x + side.x * (a0 * wide - half), u.y + side.y * (a0 * wide - half)}, {u.x + side.x * (a0 * wide + half), u.y + side.y * (a0 * wide + half)}, {v2.x + side.x * (a1 * wide + half), v2.y + side.y * (a1 * wide + half)}, {v2.x + side.x * (a1 * wide - half), v2.y + side.y * (a1 * wide - half)}};
            const uint32_t col = rope % 3 == 1 ? c.tip : c.thread, lit = blend(col, 0xff000000u, i % 2 ? 0.30f : 0.02f);
            d.shape(q, 4, {(q[0].x + q[2].x) / 2, (q[0].y + q[2].y) / 2}, alpha(lit, 0.96f * a), alpha(lit, 0.96f * a));
        }
        return;
    }
    case Kind::Rain: {                  /* it falls, in streaks, and thins out on the way */
        for (int i = 0; i < 4; i++) {
            const float t = (float)std::fmod(now * (0.75 + 0.1 * (rope % 3)) + 0.25 * i + 0.37 * rope, 1.0), t1 = std::min(1.f, t + 0.10f);
            const Point u = spline(r, kKnots, t * (kKnots - 1)), v2 = spline(r, kKnots, t1 * (kKnots - 1));
            const float aside = 0.07f * S * (hash((uint32_t)(rope * 5 + i) + own) - 0.5f), b = a * (1 - t) * std::min(1.f, 6 * t + 0.2f);
            const Inked e[2] = {{u.x + aside, u.y, 0.4f * w, alpha(c.thread, 0.1f * b)}, {v2.x + aside, v2.y, 1.1f * w, alpha(c.tip, 0.85f * b)}};
            d.line(e, 2);
        }
        return;
    }
    case Kind::Loose: {                 /* pieces, one below the other, that nothing holds together */
        constexpr int many = 9;
        for (int i = 0; i < many; i++) {
            const float t0 = ((float)i + 0.16f) / many, t1 = ((float)i + 0.74f) / many, tm = (t0 + t1) / 2;
            const Point x = spline(r, kKnots, t0 * (kKnots - 1)), y = spline(r, kKnots, t1 * (kKnots - 1));
            const float pulse = std::pow(clamp01(0.5f + 0.5f * std::sin(5.5f * tm - (float)now * 3.1f + 0.9f * (float)rope)), 4.f), wide = S * 0.050f * (1.05f - 0.70f * tm);
            const uint32_t col = blend(root_c, tip_c, tm);
            const Inked e[2] = {{x.x, x.y, wide, alpha(blend(col, 0xff0c1020u, 0.35f * (1 - pulse)), 0.95f * a)}, {y.x, y.y, 0.8f * wide, alpha(blend(col, 0xff0c1020u, 0.35f * (1 - pulse)), 0.95f * a)}};
            d.line(e, 2);
            const Point m{(x.x + y.x) / 2, (x.y + y.y) / 2};
            light.glow(m, 0.11f * S * (1.1f - 0.5f * tm), 0.11f * S * (1.1f - 0.5f * tm), alpha(col, (0.18f + 0.75f * pulse) * a));
        }
        return;
    }
    case Kind::Ribbon: {                /* tape: shiny on one side, and it twists */
        for (int i = 0; i < n; i++) {
            const float t = (float)i / (float)(n - 1), turn = std::cos(7 * t + (float)rope + 1.6f * drift(now * 0.2 + t, 5200 + own + (uint32_t)rope));
            const float shine = std::pow(clamp01(0.5f + 0.5f * std::sin(11 * t - (float)now * 1.7f + (float)rope)), 8.f);
            put(i, spline(r, kKnots, t * (kKnots - 1)), S * 0.050f * std::max(0.18f, std::fabs(turn)), alpha(blend(turn > 0 ? c.tip : c.thread, 0xffffe8d0u, 0.7f * shine), 0.95f * a));
        }
        d.line(p, n);
        return;
    }
    case Kind::Links: {                 /* one after the other after the other: each of them is one of the colony */
        constexpr int many = 34;
        Point was = r[0];
        for (int i = 1; i <= many; i++) {
            const float t = (float)i / many, go = 0.5f + 0.5f * std::sin(0.55f * (float)i - (float)now * 2.6f), on = 0.35f + 0.65f * go * go;
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            const uint32_t col = blend(c.thread, c.tip, clamp01(1.3f * t - 0.1f));
            const Inked e[2] = {{was.x, was.y, 0.9f * w, alpha(col, 0.55f * a)}, {q.x, q.y, 0.9f * w, alpha(col, 0.55f * a)}};
            d.line(e, 2);
            const Point along = gfx::mesh_unit(q.x - was.x, q.y - was.y);
            const float side = i % 2 ? 1.f : -1.f, l = S * (0.42f - 0.22f * t) * (0.8f + 0.2f * drift(now * 0.7 + i, 5300 + own));
            const Point out{q.x + (-along.y * side + 0.5f * along.x) * l, q.y + (along.x * side + 0.5f * along.y) * l + 0.12f * S};
            const Inked f[3] = {{q.x, q.y, 0.9f * w, alpha(col, 0.7f * a)}, {(q.x + out.x) / 2 - along.y * side * 0.06f * S, (q.y + out.y) / 2, 0.7f * w, alpha(col, 0.5f * a)}, {out.x, out.y, 0.4f * w, alpha(col, 0.08f * a)}};
            d.line(f, 3);
            light.glow(q, 0.20f * S * (1.1f - 0.5f * t), 0.20f * S * (1.1f - 0.5f * t), alpha(col, 0.50f * on * a));
            light.glow(q, 0.055f * S, 0.055f * S, alpha(blend(col, 0xffffffffu, 0.6f), on * a));
            was = q;
        }
        return;
    }
    case Kind::Curtain: {               /* light, from this one to the next */
        Point o[kKnots];
        const int other = (rope + 1) % k.threads;
        for (int j = 0; j < kKnots; j++)
            o[j] = knot(other, j);
        constexpr int rows = 14, cols = 5;
        Tinted q[(rows + 1) * (cols + 1)];
        uint16_t t[6 * rows * cols];
        int m = 0;
        for (int j = 0; j <= rows; j++)
            for (int i = 0; i <= cols; i++) {
                const float f = (float)j / rows, u = (float)i / cols, id = (float)rope + u;
                const float reach_ = 0.72f + 0.28f * drift(id * 1.7 + now * 0.21, 6000 + own);
                const Point x = spline(r, kKnots, f * reach_ * (kKnots - 1)), y = spline(o, kKnots, f * reach_ * (kKnots - 1));
                const float ray = 0.35f + 0.65f * std::pow(clamp01(0.5f + 0.5f * drift(id * 4.1 - now * 0.35, 6100 + own)), 1.6f), wave = 0.72f + 0.28f * std::sin(5 * f - (float)now * 1.3f + id);
                const uint32_t col = f < 0.5f ? blend(c.thread, 0xff48e0ffu, f * 1.2f) : blend(blend(c.thread, 0xff48e0ffu, 0.6f), c.tip, (f - 0.5f) * 2);
                q[j * (cols + 1) + i] = {x.x + (y.x - x.x) * u, x.y + (y.y - x.y) * u, alpha(col, 0.62f * a * ray * wave * std::pow(1 - f, 0.8f) * std::min(1.f, 6 * f + 0.25f))};
                if (j < rows && i < cols) {
                    const int e = j * (cols + 1) + i;
                    for (const int g : {e, e + 1, e + cols + 1, e + 1, e + cols + 2, e + cols + 1})
                        t[m++] = (uint16_t)g;
                }
            }
        light.surface(q, (rows + 1) * (cols + 1), t, m);
        return;
    }
    case Kind::Dots: {                  /* one by one, and only just joined */
        const int many = kind == Kind::Sky ? 16 : 7;
        for (int i = 0; i < n; i++) {
            const float t = (float)i / (float)(n - 1);
            put(i, spline(r, kKnots, t * (kKnots - 1)), 0.55f * w, alpha(c.thread, 0.34f * a * (1 - 0.6f * t)));
        }
        d.line(p, n);
        for (int i = 1; i <= many; i++) {
            const float t = (float)i / (float)many, tw = 0.6f + 0.4f * drift(now * 1.1, 7000 + own + 16 * (uint32_t)rope + (uint32_t)i);
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            const float g = (kind == Kind::Crystal ? 0.050f : 0.026f) * S * (1.2f - 0.6f * t);
            if (kind == Kind::Crystal) {
                const Point e[4] = {{q.x, q.y - 1.5f * g}, {q.x + g, q.y}, {q.x, q.y + 1.5f * g}, {q.x - g, q.y}};
                d.shape(e, 4, {q.x - 0.3f * g, q.y - 0.4f * g}, alpha(0xffffffffu, 0.95f * a), alpha(blend(c.thread, hue(0.1f * (float)i + 0.05f * (float)now), 0.45f), 0.80f * a));
            } else {
                light.glow(q, 5 * g, 5 * g, alpha(c.thread, 0.55f * a * tw));
                light.glow(q, 1.6f * g + 0.6f, 1.6f * g + 0.6f, alpha(c.tip, a * tw));
            }
        }
        return;
    }
    case Kind::Vine: {                  /* it curls */
        for (int i = 0; i < n; i++) {
            const float t = (float)i / (float)(n - 1), curl = 0.075f * S * t;
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            put(i, {q.x + curl * std::sin(17 * t + (float)rope), q.y + 0.6f * curl * std::cos(17 * t + (float)rope)}, w * 1.5f * (1 - 0.55f * t), alpha(blend(root_c, tip_c, t), a));
        }
        d.line(p, n);
        return;
    }
    default: break;
    }
    /* a thread, and what is on it */
    const bool stiff = k.hangs == Kind::Antenna, faint = kind == Kind::Ghost;
    for (int i = 0; i < n; i++) {
        const float t = (float)i / (float)(n - 1);
        const Point q = spline(r, kKnots, t * (kKnots - 1));
        put(i, q, w * (stiff ? 1.0f : k.hangs == Kind::Beads || k.hangs == Kind::Bulbs ? 0.8f : 1.25f - 0.85f * t), alpha(blend(root_c, tip_c, t), a * (faint ? 0.55f * (1 - t) : 0.95f - 0.35f * t)));
    }
    d.line(p, n);
    const Point end{p[n - 1].x, p[n - 1].y};
    if (stiff) {
        disc(d, end, 2.0f * w, alpha(tip_c, a), alpha(tip_c, a));
        const float on = hash((uint32_t)(int64_t)(now * 9) * 31 + (uint32_t)rope + own) > 0.8f ? 1.f : 0.25f;
        light.glow(end, 7 * w, 7 * w, alpha(c.light, 0.7f * a * on));
    } else if (k.hangs == Kind::Beads && kind != Kind::Comb) {
        for (const float t : {0.36f, 0.68f, 1.f}) {
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            disc(d, q, 0.030f * S, alpha(blend(c.tip, 0xffffffffu, 0.4f), a), alpha(c.tip, a));
            light.glow(q, 0.09f * S, 0.09f * S, alpha(c.light, 0.5f * a));
        }
    } else if (kind == Kind::Comb) {    /* a fringe, all along one side of it */
        for (int i = 2; i < n; i++) {
            const float t = (float)i / (float)(n - 1), l = 0.10f * S * (1 - 0.6f * t);
            const Inked e[2] = {{p[i].x, p[i].y, 0.55f * w, alpha(c.thread, 0.6f * a)}, {p[i].x + l * drift(now * 0.6 + t * 3, 80 + own), p[i].y + l, 0.3f * w, alpha(c.thread, 0.15f * a)}};
            d.line(e, 2);
        }
    } else if (k.hangs == Kind::Bulbs) {
        for (int i = 1; i <= 6; i++) {
            const float t = (float)i / 6 - 0.05f;
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            const uint32_t col = kBulbs[(uint32_t)(i + rope * 2) % 5];
            const float on = 0.35f + 0.65f * smoothstep(clamp01(0.5f + 1.6f * (float)std::sin(now * 1.5 + (double)((i + rope) % 3) * 2.1)));
            disc(d, q, 0.026f * S, alpha(blend(col, 0xffffffffu, 0.55f * on), a), alpha(col, a));
            light.glow(q, 0.13f * S, 0.13f * S, alpha(col, 0.75f * a * on));
        }
    } else if (k.hangs == Kind::Sparks) {
        light.glow(end, 0.16f * S, 0.16f * S, alpha(c.light, 0.9f * a));
        const uint32_t n0 = (uint32_t)(int64_t)(now * 24) * 101 + (uint32_t)rope * 7 + own;
        for (int i = 0; i < 6; i++) {
            const float w0 = 2 * kPi * hash(n0 + (uint32_t)i), l = S * (0.05f + 0.13f * hash(n0 + 50 + (uint32_t)i));
            const Inked e[2] = {{end.x, end.y, 0.7f * w, alpha(0xfffffbe8u, a)}, {end.x + l * std::cos(w0), end.y + l * std::sin(w0), 0.35f * w, alpha(c.light, 0)}};
            light.line(e, 2);
        }
    } else if (kind == Kind::Wire || kind == Kind::Thimble || kind == Kind::Box || kind == Kind::TestCard) {
        disc(d, end, 1.1f * w, alpha(tip_c, 0.9f * a), alpha(tip_c, 0.9f * a));
    }
}

/* An arm under its middle: a ribbon with a ruffled edge, or a bud on a stalk. */
void Medusa::draw_arm(gfx::Drawing &d, const Coat &c, int rope, float a, double now) const
{
    const float S = s(), w = std::max(0.8f, S * 0.02f);
    Point r[kKnots];
    for (int j = 0; j < kKnots; j++)
        r[j] = knot(rope, j);
    if (kind == Kind::Upside) {         /* a small bush: twigs on both sides, and leaves on those, for the sun */
        const int many = S * s_closer > 90 ? 8 : S * s_closer > 40 ? 6 : 4;
        Inked p[16];
        for (int i = 0; i < 16; i++) {
            const float t = (float)i / 15;
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            p[i] = {q.x, q.y, S * 0.034f * (1.15f - 0.75f * t), alpha(blend(c.arm, 0xffffffffu, 0.35f * t), 0.92f * a)};
        }
        d.line(p, 16);
        for (int i = 0; i <= many; i++) {
            const float t = 0.16f + 0.84f * (float)i / (float)many;
            const Point q = spline(r, kKnots, t * (kKnots - 1)), e = spline(r, kKnots, t * (kKnots - 1) + 0.3f), f = spline(r, kKnots, t * (kKnots - 1) - 0.3f), u = gfx::mesh_unit(e.x - f.x, e.y - f.y);
            for (const float side : {-1.f, 1.f}) {
                const uint32_t n = own * 3 + (uint32_t)(rope * 40 + i * 2) + (side > 0);
                const float l = S * (0.075f + 0.075f * hash(n)) * (1.15f - 0.45f * t), g = 0.75f + 0.25f * drift(now * 0.5 + 0.7 * i + rope, 3300 + own) + 0.35f * (hash(n + 7) - 0.5f);
                const Point way{u.x * std::cos(g) - u.y * side * std::sin(g), u.y * std::cos(g) + u.x * side * std::sin(g)}, tip{q.x + way.x * l, q.y + way.y * l};
                const Inked twig[2] = {{q.x, q.y, 0.014f * S, alpha(blend(c.arm, 0xffffffffu, 0.2f), 0.85f * a)}, {tip.x, tip.y, 0.010f * S, alpha(blend(c.arm, 0xffffffffu, 0.35f), 0.85f * a)}};
                d.line(twig, 2);
                /* a leaf: most of them pale, some in its own colour */
                const bool special = hash(n + 11) > 0.45f;
                const uint32_t leaf = special ? blend(c.tip, 0xffffffffu, 0.30f * hash(n + 13)) : blend(0xffe8dcb8u, 0xffa8b070u, 0.6f * hash(n + 13));
                const float big = S * (special ? 0.030f : 0.022f) * (0.8f + 0.5f * hash(n + 17));
                const Point m{tip.x + way.x * 0.7f * big, tip.y + way.y * 0.7f * big};
                Point oval[8];
                for (int j = 0; j < 8; j++) {
                    const float w0 = kPi / 4 * (float)j, x = 1.45f * big * std::cos(w0), y = 0.78f * big * std::sin(w0);
                    oval[j] = {m.x + way.x * x - way.y * y, m.y + way.y * x + way.x * y};
                }
                d.shape(oval, 8, {m.x - 0.2f * big, m.y - 0.3f * big}, alpha(blend(leaf, 0xffffffffu, 0.30f), 0.96f * a), alpha(blend(leaf, 0xff000000u, 0.18f), 0.94f * a));
            }
        }
        return;
    }
    if (kind == Kind::Balloon) {        /* a basket */
        const Basket b = basket();
        const Point *q = b.corner;
        d.shape(q, 4, {(q[0].x + q[2].x) / 2, (q[0].y + q[2].y) / 2}, alpha(0xffc48a50u, a), alpha(0xff7a4c24u, a));
        gfx::Inked e[2] = {{q[0].x, q[0].y, 2.2f * w, alpha(0xffe8c088u, a)}, {q[1].x, q[1].y, 2.2f * w, alpha(0xffe8c088u, a)}};
        d.line(e, 2);
        return;
    }
    if (kind == Kind::Wire || S < 30) {
        Inked p[12];
        for (int i = 0; i < 12; i++) {
            const float t = (float)i / 11;
            const Point q = spline(r, kKnots, t * (kKnots - 1));
            p[i] = {q.x, q.y, w * (kind == Kind::Wire ? 1.0f : 1.8f - 1.2f * t), alpha(c.arm, 0.62f * a * (1 - 0.6f * t))};
        }
        d.line(p, 12);
        return;
    }
    /* A ribbon, wavy on both sides, each by itself: the wave goes down it. */
    constexpr int most = 46;
    const int n = S * s_closer > 90 ? most : 26;
    Tinted q[3 * most];
    uint16_t t[12 * (most - 1)];
    Inked e[2][most];
    int m = 0;
    const bool many = kind_of(kind).arms > 4;       /* (short ones, and broad) */
    const float wide = (kind == Kind::Moon ? 0.055f : kind == Kind::Sky ? 0.050f : kind == Kind::Phantom ? 0.13f : many ? 0.078f : 0.062f) * S, folds = kind == Kind::Moon || many ? 13.f : kind == Kind::Phantom ? 17.f : 22.f;
    for (int i = 0; i < n; i++) {
        const float f = (float)i / (float)(n - 1);
        const Point o = spline(r, kKnots, f * (kKnots - 1)), x = spline(r, kKnots, f * (kKnots - 1) + 0.25f), y = spline(r, kKnots, f * (kKnots - 1) - 0.25f);
        const Point u = gfx::mesh_unit(x.x - y.x, x.y - y.y);
        const float l = wide * std::pow(std::sin(kPi * std::pow(0.04f + 0.93f * f, 0.55f)), 0.8f), go = folds * f - (float)now * 1.4f + 2.1f * (float)rope;
        const float left = l * (1 + 0.55f * std::sin(go) + 0.22f * std::sin(1.9f * go)), right = l * (1 + 0.55f * std::sin(go + 2.2f) + 0.22f * std::sin(1.7f * go + 1));
        const float b = a * (1 - 0.72f * f), sheer = 0.40f + 0.25f * std::sin(go + 0.8f);
        const Point p1{o.x - u.y * left, o.y + u.x * left}, p2{o.x + u.y * right, o.y - u.x * right};
        q[3 * i] = {p1.x, p1.y, alpha(c.arm, 0.16f * b)}, q[3 * i + 1] = {o.x, o.y, alpha(blend(c.arm, c.inner, 0.25f), sheer * b)}, q[3 * i + 2] = {p2.x, p2.y, alpha(c.arm, 0.16f * b)};
        e[0][i] = {p1.x, p1.y, 0.75f * w, alpha(c.arm, 0.62f * b)}, e[1][i] = {p2.x, p2.y, 0.75f * w, alpha(c.arm, 0.62f * b)};
        if (i + 1 < n)
            for (int g = 0; g < 2; g++)
                for (const int o2 : {3 * i + g, 3 * i + g + 1, 3 * i + g + 3, 3 * i + g + 1, 3 * i + g + 4, 3 * i + g + 3})
                    t[m++] = (uint16_t)o2;
    }
    d.surface(q, 3 * n, t, m);
    if (S > 46) {
        d.line(e[0], n);
        d.line(e[1], n);
    }
}

/* What is about the strange one, behind it and before it: signs that nobody has read yet, going round
 * it, and what it shines with. */
void Medusa::draw_alien(gfx::Drawing &d, gfx::Drawing &light, const Shape &o, const Coat &c, float a, double now, bool front) const
{
    const float S = s(), w = std::max(0.85f, S * 0.022f);
    if (S * s_closer < 30)
        return;
    constexpr int signs = 14;
    const float turn = (float)std::fmod(now * 0.23, 2.0 * kPi), high = 0.34f * o.top + 0.05f * (float)std::sin(now * 0.7);
    for (int i = 0; i < signs; i++) {
        const float angle = turn + 2 * kPi * (float)i / signs;
        const Vec p = o.place(0.86f, high + 0.05f * std::sin(3 * angle), angle);
        const float to = dot(p, s_eye.to) / (0.86f * S);
        if ((to > 0) != front)
            continue;
        const uint32_t n = own * 5 + (uint32_t)i * 101 + (uint32_t)(int64_t)(now / 6.5 + 0.37 * i) * 977;       /* (it changes) */
        const float t = (float)std::fmod(now / 6.5 + 0.37 * i, 1.0), on = clamp01(std::min(t, 1 - t) * 9) * (front ? 0.95f : 0.38f), big = 0.052f * S * (1 + 0.22f * to);
        const Point m = seen(p), next = seen(o.place(0.86f, high, angle + 0.05f));
        const float narrow = std::max(0.12f, std::min(1.f, std::fabs(next.x - m.x) / (0.043f * S)));       /* seen from its side */
        const auto spot = [&](uint32_t v) { return Point{m.x + ((float)(v % 3) - 1) * big * narrow, m.y + ((float)(v / 3 % 3) - 1) * big}; };
        const uint32_t col = alpha(blend(c.light, 0xffd8a8ffu, hash(n + 3)), on * a);
        uint32_t at_ = (uint32_t)(hash(n + 5) * 8.99f);
        for (int j = 0; j < 3; j++) {
            const uint32_t to_ = (at_ + 1 + (uint32_t)(hash(n + 11 + (uint32_t)j) * 7.99f)) % 9;
            const Point x = spot(at_), y = spot(to_);
            const Inked e[2] = {{x.x, x.y, 0.75f * w, col}, {y.x, y.y, 0.75f * w, col}};
            light.line(e, 2);
            at_ = to_;
        }
        if (hash(n + 17) > 0.5f) {
            const Point x = spot((uint32_t)(hash(n + 19) * 8.99f));
            light.glow(x, 0.030f * S, 0.030f * S, col);
        }
    }
    if (front || m_beam < 0.02f)
        return;
    /* the beam: straight down, whatever is there */
    constexpr int rows = 7;
    Tinted q[3 * rows];
    uint16_t t[12 * rows];
    int nt = 0;
    const Point from = seen({0, 0, 0});
    const float flicker = 0.92f + 0.08f * std::sin((float)now * 23), l = 2.3f * S * (0.3f + 0.7f * m_beam);
    for (int i = 0; i < rows; i++) {
        const float f = (float)i / (rows - 1), half = S * (0.24f + 0.40f * f), b = m_beam * flicker * (1 - f) * (1 - 0.3f * f) * a;
        q[3 * i] = {from.x - half, from.y + l * f, alpha(c.light, 0.05f * b)}, q[3 * i + 1] = {from.x, from.y + l * f, alpha(blend(c.light, 0xffffffffu, 0.35f), 0.52f * b)}, q[3 * i + 2] = {from.x + half, from.y + l * f, alpha(c.light, 0.05f * b)};
        if (i + 1 < rows)
            for (int g = 0; g < 2; g++)
                for (const int o2 : {3 * i + g, 3 * i + g + 1, 3 * i + g + 3, 3 * i + g + 1, 3 * i + g + 4, 3 * i + g + 3})
                    t[nt++] = (uint16_t)o2;
    }
    light.surface(q, 3 * rows, t, nt);
    for (int i = 0; i < 4; i++) {       /* rings that go up in it */
        const float f = 1 - (float)std::fmod(now * 0.55 + 0.25 * i, 1.0), half = S * (0.24f + 0.40f * f), b = m_beam * std::sin(kPi * f) * a;
        Inked e[20];
        for (int j = 0; j < 20; j++) {
            const float g = 2 * kPi * (float)j / 20;
            e[j] = {from.x + half * std::cos(g), from.y + l * f + 0.20f * half * std::sin(g), 0.6f * w, alpha(c.light, (std::sin(g) > 0 ? 0.55f : 0.20f) * b)};
        }
        light.line(e, 20, true);
    }
    for (uint32_t i = 0; i < 10; i++) { /* and what it takes with it */
        const float f = 1 - (float)std::fmod(now * (0.35 + 0.2 * hash(i * 7 + own)) + hash(i * 3 + own), 1.0), half = S * (0.20f + 0.34f * f);
        light.glow({from.x + half * (2 * hash(i * 13 + own) - 1) * 0.9f, from.y + l * f}, 0.026f * S, 0.026f * S, alpha(0xfff0fff8u, 0.9f * m_beam * std::sin(kPi * f) * a));
    }
    (void)d;
}

/* What is in it, seen through its glass. */
void Medusa::draw_inside(gfx::Drawing &d, gfx::Drawing &light, const Shape &o, const Coat &c, float a, double now) const
{
    const float S = s(), lit = clamp01(flash);
    const Point heart = seen(up * (0.55f * o.top * S));
    const float beat_ = std::max(0.f, m_q);
    const float glow = c.glow * (0.65f + 0.35f * beat_ + 0.8f * lit) * (1 - 0.6f * asleep);
    if (kind == Kind::Moon || kind == Kind::Ghost) {        /* four horseshoes */
        for (int g = 0; g < 4; g++) {
            const float mid = kPi / 2 * (float)g + kPi / 4;
            Inked p[13];
            for (int i = 0; i < 13; i++) {
                const float e = -2.35f + 4.7f * (float)i / 12, x = 0.205f - 0.092f * std::cos(e), y = 0.092f * std::sin(e);
                const float far = std::hypot(x, y), round = mid + std::atan2(y, x);
                /* just under the wall there */
                const Vec q = o.on(std::min(0.9f, 0.10f + far * 1.52f), round, 0.045f, -0.006f);
                const Point s2 = seen(q);
                p[i] = {s2.x, s2.y, S * 0.032f * (0.55f + 0.45f * std::cos(e * 0.6f)), alpha(c.inner, (kind == Kind::Ghost ? 0.5f : 0.92f) * a)};
            }
            d.line(p, 13);
        }
    }
    if (kind == Kind::Lantern || kind == Kind::Pumpkin) {   /* a flame, and it is never still */
        const float f = 0.80f + 0.12f * drift(now * 5, 40 + own) + 0.08f * drift(now * 11, 41 + own);
        light.glow(heart, 0.46f * S * f, 0.42f * S * f, alpha(c.light, 0.75f * a * glow));
        light.glow({heart.x, heart.y + 0.04f * S}, 0.15f * S, 0.20f * S * f, alpha(c.inner, 0.95f * a * glow));
        return;
    }
    if (kind == Kind::Box) {            /* in the middle of each side an eye: a dark spot in a light one */
        for (int g = 0; g < 4; g++) {
            const float angle = kPi / 2 * (float)g;
            const float f = o.faces(0.8f, angle);
            const Point q = o.seen(0.80f, angle);
            const float part = f > 0 ? 1.f : 0.35f;
            disc(d, q, 0.042f * S, alpha(c.inner, 0.9f * a * part), alpha(c.inner, 0.9f * a * part));
            disc(d, q, 0.020f * S, alpha(0xff102030u, a * part), alpha(0xff102030u, a * part));
        }
    }
    if (kind == Kind::Alien) {          /* a core, and three small moons that go round it */
        const Vec mid_ = up * (0.52f * o.top * S), b = cross(m_side, up);
        const Point m = seen(mid_);
        const float breath = 0.85f + 0.15f * std::sin((float)now * 2.3f), big = 0.115f * S;
        const auto moon = [&](int i, float back) {
            const float g = (float)std::fmod(now * (1.5 - 0.22 * i), 2.0 * kPi) + 2.1f * (float)i - back, far = (0.185f + 0.040f * (float)i) * S, tilt = 0.55f * (float)(i - 1);
            const Vec x = m_side * (std::cos(g) * far) + b * (std::sin(g) * far) + up * (std::cos(g + 1.1f * (float)i) * tilt * far * 0.75f);
            return std::pair<Point, float>{seen(mid_ + x), dot(x, s_eye.to)};
        };
        const auto moons = [&](bool front) {
            for (int i = 0; i < 3; i++) {
                const auto now_ = moon(i, 0);
                if ((now_.second > 0) != front)
                    continue;
                Inked t[9];
                for (int j = 0; j < 9; j++) {
                    const Point q = moon(i, 0.13f * (float)j).first;
                    t[j] = {q.x, q.y, 0.022f * S * (1 - 0.1f * (float)j), alpha(i == 1 ? c.tip : c.inner, 0.75f * (1 - (float)j / 8) * a)};
                }
                light.line(t, 9, false, true);
                disc(d, now_.first, 0.028f * S, alpha(0xffffffffu, a), alpha(i == 1 ? c.tip : c.inner, a));
            }
        };
        light.glow(m, 0.46f * S * breath, 0.46f * S * breath, alpha(c.light, 0.55f * a * glow));
        moons(false);
        disc(d, m, big, alpha(0xff06121au, 0.96f * a), alpha(0xff0a2a26u, 0.96f * a));
        Inked e[24];
        for (int i = 0; i < 24; i++)
            e[i] = {m.x + big * std::cos(2 * kPi * (float)i / 24), m.y + big * std::sin(2 * kPi * (float)i / 24), 0.016f * S, alpha(blend(c.light, 0xffffffffu, 0.5f), breath * a)};
        light.line(e, 24, true);
        light.glow({m.x - 0.3f * big, m.y - 0.35f * big}, 0.6f * big, 0.6f * big, alpha(0xffa8ffe0u, 0.7f * a));
        moons(true);
        return;
    }
    if (kind == Kind::Immortal) {       /* a stomach in the shape of a cross, very red */
        for (int g = 0; g < 4; g++) {
            const float angle = kPi / 2 * (float)g;
            disc(d, seen(o.place(0.10f, 0.50f * o.top, angle)), 0.095f * S, alpha(blend(c.inner, 0xffffffffu, 0.25f), a), alpha(c.inner, a));
        }
        light.glow(heart, 0.42f * S, 0.40f * S, alpha(c.inner, 0.6f * a * glow));
        return;
    }
    if (kind == Kind::Lava) {           /* it rises, and cools, and comes down */
        for (int i = 0; i < 6; i++) {
            const float t = 0.5f + 0.5f * std::sin((float)std::fmod(now * (0.23 + 0.05 * i), 2.0 * kPi) + 1.7f * (float)i), big = 0.075f + 0.055f * hash(own + (uint32_t)i), angle = 2.1f * (float)i + 0.4f * (float)std::sin(now * 0.3 + i);
            const Point q = seen(o.place(0.17f * hash(own + 9 + (uint32_t)i), o.top * (0.06f + 0.72f * t), angle));
            const float r1 = big * S * (1 + 0.25f * std::fabs(std::cos(kPi * t)));
            disc(d, q, r1, alpha(0xffffe08au, 0.95f * a), alpha(c.inner, 0.92f * a));
            light.glow(q, 2.2f * r1, 2.2f * r1, alpha(c.light, 0.40f * a));
        }
        return;
    }
    if (kind == Kind::Thimble)
        disc(d, seen(up * (0.62f * o.top * S)), 0.12f * S, alpha(blend(c.inner, 0xffffffffu, 0.4f), a), alpha(c.inner, a));
    if (kind == Kind::Stars || kind == Kind::Sky || kind == Kind::Record || kind == Kind::Comb || kind == Kind::Eclipse || kind == Kind::Disco || kind == Kind::Mended || kind == Kind::Storm || kind == Kind::Paper)
        return;
    light.glow(heart, 0.34f * S, 0.30f * S, alpha(c.inner, 0.42f * a * glow));
}

void Medusa::draw(gfx::Drawing &d, gfx::Drawing &light, const Coat &c, float a, double now) const
{
    const Kind &k = kind_of(kind);
    const float S = s();
    if (a < 0.02f || S < 3)
        return;
    const bool fine = S * s_closer > 34, large = S * s_closer > 110;
    if (kind == Kind::Glitch && !s_part) {      /* three of it, one of each colour, that have come apart */
        const uint32_t n = (uint32_t)(int64_t)(now * 11);
        const bool jumps = hash(n / 3 + own) > 0.72f;
        static const uint32_t part[3] = {0xffff2040u, 0xff20ff60u, 0xff3060ffu};
        for (int i = 0; i < 3; i++) {
            Medusa m = *this;
            const float by = S * (0.018f + (jumps ? 0.14f * hash(n * 5 + (uint32_t)i) : 0));
            m.at.x += by * (float)(i - 1) + (jumps ? 0.10f * S * (hash(n * 3) - 0.5f) : 0), m.at.y += jumps ? 0.06f * S * (hash(n * 7 + (uint32_t)i) - 0.5f) : 0;
            Coat o = c;
            o.top = o.rim = blend(part[i], 0xff000000u, 0.72f), o.line = o.thread = o.tip = o.inner = part[i], o.light = part[i];
            o.thin = 0.5f, o.thick = 0.6f;
            s_part = i + 1;
            m.draw(light, light, o, a, now);
            s_part = 0;
        }
        return;
    }
    static Shape o;
    int down = kind == Kind::Sky || large ? 12 : fine ? 6 : 4, round = kind == Kind::Sky || large ? 32 : fine ? 24 : 16;
    switch (kind) {
    case Kind::Crystal: down = 4, round = 8; break;
    case Kind::Paper: down = 3, round = 8; break;
    case Kind::TestCard: round = 28; break;
    case Kind::Balloon: round = 24; break;
    case Kind::Disco: down = fine ? 11 : 6, round = fine ? 30 : 16; break;
    default: break;
    }
    shape(o, down, round);
    const float w = std::max(0.85f, S * 0.022f), lit = clamp01(flash) * (1 - 0.5f * asleep), awake = 1 - 0.5f * asleep;
    const float glow = c.glow * (0.55f + 0.35f * std::max(0.f, m_q) + 0.9f * lit) * awake;
    const Point heart = seen(up * (0.45f * o.top * S));
    if (kind != Kind::Eclipse)
        light.glow(heart, 1.30f * S, 1.20f * S, alpha(c.light, 0.17f * a * glow));

    if (kind == Kind::Alien)
        draw_alien(d, light, o, c, a, now, false);

    /* what hangs behind it */
    const auto before = [&](int rope) {
        Vec way;
        return dot(root(rope, &way) - up * dot(root(rope, &way), up), s_eye.to) > 0;
    };
    for (int r = 0; r < k.threads; r++)
        if (k.hangs != Kind::Curtain && !before(r))
            draw_rope(d, light, c, r, a * 0.62f, now);

    /* its far wall, from within */
    constexpr Vec kLamp{0.33f, 0.84f, 0.43f};
    const uint32_t frame = (uint32_t)(int64_t)(now * 13);
    float bolt = 0;                     /* its own lightning */
    if (kind == Kind::Storm) {
        const uint32_t n = (uint32_t)(int64_t)(now / 1.7) + own;
        const float t = (float)std::fmod(now, 1.7);
        if (hash(n) > 0.55f)
            bolt = std::max(std::exp(-9 * std::fabs(t - 0.12f)), 0.8f * std::exp(-7 * std::max(0.f, t - 0.30f)) * (t > 0.30f ? 1.f : 0.f));
        bolt = std::max(bolt, lit);
    }
    const bool flat = kind == Kind::TestCard || kind == Kind::Static || kind == Kind::Crystal || kind == Kind::Paper || kind == Kind::Balloon || kind == Kind::Disco;
    const auto glass = [&](int j, int i, bool whole, bool near) -> uint32_t {
        const float v = ((float)j + (whole ? 0.5f : 0.f)) / (float)o.down, round = ((float)i + (whole ? 0.5f : 0.f)) / (float)o.round;
        const Vec n = o.n[j][i];
        const float f = std::fabs(o.facing[j][i]), edge = (1 - f) * (1 - f), sun = 0.5f + 0.5f * dot(n, kLamp);
        uint32_t base = blend(c.top, c.rim, std::pow(v, 1.2f));
        float solid = c.thin + (c.thick - c.thin) * edge;
        switch (kind) {
        case Kind::Upside: {            /* pale rays, and a pale edge */
            const float ray = std::pow(std::fabs(std::cos(round * kPi * 8)), 6.f) * smoothstep((v - 0.25f) / 0.2f);
            base = blend(base, 0xfffff8e8u, 0.62f * ray + 0.45f * smoothstep((v - 0.90f) / 0.08f));
            break;
        }
        case Kind::Alien: {             /* as oil on water: another colour from every side */
            const float film = 0.5f + 0.5f * std::sin(6.2f * f + 3.6f * v + 1.2f * std::sin(6 * kPi * round + (float)now * 0.5f) - (float)now * 0.7f);
            base = blend(blend(0xff18f07cu, 0xff18c8ffu, film), 0xffa040ffu, clamp01(1.3f * v - 0.20f + 0.5f * (film - 0.5f)));
            break;
        }
        case Kind::TestCard: {
            const int bar = (int)(round * 14) % 7;
            base = v < 0.70f ? kBars[bar] : v < 0.82f ? kBars[6 - bar] : (int)(round * 28) % 2 ? 0xff101014u : 0xffe8e8e8u;
            break;
        }
        case Kind::Static: {
            const float g = hash((uint32_t)j * 131 + (uint32_t)i * 977 + frame * 7919 + own), roll = std::exp(-std::pow((v - (float)std::fmod(now * 0.45, 1.4) + 0.2f) / 0.07f, 2.f));
            base = blend(0xff141418u, 0xfff4f6ffu, clamp01(0.15f + 0.75f * g * g + 0.5f * roll));
            break;
        }
        case Kind::Crystal:
            base = blend(base, hue(0.12f * (float)i + 0.35f * v + 0.6f * dot(n, s_eye.to)), 0.22f);
            solid = 0.22f + 0.66f * std::pow(sun, 3.f);
            break;
        case Kind::Record: {            /* two wedges of light that stay where they are, however it turns */
            const Point q = o.q[j][i], m = o.q[0][0];
            const float at_ = std::atan2(q.y - m.y, q.x - m.x), wedge = std::pow(std::fabs(std::cos(at_ - 0.75f)), 14.f) * smoothstep((v - 0.26f) / 0.1f);
            base = blend(base, 0xffaab0c8u, 0.62f * wedge);
            break;
        }
        case Kind::Sky: {               /* a sky far behind it, that does not move as it does */
            const Point q = o.q[j][i];
            const float m = 0.5f + 0.5f * drift(q.x * 0.0052 + 3, 8200) * drift(q.y * 0.0060 + 9 + 0.3 * drift(q.x * 0.004, 8201), 8202) + 0.35f * drift((q.x + q.y) * 0.0035 + now * 0.01, 8203);
            base = blend(0xff070620u, blend(0xff3a1f86u, 0xff1c6fb8u, clamp01(0.5f + 0.8f * drift(q.x * 0.003 + 40, 8204))), clamp01(m));
            break;
        }
        case Kind::Cannonball: base = blend(c.top, c.rim, smoothstep((v - 0.74f) / 0.12f)); break;
        case Kind::Balloon: {
            static const uint32_t cloth[3] = {0xffe8482cu, 0xffffc23cu, 0xff3a86d8u};
            base = cloth[(int)(round * 12) % 3];
            if (v > 0.44f && v < 0.52f)
                base = 0xfffff2e0u;
            break;
        }
        case Kind::Paper: base = near ? c.top : c.tip; break;
        case Kind::Disco: {             /* small mirrors: now this one catches it, now that */
            const float g = hash((uint32_t)j * 313 + (uint32_t)i * 71 + own), at_ = std::pow(clamp01(0.5f + 0.5f * std::sin(9 * g + 3 * dot(n, kLamp) + (float)now * (1.1f + g))), 7.f);
            base = blend(blend(0xff39425au, 0xffaab6d0u, sun * (0.55f + 0.45f * g)), blend(0xffffffffu, hue(g + 0.05f * (float)now), 0.30f), at_);
            break;
        }
        case Kind::Storm: base = blend(base, 0xffe8f4ffu, 0.75f * bolt); break;
        case Kind::Pumpkin: base = blend(base, 0xff7a2c04u, 0.42f * std::pow(std::fabs(std::sin(round * kPi * (float)k.ribs)), 0.6f) * 0.8f); break;
        default: break;
        }
        if (kind == Kind::Eclipse)
            return alpha(0xff000000u, a);
        const bool dull = kind == Kind::TestCard || kind == Kind::Static || kind == Kind::Sky || kind == Kind::Disco || kind == Kind::Balloon;
        if (!near)
            return alpha(blend(0xff000000u, base, dull ? 0.45f : 0.62f), (dull ? 0.85f : 0.75f * solid) * a);
        base = blend(blend(0xff000000u, base, 0.62f + 0.38f * sun), base, dull ? 0.6f : 0.25f);
        base = blend(base, 0xffffffffu, (dull ? 0.10f : 0.32f) * std::pow(sun, 9.f) + 0.20f * lit);
        return alpha(base, solid * a);
    };
    if (kind != Kind::Stars && kind != Kind::Storm)
        wall(d, o.q, o.facing, o.down, o.round, false, flat, [&](int j, int i, bool whole) { return glass(j, i, whole, false); });
    draw_inside(d, light, o, c, a, now);
    for (int r = 0; r < k.arms; r++)
        draw_arm(d, c, k.threads + r, a, now);
    if (kind == Kind::Storm) {              /* clouds, all over it: those behind first */
        constexpr int many = 26;
        struct Puff {
            Point q;
            float r, z, light;
        } puff[many];
        for (int i = 0; i < many; i++) {
            const float angle = 2.399f * (float)i, v = 0.10f + 0.86f * std::sqrt(((float)i + 0.5f) / many), sway = 0.03f * drift(now * 0.23 + i, 940 + own);
            const Vec p = o.on(v, angle, 0.03f + sway, -0.02f);
            puff[i] = {seen(p), S * (0.150f + 0.085f * hash(own + 90 + (uint32_t)i)) * (1.10f - 0.30f * v), dot(p, s_eye.to), clamp01(0.5f + 0.9f * dot(p, up) / (o.top * S + 1) - 0.25f)};
        }
        std::sort(puff, puff + many, [](const Puff &x, const Puff &y) { return x.z < y.z; });
        for (const Puff &x : puff) {
            const uint32_t dark = blend(blend(0xff1c2230u, 0xff59647cu, x.light), 0xffc8dcffu, 0.65f * bolt), pale = blend(blend(0xff4a556cu, 0xffb4c0d6u, x.light), 0xffffffffu, 0.8f * bolt);
            disc(d, x.q, 1.28f * x.r, alpha(dark, 0.95f * a), alpha(dark, 0));
            disc(d, {x.q.x - 0.10f * x.r, x.q.y - 0.20f * x.r}, 0.95f * x.r, alpha(pale, 0.80f * a), alpha(pale, 0));
        }
    }
    if (kind != Kind::Stars && kind != Kind::Storm)
        wall(d, o.q, o.facing, o.down, o.round, true, flat, [&](int j, int i, bool whole) { return glass(j, i, whole, true); });

    /* its outline: what goes round all of it, seen from here */
    static Point all[6 * 56 + 1];
    const int circle = k.square > 0 ? 40 : large ? 56 : fine ? 36 : 20;
    int n = 0;
    all[n++] = o.q[0][0];
    for (const float v : {0.18f, 0.38f, 0.58f, 0.76f, 0.90f, 1.f})
        for (int i = 0; i < circle; i++)
            all[n++] = o.seen(v, 2 * kPi * (float)i / (float)circle);
    Point edge[96];
    const int ne = gfx::hull(all, n, edge, 96);

    if (kind == Kind::Eclipse && ne > 2) {      /* what is behind it is far too bright, and comes round its edge */
        Point m{0, 0};
        for (int i = 0; i < ne; i++)
            m.x += edge[i].x / (float)ne, m.y += edge[i].y / (float)ne;
        const auto rim_at = [&](float angle, Point *u) {        /* where its edge is, that way */
            *u = {std::cos(angle), std::sin(angle)};
            float far = 0;
            for (int i = 0; i < ne; i++) {
                const Point p = edge[i], q = edge[(i + 1) % ne];
                const float ex = q.x - p.x, ey = q.y - p.y, by = u->x * ey - u->y * ex;
                if (std::fabs(by) < 1e-5f)
                    continue;
                const float t = ((p.x - m.x) * ey - (p.y - m.y) * ex) / by, g = ((p.x - m.x) * u->y - (p.y - m.y) * u->x) / by;
                if (t > far && g >= -0.01f && g <= 1.01f)
                    far = t;
            }
            return far;
        };
        constexpr int many = 48;
        Tinted halo[3 * many];
        uint16_t t[12 * many];
        int nt = 0;
        float far[many];
        Point way[many];
        for (int i = 0; i < many; i++) {
            const float angle = 2 * kPi * (float)i / many;
            far[i] = rim_at(angle, &way[i]);
            const float wave = 0.5f + 0.5f * drift(now * 0.22 + 3.1 * std::cos(angle), 881 + own) * drift(now * 0.17 + 2.7 * std::sin(angle), 882 + own);
            const float ring[3] = {0.94f * far[i], far[i] + S * (0.05f + 0.05f * wave), far[i] + S * (0.26f + 0.34f * wave)}, strong[3] = {0.95f, 0.55f, 0};
            for (int j = 0; j < 3; j++)
                halo[3 * i + j] = {m.x + way[i].x * ring[j], m.y + way[i].y * ring[j], alpha(j ? c.light : 0xfffff2dcu, strong[j] * a)};
            const int x = 3 * i, y = 3 * ((i + 1) % many);
            for (const int g : {x, y, x + 1, y, y + 1, x + 1, x + 1, y + 1, x + 2, y + 1, y + 2, x + 2})
                t[nt++] = (uint16_t)g;
        }
        light.surface(halo, 3 * many, t, nt);
        for (int i = 0; i < many; i += 2) {
            const float long_ = S * (0.16f + 0.62f * std::pow(clamp01(0.5f + 0.6f * drift(now * 0.27 + i * 5.3, 890 + own)), 2.2f));
            const Inked e[3] = {{m.x + way[i].x * far[i], m.y + way[i].y * far[i], 0.050f * S, alpha(0xffffe4b8u, 0.42f * a)}, {m.x + way[i].x * (far[i] + 0.4f * long_), m.y + way[i].y * (far[i] + 0.4f * long_), 0.030f * S, alpha(c.light, 0.24f * a)}, {m.x + way[i].x * (far[i] + long_), m.y + way[i].y * (far[i] + long_), 0.008f * S, alpha(c.light, 0)}};
            light.line(e, 3, false, true);
        }
        /* and one last bright bead of it */
        const float bead = -0.9f + 0.35f * (float)std::sin(now * 0.13 + own);
        Point u;
        const float g = rim_at(bead, &u);
        light.glow({m.x + u.x * g, m.y + u.y * g}, 0.30f * S, 0.30f * S, alpha(0xfffff4e0u, 0.95f * a));
        light.glow({m.x + u.x * g, m.y + u.y * g}, 0.75f * S, 0.10f * S, alpha(0xffffd8a0u, 0.60f * a));
    }
    if (kind == Kind::Sky) {            /* the stars in it, too: only where it is */
        for (uint32_t i = 0; i < 210; i++) {
            /* (each has its place on the screen, not on the bell) */
            const float cell = 1.3f * S, hx = hash(9000 + i * 3) * cell, hy = hash(9001 + i * 3) * cell;
            const Point p{at.x - cell / 2 + (float)std::fmod(std::fmod(hx - at.x + cell / 2, cell) + cell, cell), at.y - 0.4f * S - cell / 2 + (float)std::fmod(std::fmod(hy - at.y + 0.4 * S + cell / 2, cell) + cell, cell)};
            bool in = ne > 2;
            for (int e = 0; e < ne && in; e++) {
                const Point u = edge[e], g = edge[(e + 1) % ne];
                in = (g.x - u.x) * (p.y - u.y) - (g.y - u.y) * (p.x - u.x) >= 0;
            }
            if (!in)
                continue;
            const float z0 = hash(9002 + i * 3), tw = 0.65f + 0.35f * drift(now * (0.6 + z0), 9500 + i), r = 1.6f + 5.5f * std::pow(z0, 5.f);
            const uint32_t col = z0 > 0.7f ? 0xffffe8c8u : z0 < 0.25f ? 0xffc0d4ffu : 0xffffffffu;
            light.glow(p, 2.6f * r, 2.6f * r, alpha(col, 0.35f * tw * a));
            light.glow(p, r, r, alpha(col, tw * a));
        }
    }

    /* its ribs, its rings, what is drawn on it */
    const auto rib = [&](float angle, float from, float to, float wide, uint32_t col, float much) {
        const int m = large ? 13 : 7;
        Inked p[13];
        for (int j = 0; j < m; j++) {
            const float v = from + (to - from) * (float)j / (float)(m - 1), f = o.faces(v, angle);
            const Point q = o.seen(v, angle);
            p[j] = {q.x, q.y, wide, alpha(col, much * a * (f > 0 ? 0.55f + 0.45f * f : 0.26f))};
        }
        d.line(p, m);
    };
    const auto ring = [&](float v, float wide, uint32_t col, float much) {
        const int m = large ? 48 : 28;
        Inked p[48];
        for (int i = 0; i < m; i++) {
            const float angle = 2 * kPi * (float)i / (float)m, f = o.faces(v, angle);
            const Point q = o.seen(v, angle);
            p[i] = {q.x, q.y, wide, alpha(col, much * a * (f > 0 ? 1.f : 0.32f))};
        }
        d.line(p, m, true);
    };
    if (fine || kind == Kind::Wire)
        for (int i = 0; i < k.ribs; i++) {
            const float angle = 2 * kPi * (float)i / (float)k.ribs + (k.square > 0 ? kPi / 4 : 0.f);
            if (kind == Kind::Comb) {   /* light runs along its combs, in all the colours there are */
                for (int j = 0; j <= 15; j++) {
                    const float v = 0.07f + 0.80f * (float)j / 15, f = o.faces(v, angle);
                    const Point q = o.seen(v, angle);
                    const float go = (float)std::fmod(v * 2.2 - now * 0.55 + (double)i * 0.13, 1.0), on = 0.30f + 0.70f * std::pow(0.5f + 0.5f * std::sin(26 * v - (float)now * 9 + (float)i), 2.f);
                    light.glow(q, 0.060f * S, 0.050f * S, alpha(hue(go), on * a * awake * (f > 0 ? 0.95f : 0.30f)));
                }
                continue;
            }
            rib(angle, 0.03f, 1, w * (kind == Kind::Pumpkin ? 1.5f : 0.62f), c.line, (kind == Kind::Moon ? 0.30f : kind == Kind::Mane ? 0.5f : 0.70f) * c.wire);
        }
    const Vec before_ = s_eye.to - up * dot(s_eye.to, up);      /* the side of it that is towards the viewer */
    const float to_eye = std::atan2(dot(before_, o.b), dot(before_, o.side));
    if (kind == Kind::Spotted)
        for (int i = 0; i < 34; i++) {
            const float v = 0.10f + 0.78f * std::sqrt(hash(own + 500 + (uint32_t)i)), angle = 2 * kPi * hash(own + 560 + (uint32_t)i), f = o.faces(v, angle);
            if (f > 0.12f)
                disc(d, o.seen(v, angle), S * (0.012f + 0.020f * hash(own + 620 + (uint32_t)i)), alpha(0xfff8fbffu, 0.9f * a * std::min(1.f, 2 * f)), alpha(0xffe4ecffu, 0.8f * a * std::min(1.f, 2 * f)));
        }
    if (kind == Kind::Alien) {              /* a net in its skin, and something that runs down it */
        const int turns = fine ? 9 : 6;
        for (int i = 0; i < turns; i++)
            for (const float side : {-1.f, 1.f}) {
                Inked p[11];
                for (int j = 0; j < 11; j++) {
                    const float v = 0.08f + 0.92f * (float)j / 10, angle = 2 * kPi * ((float)i + side * 0.95f * (float)j / 10) / (float)turns, f = o.faces(v, angle);
                    const float run = std::pow(clamp01(0.5f + 0.5f * std::sin(6.5f * v - (float)now * 2.4f + 0.7f * (float)i)), 5.f);
                    const Point q = o.seen(v, angle);
                    p[j] = {q.x, q.y, w * (0.45f + 0.65f * run), alpha(blend(c.line, 0xffffffffu, 0.6f * run), (0.20f + 0.75f * run) * a * (f > 0 ? 1.f : 0.30f))};
                }
                light.line(p, 11);
            }
        draw_alien(d, light, o, c, a, now, true);
    }
    if (kind == Kind::Striped)
        for (int i = 0; i < 16; i++)
            rib(2 * kPi * (float)i / 16, 0.16f, 1, w * 2.3f, c.line, 0.85f);
    if (kind == Kind::Redeye)
        for (int i = 0; i < k.threads; i++) {
            const float angle = 2 * kPi * ((float)i + 0.5f) / (float)k.threads, f = o.faces(1, angle);
            disc(d, o.seen(0.985f, angle), 0.026f * S, alpha(0xffff5a4au, (f > 0 ? 1.f : 0.45f) * a), alpha(0xffd01818u, (f > 0 ? 1.f : 0.45f) * a));
        }
    if (kind == Kind::Crown) {              /* knobs, in two rings, and one on top */
        for (int i = 0; i < 17; i++) {
            const float v = i < 10 ? 0.44f : i < 16 ? 0.24f : 0.f, angle = i < 10 ? 2 * kPi * (float)i / 10 : 2 * kPi * (float)(i - 10) / 6 + 0.3f, high = i < 10 ? 0.055f : i < 16 ? 0.095f : 0.13f;
            const Point q = o.seen(v, angle), e = o.seen(v, angle, -high, i < 10 ? 0.02f : 0);
            const Inked p[2] = {{q.x, q.y, 0.075f * S, alpha(c.rim, 0.95f * a)}, {e.x, e.y, 0.050f * S, alpha(blend(c.rim, 0xffffffffu, 0.55f), 0.95f * a)}};
            d.line(p, 2);
            disc(d, e, 0.030f * S, alpha(blend(c.rim, 0xffffffffu, 0.75f), 0.98f * a), alpha(blend(c.rim, 0xffffffffu, 0.45f), 0.98f * a));
        }
    }
    if (kind == Kind::Alarm) {              /* blue lights, round and round */
        ring(0.60f, 2.0f * w, blend(c.top, 0xff000000u, 0.45f), 0.95f);
        const float own_ = (float)std::fmod(now + (double)(own % 9), 9.0), on = std::max(clamp01(2 * flash), own_ < 1.4f ? std::sin(kPi * own_ / 1.4f) : 0.f);
        if (on > 0.02f)
            for (int i = 0; i < 20; i++) {
                const float angle = 2 * kPi * (float)i / 20, f = o.faces(0.96f, angle), wave = std::pow(clamp01(0.5f + 0.5f * std::cos(2 * angle - (float)now * 9)), 3.f);
                const Point q = o.seen(0.96f, angle);
                light.glow(q, 0.17f * S, 0.17f * S, alpha(c.light, on * wave * a * (f > 0 ? 0.95f : 0.45f)));
                light.glow(q, 0.05f * S, 0.05f * S, alpha(0xffd8ecffu, on * wave * a * (f > 0 ? 1.f : 0.45f)));
            }
    }
    if (kind == Kind::Sail) {               /* a crest along its back, for the wind */
        constexpr int m = 19;
        Tinted p[3 * m];
        uint16_t t[12 * (m - 1)];
        Inked e[m];
        int nt = 0;
        for (int i = 0; i < m; i++) {
            const float u = -1 + 2 * (float)i / (m - 1), hill = std::pow(std::max(0.f, 1 - u * u), 0.55f), pleat = i % 2 ? 1.f : -1.f;
            const Vec foot = o.on(0.40f * std::fabs(u), u < 0 ? kPi : 0, 0.02f), lean = m_side * (0.10f * u) + o.b * (0.035f * pleat + 0.07f * drift(now * 0.6 + u, 91 + own));
            const float high = 0.36f * hill * (0.93f + 0.07f * drift(now * 0.9 + 2 * u, 92 + own));
            const Point x = seen(foot), y = seen(foot + (up * (0.6f * high) + lean * 0.6f) * S), z1 = seen(foot + (up * high + lean) * S);
            const uint32_t fold = pleat > 0 ? 0xffffffffu : 0xff2a1a60u;
            p[3 * i] = {x.x, x.y, alpha(blend(c.top, fold, 0.12f), 0.55f * a)}, p[3 * i + 1] = {y.x, y.y, alpha(blend(blend(c.top, c.inner, 0.55f), fold, 0.18f), 0.72f * a)}, p[3 * i + 2] = {z1.x, z1.y, alpha(blend(c.inner, fold, 0.12f), 0.90f * a)};
            e[i] = {z1.x, z1.y, 1.2f * w, alpha(blend(c.inner, 0xffffffffu, 0.45f), a)};
            if (i + 1 < m)
                for (const int g : {3 * i, 3 * i + 1, 3 * i + 3, 3 * i + 1, 3 * i + 4, 3 * i + 3, 3 * i + 1, 3 * i + 2, 3 * i + 4, 3 * i + 2, 3 * i + 5, 3 * i + 4})
                    t[nt++] = (uint16_t)g;
        }
        d.surface(p, 3 * m, t, nt);
        d.line(e, m);
    }
    if (kind == Kind::Tape) {               /* two reels, and the tape on them: one side fills as the other runs out */
        const float turn = (float)std::fmod(now * 2.1, 2.0 * kPi), full = 0.5f + 0.5f * (float)std::sin(now * 0.05 + own);
        const auto on_front = [&](float x, float y) { return o.seen(0.62f - y * 1.05f, to_eye + x * 2.3f, 0, 0.004f); };
        Point box[4] = {on_front(-0.30f, 0.17f), on_front(0.30f, 0.17f), on_front(0.30f, -0.19f), on_front(-0.30f, -0.19f)};
        d.shape(box, 4, on_front(0, 0), alpha(0xfff4ead4u, 0.96f * a), alpha(0xffdccba8u, 0.96f * a));
        for (const float side : {-1.f, 1.f}) {
            const float big = 0.065f + 0.045f * (side < 0 ? full : 1 - full);
            Point r1[16], r2[16];
            for (int i = 0; i < 16; i++) {
                const float g = 2 * kPi * (float)i / 16;
                r1[i] = on_front(side * 0.15f + big * std::cos(g), big * std::sin(g)), r2[i] = on_front(side * 0.15f + 0.045f * std::cos(g), 0.045f * std::sin(g));
            }
            const Point m = on_front(side * 0.15f, 0);
            d.shape(r1, 16, m, alpha(0xff4a2c1cu, a), alpha(0xff2c1a12u, a));
            d.shape(r2, 16, m, alpha(0xffffffffu, a), alpha(0xffd8d8dcu, a));
            for (int i = 0; i < 6; i++) {
                const float g = turn + kPi * (float)i / 3;
                const Point x = on_front(side * 0.15f + 0.022f * std::cos(g), 0.022f * std::sin(g)), y = on_front(side * 0.15f + 0.042f * std::cos(g), 0.042f * std::sin(g));
                const Inked e[2] = {{x.x, x.y, 1.0f * w, alpha(0xff3a3c44u, a)}, {y.x, y.y, 1.0f * w, alpha(0xff3a3c44u, a)}};
                d.line(e, 2);
            }
        }
    }
    if (kind == Kind::Clock) {              /* the time, as it is */
        const time_t t0 = std::time(nullptr);
        struct tm tm{};
        localtime_r(&t0, &tm);
        const float r0 = 0.30f * S, sec = (float)tm.tm_sec, min = (float)tm.tm_min + sec / 60, hour = (float)(tm.tm_hour % 12) + min / 60;
        const Point m = seen(up * (0.46f * o.top * S) + s_eye.to * (0.30f * S));
        Point dial[36];
        for (int i = 0; i < 36; i++)
            dial[i] = {m.x + r0 * std::cos(2 * kPi * (float)i / 36), m.y + r0 * std::sin(2 * kPi * (float)i / 36)};
        d.shape(dial, 36, m, alpha(0xfffffaf0u, 0.96f * a), alpha(0xfff0e0c0u, 0.96f * a));
        Inked rim_[36];
        for (int i = 0; i < 36; i++)
            rim_[i] = {dial[i].x, dial[i].y, 1.8f * w, alpha(c.top, a)};
        d.line(rim_, 36, true);
        const auto hand = [&](float turn, float from, float to, float wide, uint32_t col) {
            const float g = 2 * kPi * turn;
            const Inked e[2] = {{m.x + from * r0 * std::sin(g), m.y - from * r0 * std::cos(g), wide * w, alpha(col, a)}, {m.x + to * r0 * std::sin(g), m.y - to * r0 * std::cos(g), 0.7f * wide * w, alpha(col, a)}};
            d.line(e, 2);
        };
        for (int i = 0; i < 12; i++)
            hand((float)i / 12, i % 3 ? 0.86f : 0.76f, 0.94f, i % 3 ? 0.8f : 1.4f, 0xff4a3a28u);
        hand(hour / 12, -0.12f, 0.52f, 2.4f, 0xff241c14u);
        hand(min / 60, -0.14f, 0.80f, 1.7f, 0xff241c14u);
        hand(sec / 60, -0.18f, 0.84f, 0.8f, 0xffd03a2au);
        disc(d, m, 1.6f * w, alpha(0xffd03a2au, a), alpha(0xffa02018u, a));
    }
    if (kind == Kind::Burst)                /* canals from its middle outwards, and light that runs along them */
        for (int i = 0; i < 40; i++) {
            const float angle = 2 * kPi * (float)i / 40, from = i % 2 ? 0.34f : 0.14f;
            Inked p[9];
            for (int j = 0; j < 9; j++) {
                const float v = from + (0.96f - from) * (float)j / 8, f = o.faces(v, angle), go = std::pow(clamp01(0.5f + 0.5f * std::sin(7 * v - (float)now * 2.2f + 0.8f * (float)(i % 3))), 2.f);
                const Point q = o.seen(v, angle + 0.05f * std::sin(9 * v + (float)i));
                const uint32_t col = v < 0.45f ? blend(0xfffff2a8u, 0xffffb050u, v / 0.45f) : blend(0xffffb050u, i % 3 ? 0xffff5ab8u : 0xff5ab0ffu, (v - 0.45f) / 0.5f);
                p[j] = {q.x, q.y, w * (1.0f + 0.8f * go), alpha(col, (0.34f + 0.66f * go) * a * (f > 0 ? 1.f : 0.40f))};
            }
            light.line(p, 9);
            light.glow({p[8].x, p[8].y}, 0.05f * S, 0.05f * S, p[8].color);
        }
    if (kind == Kind::Mended)               /* where it broke there is gold */
        for (int i = 0; i < 9; i++) {
            float v = 0.12f + 0.55f * hash(own + 700 + (uint32_t)i), angle = 2 * kPi * hash(own + 720 + (uint32_t)i);
            Inked p[6];
            bool there = false;
            for (int j = 0; j < 6; j++) {
                const float f = o.faces(v, angle);
                const Point q = o.seen(v, angle);
                p[j] = {q.x, q.y, w * (1.9f - 0.2f * (float)j), alpha(blend(0xffffd870u, 0xfffff6d0u, 0.5f + 0.5f * std::sin((float)now * 1.4f + (float)(i + j))), a * (f > 0 ? 1.f : 0))};
                there |= f > 0;
                v = std::min(1.f, v + 0.05f + 0.13f * hash(own + 760 + (uint32_t)(i * 7 + j))), angle += 0.75f * (hash(own + 830 + (uint32_t)(i * 7 + j)) - 0.5f);
            }
            if (!there)
                continue;
            d.line(p, 6);
            for (Inked &e : p)
                e.width *= 5, e.color = alpha(e.color, 0.20f);
            light.line(p, 6, false, true);
        }
    if (kind == Kind::Plan && fine) {       /* measured, and written down */
        const Point l = on(-0.5f, -0.16f), r2 = on(0.5f, -0.16f), b1 = on(0.62f, 0), b2 = on(0.62f, o.top);
        const auto measure = [&](Point x, Point y) {
            const Point u = gfx::mesh_unit(y.x - x.x, y.y - x.y), side{-u.y, u.x};
            const Inked e[2] = {{x.x, x.y, 0.6f * w, alpha(c.line, 0.8f * a)}, {y.x, y.y, 0.6f * w, alpha(c.line, 0.8f * a)}};
            d.line(e, 2);
            for (const Point q : {x, y}) {
                const Inked g[2] = {{q.x - side.x * 0.045f * S, q.y - side.y * 0.045f * S, 0.6f * w, alpha(c.line, 0.8f * a)}, {q.x + side.x * 0.045f * S, q.y + side.y * 0.045f * S, 0.6f * w, alpha(c.line, 0.8f * a)}};
                d.line(g, 2);
            }
        };
        measure(l, r2), measure(b1, b2);
        for (const float v : {0.35f, 0.6f, 0.82f})
            ring(v, 0.4f * w, c.line, 0.5f);
    }
    if (kind == Kind::Disco)                /* and it throws them about */
        for (int i = 0; i < 12; i++) {
            const float g = (float)i * 2.4f + (float)now * (i % 2 ? 0.5f : -0.35f), far = S * (0.9f + 0.9f * hash(own + 40 + (uint32_t)i));
            const Point q{heart.x + far * std::cos(g), heart.y + 0.75f * far * std::sin(g)};
            light.glow(q, 0.13f * S, 0.09f * S, alpha(hue(0.13f * (float)i), 0.40f * a));
        }
    if (kind == Kind::Storm && bolt > 0.25f) {
        const uint32_t n = (uint32_t)(int64_t)(now / 1.7) * 13 + own;
        Point q = o.seen(0.8f, 2 * kPi * hash(n));
        Inked p[8];
        for (int i = 0; i < 8; i++) {
            p[i] = {q.x, q.y, w * (2.2f - 0.2f * (float)i), alpha(0xfff4faffu, bolt * a)};
            q = {q.x + 0.20f * S * (hash(n + 1 + (uint32_t)i) - 0.5f), q.y + 0.17f * S};
        }
        light.line(p, 8);
        for (Inked &e : p)
            e.width *= 7, e.color = alpha(0xff8ab8ffu, 0.4f * bolt * a);
        light.line(p, 8, false, true);
    }
    if (kind == Kind::Nettle)           /* rays */
        for (int i = 0; i < 16; i++) {
            const float angle = 2 * kPi * (float)i / 16;
            Tinted p[10];
            uint16_t t[24];
            int m = 0;
            for (int j = 0; j < 5; j++) {
                const float v = 0.30f + 0.66f * (float)j / 4, half = 0.115f * std::pow((float)j / 4, 0.9f), f = o.faces(v, angle);
                const uint32_t col = alpha(blend(c.line, 0xff000000u, 0.10f), (f > 0 ? 0.78f : 0.22f) * a * std::min(1.f, 0.5f + 0.25f * (float)j));
                const Point x = o.seen(v, angle - half), y = o.seen(v, angle + half);
                p[2 * j] = {x.x, x.y, col}, p[2 * j + 1] = {y.x, y.y, col};
                if (j < 4)
                    for (const int e : {2 * j, 2 * j + 1, 2 * j + 2, 2 * j + 1, 2 * j + 3, 2 * j + 2})
                        t[m++] = (uint16_t)e;
            }
            d.surface(p, 10, t, m);
        }
    if (kind == Kind::Wire && fine)
        for (const float v : {0.42f, 0.66f})
            ring(v, 0.55f * w, c.line, 0.42f * c.wire);
    if (kind == Kind::Lantern)
        for (const float v : {0.16f, 0.32f, 0.48f, 0.64f, 0.80f, 0.94f})
            ring(v, 0.8f * w, c.line, v < 0.2f || v > 0.9f ? 0.95f : 0.50f);
    if (kind == Kind::Record) {
        for (const float v : {0.34f, 0.44f, 0.54f, 0.64f, 0.74f, 0.84f, 0.93f})
            ring(v, 0.45f * w, c.line, 0.75f);
        Point p[25];                    /* and its label, with a mark on it, so that it is seen to turn */
        for (int i = 0; i < 24; i++)
            p[i] = o.seen(0.25f, 2 * kPi * (float)i / 24);
        const Point m = o.seen(0, 0);
        if (o.facing[1][0] + o.facing[1][o.round / 2] > 0) {
            d.shape(p, 24, m, alpha(blend(c.inner, 0xffffffffu, 0.12f), a), alpha(c.inner, a));
            for (const float g : {0.f, 0.35f}) {
                const Point x = o.seen(0.11f, g + 0.2f), y = o.seen(0.20f, g);
                const Inked q[2] = {{x.x, x.y, 1.3f * w, alpha(0xfffff4e0u, 0.9f * a)}, {y.x, y.y, 1.3f * w, alpha(0xfffff4e0u, 0.9f * a)}};
                d.line(q, 2);
            }
            disc(d, m, 0.026f * S, alpha(0xff08080cu, a), alpha(0xff08080cu, a));
        }
    }
    if (kind == Kind::Ticket && fine) {
        ring(0.60f, 0.8f * w, c.line, 0.75f), ring(0.86f, 0.8f * w, c.line, 0.75f);
        for (int i = 0; i < 20; i++) {      /* as if something were written round it */
            const float angle = 2 * kPi * (float)i / 20;
            if (i % 10 != 9)
                rib(angle, 0.67f, 0.79f, 1.3f * w, 0xff7a4410u, 0.9f);
        }
    }
    if (kind == Kind::Snow && fine)         /* a crystal of snow, lying on its bell */
        for (int i = 0; i < 6; i++) {
            const float angle = 2 * kPi * (float)i / 6;
            for (const float v : {0.34f, 0.56f})
                for (const float e : {-1.f, 1.f}) {
                    const Point x = o.seen(v, angle), y = o.seen(v + 0.16f, angle + e * 0.24f);
                    const Inked p[2] = {{x.x, x.y, 0.8f * w, alpha(c.line, 0.85f * a)}, {y.x, y.y, 0.6f * w, alpha(c.line, 0.6f * a)}};
                    d.line(p, 2);
                }
        }
    if (kind == Kind::Stars) {              /* what stars there are in it, and a line from some to the next */
        for (int i = 0; i < 8; i++)
            for (int j = 0; j <= 3; j++) {
                const float v = j ? 0.30f + 0.23f * (float)j : 0.f, angle = 2 * kPi * (float)i / 8 + (j ? 0.35f * (hash(own + (uint32_t)(i * 5 + j)) - 0.5f) : 0);
                if (!j && i)
                    continue;
                const float f = o.faces(v, angle), z0 = hash(own * 3 + (uint32_t)(i * 7 + j)), tw = 0.65f + 0.35f * drift(now * (0.8 + z0), 300 + own + (uint32_t)(i * 4 + j)), b = a * tw * (f > 0 ? 1.f : 0.40f);
                const Point q = o.seen(v, angle);
                const float r = S * (0.018f + 0.020f * z0);
                light.glow(q, 4.2f * r, 4.2f * r, alpha(c.light, 0.60f * b));
                light.glow(q, 1.5f * r, 1.5f * r, alpha(0xffffffffu, b));
                if (z0 > 0.6f)
                    for (const int e : {0, 1}) {
                        const Inked x[3] = {{q.x - (e ? 0.f : 5 * r), q.y - (e ? 5 * r : 0.f), 0.5f * w, alpha(c.line, 0)}, {q.x, q.y, 0.9f * w, alpha(0xffffffffu, 0.8f * b)}, {q.x + (e ? 0.f : 5 * r), q.y + (e ? 5 * r : 0.f), 0.5f * w, alpha(c.line, 0)}};
                        light.line(x, 3);
                    }
            }
    }
    if (kind == Kind::Pumpkin) {            /* its stalk */
        const Point x = seen(up * (o.top * S)), y = seen(up * ((o.top + 0.13f) * S) + m_side * (0.05f * S));
        const Inked p[2] = {{x.x, x.y, 0.10f * S, alpha(c.thread, a)}, {y.x, y.y, 0.055f * S, alpha(c.tip, a)}};
        d.line(p, 2);
    }

    if (kind != Kind::Stars && kind != Kind::Crystal && kind != Kind::Storm && kind != Kind::Paper) {
        Inked p[96];
        const bool dark = kind == Kind::Record;
        for (int i = 0; i < ne; i++)
            p[i] = {edge[i].x, edge[i].y, w * 0.95f, alpha(lit > 0.02f ? blend(c.line, 0xffffffffu, 0.5f * lit) : c.line, (kind == Kind::Aurora ? 0.30f : dark ? 0.8f : 0.35f + 0.60f * c.wire) * a)};
        d.line(p, ne, true);
        if (kind == Kind::Neon || kind == Kind::Eclipse) {      /* a tube with gas in it; or the edge of the sun */
            const float on = kind == Kind::Eclipse ? 1.f : hash(frame / 2 + own) < 0.05f ? 0.25f : 0.9f + 0.1f * std::sin((float)now * 40);
            for (int i = 0; i < ne; i++)
                p[i] = {edge[i].x, edge[i].y, w * 9, alpha(c.light, 0.55f * on * a)};
            light.line(p, ne, true, true);
            for (int i = 0; i < ne; i++)
                p[i] = {edge[i].x, edge[i].y, w * 1.1f, alpha(0xffffffffu, 0.8f * on * a)};
            light.line(p, ne, true);
        }
    }
    if (kind == Kind::Crystal || kind == Kind::Paper)       /* its facets' edges */
        for (int j = 0; j <= o.down; j++)
            if (j)
                for (int i = 0; i < o.round; i++) {
                    const float f = o.facing[j][i];
                    const Point x = o.q[j][i], y = o.q[j][i + 1], u = o.q[j - 1][i];
                    const Inked p[3] = {{y.x, y.y, 0.7f * w, alpha(c.line, (f > 0 ? 0.75f : 0.18f) * a)}, {x.x, x.y, 0.7f * w, alpha(c.line, (f > 0 ? 0.75f : 0.18f) * a)}, {u.x, u.y, 0.7f * w, alpha(c.line, (f > 0 ? 0.60f : 0.12f) * a)}};
                    d.line(p, 3);
                }
    if (k.scallop > 0.10f && fine) {        /* large lobes: what is within them */
        const int m = large ? 72 : 48;
        static Tinted p[2 * 73];
        static uint16_t t[6 * 72];
        int nt = 0;
        for (int i = 0; i <= m; i++) {
            const float angle = 2 * kPi * (float)i / (float)m, f = o.faces(1, angle), part = std::fabs(std::sin(angle * (float)k.lobes / 2));
            const Point x = o.seen(1, angle), y = o.seen(1, angle, k.scallop * part, kind == Kind::Alien ? 0.6f * k.scallop * part : 0);
            const uint32_t col = kind == Kind::Alien ? blend(0xffa040ffu, 0xffff6ad8u, part) : c.rim;
            p[2 * i] = {x.x, x.y, alpha(col, (f > 0 ? 0.62f : 0.34f) * a)}, p[2 * i + 1] = {y.x, y.y, alpha(col, (f > 0 ? 0.34f : 0.18f) * a)};
            if (i < m)
                for (const int g : {2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 1, 2 * i + 3, 2 * i + 2})
                    t[nt++] = (uint16_t)g;
        }
        d.surface(p, 2 * (m + 1), t, nt);
    }
    if (k.lobes > 0 && kind != Kind::Crystal && kind != Kind::Stars && kind != Kind::Burst) {      /* its edge, in lobes */
        const int m = large ? 84 : fine ? 56 : 28;
        Inked p[96];
        for (int i = 0; i < m; i++) {
            const float angle = 2 * kPi * (float)i / (float)m, f = o.faces(1, angle);
            const float part = std::fabs(std::sin(angle * (float)k.lobes / 2));
            const Point q = o.seen(1, angle, k.scallop * part, kind == Kind::Alien ? 0.6f * k.scallop * part : 0);
            const uint32_t col = kind == Kind::TestCard ? kBars[(i * 14 / m) % 7] : c.line;
            p[i] = {q.x, q.y, w * (kind == Kind::Mane ? 1.6f : 1.05f), alpha(col, (f > 0 ? 0.95f : 0.42f) * a * (0.45f + 0.55f * c.wire))};
        }
        d.line(p, m, true);
    }
    /* the short hairs round it: they come after, as its edge does */
    if (k.fringe > 0 && fine) {
        const Vec lag = jelly::at_most(v * (-0.12f / S), 0.10f) * S;
        for (int i = 0; i < k.fringe; i++) {
            const float angle = 2 * kPi * (float)i / (float)k.fringe, f = o.faces(1, angle);
            const float l = (kind == Kind::Immortal ? 0.42f : 0.15f) * (1 + 0.6f * hash(own + 400 + (uint32_t)i)) * reach, sway = 0.035f * drift(now * 0.9 + (float)i * 0.21, 600 + own);
            const Vec x = o.on(1, angle), y = o.on(1, angle + sway, l, -0.10f * m_curl + 0.02f) + lag;
            const Point q = seen(x), e = seen(y);
            const bool tips = kind == Kind::Flower;
            const Inked p[2] = {{q.x, q.y, 0.75f * w, alpha(c.thread, (f > 0 ? 0.75f : 0.30f) * a)}, {e.x, e.y, 0.4f * w, alpha(tips ? c.thread : c.tip, (tips ? 0.6f : 0.12f) * a)}};
            d.line(p, 2);
            if (tips) {
                disc(d, e, 0.017f * S, alpha(blend(c.tip, 0xffffffffu, 0.4f), a), alpha(c.tip, a));
                light.glow(e, 0.055f * S, 0.055f * S, alpha(c.tip, 0.7f * a));
            }
        }
    }

    /* what hangs before it, and where the light catches it */
    for (int r = 0; r < k.threads; r++)
        if (k.hangs == Kind::Curtain || before(r))
            draw_rope(d, light, c, r, a, now);
    if (fine && kind != Kind::Stars && kind != Kind::Crystal && kind != Kind::Static && kind != Kind::Disco && kind != Kind::Eclipse && kind != Kind::Storm && kind != Kind::Paper && kind != Kind::Neon) {
        Inked g[7];
        /* (up on the left, whichever side of it is there) */
        const Vec left = unit(Vec{-0.72f, 0.35f, 0.60f});
        const float round = std::atan2(dot(left, o.b), dot(left, o.side));
        for (int i = 0; i < 7; i++) {
            const float t = (float)i / 6, v = 0.22f + 0.42f * t;
            const Point q = o.seen(v, round, 0, -0.02f);
            g[i] = {q.x, q.y, w * 1.5f * std::sin(kPi * (0.10f + 0.80f * t)), alpha(blend(c.arm, 0xffffffffu, 0.5f), 0.42f * a * (o.faces(v, round) > 0 ? 1.f : 0.f))};
        }
        d.line(g, 7);
    }

    for (const Crumb &q : m_crumb) {        /* and what it has left behind */
        if (q.t >= q.lasts)
            continue;
        const float t = q.t / q.lasts, on = std::sin(kPi * std::min(1.f, 0.15f + 0.85f * t)) * (kind == Kind::Ticket ? 0.55f + 0.45f * std::sin((float)now * 11 + q.r * 40) : 1.f);
        const float r = std::max(1.4f, S * (k.hangs == Kind::Sparks ? 0.018f : 0.026f)) * q.r;
        light.glow(q.at, 3.2f * r, 3.2f * r, alpha(c.light, 0.45f * on * a));
        light.glow(q.at, 1.2f * r, 1.2f * r, alpha(0xffffffffu, 0.85f * on * a));
    }
}

void Medusa::draw_shadow(gfx::Drawing &d, const Coat &c, float a) const
{
    const Kind &k = kind_of(kind);
    const float S = s(), w = std::max(1.f, 0.03f * S);
    for (int r = 0; r < ropes(); r++) {
        Point q[kKnots];
        for (int j = 0; j < kKnots; j++)
            q[j] = knot(r, j);
        Inked p[14];
        for (int i = 0; i < 14; i++) {
            const Point o = spline(q, kKnots, (float)i / 13 * (kKnots - 1));
            p[i] = {o.x, o.y, (r >= k.threads ? 2.4f : 1.2f) * w * (1.1f - 0.7f * (float)i / 13), alpha(c.top, a)};
        }
        d.line(p, 14);
    }
    static Shape o;
    shape(o, 6, 24);
    static Point all[4 * 30 + 1];
    int n = 0;
    all[n++] = o.q[0][0];
    for (const float v : {0.35f, 0.65f, 0.88f, 1.f})
        for (int i = 0; i < 30; i++)
            all[n++] = o.seen(v, 2 * kPi * (float)i / 30);
    Point edge[96];
    const int ne = gfx::hull(all, n, edge, 96);
    d.shape(edge, ne, seen(up * (0.4f * o.top * S)), alpha(c.rim, a), alpha(c.top, a));
    Inked p[96];
    for (int i = 0; i < ne; i++)
        p[i] = {edge[i].x, edge[i].y, 0.6f * w, alpha(c.line, 0.8f * a)};
    d.line(p, ne, true);
}

} // namespace ui
