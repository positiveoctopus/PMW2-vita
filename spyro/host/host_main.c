/* Starts a translated XBE on the Linux test build. usage: <program> <game folder with default.xbe>
 * The guest's DbgPrint goes to stdout, everything else the runtime says to stderr. No window and no sound yet. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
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
void recomp_unimpl(const char *text, uint32_t va) { fprintf(stderr, "[UNIMPL] %s at 0x%08X\n", text, va); abort(); }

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
    setenv("RECOMP_POKE", "0xFE85A018:0xCCCCCC", 0);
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
    xbe_entry_point();
    fprintf(stderr, "the entry point returned\n");
    return 0;
}
