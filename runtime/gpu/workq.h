#pragma once
// In-order work queue served by one thread of its own (android/PLAN_HILO_GE.md): closures run in the order they were
// posted; wait_idle() returns once everything posted before it has run, so the poster then sees all of its effects.
// Used by the GE thread (ge_thread.h: the display lists, phase 1) and the GL thread (gpu_gl.h: GL work, phase 2).
// No thread_local (see perf.h): the owning thread is recognised by comparing pthread_self().
#include "platform.h"
#include "perf.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <pthread.h>

#if defined(__aarch64__) && TTT_PERF
static inline uint64_t wq_ns() { return perf_clock(); }   // the architected timer in ns: steady_clock (clock_gettime) was 6 % of the GE thread's samples while spinning
#else
static inline uint64_t wq_ns() { return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
#endif

struct WorkQ {
    std::mutex mx;
    std::condition_variable cv, idle_cv;
    std::deque<std::function<void()>> q;
    std::atomic<int> queued{0};    // posted, not taken yet (the consumer spins on it before sleeping)
    std::atomic<int> pending{0};   // posted, not finished: 0 = idle
    std::atomic<int> waiters{0};   // threads blocked in wait_idle / wait_below (the consumer then signals after every item)
    bool sleeping = false;
    pthread_t tid;
    std::atomic<bool> started{false};
    int zone = PZ_GE;              // perf zone of the work items on the consumer thread
    void (*on_start)() = nullptr;  // first thing the consumer thread runs (perf registration, GL context)

    bool is_self() const { return started.load(std::memory_order_acquire) && pthread_equal(pthread_self(), tid); }

    void loop() {
        if (on_start) on_start();
        std::deque<std::function<void()>> batch;
        for (;;) {
            // when the poster sends the next item right away (stall after EnQueue, SetFrameBuf after DrawSync) it comes
            // within microseconds: spin briefly before sleeping. Most gaps are milliseconds, so the spin stays short
            uint64_t t0 = wq_ns();
            while (queued.load(std::memory_order_acquire) == 0 && wq_ns() - t0 < 50000) ttt_cpu_relax();
            {
                std::unique_lock<std::mutex> lk(mx);
                if (q.empty()) {
                    sleeping = true;
                    cv.wait(lk, [this] { return !q.empty(); });
                    sleeping = false;
                }
                batch.swap(q);
                queued.fetch_sub((int)batch.size(), std::memory_order_relaxed);
            }
            for (auto& f : batch) {
                { PERF(zone); f(); }
                f = nullptr;
                pending.fetch_sub(1);   // seq_cst with the waiter's fetch_add/load below: one of the two sees the other
                if (waiters.load()) { std::lock_guard<std::mutex> lk(mx); idle_cv.notify_all(); }
            }
            batch.clear();
        }
    }
    void start() {
        std::thread t([this] { loop(); });
        tid = t.native_handle();
        started.store(true, std::memory_order_release);
        t.detach();
    }
    void post(std::function<void()> f) {
        bool wake;
        {
            std::lock_guard<std::mutex> lk(mx);
            q.push_back(std::move(f));
            pending.fetch_add(1, std::memory_order_relaxed);
            queued.fetch_add(1, std::memory_order_release);
            wake = sleeping;
        }
        if (wake) cv.notify_one();
    }
    // waits until at most n posted items are still unfinished (n = 0: everything posted so far has run)
    void wait_below(int n, int perf_zone) {
        if (is_self() || pending.load(std::memory_order_acquire) <= n) return;
        PERF(perf_zone);
        uint64_t t0 = wq_ns();
        while (wq_ns() - t0 < 30000) {
            if (pending.load(std::memory_order_acquire) <= n) return;
            ttt_cpu_relax();
        }
        waiters.fetch_add(1);
        {
            std::unique_lock<std::mutex> lk(mx);
            idle_cv.wait(lk, [this, n] { return pending.load() <= n; });
        }
        waiters.fetch_sub(1);
    }
    void wait_idle(int perf_zone) { wait_below(0, perf_zone); }
};
