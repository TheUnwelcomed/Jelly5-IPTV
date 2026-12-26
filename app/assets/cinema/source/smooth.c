/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_HALL_V1: smooth() of develop.py for pictures as big as those of seat.cpp: an
 * a-trous filter, wider each round, that never goes across an edge of what is there. Only where `cover`
 * is over nought is there anything. develop_seat.py builds it.
 */
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float *light, *out; const float *facing, *far, *cover; int w, h, step, round, y0, y1; float strict; } part_t;

static void *work(void *arg)
{
    const part_t *p = (const part_t *)arg;
    static const float k[5] = {1 / 16.f, 1 / 4.f, 3 / 8.f, 1 / 4.f, 1 / 16.f};
    const int w = p->w, h = p->h, step = p->step;
    for (int y = p->y0; y < p->y1; y++)
        for (int x = 0; x < w; x++) {
            const size_t i = (size_t)y * w + x;
            float *o = p->out + 3 * i;
            const float *l = p->light + 3 * i;
            if (p->cover[i] <= 0) {
                o[0] = o[1] = o[2] = 0;
                continue;
            }
            const float a = 0.25f * l[0] + 0.5f * l[1] + 0.25f * l[2], far = p->far[i], near = 1 / (0.03f * far * step + 0.02f);
            float sum[3] = {0, 0, 0}, all = 0;
            for (int dy = -2; dy <= 2; dy++) {
                const int yy = y + dy * step;
                if (yy < 0 || yy >= h)
                    continue;
                for (int dx = -2; dx <= 2; dx++) {
                    const int xx = x + dx * step;
                    if (xx < 0 || xx >= w)
                        continue;
                    const size_t j = (size_t)yy * w + xx;
                    if (p->cover[j] <= 0)
                        continue;
                    float v = k[dy + 2] * k[dx + 2];
                    if (j != i) {
                        if (p->facing) {
                            const float *n = p->facing + 3 * i, *m = p->facing + 3 * j;
                            float c = n[0] * m[0] + n[1] * m[1] + n[2] * m[2];
                            c = c < 0 ? 0 : c > 1 ? 1 : c;
                            c *= c, c *= c, c *= c;
                            v *= c * c * c;                     /* (to the 24th) */
                        }
                        const float *q = p->light + 3 * j;
                        const float b = 0.25f * q[0] + 0.5f * q[1] + 0.25f * q[2], big = a > b ? a : b;
                        v *= expf(-fabsf(far - p->far[j]) * near - fabsf(a - b) / (p->strict / (1 + p->round) * sqrtf(big + 1e-4f) + 1e-5f));
                    }
                    const float *q = p->light + 3 * j;
                    sum[0] += q[0] * v, sum[1] += q[1] * v, sum[2] += q[2] * v, all += v;
                }
            }
            o[0] = sum[0] / all, o[1] = sum[1] / all, o[2] = sum[2] / all;
        }
    return NULL;
}

void smooth(float *light, const float *facing, const float *far, const float *cover, int w, int h, int rounds, float strict, int threads)
{
    float *other = malloc((size_t)w * h * 3 * sizeof(float));
    for (int r = 0; r < rounds; r++) {
        pthread_t t[16];
        part_t p[16];
        threads = threads < 1 ? 1 : threads > 16 ? 16 : threads;
        for (int i = 0; i < threads; i++) {
            p[i] = (part_t){light, other, facing, far, cover, w, h, 1 << r, r, h * i / threads, h * (i + 1) / threads, strict};
            pthread_create(&t[i], NULL, work, &p[i]);
        }
        for (int i = 0; i < threads; i++)
            pthread_join(t[i], NULL);
        memcpy(light, other, (size_t)w * h * 3 * sizeof(float));
    }
    free(other);
}
