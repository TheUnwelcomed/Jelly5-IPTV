/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_PACE_V1: does each picture of a film get its turn on the TV? First in a model of the
 * player's two threads, of plays of ten minutes, for every usual frame rate at 60 and 120 Hz; then
 * with pp_playback.c itself, in real time, against a TV of this test's own.
 */
#include "pp_playback.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

void pp_stage_bc_checkpoint(const char *a, const char *b) { (void)a, (void)b; }
void pp_stage_bc(const char *a, const char *b) { (void)a, (void)b; }
void evo_boot_log(const char *f, ...) { (void)f; }

static int failures;
#define CHECK(ok, ...)                                \
    do {                                              \
        if (!(ok)) {                                  \
            failures++;                               \
            printf("FAIL (line %d): ", __LINE__);     \
            printf(__VA_ARGS__);                      \
            printf("\n");                             \
        }                                             \
    } while (0)

static double u(void) { return drand48(); }
/* what a sleep takes longer than asked, ms: a little, and now and then a good deal */
static double slip(void) { return 0.02 + 0.08 * u() + (u() < 0.01 ? 0.8 * u() : 0.0); }

/* A play in the model. -> how many in a hundred pictures were on screen longer or shorter than the
 * film and the TV make them. heavy: drawing takes 3 ms more. */
static double model(double fps, double hz, double tick_ms, int heavy, double hz_told, int seed, double *late_ms)
{
    const double P = 1000.0 / hz, D = 1000.0 / fps, r = D / P;
    const int lo = (int)floor(r + 0.02), hi = (int)ceil(r - 0.02), N = (int)(600 * fps);
    srand48(seed * 7919 + 13);
    const double ppm = (u() - 0.5) * 20e-6, start = 2500 + u() * P;
    pp_pace p;
    memset(&p, 0, sizeof p);
    pp_pace_set_refresh(&p, 1e6 / hz_told);
    pp_pace_set_picture(&p, 1e3 * D);
    for (int i = 1; i * P < 2480; i++)          /* the loading screen before it */
        pp_pace_refresh(&p, 1e3 * (i * P + 0.03 + 0.15 * u()));
    double t = 2480, dec = start, out[2], late = 0;
    int64_t turns[2], turn = -1;
    int ks[2], n = 0, k = 0, cur = -1, before = -1;
    long last = -1, wrong = 0, shown = 0;
    while (before < N - 1) {
        while (n < 2 && k <= N && (n == 0 || out[n - 1] <= t)) {     /* the decode thread */
            const double raw = k * D * (1 + ppm), due = start + (tick_ms > 0 ? floor(raw / tick_ms + 0.5) * tick_ms : raw);
            const double ready = dec + 0.5 + 1.5 * u() + (u() < 0.01 ? 4 * u() : 0);
            int64_t tn;
            const double at = pp_pace_turn(&p, 1e3 * due, 1.0, 1e3 * (ready > t - 5 ? ready : t), &tn) / 1e3;
            if (tn == -2) {
                k++;
                dec = ready;
                continue;
            }
            out[n] = at > ready ? at + slip() : ready;
            turns[n] = tn;
            ks[n] = k++;
            dec = out[n++];
        }
        int got = 0;
        while (n && out[0] <= t) {
            cur = ks[0];
            turn = turns[0];
            out[0] = out[1], turns[0] = turns[1], ks[0] = ks[1];
            n--;
            got = 1;
        }
        if (!got) {
            if (k > N && !n)
                break;
            t += 1 + slip();
            continue;
        }
        const double seen = t;                                        /* the render loop */
        t += 0.5 + 0.7 * u() + (heavy ? 3 : 0);
        const double gpu = 1.0 + u() * u() + (u() < 0.02 ? 1.5 * u() : 0);
        t += ceil(gpu / 0.31) * (0.25 + slip()) + 0.05;
        pp_pace_cost(&p, 1e3 * (t - seen));
        const double after = pp_pace_flip_after(&p, turn, 1e3 * t) / 1e3;
        if (after > t)
            t = after + slip();
        const long on = (long)floor(t / P) + 1;
        t = on * P + 0.03 + 0.15 * u();
        pp_pace_refresh(&p, 1e3 * t);
        late += on * P - (start + cur * D * (1 + ppm));
        if (last >= 0) {
            shown++;
            wrong += on - last < lo || on - last > hi;
        }
        last = on;
        before = cur;
    }
    if (late_ms)
        *late_ms = late / (double)(shown + 1);
    return 100.0 * (double)wrong / (double)shown;
}

static void test_model(void)
{
    static const struct {
        double fps, hz;
        int    every;      /* the film and the TV do not divide: one picture in so many has to give, 0 none */
    } can[] = {
        {24000 / 1001.0, 120000 / 1001.0, 0}, {24, 120000 / 1001.0, 200}, {25, 120000 / 1001.0, 0}, {30000 / 1001.0, 120000 / 1001.0, 0},
        {30, 120000 / 1001.0, 250}, {50, 120000 / 1001.0, 0}, {60000 / 1001.0, 120000 / 1001.0, 0}, {60, 120000 / 1001.0, 500},
        {120000 / 1001.0, 120000 / 1001.0, 0}, {24000 / 1001.0, 60000 / 1001.0, 0}, {24, 60000 / 1001.0, 0}, {25, 60000 / 1001.0, 0},
        {30000 / 1001.0, 60000 / 1001.0, 0}, {30, 60000 / 1001.0, 500}, {50, 60000 / 1001.0, 0}, {60000 / 1001.0, 60000 / 1001.0, 0},
        {60, 60000 / 1001.0, 0},
    };
    printf("  pictures on screen longer or shorter than their turn, the worst of 16 plays:\n");
    for (size_t i = 0; i < sizeof can / sizeof can[0]; i++) {
        double worst = 0, late = 0, l;
        for (int play = 0; play < 16; play++) {
            const double w = model(can[i].fps, can[i].hz, play % 2 ? 1.0 : 1.0 / 90, play % 4 > 1, can[i].hz, play, &l);
            worst = w > worst ? w : worst;
            late += l / 16;
        }
        const double least = can[i].every ? 100.0 / can[i].every : 0.0;
        printf("  %7.3f a second at %6.2f Hz: %.2f %%%s\n", can[i].fps, can[i].hz, worst, can[i].every ? ", as many as have to" : "");
        /* (120 a second leave the drawing no time to spare) */
        const int tight = can[i].fps > 100;
        CHECK(worst < least + (tight ? 0.5 : 0.05), "%.3f at %.2f Hz: %.2f %%, not %.2f", can[i].fps, can[i].hz, worst, least);
        CHECK(late > 0 && late < (tight ? 2.2 : 1.2) * 1000 / can[i].hz + 4, "%.3f at %.2f Hz: on screen %.1f ms after its time", can[i].fps, can[i].hz, late);
    }
    /* the output mode says 59.94 and it is 60, or the other way */
    CHECK(model(60, 60, 1, 0, 60000 / 1001.0, 3, NULL) < 0.1, "a TV at 60 that is said to be at 59.94");
    CHECK(model(24000 / 1001.0, 120000 / 1001.0, 1, 0, 120, 4, NULL) < 0.1, "a TV at 119.88 that is said to be at 120");
}

/* The refreshes: found again after a gap, a change of mode, a loop that was held up. */
static void test_refreshes(void)
{
    pp_pace p;
    memset(&p, 0, sizeof p);
    int64_t turn;
    CHECK(pp_pace_turn(&p, 1000, 1, 1000, &turn) == 1000 && turn == -1, "no mode told: as the clock says");
    const double P = 1e6 * 1001 / 120000;
    pp_pace_set_refresh(&p, P);
    pp_pace_set_picture(&p, 2 * P);
    CHECK(pp_pace_turn(&p, 1000, 1, 1000, &turn) == 1000 && turn == -1, "no refresh seen yet: as the clock says");
    double t = 5000;
    for (int i = 0; i < 40; i++)
        pp_pace_refresh(&p, t += P);
    CHECK(pp_pace_ready(&p, t), "40 refreshes seen");
    double hand = pp_pace_turn(&p, t + 20000, 1, t, &turn), next;
    CHECK(turn > 0 && hand > t + 5000 && hand < t + 30000, "a turn: handed over %.0f us from now", hand - t);
    int64_t t2;
    next = pp_pace_turn(&p, t + 20000 + 2 * P, 1, t, &t2);
    CHECK(t2 == turn + 2 && fabs(next - hand - 2 * P) < 1, "the next one two refreshes on (%lld)", (long long)(t2 - turn));
    /* the flip: after the refresh before its own, and before that */
    const double after = pp_pace_flip_after(&p, turn, t);
    CHECK(after > hand && after - hand < 20000, "its flip %.0f us after it was handed over", after - hand);
    CHECK(pp_pace_flip_after(&p, -1, t) == 0, "no turn: a flip at any time");
    /* two for one refresh */
    pp_pace_turn(&p, t + 20000 + 2 * P + 50, 1, t, &turn);
    CHECK(turn == -2, "a second one for the same refresh is not shown (%lld)", (long long)turn);
    /* half speed: twice as long each */
    pp_pace_set_picture(&p, 2 * P + 1);
    pp_pace_turn(&p, t + 60000, 0.5, t, &turn);
    for (int i = 1; i < 6; i++) {
        pp_pace_turn(&p, t + 60000 + i * 4 * P, 0.5, t, &t2);
        CHECK(t2 == turn + 4 * i, "at half speed: four refreshes each (%lld after %d)", (long long)(t2 - turn), i);
    }
    /* a rate that is not the stream's: each by its own time */
    pp_pace_set_picture(&p, 16683);
    pp_pace_turn(&p, t + 200000, 1, t, &turn);
    for (int i = 1; i < 40; i++) {
        const int64_t was = turn;
        pp_pace_turn(&p, t + 200000 + i * 40000.0 + 300 * (i % 7), 1, t, &turn);
        CHECK(turn - was == 4 || turn - was == 5, "25 a second that calls itself 59.94: %lld refreshes", (long long)(turn - was));
    }
    /* nobody told for a while */
    CHECK(!pp_pace_ready(&p, t + 2e6), "no refresh for 2 s: not to be trusted");
    CHECK(pp_pace_turn(&p, t + 2e6 + 500, 1, t + 2e6, &turn) == t + 2e6 + 500 && turn == -1, "...and as the clock says");
    t += 2e6;
    for (int i = 0; i < 40; i++)
        pp_pace_refresh(&p, t += P);
    CHECK(pp_pace_ready(&p, t), "...and again");
    /* the grid moves by half a refresh: found again */
    t += P / 2;
    for (int i = 0; i < 60; i++)
        pp_pace_refresh(&p, t += P);
    pp_pace_turn(&p, t + 30000, 1, t, &turn);
    const double off = fmod(pp_pace_flip_after(&p, turn, t) - PP_PACE_FLIP_US - t + 1000 * P + P / 2, P) - P / 2;
    CHECK(fabs(off) < 300, "refreshes half a refresh later than before: found again (%.0f us off)", off);
    pp_pace_set_refresh(&p, 2 * P);
    CHECK(!pp_pace_ready(&p, t), "another mode: from the start");
    /* a rate the mode does not say: not to be trusted, and as the clock says */
    static const double other[] = {50, 48, 72, 75, 90, 100, 24, 30};
    for (size_t i = 0; i < sizeof other / sizeof other[0]; i++) {
        int trusted = 0;
        for (int k = 0; k < 2000; k++) {
            pp_pace_refresh(&p, t += 1e6 / other[i] + 150 * u());
            trusted += k > 60 && pp_pace_ready(&p, t);
        }
        CHECK(trusted < 40 || fabs(60 / other[i] - floor(60 / other[i] + 0.5)) < 0.01, "%.0f Hz that says it is 59.94: trusted %d times of 1940", other[i], trusted);
    }
    for (int k = 0; k < 400; k++)
        pp_pace_refresh(&p, t += 2 * P + 150 * u());
    CHECK(pp_pace_ready(&p, t), "...and the right one again");
}

/* --- pp_playback.c itself, two threads, in real time --------------------------------------- */

static pp_playback s_pb;
static double s_fps;
static int s_stop;
static void sleep_until(double us)
{
    const double wait = us - pp_clock_host_us();
    if (wait > 0)
        usleep((useconds_t)wait);
}
static void *decode(void *arg)
{
    static uint8_t plane[64];
    (void)arg;
    for (int k = 0; !__atomic_load_n(&s_stop, __ATOMIC_ACQUIRE); k++) {
        pp_frame f;
        memset(&f, 0, sizeof f);
        f.format = PP_FRAME_NV12;
        f.width = f.height = 4;
        f.planes[0] = f.planes[1] = plane;
        f.strides[0] = f.strides[1] = 8;
        f.pts_us = (int64_t)(floor(k * 1000.0 / s_fps + 0.5) * 1000);
        usleep(700);
        pp_playback_push_frame(&s_pb, &f);
    }
    return NULL;
}

static void test_threads(double fps, double hz, int seconds)
{
    memset(&s_pb, 0, sizeof s_pb);
    pp_playback_init(&s_pb);
    pp_playback_on_file_open(&s_pb);
    s_fps = fps;
    s_stop = 0;
    const double P = 1e6 / hz, zero = pp_clock_host_us();
    pp_playback_set_refresh(&s_pb, P);
    pp_playback_set_rate(&s_pb, fps);
    pthread_t th;
    int began = 0, shown = 0, wrong = 0, slow = 0;
    long last = -1;
    uint32_t serial = 0;
    const double r = hz / fps;
    const int lo = (int)floor(r + 0.02), hi = (int)ceil(r - 0.02);
    double now;
    while ((now = pp_clock_host_us()) - zero < seconds * 1e6) {
        if (!began && now - zero > 1e6) {
            began = 1;
            pthread_create(&th, NULL, decode, NULL);
        }
        pp_video_frame f;
        const int have = pp_playback_get_video_frame(&s_pb, &f), fresh = have && f.serial != serial;
        if (!fresh && began) {
            usleep(1000);
            continue;
        }
        usleep(1500);                                                 /* drawing */
        const double ready = pp_clock_host_us();
        if (fresh)
            sleep_until(f.flip_after_us);
        const long on = (long)floor((pp_clock_host_us() - zero) / P) + 1;
        sleep_until(zero + (double)on * P);
        const double seen = pp_clock_host_us();
        slow += seen - (zero + (double)on * P) > 1500;                 /* this machine had other things to do */
        pp_playback_refreshed(&s_pb, fresh ? &f : NULL, ready - now, seen);
        if (fresh) {
            if (last >= 0 && now - zero > 2e6) {
                shown++;
                wrong += on - last < lo || on - last > hi || f.serial != serial + 1;
            }
            last = on;
            serial = f.serial;
        }
    }
    __atomic_store_n(&s_stop, 1, __ATOMIC_RELEASE);
    pthread_join(th, NULL);
    pp_pace_counts k;
    pp_playback_take_pace(&s_pb, &k);
    printf("  with threads: %.3f a second at %.2f Hz: %d of %d longer or shorter than their turn, %d not at their refresh, %d never seen, "
           "handed over %.1f ms before (%d times this machine was late)\n", fps, hz, wrong, shown, k.off, k.missed, k.lead_ms, slow);
    /* (LOOSE_TIMES: a busy machine's own delays say nothing about the code: the model above does) */
    const int loose = getenv("LOOSE_TIMES") != NULL;
    CHECK(shown > (seconds - 2.5) * fps * (loose ? 0.3 : 0.95), "pictures shown: %d", shown);
    CHECK(loose || wrong <= 2 + 4 * slow + shown / 50, "%.3f at %.2f Hz: %d of %d", fps, hz, wrong, shown);
    pp_playback_shutdown(&s_pb);
}

int main(void)
{
    test_refreshes();
    test_model();
    test_threads(60, 120000 / 1001.0, 8);
    test_threads(24000 / 1001.0, 120000 / 1001.0, 8);
    test_threads(60000 / 1001.0, 60000 / 1001.0, 8);
    test_threads(24000 / 1001.0, 60000 / 1001.0, 8);
    if (failures) {
        printf("pace: %d failure(s)\n", failures);
        return 1;
    }
    printf("pace: ok\n");
    return 0;
}
