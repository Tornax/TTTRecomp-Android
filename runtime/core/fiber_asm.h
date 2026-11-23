#pragma once
// User mode fibers outside Windows: a context switch in assembly (AArch64 for now, the Android / Termux target).
// Only the callee-saved registers are switched (x19-x30, d8-d15, sp): the switch is an ordinary function call
// for the compiler, so everything else is already saved by the caller.
#include <cstddef>
#include <cstdint>

#if defined(__aarch64__) && !defined(_WIN32) && !defined(__APPLE__)
#define TTT_FIBER_ASM 1
#include <sys/mman.h>
#include <unistd.h>

extern "C" void ttt_fiber_switch(void** save_sp, void* load_sp);
extern "C" void ttt_fiber_start();

// frame (176 bytes, 16 aligned): x19..x30 at 0..95, d8..d15 at 96..159, 16 spare
asm(R"(
    .text
    .global ttt_fiber_switch
    .type ttt_fiber_switch, %function
    .p2align 4
ttt_fiber_switch:
    sub sp, sp, #176
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    mov x2, sp
    str x2, [x0]
    mov sp, x1
    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x23, x24, [sp, #32]
    ldp x25, x26, [sp, #48]
    ldp x27, x28, [sp, #64]
    ldp x29, x30, [sp, #80]
    ldp d8, d9, [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    add sp, sp, #176
    ret
    .size ttt_fiber_switch, .-ttt_fiber_switch

    .global ttt_fiber_start
    .type ttt_fiber_start, %function
    .p2align 4
ttt_fiber_start:
    mov x0, x19
    blr x20
    brk #0
    .size ttt_fiber_start, .-ttt_fiber_start
)");

struct TttFiber {
    void* sp = nullptr;
    void* base = nullptr;
    size_t size = 0;
};

// reserves the stack (committed by the kernel on first touch) with a guard page at the bottom; the first switch
// into the fiber "returns" into ttt_fiber_start, which calls fn(arg); fn must never return
inline TttFiber* ttt_fiber_create(size_t stack_size, void (*fn)(void*), void* arg) {
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    stack_size = (stack_size + page - 1) & ~(page - 1);
    void* base = mmap(nullptr, stack_size + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (base == MAP_FAILED) return nullptr;
    mprotect(base, page, PROT_NONE);
    TttFiber* f = new TttFiber();
    f->base = base;
    f->size = stack_size + page;
    uintptr_t top = ((uintptr_t)base + f->size) & ~(uintptr_t)15;
    uint64_t* fr = (uint64_t*)(top - 176);
    for (int i = 0; i < 22; i++) fr[i] = 0;
    fr[0] = (uint64_t)(uintptr_t)arg;                 // x19
    fr[1] = (uint64_t)(uintptr_t)fn;                  // x20
    fr[11] = (uint64_t)(uintptr_t)&ttt_fiber_start;   // x30: where the first switch returns to
    f->sp = fr;
    return f;
}

inline void ttt_fiber_free(TttFiber* f) {
    if (!f) return;
    munmap(f->base, f->size);
    delete f;
}
#else
#define TTT_FIBER_ASM 0
#endif
