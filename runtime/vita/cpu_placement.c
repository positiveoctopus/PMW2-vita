#include "cpu_placement.h"
#include "host.h"
#include "host_os.h"

#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <string.h>

typedef struct {
    SceUID tid;
    char name[24];
    int role;
    uint32_t desired_mask;
    uint32_t applied_mask;
    uint64_t last_run_us;
} CpuThreadEntry;

#define MAX_TRACKED_THREADS 16
static CpuThreadEntry s_threads[MAX_TRACKED_THREADS];
static int s_thread_count = 0;
static int s_has_core3 = 0;
/* Safe default (0): keep game_main, render_gl, log_writer and guest/helper
 * threads unpinned across Cores 0-2 (0x70000) so Vita's scheduler balances
 * them without starving the Ogg music streamer, vitaGL workers, or log_writer,
 * while still placing audio_mix on Core 3 (0x80000) when CapUnlocker is active.
 * Strict single-core pinning (Core 0/1/2) is opt-in via ux0:data/pmw2/pin_threads. */
static int s_strict_pin = 0;
static int s_inited = 0;

static int probe_core3_worker(SceSize args, void *argp) {
    (void)args;
    int *ok = *(int **)argp;
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof info);
    info.size = sizeof info;
    if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &info) >= 0) {
        if ((info.currentCpuAffinityMask & PMW2_CORE_SYS3) != 0 || info.lastExecutedCpuId == 3) {
            *ok = 1;
        }
    }
    return 0;
}

static int probe_core3(void) {
    int ok = 0;
    int *arg = &ok;
    SceUID th = sceKernelCreateThread("pmw2_c3_probe", probe_core3_worker, 0x10000100,
                                      16u << 10, 0, PMW2_CORE_SYS3, NULL);
    if (th < 0) return 0;
    if (sceKernelStartThread(th, sizeof arg, &arg) >= 0) {
        int status = 0;
        sceKernelWaitThreadEnd(th, &status, NULL);
    }
    sceKernelDeleteThread(th);
    return ok;
}

static int flag_file_exists(const char *name) {
    char path[256];
    SceIoStat st;
    host_os_data_path(name, path, sizeof path);
    return sceIoGetstat(path, &st) >= 0;
}

void pmw2_cpu_init(void) {
    if (s_inited) return;
    s_inited = 1;
    if (flag_file_exists("no_pin_threads")) {
        s_strict_pin = 0;
    } else if (flag_file_exists("pin_threads")) {
        s_strict_pin = 1;
    } else {
        s_strict_pin = 0;
    }
    s_has_core3 = probe_core3();
    host_log("[CPU-placement] core3(CapUnlocker)=%s, mode=%s",
             s_has_core3 ? "available(0x80000)" : "unavailable(3-core)",
             s_strict_pin ? "strict-pin(pin_threads)" : "safe-4core(0x70000+audio-core3)");
}

int pmw2_cpu_has_core3(void) {
    return s_has_core3;
}

void pmw2_cpu_register_current(const char *name, int role, uint32_t desired_mask) {
    if (!s_inited) pmw2_cpu_init();
    SceUID tid = sceKernelGetThreadId();
    uint32_t mask = PMW2_CORE_ANY;
    if (role == PMW2_ROLE_AUDIO) {
        mask = s_has_core3 ? PMW2_CORE_SYS3 : (s_strict_pin ? PMW2_CORE_USER2 : PMW2_CORE_ANY);
    } else if (s_strict_pin && desired_mask != 0) {
        mask = desired_mask;
    } else {
        mask = PMW2_CORE_ANY;
    }
    uint32_t applied = 0;
    int rc = sceKernelChangeThreadCpuAffinityMask(tid, (int)mask);
    if (rc < 0 && mask != PMW2_CORE_ANY) {
        host_log("[CPU-placement] affinity 0x%X failed for %s (rc=0x%08X), falling back to 0x70000",
                 (unsigned)mask, name ? name : "thread", (unsigned)rc);
        sceKernelChangeThreadCpuAffinityMask(tid, (int)PMW2_CORE_ANY);
    }
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof info);
    info.size = sizeof info;
    if (sceKernelGetThreadInfo(tid, &info) >= 0) {
        applied = (uint32_t)info.currentCpuAffinityMask;
    } else {
        applied = mask;
    }

    int idx = __atomic_fetch_add(&s_thread_count, 1, __ATOMIC_ACQ_REL);
    if (idx < MAX_TRACKED_THREADS) {
        CpuThreadEntry *e = &s_threads[idx];
        e->tid = tid;
        strncpy(e->name, name ? name : "thread", sizeof(e->name) - 1);
        e->name[sizeof(e->name) - 1] = '\0';
        e->role = role;
        e->desired_mask = mask;
        e->applied_mask = applied;
        e->last_run_us = 0;
    }
    host_log("[CPU-placement] thread '%s' tid=0x%X desired=0x%X applied=0x%X",
             name ? name : "thread", (unsigned)tid, (unsigned)mask, (unsigned)applied);
}

void pmw2_cpu_uninherit_worker(void) {
    if (!s_inited) pmw2_cpu_init();
    /* Always ensure newly spawned guest/helper pthreads can run freely across
     * Cores 0-2 (or Core 2 only if strict-pin opt-in is enabled). */
    uint32_t mask = s_strict_pin ? PMW2_CORE_USER2 : PMW2_CORE_ANY;
    sceKernelChangeThreadCpuAffinityMask(0, (int)mask);
}

void pmw2_cpu_pin_log_thread(void) {
    /* Never restrict log_writer to a single core: keep it on 0x70000 and bump
     * priority slightly above default pthread priority (159) so journal.txt
     * flushes reliably even when game/worker threads are at 100% CPU. */
    sceKernelChangeThreadCpuAffinityMask(0, (int)PMW2_CORE_ANY);
    sceKernelChangeThreadPriority(0, 158);
}

void pmw2_cpu_report(void) {
    int count = __atomic_load_n(&s_thread_count, __ATOMIC_ACQUIRE);
    if (count > MAX_TRACKED_THREADS) count = MAX_TRACKED_THREADS;
    for (int i = 0; i < count; i++) {
        CpuThreadEntry *e = &s_threads[i];
        SceKernelThreadInfo info;
        memset(&info, 0, sizeof info);
        info.size = sizeof info;
        if (sceKernelGetThreadInfo(e->tid, &info) >= 0) {
            uint64_t cur = (uint64_t)info.runClocks;
            uint64_t delta_ms = (cur >= e->last_run_us) ? (cur - e->last_run_us) / 1000u : 0;
            e->last_run_us = cur;
            host_log("[CPU-census] %-12s core=%d mask=0x%X prio=%d delta=%llu ms",
                     e->name, (int)info.lastExecutedCpuId,
                     (unsigned)info.currentCpuAffinityMask, (int)info.currentPriority,
                     (unsigned long long)delta_ms);
        }
    }
}
