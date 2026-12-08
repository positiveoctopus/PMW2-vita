/* PS Vita: the D3D9 renderer (runtime/pmw2/host_d3d9_gl.c) draws straight to the 960x544 screen with vitaGL.
 * Frame pacing: 30 FPS, locked to vblank (the screen refreshes at 59.94 Hz: every second vblank). */
#include "host.h"
#include "host_os.h"
#include "host_d3d9_gl.h"

#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>

int host_os_gfx_init(int *screen_w, int *screen_h);

static int s_ok;
static uint64_t s_last_flip;
static uint32_t s_frames, s_late;

int host_gfx_begin(int w, int h) {
    if (s_ok) return 0;
    int sw, sh;
    if (host_os_gfx_init(&sw, &sh) != 0) return -1;
    if (w != sw || h != sh)
        host_log("[GPU-bound: back buffer size] the game asked %dx%d, the screen is %dx%d", w, h, sw, sh);
    s_ok = 1;
    return 0;
}

void host_gfx_present(void) {
    vglSwapBuffers(GL_FALSE);
    /* 30 FPS: wait until two vblanks have passed since the last flip */
    uint64_t now = sceKernelGetProcessTimeWide();
    if (s_last_flip && now - s_last_flip < 33000u) {
        while (sceKernelGetProcessTimeWide() - s_last_flip < 31000u) sceDisplayWaitVblankStart();
    } else if (s_last_flip) s_late++;
    s_last_flip = sceKernelGetProcessTimeWide();
    if (++s_frames % 300 == 0 && s_late) {
        host_log("[CPU-bound: frame over 33 ms] %u of the last 300 frames missed the 30 FPS deadline", s_late);
        s_late = 0;
    }
}

void host_gfx_thread_attach(void) {}
void host_gfx_thread_detach(void) {}
