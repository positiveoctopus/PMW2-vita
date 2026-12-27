/* The game's Bink calls. Movies play from the game's own .bik files (software, host_pmw2_bik.c). On the Vita, a
 * converted .mp4 next to them is optional and is then used instead, with the hardware decoder:
 *
 * Hardware Bink (.bik -> .mp4) movie playback for PMW2 on PlayStation Vita.
 *
 * Uses Sony's hardware H.264 + AAC decoder (SceAvPlayer via SCE_SYSMODULE_AVPLAYER).
 * For any guest call BinkOpen("bink\\<name>.bik", flags), we look for a converted
 * MP4 in:
 *   ux0:data/pmw2/bink/<name>.mp4   (plus lowercase / Bink/ variants)
 *
 * Safety & Fallback Guarantee:
 *   - If no matching .mp4 exists, or if SceAvPlayer fails to load/init/open, the
 *     original .bik plays; if that cannot be opened either, _BinkOpen@8 returns 0
 *     and the game skips the movie.
 *   - Video frames are allocated from Vita's dedicated PHYCONT pool (26 MiB,
 *     unused by vitaGL) with automatic CDRAM fallback and tracked SceUID cleanup.
 *   - Audio is pumped on a dedicated lightweight thread (CPU mask 0x70000, works
 *     with and without CapUnlocker) to an independent SCE_AUDIO_OUT_PORT_TYPE_MAIN
 *     port, joined cleanly before sceAvPlayerClose().
 */

#include "host_port.h"
#include "host_os.h"
#include "host_pmw2_bik.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include <malloc.h>
#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>
#endif

/* =========================================================================
 * Fast BT.601 limited-range NV12 -> Bink surface pixel format converter
 * ========================================================================= */
static int s_yuv_init = 0;
static int32_t s_y_tab[256];
static int32_t s_rv_tab[256];
static int32_t s_gu_tab[256];
static int32_t s_gv_tab[256];
static int32_t s_bu_tab[256];
static uint8_t s_clamp_buf[1024]; /* index = val + 384 */

static void yuv_init_tables(void)
{
    if (s_yuv_init) return;
    for (int i = 0; i < 256; i++) {
        int c = i - 16;
        int d = i - 128;
        s_y_tab[i]  = (298 * c + 128);
        s_rv_tab[i] = (409 * d);
        s_gu_tab[i] = (-100 * d);
        s_gv_tab[i] = (-208 * d);
        s_bu_tab[i] = (516 * d);
    }
    for (int i = 0; i < 1024; i++) {
        int v = i - 384;
        if (v < 0) v = 0;
        else if (v > 255) v = 255;
        s_clamp_buf[i] = (uint8_t)v;
    }
    s_yuv_init = 1;
}

static inline uint8_t clamp_u8(int v)
{
    int idx = v + 384;
    if ((unsigned)idx >= 1024u) return v < 0 ? 0u : 255u;
    return s_clamp_buf[idx];
}

/* Bink 1.x BINKSURFACE* format codes (lower 4 bits of BinkCopyToBufferRect flags) */
enum {
    BINK_FMT_24    = 1,  /* 24-bit BGR */
    BINK_FMT_24R   = 2,  /* 24-bit RGB */
    BINK_FMT_32    = 3,  /* 32-bit BGRA / XRGB (D3DFMT_X8R8G8B8 / A8R8G8B8) */
    BINK_FMT_32R   = 4,  /* 32-bit RGBA */
    BINK_FMT_32A   = 5,  /* 32-bit BGRA with alpha */
    BINK_FMT_32RA  = 6,  /* 32-bit RGBA with alpha */
    BINK_FMT_4444  = 7,  /* 16-bit ARGB4444 */
    BINK_FMT_5551  = 8,  /* 16-bit ARGB1555 */
    BINK_FMT_555   = 9,  /* 16-bit XRGB1555 */
    BINK_FMT_565   = 10  /* 16-bit RGB565 */
};

void pmw2_bink_nv12_convert(
    const uint8_t *nv12, uint32_t frame_w, uint32_t frame_h,
    uint8_t *dst_base, int32_t dst_pitch, uint32_t dst_h,
    uint32_t dst_x, uint32_t dst_y,
    uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h,
    uint32_t bink_fmt)
{
    if (!nv12 || !dst_base || frame_w == 0 || frame_h == 0 || dst_pitch == 0) return;
    if (src_x >= frame_w || src_y >= frame_h || dst_y >= dst_h) return;
    yuv_init_tables();

    uint32_t copy_w = src_w;
    uint32_t copy_h = src_h;
    if (src_x + copy_w > frame_w) copy_w = frame_w - src_x;
    if (src_y + copy_h > frame_h) copy_h = frame_h - src_y;
    if (dst_y + copy_h > dst_h)   copy_h = dst_h - dst_y;
    if (copy_w == 0 || copy_h == 0) return;

    const uint8_t *y_plane  = nv12;
    const uint8_t *uv_plane = nv12 + (size_t)frame_w * (size_t)frame_h;
    uint32_t fmt = bink_fmt & 0x0Fu;

    for (uint32_t row = 0; row < copy_h; row++) {
        uint32_t sy = src_y + row;
        const uint8_t *y_row  = y_plane  + (size_t)sy * frame_w + src_x;
        const uint8_t *uv_row = uv_plane + (size_t)(sy >> 1) * frame_w;
        uint8_t *out = dst_base + (intptr_t)(dst_y + row) * (intptr_t)dst_pitch;

        if (fmt == BINK_FMT_32 || fmt == BINK_FMT_32A) {
            uint32_t *p = (uint32_t *)(out + dst_x * 4u);
            uint32_t col = 0;
            /* Process 2 pixels per iteration sharing U/V when src_x is even */
            if ((src_x & 1u) == 0u) {
                const uint8_t *uvp = uv_row + src_x;
                for (; col + 1u < copy_w; col += 2u) {
                    int u = uvp[0], v = uvp[1];
                    uvp += 2;
                    int rv = s_rv_tab[v];
                    int guv = s_gu_tab[u] + s_gv_tab[v];
                    int bu = s_bu_tab[u];

                    int y0 = s_y_tab[y_row[col]];
                    uint32_t r0 = clamp_u8((y0 + rv) >> 8);
                    uint32_t g0 = clamp_u8((y0 + guv) >> 8);
                    uint32_t b0 = clamp_u8((y0 + bu) >> 8);
                    p[col] = 0xFF000000u | (r0 << 16) | (g0 << 8) | b0;

                    int y1 = s_y_tab[y_row[col + 1u]];
                    uint32_t r1 = clamp_u8((y1 + rv) >> 8);
                    uint32_t g1 = clamp_u8((y1 + guv) >> 8);
                    uint32_t b1 = clamp_u8((y1 + bu) >> 8);
                    p[col + 1u] = 0xFF000000u | (r1 << 16) | (g1 << 8) | b1;
                }
            }
            for (; col < copy_w; col++) {
                uint32_t sx = (src_x + col) & ~1u;
                int u = uv_row[sx], v = uv_row[sx + 1u];
                int y = s_y_tab[y_row[col]];
                uint32_t r = clamp_u8((y + s_rv_tab[v]) >> 8);
                uint32_t g = clamp_u8((y + s_gu_tab[u] + s_gv_tab[v]) >> 8);
                uint32_t b = clamp_u8((y + s_bu_tab[u]) >> 8);
                p[col] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        } else if (fmt == BINK_FMT_32R || fmt == BINK_FMT_32RA) {
            uint32_t *p = (uint32_t *)(out + dst_x * 4u);
            for (uint32_t col = 0; col < copy_w; col++) {
                uint32_t sx = (src_x + col) & ~1u;
                int u = uv_row[sx], v = uv_row[sx + 1u];
                int y = s_y_tab[y_row[col]];
                uint32_t r = clamp_u8((y + s_rv_tab[v]) >> 8);
                uint32_t g = clamp_u8((y + s_gu_tab[u] + s_gv_tab[v]) >> 8);
                uint32_t b = clamp_u8((y + s_bu_tab[u]) >> 8);
                p[col] = 0xFF000000u | (b << 16) | (g << 8) | r;
            }
        } else if (fmt == BINK_FMT_565) {
            uint16_t *p = (uint16_t *)(out + dst_x * 2u);
            for (uint32_t col = 0; col < copy_w; col++) {
                uint32_t sx = (src_x + col) & ~1u;
                int u = uv_row[sx], v = uv_row[sx + 1u];
                int y = s_y_tab[y_row[col]];
                uint32_t r = clamp_u8((y + s_rv_tab[v]) >> 8);
                uint32_t g = clamp_u8((y + s_gu_tab[u] + s_gv_tab[v]) >> 8);
                uint32_t b = clamp_u8((y + s_bu_tab[u]) >> 8);
                p[col] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            }
        } else if (fmt == BINK_FMT_555 || fmt == BINK_FMT_5551) {
            uint16_t *p = (uint16_t *)(out + dst_x * 2u);
            uint16_t amask = (fmt == BINK_FMT_5551) ? 0x8000u : 0x0000u;
            for (uint32_t col = 0; col < copy_w; col++) {
                uint32_t sx = (src_x + col) & ~1u;
                int u = uv_row[sx], v = uv_row[sx + 1u];
                int y = s_y_tab[y_row[col]];
                uint32_t r = clamp_u8((y + s_rv_tab[v]) >> 8);
                uint32_t g = clamp_u8((y + s_gu_tab[u] + s_gv_tab[v]) >> 8);
                uint32_t b = clamp_u8((y + s_bu_tab[u]) >> 8);
                p[col] = (uint16_t)(amask | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
            }
        } else if (fmt == BINK_FMT_4444) {
            uint16_t *p = (uint16_t *)(out + dst_x * 2u);
            for (uint32_t col = 0; col < copy_w; col++) {
                uint32_t sx = (src_x + col) & ~1u;
                int u = uv_row[sx], v = uv_row[sx + 1u];
                int y = s_y_tab[y_row[col]];
                uint32_t r = clamp_u8((y + s_rv_tab[v]) >> 8);
                uint32_t g = clamp_u8((y + s_gu_tab[u] + s_gv_tab[v]) >> 8);
                uint32_t b = clamp_u8((y + s_bu_tab[u]) >> 8);
                p[col] = (uint16_t)(0xF000u | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
            }
        } else if (fmt == BINK_FMT_24 || fmt == BINK_FMT_24R) {
            uint8_t *p = out + dst_x * 3u;
            for (uint32_t col = 0; col < copy_w; col++) {
                uint32_t sx = (src_x + col) & ~1u;
                int u = uv_row[sx], v = uv_row[sx + 1u];
                int y = s_y_tab[y_row[col]];
                uint8_t r = clamp_u8((y + s_rv_tab[v]) >> 8);
                uint8_t g = clamp_u8((y + s_gu_tab[u] + s_gv_tab[v]) >> 8);
                uint8_t b = clamp_u8((y + s_bu_tab[u]) >> 8);
                if (fmt == BINK_FMT_24) { p[0] = b; p[1] = g; p[2] = r; }
                else                    { p[0] = r; p[1] = g; p[2] = b; }
                p += 3;
            }
        }
    }
}

/* Extract stem from a guest path like "Bink\\intro.bik" -> "intro" */
void pmw2_bink_extract_stem(const char *guest_path, char *out_stem, size_t out_sz)
{
    if (!out_stem || out_sz == 0) return;
    out_stem[0] = '\0';
    if (!guest_path || !guest_path[0]) return;

    const char *base = guest_path;
    for (const char *p = guest_path; *p; p++) {
        if (*p == '\\' || *p == '/') base = p + 1;
    }
    const char *dot = strrchr(base, '.');
    size_t len = dot ? (size_t)(dot - base) : strlen(base);
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out_stem, base, len);
    out_stem[len] = '\0';
}

/* =========================================================================
 * The original .bik files (all platforms). The game reads the first fields of
 * its HBINK: Width, Height, Frames, FrameNum, .., FrameRate, FrameRateDiv.
 * ========================================================================= */
static uint32_t s_bik_va;

static void bik_close(void)
{
    if (!s_bik_va) return;
    pmw2_bik_close();
    host_free(s_bik_va);
    s_bik_va = 0;
}

static uint32_t bik_open(const char *guest_path)
{
    char path[512];
    BikInfo in;
    bik_close();
    host_port_map_path(guest_path, path, sizeof path);
    if (!pmw2_bik_open(path, &in)) {
        host_log("  BinkOpen(\"%s\") -> cannot play %s, movie skipped", guest_path, path);
        return 0;
    }
    s_bik_va = host_alloc(0x400u, 1);
    if (!s_bik_va) { pmw2_bik_close(); return 0; }
    MEM32(s_bik_va + 0x00u) = in.width;
    MEM32(s_bik_va + 0x04u) = in.height;
    MEM32(s_bik_va + 0x08u) = in.frames;
    MEM32(s_bik_va + 0x0Cu) = 1u;
    MEM32(s_bik_va + 0x14u) = in.rate_num;
    MEM32(s_bik_va + 0x18u) = in.rate_den;
    host_log("  BinkOpen(\"%s\") -> %ux%u, %u frames at %.2f fps, decoded from the .bik", guest_path,
             in.width, in.height, in.frames, (double)in.rate_num / in.rate_den);
    return s_bik_va;
}

/* 1: the call concerned a .bik movie and is done */
static int bik_call_close(void)
{
    if (!s_bik_va || ARG(0) != s_bik_va) return 0;
    bik_close();
    STDCALL_RET(1, 0);
    return 1;
}
static int bik_call_volume(void)
{
    if (!s_bik_va || ARG(0) != s_bik_va) return 0;
    pmw2_bik_volume((int32_t)ARG(2));
    STDCALL_RET(3, 0);
    return 1;
}
static int bik_call_wait(void)
{
    if (!s_bik_va || ARG(0) != s_bik_va) return 0;
    uint32_t no = pmw2_bik_poll();
    if (no) MEM32(s_bik_va + 0x0Cu) = no;
    else host_os_sleep_ms(1);
    STDCALL_RET(1, no ? 0 : 1);
    return 1;
}
static int bik_call_next(void)
{
    if (!s_bik_va || ARG(0) != s_bik_va) return 0;
    /* only a looping movie goes on after its last frame */
    if (MEM32(s_bik_va + 0x0Cu) >= MEM32(s_bik_va + 0x08u)) {
        MEM32(s_bik_va + 0x0Cu) = 1u;
        pmw2_bik_rewind();
    }
    STDCALL_RET(1, 0);
    return 1;
}
static int bik_call_copy(void)
{
    if (!s_bik_va || ARG(0) != s_bik_va) return 0;
    if (ARG(1))
        pmw2_bik_copy((uint8_t *)G2H(ARG(1)), (int32_t)ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10));
    STDCALL_RET(11, 0);
    return 1;
}

#ifdef __vita__

/* =========================================================================
 * Vita SceAvPlayer Hardware Backend
 * ========================================================================= */
#define MAX_TEX_BLOCKS 32

typedef struct {
    SceUID uid;
    void  *base;
} TexBlock;

static SceKernelLwMutexWork s_tex_mtx;
static int s_tex_mtx_ready = 0;
static TexBlock s_tex_blocks[MAX_TEX_BLOCKS];

static int s_avplayer_mod_loaded = 0;
static int s_avplayer_mod_failed = 0;

typedef struct {
    int                 active;
    SceAvPlayerHandle   handle;
    uint32_t            bink_va;
    uint32_t            width;
    uint32_t            height;
    uint32_t            frames;
    uint32_t            frame_num;
    uint32_t            open_ms;
    int                 seen_active;
    int                 eof;
    int                 has_frame;
    int                 first_frame_pending;
    SceAvPlayerFrameInfo cur_frame;

    /* Dedicated audio pump thread */
    SceUID              aud_thid;
    volatile int        aud_stop;
    volatile int        aud_vol;   /* 0..SCE_AUDIO_VOLUME_0DB (32768) */
} VitaBinkPlayer;

static VitaBinkPlayer s_vp;

static void ensure_tex_mtx(void)
{
    if (!s_tex_mtx_ready) {
        sceKernelCreateLwMutex(&s_tex_mtx, "pmw2_bink_tex", 0, 0, NULL);
        memset(s_tex_blocks, 0, sizeof(s_tex_blocks));
        s_tex_mtx_ready = 1;
    }
}

static void *av_alloc_mem(void *arg, uint32_t alignment, uint32_t size)
{
    (void)arg;
    if (size == 0) size = 16;
    if (alignment < 4) alignment = 4;
    /* Ensure power-of-two alignment */
    uint32_t a = 4;
    while (a < alignment && a < 0x10000u) a <<= 1;
    return memalign(a, size);
}

static void av_free_mem(void *arg, void *ptr)
{
    (void)arg;
    free(ptr);
}

static void *av_alloc_tex(void *arg, uint32_t alignment, uint32_t size)
{
    (void)arg;
    (void)alignment;
    ensure_tex_mtx();

    /* Prefer PHYCONT (26 MiB pool untouched by vitaGL); 1 MiB granularity required. */
    uint32_t phy_sz = (size + 0xFFFFFu) & ~0xFFFFFu;
    if (phy_sz < 0x100000u) phy_sz = 0x100000u;
    SceUID uid = sceKernelAllocMemBlock("pmw2_avtex_p",
                                        SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,
                                        phy_sz, NULL);
    if (uid < 0) {
        /* Fallback to CDRAM (256 KiB granularity). */
        uint32_t cdr_sz = (size + 0x3FFFFu) & ~0x3FFFFu;
        if (cdr_sz < 0x40000u) cdr_sz = 0x40000u;
        uid = sceKernelAllocMemBlock("pmw2_avtex_c",
                                     SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                     cdr_sz, NULL);
        if (uid < 0) {
            host_log("  bink: av_alloc_tex(%u) failed (0x%08X)", size, (unsigned)uid);
            return NULL;
        }
    }

    void *base = NULL;
    if (sceKernelGetMemBlockBase(uid, &base) < 0 || !base) {
        sceKernelFreeMemBlock(uid);
        return NULL;
    }

    sceKernelLockLwMutex(&s_tex_mtx, 1, NULL);
    int stored = 0;
    for (int i = 0; i < MAX_TEX_BLOCKS; i++) {
        if (!s_tex_blocks[i].base) {
            s_tex_blocks[i].uid  = uid;
            s_tex_blocks[i].base = base;
            stored = 1;
            break;
        }
    }
    sceKernelUnlockLwMutex(&s_tex_mtx, 1);

    if (!stored) {
        sceKernelFreeMemBlock(uid);
        return NULL;
    }
    return base;
}

static void av_free_tex(void *arg, void *ptr)
{
    (void)arg;
    if (!ptr || !s_tex_mtx_ready) return;
    SceUID uid = -1;
    sceKernelLockLwMutex(&s_tex_mtx, 1, NULL);
    for (int i = 0; i < MAX_TEX_BLOCKS; i++) {
        if (s_tex_blocks[i].base == ptr) {
            uid = s_tex_blocks[i].uid;
            s_tex_blocks[i].uid  = 0;
            s_tex_blocks[i].base = NULL;
            break;
        }
    }
    sceKernelUnlockLwMutex(&s_tex_mtx, 1);
    if (uid >= 0) sceKernelFreeMemBlock(uid);
}

static void av_free_all_leaked_tex(void)
{
    if (!s_tex_mtx_ready) return;
    sceKernelLockLwMutex(&s_tex_mtx, 1, NULL);
    for (int i = 0; i < MAX_TEX_BLOCKS; i++) {
        if (s_tex_blocks[i].base) {
            sceKernelFreeMemBlock(s_tex_blocks[i].uid);
            s_tex_blocks[i].uid  = 0;
            s_tex_blocks[i].base = NULL;
        }
    }
    sceKernelUnlockLwMutex(&s_tex_mtx, 1);
}

static int valid_vita_sr(uint32_t sr)
{
    switch (sr) {
    case 8000: case 11025: case 12000: case 16000:
    case 22050: case 24000: case 32000: case 44100: case 48000:
        return 1;
    default:
        return 0;
    }
}

static int bink_audio_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int port = -1;
    int last_vol = -1;
    uint32_t cur_sr = 0;
    uint32_t cur_ch = 0;
    uint32_t cur_grain = 0;

    while (!s_vp.aud_stop) {
        if (s_vp.handle < 0) {
            sceKernelDelayThread(5000);
            continue;
        }
        SceAvPlayerFrameInfo aframe;
        memset(&aframe, 0, sizeof(aframe));
        if (sceAvPlayerGetAudioData(s_vp.handle, &aframe) && aframe.pData) {
            uint32_t ch = aframe.details.audio.channelCount;
            uint32_t sr = aframe.details.audio.sampleRate;
            uint32_t sz = aframe.details.audio.size;
            if ((ch == 1u || ch == 2u) && valid_vita_sr(sr) && sz >= 256u) {
                uint32_t grain = sz / (ch * 2u);
                if (grain >= 64u && grain <= 65536u && (grain & 63u) == 0u) {
                    if (port < 0 || sr != cur_sr || ch != cur_ch || grain != cur_grain) {
                        if (port >= 0) {
                            sceAudioOutReleasePort(port);
                            port = -1;
                        }
                        int mode = (ch == 1u) ? SCE_AUDIO_OUT_MODE_MONO : SCE_AUDIO_OUT_MODE_STEREO;
                        port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, (int)grain, (int)sr, mode);
                        cur_sr = sr;
                        cur_ch = ch;
                        cur_grain = grain;
                        last_vol = -1;
                    }
                    if (port >= 0) {
                        int v = s_vp.aud_vol;
                        if (v < 0) v = 0;
                        if (v > SCE_AUDIO_VOLUME_0DB) v = SCE_AUDIO_VOLUME_0DB;
                        if (v != last_vol) {
                            int vols[2] = { v, v };
                            sceAudioOutSetVolume(port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vols);
                            last_vol = v;
                        }
                        sceAudioOutOutput(port, aframe.pData);
                        continue;
                    }
                }
            }
        }
        sceKernelDelayThread(4000);
    }

    if (port >= 0) {
        sceAudioOutReleasePort(port);
    }
    return 0;
}

static int file_exists_vita(const char *path)
{
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0 && !SCE_S_ISDIR(st.st_mode) && st.st_size > 0;
}

static int find_mp4_for_bink(const char *guest_path, char *out_path, size_t out_sz)
{
    char stem[128], stem_lo[128];
    pmw2_bink_extract_stem(guest_path, stem, sizeof(stem));
    if (!stem[0]) return 0;

    for (size_t i = 0; i < sizeof(stem_lo); i++) {
        stem_lo[i] = (char)tolower((unsigned char)stem[i]);
        if (!stem[i]) break;
    }

    char rel[256];
    const char *dirs[3] = { "bink", "Bink", "" };
    const char *names[2] = { stem, stem_lo };
    for (int d = 0; d < 3; d++) {
        for (int n = 0; n < 2; n++) {
            if (n == 1 && strcmp(stem, stem_lo) == 0) continue;
            if (dirs[d][0]) snprintf(rel, sizeof(rel), "%s/%s.mp4", dirs[d], names[n]);
            else            snprintf(rel, sizeof(rel), "%s.mp4", names[n]);
            host_os_data_path(rel, out_path, out_sz);
            if (file_exists_vita(out_path)) return 1;
        }
    }
    return 0;
}

static void vita_bink_close_internal(void)
{
    if (!s_vp.active) return;

    s_vp.aud_stop = 1;
    if (s_vp.aud_thid >= 0) {
        SceUInt timeout = 2000000; /* 2 s safety timeout */
        sceKernelWaitThreadEnd(s_vp.aud_thid, NULL, &timeout);
        sceKernelDeleteThread(s_vp.aud_thid);
        s_vp.aud_thid = -1;
    }

    if (s_vp.handle >= 0) {
        sceAvPlayerStop(s_vp.handle);
        sceAvPlayerClose(s_vp.handle);
        s_vp.handle = -1;
    }

    av_free_all_leaked_tex();

    if (s_vp.bink_va) {
        host_free(s_vp.bink_va);
        s_vp.bink_va = 0;
    }

    s_vp.active = 0;
    s_vp.has_frame = 0;
    s_vp.eof = 0;
    s_vp.seen_active = 0;
}

static int ensure_avplayer_module(void)
{
    if (s_avplayer_mod_loaded) return 1;
    if (s_avplayer_mod_failed) return 0;

    if (sceSysmoduleIsLoaded(SCE_SYSMODULE_AVPLAYER) != SCE_SYSMODULE_LOADED) {
        int rc = sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);
        if (rc < 0) {
            host_log("  bink: sceSysmoduleLoadModule(AVPLAYER) failed (0x%08X) -> movies disabled", (unsigned)rc);
            s_avplayer_mod_failed = 1;
            return 0;
        }
    }
    s_avplayer_mod_loaded = 1;
    return 1;
}

void pmw2_bink_open_8(void)
{
    const char *guest_path = ARG(0) ? (const char *)G2H(ARG(0)) : "";
    char mp4_path[512];
    bik_close();
    if (!find_mp4_for_bink(guest_path, mp4_path, sizeof(mp4_path))) {
        STDCALL_RET(2, bik_open(guest_path));
        return;
    }

    if (!ensure_avplayer_module()) {
        STDCALL_RET(2, bik_open(guest_path));
        return;
    }

    if (s_vp.active) vita_bink_close_internal();

    yuv_init_tables();
    ensure_tex_mtx();
    memset(&s_vp, 0, sizeof(s_vp));
    s_vp.handle   = -1;
    s_vp.aud_thid = -1;
    s_vp.aud_vol  = SCE_AUDIO_VOLUME_0DB;

    SceAvPlayerInitData init;
    memset(&init, 0, sizeof(init));
    init.memoryReplacement.allocate          = av_alloc_mem;
    init.memoryReplacement.deallocate        = av_free_mem;
    init.memoryReplacement.allocateTexture   = av_alloc_tex;
    init.memoryReplacement.deallocateTexture = av_free_tex;
    init.debugLevel                          = 0;
    init.basePriority                        = 120;
    init.numOutputVideoFrameBuffers          = 2;
    init.autoStart                           = SCE_TRUE;

    SceAvPlayerHandle h = sceAvPlayerInit(&init);
    if (h < 0) {
        host_log("  bink: sceAvPlayerInit failed (0x%08X) for %s -> trying the .bik", (unsigned)h, mp4_path);
        STDCALL_RET(2, bik_open(guest_path));
        return;
    }

    int rc = sceAvPlayerAddSource(h, mp4_path);
    if (rc < 0) {
        host_log("  bink: sceAvPlayerAddSource(\"%s\") failed (0x%08X) -> trying the .bik", mp4_path, (unsigned)rc);
        sceAvPlayerClose(h);
        av_free_all_leaked_tex();
        STDCALL_RET(2, bik_open(guest_path));
        return;
    }

    /* Probe video stream dimensions (up to 1.5 s) */
    uint32_t width = 0, height = 0;
    uint64_t duration_ms = 0;
    int got_first_frame = 0;
    SceAvPlayerFrameInfo first_frame;
    memset(&first_frame, 0, sizeof(first_frame));

    uint32_t t0 = host_os_ticks_ms();
    while (host_os_ticks_ms() - t0 < 1500u) {
        for (uint32_t sid = 0; sid < 4; sid++) {
            SceAvPlayerStreamInfo sinfo;
            memset(&sinfo, 0, sizeof(sinfo));
            if (sceAvPlayerGetStreamInfo(h, sid, &sinfo) == 0 && sinfo.type == SCE_AVPLAYER_VIDEO) {
                if (sinfo.details.video.width > 0 && sinfo.details.video.height > 0) {
                    width = sinfo.details.video.width;
                    height = sinfo.details.video.height;
                    duration_ms = sinfo.duration;
                    break;
                }
            }
        }
        if (sceAvPlayerGetVideoData(h, &first_frame) && first_frame.pData) {
            got_first_frame = 1;
            if (first_frame.details.video.width > 0 && first_frame.details.video.height > 0) {
                width  = first_frame.details.video.width;
                height = first_frame.details.video.height;
            }
            break;
        }
        if (width > 0 && height > 0) break;
        sceKernelDelayThread(10000);
    }

    if (width == 0 || height == 0) {
        host_log("  bink: \"%s\" produced no video stream within 1.5s -> trying the .bik", mp4_path);
        sceAvPlayerStop(h);
        sceAvPlayerClose(h);
        av_free_all_leaked_tex();
        STDCALL_RET(2, bik_open(guest_path));
        return;
    }

    uint32_t bink_va = host_alloc(0x80u, 1);
    if (!bink_va) {
        sceAvPlayerStop(h);
        sceAvPlayerClose(h);
        av_free_all_leaked_tex();
        STDCALL_RET(2, bik_open(guest_path));
        return;
    }

    uint32_t est_frames = (duration_ms > 100u) ? (uint32_t)((duration_ms * 30ull) / 1000ull + 10ull) : 90000u;
    if (est_frames < 2u) est_frames = 2u;

    MEM32(bink_va + 0x00u) = width;
    MEM32(bink_va + 0x04u) = height;
    MEM32(bink_va + 0x08u) = est_frames;
    MEM32(bink_va + 0x0Cu) = 1u;     /* FrameNum (1-based) */
    MEM32(bink_va + 0x14u) = 30000u; /* FrameRate */
    MEM32(bink_va + 0x18u) = 1000u;  /* FrameRateDiv */

    s_vp.active      = 1;
    s_vp.handle      = h;
    s_vp.bink_va     = bink_va;
    s_vp.width       = width;
    s_vp.height      = height;
    s_vp.frames      = est_frames;
    s_vp.frame_num   = 1u;
    s_vp.open_ms     = host_os_ticks_ms();
    s_vp.seen_active = (got_first_frame || sceAvPlayerIsActive(h)) ? 1 : 0;
    s_vp.eof         = 0;
    s_vp.has_frame   = got_first_frame;
    s_vp.first_frame_pending = got_first_frame;
    if (got_first_frame) s_vp.cur_frame = first_frame;

    /* Spawn dedicated lightweight audio pump thread (CPU mask 0x70000: safe with & without CapUnlocker) */
    s_vp.aud_stop = 0;
    s_vp.aud_thid = sceKernelCreateThread("pmw2_bink_aud", bink_audio_thread, 100, 32 * 1024, 0, 0x00070000, NULL);
    if (s_vp.aud_thid >= 0) {
        sceKernelStartThread(s_vp.aud_thid, 0, NULL);
    }

    host_log("  BinkOpen(\"%s\") -> hardware SceAvPlayer \"%s\" (%ux%u, ~%u ms)",
             guest_path, mp4_path, width, height, (unsigned)duration_ms);
    STDCALL_RET(2, bink_va);
}

void pmw2_bink_close_4(void)
{
    if (bik_call_close()) return;
    uint32_t bink_va = ARG(0);
    if (s_vp.active && (bink_va == 0 || bink_va == s_vp.bink_va)) {
        host_log("  BinkClose(0x%08X)", bink_va);
        vita_bink_close_internal();
    }
    STDCALL_RET(1, 0);
}

void pmw2_bink_set_volume_12(void)
{
    if (bik_call_volume()) return;
    int32_t vol = (int32_t)ARG(2);
    if (vol < 0) vol = 0;
    if (vol > SCE_AUDIO_VOLUME_0DB) vol = SCE_AUDIO_VOLUME_0DB;
    s_vp.aud_vol = vol;
    STDCALL_RET(3, 0);
}

void pmw2_bink_wait_4(void)
{
    if (bik_call_wait()) return;
    uint32_t bink_va = ARG(0);
    if (!s_vp.active || bink_va != s_vp.bink_va || s_vp.handle < 0) {
        STDCALL_RET(1, 0);
        return;
    }

    if (s_vp.eof) {
        MEM32(bink_va + 0x0Cu) = s_vp.frames;
        STDCALL_RET(1, 0);
        return;
    }

    /* If we already latched the first frame during open, deliver it once immediately */
    if (s_vp.first_frame_pending && s_vp.cur_frame.pData) {
        s_vp.first_frame_pending = 0;
        STDCALL_RET(1, 0);
        return;
    }

    SceAvPlayerFrameInfo vframe;
    memset(&vframe, 0, sizeof(vframe));
    if (sceAvPlayerGetVideoData(s_vp.handle, &vframe) && vframe.pData) {
        s_vp.cur_frame   = vframe;
        s_vp.has_frame   = 1;
        s_vp.seen_active = 1;
        uint64_t cur_ms  = sceAvPlayerCurrentTime(s_vp.handle);
        uint32_t fn      = (uint32_t)((cur_ms * 30ull) / 1000ull) + 1u;
        if (fn <= s_vp.frame_num) fn = s_vp.frame_num + 1u;
        if (fn >= s_vp.frames)    fn = s_vp.frames - 1u;
        s_vp.frame_num = fn;
        MEM32(bink_va + 0x0Cu) = fn;
        STDCALL_RET(1, 0); /* ready to draw! */
        return;
    }

    SceBool playing = sceAvPlayerIsActive(s_vp.handle);
    if (playing) {
        s_vp.seen_active = 1;
    } else if (s_vp.seen_active || (host_os_ticks_ms() - s_vp.open_ms > 2000u)) {
        /* Playback ended cleanly -> tell PMW2 FrameNum == Frames so it closes the movie */
        s_vp.eof = 1;
        MEM32(bink_va + 0x0Cu) = s_vp.frames;
        STDCALL_RET(1, 0);
        return;
    }

    /* Next frame not due yet: yield 2 ms and return 1 (wait) */
    sceKernelDelayThread(2000);
    STDCALL_RET(1, 1);
}

void pmw2_bink_do_frame_4(void)
{
    /* Frame is already hardware-decoded by SceAvPlayer */
    STDCALL_RET(1, 0);
}

void pmw2_bink_next_frame_4(void)
{
    if (bik_call_next()) return;
    uint32_t bink_va = ARG(0);
    if (s_vp.active && bink_va == s_vp.bink_va && !s_vp.eof) {
        if (s_vp.frame_num + 1u < s_vp.frames) {
            s_vp.frame_num++;
            MEM32(bink_va + 0x0Cu) = s_vp.frame_num;
        }
    }
    STDCALL_RET(1, 0);
}

void pmw2_bink_copy_to_buffer_rect_44(void)
{
    if (bik_call_copy()) return;
    /* __stdcall(bink, dst, dst_pitch, dst_h, dst_x, dst_y, src_x, src_y, src_w, src_h, flags) */
    uint32_t bink_va   = ARG(0);
    uint32_t dst_va    = ARG(1);
    int32_t  dst_pitch = (int32_t)ARG(2);
    uint32_t dst_h     = ARG(3);
    uint32_t dst_x     = ARG(4);
    uint32_t dst_y     = ARG(5);
    uint32_t src_x     = ARG(6);
    uint32_t src_y     = ARG(7);
    uint32_t src_w     = ARG(8);
    uint32_t src_h     = ARG(9);
    uint32_t flags     = ARG(10);

    if (s_vp.active && bink_va == s_vp.bink_va && s_vp.has_frame && s_vp.cur_frame.pData && dst_va) {
        uint32_t fw = s_vp.cur_frame.details.video.width  ? s_vp.cur_frame.details.video.width  : s_vp.width;
        uint32_t fh = s_vp.cur_frame.details.video.height ? s_vp.cur_frame.details.video.height : s_vp.height;
        pmw2_bink_nv12_convert(
            s_vp.cur_frame.pData, fw, fh,
            (uint8_t *)G2H(dst_va), dst_pitch, dst_h,
            dst_x, dst_y, src_x, src_y, src_w, src_h, flags);
    }
    STDCALL_RET(11, 0);
}

#else /* Linux test build: the .bik files only */

void pmw2_bink_open_8(void)
{
    uint32_t va = ARG(0) ? bik_open((const char *)G2H(ARG(0))) : 0;
    STDCALL_RET(2, va);
}
void pmw2_bink_close_4(void)                { if (!bik_call_close()) STDCALL_RET(1, 0); }
void pmw2_bink_set_volume_12(void)          { if (!bik_call_volume()) STDCALL_RET(3, 0); }
void pmw2_bink_wait_4(void)                 { if (!bik_call_wait()) STDCALL_RET(1, 0); }
void pmw2_bink_do_frame_4(void)             { STDCALL_RET(1, 0); }
void pmw2_bink_next_frame_4(void)           { if (!bik_call_next()) STDCALL_RET(1, 0); }
void pmw2_bink_copy_to_buffer_rect_44(void) { if (!bik_call_copy()) STDCALL_RET(11, 0); }

#endif /* __vita__ */
