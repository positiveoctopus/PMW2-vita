/* Differential test of the game's functions: the part common to the two programs (difftest.py).
   MIPS: guest addresses are real ones. ARM: real = guest + BASE (llvm/Guest32.cpp). */
#include <ctype.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef __vita__
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include "difftest_rt.h"

#define LO 0x100000u
#define SIZE 0x440000u
#ifdef __arm__
extern u8 revo_zone[];
#define BASE ((u32)revo_zone - LO)
#else
#define BASE 0u
#endif
#define REAL(a) ((void *)((u32)(a) + BASE))
#define GUEST(p) ((u32)(p)-BASE)
#define NTESTS ((int)(tests_end - tests))

extern char __executable_start[], etext[];

static u32 g_calls = 2166136261u, g_calls_raw = 2166136261u;
static int g_verbose;
static u8 *g_clean;
static u32 g_stack_lo, g_stack_hi;

static jmp_buf g_back;
static int g_in_seq, g_seed, g_turns;
static u32 g_rand = 1, g_heap;

static u32 mix(u32 h, u32 v) { h ^= v; h *= 16777619u; return h ^ h >> 15; }

#ifndef __vita__
/* What cannot be the same in the two programs: addresses of the stack, of code and of the program's own data,
   and the bits of a NaN. */
static u32 normal(u32 v) {
    u32 r = v + BASE;
    if (r >= g_stack_lo && r < g_stack_hi) return 0x57AC0000u;
#ifdef __arm__
    int may = v >= LO && v < LO + 0x130000u;
#else
    int may = v >= (u32)__executable_start && v < (u32)etext;
#endif
    for (int k = 0; may && k < ncode; k++) {
#ifdef __arm__
        if (v == code[k].at) return v;
#else
        if (v == (u32)code[k].fn) return code[k].at;
#endif
    }
    if (r >= (u32)__executable_start && r < (u32)sbrk(0)) return 0xDA7A0000u;
    if (v == 0x7FC00000u || v == 0xFFC00000u || v == 0x7FBFFFFFu || v == 0xFFBFFFFFu) return 0x7FC00000u;
    return v;
}
#else
static u32 normal(u32 v) { return v; }  /* the cases given to the console hold no address of the program */
#endif

void t_call(const char *name, int n, ...) {
    va_list ap;
    va_start(ap, n);
    for (const char *p = name; *p; p++) g_calls = mix(g_calls, *p);
    if (g_verbose) printf("  call %s", name);
    while (n--) {
        u32 v = va_arg(ap, u32);
        g_calls_raw = mix(g_calls_raw, v);
        v = normal(v);
        g_calls = mix(g_calls, v);
        if (g_verbose) printf(" %08x", v);
    }
    if (g_verbose) puts("");
    va_end(ap);
}

/* ---- the end of a test */
static void finish_alone(const char *, u32);
static void finish(const char *status, u32 ret) {
    if (g_in_seq) longjmp(g_back, 1);
    finish_alone(status, ret);
}
#ifndef __vita__
static int g_out;
static const char *g_name;

static void finish_alone(const char *status, u32 ret) {
    u32 h = 2166136261u, raw = h;
    int words = 0;
    u8 *now = REAL(LO);
    for (u32 pg = 0; pg < SIZE; pg += 4096) {
        if (!memcmp(now + pg, g_clean + pg, 4096)) continue;
        for (u32 a = pg; a < pg + 4096; a += 4) {
            u32 v = *(u32 *)(now + a), old = *(u32 *)(g_clean + a);
            if (v == old) continue;
            raw = mix(mix(raw, a), v);
            v = normal(v);
            h = mix(mix(h, a), v);
            words++;
            if (g_verbose && words < 400) printf("  %06x: %08x -> %08x\n", LO + a, old, v);
        }
    }
    char line[256];
    int n = snprintf(line, sizeof line, "%s %d %s %08x %08x %08x %d %08x %08x %08x\n", g_name, g_seed, status, normal(ret), h, g_calls, words, ret, raw, g_calls_raw);
    fflush(stdout);
    if (write(g_out, line, n) != n) _exit(2);
    _exit(0);
}
static void on_signal(int s) { finish(s == SIGALRM ? "timeout" : s == SIGABRT ? "abort" : "fault", 0); }
#else
static void finish_alone(const char *status, u32 ret) { for (;;); }
#endif

int revo_budget = 4096;
void revo_preempt(void) {
    revo_budget = 4096;
    if (++g_turns > 64) finish("loop", 0);
}

void *revo_code(void *p) {
    u32 a = (u32)p;
    int lo = 0, hi = ncode - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (code[m].at == a) return code[m].fn;
        if (code[m].at < a) lo = m + 1; else hi = m - 1;
    }
    finish("fault", 0);
    return 0;
}

/* ---- the PS2's divisions, as the port has them (tools/native/glue_native.py describes the rules) */
float revo_fdiv(float a, float b) {
    if (b == 0.0f) {
        union { float f; u32 u; } x = {a}, y = {b};
        x.u = ((x.u ^ y.u) & 0x80000000u) | 0x7F7FFFFFu;
        return x.f;
    }
    return a / b;
}
#define DIV(T, U, N, MIN)                                                                    \
    T revo_sdiv_##N(T x, T y) { return y == 0 ? (x < 0 ? 1 : -1) : x == MIN && y == -1 ? MIN : x / y; } \
    T revo_srem_##N(T x, T y) { return y == 0 ? x : x == MIN && y == -1 ? 0 : x % y; }       \
    T revo_udiv_##N(T x, T y) { return y == 0 ? (T)-1 : (T)((U)x / (U)y); }                  \
    T revo_urem_##N(T x, T y) { return y == 0 ? x : (T)((U)x % (U)y); }
DIV(int16_t, uint16_t, i16, INT16_MIN)
DIV(int32_t, uint32_t, i32, INT32_MIN)
DIV(int64_t, uint64_t, i64, INT64_MIN)

/* ---- the C library, on guest addresses */
#define S(a) ((char *)REAL(a))
u32 guest_memcpy(u32 d, u32 s, u32 n) { memmove(S(d), S(s), n); return d; }
u32 guest_memmove(u32 d, u32 s, u32 n) { memmove(S(d), S(s), n); return d; }
u32 guest_memset(u32 d, s32 c, u32 n) { memset(S(d), c, n); return d; }
static s32 sign(int x) { return (x > 0) - (x < 0); }
s32 guest_memcmp(u32 a, u32 b, u32 n) { return sign(memcmp(S(a), S(b), n)); }
u32 guest_strlen(u32 a) { return strlen(S(a)); }
u32 guest_strcpy(u32 d, u32 s) { u32 n = strlen(S(s)); memmove(S(d), S(s), n + 1); return d; }
u32 guest_strncpy(u32 d, u32 s, u32 n) { strncpy(S(d), S(s), n); return d; }
u32 guest_strncat(u32 d, u32 s, u32 n) { strncat(S(d), S(s), n); return d; }
s32 guest_strcmp(u32 a, u32 b) { return sign(strcmp(S(a), S(b))); }
s32 guest_strncmp(u32 a, u32 b, u32 n) { return sign(strncmp(S(a), S(b), n)); }
s32 guest_strcasecmp(u32 a, u32 b) { return sign(strcasecmp(S(a), S(b))); }
static u32 found(char *p) { return p ? GUEST(p) : 0; }
u32 guest_index(u32 s, s32 c) { return found(strchr(S(s), c)); }
u32 guest_rindex(u32 s, s32 c) { return found(strrchr(S(s), c)); }
u32 guest_strstr(u32 a, u32 b) { return found(strstr(S(a), S(b))); }
u32 guest_strtok(u32 a, u32 b) { return found(strtok(a ? S(a) : 0, S(b))); }
u32 guest_strlwr(u32 s) { for (char *p = S(s); *p; p++) *p = tolower((u8)*p); return s; }
u32 guest_strupr(u32 s) { for (char *p = S(s); *p; p++) *p = toupper((u8)*p); return s; }
s32 guest_atoi(u32 s) { return atoi(S(s)); }
s32 guest_atol(u32 s) { return atol(S(s)); }
void guest_srand(u32 s) { g_rand = s; }
s32 guest_rand(void) { g_rand = g_rand * 1103515245u + 12345u; return g_rand >> 1 & 0x7FFFFFFF; }
float guest___floatdisf(s32 v) { return (float)v; }
float guest_acosf(float x) { return acosf(x); }
float guest_atanf(float x) { return atanf(x); }
float guest_atan2f(float y, float x) { return atan2f(y, x); }
float guest_cosf(float x) { return cosf(x); }
float guest_sinf(float x) { return sinf(x); }
float guest_tanf(float x) { return tanf(x); }
float guest_powf(float x, float y) { return powf(x, y); }
float guest_sqrtf(float x) { return sqrtf(x); }
float guest_fabsf(float x) { return fabsf(x); }
u32 guest_memalign(u32 a, u32 n) {
    u32 at = g_heap ? g_heap : LO + SIZE - 0x40000;  /* the end of the zone serves as the heap */
    at = (at + a + 15) & ~((a < 16 ? 16 : a) - 1);
    u32 r = at;
    if (n > 0x3F000 || at + n > LO + SIZE) return 0;
    g_heap = at + n;
    return r;
}
u32 guest_malloc(u32 n) { return guest_memalign(16, n); }
u32 guest_qsort(u32 b, u32 n, u32 s, u32 f) { t_call("qsort", 3, b, n, s); return 0; }
u32 guest_realloc(u32 p, u32 n) { u32 r = guest_malloc(n); if (r && p) memmove(S(r), S(p), n); return r; }
s32 guest_sprintf(u32 d, u32 f, ...) { t_call("sprintf", 2, d, f); return 0; }

/* ---- the state a test starts from */
static u32 rnd_at(u32 s) { s ^= s >> 16; s *= 0x7FEB352Du; s ^= s >> 15; s *= 0x846CA68Bu; return s ^ s >> 16; }
u32 t_word(u32 k) {
    static const float some[] = {0.0f, 1.0f, -1.0f, 0.5f, 2.0f, 3.1415927f, 100.0f, 0.001f};
    u32 r = rnd_at(k * 2654435761u + g_seed * 97u + 1), kind = r % 100;
    union { float f; u32 u; } x;
    r = rnd_at(r + 77);
    if (kind < 40) return 0x140000u + (r % 0x300000u & ~15u);
    if (kind < 60) return r % 20;
    if (kind < 70) return 0;
    if (kind < 78) return r;
    x.f = kind < 85 ? some[r % 8] : (float)(s32)(r % 200001 - 100000) / 1000.0f;
    return x.u;
}
float t_float(u32 k) {
    u32 r = rnd_at(k * 40503u + g_seed * 131u + 5);
    return (r & 7) == 0 ? 0.0f : (r & 7) == 1 ? 1.0f : (float)(s32)(r % 200001 - 100000) / 5000.0f;
}
u32 t_int(u32 k) {
    u32 r = rnd_at(k * 30011u + g_seed * 179u + 9);
    return (r & 3) == 0 ? r >> 8 : (r & 3) == 1 ? 0x140000u + (r % 0x300000u & ~15u) : r % 12;
}
u32 t_ptr(u32 k) { return 0x140000u + (rnd_at(k * 60013u + g_seed * 211u + 3) % 0x300000u & ~15u); }

/* ---- all in one process, against known results: for the console, where a test cannot have its own process */
static void restore(void) {
    u8 *now = REAL(LO);
    for (u32 pg = 0; pg < SIZE; pg += 4096)
        if (memcmp(now + pg, g_clean + pg, 4096)) memcpy(now + pg, g_clean + pg, 4096);
}
int t_sequence(void (*say)(const char *), u32 (*microseconds)(void), u32 *spent) {
    int bad = 0;
    char line[160];
    u32 *w = REAL(LO);
    g_clean = malloc(SIZE);
    if (!g_clean) { say("no memory"); return -1; }
    *spent = 0;
    g_seed = -1;
    for (int c = 0; c < ncases; c++) {
        const Case *t = &cases[c];
        if (t->seed != g_seed) {
            g_seed = t->seed;
            for (u32 k = 0; k < SIZE / 4; k++) w[k] = t_word(k);
            memcpy(g_clean, w, SIZE);
        } else {
            restore();
        }
        g_calls = g_calls_raw = 2166136261u;
        g_rand = 1;
        g_heap = 0;
        g_turns = 0;
        revo_budget = 4096;
        u32 ret = 0, raw = 2166136261u;
        const char *how = "different";
        g_in_seq = 1;
        if (setjmp(g_back)) {
            how = "stopped";
        } else {
            u32 t0 = microseconds();
            ret = tests[t->test].run();
            *spent += microseconds() - t0;
            how = 0;
        }
        g_in_seq = 0;
        for (u32 pg = 0; pg < SIZE / 4; pg += 1024) {
            const u32 *old = (u32 *)g_clean;
            if (memcmp(w + pg, old + pg, 4096))
                for (u32 k = pg; k < pg + 1024; k++)
                    if (w[k] != old[k]) raw = mix(mix(raw, k * 4), w[k]);
        }
        if (!how && (ret != t->ret || raw != t->mem || g_calls_raw != t->calls)) how = "different";
        if (how) {
            bad++;
            snprintf(line, sizeof line, "%s %d %s", tests[t->test].name, t->seed, how);
            say(line);
        }
    }
    return bad;
}

#ifndef __vita__
static void say(const char *l) { puts(l); }
static u32 no_time(void) { return 0; }

static void one(int k) {
    static u8 alt[65536] __attribute__((aligned(16)));
    stack_t st = {.ss_sp = alt, .ss_size = sizeof alt};
    struct sigaction sa = {.sa_handler = on_signal, .sa_flags = SA_ONSTACK};
    int s[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGALRM, SIGABRT};
    sigaltstack(&st, 0);
    for (unsigned i = 0; i < sizeof s / sizeof *s; i++) sigaction(s[i], &sa, 0);
    g_name = tests[k].name;
    g_stack_hi = ((u32)&st | 0xFFFF) + 0x10001;
    g_stack_lo = g_stack_hi - 0x800000;
    alarm(4);
    finish("ok", tests[k].run());
}

int main(int argc, char **argv) {
    /* difftest <first seed> <seeds> <part> <parts> | difftest -v <name> <seed> */
    g_out = 1;
#ifndef __arm__
    if (mmap((void *)LO, SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 3;
#else
    if (mmap(revo_zone, SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 3;
#endif
    if (!strcmp(argv[1], "-s")) {
        u32 spent;
        int bad = t_sequence(say, no_time, &spent);
        printf("%d of %d\n", ncases - bad, ncases);
        return bad != 0;
    }
    g_clean = malloc(SIZE);
    int verbose = !strcmp(argv[1], "-v");
    int from = atoi(argv[verbose ? 3 : 1]), n = verbose ? 1 : atoi(argv[2]);
    for (g_seed = from; g_seed < from + n; g_seed++) {
        u32 *w = REAL(LO);
        for (u32 k = 0; k < SIZE / 4; k++) w[k] = t_word(k);
        memcpy(g_clean, w, SIZE);
        for (int k = 0; k < NTESTS; k++) {
            if (verbose ? strcmp(tests[k].name, argv[2]) : k % atoi(argv[4]) != atoi(argv[3])) continue;
            g_verbose = verbose;
            pid_t p = fork();
            if (!p) one(k);
            int st;
            waitpid(p, &st, 0);
            if (st) { printf("%s %d died 0 0 0 0 0 0 0\n", tests[k].name, g_seed); fflush(stdout); }
        }
    }
    return 0;
}
#endif
