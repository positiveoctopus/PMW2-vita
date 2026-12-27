/* Opt-in sampling of the translated PMW2 game thread. The addresses in a
 * report are guest function markers, sampled while that thread is running. */
#include "host.h"
#include "host_os.h"

#ifdef PMW2_PROFILE
#include <stdlib.h>
#include <string.h>
#include <psp2/kernel/threadmgr.h>

#define PROFILE_HASH_BITS 14u
#define PROFILE_SLOTS (1u << PROFILE_HASH_BITS)
#define PROFILE_TOP 30u
#define PROFILE_INTERVAL_US 5000000u

typedef struct {
    uint32_t address;
    uint32_t samples;
} ProfileEntry;

static ProfileEntry s_entries[PROFILE_SLOTS];
static SceUID s_sampler = -1;
static SceUID s_game_thread;
static char *s_game_cpu;
static uint32_t s_sampling;
static uint32_t s_frame;
static uint32_t s_window_start;
static uint32_t s_running_samples;
static uint32_t s_marked_samples;
static uint32_t s_skipped_samples;

const char *host_import_name_for(uint32_t address);

void host_d3d9_present_hook(void) {
    __atomic_add_fetch(&s_frame, 1, __ATOMIC_RELAXED);
}

static void record_sample(uint32_t address) {
    uint32_t slot = (address * 2654435761u) >> (32u - PROFILE_HASH_BITS);
    for (uint32_t n = 0; n < PROFILE_SLOTS; n++, slot = (slot + 1) & (PROFILE_SLOTS - 1)) {
        ProfileEntry *entry = &s_entries[slot];
        if (!entry->samples || entry->address == address) {
            entry->address = address;
            entry->samples++;
            s_marked_samples++;
            return;
        }
    }
}

static int compare_samples(const void *a, const void *b) {
    const ProfileEntry *left = a;
    const ProfileEntry *right = b;
    return (left->samples < right->samples) - (left->samples > right->samples);
}

static void report_samples(uint32_t frame) {
    if (s_running_samples || s_skipped_samples) {
        uint32_t count = 0;
        for (uint32_t i = 0; i < PROFILE_SLOTS; i++) {
            if (s_entries[i].samples) s_entries[count++] = s_entries[i];
        }
        qsort(s_entries, count, sizeof s_entries[0], compare_samples);

        host_log("[CPU profile] frames %u-%u, %u running samples, %u attributed, %u skipped",
                 s_window_start, frame, s_running_samples, s_marked_samples, s_skipped_samples);
        for (uint32_t i = 0; i < count && i < PROFILE_TOP; i++) {
            ProfileEntry entry = s_entries[i];
            const char *name = host_import_name_for(entry.address);
            host_log("[CPU profile] 0x%08X %u samples (%.1f%% of running) %s",
                     entry.address, entry.samples, 100.0 * entry.samples / s_running_samples,
                     name ? name : "");
        }
        memset(s_entries, 0, sizeof s_entries);
        s_running_samples = 0;
        s_marked_samples = 0;
        s_skipped_samples = 0;
    }
    s_window_start = frame;
}

static int sample_game(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    uint32_t random = 12345;
    uint64_t next_report = host_os_perf_counter() + PROFILE_INTERVAL_US;
    SceKernelThreadInfo info = { .size = sizeof info };

    while (__atomic_load_n(&s_sampling, __ATOMIC_ACQUIRE)) {
        random = random * 1664525u + 1013904223u;
        sceKernelDelayThread(2000u + (random >> 20) % 2000u);
        uint32_t frame = __atomic_load_n(&s_frame, __ATOMIC_RELAXED);
        if (!frame) continue;
        if (sceKernelGetThreadInfo(s_game_thread, &info) >= 0 &&
            (info.status & SCE_THREAD_RUNNING)) {
            s_running_samples++;
            uint32_t address = __atomic_load_n(HOST_PROFILE_SLOT(s_game_cpu), __ATOMIC_RELAXED);
            if (address) record_sample(address);
        } else {
            s_skipped_samples++;
        }
        uint64_t now = host_os_perf_counter();
        if (now >= next_report) {
            report_samples(frame);
            next_report = now + PROFILE_INTERVAL_US;
        }
    }
    return 0;
}

void host_profile_start(void *game_cpu) {
    s_game_cpu = game_cpu;
    s_game_thread = sceKernelGetThreadId();
    /* Above the game's threads (159): samples stay evenly spaced when every core is busy. */
    s_sampler = sceKernelCreateThread("pmw2_profile", sample_game, 120, 16 << 10, 0, 0, NULL);
    if (s_sampler >= 0) {
        __atomic_store_n(&s_sampling, 1, __ATOMIC_RELEASE);
        if (sceKernelStartThread(s_sampler, 0, NULL) >= 0) {
            host_log("[CPU profile] enabled; per-function samples in journal.txt every 5 s");
            return;
        }
        __atomic_store_n(&s_sampling, 0, __ATOMIC_RELEASE);
        sceKernelDeleteThread(s_sampler);
        s_sampler = -1;
    }
    host_log("[CPU profile] could not start sampler; no function timings");
}

void host_profile_stop(void) {
    if (s_sampler < 0) return;
    __atomic_store_n(&s_sampling, 0, __ATOMIC_RELEASE);
    sceKernelWaitThreadEnd(s_sampler, NULL, NULL);
    sceKernelDeleteThread(s_sampler);
    s_sampler = -1;
}
#else
void host_profile_start(void *game_cpu) { (void)game_cpu; }
void host_profile_stop(void) {}
#endif
