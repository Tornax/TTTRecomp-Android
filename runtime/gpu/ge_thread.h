#pragma once
// GE thread (phase 1 of android/PLAN_HILO_GE.md). The game hands all of a frame's GE work over at its first stall update
// and then runs ~3 ms of logic before DrawSync; with the display lists walked on their own thread that logic overlaps the
// GE instead of following it. One producer (the thread that runs the HLE calls) and one consumer. Work items are closures
// run in order, so the GE thread sees exactly the sequence of list chunks and port calls the synchronous version did;
// DrawSync, SetFrameBuf and anything that reads GE state back wait until the queue is empty.
// TTT_GE_THREAD=0 keeps everything on the game thread (default with fewer than 4 cores).
#include "gpu/workq.h"
#include <cstdio>
#include <cstdlib>

static WorkQ gtq;
static int gt_state = -1;
static inline bool gt_is_self() { return gtq.is_self(); }

static void gt_start_hook() {
#if TTT_PERF
    perf_ge_last = perf_clock();
    perf_ge_tid = pthread_self();
    perf_ge_set = true;
#endif
}

// true when work must be posted: the thread is on and the caller is not the GE thread itself
static bool gt_on() {
    if (gt_state < 0) {
        const char* e = getenv("TTT_GE_THREAD");
        unsigned hc = std::thread::hardware_concurrency();
        gt_state = e && *e ? (atoi(e) != 0 ? 1 : 0) : (hc >= 4 ? 1 : 0);
        printf("ge: hilo propio para las listas del GE: %s (%u nucleos)\n", gt_state ? "si" : "no", hc);
        fflush(stdout);
        if (gt_state) { gtq.zone = PZ_GE; gtq.on_start = gt_start_hook; gtq.start(); }
    }
    return gt_state > 0 && !gt_is_self();
}

static void gt_post(std::function<void()> f) { gtq.post(std::move(f)); }
// waits until every posted item has run (the GE thread's writes are visible afterwards)
static void gt_wait_idle() { gtq.wait_idle(PZ_GEW); }

// runs f on the GE thread in order with the lists, or right here without the thread
template <class F> static void gt_do(F&& f) {
    if (gt_on()) gt_post(std::function<void()>(std::forward<F>(f)));
    else f();
}
