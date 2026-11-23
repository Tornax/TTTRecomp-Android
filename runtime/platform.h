#pragma once
// Platform layer switches. Windows keeps its native Win32 path; every other system
// (Linux, Termux, Android) goes through SDL2 when built with -DTTT_SDL=1.
#include <cstdint>
#include <cstring>
#include <thread>

#if defined(_WIN32) || (defined(TTT_SDL) && TTT_SDL)
#define TTT_HAS_GL 1
#else
#define TTT_HAS_GL 0
#endif

#ifndef _WIN32
#ifndef __stdcall
#define __stdcall
#endif
#endif

// busy-wait hint inside spin loops
static inline void ttt_cpu_relax() {
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64)
    __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ __volatile__("yield");
#else
    std::this_thread::yield();
#endif
}

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif
#include <cstdio>

// CPU name for the logs (48 chars + NUL)
static inline void ttt_cpu_brand(char* brand) {
    memset(brand, 0, 49);
#if defined(__x86_64__) || defined(__i386__)
    unsigned r[4];
    for (unsigned i = 0; i < 3; i++) { __get_cpuid(0x80000002 + i, &r[0], &r[1], &r[2], &r[3]); memcpy(brand + 16 * i, r, 16); }
#else
    FILE* f = fopen("/proc/cpuinfo", "r");
    char line[256];
    while (f && fgets(line, sizeof(line), f)) {
        const char* keys[] = {"Hardware", "model name", "Processor"};
        for (const char* k : keys) {
            if (!strncmp(line, k, strlen(k))) {
                const char* v = strchr(line, ':');
                if (!v) continue;
                v++; while (*v == ' ' || *v == '\t') v++;
                strncpy(brand, v, 48);
                char* nl = strchr(brand, '\n'); if (nl) *nl = 0;
                fclose(f);
                return;
            }
        }
    }
    if (f) fclose(f);
#if defined(__aarch64__)
    strcpy(brand, "ARM64");
#else
    strcpy(brand, "desconocida");
#endif
#endif
}
