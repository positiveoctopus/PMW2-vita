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
#elif defined(GAME_STACK_SAMPLES)
/* Where the game's thread spends its time, at no cost to the game: 100 times a second another thread, on the core of the
 * sound, notes the return addresses on the game's x86 stack (the translated code pushes them like the original).
 * <data>/samples.bin: for each sample, a word (count | picture << 8), then the addresses, innermost first.
 * tools/pmw2/samples.py turns it into the format of prof_tree.py. */
#include <stdio.h>
#include <string.h>
#include <psp2/kernel/threadmgr.h>
#include "cpu_placement.h"
enum { SAMPLE_US = 10000, DEEPEST = 24, WORDS = 2048, KEEP = 16384, FILE_LIMIT = 16 << 20 };
static SceUID s_thread = -1, s_game;
static char *s_cpu;
static const uint8_t *s_base;                          /* this thread does not have the registers the game's macros use */
static uint32_t s_code_end, s_on, s_keep[KEEP], s_kept, s_written;
extern volatile uint32_t g_host_frames;

static int is_return(uint32_t v) {                    /* does a call end just before this address? */
    if (v < GUEST_IMAGE_BASE + 0x1008u || v >= s_code_end) return 0;
    const uint8_t *p = s_base + v;
    if (p[-5] == 0xE8) return 1;
    for (int n = 2; n <= 7; n++) if (p[-n] == 0xFF && ((p[1 - n] >> 3) & 7u) == 2u) return 1;
    return 0;
}
static void keep_samples(void) {
    char path[256];
    host_os_data_path("samples.bin", path, sizeof path);
    FILE *f = s_kept && s_written < FILE_LIMIT ? fopen(path, s_written ? "ab" : "wb") : NULL;
    if (f) { fwrite(s_keep, 4, s_kept, f); fclose(f); s_written += s_kept * 4u; }
    s_kept = 0;
}
static int sample_stacks(SceSize n, void *arg) {
    (void)n; (void)arg;
    SceKernelThreadInfo info = { .size = sizeof info };
    while (__atomic_load_n(&s_on, __ATOMIC_ACQUIRE)) {
        sceKernelDelayThread(SAMPLE_US);
        if (sceKernelGetThreadInfo(s_game, &info) < 0) break;
        static uint32_t ticks, waits;
        ticks++;
        if (ticks == 500u) host_log("  stack samples: %u of 500 waiting (status %X), x86 stack %08X, %u words", waits, info.status, *(volatile uint32_t *)(s_cpu + 12), s_kept);
        if (!(info.status & SCE_THREAD_RUNNING)) waits++;
        if (!(info.status & SCE_THREAD_RUNNING) || s_written >= FILE_LIMIT) continue;
        uint32_t esp = *(volatile uint32_t *)(s_cpu + 12), at = s_kept++, found = 0;      /* g_esp */
        if (esp < GUEST_STACK_LO || esp >= GUEST_STACK_HI || (esp & 3u)) { s_kept = at; continue; }
        const volatile uint32_t *w = (const volatile uint32_t *)(s_base + esp);
        uint32_t room = (GUEST_STACK_HI - esp) / 4u;
        for (uint32_t i = 0; i < WORDS && i < room && found < DEEPEST; i++) {
            uint32_t v = w[i];
            if (is_return(v)) { s_keep[s_kept++] = v; found++; }
        }
        s_keep[at] = found | g_host_frames << 8;
        if (s_kept > KEEP - DEEPEST - 1) keep_samples();
    }
    keep_samples();
    return 0;
}
void host_profile_start(void *game_cpu) {
    s_base = (const uint8_t *)G2H(0);
    s_code_end = GUEST_HEAP_LO;                       /* the bytes before the address decide */
    s_cpu = game_cpu;
    s_game = sceKernelGetThreadId();
    s_thread = sceKernelCreateThread("stack_samples", sample_stacks, 100, 16 << 10, 0, SCE_KERNEL_CPU_MASK_USER_ALL, NULL);
    if (s_thread < 0) return;
    if (pmw2_cpu_has_core3()) sceKernelChangeThreadCpuAffinityMask(s_thread, PMW2_CORE_SYS3);
    __atomic_store_n(&s_on, 1, __ATOMIC_RELEASE);
    sceKernelStartThread(s_thread, 0, NULL);
    host_log("  stack samples: samples.bin, one every %u ms", SAMPLE_US / 1000u);
}
void host_profile_stop(void) {
    if (s_thread < 0) return;
    __atomic_store_n(&s_on, 0, __ATOMIC_RELEASE);
    sceKernelWaitThreadEnd(s_thread, NULL, NULL);
    sceKernelDeleteThread(s_thread);
    s_thread = -1;
}
#else
void host_profile_start(void *game_cpu) { (void)game_cpu; }
void host_profile_stop(void) {}
#endif
