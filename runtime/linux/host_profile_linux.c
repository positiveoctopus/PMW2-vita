/* Sampling profiler of the game thread for the Linux test build.
 *   PMW2_PROF=<first frame>:<last frame>:<output file>
 * The timer counts the CPU time of the game thread alone. Each line of the output is one sample: the host
 * instruction address, then the code addresses found on the guest stack, nearest first.
 * tools/pmw2/prof_report.py turns it into a table. */
#define _GNU_SOURCE
#include "host.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#define DEPTH 24
#define MAX_SAMPLES 200000
typedef struct { uint32_t pc, n, ret[DEPTH]; } Sample;
static Sample *s_samples;
static volatile uint32_t s_n;
static timer_t s_timer;
static unsigned s_first, s_last, s_frame;
static char s_out[512];
static struct timespec s_t0;
extern const char __executable_start[];

static void on_tick(int sig, siginfo_t *si, void *uc_) {
    (void)sig; (void)si;
    if (s_n >= MAX_SAMPLES) return;
    Sample *s = &s_samples[s_n];
    s->pc = (uint32_t)((ucontext_t *)uc_)->uc_mcontext.gregs[REG_EIP];
    uint32_t n = 0, sp = g_esp;
    for (uint32_t i = 0; i < 1024 && n < DEPTH; i++) {
        uint32_t v = *(volatile uint32_t *)XBOX_PTR(sp + i * 4u);
        if (v >= 0x00401000u && v < 0x0063F000u) s->ret[n++] = v;
    }
    s->n = n;
    s_n++;
}

void host_d3d9_present_hook(void) {
    if (!s_frame) {
        const char *e = getenv("PMW2_PROF");
        if (!e || sscanf(e, "%u:%u:%511s", &s_first, &s_last, s_out) != 3) s_last = 0;
    }
    s_frame++;
    if (!s_last) return;
    if (s_frame == s_first) {
        s_samples = calloc(MAX_SAMPLES, sizeof *s_samples);
        struct sigaction sa = {0};
        sa.sa_sigaction = on_tick;
        sa.sa_flags = SA_SIGINFO | SA_RESTART;
        sigaction(SIGPROF, &sa, NULL);
        struct sigevent ev = {0};
        ev.sigev_notify = SIGEV_THREAD_ID;
        ev.sigev_signo = SIGPROF;
        ev._sigev_un._tid = (pid_t)syscall(SYS_gettid);
        struct itimerspec it = {{0, 997000}, {0, 997000}};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &s_t0);
        if (timer_create(CLOCK_THREAD_CPUTIME_ID, &ev, &s_timer)) { perror("timer_create"); s_last = 0; return; }
        timer_settime(s_timer, 0, &it, NULL);
    } else if (s_frame == s_last) {
        struct timespec t;
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
        timer_delete(s_timer);
        FILE *f = fopen(s_out, "w");
        if (!f) return;
        fprintf(f, "# frames %u cpu_ms %.3f\n", s_last - s_first,
                (double)(t.tv_sec - s_t0.tv_sec) * 1e3 + (double)(t.tv_nsec - s_t0.tv_nsec) / 1e6);
        for (uint32_t i = 0; i < s_n; i++) {
            fprintf(f, "%x", s_samples[i].pc - (uint32_t)(uintptr_t)__executable_start);
            for (uint32_t k = 0; k < s_samples[i].n; k++) fprintf(f, " %x", s_samples[i].ret[k]);
            fputc('\n', f);
        }
        fclose(f);
        host_log("profile written to %s", s_out);
        _exit(0);
    }
}
