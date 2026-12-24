/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_PACE_V1: pp_pace.h has the what and why.
 */
#include "pp_pace.h"

#include <math.h>
#include <string.h>

/* On screen so long after its time by the clock, on average, as it was before: the drawing (some
 * 4 ms) and half a refresh. Sound and picture stay where they were. */
#define AFTER_DUE_US 4000.0
#define ROUNDING_US  1600.0    /* a timestamp's rounding, twice over */
#define MOST_LEAD_US 60000.0
#define OFF_NOMINAL  0.0015    /* 59.94 and 60 Hz are 0.001 apart, and the mode does not always say which */
#define MEASURE_OVER 240       /* refreshes before the period is what was measured */

static double least(double a, double b) { return a < b ? a : b; }
static double most(double a, double b) { return a > b ? a : b; }

void pp_pace_set_refresh(pp_pace *p, double period_us)
{
    if (fabs(period_us - p->nominal_us) < 1.0)
        return;
    p->nominal_us = p->period_us = period_us;
    p->seen = p->strays = p->count = p->shown_any = 0;
    p->rough = 0.0;
}

void pp_pace_set_picture(pp_pace *p, double picture_us)
{
    p->picture_us = picture_us > 4000.0 && picture_us < 200000.0 ? picture_us : 0.0;
    p->count = 0;
}

/* Which refresh a time falls to. */
static double number_at(const pp_pace *p, double t) { return (double)p->number + (t - p->at_us) / p->period_us; }
static double time_of(const pp_pace *p, int64_t n) { return p->at_us + (double)(n - p->number) * p->period_us; }

void pp_pace_refresh(pp_pace *p, double seen_us)
{
    if (p->nominal_us <= 0.0)
        return;
    if (!p->seen || seen_us - p->seen_us > 5e6 || seen_us < p->seen_us) {
        p->at_us = p->seen_us = p->since_us = seen_us;
        p->number += 1000;     /* (what was numbered before is void) */
        p->since = p->number;
        p->period_us = p->nominal_us;
        p->seen = 1;
        p->strays = p->count = p->shown_any = 0;
        return;
    }
    const int64_t n = llround(number_at(p, seen_us));
    const double off = seen_us - time_of(p, n);
    p->seen_us = seen_us;
    p->rough += (fabs(off) / p->period_us - p->rough) * 0.06;
    if (p->rough > PP_PACE_ROUGH || fabs(off) > 0.25 * p->period_us) {
        p->period_us = p->nominal_us;        /* what was measured across this says nothing */
        p->since = n;
        p->since_us = seen_us;
    }
    if (fabs(off) > 0.25 * p->period_us) {   /* a loop that was held up; or the mode has changed */
        if (++p->strays >= 10)
            p->seen = 0;
        return;
    }
    p->strays = 0;
    /* It is seen late by what the scheduler takes, so an early one says more than a late one. */
    const double gain = p->seen < 2 * PP_PACE_READY ? 0.3 : off < 0.0 ? 0.25 : 0.03;
    const double at = time_of(p, n) + gain * off;
    if (n > p->number) {
        const double over = (double)(n - p->since);
        if (over >= MEASURE_OVER)
            p->period_us += ((at - p->since_us) / over - p->period_us) * 0.05;
        else
            p->period_us += 0.05 * off / (double)(n - p->number);
        p->period_us = least(most(p->period_us, p->nominal_us * (1.0 - OFF_NOMINAL)), p->nominal_us * (1.0 + OFF_NOMINAL));
    }
    p->at_us = at;
    p->number = n;
    if (p->seen < 1000000)
        p->seen++;
}

void pp_pace_cost(pp_pace *p, double us)
{
    if (us < 0.0 || us > MOST_LEAD_US)
        return;
    p->cost_us = us > p->cost_us ? us : p->cost_us + (us - p->cost_us) * 0.004;
}

int pp_pace_ready(const pp_pace *p, double now_us)
{
    return p->nominal_us > 0.0 && p->seen >= PP_PACE_READY && p->rough < PP_PACE_ROUGH && now_us - p->seen_us < PP_PACE_STALE_US;
}

static double lead_of(const pp_pace *p, double each)
{
    /* (never so soon that the one before it is still on its way) */
    return least(most(p->cost_us + PP_PACE_SPARE_US, PP_PACE_LEAST_US), most(each - PP_PACE_BEHIND_US, PP_PACE_LEAST_US));
}

double pp_pace_flip_after(const pp_pace *p, int64_t turn, double now_us)
{
    if (turn < 0 || !pp_pace_ready(p, now_us))
        return 0.0;
    const double t = time_of(p, turn - 1) + PP_PACE_FLIP_US;
    return t - now_us > MOST_LEAD_US ? 0.0 : t;
}

/* How many pictures take a whole number of refreshes together, and how many; 0 none do. */
static int cycle_of(double refreshes, int64_t *in)
{
    for (int n = 1; n <= PP_PACE_CYCLE; n++) {
        const double all = refreshes * n, whole = floor(all + 0.5);
        if (whole >= 1.0 && fabs(all - whole) < 0.04) {
            *in = (int64_t)whole;
            return n;
        }
    }
    return 0;
}

double pp_pace_turn(pp_pace *p, double due_us, double speed, double now_us, int64_t *turn)
{
    *turn = -1;
    if (!pp_pace_ready(p, now_us)) {
        p->count = 0;
        return due_us;
    }
    const double each = p->picture_us > 0.0 && speed > 0.0 ? p->picture_us / speed : 0.0;
    double t = due_us;
    if (p->count > 0 && (due_us <= p->raw_us || due_us - p->raw_us > 500000.0))
        p->count = 0;          /* a jump, a new anchor: from here anew */
    if (p->count > 0 && each > 0.0 && fabs(due_us - p->raw_us - each) < ROUNDING_US) {
        const double on = p->smooth_us + each;
        t = on + (due_us - on) * 0.03;
        p->steady += p->steady < PP_PACE_CYCLE;
    } else {
        p->steady = 0;         /* (a rate that changes, or is not what the stream says: each by its own time) */
    }
    p->raw_us = due_us;
    p->smooth_us = t;

    const double x = number_at(p, t + AFTER_DUE_US + 0.5 * p->period_us);
    int64_t n = (int64_t)floor(x + 0.5), whole = 0;
    const int cycle = each > 0.0 ? cycle_of(each / p->period_us, &whole) : 0;
    if (cycle > 0 && p->steady >= cycle) {
        const int64_t same = p->turn[(p->count - cycle) % PP_PACE_CYCLE] + whole;
        if (fabs(x - (double)same) < PP_PACE_KEEP)
            n = same;
    }
    int twice = 0;
    if (p->count > 0) {
        const int64_t last = p->turn[(p->count - 1) % PP_PACE_CYCLE];
        if (n <= last) {
            n = last;
            twice = 1;
        }
    }
    p->turn[p->count % PP_PACE_CYCLE] = n;
    p->count = p->count >= 1000 * PP_PACE_CYCLE ? p->count + 1 - 900 * PP_PACE_CYCLE : p->count + 1;
    p->given++;
    if (twice) {
        p->taken_twice++;
        *turn = -2;
        return due_us;
    }
    *turn = n;
    return time_of(p, n) - lead_of(p, each > 0.0 ? each : 2.0 * p->period_us);
}

void pp_pace_shown(pp_pace *p, int64_t turn, int skipped, double seen_us)
{
    if (turn < 0 || p->nominal_us <= 0.0 || p->seen < PP_PACE_READY) {
        p->shown_any = 0;
        return;
    }
    const int64_t n = llround(number_at(p, seen_us));
    p->shown++;
    p->off += n != turn;
    if (p->shown_any && turn > p->shown_turn && skipped > 0)
        p->missed += skipped;
    p->shown_turn = turn;
    p->shown_any = 1;
}

void pp_pace_take_counts(pp_pace *p, pp_pace_counts *out)
{
    memset(out, 0, sizeof *out);
    out->hz = p->period_us > 0.0 ? 1e6 / p->period_us : 0.0;
    out->fps = p->picture_us > 0.0 ? 1e6 / p->picture_us : 0.0;
    out->lead_ms = lead_of(p, p->picture_us > 0.0 ? p->picture_us : 2.0 * p->period_us) / 1000.0;
    out->given = p->given;
    out->taken_twice = p->taken_twice;
    out->shown = p->shown;
    out->off = p->off;
    out->missed = p->missed;
    p->given = p->taken_twice = p->shown = p->off = p->missed = 0;
}
