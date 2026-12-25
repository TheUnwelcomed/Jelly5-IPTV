/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_STACKS_V1: threads with room to work in.
 *
 * A thread that asks for nothing gets 64 KB of stack on the console, a hundredth of what the same
 * code has on a computer. One request with its answer went 69 KB deep there (2026-12-24), and the
 * app was gone before its first screen, although every test on a computer had passed. The engine's
 * own threads have long had a megabyte (evo_thread.h); this is for all the others.
 *
 * app/scripts/stack-check.py measures the built app: how deep each thread can go, against what it
 * is given here.
 */
#pragma once

#include <pthread.h>

#define JELLY5_THREAD_STACK (256u * 1024u)

/* As pthread_create() without attributes. Not 0: there is no thread, and fn has not run. */
static inline int jelly5_thread(pthread_t *thread, void *(*fn)(void *), void *arg)
{
    pthread_attr_t with;
    int rc = pthread_attr_init(&with);
    if (rc != 0)
        return rc;
    rc = pthread_attr_setstacksize(&with, JELLY5_THREAD_STACK);
    if (rc == 0)
        rc = pthread_create(thread, &with, fn, arg);
    pthread_attr_destroy(&with);
    return rc;
}
