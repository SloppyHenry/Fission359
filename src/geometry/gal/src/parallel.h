// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Work shared among threads. Private to this library.

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

#include "fission/geo/refine.h"

namespace fission::geo {

/// How many threads to use: `wanted`, or for 0 as many as the computer has, at most 16.
inline unsigned threadsFor(unsigned wanted) {
    return wanted != 0 ? wanted : std::clamp(std::thread::hardware_concurrency(), 1U, 16U);
}

/// Calls `work(who, i)` for every i below `count`, each once, in no particular order; `who` is the
/// number of the thread, below `threads`. What it makes must depend on `i` alone. `stop` is asked
/// between the pieces, always from the calling thread. False when it asked to give up. What `work`
/// throws is thrown again here.
template <class Work>
bool inParallel(std::size_t count, unsigned threads, const StopAsked& stop, const Work& work) {
    std::atomic<std::size_t> next{0};
    std::atomic<bool> halt{false};
    bool stopped = false;
    std::mutex guard;
    std::exception_ptr failure;
    const auto run = [&](unsigned who) {
        try {
            while (!halt.load()) {
                if (who == 0 && stop && stop()) {
                    stopped = true;
                    halt.store(true);
                    return;
                }
                const std::size_t i = next.fetch_add(1);
                if (i >= count) {
                    return;
                }
                work(who, i);
            }
        } catch (...) {
            const std::lock_guard lock(guard);
            failure = failure ? failure : std::current_exception();
            halt.store(true);
        }
    };
    std::vector<std::thread> pool;
    pool.reserve(threads);
    for (unsigned who = 1; who < threads && who < count; ++who) {
        try {
            pool.emplace_back(run, who);
        } catch (...) {
            break; // no more threads to be had: the others do it
        }
    }
    run(0);
    for (std::thread& thread : pool) {
        thread.join();
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
    return !stopped;
}

} // namespace fission::geo
