#define _GNU_SOURCE
/* Starts a translated XBE on the Linux test build. usage: <program> <game folder with default.xbe>
 * The guest's DbgPrint goes to stdout, everything else the runtime says to stderr. No window and no sound yet. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <dlfcn.h>
#include <time.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <execinfo.h>
#include <sys/mman.h>
#include "recomp_types.h"
#include "kernel/kernel.h"
#include "kernel/xbox_memory_layout.h"
#include "usb/ohci.h"
#undef eax
#undef ecx
#undef edx
#undef esp
#undef ebx
#undef esi
#undef edi

typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *g_apu_state;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern void xbox_path_init(const char *game_dir, const char *save_dir);
extern void xbe_entry_point(void);
extern int recomp_dispatch_init(void);

/* DbgPrint(format, ...): the kernel layer logs only the format */
static void guest_dbgprint(void)
{
    uint32_t arg = g_esp + 8, f = MEM32(g_esp + 4);
    char c;
    while ((c = (char)MEM8(f++))) {
        char spec[16] = "%";
        size_t n = 1;
        if (c != '%') { putchar(c); continue; }
        while ((c = (char)MEM8(f++)) && strchr("0123456789.-+ #l", c) && n < 12)
            if (c != 'l') spec[n++] = c;
        if (!c) break;
        if (c == '%') { putchar('%'); continue; }
        spec[n] = c;
        if (c == 's') printf(spec, (const char *)XBOX_PTR(MEM32(arg)));
        else if (strchr("diuxXc", c)) printf(spec, MEM32(arg));
        else printf("<%c?>", c);
        arg += 4;
    }
    fflush(stdout);
    g_eax = 0;
    g_esp += 4;
}

static uint32_t s_dbgprint_va;
recomp_func_t recomp_lookup_manual(uint32_t va) { return s_dbgprint_va && va == s_dbgprint_va ? guest_dbgprint : 0; }
void recomp_icall_fail_log(uint32_t va) { fprintf(stderr, "[ICALL] no function at 0x%08X\n", va); }
void recomp_icall_not_code_log(uint32_t va) { static int n; if (n++ < 50) fprintf(stderr, "[ICALL] 0x%08X is not code\n", va); }
void recomp_unimpl(const char *text, uint32_t va)
{
    /* cache flush before a GPU kick; interrupts off and on around one register: the runtime delivers them between calls */
    if (!strcmp(text, "wbinvd") || !strcmp(text, "cli") || !strcmp(text, "sti")) return;
    fprintf(stderr, "[UNIMPL] %s at 0x%08X\n", text, va);
    abort();
}

static void on_fault(int sig, siginfo_t *si, void *ctx)
{
    (void)ctx;
    fprintf(stderr, "[FAULT] signal %d at %p, guest 0x%08X; eax %08X ecx %08X edx %08X ebx %08X esi %08X edi %08X esp %08X\n",
            sig, si->si_addr, (uint32_t)((uintptr_t)si->si_addr - (uintptr_t)g_xbox_mem_offset),
            g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp);
    {   /* a device address here: add the innermost sub_XXXXXXXX to MMIO_FUNCTIONS */
        void *pc[40];
        backtrace_symbols_fd(pc, backtrace(pc, 40), 2);
    }
    _exit(3);
}

/* The kernel layer writes the address of each import into the title's table; the ordinals are only in the file. */
static uint32_t find_import(const uint8_t *xbe, uint32_t ordinal)
{
    uint32_t base = *(const uint32_t *)(xbe + 0x104), table = *(const uint32_t *)(xbe + 0x158) ^ 0x5B6D40B6u;
    uint32_t n = *(const uint32_t *)(xbe + 0x11C), i, k;
    const uint8_t *s = xbe + *(const uint32_t *)(xbe + 0x120) - base;
    for (i = 0; i < n; i++, s += 56) {
        uint32_t va = *(const uint32_t *)(s + 4), raw = *(const uint32_t *)(s + 12), size = *(const uint32_t *)(s + 16);
        if (table < va || table - va >= size) continue;
        for (k = 0; table - va + k * 4 + 4 <= size; k++) {
            uint32_t w = *(const uint32_t *)(xbe + raw + table - va + k * 4);
            if (!w) break;
            if (w == (ordinal | 0x80000000u)) return table + k * 4;
        }
    }
    return 0;
}

/* D3D reads the GPU's progress at *(device + 0x30): tell the command executor where that is once the device exists.
 * Device pointers: spyro-aht-pc's edition.h (Europe, USA). */
extern void nv2a_pb_set_semaphore_target(uint32_t guest_va);
static void *find_semaphore(void *device_ptr)
{
    for (;; usleep(500)) {
        uint32_t dev = *(volatile uint32_t *)XBOX_PTR((uint32_t)(uintptr_t)device_ptr), sem;
        if (dev < 0x10000u) continue;
        sem = *(volatile uint32_t *)XBOX_PTR(dev + 0x30u);
        if (sem < 0x80000000u || sem >= 0x84000000u || (sem & 3u)) continue;
        nv2a_pb_set_semaphore_target(sem);
        fprintf(stderr, "[host] D3D progress word at 0x%08X\n", sem);
        return NULL;
    }
}

/* SPYRO_PROF=<samples>: where the game thread's CPU time goes, one line every that many samples (one per ms of CPU,
 * or per kernel tick); the wall clock would count the software rasteriser. */
extern unsigned nv2a_pb_flip_count(void);
static void *s_sample[1 << 16];
static volatile unsigned s_samples, s_cpu_ms;

static void on_sample(int sig, siginfo_t *si, void *uc)
{
#ifdef __i386__
    void *pc = (void *)((ucontext_t *)uc)->uc_mcontext.gregs[REG_EIP];
#else
    void *pc = (void *)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RIP];
#endif
    (void)sig;
    s_cpu_ms += 1 + (unsigned)si->si_overrun;   /* the kernel's tick may be slower than the timer */
    s_sample[s_samples++ & 0xFFFF] = pc;
}

static void *prof_report(void *every)
{
    static struct { const char *name; unsigned n; } f[8192];
    unsigned done = 0, flips = 0, ms = 0, ms_now, step = (unsigned)(uintptr_t)every;
    if (step > 60000) step = 60000;
    for (;; usleep(50000)) {
        unsigned nf = 0, i, j, now;
        if (s_samples - done < step) continue;
        for (i = 0; i < step; i++) {
            Dl_info d;
            const char *name = dladdr(s_sample[(done + i) & 0xFFFF], &d) && d.dli_sname ? d.dli_sname : "?";
            for (j = 0; j < nf && strcmp(f[j].name, name); j++) ;
            if (j == nf) { if (nf == 8192) continue; f[nf].name = name; f[nf++].n = 0; }
            f[j].n++;
        }
        done += step;
        now = nv2a_pb_flip_count();
        ms_now = s_cpu_ms;
        fprintf(stderr, "[PROF] %u ms of CPU in %u samples, frames %u-%u:", ms_now - ms, step, flips, now);
        flips = now; ms = ms_now;
        for (i = 0; i < 60; i++) {
            unsigned best = 0;
            for (j = 1; j < nf; j++) if (f[j].n > f[best].n) best = j;
            if (!nf || !f[best].n) break;
            fprintf(stderr, " %s=%u", f[best].name, f[best].n);
            f[best].n = 0;
        }
        fprintf(stderr, "\n");
    }
    return NULL;
}

static void prof_start(void)
{
    const char *e = getenv("SPYRO_PROF");
    struct sigaction sa = { 0 };
    struct sigevent ev = { 0 };
    struct itimerspec it = { { 0, 1000000 }, { 0, 1000000 } };
    timer_t timer;
    pthread_t t;
    if (!e || atoi(e) < 1) return;
    sa.sa_sigaction = on_sample; sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);
    ev.sigev_notify = SIGEV_THREAD_ID; ev.sigev_signo = SIGPROF;
#ifndef sigev_notify_thread_id
#define sigev_notify_thread_id _sigev_un._tid
#endif
    ev.sigev_notify_thread_id = (pid_t)syscall(SYS_gettid);
    if (timer_create(CLOCK_THREAD_CPUTIME_ID, &ev, &timer) || timer_settime(timer, 0, &it, NULL)) { perror("SPYRO_PROF"); return; }
    pthread_create(&t, NULL, prof_report, (void *)(uintptr_t)atoi(e));
}

int main(int argc, char **argv)
{
    char path[4096];
    struct sigaction sa = { 0 };
    uint32_t slot;
    long size;
    uint8_t *xbe;
    FILE *f;

    if (argc != 2) { fprintf(stderr, "usage: %s <game folder>\n", argv[0]); return 1; }
    snprintf(path, sizeof path, "%s/default.xbe", argv[1]);
    if (!(f = fopen(path, "rb"))) { perror(path); return 1; }
    fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
    xbe = calloc(1, (size_t)size + 4096);
    if (!xbe || size < 0x1000 || fread(xbe, 1, (size_t)size, f) != (size_t)size || memcmp(xbe, "XBEH", 4)) return 1;
    fclose(f);

    /* what the PC port sets for the game (spyro-aht-pc/src/main.c) */
    setenv("RECOMP_AC97_READY", "1", 0); setenv("RECOMP_PB_EXEC", "1", 0); setenv("RECOMP_USB", "1", 0);
    setenv("RECOMP_VBLANK_WALLCLOCK", "1", 0); setenv("RECOMP_VBLANK", "paced", 0); setenv("RECOMP_HEAP_RECLAIM", "1", 0);
    setenv("RECOMP_TITLE_KEVENTS", "1", 0);  /* its D3D builds its own events */
    setenv("RECOMP_HEAP_MB", "2", 0);      /* Spyro asks for 45 of the 64 MB as contiguous memory, one block of 37 */
    setenv("RECOMP_POKE", "0xFE85A018:0xCCCCCC", 0);
    setenv("RECOMP_LANGUAGE", "6", 0);     /* Italian */
    sa.sa_sigaction = on_fault; sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL);

#ifndef XBOX_COMPACT_WINDOW
    g_xbox_heap_phys_alias = 1;            /* the heap and the contiguous window are separate storage there */
#endif
    if (!xbox_MemoryLayoutInit(xbe, (size_t)size)) return 2;
    g_xbox_mem_offset = xbox_GetMemoryOffset();
    g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
    xbox_OhciInit();
    xbox_kernel_init();
    xbox_path_init(argv[1], NULL);
    xbox_kernel_bridge_init();
    if ((slot = find_import(xbe, 8))) s_dbgprint_va = MEM32(slot);
    /* An access to these registers that is not a call would read plain memory: make it stop the program instead. */
    mprotect((void *)((uintptr_t)XBOX_FOLD(0xFE800000u) + g_xbox_mem_offset), 0x30000, PROT_NONE);
    mprotect((void *)((uintptr_t)XBOX_FOLD(0xFED00000u) + g_xbox_mem_offset), 0x1000, PROT_NONE);
    mprotect((void *)((uintptr_t)XBOX_FOLD(0xFED08000u) + g_xbox_mem_offset), 0x1000, PROT_NONE);
    g_esp = XBOX_STACK_TOP;
    recomp_dispatch_init();
    {
        uint32_t entry = MEM32(0x10128) ^ 0xA8FC57ABu;
        uint32_t device = entry == 0x0026E189u ? 0x002947A8u : entry == 0x0026D329u ? 0x00293908u : 0;
        pthread_t t;
        if (device) pthread_create(&t, NULL, find_semaphore, (void *)(uintptr_t)device);
    }
    prof_start();
    xbe_entry_point();
    fprintf(stderr, "the entry point returned\n");
    return 0;
}
