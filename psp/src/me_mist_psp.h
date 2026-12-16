#ifndef ME_MIST_PSP_H
#define ME_MIST_PSP_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Safe Media Engine (MIST) wrapper for Geometry Dash PSP.
 * Uses psp-media-engine-mist (MIT License, Copyright (c) 2026 mcidclan).
 *
 * Rules enforced:
 *  - Initialized at boot BEFORE sceUtilityLoadAvModule(PSP_AV_MODULE_AVCODEC).
 *  - Automatic SC (main CPU) fallback on PPSSPP or if MIST init/selftest fails.
 *  - Mutual exclusion semaphore shared with sceAudiocodecDecode (mp3_me_psp.c).
 *  - 64-byte aligned job struct + cache writeback/invalidate + uncached handoff.
 *  - ME tasks use only standard C and MIPS FPU (no VFPU, no sce* syscalls).
 */

typedef void (*PspMeTaskFn)(void *arg);

typedef struct __attribute__((aligned(64))) {
    PspMeTaskFn fn;
    void *arg;
    volatile int done;
    int _pad[13]; // pad to 64 bytes
} PspMeJob;

void psp_me_init(void);
bool psp_me_available(void);

// Lock/unlock ME access (also used by mp3_me_psp.c around sceAudiocodecDecode)
void psp_me_lock(void);
void psp_me_unlock(void);

// Submit a job to run on the ME in parallel with the SC (falls back to SC if ME unavailable).
// Caller must ensure any data pointed to by job->arg is 64-byte aligned and cache-flushed.
void psp_me_submit(PspMeJob *job);
void psp_me_wait(PspMeJob *job);

#endif // ME_MIST_PSP_H
