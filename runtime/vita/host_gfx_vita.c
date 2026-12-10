/* PS Vita: the D3D9 renderer (runtime/pmw2/host_d3d9_gl.c) draws straight to the 960x544 screen with vitaGL.
 * Frame pacing: 30 FPS, locked to vblank (the screen refreshes at 59.94 Hz: every second vblank). */
#include "host.h"
#include "host_os.h"
#include "host_d3d9_gl.h"

#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>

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

enum { LOADING_WIDTH = 960, LOADING_HEIGHT = 544, LOADING_SCALE = 4 };

static void paint_loading(uint32_t *pixels) {
    static const uint8_t c[] = {14, 17, 16, 16, 16, 17, 14};
    static const uint8_t a[] = {14, 17, 17, 31, 17, 17, 17};
    static const uint8_t r[] = {30, 17, 17, 30, 20, 18, 17};
    static const uint8_t i[] = {14, 4, 4, 4, 4, 4, 14};
    static const uint8_t m[] = {17, 27, 21, 21, 17, 17, 17};
    static const uint8_t e[] = {31, 16, 16, 30, 16, 16, 31};
    static const uint8_t n[] = {17, 25, 21, 19, 17, 17, 17};
    static const uint8_t t[] = {31, 4, 4, 4, 4, 4, 4};
    static const uint8_t o[] = {14, 17, 17, 17, 17, 17, 14};
    static const uint8_t dot[] = {0, 0, 0, 0, 0, 12, 12};
    static const uint8_t *const text[] = {c, a, r, i, c, a, m, e, n, t, o, dot, dot, dot};
    const unsigned left = (LOADING_WIDTH - (sizeof text / sizeof text[0] * 6 - 1) * LOADING_SCALE) / 2;
    const unsigned top = (LOADING_HEIGHT - 7 * LOADING_SCALE) / 2;
    for (unsigned p = 0; p < LOADING_WIDTH * LOADING_HEIGHT; ++p) pixels[p] = 0xff161211u;
    for (unsigned letter = 0; letter < sizeof text / sizeof text[0]; ++letter)
        for (unsigned y = 0; y < 7; ++y)
            for (unsigned x = 0; x < 5; ++x) {
                if (!(text[letter][y] & (16u >> x))) continue;
                unsigned x0 = left + (letter * 6 + x) * LOADING_SCALE;
                unsigned y0 = top + y * LOADING_SCALE;
                for (unsigned yy = 0; yy < LOADING_SCALE; ++yy)
                    for (unsigned xx = 0; xx < LOADING_SCALE; ++xx)
                        pixels[(y0 + yy) * LOADING_WIDTH + x0 + xx] = 0xff57d7ffu;
            }
}

void host_gfx_show_loading(void) {
    static uint32_t *pixels;
    static SceUID block = -1;
    static int unavailable;
    if (unavailable) return;
    if (!pixels) {
        block = sceKernelAllocMemBlock("pmw2_loading", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2u << 20, NULL);
        /* The normal renderer can occupy the whole CDRAM pool. Keep the
         * loading image in uncached main memory if CDRAM is exhausted. */
        if (block < 0)
            block = sceKernelAllocMemBlock("pmw2_loading", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 2u << 20, NULL);
        void *base = NULL;
        if (block < 0 || sceKernelGetMemBlockBase(block, &base) < 0) {
            if (block >= 0) sceKernelFreeMemBlock(block);
            block = -1;
            host_log("  loading screen: could not allocate framebuffer");
            unavailable = 1;
            return;
        }
        pixels = base;
        paint_loading(pixels);
    }
    /* A separate display buffer lets a partially recorded GL frame survive.
     * The next normal vitaGL presentation takes over from this buffer. */
    if (sceGxmDisplayQueueFinish() < 0) return;
    SceDisplayFrameBuf frame = {sizeof frame, pixels, LOADING_WIDTH, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8,
                                LOADING_WIDTH, LOADING_HEIGHT};
    int result = sceDisplaySetFrameBuf(&frame, SCE_DISPLAY_SETBUF_NEXTFRAME);
    if (result < 0) {
        host_log("  loading screen: display error 0x%08X", (unsigned)result);
        sceKernelFreeMemBlock(block);
        pixels = NULL;
        block = -1;
        unavailable = 1;
    } else {
        host_log("  loading screen displayed");
    }
}

void host_gfx_thread_attach(void) {}
void host_gfx_thread_detach(void) {}
