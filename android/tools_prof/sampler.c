// LD_PRELOAD sampling profiler: every PROF_US microseconds each thread of the process gets SIGPROF; the handler stores
// (tid, pc, lr) in a ring the sampler thread appends to $PROF_OUT (binary). /proc/self/maps is copied to $PROF_OUT.maps.
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <dirent.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <stdatomic.h>
#include <stdint.h>
typedef struct { uint32_t tid; uint32_t pad; uint64_t pc, lr, st[6]; } Smp;
#define RING (1 << 20)
static Smp ring[RING];
static atomic_uint_fast64_t head, tail;
static FILE* out;
static void handler(int sig, siginfo_t* si, void* uc_) {
    ucontext_t* uc = (ucontext_t*)uc_;
    uint64_t h = atomic_fetch_add(&head, 1);
    Smp* s = &ring[h & (RING - 1)];
    s->tid = (uint32_t)syscall(SYS_gettid);
    s->pc = uc->uc_mcontext.pc; s->lr = uc->uc_mcontext.regs[30];
    uint64_t fp = uc->uc_mcontext.regs[29], sp = uc->uc_mcontext.sp;
    for (int i = 0; i < 6; i++) {
        s->st[i] = 0;
        if (fp < sp || fp > sp + (32u << 20) || (fp & 15)) continue;
        uint64_t nfp = ((uint64_t*)fp)[0];
        s->st[i] = ((uint64_t*)fp)[1];
        if (nfp <= fp) { fp = 0; continue; }
        fp = nfp;
    }
}
static void* sampler(void* a) {
    int us = getenv("PROF_US") ? atoi(getenv("PROF_US")) : 1000;
    int self = (int)syscall(SYS_gettid), pid = getpid();
    int n = 0;
    if (getenv("PROF_DELAY")) sleep(atoi(getenv("PROF_DELAY")));
    for (;;) {
        usleep(us);
        DIR* d = opendir("/proc/self/task");
        if (d) { struct dirent* e; while ((e = readdir(d))) { int t = atoi(e->d_name); if (t > 0 && t != self) syscall(SYS_tgkill, pid, t, SIGPROF); } closedir(d); }
        if (++n % 200 == 0) {
            uint64_t h = atomic_load(&head), t = atomic_load(&tail);
            for (; t < h; t++) fwrite(&ring[t & (RING - 1)], sizeof(Smp), 1, out);
            atomic_store(&tail, t); fflush(out);
        }
    }
    return 0;
}
__attribute__((constructor)) static void init(void) {
    const char* o = getenv("PROF_OUT"); if (!o) return;
    out = fopen(o, "wb"); if (!out) return;
    char mp[512]; snprintf(mp, sizeof mp, "%s.maps", o);
    FILE* m = fopen("/proc/self/maps", "r"), *w = fopen(mp, "w");
    if (m && w) { char b[4096]; size_t k; while ((k = fread(b, 1, sizeof b, m)) > 0) fwrite(b, 1, k, w); }
    if (m) fclose(m); if (w) fclose(w);
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = handler; sa.sa_flags = SA_SIGINFO | SA_RESTART; sigaction(SIGPROF, &sa, 0);
    pthread_t th; pthread_create(&th, 0, sampler, 0); pthread_detach(th);
}
