/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_PACE_V1: which refresh of the TV a picture is for, and when to hand it over so that it
 * makes that one.
 *
 * Pictures were handed over at their time by the wall clock, and the player's loop drew each as
 * soon as it saw it. That it takes 3 to 6 ms from there to the flip made no difference on most
 * plays at 60 Hz. At 120 Hz a refresh is 8.3 ms long: whenever a film's pictures came due some
 * 2 to 5 ms after a refresh, chance decided whether they made the next one. A film whose rate
 * the TV's is a multiple of stays there for the whole of it, one of 60.000 pictures a second at
 * 59.94 comes by every 8 s. In a model of the two threads (app/tests/host/pace.sh) 11 to 13 in a
 * hundred pictures were on screen a refresh longer or shorter than their turn, 4 in 10 in the
 * worst plays. Nothing is lost that way and no counter shows it, but it is what makes movement
 * uneven.
 *
 * So the refreshes are numbered. The loop tells when it saw one go by; each picture is given the
 * number that is nearest to its time, and is handed over long enough before that refresh to be
 * drawn. A flip takes place at the next refresh there is, so one that is ready too soon waits
 * until the refresh before its own has gone by (pp_pace_flip_after): the drawing can then be
 * begun early, and one that takes long now and then still makes it. What is even stays even:
 *  - A container's timestamps are rounded (Matroska: to 1 ms). When the stream says how long a
 *    picture is, and they go along with that, it is counted on and only slowly led back to them.
 *  - Where some pictures take a whole number of refreshes (one at 60 fps takes two of 120 Hz, two
 *    at 24 take five of 60 Hz), a picture goes where the one that many before it says, until it is
 *    clearly nearer to another. So a film that is a little faster or slower than the TV has
 *    one picture that is longer or shorter for each refresh that comes to, and no more.
 *
 * Plain arithmetic, with no clock and no lock of its own (pp_playback.c has them).
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PP_PACE_CYCLE      5         /* the most pictures that are counted together */
#define PP_PACE_KEEP       0.60      /* refreshes off before a picture leaves the place its cycle gives it */
#define PP_PACE_SPARE_US   8000.0    /* handed over so much sooner than the drawing takes */
#define PP_PACE_BEHIND_US  1500.0    /* ...but so long after the refresh of the one before it */
#define PP_PACE_LEAST_US   3000.0
#define PP_PACE_FLIP_US    500.0     /* a flip is submitted so long after the refresh before its own */
#define PP_PACE_READY      12        /* refreshes seen before it is trusted... */
#define PP_PACE_STALE_US   700000.0  /* ...and the longest without one */
#define PP_PACE_ROUGH      0.12      /* seen so far from where they should be, it is another rate than the mode says */

typedef struct pp_pace {
    /* the TV */
    double  nominal_us;              /* a refresh, by the output mode; 0 not known: nothing is done here */
    double  period_us;               /* ...and as measured */
    double  at_us;                   /* refresh `number` was then */
    int64_t number;
    double  seen_us;                 /* when the loop last saw one */
    int     seen;
    double  since_us;                /* the first one of these, and its number: what the period is measured over */
    int64_t since;
    int     strays;                  /* in a row, nowhere near a refresh: it has moved */
    double  rough;                   /* how far off they are seen, on average, in refreshes */
    double  cost_us;                 /* from seeing a new picture to submitting its flip, the longest lately */
    /* the film */
    double  picture_us;              /* how long one is, by the stream; 0 not known */
    double  raw_us, smooth_us;       /* the last one's time by the clock, and without the rounding */
    int64_t turn[PP_PACE_CYCLE];     /* the refreshes of the last ones, the latest at (count - 1) % PP_PACE_CYCLE */
    int     count;
    int     steady;                  /* of these, the last ones that came as evenly as the stream says */
    /* for the log: since pp_pace_take_counts */
    int     given, taken_twice;      /* pictures given a refresh; those whose refresh had one already */
    int     shown, off, missed;      /* seen on screen; not at the refresh they were for; never seen there */
    int64_t shown_turn;              /* the last one seen, and what it was for */
    int     shown_any;
} pp_pace;

typedef struct pp_pace_counts {
    double hz, fps, lead_ms;
    int    given, taken_twice, shown, off, missed;
} pp_pace_counts;

/* The output mode: a refresh every `period_us`. The same again changes nothing. */
void pp_pace_set_refresh(pp_pace *p, double period_us);
/* The film: a picture every `picture_us` by its container, 0 not known. */
void pp_pace_set_picture(pp_pace *p, double picture_us);
/* A refresh has just gone by (seen a little late, never early). */
void pp_pace_refresh(pp_pace *p, double seen_us);
/* A new picture took so long from being seen by the loop to its flip. */
void pp_pace_cost(pp_pace *p, double us);
int  pp_pace_ready(const pp_pace *p, double now_us);

/* The picture that is due at `due_us` by the clock, at `speed` times the film's own: when it is to be
 * handed over (host time, us) and in *turn its refresh. *turn is -1 where nothing is known yet
 * (it is due_us then), and -2 when another picture has that refresh: it is not to be shown. */
double pp_pace_turn(pp_pace *p, double due_us, double speed, double now_us, int64_t *turn);

/* The flip of the picture that has that refresh: not before this (host time, us); 0: at any time. */
double pp_pace_flip_after(const pp_pace *p, int64_t turn, double now_us);

/* On screen since the refresh seen at `seen_us`: the picture that was given `turn`, `skipped`
 * others handed over since the last one shown. For the log. */
void pp_pace_shown(pp_pace *p, int64_t turn, int skipped, double seen_us);
void pp_pace_take_counts(pp_pace *p, pp_pace_counts *out);

#ifdef __cplusplus
}
#endif
