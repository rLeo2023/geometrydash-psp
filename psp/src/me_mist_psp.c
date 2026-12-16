/*
 * Safe Media Engine (MIST) wrapper for Geometry Dash PSP.
 * Built on psp-media-engine-mist & psp-media-engine-custom-core
 * (MIT License, Copyright (c) 2026 mcidclan / m-c/d, m-cid).
 */

#include <pspkernel.h>
#include <psputils.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include <me-mist/me-mist-easy.h>

#include "me_mist_psp.h"
#include "psp_port.h"

#define UNCACHED_PTR(p) ((void *)(0x40000000u | (uintptr_t)(p)))

static bool me_ready = false;
static SceUID me_sema = -1;
static bool me_job_inflight = false;

static MistTrigger me_trigger __attribute__((aligned(64))) = {
    .index = MIST_SYSCALL_INDEX_13,
    .param = NULL
};

// Flush & invalidate the ME's 16 KB L1 D-cache (256 lines x 64 bytes).
static inline void me_dcache_wbinv_all(void) {
    for (u32 i = 0; i < 16384; i += 64) {
        __asm__ volatile (
            "cache 0x14, 0(%0)\n"
            "cache 0x14, 0(%0)\n"
            : : "r"(i)
        );
    }
    __asm__ volatile ("sync\n" ::: "memory");
}

// Runs on the Media Engine (ME). No VFPU, no sce* calls!
MIST_TASK(psp_me_dispatch_task, index, param, {
    (void)index;
    me_dcache_wbinv_all();
    PspMeJob *job = (PspMeJob *)UNCACHED_PTR(param);
    if (job && job->fn) {
        job->fn(job->arg);
    }
    me_dcache_wbinv_all();
    if (job) {
        job->done = 1;
    }
})

// ---- Boot self-test (FPU + uncached handoff) -------------------------------

typedef struct __attribute__((aligned(64))) {
    float a;
    float b;
    float out;
    int magic_in;
    int magic_out;
    int _pad[11];
} MeSelfTestData;

static MeSelfTestData selftest_data __attribute__((aligned(64)));
static PspMeJob selftest_job __attribute__((aligned(64)));

static void me_selftest_fn(void *arg) {
    MeSelfTestData *d = (MeSelfTestData *)UNCACHED_PTR(arg);
    d->out = d->a * d->b + 1.0f;
    d->magic_out = d->magic_in ^ 0x5A5A;
}

void psp_me_lock(void) {
    if (me_sema >= 0) {
        sceKernelWaitSema(me_sema, 1, NULL);
    }
}

void psp_me_unlock(void) {
    if (me_sema >= 0) {
        sceKernelSignalSema(me_sema, 1);
    }
}

bool psp_me_available(void) {
    return me_ready;
}

void psp_me_init(void) {
    if (me_sema < 0) {
        me_sema = sceKernelCreateSema("gdpsp_me", 0, 1, 1, NULL);
    }

    int err = meEasyMistRegisterTrigger(&me_trigger, (u32)psp_me_dispatch_task);
    if (err < 0) {
        me_ready = false;
        psp_log("me: MIST unavailable (err=%d, PPSSPP or unsupported) - using SC fallback\n", err);
        return;
    }

    me_ready = true;

    // Run 1-time FPU & cache-coherence self-test on real hardware
    selftest_data.a = 3.5f;
    selftest_data.b = 4.25f;
    selftest_data.out = 0.0f;
    selftest_data.magic_in = 0x1337;
    selftest_data.magic_out = 0;
    sceKernelDcacheWritebackInvalidateRange(&selftest_data, sizeof(selftest_data));

    selftest_job.fn = me_selftest_fn;
    selftest_job.arg = &selftest_data;
    selftest_job.done = 0;

    u64 t0 = sceKernelGetSystemTimeWide();
    psp_me_submit(&selftest_job);
    psp_me_wait(&selftest_job);
    u64 dt = sceKernelGetSystemTimeWide() - t0;

    sceKernelDcacheWritebackInvalidateRange(&selftest_data, sizeof(selftest_data));

    MeSelfTestData *u = (MeSelfTestData *)UNCACHED_PTR(&selftest_data);
    float expected = 15.875f;
    int expected_magic = 0x1337 ^ 0x5A5A;
    if (selftest_job.done == 1 &&
        u->magic_out == expected_magic &&
        fabsf(u->out - expected) < 0.001f) {
        psp_log("me: MIST selftest OK (%u us, fpu=%.3f)\n", (unsigned)dt, u->out);
    } else {
        me_ready = false;
        psp_log("me: MIST selftest FAILED (done=%d, magic=%x, fpu=%.3f) - disabled\n",
                selftest_job.done, u->magic_out, u->out);
    }
}

void psp_me_submit(PspMeJob *job) {
    if (!job || !job->fn) return;

    if (!me_ready) {
        job->fn(job->arg);
        job->done = 1;
        return;
    }

    psp_me_lock();
    job->done = 0;
    sceKernelDcacheWritebackInvalidateRange(job, sizeof(*job));

    me_trigger.param = job;
    sceKernelDcacheWritebackInvalidateRange(&me_trigger, sizeof(me_trigger));

    me_job_inflight = true;
    meEasyMistTrigger(&me_trigger);
}

void psp_me_wait(PspMeJob *job) {
    if (!me_ready || !me_job_inflight) return;

    // Spin briefly on uncached job->done so we don't hit meMistWait()'s
    // 1 ms sceKernelDelayThread(1000) sleep. 50 ms watchdog prevents hard-lock.
    if (job) {
        volatile PspMeJob *ujob = (volatile PspMeJob *)UNCACHED_PTR(job);
        u64 t0 = sceKernelGetSystemTimeWide();
        while (!ujob->done) {
            // Brief CPU-only backoff so we don't hammer the shared SDRAM bus
            // with uncached reads while the ME is working.
            for (volatile int d = 0; d < 64; d++) {}
            if (sceKernelGetSystemTimeWide() - t0 > 50000ULL) {
                me_ready = false;
                psp_log("me: watchdog timeout (>50ms) - disabling ME\n");
                break;
            }
        }
    }

    meEasyMistWait();
    me_job_inflight = false;
    if (job) {
        sceKernelDcacheWritebackInvalidateRange(job, sizeof(*job));
    }
    psp_me_unlock();
}
