/* PS Vita: the D3D9 renderer (runtime/pmw2/host_d3d9_gl.c) draws straight to the 960x544 screen with vitaGL.
 * Frame pacing: 30 FPS, locked to vblank (the screen refreshes at 59.94 Hz: every second vblank). */
#include "host.h"
#include "host_os.h"
#include "host_d3d9_gl.h"

#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <vitaGL.h>

int host_os_gfx_init(int *screen_w, int *screen_h);

static int s_ok;
static int s_cap_30fps;
static uint64_t s_last_flip;
static uint64_t s_win_start;
static uint32_t s_frames, s_over_16ms;
static uint32_t s_peak_ram_mib, s_peak_vmem_mib;

static void sample_memory_peaks(void) {
    SceKernelFreeMemorySizeInfo info;
    info.size = sizeof info;
    if (sceKernelGetFreeMemorySize(&info) >= 0) {
        uint32_t os_free_ram_mib = (uint32_t)(info.size_user >> 20);
        uint32_t vgl_ram_free_mib = (uint32_t)(vglMemFree(VGL_MEM_RAM) >> 20);
        uint32_t vgl_vram_free_mib = (uint32_t)(vglMemFree(VGL_MEM_VRAM) >> 20);
        uint32_t total_free_ram_mib = os_free_ram_mib + vgl_ram_free_mib;
        uint32_t total_free_vmem_mib = (uint32_t)(info.size_cdram >> 20) + vgl_vram_free_mib;
        uint32_t est_used_ram = (total_free_ram_mib < 365u) ? (365u - total_free_ram_mib) : 0u;
        uint32_t est_used_vmem = (total_free_vmem_mib < 112u) ? (112u - total_free_vmem_mib) : 0u;
        if (est_used_ram > s_peak_ram_mib) s_peak_ram_mib = est_used_ram;
        if (est_used_vmem > s_peak_vmem_mib) s_peak_vmem_mib = est_used_vmem;
        if (total_free_vmem_mib < 8u) {
            host_log("[VMEM-bound: low VRAM headroom] free_vram=%u MiB peak_vmem=%u/112 MiB",
                     total_free_vmem_mib, s_peak_vmem_mib);
        }
        if (os_free_ram_mib < 8u) {
            host_log("[RAM-bound: low OS user RAM] os_free=%u MiB vgl_main_free=%u MiB",
                     os_free_ram_mib, vgl_ram_free_mib);
        }
    }
}

int host_gfx_begin(int w, int h) {
    if (s_ok) return 0;
    int sw, sh;
    if (host_os_gfx_init(&sw, &sh) != 0) return -1;
    if (w != sw || h != sh)
        host_log("[GPU-bound: back buffer size] the game asked %dx%d, the screen is %dx%d", w, h, sw, sh);
    char path[256];
    SceIoStat st;
    host_os_data_path("cap_30fps", path, sizeof path);
    s_cap_30fps = (sceIoGetstat(path, &st) >= 0);
    vglWaitVblankStart(GL_TRUE);
    host_log("[frame-budget] mode=%s (hard cap <= 60 FPS via 60 Hz V-Sync)",
             s_cap_30fps ? "30fps-locked(cap_30fps)" : "unlocked-up-to-60fps");
    s_win_start = sceKernelGetProcessTimeWide();
    s_ok = 1;
    return 0;
}

void host_gfx_present(void) {
    vglSwapBuffers(GL_FALSE);
    uint64_t now = sceKernelGetProcessTimeWide();
    if (s_cap_30fps) {
        if (s_last_flip && now - s_last_flip < 33000u) {
            while (sceKernelGetProcessTimeWide() - s_last_flip < 31000u) sceDisplayWaitVblankStart();
            now = sceKernelGetProcessTimeWide();
        } else if (s_last_flip) {
            s_over_16ms++;
        }
    } else if (s_last_flip && (now - s_last_flip) > 17500u) {
        s_over_16ms++;
    }
    s_last_flip = now;
    if (++s_frames % 300 == 0) {
        sample_memory_peaks();
        uint64_t elapsed_us = now - s_win_start;
        double fps = elapsed_us ? (300.0 * 1000000.0 / (double)elapsed_us) : 0.0;
        uint32_t vgl_vram_free_mib = (uint32_t)(vglMemFree(VGL_MEM_VRAM) >> 20);
        uint32_t vgl_main_free_mib = (uint32_t)(vglMemFree(VGL_MEM_RAM) >> 20);
        host_log("[%s: frame pacing] avg=%.1f FPS over_budget=%u/300 peak_ram~%u/365MiB peak_vmem~%u/112MiB vgl_free(vram=%uMiB main=%uMiB)",
                 s_over_16ms > 30 ? "CPU-bound" : "on-budget",
                 fps, s_over_16ms, s_peak_ram_mib, s_peak_vmem_mib,
                 vgl_vram_free_mib, vgl_main_free_mib);
        s_over_16ms = 0;
        s_win_start = now;
    }
}

enum { LOADING_WIDTH = 960, LOADING_HEIGHT = 544, LOADING_SCALE = 4 };

static void fill_rect(uint32_t *pixels, unsigned x0, unsigned y0, unsigned w, unsigned h, uint32_t col) {
    if (x0 >= LOADING_WIDTH || y0 >= LOADING_HEIGHT) return;
    unsigned x1 = x0 + w; if (x1 > LOADING_WIDTH) x1 = LOADING_WIDTH;
    unsigned y1 = y0 + h; if (y1 > LOADING_HEIGHT) y1 = LOADING_HEIGHT;
    for (unsigned y = y0; y < y1; ++y) {
        uint32_t *row = pixels + y * LOADING_WIDTH;
        for (unsigned x = x0; x < x1; ++x) row[x] = col;
    }
}

static void draw_glyph(uint32_t *pixels, const uint8_t glyph[7], unsigned left, unsigned top, uint32_t col) {
    for (unsigned y = 0; y < 7; ++y)
        for (unsigned x = 0; x < 5; ++x) {
            if (!(glyph[y] & (16u >> x))) continue;
            unsigned x0 = left + x * LOADING_SCALE;
            unsigned y0 = top + y * LOADING_SCALE;
            for (unsigned yy = 0; yy < LOADING_SCALE; ++yy)
                for (unsigned xx = 0; xx < LOADING_SCALE; ++xx)
                    pixels[(y0 + yy) * LOADING_WIDTH + x0 + xx] = col;
        }
}

static void paint_loading_frame(uint32_t *pixels, uint32_t anim_tick, uint32_t elapsed_ms, int active, int full_clear) {
    static const uint8_t l[] = {16, 16, 16, 16, 16, 16, 31};
    static const uint8_t o[] = {14, 17, 17, 17, 17, 17, 14};
    static const uint8_t a[] = {14, 17, 17, 31, 17, 17, 17};
    static const uint8_t d[] = {30, 17, 17, 17, 17, 17, 30};
    static const uint8_t i[] = {14, 4, 4, 4, 4, 4, 14};
    static const uint8_t n[] = {17, 25, 21, 19, 17, 17, 17};
    static const uint8_t g[] = {14, 17, 16, 23, 17, 17, 14};
    static const uint8_t dot[] = {0, 0, 0, 0, 0, 12, 12};
    static const uint8_t *const word[] = {l, o, a, d, i, n, g};

    const uint32_t col_bg      = 0xff161211u;
    const uint32_t col_gold    = 0xff57d7ffu; /* ABGR: #FFD757 */
    const uint32_t col_hi      = 0xffa8f0ffu; /* ABGR: #FFF0A8 */
    const uint32_t col_fill    = active ? 0xff2a88c4u : 0xff2a2a88u;
    const uint32_t col_pulse   = active ? col_gold    : 0xff3a44d8u;
    const uint32_t col_border  = active ? 0xff3e7fa6u : 0xff404098u;
    const uint32_t col_track   = 0xff241e1cu;

    const unsigned total_chars = 10; /* LOADING... */
    const unsigned left = (LOADING_WIDTH - (total_chars * 6 - 1) * LOADING_SCALE) / 2;
    const unsigned top = 216;
    const unsigned bar_w = 480, bar_h = 24;
    const unsigned bar_x = (LOADING_WIDTH - bar_w) / 2;
    const unsigned bar_y = top + 7 * LOADING_SCALE + 34;

    if (full_clear) {
        for (unsigned p = 0; p < LOADING_WIDTH * LOADING_HEIGHT; ++p) pixels[p] = col_bg;
        for (unsigned letter = 0; letter < 7; ++letter)
            draw_glyph(pixels, word[letter], left + letter * 6 * LOADING_SCALE, top, col_gold);
        /* Crisp 2px outer frame around the activity bar */
        fill_rect(pixels, bar_x, bar_y, bar_w, 2, col_border);
        fill_rect(pixels, bar_x, bar_y + bar_h - 2, bar_w, 2, col_border);
        fill_rect(pixels, bar_x, bar_y, 2, bar_h, col_border);
        fill_rect(pixels, bar_x + bar_w - 2, bar_y, 2, bar_h, col_border);
    } else {
        /* Update border tint if activity state changed */
        fill_rect(pixels, bar_x, bar_y, bar_w, 2, col_border);
        fill_rect(pixels, bar_x, bar_y + bar_h - 2, bar_w, 2, col_border);
        fill_rect(pixels, bar_x, bar_y, 2, bar_h, col_border);
        fill_rect(pixels, bar_x + bar_w - 2, bar_y, 2, bar_h, col_border);
    }

    /* Animated dots (1..3 dots cycling while active) */
    unsigned dots_x = left + 7 * 6 * LOADING_SCALE;
    fill_rect(pixels, dots_x, top, 3 * 6 * LOADING_SCALE, 7 * LOADING_SCALE, col_bg);
    unsigned ndots = active ? (1u + ((anim_tick / 3u) % 3u)) : 3u;
    for (unsigned k = 0; k < ndots; ++k)
        draw_glyph(pixels, dot, dots_x + k * 6 * LOADING_SCALE, top, active ? col_gold : col_pulse);

    /* Interior of the activity/progress bar */
    const unsigned ix = bar_x + 4, iy = bar_y + 4, iw = bar_w - 8, ih = bar_h - 8;
    fill_rect(pixels, ix, iy, iw, ih, col_track);

    /* Smooth asymptotic elapsed progress fill (caps at 92% until real frame arrives) */
    uint32_t denom = elapsed_ms + 5000u;
    uint32_t fill_w = denom ? (uint32_t)(((uint64_t)iw * 92u * elapsed_ms) / ((uint64_t)denom * 100u)) : 0u;
    if (fill_w > (iw * 92u) / 100u) fill_w = (iw * 92u) / 100u;
    if (fill_w > 0) fill_rect(pixels, ix, iy, fill_w, ih, col_fill);

    /* Live sweeping activity pulse driven exclusively by real CPU/loading progress ticks */
    const unsigned pulse_w = 96;
    const unsigned span = iw + pulse_w;
    unsigned pos = (anim_tick * 14u) % span;
    int px0 = (int)pos - (int)pulse_w;
    int px1 = px0 + (int)pulse_w;
    if (px0 < 0) px0 = 0;
    if (px1 > (int)iw) px1 = (int)iw;
    if (px1 > px0) {
        fill_rect(pixels, ix + (unsigned)px0, iy, (unsigned)(px1 - px0), ih, col_pulse);
        if (active && (px1 - px0) > 24) {
            fill_rect(pixels, ix + (unsigned)px0 + 8, iy + 3, (unsigned)(px1 - px0 - 16), ih - 6, col_hi);
        }
    }
}

void host_gfx_update_loading(uint32_t anim_tick, uint32_t elapsed_ms, int active, int first_show) {
    static uint32_t *pixels;
    static SceUID block = -1;
    static int unavailable;
    if (unavailable) return;
    int just_allocated = 0;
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
        just_allocated = 1;
    }
    if (first_show) {
        /* A separate display buffer lets a partially recorded GL frame survive.
         * The next normal vitaGL presentation takes over from this buffer. */
        if (sceGxmDisplayQueueFinish() < 0) return;
        paint_loading_frame(pixels, anim_tick, elapsed_ms, active, 1);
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
            host_log("  loading screen displayed (animated activity bar)");
        }
    } else {
        /* Already showing our uncached loading buffer: update only dots + bar on vblank. */
        sceDisplayWaitVblankStart();
        paint_loading_frame(pixels, anim_tick, elapsed_ms, active, just_allocated);
    }
}

void host_gfx_show_loading(void) {
    host_gfx_update_loading(0, 0, 1, 1);
}

void host_gfx_thread_attach(void) {}
void host_gfx_thread_detach(void) {}
