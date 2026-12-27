/* On-console check of the game's code: runs functions with known results, says how many agree and how long they take.
   Screen: blue while it runs, green = all agree, red = something differs, then START to leave.
   Report: ux0:data/raytest/report.txt. No game data is needed or used. */
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <stdio.h>
#include "../tools/difftest_rt.h"

unsigned int _newlib_heap_size_user = 32 * 1024 * 1024;
const unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;

/* The PS2's memory, 0x100000 to 0x540000 (Guest32.cpp) */
u8 revo_zone[0x440000] __attribute__((aligned(4096)));

static FILE *g_report;
static u32 *g_screen;

static void say(const char *l) {
    if (!g_report) return;
    fprintf(g_report, "%s\n", l);
    fflush(g_report);
}
static u32 microseconds(void) { return sceKernelGetProcessTimeLow(); }

static void color(u32 abgr) {
    if (!g_screen) {
        SceUID b = sceKernelAllocMemBlock("screen", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0x200000, NULL);
        if (b < 0 || sceKernelGetMemBlockBase(b, (void **)&g_screen) < 0) return;
    }
    for (int k = 0; k < 960 * 544; k++) g_screen[k] = abgr;
    SceDisplayFrameBuf f = {sizeof f, g_screen, 960, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, 960, 544};
    sceDisplaySetFrameBuf(&f, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

int main(void) {
    char line[160];
    u32 spent = 0;
    scePowerSetArmClockFrequency(444);
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir("ux0:data/raytest", 0777);
    g_report = fopen("ux0:data/raytest/report.txt", "w");
    color(0xFF802000);
    snprintf(line, sizeof line, "%d cases, CPU at %d MHz", ncases, scePowerGetArmClockFrequency());
    say(line);
    int bad = t_sequence(say, microseconds, &spent);
    snprintf(line, sizeof line, "%d of %d agree; %u microseconds in the game's functions", ncases - bad, ncases, (unsigned)spent);
    say(line);
    color(bad ? 0xFF0000C0 : 0xFF00A000);
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if (pad.buttons & SCE_CTRL_START) break;
        sceDisplayWaitVblankStart();
    }
    if (g_report) fclose(g_report);
    sceKernelExitProcess(0);
    return 0;
}
