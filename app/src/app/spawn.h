/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Threads that cannot abort the app. std::thread throws when the system refuses
 * a thread (too many, no memory), and an exception nobody catches aborts; a
 * vector of joinable threads unwound by it aborts too.
 *
 * Jelly5-IPTV, JELLY5_STACKS_V1: nor can std::thread be told how much stack a
 * thread is to have, and the console's default is too little (thread_stack.h).
 */
#pragma once

#include "thread_stack.h"

#include <functional>
#include <memory>
#include <pthread.h>
#include <vector>

namespace jelly5 {
namespace detail {

inline void *run(void *job)
{
    const std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()> *>(job));
    (*f)();
    return nullptr;
}

/* false: the system refused, and f has not run. */
inline bool start(pthread_t *t, std::function<void()> f)
{
    std::unique_ptr<std::function<void()>> own(new std::function<void()>(std::move(f)));
    if (jelly5_thread(t, run, own.get()) != 0)
        return false;
    own.release();                      /* (it is the thread's now) */
    return true;
}

} // namespace detail

/* Runs f on a detached thread. false when the system refused one: nothing ran,
 * so the caller undoes what it set up for it (a "loading" flag, say). */
inline bool spawn(std::function<void()> f)
{
    pthread_t t;
    if (!detail::start(&t, std::move(f)))
        return false;
    pthread_detach(t);
    return true;
}

/* Runs the jobs side by side and returns when all are done. A job whose thread
 * cannot be started runs on the caller instead; every started one is joined. */
inline void run_all(const std::vector<std::function<void()>> &jobs)
{
    std::vector<pthread_t> running;
    running.reserve(jobs.size());
    for (const auto &job : jobs) {
        pthread_t t;
        if (detail::start(&t, job))
            running.push_back(t);
        else
            job();
    }
    for (const pthread_t &t : running)
        pthread_join(t, nullptr);
}

} // namespace jelly5
