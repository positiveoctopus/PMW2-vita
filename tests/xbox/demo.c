/* A tiny Xbox program of our own, to test the Xbox chain without anyone's data (tests/xbox/run.sh).
 * Freestanding: kernel imports by ordinal, device registers by address, no XDK. Each part prints one line; the same
 * parts compiled for the PC (-DNATIVE) give the expected values, except draw and devices, which are checked here. */
#include <stdint.h>
typedef uint32_t u32; typedef uint8_t u8;
#define NI __attribute__((noinline))

#ifdef NATIVE
#include <stdio.h>
#include <string.h>
#define Print printf
#else
#define STD __attribute__((stdcall))
u32 const volatile thunks[10] = { 1 };   /* xbe.py writes the ordinals here, in the order below */
enum { T_DbgPrint, T_MmAlloc, T_MmPhys, T_NtCreateFile, T_NtReadFile, T_NtClose, T_PsCreate, T_KeDelay, T_HalReturn };
#define Print ((void (*)(const char *, ...))thunks[T_DbgPrint])
void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
#endif

static u32 h;
static void mix(u32 v) { for (int i = 0; i < 4; i++) { h = (h ^ (v & 255)) * 16777619u; v >>= 8; } }
static void mixf(float f) { union { float f; u32 u; } x = { f }; mix(x.u); }

static NI int op_add(int a, int b) { return (int)((u32)a + (u32)b); }
static NI int op_mul(int a, int b) { return (int)((u32)a * (u32)b); }
static NI int op_div(int a, int b) { return b ? a / b : 7; }
static NI int op_sar(int a, int b) { return a >> (b & 31); }
static int (*const volatile ops[])(int, int) = { op_add, op_mul, op_div, op_sar };
static NI u32 pick(u32 n) {
    switch (n % 9) {
    case 0: return 0x11; case 1: return n * 3; case 2: return ~n; case 3: return n ^ 0x55AA; case 4: return n << 7;
    case 5: return n >> 3; case 6: return n - 1000; case 7: return n | 0x8000; default: return 1;
    }
}
static NI void t_int(void) {
    u32 s = 12345;
    for (int i = 0; i < 2000; i++) {
        s = s * 1103515245u + 12345u;
        int a = (int)s, b = (int)(s >> 11) - 90000;
        if (a != (int)0x80000000 || b != -1) mix((u32)ops[i & 3](a, b));
        mix(pick(s >> 5));
        uint64_t w = (uint64_t)s * (s ^ 0x9E3779B9u) + ((uint64_t)s << 33);
        mix((u32)(w >> 32)); mix((u32)w);
        int64_t sw = (int64_t)w - 0x123456789LL;
        mix((u32)(sw >> 7)); mix(sw < 0);
        __asm__ volatile("addl %1, %0\n\tadcl $3, %0\n\tsbbl %1, %0\n\troll $5, %0" : "+r"(s) : "r"(b) : "cc");
        mix(s);
    }
    u8 src[64], dst[64];
    for (int i = 0; i < 64; i++) src[i] = (u8)(i * 7);
    { const u8 *a = src; u8 *b = dst; u32 n = 64; __asm__ volatile("cld; rep movsb" : "+S"(a), "+D"(b), "+c"(n) : : "memory"); }
    { u8 *a = dst + 1; const u8 *b = dst; u32 n = 40; __asm__ volatile("cld; rep movsb" : "+S"(b), "+D"(a), "+c"(n) : : "memory"); }
    for (int i = 0; i < 64; i++) mix(dst[i]);
}

typedef float v4 __attribute__((vector_size(16), aligned(16)));
typedef int v4i __attribute__((vector_size(16)));
static NI void t_sse(void) {                 /* the console's CPU has SSE1: a matrix product and scalar code */
    static v4 m[4] = { { 0.8f, 0.6f, 0, 0.01f }, { -0.6f, 0.8f, 0, 0.02f }, { 0, 0, 1, 0.03f }, { 1, 2, 3, 1 } };
    v4 p = { 1, 2, 3, 1 };
    float t = 0.1f;
    for (int i = 0; i < 1000; i++) {
        v4 r = m[0] * __builtin_shuffle(p, (v4i){ 0, 0, 0, 0 }) + m[1] * __builtin_shuffle(p, (v4i){ 1, 1, 1, 1 })
             + m[2] * __builtin_shuffle(p, (v4i){ 2, 2, 2, 2 }) + m[3] * __builtin_shuffle(p, (v4i){ 3, 3, 3, 3 });
        t = t * 0.97f + (i & 7) * 0.125f;
        if (t > 3.0f) t -= 2.75f;
        p = r * (v4){ 0.25f, 0.25f, 0.25f, 0.25f } + (v4){ t, 1, -t, 0.5f };
        mixf(p[0]); mixf(p[1]); mixf(p[2]); mixf(p[3]); mix((u32)(int)(t * 4096.0f));
    }
}
static NI void t_x87(void) {                 /* rounded to 1/1024, coarser than the 80 or 53 bits of x87 */
    for (int i = 1; i < 500; i++) {
        double t = i * 0.37, a = t, b;
        __asm__("fsin" : "+t"(a));
        __asm__("fpatan" : "=t"(b) : "0"(3.0), "u"(t) : "st(1)");
        __asm__("fsqrt" : "+t"(t));
        mix((u32)(int)((a + b * 0.125 + t) * 1024.0 + 4096.0));
    }
}
static u32 work(void) { u32 v = 1; for (int i = 0; i < 100000; i++) v = v * 1664525u + 1013904223u; return v; }

#ifndef NATIVE
static volatile u32 s_done, s_value;
static STD void worker(void *ctx) { s_value = work() + (u32)ctx; s_done = 1; for (;;) { long long d = -10000000; ((STD long (*)(int, int, void *))thunks[T_KeDelay])(0, 0, &d); } }
static void wait_ms(int ms) { long long d = -10000LL * ms; ((STD long (*)(int, int, void *))thunks[T_KeDelay])(0, 0, &d); }
#endif
#ifndef NATIVE
/* as XAPI does it: a system routine that calls the start routine with its context */
static STD void thread_start(void (STD *start)(void *), void *context) { start(context); }
#endif
static NI void t_thread(void) {
#ifdef NATIVE
    mix(work() + 9);
#else
    void *th = 0; u32 id = 0;
    ((STD long (*)(void *, u32, u32, u32, void *, void *, void *, int, int, void *))thunks[T_PsCreate])
        (&th, 0, 16384, 0, &id, worker, (void *)9, 0, 0, thread_start);
    for (int i = 0; i < 500 && !s_done; i++) wait_ms(10);
    mix(s_value);
#endif
}
static NI void t_file(void) {
    u8 buf[128]; u32 n = 0;
#ifdef NATIVE
    FILE *f = fopen("level.txt", "rb");
    if (f) { n = (u32)fread(buf, 1, sizeof buf, f); fclose(f); }
#else
    static const char name[] = "\\??\\D:\\level.txt";
    struct { uint16_t len, max; const char *s; } str = { sizeof name - 1, sizeof name, name };
    struct { void *root, *name; u32 attr; } oa = { 0, &str, 0x40 };
    u32 io[2] = { 0, 0 }; void *f = 0;
    long r = ((STD long (*)(void *, u32, void *, void *, void *, u32, u32, u32, u32))thunks[T_NtCreateFile])
        (&f, 0x80100080u, &oa, io, 0, 0, 1, 1, 0x20 | 0x40);
    if (r >= 0) {
        r = ((STD long (*)(void *, void *, void *, void *, void *, void *, u32, void *))thunks[T_NtReadFile])
            (f, 0, 0, 0, io, buf, sizeof buf, 0);
        if (r >= 0) n = io[1];
        ((STD long (*)(void *))thunks[T_NtClose])(f);
    }
#endif
    mix(n);
    for (u32 i = 0; i < n; i++) mix(buf[i]);
}
static void part(const char *name, void (*f)(void)) { h = 2166136261u; f(); Print("DEMO %s %08x\n", name, h); }

#ifndef NATIVE
#define REG(a) (*(volatile u32 *)(a))
#define REG8(a) (*(volatile u8 *)(a))
static u32 *s_pb; static u32 s_put;
static void m(u32 method, u32 v) { s_pb[s_put++] = 1u << 18 | method; s_pb[s_put++] = v; }
static void mf(u32 method, float f) { union { float f; u32 u; } x = { f }; m(method, x.u); }
static u32 phys(void *p) { return ((STD u32 (*)(void *))thunks[T_MmPhys])(p); }

static NI void t_draw(void) {
    enum { W = 320, H = 240 };
    STD u32 *(*alloc)(u32) = (STD u32 *(*)(u32))thunks[T_MmAlloc];
    u32 *fb = alloc(W * H * 4); float *v = (float *)alloc(4096); u32 *c = (u32 *)v + 512;
    s_pb = alloc(65536);
    static const float tri[6][2] = { { 40, 40 }, { 140, 40 }, { 40, 140 }, { 200, 100 }, { 300, 100 }, { 200, 200 } };
    for (int i = 0; i < 6; i++) { v[i * 3] = tri[i][0]; v[i * 3 + 1] = tri[i][1]; v[i * 3 + 2] = 0; c[i] = i < 3 ? 0xFFFF0000u : 0xFF00FF00u; }
    m(0x0208, 8); m(0x0200, W << 16); m(0x0204, H << 16); m(0x020C, W * 4); m(0x0210, phys(fb));
    m(0x1D98, (W - 1) << 16); m(0x1D9C, (H - 1) << 16); m(0x1D90, 0xFF0000FFu); m(0x1D94, 0xF0);
    for (int i = 0; i < 16; i++) mf(0x0680 + 4 * i, i % 5 == 0);
    m(0x1E94, 0);
    m(0x1720, phys(v)); m(0x1760, 2 | 3 << 4 | 12 << 8);
    m(0x172C, phys(c)); m(0x176C, 0 | 4 << 4 | 4 << 8);
    m(0x17FC, 5); m(0x1810, 5u << 24); m(0x17FC, 0);
    m(0x0100, 0);
    u32 pb = phys(s_pb);
    REG(0xFD800044) = pb; REG(0xFD800040) = pb;                      /* DMA_GET, DMA_PUT: an empty ring first, as D3D */
    wait_ms(100);
    REG(0xFD800040) = pb + s_put * 4;
    for (int i = 0; i < 300 && REG(0xFD800044) != pb + s_put * 4; i++) wait_ms(10);
    for (int i = 0; i < 100 && fb[60 * W + 60] == 0xFF0000FFu; i++) wait_ms(10);
    u32 red = 0, green = 0, blue = 0, other = 0;
    for (int i = 0; i < W * H; i++) switch (fb[i] & 0xFFFFFF) {
        case 0xFF0000: red++; break; case 0x00FF00: green++; break; case 0x0000FF: blue++; break; default: other++; }
    Print("DRAW red %d green %d blue %d other %d alias %d\n", red, green, blue, other,
          ((volatile u32 *)(((u32)fb & 0x03FFFFFF) | 0xF0000000u))[60 * W + 60] == fb[60 * W + 60]);
}
static NI void t_devices(void) {
    REG8(0xFEC0017B) = 2; REG8(0xFEC0010B) = 2;                                            /* AC97: a channel reset ends at once */
    u32 ac97 = (REG8(0xFEC0010B) | REG8(0xFEC0017B)) & 2, usb = REG(0xFED00000) & 0xFF;   /* HcRevision */
    REG(0xFE802000) = 1 << 3;                                        /* the APU sequencer on */
    u32 a = REG(0xFE80200C); wait_ms(100); u32 b = REG(0xFE80200C);  /* the APU's sample counter */
    volatile u8 *base = (volatile u8 *)0xFED00000;                   /* the same register through a pointer */
    __asm__("" : "+r"(base));
    Print("DEVICES ac97 %d usb %02x pointer %02x apu %d\n", ac97, usb, *(volatile u32 *)base & 0xFF, b != a);
}
/* The title's first thread is its main one: XAPI's entry point creates it and returns. */
static STD void main_thread(void *ctx) {
    (void)ctx;
    part("int", t_int); part("sse", t_sse); part("x87", t_x87); part("thread", t_thread); part("file", t_file);
    t_draw(); t_devices();
    Print("DEMO end\n");
    ((STD void (*)(int))thunks[T_HalReturn])(5);
    for (;;) wait_ms(1000);
}
void _start(void) {
    void *th = 0; u32 id = 0;
    ((STD long (*)(void *, u32, u32, u32, void *, void *, void *, int, int, void *))thunks[T_PsCreate])
        (&th, 0, 65536, 0, &id, main_thread, 0, 0, 0, thread_start);
}
#else
int main(void) { part("int", t_int); part("sse", t_sse); part("x87", t_x87); part("thread", t_thread); part("file", t_file); return 0; }
#endif
