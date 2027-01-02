/* Direct3D 9 fixed-function pipeline drawn with OpenGL 1.x fixed-function calls.
 * The same calls exist in vitaGL (PS Vita) and in Mesa (OSMesa, the Linux test build), so this file is shared.
 * PMW2 creates no shaders: everything it draws goes through the fixed-function pipeline.
 *
 * Matrices: a D3D matrix (row vectors, row-major) has the same 16 floats as the GL matrix (column vectors,
 * column-major) that does the same transform, so they are loaded as they are. D3D clip z is 0..w, GL's is
 * -w..w: the projection is pre-multiplied by z' = 2z - w. */
#include "host_d3d9.h"
#include "host_d3d9_gl.h"
#include "host_os.h"
#include "host_d3d9_gpu_vertices.h"

#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>

#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#ifdef __vita__
#define CUBE_ENABLE(f) ((void)0)                         /* vitaGL: glEnable/glDisable(GL_TEXTURE_CUBE_MAP) is GL_INVALID_ENUM */
#else
#define CUBE_ENABLE(f) f(GL_TEXTURE_CUBE_MAP)
#endif
static int s_ready;
static int s_rt_w, s_rt_h;
static int s_skip_rt;            /* drawing into a render target other than the back buffer (not handled yet) */
static uint32_t s_unsupported_logged[8];
volatile uint64_t g_host_load_activity;
uint32_t g_gl_dbg[9];   /* drawn, skipped: render target, no position, unbound stream, rhw, lit, decl, indexed; culled */
uint32_t g_gl_vis[4];
/* What the renderer reads of the game's Direct3D state, copied at each draw (the render thread runs a frame
 * behind the game, which keeps changing g_d3d). Only stages 0 and 1 are drawn. */
#ifdef __vita__
#include "cpu_placement.h"
#endif
typedef struct {
    uint32_t rs[256];
    uint32_t ss[2][14], tss[2][33];
    uint32_t viewport[6];
    int32_t scissor[4];
} RState;
typedef struct {
    uint32_t tex[2];
    float material[17];
} RMaterialTex;
typedef struct { uint32_t light[8][26], light_on[8]; } RLights;
static const RLights *RL;
typedef struct { float view[16], proj[16], world[16]; } RTransforms;
static const RTransforms *T;
static const RState *R;
static const RMaterialTex *M;     /* state of the command being executed */   /* draws: some vertex inside the view, all outside, all behind the camera; GL errors */
static uint32_t s_gl_err_first;

/* ---- GL state shadow ----
 * vitaGL does real work for most state calls (shader selection, uniform uploads), and the draw path set every
 * state on every draw (~450 a frame: ~18 ms on the Vita, journal 6). Each call goes through here and reaches GL
 * only when the value changed. sh_reset() forgets everything: called after code that sets GL state directly
 * (clear, gamma pass, init). */
enum { C_DEPTH, C_BLEND, C_ALPHA, C_CULL, C_FOG, C_LIGHTING, C_NORMALIZE, C_SCISSOR, C_COLMAT, C_TEX0, C_TEX1, C_COUNT };
static const GLenum k_caps[C_COUNT] = {GL_DEPTH_TEST, GL_BLEND, GL_ALPHA_TEST, GL_CULL_FACE, GL_FOG, GL_LIGHTING,
                                       GL_NORMALIZE, GL_SCISSOR_TEST, GL_COLOR_MATERIAL, GL_TEXTURE_2D, GL_TEXTURE_2D};
static struct {
    int8_t cap[C_COUNT];
    int active;                       /* glActiveTexture unit */
    GLuint bound[2];
    uint32_t env[2][8];               /* texture stage setup the unit's combiner holds */
    uint32_t depthfunc, depthmask, blend[2], alpha[2], cull[2], colormask, fog[5], vp[6], sc[4];
    uint32_t arrays;                  /* client arrays set up by the draw path */
    int white;                        /* glColor4f(1,1,1,1) current */
    int xf_rhw; uint32_t xf_vp[4]; float xf_p[16], xf_v[16], xf_w[16];
} S;
static void sh_reset(void) { memset(&S, 0xFF, sizeof S); }
static inline void sh_cap(int c, int on) {
    if (S.cap[c] == on) return;
    S.cap[c] = (int8_t)on;
    if (on) glEnable(k_caps[c]); else glDisable(k_caps[c]);
}
static inline void sh_active(int u) { if (S.active != u) { S.active = u; glActiveTexture(GL_TEXTURE0 + (GLenum)u); } }
#define SH_SET2(f, a, b, call) do { if ((f)[0] != (uint32_t)(a) || (f)[1] != (uint32_t)(b)) { (f)[0] = (uint32_t)(a); (f)[1] = (uint32_t)(b); call; } } while (0)

/* Where the draw lands, computed on the CPU from the D3D matrices (pos * World * View * Proj, D3D clip
 * rules: -w<=x,y<=w, 0<=z<=w). Tells "the geometry is off screen" apart from "the GPU path loses it". */
static void clip_check(const uint8_t *pos, uint32_t stride, uint32_t n, int rhw) {
    int inside = 0, behind = 1;
    uint32_t step = n > 32 ? n / 32 : 1;
    const float *W = T->world, *V = T->view, *P = T->proj;
    for (uint32_t i = 0; i < n; i += step) {
        float v[3];
        memcpy(v, pos + (size_t)i * stride, sizeof v);
        float c[4];
        if (rhw) {
            float X = (float)R->viewport[0], Y = (float)R->viewport[1], Wd = (float)R->viewport[2], H = (float)R->viewport[3];
            int in = v[0] >= X && v[0] <= X + Wd && v[1] >= Y && v[1] <= Y + H;
            inside |= in; behind = 0;
            if (in) break;
            continue;
        }
        float a[4] = {v[0], v[1], v[2], 1.0f}, b[4], d[4];
        for (int k = 0; k < 4; k++) b[k] = a[0] * W[k] + a[1] * W[4 + k] + a[2] * W[8 + k] + a[3] * W[12 + k];
        for (int k = 0; k < 4; k++) d[k] = b[0] * V[k] + b[1] * V[4 + k] + b[2] * V[8 + k] + b[3] * V[12 + k];
        for (int k = 0; k < 4; k++) c[k] = d[0] * P[k] + d[1] * P[4 + k] + d[2] * P[8 + k] + d[3] * P[12 + k];
        if (c[3] > 0) behind = 0;
        int o[6] = {c[0] < -c[3], c[0] > c[3], c[1] < -c[3], c[1] > c[3], c[2] < 0, c[2] > c[3]};
        int in = 1;
        for (int k = 0; k < 6; k++) if (o[k]) in = 0;
        if (in) { inside = 1; break; }
    }
    if (inside) g_gl_vis[0]++;
    else if (behind) g_gl_vis[2]++;
    else g_gl_vis[1]++;
}

/* The game's gamma ramp (SetGammaRamp: the PC version brightens its picture with it, about x2 with
 * mid-grey already white). Applied at the end of the frame as one full-screen blend pass:
 * colour * f = colour * (f - 1) + colour (GL_DST_COLOR, GL_ONE), f taken from the ramp's slope near the dark end
 * where it is not clipped. The GPU is nearly idle (journal: 0.2 ms per frame), so this costs ~nothing. */
void d3d_gl_apply_gamma(void) {
    extern uint16_t g_d3d_gamma[3][256];
    extern int g_d3d_gamma_set;
    if (!s_ready || !g_d3d_gamma_set) return;
    float f[3];
    for (int c = 0; c < 3; c++) {
        /* slope over the first quarter (input 0..64), relative to the identity ramp */
        f[c] = g_d3d_gamma[c][64] / (64.0f * 257.0f);
        if (f[c] < 0.25f) f[c] = 0.25f;
        if (f[c] > 4.0f) f[c] = 4.0f;
    }
    if (fabsf(f[0] - 1) < 0.02f && fabsf(f[1] - 1) < 0.02f && fabsf(f[2] - 1) < 0.02f) return;
    static const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glViewport(0, 0, s_rt_w, s_rt_h);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST); glDisable(GL_FOG); glDisable(GL_LIGHTING);
    glColorMask(1, 1, 1, 0);
    for (int t = 1; t >= 0; t--) { glActiveTexture(GL_TEXTURE0 + t); glDisable(GL_TEXTURE_2D); CUBE_ENABLE(glDisable); }
    for (int t = 1; t >= 0; t--) { glClientActiveTexture(GL_TEXTURE0 + t); glDisableClientState(GL_TEXTURE_COORD_ARRAY); }
    glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_NORMAL_ARRAY);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, quad);
    glEnable(GL_BLEND);
    for (int pass = 0; pass < 2; pass++) {             /* up to x4: two doublings */
        float g[3];
        int any = 0;
        for (int c = 0; c < 3; c++) {
            if (f[c] >= 1) { g[c] = f[c] > 2 ? 1.0f : f[c] - 1.0f; f[c] = f[c] > 2 ? f[c] / 2 : 1.0f; }
            else { g[c] = 0; }
            if (g[c] > 0.001f) any = 1;
        }
        if (!any) break;
        glBlendFunc(GL_DST_COLOR, GL_ONE);
        glColor4f(g[0], g[1], g[2], 1);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if (f[0] < 1 || f[1] < 1 || f[2] < 1) {            /* darkening ramp */
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);
        glColor4f(f[0] < 1 ? f[0] : 1, f[1] < 1 ? f[1] : 1, f[2] < 1 ? f[2] : 1, 1);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glColorMask(1, 1, 1, 1);
    glColor4f(1, 1, 1, 1);
    sh_reset();
}

/* Once per frame, before the flip: GL errors; on a few frames, what the screen holds (read back). */
void d3d_gl_frame_check(uint32_t frame) {
    for (GLenum e; (e = glGetError()) != GL_NO_ERROR;) { if (!g_gl_vis[3]++) s_gl_err_first = e; }
    if (frame != 30 && frame != 90 && frame != 200 && frame != 400 && frame != 800 && frame % 1800 != 0) return;
    if (!s_ready) return;
    static uint8_t *px;
    if (!px) px = malloc((size_t)s_rt_w * s_rt_h * 4);
    if (!px) return;
    glReadPixels(0, 0, s_rt_w, s_rt_h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    uint64_t sum[3] = {0, 0, 0}, lit = 0, n = (uint64_t)s_rt_w * s_rt_h;
    for (uint64_t i = 0; i < n; i++) {
        const uint8_t *q = px + 4 * i;
        sum[0] += q[0]; sum[1] += q[1]; sum[2] += q[2];
        if (q[0] + q[1] + q[2] > 24) lit++;
    }
    if (getenv("PMW2_DUMP")) {                     /* raw RGBA, bottom row first, for numeric checks */
        char name[64], path[512];
        snprintf(name, sizeof name, "frame_%u_%dx%d.rgba", frame, s_rt_w, s_rt_h);
        host_os_data_path(name, path, sizeof path);
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(px, 4, (size_t)n, f); fclose(f); }
    }
    host_log("    screen (frame %u): %.1f%% of pixels not black, average colour %u,%u,%u; GL errors so far %u (first 0x%X)",
             frame, 100.0 * (double)lit / (double)n, (unsigned)(sum[0] / n), (unsigned)(sum[1] / n), (unsigned)(sum[2] / n),
             g_gl_vis[3], s_gl_err_first);
}

/* ---- textures ---- */
typedef struct { GLuint id; uint32_t version; uint32_t samp; int kind; uint32_t levels; } GLTex;   /* samp: sampler state the GL texture holds */
static GLTex s_tex[D3D_MAX_RES];

static inline uint32_t argb_to_rgba(uint32_t c) {   /* D3DCOLOR (bytes B,G,R,A) -> bytes R,G,B,A */
    return (c & 0xFF00FF00u) | ((c >> 16) & 0xFFu) | ((c & 0xFFu) << 16);
}
static uint8_t *s_conv;
static size_t s_conv_size;
static uint8_t *conv_buf(size_t n) {
    if (n > s_conv_size) { s_conv = realloc(s_conv, n); s_conv_size = n; }
    return s_conv;
}
#define FMT_DXT1 0x31545844u
#define FMT_DXT3 0x33545844u
#define FMT_DXT5 0x35545844u

/* DXT block decoding (Vita: compressed textures are decoded so vitaGL can build their mipmaps itself) */
static uint32_t rgb565(uint32_t c) {
    uint32_t R = (c >> 11) & 31, G = (c >> 5) & 63, B = c & 31;
    return (R << 3 | R >> 2) | (G << 2 | G >> 4) << 8 | (B << 3 | B >> 2) << 16;
}
static void dxt_decode(const uint8_t *src, uint32_t w, uint32_t h, uint32_t fmt, uint32_t *dst) {
    uint32_t bs = fmt == FMT_DXT1 ? 8u : 16u;
    for (uint32_t by = 0; by < (h + 3) / 4; by++)
        for (uint32_t bx = 0; bx < (w + 3) / 4; bx++, src += bs) {
            const uint8_t *cb = src + (bs - 8);
            uint32_t c0 = cb[0] | cb[1] << 8, c1 = cb[2] | cb[3] << 8, bits = cb[4] | cb[5] << 8 | cb[6] << 16 | (uint32_t)cb[7] << 24;
            uint32_t pal[4], p0 = rgb565(c0), p1 = rgb565(c1);
            pal[0] = p0 | 0xFF000000u; pal[1] = p1 | 0xFF000000u;
            uint32_t r0 = p0 & 255, g0 = (p0 >> 8) & 255, b0 = p0 >> 16, r1 = p1 & 255, g1 = (p1 >> 8) & 255, b1 = p1 >> 16;
            if (c0 > c1 || fmt != FMT_DXT1) {
                pal[2] = ((2 * r0 + r1) / 3) | ((2 * g0 + g1) / 3) << 8 | ((2 * b0 + b1) / 3) << 16 | 0xFF000000u;
                pal[3] = ((r0 + 2 * r1) / 3) | ((g0 + 2 * g1) / 3) << 8 | ((b0 + 2 * b1) / 3) << 16 | 0xFF000000u;
            } else {
                pal[2] = ((r0 + r1) / 2) | ((g0 + g1) / 2) << 8 | ((b0 + b1) / 2) << 16 | 0xFF000000u;
                pal[3] = 0;                                                     /* DXT1 transparent black */
            }
            uint8_t a[16];
            if (fmt == FMT_DXT3) {
                for (int i = 0; i < 16; i++) a[i] = (uint8_t)(((src[i / 2] >> (4 * (i & 1))) & 15) * 17);
            } else if (fmt == FMT_DXT5) {
                uint32_t a0 = src[0], a1 = src[1], ap[8];
                ap[0] = a0; ap[1] = a1;
                if (a0 > a1) for (int i = 1; i < 7; i++) ap[i + 1] = ((7 - i) * a0 + i * a1) / 7;
                else { for (int i = 1; i < 5; i++) ap[i + 1] = ((5 - i) * a0 + i * a1) / 5; ap[6] = 0; ap[7] = 255; }
                uint64_t ab = 0;
                for (int i = 0; i < 6; i++) ab |= (uint64_t)src[2 + i] << (8 * i);
                for (int i = 0; i < 16; i++) a[i] = (uint8_t)ap[(ab >> (3 * i)) & 7];
            }
            for (uint32_t y = 0; y < 4; y++)
                for (uint32_t x = 0; x < 4; x++) {
                    uint32_t px = bx * 4 + x, py = by * 4 + y;
                    if (px >= w || py >= h) continue;
                    int i = (int)(y * 4 + x);
                    uint32_t c = pal[(bits >> (2 * i)) & 3];
                    if (fmt != FMT_DXT1) c = (c & 0x00FFFFFFu) | (uint32_t)a[i] << 24;
                    dst[py * w + px] = c;
                }
        }
}

static void upload_level(const D3DRes *r, int target, int level, const uint8_t *src) {
    uint32_t w = r->lw[level], h = r->lh[level], pitch = r->pitch[level];
#ifdef __vita__
    if (r->fmt == FMT_DXT1 || r->fmt == FMT_DXT3 || r->fmt == FMT_DXT5) {
        uint32_t *dst = (uint32_t *)conv_buf((size_t)w * h * 4);
        dxt_decode(src, w, h, r->fmt, dst);
        glTexImage2D(target, level, GL_RGBA, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        return;
    }
#endif
    if (r->fmt == FMT_DXT1 || r->fmt == FMT_DXT3 || r->fmt == FMT_DXT5) {
        GLenum f = r->fmt == FMT_DXT1 ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
                 : r->fmt == FMT_DXT3 ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        glCompressedTexImage2D(target, level, f, (GLsizei)w, (GLsizei)h, 0, (GLsizei)r->lsize[level], src);
        return;
    }
    uint32_t *dst = (uint32_t *)conv_buf((size_t)w * h * 4);
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = src + (size_t)y * pitch;
        uint32_t *o = dst + (size_t)y * w;
        switch (r->fmt) {
        case 21: for (uint32_t x = 0; x < w; x++) o[x] = argb_to_rgba(((const uint32_t *)row)[x]); break;
        case 22: for (uint32_t x = 0; x < w; x++) o[x] = argb_to_rgba(((const uint32_t *)row)[x]) | 0xFF000000u; break;
        case 23: for (uint32_t x = 0; x < w; x++) {
                     uint32_t p = ((const uint16_t *)row)[x], R = (p >> 11) & 31, G = (p >> 5) & 63, B = p & 31;
                     o[x] = (R << 3 | R >> 2) | (G << 2 | G >> 4) << 8 | (B << 3 | B >> 2) << 16 | 0xFF000000u;
                 } break;
        case 24: case 25: for (uint32_t x = 0; x < w; x++) {
                     uint32_t p = ((const uint16_t *)row)[x], R = (p >> 10) & 31, G = (p >> 5) & 31, B = p & 31;
                     uint32_t A = r->fmt == 25 ? ((p & 0x8000u) ? 255u : 0u) : 255u;
                     o[x] = (R << 3 | R >> 2) | (G << 3 | G >> 2) << 8 | (B << 3 | B >> 2) << 16 | A << 24;
                 } break;
        case 26: for (uint32_t x = 0; x < w; x++) {
                     uint32_t p = ((const uint16_t *)row)[x];
                     o[x] = ((p >> 8) & 15) * 17u | (((p >> 4) & 15) * 17u) << 8 | ((p & 15) * 17u) << 16 | ((p >> 12) * 17u) << 24;
                 } break;
        case 28: for (uint32_t x = 0; x < w; x++) o[x] = 0x00FFFFFFu | (uint32_t)row[x] << 24; break;
        case 50: for (uint32_t x = 0; x < w; x++) o[x] = row[x] * 0x010101u | 0xFF000000u; break;
        case 51: for (uint32_t x = 0; x < w; x++) o[x] = row[2 * x] * 0x010101u | (uint32_t)row[2 * x + 1] << 24; break;
        default:
            for (uint32_t x = 0; x < w; x++) o[x] = 0xFFFF00FFu;
            if (!s_unsupported_logged[0]++) host_log("[GPU-bound: texture format] format %u not converted (drawn magenta)", r->fmt);
        }
    }
    glTexImage2D(target, level, GL_RGBA, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
}
static uint64_t s_upload_bytes;
/* Mip levels given to GL. vitaGL: only level 0. Uploading the smaller levels one by one makes vitaGL resize
 * the texture's memory with its own size rules (power-of-two, 4x4 blocks), which wrote past the allocation
 * and broke its video-memory heap (Vita crash, journal 2: reads at 0xD8D8D8DC inside the mspace code). */
static uint32_t tex_levels(const D3DRes *r) {     /* levels uploaded */
#ifdef __vita__
    (void)r;
    return 1;
#else
    return r->levels;
#endif
}
static uint32_t tex_sample_levels(const GLTex *r) {   /* levels the sampler sees (Vita: glGenerateMipmap) */
#ifdef __vita__
    return r->kind == RES_CUBE ? 1 : r->levels;
#else
    return r->levels;
#endif
}
/* Textures reach the renderer as commands with a copy of their data (CMD_TEX, recorded by the draw that first
 * uses a new version): the render thread never reads the game's texture memory, which the game frees and
 * reuses while loading a level (journal 12: the threaded renderer crashed when a level started). */
static GLuint texture_for(uint32_t idx1) { return idx1 ? s_tex[idx1 - 1].id : 0; }
static void exec_texture(int i, const D3DRes *r, const uint32_t *off, const uint8_t *base) {
    GLTex *t = &s_tex[i];
    if (!t->id) { glGenTextures(1, &t->id); t->samp = 0xFFFFFFFFu; }
    S.bound[0] = S.bound[1] = 0xFFFFFFFFu;
    t->kind = r->kind; t->levels = r->levels;
    if (r->kind == RES_CUBE) {
        glBindTexture(GL_TEXTURE_CUBE_MAP, t->id);
        for (int f = 0; f < 6; f++)
            for (uint32_t l = 0; l < tex_levels(r); l++)
                if (off[f * D3D_MAX_LEVELS + (int)l]) upload_level(r, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, (int)l, base + off[f * D3D_MAX_LEVELS + (int)l]);
    } else {
        glBindTexture(GL_TEXTURE_2D, t->id);
        for (uint32_t l = 0; l < tex_levels(r); l++)
            if (off[l]) { upload_level(r, GL_TEXTURE_2D, (int)l, base + off[l]); s_upload_bytes += r->lsize[l]; }
#ifdef __vita__
        if (r->levels > 1) glGenerateMipmap(GL_TEXTURE_2D);
#endif
#ifdef GL_TEXTURE_MAX_LEVEL
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)tex_levels(r) - 1);
#endif
    }
}
static void release_texture_now(int i) {
    if (s_tex[i].id) { glDeleteTextures(1, &s_tex[i].id); s_tex[i].id = 0; S.bound[0] = S.bound[1] = 0xFFFFFFFFu; }
}

/* ---- vertex layout (FVF or declaration) ---- */
enum { A_POS, A_NORMAL, A_COLOR0, A_COLOR1, A_TEX0, A_COUNT = A_TEX0 + 8 };
typedef struct { int present, stream; uint32_t offset, type; } Attr;   /* type: D3DDECLTYPE */
typedef struct { Attr a[A_COUNT]; int rhw; } Layout;

static void layout_fvf(uint32_t fvf, Layout *L) {
    memset(L, 0, sizeof *L);
    uint32_t off = 0, pos = fvf & 0x400E;
    L->a[A_POS].present = 1;
    if (pos == 0x4) { L->rhw = 1; L->a[A_POS].type = 3; off = 16; }
    else if (pos == 0x4002) { L->a[A_POS].type = 3; off = 16; }
    else {
        L->a[A_POS].type = 2; off = 12;
        if (pos >= 0x6 && pos <= 0xE) off += 4u * ((pos - 0x4) / 2u);       /* blend weights (ignored) */
    }
    if (fvf & 0x10) { L->a[A_NORMAL] = (Attr){1, 0, off, 2}; off += 12; }
    if (fvf & 0x20) off += 4;
    if (fvf & 0x40) { L->a[A_COLOR0] = (Attr){1, 0, off, 4}; off += 4; }
    if (fvf & 0x80) { L->a[A_COLOR1] = (Attr){1, 0, off, 4}; off += 4; }
    uint32_t n = (fvf >> 8) & 0xF;
    for (uint32_t t = 0; t < n && t < 8; t++) {
        uint32_t f = (fvf >> (16 + 2 * t)) & 3, comps = f == 0 ? 2 : f == 1 ? 3 : f == 2 ? 4 : 1;
        L->a[A_TEX0 + t] = (Attr){1, 0, off, comps - 1};
        off += 4 * comps;
    }
}
static void layout_decl(uint32_t decl_idx1, Layout *L) {
    memset(L, 0, sizeof *L);
    D3DRes *r = &g_d3d_res[decl_idx1 - 1];
    for (uint32_t e = r->data;; e += 8) {
        uint32_t stream = MEM16(e);
        if (stream == 0xFF) break;
        uint32_t off = MEM16(e + 2), type = MEM8(e + 4), usage = MEM8(e + 6), ui = MEM8(e + 7);
        int k = -1;
        if (usage == 0 && ui == 0) k = A_POS;
        else if (usage == 9) { k = A_POS; L->rhw = 1; }
        else if (usage == 3 && ui == 0) k = A_NORMAL;
        else if (usage == 10) k = ui == 0 ? A_COLOR0 : ui == 1 ? A_COLOR1 : -1;
        else if (usage == 5 && ui < 8) k = A_TEX0 + (int)ui;
        if (k >= 0) L->a[k] = (Attr){1, (int)stream, off, type};
    }
}
static void read_attr(const uint8_t *p, uint32_t type, float out[4]) {
    out[0] = out[1] = out[2] = 0.0f; out[3] = 1.0f;
    switch (type) {
    case 0: case 1: case 2: case 3: memcpy(out, p, 4u * (type + 1u)); break;
    case 4: { uint32_t c; memcpy(&c, p, 4); out[0] = ((c >> 16) & 255) / 255.0f; out[1] = ((c >> 8) & 255) / 255.0f;
              out[2] = (c & 255) / 255.0f; out[3] = (c >> 24) / 255.0f; } break;
    case 5: for (int i = 0; i < 4; i++) out[i] = p[i]; break;
    case 8: for (int i = 0; i < 4; i++) out[i] = p[i] / 255.0f; break;
    case 6: case 7: { int16_t s[4]; memcpy(s, p, type == 6 ? 4 : 8); for (int i = 0; i < (type == 6 ? 2 : 4); i++) out[i] = s[i]; } break;
    case 9: case 10: { int16_t s[4]; memcpy(s, p, type == 9 ? 4 : 8); for (int i = 0; i < (type == 9 ? 2 : 4); i++) out[i] = s[i] / 32767.0f; } break;
    default: break;
    }
}
static uint32_t read_color(const uint8_t *p, uint32_t type) {
    if (type == 4) { uint32_t c; memcpy(&c, p, 4); return argb_to_rgba(c); }
    float f[4]; read_attr(p, type, f);
    uint32_t o = 0;
    for (int i = 0; i < 4; i++) { float v = f[i] < 0 ? 0 : f[i] > 1 ? 1 : f[i]; o |= (uint32_t)(v * 255.0f + 0.5f) << (8 * i); }
    return o;
}

typedef struct { float pos[3]; uint32_t c0; float t[2][2]; } CV;      /* 32 bytes: what GL draws */
static CV *s_vtx;
static float *s_nrm;                 /* normals and COLOR1, for CPU lighting only */
static uint32_t *s_c1;
static uint32_t s_vtx_cap;
static uint16_t *s_idx;
static uint32_t s_idx_cap;

/* ---- Direct3D fixed-function vertex lighting, on the CPU ----
 * The lit result goes into the vertex colour and GL draws without lighting. vitaGL's lighting differs from
 * D3D's (materials kept with the immediate-mode vertex state, colour-material rules) and drew the game's lit
 * models black on the Vita; computing D3D's own equation here gives the same picture on every GPU.
 * Done in view space: P = pos * World * View, N = normal * (World * View), lights moved to view space. */
/* Row-vector matrix product, with non-overlapping inputs and output.
 * The NEON path and FPSCR check are adapted from UG1VITA's multiplyFast. */
static void mat_mul(const float *a, const float *b, float *out) {
#if defined(__ARM_NEON)
    uint32_t fpscr;
    __asm__ volatile ("vmrs %0, fpscr" : "=r"(fpscr));
    /* NEON flushes subnormals, uses the default NaN and rounds to nearest. */
    const uint32_t modes = 0x03c00000u, run_fast = 0x03000000u;
    if ((fpscr & modes) == run_fast) {
        const float32x4_t b0 = vld1q_f32(b), b1 = vld1q_f32(b + 4);
        const float32x4_t b2 = vld1q_f32(b + 8), b3 = vld1q_f32(b + 12);
        for (int i = 0; i < 4; i++) {
            const float *row = a + 4 * i;
            float32x4_t sum = vmulq_n_f32(b0, row[0]);
            sum = vaddq_f32(sum, vmulq_n_f32(b1, row[1]));
            sum = vaddq_f32(sum, vmulq_n_f32(b2, row[2]));
            sum = vaddq_f32(sum, vmulq_n_f32(b3, row[3]));
            vst1q_f32(out + 4 * i, sum);
        }
        return;
    }
#endif
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
}
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline void rgba_f(uint32_t c, float o[4]) { o[0] = (c & 255) / 255.0f; o[1] = ((c >> 8) & 255) / 255.0f; o[2] = ((c >> 16) & 255) / 255.0f; o[3] = (c >> 24) / 255.0f; }
static int prepare_view_lights(LightV L[8]) {
    const float *V = T->view;
    int nl = 0;
    for (int i = 0; i < 8; i++) {
        if (!RL->light_on[i]) continue;
        const float *l = (const float *)RL->light[i];
        LightV *o = &L[nl++];
        o->type = (int)RL->light[i][0];
        memcpy(o->dif, l + 1, 16); memcpy(o->spe, l + 5, 16); memcpy(o->amb, l + 9, 16);
        if (o->type != 3) {
            for (int k = 0; k < 3; k++)
                o->pos[k] = l[13] * V[k] + l[14] * V[4 + k] + l[15] * V[8 + k] + V[12 + k];
            o->range = l[19]; o->a0 = l[21]; o->a1 = l[22]; o->a2 = l[23];
        }
        if (o->type == 2 || o->type == 3) {
            for (int k = 0; k < 3; k++)
                o->dir[k] = l[16] * V[k] + l[17] * V[4 + k] + l[18] * V[8 + k];
            float dl = sqrtf(o->dir[0] * o->dir[0] + o->dir[1] * o->dir[1] + o->dir[2] * o->dir[2]);
            if (dl > 0) for (int k = 0; k < 3; k++) o->dir[k] /= dl;
        }
        if (o->type == 2) {
            o->falloff = l[20];
            o->cos_th = cosf(l[24] * 0.5f); o->cos_ph = cosf(l[25] * 0.5f);
        }
    }
    return nl;
}

static void light_vertices(CV *v, const float *nrm, const uint32_t *c1a, uint32_t n,
                           int has_c0, int has_c1, const float *WV) {
    const uint32_t *rs = R->rs;
    LightV L[8];
    int nl = prepare_view_lights(L);
    const float *m = M->material;                 /* Diffuse, Ambient, Specular, Emissive, Power */
    float gamb[4]; rgba_f(argb_to_rgba(rs[139]), gamb);
    int cv = rs[141] != 0, spec_on = rs[29] != 0;
    /* Material sources are fixed for the draw. Unpack only colors the material reads. */
    float c0[4], c1[4];
#define MSRC(src, def) ((cv && (src) == 1 && has_c0) ? c0 : (cv && (src) == 2 && has_c1) ? c1 : (def))
    const float *md = MSRC(rs[145], m), *ma = MSRC(rs[147], m + 4);
    const float *ms = spec_on ? MSRC(rs[146], m + 8) : m + 8, *me = MSRC(rs[148], m + 12);
#undef MSRC
    int use_c0 = md == c0 || ma == c0 || ms == c0 || me == c0;
    int use_c1 = md == c1 || ma == c1 || ms == c1 || me == c1;
    int need_p = spec_on;                            /* view-space position: point/spot lights and specular only */
    for (int j = 0; j < nl; j++) if (L[j].type != 3) need_p = 1;
    for (uint32_t i = 0; i < n; i++) {
        CV *g = &v[i];
        const float *gn = &nrm[3 * i];
        if (use_c0) rgba_f(g->c0, c0);
        if (use_c1) rgba_f(c1a[i], c1);
        float P[3] = {0, 0, 0}, N[3];
        for (int k = 0; k < 3; k++) N[k] = gn[0] * WV[k] + gn[1] * WV[4 + k] + gn[2] * WV[8 + k];
        if (need_p) for (int k = 0; k < 3; k++) P[k] = g->pos[0] * WV[k] + g->pos[1] * WV[4 + k] + g->pos[2] * WV[8 + k] + WV[12 + k];
        float nl2 = N[0] * N[0] + N[1] * N[1] + N[2] * N[2];
        if (nl2 > 0) { float r = 1.0f / sqrtf(nl2); N[0] *= r; N[1] *= r; N[2] *= r; }
        float amb[3] = {gamb[0], gamb[1], gamb[2]}, dif[3] = {0, 0, 0}, spe[3] = {0, 0, 0};
        float E[3];
        int eye_ready = 0;
        for (int j = 0; j < nl; j++) {
            const LightV *l = &L[j];
            float Ld[3], att = 1.0f;
            if (l->type == 3) { Ld[0] = -l->dir[0]; Ld[1] = -l->dir[1]; Ld[2] = -l->dir[2]; }
            else {
                for (int k = 0; k < 3; k++) Ld[k] = l->pos[k] - P[k];
                float d = sqrtf(Ld[0] * Ld[0] + Ld[1] * Ld[1] + Ld[2] * Ld[2]);
                if (d > l->range) continue;
                if (d > 0) { Ld[0] /= d; Ld[1] /= d; Ld[2] /= d; }
                float den = l->a0 + l->a1 * d + l->a2 * d * d;
                att = den > 0 ? 1.0f / den : 1.0f;
                if (l->type == 2) {
                    float rho = -(Ld[0] * l->dir[0] + Ld[1] * l->dir[1] + Ld[2] * l->dir[2]);
                    if (rho <= l->cos_ph) continue;
                    if (rho < l->cos_th) {
                        float t = (rho - l->cos_ph) / (l->cos_th - l->cos_ph);
                        att *= l->falloff == 1.0f ? t : powf(t, l->falloff);
                    }
                }
            }
            for (int k = 0; k < 3; k++) amb[k] += l->amb[k] * att;
            float nd = N[0] * Ld[0] + N[1] * Ld[1] + N[2] * Ld[2];
            if (nd <= 0) continue;
            for (int k = 0; k < 3; k++) dif[k] += l->dif[k] * nd * att;
            if (spec_on) {
                if (!eye_ready) {
                    E[0] = -P[0]; E[1] = -P[1]; E[2] = -P[2];
                    float el = sqrtf(E[0] * E[0] + E[1] * E[1] + E[2] * E[2]);
                    if (el > 0) { E[0] /= el; E[1] /= el; E[2] /= el; }
                    eye_ready = 1;
                }
                float H[3] = {Ld[0] + E[0], Ld[1] + E[1], Ld[2] + E[2]};
                float hl = sqrtf(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]);
                float nh = hl > 0 ? (N[0] * H[0] + N[1] * H[1] + N[2] * H[2]) / hl : 0;
                if (nh > 0) { float sp = powf(nh, m[16]) * att; for (int k = 0; k < 3; k++) spe[k] += l->spe[k] * sp; }
            }
        }
        uint32_t out = 0;
        for (int k = 0; k < 3; k++) {
            float c = me[k] + ma[k] * amb[k] + md[k] * dif[k] + (spec_on ? ms[k] * spe[k] : 0.0f);
            out |= (uint32_t)(clamp01(c) * 255.0f + 0.5f) << (8 * k);
        }
        out |= (uint32_t)(clamp01(md[3]) * 255.0f + 0.5f) << 24;
        g->c0 = out;
    }
}

/* ---- state ---- */
static const GLenum k_cmp[9] = {GL_ALWAYS, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
static GLenum blend_factor(uint32_t b) {
    switch (b) {
    case 1: return GL_ZERO; case 2: return GL_ONE; case 3: return GL_SRC_COLOR; case 4: return GL_ONE_MINUS_SRC_COLOR;
    case 5: case 12: return GL_SRC_ALPHA; case 6: case 13: return GL_ONE_MINUS_SRC_ALPHA; case 7: return GL_DST_ALPHA;
    case 8: return GL_ONE_MINUS_DST_ALPHA; case 9: return GL_DST_COLOR; case 10: return GL_ONE_MINUS_DST_COLOR;
    case 11: return GL_SRC_ALPHA_SATURATE;
    }
    return GL_ONE;
}
static float rsf(int n) { float f; memcpy(&f, &R->rs[n], 4); return f; }
static void color4(uint32_t c, float o[4]) { o[0] = ((c >> 16) & 255) / 255.0f; o[1] = ((c >> 8) & 255) / 255.0f; o[2] = (c & 255) / 255.0f; o[3] = (c >> 24) / 255.0f; }

static void combine_src(GLenum which_src, GLenum which_op, uint32_t arg, int stage, int alpha) {
    GLenum src;
    switch (arg & 0xF) {
    case 0: src = GL_PRIMARY_COLOR; break;                         /* DIFFUSE */
    case 1: src = stage ? GL_PREVIOUS : GL_PRIMARY_COLOR; break;   /* CURRENT */
    case 2: src = GL_TEXTURE; break;
    case 3: src = GL_CONSTANT; break;                              /* TFACTOR */
    default: src = GL_PRIMARY_COLOR; break;                        /* SPECULAR, TEMP: approximated */
    }
    GLenum op;
    if (alpha || (arg & 0x20)) op = (arg & 0x10) ? GL_ONE_MINUS_SRC_ALPHA : GL_SRC_ALPHA;
    else op = (arg & 0x10) ? GL_ONE_MINUS_SRC_COLOR : GL_SRC_COLOR;
    glTexEnvi(GL_TEXTURE_ENV, which_src, (GLint)src);
    glTexEnvi(GL_TEXTURE_ENV, which_op, (GLint)op);
}
/* one D3D texture stage operation -> GL_COMBINE for RGB (alpha=0) or alpha (alpha=1); returns 0 = disabled */
static int setup_combine(int stage, int alpha) {
    uint32_t *ts = R->tss[stage];
    uint32_t op = alpha ? ts[4] : ts[1], a1 = alpha ? ts[5] : ts[2], a2 = alpha ? ts[6] : ts[3];
    GLenum mode = alpha ? GL_COMBINE_ALPHA : GL_COMBINE_RGB;
    GLenum s0 = alpha ? GL_SRC0_ALPHA : GL_SRC0_RGB, s1 = alpha ? GL_SRC1_ALPHA : GL_SRC1_RGB, s2 = alpha ? GL_SRC2_ALPHA : GL_SRC2_RGB;
    GLenum o0 = alpha ? GL_OPERAND0_ALPHA : GL_OPERAND0_RGB, o1 = alpha ? GL_OPERAND1_ALPHA : GL_OPERAND1_RGB, o2 = alpha ? GL_OPERAND2_ALPHA : GL_OPERAND2_RGB;
    GLenum scale = alpha ? GL_ALPHA_SCALE : GL_RGB_SCALE;
    float sc = 1.0f;
    GLenum m = GL_MODULATE;
    if (op <= 1) { glTexEnvi(GL_TEXTURE_ENV, mode, GL_REPLACE); combine_src(s0, o0, 1, stage, alpha); glTexEnvf(GL_TEXTURE_ENV, scale, 1.0f); return 0; }
    switch (op) {
    case 2: m = GL_REPLACE; break;
    case 3: m = GL_REPLACE; a1 = a2; break;
    case 4: m = GL_MODULATE; break;
    case 5: m = GL_MODULATE; sc = 2.0f; break;
    case 6: m = GL_MODULATE; sc = 4.0f; break;
    case 7: m = GL_ADD; break;
    case 8: m = GL_ADD_SIGNED; break;
    case 9: m = GL_ADD_SIGNED; sc = 2.0f; break;
    case 10: m = GL_SUBTRACT; break;
    case 12: case 13: case 14: case 16: m = GL_INTERPOLATE; break;
    default: m = GL_MODULATE; break;
    }
    glTexEnvi(GL_TEXTURE_ENV, mode, (GLint)m);
    combine_src(s0, o0, a1, stage, alpha);
    combine_src(s1, o1, a2, stage, alpha);
    if (m == GL_INTERPOLATE) {
        uint32_t w = op == 12 ? 0u : op == 13 ? 2u : op == 14 ? 3u : 1u;   /* diffuse, texture, factor, current alpha */
        combine_src(s2, o2, w | 0x20u, stage, 1);
    }
    glTexEnvf(GL_TEXTURE_ENV, scale, sc);
    return 1;
}
static void apply_sampler(int s, GLenum target, uint32_t levels, uint32_t *cache) {
    uint32_t *ss = R->ss[s];
    uint32_t key = (ss[1] & 7) | (ss[2] & 7) << 3 | (ss[5] >= 2) << 6 | (ss[6] >= 2) << 7 | (levels > 1 ? ss[7] & 3 : 0) << 8;
    if (*cache == key) return;
    *cache = key;
    GLint wrap[5] = {GL_REPEAT, GL_REPEAT, GL_MIRRORED_REPEAT, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE};
    glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap[ss[1] < 5 ? ss[1] : 0]);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap[ss[2] < 5 ? ss[2] : 0]);
    int mag = ss[5] >= 2, min = ss[6] >= 2, mip = levels > 1 ? (int)ss[7] : 0;
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, mag ? GL_LINEAR : GL_NEAREST);
    GLint mf = mip == 0 ? (min ? GL_LINEAR : GL_NEAREST)
             : mip == 1 ? (min ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST)
                        : (min ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, mf);
}

static int s_stage_tc[2];
static GLuint s_white_tex;
static int apply_stages(void) {
    int n = 0;
    for (int s = 0; s < 2; s++) {
        if (R->tss[s][1] <= 1 || (s > 0 && n < s)) {
            if (S.cap[C_TEX0 + s] != 0) { sh_active(s); sh_cap(C_TEX0 + s, 0); CUBE_ENABLE(glDisable); }
            continue;
        }
        GLuint id = texture_for(M->tex[s]);
        int cube = id && s_tex[M->tex[s] - 1].kind == RES_CUBE;
        /* No texture on the stage: in D3D, D3DTA_TEXTURE then reads opaque white. PMW2's lit models use
         * colour = DIFFUSE, alpha = TEXTURE with no texture; vitaGL read alpha 0 there and the models vanished. */
        int white = !id;
        if (white) id = s_white_tex;
        sh_active(s);
#ifdef __vita__
        sh_cap(C_TEX0 + s, 1);                           /* vitaGL: one enable per unit, the binding picks 2D/cube */
#else
        if (cube) { glEnable(GL_TEXTURE_CUBE_MAP); glDisable(GL_TEXTURE_2D); S.cap[C_TEX0 + s] = 0; }
        else { sh_cap(C_TEX0 + s, 1); glDisable(GL_TEXTURE_CUBE_MAP); }
#endif
        if (S.bound[s] != id) { S.bound[s] = id; glBindTexture(cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, id); }
        if (!white) apply_sampler(s, cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, tex_sample_levels(&s_tex[M->tex[s] - 1]),
                                  &s_tex[M->tex[s] - 1].samp);
        uint32_t *ts = R->tss[s], *e = S.env[s];
        if (e[0] != ts[1] || e[1] != ts[2] || e[2] != ts[3] || e[3] != ts[4] || e[4] != ts[5] || e[5] != ts[6] || e[6] != R->rs[60]) {
            e[0] = ts[1]; e[1] = ts[2]; e[2] = ts[3]; e[3] = ts[4]; e[4] = ts[5]; e[5] = ts[6]; e[6] = R->rs[60];
            float tf[4];
            color4(R->rs[60], tf);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
            glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, tf);
            setup_combine(s, 0);
            setup_combine(s, 1);
        }
        s_stage_tc[s] = (int)(R->tss[s][11] & 7u);
        n = s + 1;
    }
    return n;
}

#ifndef GL_SPOT_CUTOFF
#define GL_SPOT_DIRECTION 0x1204
#define GL_SPOT_EXPONENT 0x1205
#define GL_SPOT_CUTOFF 0x1206
#define NO_SPOT 1
#endif
static void light1(GLenum l, GLenum p, float v) {
#ifdef NO_SPOT
    if (p == GL_SPOT_CUTOFF || p == GL_SPOT_EXPONENT) return;    /* vitaGL: no spot lights */
#endif
    glLightfv(l, p, &v);
}
static void apply_lights(void) {
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(T->view);                              /* lights are given in world space */
    S.xf_rhw = -1;
    for (int i = 0; i < 8; i++) {
        GLenum L = GL_LIGHT0 + (GLenum)i;
        if (!RL->light_on[i]) { glDisable(L); continue; }
        glEnable(L);
        const float *l = (const float *)RL->light[i];
        uint32_t type = RL->light[i][0];
        glLightfv(L, GL_DIFFUSE, l + 1);
        glLightfv(L, GL_SPECULAR, l + 5);
        glLightfv(L, GL_AMBIENT, l + 9);
        if (type == 3) {                                      /* directional */
            float d[4] = {-l[16], -l[17], -l[18], 0.0f};
            glLightfv(L, GL_POSITION, d);
            light1(L, GL_CONSTANT_ATTENUATION, 1.0f);
            light1(L, GL_LINEAR_ATTENUATION, 0.0f);
            light1(L, GL_QUADRATIC_ATTENUATION, 0.0f);
            light1(L, GL_SPOT_CUTOFF, 180.0f);
        } else {
            float p[4] = {l[13], l[14], l[15], 1.0f};
            glLightfv(L, GL_POSITION, p);
            light1(L, GL_CONSTANT_ATTENUATION, l[21]);
            light1(L, GL_LINEAR_ATTENUATION, l[22]);
            light1(L, GL_QUADRATIC_ATTENUATION, l[23]);
            if (type == 2) {
                #ifndef NO_SPOT
                glLightfv(L, GL_SPOT_DIRECTION, l + 16);
#endif
                light1(L, GL_SPOT_CUTOFF, l[25] * 0.5f * 57.29578f);
                light1(L, GL_SPOT_EXPONENT, l[20]);
            } else light1(L, GL_SPOT_CUTOFF, 180.0f);
        }
    }
}

static void apply_state(int lit, int has_color) {
    uint32_t *rs = R->rs;
    sh_cap(C_DEPTH, rs[7] != 0);
    if (rs[7]) { uint32_t f = rs[23] < 9 ? rs[23] : 8; if (S.depthfunc != f) { S.depthfunc = f; glDepthFunc(k_cmp[f]); } }
    if (S.depthmask != (rs[14] != 0)) { S.depthmask = rs[14] != 0; glDepthMask(rs[14] ? GL_TRUE : GL_FALSE); }
    sh_cap(C_BLEND, rs[27] != 0);
    if (rs[27]) SH_SET2(S.blend, rs[19], rs[20], glBlendFunc(blend_factor(rs[19]), blend_factor(rs[20])));
    sh_cap(C_ALPHA, rs[15] != 0);
    if (rs[15]) SH_SET2(S.alpha, rs[25], rs[24] & 255, glAlphaFunc(k_cmp[rs[25] < 9 ? rs[25] : 8], (float)(rs[24] & 255) / 255.0f));
    sh_cap(C_CULL, rs[22] != 1);
    if (rs[22] != 1) SH_SET2(S.cull, rs[22] == 3, 0, (glFrontFace(GL_CW), glCullFace(rs[22] == 3 ? GL_BACK : GL_FRONT)));
    uint32_t cw = rs[168] & 15;
    if (S.colormask != cw) { S.colormask = cw; glColorMask(cw & 1, (cw >> 1) & 1, (cw >> 2) & 1, (cw >> 3) & 1); }
    sh_cap(C_FOG, rs[28] != 0);
    if (rs[28]) {
        uint32_t mode = rs[35] ? rs[35] : rs[140];
        if (S.fog[0] != rs[34] || S.fog[1] != mode || S.fog[2] != rs[36] || S.fog[3] != rs[37] || S.fog[4] != rs[38]) {
            S.fog[0] = rs[34]; S.fog[1] = mode; S.fog[2] = rs[36]; S.fog[3] = rs[37]; S.fog[4] = rs[38];
            float fc[4]; color4(rs[34], fc);
            glFogfv(GL_FOG_COLOR, fc);
            if (mode == 3 || mode == 0) { glFogi(GL_FOG_MODE, GL_LINEAR); glFogf(GL_FOG_START, rsf(36)); glFogf(GL_FOG_END, rsf(37)); }
            else { glFogi(GL_FOG_MODE, mode == 1 ? GL_EXP : GL_EXP2); glFogf(GL_FOG_DENSITY, rsf(38)); }
        }
    }
    if (lit) {
        sh_cap(C_LIGHTING, 1);
        float amb[4]; color4(rs[139], amb);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
        const float *m = M->material;           /* Diffuse, Ambient, Specular, Emissive, Power */
        int cv = rs[141] && has_color;
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, m);
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, m + 4);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, rs[29] ? m + 8 : (const float[4]){0, 0, 0, 1});
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, m + 12);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, m[16] > 128.0f ? 128.0f : m[16]);
        if (cv && rs[145] == 1) { sh_cap(C_COLMAT, 1); glColorMaterial(GL_FRONT_AND_BACK, rs[147] == 1 ? GL_AMBIENT_AND_DIFFUSE : GL_DIFFUSE); }
        else if (cv && rs[147] == 1) { sh_cap(C_COLMAT, 1); glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT); }
        else sh_cap(C_COLMAT, 0);
        apply_lights();
    } else sh_cap(C_LIGHTING, 0);
    sh_cap(C_NORMALIZE, rs[143] != 0);
}

static void apply_viewport(void) {
    uint32_t *v = R->viewport;
    float mn, mx;
    memcpy(&mn, &v[4], 4); memcpy(&mx, &v[5], 4);
    if (memcmp(S.vp, v, 24)) {
        memcpy(S.vp, v, 24);
        glViewport((GLint)v[0], s_rt_h - (GLint)v[1] - (GLint)v[3], (GLsizei)v[2], (GLsizei)v[3]);
        glDepthRange(mn, mx);
    }
    sh_cap(C_SCISSOR, R->rs[174] != 0);
    if (R->rs[174]) {                                 /* SCISSORTESTENABLE */
        int32_t *s = R->scissor;
        if (memcmp(S.sc, s, 16)) { memcpy(S.sc, s, 16); glScissor(s[0], s_rt_h - s[3], s[2] - s[0], s[3] - s[1]); }
    }
}

static void apply_transforms(int rhw) {
    if (rhw) {
        if (S.xf_rhw == 1 && !memcmp(S.xf_vp, R->viewport, 16)) return;
        S.xf_rhw = 1; memcpy(S.xf_vp, R->viewport, 16);
    } else {
        if (S.xf_rhw == 0 && !memcmp(S.xf_p, T->proj, 64) && !memcmp(S.xf_v, T->view, 64) && !memcmp(S.xf_w, T->world, 64)) return;
        S.xf_rhw = 0; memcpy(S.xf_p, T->proj, 64); memcpy(S.xf_v, T->view, 64); memcpy(S.xf_w, T->world, 64);
    }
    glMatrixMode(GL_PROJECTION);
    if (rhw) {
        /* screen-space vertices: x,y in pixels of the viewport's render target, z 0..1 */
        float W = (float)R->viewport[2], H = (float)R->viewport[3], X = (float)R->viewport[0], Y = (float)R->viewport[1];
        float m[16] = {2.0f / W, 0, 0, 0, 0, -2.0f / H, 0, 0, 0, 0, 2.0f, 0,
                       -1.0f - 2.0f * X / W, 1.0f + 2.0f * Y / H, -1.0f, 1.0f};
        glLoadMatrixf(m);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
    } else {
        static const float zfix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 0, 0, 0, -1, 1};
        glLoadMatrixf(zfix);
        glMultMatrixf(T->proj);
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(T->view);
        glMultMatrixf(T->world);
    }
}

static void arena_init(void);
void d3d_gl_init(int w, int h) {
    s_rt_w = w;
    s_rt_h = h;
    s_ready = 1;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    static const uint32_t white[4] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    glGenTextures(1, &s_white_tex);
    glBindTexture(GL_TEXTURE_2D, s_white_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sh_reset();
    arena_init();
}

void d3d_gl_set_targets(void) {
    extern int g_d3d_backbuffer_idx1;
    s_skip_rt = g_d3d.rt[0] != (uint32_t)g_d3d_backbuffer_idx1;
}

static void exec_clear(uint32_t count, const uint8_t *rects, uint32_t flags, uint32_t color, float z, uint32_t stencil) {
    float c[4]; color4(color, c);
    glClearColor(c[0], c[1], c[2], c[3]);
    glClearDepth(z);
    glClearStencil((GLint)stencil);
    glDepthMask(GL_TRUE);
    glColorMask(1, 1, 1, 1);
    GLbitfield b = ((flags & 1) ? GL_COLOR_BUFFER_BIT : 0) | ((flags & 2) ? GL_DEPTH_BUFFER_BIT : 0) | ((flags & 4) ? GL_STENCIL_BUFFER_BIT : 0);
    apply_viewport();
    uint32_t *v = R->viewport;
    glEnable(GL_SCISSOR_TEST);
    if (count) {
        for (uint32_t i = 0; i < count; i++) {
            int32_t r_[4]; memcpy(r_, rects + 16 * i, 16);
            int32_t x1 = r_[0], y1 = r_[1];
            int32_t x2 = r_[2], y2 = r_[3];
            glScissor(x1, s_rt_h - y2, x2 - x1, y2 - y1);
            glClear(b);
        }
    } else {
        glScissor((GLint)v[0], s_rt_h - (GLint)v[1] - (GLint)v[3], (GLsizei)v[2], (GLsizei)v[3]);
        glClear(b);
    }
    glDisable(GL_SCISSOR_TEST);
    sh_reset();
}

static GLenum prim_mode(uint32_t type, uint32_t count, uint32_t *nverts) {
    switch (type) {
    case 1: *nverts = count; return GL_POINTS;
    case 2: *nverts = count * 2; return GL_LINES;
    case 3: *nverts = count + 1; return GL_LINE_STRIP;
    case 4: *nverts = count * 3; return GL_TRIANGLES;
    case 5: *nverts = count + 2; return GL_TRIANGLE_STRIP;
    case 6: *nverts = count + 2; return GL_TRIANGLE_FAN;
    }
    *nverts = 0;
    return GL_TRIANGLES;
}

/* vbase: guest address of vertex 0 of stream 0 (and stride), for UP draws; otherwise the stream bindings */
uint64_t g_gl_draw_ticks;   /* render thread: time executing draws and clears */
uint64_t g_gl_t[D3D_GL_TIMINGS];
static uint64_t s_gl_t[D3D_GL_TIMINGS];
static uint64_t s_tmark;
/* Reading the clock costs 0.7 us on the Vita, 2-3 ms per frame with five reads per draw: time one frame in 8. */
#define TIME_EVERY 8u
static int s_time_frame = 1;
#define TMARK(i) do { if (s_time_frame) { uint64_t n_ = host_os_perf_counter(); s_gl_t[i] += (n_ - s_tmark) * TIME_EVERY; s_tmark = n_; } } while (0)
/* ---- vertex conversion ----
 * PMW2 rewrites nearly every vertex buffer each frame (all are D3DUSAGE_DYNAMIC; a cache of converted buffers
 * got no hits), so every draw is converted. Kept cheap: one compact interleaved vertex (32 bytes), converted
 * attribute by attribute with fast paths for the game's formats (FLOAT3 position, D3DCOLOR, FLOAT2 texcoords),
 * only the texcoord sets the two stages read. On the Vita the result is copied once into GPU-mapped scratch
 * memory and drawn from a buffer object pointing at it (vglBufferData), instead of vitaGL copying each client
 * array per draw (4 copies of the whole interleaved range) and the indices. */
static void conv_pos(CV *o, const uint8_t *src, uint32_t stride, uint32_t n, uint32_t type) {
    if (type == 2 || type == 3) {
        for (uint32_t i = 0; i < n; i++, src += stride) memcpy(o[i].pos, src, 12);
    } else {
        for (uint32_t i = 0; i < n; i++, src += stride) { float f[4]; read_attr(src, type, f); memcpy(o[i].pos, f, 12); }
    }
}
static void conv_color(uint32_t *o, uint32_t ostride_w, const uint8_t *src, uint32_t stride, uint32_t n, uint32_t type) {
    if (type == 4) {
        for (uint32_t i = 0; i < n; i++, src += stride, o += ostride_w) {
            uint32_t c; memcpy(&c, src, 4);
            *o = (c & 0xFF00FF00u) | ((c >> 16) & 0xFFu) | ((c & 0xFFu) << 16);
        }
    } else {
        for (uint32_t i = 0; i < n; i++, src += stride, o += ostride_w) *o = read_color(src, type);
    }
}
static void conv_tex(CV *o, int t, const uint8_t *src, uint32_t stride, uint32_t n, uint32_t type) {
    if (type == 1) {
        for (uint32_t i = 0; i < n; i++, src += stride) memcpy(o[i].t[t], src, 8);
    } else {
        for (uint32_t i = 0; i < n; i++, src += stride) { float f[4]; read_attr(src, type, f); o[i].t[t][0] = f[0]; o[i].t[t][1] = f[1]; }
    }
}
#ifdef __vita__
static GLuint s_scratch_vbo, s_scratch_ibo;
#ifdef PMW2_GPU_VERTICES
uint32_t g_gpu_lit_draws, g_gpu_lit_vertices, g_cpu_lit_draws;
uint32_t g_gpu_native_draws, g_gpu_resident_hits, g_gpu_resident_bytes;
#endif
#endif
typedef struct { uint32_t type, size; } CmdHdr;
enum { CMD_DATA, CMD_STATE, CMD_DRAW, CMD_CLEAR, CMD_RELTEX, CMD_PRESENT, CMD_TEX, CMD_FREE_VERTEX };
typedef struct { CmdHdr h; uint32_t state, material, transforms, lights; Layout L; GLenum mode; uint32_t nv, count, indexed, ifmt, idata; int32_t ioff;
                 uint32_t soff[16], sstride[16], borrowed, visibility_check;
                 uint64_t bounds_serial;
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
                 uint64_t vertex_serial;
                 uint32_t vertex_offset;
#endif
               } CmdDraw;

#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
/* A native D3D stream can be bound directly if the shader's attributes
 * already have the required layout. Missing optional attributes use constants. */
static int native_vertex_layout(const CmdDraw *c, uint32_t tex_set, GpuVertexLayout *layout) {
    const Attr *position = &c->L.a[A_POS];
    unsigned stride = c->sstride[position->stream];
    if (stride == 0 || stride > sizeof(CV) + 16 || stride % 4) return 0;
    const Attr *attrs[] = { position, &c->L.a[A_NORMAL], &c->L.a[A_COLOR0],
                           &c->L.a[A_COLOR1], &c->L.a[A_TEX0 + tex_set] };
    const unsigned types[] = {2, 2, 4, 4, 1};
    const unsigned sizes[] = {12, 12, 4, 4, 8};
    unsigned offsets[5];
    for (unsigned i = 0; i < 5; i++) {
        const Attr *a = attrs[i];
        if (!a->present) {
            if (i < 2) return 0;
            offsets[i] = GPU_MISSING_ATTRIBUTE;
            continue;
        }
        if (a->stream != position->stream || a->type != types[i] ||
            a->offset % 4 || a->offset > stride || sizes[i] > stride - a->offset)
            return 0;
        offsets[i] = a->offset;
    }
    *layout = (GpuVertexLayout){stride, offsets[0], offsets[1], offsets[2], offsets[3], offsets[4], 1};
    return 1;
}

#define RESIDENT_VERTEX_CAPACITY (512u << 10)
#define RESIDENT_VERTEX_ENTRIES 64u
typedef struct {
    uint64_t serial;
    uint32_t offset, size, data_offset;
} ResidentVertex;
static ResidentVertex s_resident_vertices[RESIDENT_VERTEX_ENTRIES];
static ResidentVertex s_recent_vertices[RESIDENT_VERTEX_ENTRIES];
static uint8_t *s_resident_data;
static uint32_t s_resident_used, s_resident_count;
static int s_resident_alloc_failed;

/* Immutable for the life of the renderer: neither a new buffer nor a
 * later unlock can reuse a serial. Never overwrite vertices still in flight. */
static uint8_t *resident_vertex_data(uint64_t serial, uint32_t offset, uint32_t size,
                                     const uint8_t *source) {
    if (!serial || !size || size > RESIDENT_VERTEX_CAPACITY) return NULL;
    for (uint32_t i = 0; i < s_resident_count; i++) {
        const ResidentVertex *entry = &s_resident_vertices[i];
        if (entry->serial == serial && entry->offset == offset && entry->size == size) {
            __atomic_add_fetch(&g_gpu_resident_hits, 1, __ATOMIC_RELAXED);
            return s_resident_data + entry->data_offset;
        }
    }

    uint32_t aligned_size = (size + 15u) & ~15u;
    if (s_resident_count == RESIDENT_VERTEX_ENTRIES || s_resident_alloc_failed ||
        aligned_size > RESIDENT_VERTEX_CAPACITY - s_resident_used) return NULL;
    ResidentVertex *recent = &s_recent_vertices[(serial ^ (offset >> 4) ^ size) % RESIDENT_VERTEX_ENTRIES];
    if (recent->serial != serial || recent->offset != offset || recent->size != size) {
        *recent = (ResidentVertex){serial, offset, size, 0};
        return NULL;
    }
    if (!s_resident_data) {
        s_resident_data = vglAlloc(RESIDENT_VERTEX_CAPACITY, VGL_MEM_VRAM);
        if (!s_resident_data) {
            s_resident_alloc_failed = 1;
            return NULL;
        }
        __atomic_store_n(&g_gpu_resident_bytes, RESIDENT_VERTEX_CAPACITY, __ATOMIC_RELAXED);
    }
    uint8_t *data = s_resident_data + s_resident_used;
    memcpy(data, source, size);
    s_resident_vertices[s_resident_count++] = (ResidentVertex){serial, offset, size, s_resident_used};
    s_resident_used += aligned_size;
    return data;
}
#endif
static uint32_t s_cv_frame;           /* frames shown, for the video memory in use by the GPU */
typedef struct { float min[3], max[3]; } DrawBounds;

enum { BOUNDS_CACHE_SIZE = 2048 };
static struct {
    uint64_t serial;
    const uint8_t *positions;
    uint32_t stride, count;
    DrawBounds bounds;
} s_bounds_cache[BOUNDS_CACHE_SIZE];
static uint32_t s_bounds_hits, s_bounds_misses;
static uint64_t s_bounds_vertices;


static void scan_bounds(DrawBounds *bounds, const uint8_t *positions,
                        uint32_t stride, uint32_t count, int padded) {
#if defined(__ARM_NEON)
    /* Restrict the 16-byte reads to streams that include that fourth word.
     * Track subnormals separately because ARMv7 NEON flushes them to zero. */
    if (padded && count >= 8 && !(((uintptr_t)positions | stride) & 3u)) {
        const uint8_t *vertex = positions;
        uint32_t remaining = count;
        float limits[8];
        uint32_t tiny[4];
        __asm__ volatile(
            "vld1.32 {d2-d3}, [%[vertex]]\n\t"
            "vmov q2, q1\n\t"
            "vmov.i32 q3, #0\n\t"
            "vmov.i32 q4, #0x80000000\n\t"
            "vmov.i32 q5, #0x00800000\n\t"
            "1: vld1.32 {d0-d1}, [%[vertex]], %[stride]\n\t"
            "vbic q6, q0, q4\n\t"
            "vcgt.u32 q7, q5, q6\n\t"
            "vand q6, q6, q7\n\t"
            "vorr q3, q3, q6\n\t"
            "vcgt.f32 q6, q1, q0\n\t"
            "vbit q1, q0, q6\n\t"
            "vcgt.f32 q7, q0, q2\n\t"
            "vbit q2, q0, q7\n\t"
            "subs %[remaining], %[remaining], #1\n\t"
            "bne 1b\n\t"
            "vst1.32 {d2-d5}, [%[limits]]\n\t"
            "vst1.32 {d6-d7}, [%[tiny]]"
            : [vertex] "+&r"(vertex), [remaining] "+&r"(remaining)
            : [stride] "r"(stride), [limits] "r"(limits), [tiny] "r"(tiny)
            : "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", "cc", "memory");
        if (!(tiny[0] | tiny[1] | tiny[2])) {
            memcpy(bounds->min, limits, sizeof bounds->min);
            memcpy(bounds->max, limits + 4, sizeof bounds->max);
            return;
        }
    }
#else
    (void)padded;
#endif
    float first[3];
    memcpy(first, positions, sizeof first);
    float min_x = first[0], min_y = first[1], min_z = first[2];
    float max_x = min_x, max_y = min_y, max_z = min_z;
    for (uint32_t i = 1; i < count; ++i) {
        float point[3];
        memcpy(point, positions + i * stride, sizeof point);
        if (point[0] < min_x) min_x = point[0];
        if (point[1] < min_y) min_y = point[1];
        if (point[2] < min_z) min_z = point[2];
        if (point[0] > max_x) max_x = point[0];
        if (point[1] > max_y) max_y = point[1];
        if (point[2] > max_z) max_z = point[2];
    }
    bounds->min[0] = min_x;
    bounds->min[1] = min_y;
    bounds->min[2] = min_z;
    bounds->max[0] = max_x;
    bounds->max[1] = max_y;
    bounds->max[2] = max_z;
}

/* A recorded state is immutable until its command list completes. */
static const RTransforms *s_matrix_state;
static DrawBounds draw_bounds(const uint8_t *positions, uint32_t stride, uint32_t count,
                              int padded, uint64_t serial) {
    DrawBounds bounds;
    if (!serial) {
        scan_bounds(&bounds, positions, stride, count, padded);
        return bounds;
    }

    uintptr_t address = (uintptr_t)positions >> 2;
    uint32_t hash = (uint32_t)serial * 2654435761u
        ^ (uint32_t)address * 2246822519u ^ count * 3266489917u ^ stride;
    unsigned slot = (hash ^ (hash >> 16)) & (BOUNDS_CACHE_SIZE - 1);
    if (s_bounds_cache[slot].serial == serial && s_bounds_cache[slot].positions == positions &&
        s_bounds_cache[slot].stride == stride && s_bounds_cache[slot].count == count) {
        ++s_bounds_hits;
        s_bounds_vertices += count;
        return s_bounds_cache[slot].bounds;
    }

    ++s_bounds_misses;
    scan_bounds(&bounds, positions, stride, count, padded);
    s_bounds_cache[slot].serial = serial;
    s_bounds_cache[slot].positions = positions;
    s_bounds_cache[slot].stride = stride;
    s_bounds_cache[slot].count = count;
    s_bounds_cache[slot].bounds = bounds;
    return bounds;
}

static float s_world_view[16];
static int s_clip_matrix_ready;

/* The six sides of the view as planes: p is outside side k when x[k]*p.x + y[k]*p.y + z[k]*p.z + w[k] < 0. */
typedef struct { float x[8], y[8], z[8], w[8]; } ClipPlanes;

static void clip_planes(ClipPlanes *planes, const float *M) {
    float *rows[4] = { planes->x, planes->y, planes->z, planes->w };
    for (int r = 0; r < 4; r++) {
        const float *m = M + 4 * r;
        float *out = rows[r];
        out[0] = m[3] + m[0]; out[1] = m[3] - m[0];
        out[2] = m[3] + m[1]; out[3] = m[3] - m[1];
        out[4] = m[2];        out[5] = m[3] - m[2];
        out[6] = out[7] = 0.0f;
    }
}

/* Whole box outside one side: the box corner farthest inside that side is outside too. */
static int bounds_outside(const DrawBounds *bounds, const ClipPlanes *p) {
    const float *mn = bounds->min, *mx = bounds->max;
#if defined(__ARM_NEON)
    uint32x4_t out = vdupq_n_u32(0);
    for (int i = 0; i < 8; i += 4) {
        float32x4_t x = vld1q_f32(p->x + i), y = vld1q_f32(p->y + i), z = vld1q_f32(p->z + i);
        float32x4_t d = vaddq_f32(vld1q_f32(p->w + i), vmaxq_f32(vmulq_n_f32(x, mn[0]), vmulq_n_f32(x, mx[0])));
        d = vaddq_f32(d, vmaxq_f32(vmulq_n_f32(y, mn[1]), vmulq_n_f32(y, mx[1])));
        d = vaddq_f32(d, vmaxq_f32(vmulq_n_f32(z, mn[2]), vmulq_n_f32(z, mx[2])));
        out = vorrq_u32(out, vcltq_f32(d, vdupq_n_f32(0.0f)));
    }
    uint32x2_t any = vorr_u32(vget_low_u32(out), vget_high_u32(out));
    return (vget_lane_u32(any, 0) | vget_lane_u32(any, 1)) != 0;
#else
    for (int k = 0; k < 6; k++) {
        float d = p->w[k];
        d += p->x[k] * (p->x[k] > 0 ? mx[0] : mn[0]);
        d += p->y[k] * (p->y[k] > 0 ? mx[1] : mn[1]);
        d += p->z[k] * (p->z[k] > 0 ? mx[2] : mn[2]);
        if (d < 0.0f) return 1;
    }
    return 0;
#endif
}


static ClipPlanes s_clip_planes;

/* ---- ready-made vertices ----
 * About half of a level's vertices belong to buffers the game does not rewrite between frames. From their
 * second use on, their converted form stays in video memory and is drawn from there.
 * The buffer's serial changes at every unlock and allocation, so an entry can never show old contents.
 * Two halves: when one is full the other is emptied, but only once the GPU can no longer be reading it. */
#define CV_HALF (6u << 20)
#define CV_ENTRIES 4096u
#define CV_DRAIN_FRAMES 5u           /* more than the frames vitaGL keeps in flight */
typedef struct { uint64_t serial, format; uint32_t address, stride, count, data, generation; } CVEntry;
static CVEntry s_cv[CV_ENTRIES];
static uint8_t *s_cv_data;
static int s_cv_state;               /* 0 not allocated, 1 ready, -1 no memory */
static uint32_t s_cv_half, s_cv_used, s_cv_generation = 2, s_cv_switch, s_cv_switching;
static uint32_t s_cv_hits, s_cv_stores, s_cv_other, s_cv_switches;

/* Returns the converted vertices, or a place to convert them to (*store = 1), or NULL. */
static CV *cv_lookup(uint64_t serial, uint64_t format, uint32_t address, uint32_t stride, uint32_t count, int *store) {
    *store = 0;
    if (!serial || !format || s_cv_state < 0) return NULL;
    if (!s_cv_state) {
#ifdef __vita__
        s_cv_data = vglAlloc(2u * CV_HALF, VGL_MEM_VRAM);
#else
        s_cv_data = malloc(2u * CV_HALF);
#endif
        s_cv_state = s_cv_data ? 1 : -1;
        host_log("  ready-made vertices: %s", s_cv_data ? "12 MB of video memory" : "no video memory, disabled");
        if (!s_cv_data) return NULL;
    }
    uint32_t hash = (uint32_t)serial * 2654435761u ^ (address >> 2) * 2246822519u ^ count * 3266489917u
        ^ (uint32_t)format ^ (uint32_t)(format >> 32) * 31u;
    CVEntry *e = &s_cv[(hash ^ (hash >> 16)) & (CV_ENTRIES - 1u)];
    /* Generation g lives in half g & 1; only the last two are kept, the older one not while it drains. */
    int seen = e->serial == serial && e->format == format && e->address == address &&
               e->stride == stride && e->count == count;
    if (seen && e->generation && (e->generation == s_cv_generation ||
                                  (!s_cv_switching && e->generation == s_cv_generation - 1u))) {
        ++s_cv_hits;
        return (CV *)(s_cv_data + e->data);
    }
    if (!seen) {                     /* first use: only remember it, and the frame */
        *e = (CVEntry){ serial, format, address, stride, count, s_cv_frame, 0 };
        return NULL;
    }
    if (!e->generation && e->data == s_cv_frame) return NULL;   /* several passes of a mesh made for this frame */
    uint32_t bytes = count * (uint32_t)sizeof(CV);
    if (bytes > CV_HALF / 4u) return NULL;
    if (bytes > CV_HALF - s_cv_used) {
        if (!s_cv_switching) { s_cv_switching = 1; s_cv_switch = s_cv_frame; }
        if (s_cv_frame - s_cv_switch < CV_DRAIN_FRAMES) return NULL;
        s_cv_switching = 0;
        ++s_cv_generation;
        ++s_cv_switches;
        s_cv_half ^= 1u;
        s_cv_used = 0;
    }
    e->data = s_cv_half * CV_HALF + s_cv_used;
    e->generation = s_cv_generation;
    s_cv_used += bytes;
    ++s_cv_stores;
    *store = 1;
    return (CV *)(s_cv_data + e->data);
}

/* The usual layouts, in one pass that writes each output word once and in order (the destination is
 * uncached memory on the Vita). format: what cv_format() found. */
static uint64_t cv_format(const Layout *L, const uint32_t *stage0, const uint32_t *stage1) {
    const Attr *p = &L->a[A_POS], *c = &L->a[A_COLOR0];
    const Attr *t[2] = { &L->a[A_TEX0 + (stage0[11] & 7u)], &L->a[A_TEX0 + (stage1[11] & 7u)] };
    if ((p->type != 2 && p->type != 3) || p->offset > 255u) return 0;
    if (c->present && (c->stream != p->stream || c->type != 4 || c->offset > 255u)) return 0;
    uint64_t f = 1u | p->offset << 1;
    f |= (uint64_t)(c->present ? 256u | c->offset : 0u) << 9;
    for (int i = 0; i < 2; i++) {
        if (t[i]->present && (t[i]->stream != p->stream || t[i]->type != 1 || t[i]->offset > 255u)) return 0;
        f |= (uint64_t)(t[i]->present ? 256u | t[i]->offset : 0u) << (18 + 9 * i);
    }
    return f;
}
static void cv_convert(CV *out, const uint8_t *vertex, uint32_t stride, uint32_t count, uint64_t format) {
    static const float zero[2];
    static const uint32_t white = 0xFFFFFFFFu;
    uint32_t c = (uint32_t)(format >> 9) & 511u, t0 = (uint32_t)(format >> 18) & 511u, t1 = (uint32_t)(format >> 27) & 511u;
    const uint8_t *pos = vertex + ((format >> 1) & 255u);
    const uint8_t *col = c ? vertex + (c & 255u) : (const uint8_t *)&white;
    const uint8_t *tex0 = t0 ? vertex + (t0 & 255u) : (const uint8_t *)zero;
    const uint8_t *tex1 = t1 ? vertex + (t1 & 255u) : (const uint8_t *)zero;
    uint32_t cs = c ? stride : 0, s0 = t0 ? stride : 0, s1 = t1 ? stride : 0;
    for (; count; count--, out++, pos += stride, col += cs, tex0 += s0, tex1 += s1) {
        uint32_t w[8], x;
#if defined(__ARM_NEON)
        __builtin_prefetch(pos + 4u * stride);
#endif
        memcpy(w, pos, 12);
        memcpy(&x, col, 4);
        w[3] = (x & 0xFF00FF00u) | ((x >> 16) & 0xFFu) | ((x & 0xFFu) << 16);
        memcpy(w + 4, tex0, 8);
        memcpy(w + 6, tex1, 8);
        memcpy(out, w, 32);
    }
}

static void exec_draw(const CmdDraw *c, const uint8_t *base) {
    if (s_time_frame) s_tmark = host_os_perf_counter();
    Layout L = c->L;
    GLenum mode = c->mode;
    uint32_t nv = c->nv, count = c->count, first = 0;
    int indexed = (int)c->indexed;
    const uint32_t *sstride = c->sstride;
    if (count > s_vtx_cap) {
        s_vtx_cap = count + 1024;
        s_vtx = realloc(s_vtx, sizeof(CV) * s_vtx_cap);
        s_nrm = realloc(s_nrm, 12u * s_vtx_cap);
        s_c1 = realloc(s_c1, 4u * s_vtx_cap);
    }
#define BORROWED_INDICES (1u << 16)
#define STREAM(stream) ((c->borrowed & (1u << (stream))) ? (const uint8_t *)G2H(c->soff[stream]) : base + c->soff[stream])
#define SRC(a) (STREAM((a)->stream) + (a)->offset)
    const Attr *a = &L.a[A_POS];
    const uint8_t *positions = SRC(a);
    uint32_t position_stride = sstride[a->stream], position_type = a->type;
    int positions_ready = position_type != 2 && position_type != 3;
    if (positions_ready) {
        conv_pos(s_vtx, positions, position_stride, count, position_type);
        positions = (const uint8_t *)s_vtx;
    }
    uint32_t bounds_stride = positions_ready ? sizeof(CV) : position_stride;
    /* Off-screen culling: the box around the vertices, projected; when all 8 corners are outside the same side of
     * the view, nothing of the draw can show. In PMW2's levels over half of the draws are off screen (journal 9),
     * and skipping them saves their conversion, CPU lighting and submission. */
    int lit = !L.rhw && R->rs[137] && L.a[A_NORMAL].present;
    if ((lit || (!L.rhw && count >= 4)) && s_matrix_state != T) {
        mat_mul(T->world, T->view, s_world_view);
        s_matrix_state = T;
        s_clip_matrix_ready = 0;
    }
    const float *WV = s_world_view;
    CV *ready = NULL;                /* vertices already converted, in memory the GPU can read */
    if (!L.rhw && count >= 4 && c->visibility_check != 1) {
        int padded = positions_ready || (bounds_stride >= 16 && a->offset <= bounds_stride - 16);
        DrawBounds bounds = draw_bounds(positions, bounds_stride, count, padded,
                                        positions_ready ? 0 : c->bounds_serial);
        if (!s_clip_matrix_ready) {
            float clip[16];
            mat_mul(WV, T->proj, clip);
            clip_planes(&s_clip_planes, clip);
            s_clip_matrix_ready = 1;
        }
        int all_out = bounds_outside(&bounds, &s_clip_planes);
        if (c->visibility_check >= 2 && !!all_out != (c->visibility_check == 2))
            host_fatal("early visibility differs from render visibility");
        TMARK(D3D_GL_VISIBILITY);
        if (all_out) { g_gl_dbg[8]++; return; }
    }
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
    GpuVertexCombine gpu_combine;
    GpuVertexLayout gpu_layout;
    uint8_t *gpu_data = NULL;
    int native_data = 0;
    int has_c1 = L.a[A_COLOR1].present;
    unsigned normal_offset = sizeof(CV) * count;
    if (lit && (R->tss[0][1] <= 1 || R->tss[1][1] <= 1) &&
        (R->tss[0][1] <= 1 || !texture_for(M->tex[0]) || s_tex[M->tex[0] - 1].kind != RES_CUBE) &&
        d3d_gpu_combine(&gpu_combine, R->tss[0], R->rs[60]) && d3d_gpu_vertices_ready()) {
        if (native_vertex_layout(c, R->tss[0][11] & 7u, &gpu_layout)) {
            const uint8_t *source = STREAM(L.a[A_POS].stream);
            unsigned bytes = gpu_layout.stride * count;
            gpu_data = resident_vertex_data(c->vertex_serial, c->vertex_offset, bytes, source);
            if (!gpu_data) {
                gpu_data = vglAllocFromScratch(bytes);
                if (gpu_data) memcpy(gpu_data, source, bytes);
            }
            native_data = gpu_data != NULL;
        }
        if (!gpu_data) {
            unsigned color1_offset = has_c1 ? normal_offset + 12u * count : GPU_MISSING_ATTRIBUTE;
            gpu_layout = (GpuVertexLayout){ sizeof(CV), offsetof(CV, pos), normal_offset,
                L.a[A_COLOR0].present ? offsetof(CV, c0) : GPU_MISSING_ATTRIBUTE,
                color1_offset, offsetof(CV, t), 0 };
            gpu_data = vglAllocFromScratch(normal_offset + (has_c1 ? 16u : 12u) * count);
        }
    }
    if (!native_data) {
#endif
    if (!lit) {
        uint64_t format = cv_format(&L, R->tss[0], R->tss[1]);
        int stream = L.a[A_POS].stream, store = 0;
        if (format) {
            ready = cv_lookup(c->bounds_serial, format, c->soff[stream], sstride[stream], count, &store);
#ifdef __vita__
            if (!ready) { ready = vglAllocFromScratch(sizeof(CV) * count); store = 1; ++s_cv_other; }
#else
            if (!ready) { ready = s_vtx; store = 1; ++s_cv_other; }
#endif
            if (ready && store) cv_convert(ready, STREAM(stream), sstride[stream], count, format);
        }
    }
    if (!ready) {
    if (!positions_ready) conv_pos(s_vtx, positions, position_stride, count, position_type);
    a = &L.a[A_COLOR0];
    if (a->present) conv_color(&s_vtx[0].c0, sizeof(CV) / 4, SRC(a), sstride[a->stream], count, a->type);
    else for (uint32_t i = 0; i < count; i++) s_vtx[i].c0 = 0xFFFFFFFFu;
    for (int t = 0; t < 2; t++) {                    /* stage t reads the texcoord set given by TEXCOORDINDEX */
        a = &L.a[A_TEX0 + (R->tss[t][11] & 7u)];
        if (a->present) conv_tex(s_vtx, t, SRC(a), sstride[a->stream], count, a->type);
        else for (uint32_t i = 0; i < count; i++) { s_vtx[i].t[t][0] = 0; s_vtx[i].t[t][1] = 0; }
    }
    }
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
    }
#endif
    {   /* CPU visibility check (journal "where they land"): every 16th frame only */
        extern volatile uint32_t g_host_frames;
        if ((g_host_frames & 15) == 0) clip_check(positions, bounds_stride, count, L.rhw);
    }
    g_gl_dbg[5] += lit;
    int lit_draw = lit;
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
    if (lit && !native_data) {
#else
    if (lit) {
#endif
        float *normals = s_nrm;
        uint32_t *color1 = s_c1;
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
        if (gpu_data) {
            normals = (float *)(gpu_data + normal_offset);
            if (has_c1) color1 = (uint32_t *)(gpu_data + gpu_layout.color1);
        }
#endif
        a = &L.a[A_NORMAL];
        const uint8_t *src = SRC(a);
        for (uint32_t i = 0; i < count; i++, src += sstride[a->stream]) {
            if (a->type == 2) memcpy(&normals[3 * i], src, 12);
            else { float f[4]; read_attr(src, a->type, f); memcpy(&normals[3 * i], f, 12); }
        }
        if (L.a[A_COLOR1].present) {
            a = &L.a[A_COLOR1];
            conv_color(color1, 1, SRC(a), sstride[a->stream], count, a->type);
        }
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
        if (!gpu_data) {
            __atomic_add_fetch(&g_cpu_lit_draws, 1, __ATOMIC_RELAXED);
#endif
            light_vertices(s_vtx, s_nrm, s_c1, count, L.a[A_COLOR0].present, L.a[A_COLOR1].present, WV);
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
        }
#endif
    }
#undef SRC
#undef STREAM
    TMARK(D3D_GL_VERTICES);
    g_gl_dbg[0]++; g_gl_dbg[4] += L.rhw; g_gl_dbg[7] += indexed;
    apply_viewport();
    apply_state(0, L.a[A_COLOR0].present);  /* lighting is computed by the chosen vertex path */
    apply_stages();
    apply_transforms(L.rhw);
    {   /* PMW2_STATS=1: which texture-stage / blend setups the game draws with (journal, every 600 draws x 50) */
        static int on = -1; if (on < 0) { const char *e = getenv("PMW2_STATS"); on = e && *e == '1'; }
        if (on) {
            static uint32_t key[64], cnt[64], nkeys, total;
            uint32_t *t0 = R->tss[0], *t1 = R->tss[1], *rs = R->rs;
            uint32_t k = t0[1] | t0[2] << 5 | t0[3] << 10 | t0[4] << 15 | t1[1] << 20 | (rs[27] ? 1u : 0u) << 25 | (lit_draw ? 1u : 0u) << 26 | (uint32_t)(rs[28] != 0) << 27;
            uint32_t i; for (i = 0; i < nkeys && key[i] != k; i++) {}
            if (i == nkeys && nkeys < 64) { key[nkeys] = k; cnt[nkeys++] = 0; }
            if (i < 64) cnt[i]++;
            if (++total % 30000 == 0) for (i = 0; i < nkeys; i++)
                host_log("  stats: colorop0 %u arg %u,%u alphaop0 %u colorop1 %u blend %u lit %u fog %u: %u draws",
                         key[i] & 31, key[i] >> 5 & 31, key[i] >> 10 & 31, key[i] >> 15 & 31, key[i] >> 20 & 31, key[i] >> 25 & 1, key[i] >> 26 & 1, key[i] >> 27 & 1, cnt[i]);
        }
    }
    if (S.white != 1) { S.white = 1; glColor4f(1, 1, 1, 1); }
    { static int dbg = -1; if (dbg < 0) { const char *e = getenv("PMW2_GLDBG"); dbg = e ? atoi(e) : 0; }
      if (dbg) {
      if (dbg & 1) glDisable(GL_CULL_FACE);
      if (dbg & 2) glDisable(GL_DEPTH_TEST);
      if (dbg & 4) { glActiveTexture(GL_TEXTURE0); glDisable(GL_TEXTURE_2D); glActiveTexture(GL_TEXTURE1); glDisable(GL_TEXTURE_2D); glActiveTexture(GL_TEXTURE0); }
      if (dbg & 8) { glDisable(GL_BLEND); glDisable(GL_ALPHA_TEST); }
      if (dbg & 16) { glDisable(GL_LIGHTING); glDisable(GL_FOG); }
      if (dbg & 32) { glDisableClientState(GL_COLOR_ARRAY); glColor4f(1, 1, 1, 1); }
      sh_reset(); } }

    /* indices, rebased to the converted range */
    uint16_t *idx = NULL;
    if (indexed) {
        uint32_t fmt = c->ifmt;
#ifdef __vita__
        idx = vglAllocFromScratch(2u * nv);
        if (!idx) return;
#else
        if (nv > s_idx_cap) { s_idx_cap = nv + 1024; s_idx = realloc(s_idx, 2u * s_idx_cap); }
        idx = s_idx;
#endif
        int32_t off = c->ioff;
        const uint8_t *indices = c->borrowed & BORROWED_INDICES
            ? (const uint8_t *)G2H(c->idata) : base + c->idata;
        uint32_t last = count - 1;
        if (fmt != 102) {
            const uint16_t *src = (const uint16_t *)indices;
            if (off == 0) for (uint32_t i = 0; i < nv; i++) { uint32_t x = src[i]; idx[i] = (uint16_t)(x > last ? last : x); }
            else for (uint32_t i = 0; i < nv; i++) {
                int32_t v = (int32_t)src[i] + off;
                idx[i] = (uint16_t)(v < 0 ? 0 : (uint32_t)v > last ? last : (uint32_t)v);
            }
        } else {
            const uint32_t *src = (const uint32_t *)indices;
            for (uint32_t i = 0; i < nv; i++) {
                int32_t v = (int32_t)src[i] + off;
                idx[i] = (uint16_t)(v < 0 ? 0 : (uint32_t)v > last ? last : (uint32_t)v);
            }
        }
    }
    TMARK(D3D_GL_STATE);
    const char *vbase = (const char *)(ready ? ready : s_vtx);
#ifdef __vita__
    void *gv = NULL;
#ifdef PMW2_GPU_VERTICES
    gv = gpu_data;
#endif
    if (!gv) gv = ready ? ready : vglAllocFromScratch(sizeof(CV) * count);
    if (!gv) return;
#ifdef PMW2_GPU_VERTICES
    if (!native_data)
#endif
    if (!ready)
        memcpy(gv, s_vtx, sizeof(CV) * count);
    if (!s_scratch_vbo) { glGenBuffers(1, &s_scratch_vbo); glGenBuffers(1, &s_scratch_ibo); }
    glBindBuffer(GL_ARRAY_BUFFER, s_scratch_vbo);
    vglBufferData(GL_ARRAY_BUFFER, gv);
    vbase = NULL;
#endif
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
    if (gpu_data) {
        if (R->tss[0][1] <= 1 && S.bound[0] != s_white_tex) {
            sh_active(0);
            glBindTexture(GL_TEXTURE_2D, s_white_tex);
            S.bound[0] = s_white_tex;
        }
        LightV lights[8] = {0};
        int light_count = prepare_view_lights(lights);
        d3d_gpu_vertices_bind(WV, T->proj, M->material, R->rs, lights, light_count,
                              &gpu_combine, &gpu_layout);
        d3d_gpu_vertex_arrays(&gpu_layout);
    } else
#endif
    {
#ifdef __vita__
    /* the pointers are offsets into the scratch buffer object: the same every draw, set once */
    if (S.arrays != 1) {
        S.arrays = 1;
#endif
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(CV), vbase + offsetof(CV, pos));
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(CV), vbase + offsetof(CV, c0));
    for (int t = 0; t < 2; t++) {
        glClientActiveTexture(GL_TEXTURE0 + t);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, sizeof(CV), vbase + offsetof(CV, t) + 8u * (uint32_t)t);
    }
    glClientActiveTexture(GL_TEXTURE0);
#ifdef __vita__
    }
#endif
    }
    if (indexed) {
#ifdef __vita__
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_scratch_ibo);
        vglBufferData(GL_ELEMENT_ARRAY_BUFFER, idx);
        glDrawElements(mode, (GLsizei)nv, GL_UNSIGNED_SHORT, NULL);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#else
        glDrawElements(mode, (GLsizei)nv, GL_UNSIGNED_SHORT, idx);
#endif
    } else {
#ifdef __vita__
        if (nv > 0xC000u && mode == GL_TRIANGLES) {
            for (uint32_t off = 0; off < nv; off += 0xC000u) {
                uint32_t chunk = nv - off;
                if (chunk > 0xC000u) chunk = 0xC000u;
                glDrawArrays(mode, (GLint)off, (GLsizei)chunk);
            }
        } else {
            glDrawArrays(mode, 0, (GLsizei)nv);
        }
#else
        glDrawArrays(mode, 0, (GLsizei)nv);
#endif
    }
#ifdef __vita__
#ifdef PMW2_GPU_VERTICES
    if (gpu_data) {
        glUseProgram(0);
        __atomic_add_fetch(&g_gpu_lit_draws, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&g_gpu_lit_vertices, count, __ATOMIC_RELAXED);
        if (native_data) __atomic_add_fetch(&g_gpu_native_draws, 1, __ATOMIC_RELAXED);
    }
#endif
    glBindBuffer(GL_ARRAY_BUFFER, 0);
#endif
    TMARK(D3D_GL_SUBMIT);
}

/* ---- render thread ----
 * The game thread records each frame (draws with immutable vertex references or copies, indices and the state they
 * use, clears, texture releases, the flip) and a second core executes it while the game computes the next
 * frame. The game waits only when the renderer is a whole frame behind. Measured in journal 9: game ~60 ms
 * and renderer ~55 ms per frame, one after the other on one core.
 * PMW2_NOTHREAD=1 (PC) or a file ux0:data/pmw2/nothread (Vita): everything on the game thread, as before. */
typedef struct { CmdHdr h; uint32_t state, count, rects, flags, color, stencil; float z; } CmdClear;
typedef struct { CmdHdr h; int32_t i; } CmdRelTex;
typedef struct { CmdHdr h; uint32_t address; } CmdFreeVertex;
typedef struct { CmdHdr h; uint32_t frame, jump_sample; } CmdPresent;
uint32_t pmw2_jump_sample(uint32_t frame);
typedef struct { CmdHdr h; int32_t i; D3DRes r; uint32_t off[6 * D3D_MAX_LEVELS]; } CmdTex;
static uint32_t s_tex_sent[D3D_MAX_RES], s_tex_obj[D3D_MAX_RES];   /* game side: texture version already sent */
enum { BUFFER_COPIES = 64 };
typedef struct { uint32_t object, version, address, bytes, payload; } BufferCopy;
typedef struct {
    uint8_t *buf;
    uint32_t len, cap, state, material, transforms, lights, vertex_bytes, epoch;
    BufferCopy copies[BUFFER_COPIES];
} Arena;
static Arena s_arena[2];
static int s_rec, s_exec;                 /* arena the game records into, arena the render thread executes */
static int s_threaded = -1;
static int s_borrow_vertices, s_early_visibility;
static unsigned s_early_out, s_early_keep;
/* Only the producer assigns epochs; the renderer publishes completion
 * after consuming every CPU pointer in the list. */
static uint32_t s_record_epoch = 1;
/* The worker publishes completion once per list. Keep its writes off
 * the cache line the producer uses for its record epoch and counters. */
_Alignas(64) static uint32_t s_completed_epoch;
_Alignas(64) static uint64_t s_borrowed_bytes;
enum { BORROW_LIMIT = 2u << 20 };
_Alignas(64) static volatile int s_busy;
static HostEvent *s_go, *s_done;
#ifdef __vita__
static uint32_t s_rendered_frame;
#endif
uint64_t g_gl_swap_ticks, g_gl_wait_ticks;  /* render thread: flip; game thread: waiting for the renderer */
uint64_t g_gl_snapshot_saved;
int g_gl_thread_on;

static void handoff(void);
/* Two command lists of a fixed 8 MB each, in their own memory block: the C heap of the Vita build is only
 * 24 MB and a growing list ran out of it (test 14: "out of memory for a 8194 KB command list"). */
#define ARENA_CAP (8u << 20)
static void arena_init(void) {
    for (int k = 0; k < 2; k++)
        if (!s_arena[k].buf) {
            s_arena[k].buf = host_os_alloc_guest(ARENA_CAP);
            if (!s_arena[k].buf) { host_log("*** renderer: no memory for the %u MB command lists", 2 * (ARENA_CAP >> 20)); host_os_exit(1); }
            s_arena[k].cap = ARENA_CAP;
        }
}
/* Room for `need` more bytes: hands the list over first when it is too full (between draws only, so a draw's
 * data and its command stay in the same list). 0 when it can never fit. */
static int ensure(uint32_t need) {
    need += 4096;
    if (need > ARENA_CAP) return 0;
    if (s_arena[s_rec].len + need > ARENA_CAP) handoff();
    return 1;
}
static uint32_t arena_reserve(uint32_t type, uint32_t n) {   /* record of n payload bytes; returns its offset */
    Arena *a = &s_arena[s_rec];
    uint32_t size = (uint32_t)((sizeof(CmdHdr) + n + 7u) & ~7u);
    if (a->len + size > a->cap) {      /* ensure() is called before each record: should not happen */
        host_log("*** renderer: command list full (%u + %u bytes)", a->len, size);
        host_os_exit(1);
    }
    CmdHdr *h = (CmdHdr *)(a->buf + a->len);
    h->type = type; h->size = size;
    uint32_t o = a->len;
    a->len += size;
    return o;
}
static uint32_t rec_data(const void *p, uint32_t n) {       /* payload offset */
    uint32_t o = arena_reserve(CMD_DATA, n) + (uint32_t)sizeof(CmdHdr);
    memcpy(s_arena[s_rec].buf + o, p, n);
    return o;
}

/* Sample complete frames on the game thread. */
static int s_submit_sample;
static struct {
    uint64_t draw, geometry, state, wait, bytes;
    unsigned frames, draws;
} s_submit_stats;

static uint32_t rec_geometry(uint32_t address, uint32_t bytes) {
    if (!s_submit_sample) return rec_data(G2H(address), bytes);
    uint64_t start = host_os_perf_counter();
    uint32_t payload = rec_data(G2H(address), bytes);
    s_submit_stats.geometry += host_os_perf_counter() - start;
    s_submit_stats.bytes += bytes;
    return payload;
}

/* A buffer may be rewritten between draws. Reuse an immutable copy only while
 * the same unlocked resource version and exact range are in this command list. */
static uint32_t rec_buffer(const D3DRes *buffer, uint32_t address, uint32_t bytes) {
    if (!buffer || buffer->locked || address < buffer->data ||
        address - buffer->data > buffer->size || bytes > buffer->size - (address - buffer->data))
        return rec_geometry(address, bytes);

    unsigned slot = ((buffer->obj >> 3) ^ (address >> 4) ^ (bytes >> 4)) & (BUFFER_COPIES - 1);
    BufferCopy *copy = &s_arena[s_rec].copies[slot];
    if (copy->payload && copy->object == buffer->obj && copy->version == buffer->version &&
        copy->address == address && copy->bytes == bytes) {
        g_gl_snapshot_saved += bytes;
        return copy->payload;
    }
    uint32_t payload = rec_geometry(address, bytes);
    *copy = (BufferCopy){buffer->obj, buffer->version, address, bytes, payload};
    return payload;
}
int d3d_gl_vertex_in_use(uint32_t epoch) {
    return epoch && (int32_t)(epoch - __atomic_load_n(&s_completed_epoch, __ATOMIC_ACQUIRE)) > 0;
}

void d3d_gl_retire_vertex(uint32_t address) {
    if (!ensure(sizeof(CmdFreeVertex))) host_fatal("vertex retirement cannot fit in a command list");
    uint32_t offset = arena_reserve(CMD_FREE_VERTEX, sizeof(uint32_t));
    CmdFreeVertex *command = (CmdFreeVertex *)(s_arena[s_rec].buf + offset);
    command->address = address;
}

static uint32_t rec_draw_buffer(CmdDraw *draw, uint32_t mask, D3DRes *buffer,
                                uint32_t address, uint32_t bytes) {
    Arena *arena = &s_arena[s_rec];
    if (s_borrow_vertices && buffer && (buffer->kind == RES_VB || buffer->kind == RES_IB) &&
        !buffer->locked && address >= buffer->data && address - buffer->data <= buffer->size &&
        bytes <= buffer->size - (address - buffer->data) &&
        (buffer->vertex_epoch == s_record_epoch || buffer->size <= BORROW_LIMIT - arena->vertex_bytes)) {
        if (buffer->vertex_epoch != s_record_epoch) {
            arena->vertex_bytes += buffer->size;
            buffer->vertex_epoch = s_record_epoch;
        }
        draw->borrowed |= mask;
        s_borrowed_bytes += bytes;
        return address;
    }
    return rec_buffer(buffer, address, bytes);
}

static unsigned s_state_records, s_light_records;

static uint32_t rec_state(void) {
    Arena *a = &s_arena[s_rec];
    if (a->state && !(g_d3d_snapshot_dirty & D3D_DIRTY_STATE)) return a->state;
    g_d3d_snapshot_dirty &= ~D3D_DIRTY_STATE;
#define STATE_FIELDS(F) \
    F(rs, g_d3d.rs) \
    F(ss, g_d3d.ss) \
    F(tss, g_d3d.tss) \
    F(viewport, g_d3d.viewport) \
    F(scissor, g_d3d.scissor)
    /* The game goes back and forth between a few states: an equal one already in this list is used again. */
    static struct { uint32_t epoch, state, key[D3D_STATE_KEY]; } seen[64];
    uint32_t key[D3D_STATE_KEY], n = d3d_state_key(key), hash = 0;
    for (uint32_t i = 0; i < n; i++) hash = (hash ^ key[i]) * 0x9E3779B1u, hash ^= hash >> 15;
    uint32_t slot = hash & 63u;
    if (a->state && seen[slot].epoch == s_record_epoch && seen[slot].state &&
        !memcmp(seen[slot].key, key, n * sizeof key[0]))
        return a->state = seen[slot].state;
    ++s_state_records;
    a->state = arena_reserve(CMD_DATA, sizeof(RState)) + sizeof(CmdHdr);
    RState *state = (RState *)(a->buf + a->state);
#define COPY(field, source) memcpy(state->field, source, sizeof state->field);
    STATE_FIELDS(COPY)
#undef COPY
#undef STATE_FIELDS
    seen[slot].epoch = s_record_epoch;
    seen[slot].state = a->state;
    memcpy(seen[slot].key, key, n * sizeof key[0]);
    return a->state;
}

static uint32_t rec_material(void) {
    Arena *a = &s_arena[s_rec];
    if (a->material && !(g_d3d_snapshot_dirty & D3D_DIRTY_MATERIAL)) return a->material;
    g_d3d_snapshot_dirty &= ~D3D_DIRTY_MATERIAL;
    const RMaterialTex *prev = (const RMaterialTex *)(a->buf + a->material);
    if (a->material && !memcmp(prev->tex, g_d3d.tex, sizeof prev->tex) &&
        !memcmp(prev->material, g_d3d.material, sizeof prev->material))
        return a->material;
    a->material = arena_reserve(CMD_DATA, sizeof(RMaterialTex)) + sizeof(CmdHdr);
    RMaterialTex *mat = (RMaterialTex *)(a->buf + a->material);
    memcpy(mat->tex, g_d3d.tex, sizeof mat->tex);
    memcpy(mat->material, g_d3d.material, sizeof mat->material);
    return a->material;
}

/* Light changes are independent of textures, blending and other common
 * state changes. Each list owns its immutable copy for the render worker. */
static uint32_t rec_lights(void) {
    Arena *a = &s_arena[s_rec];
    if (a->lights && !(g_d3d_snapshot_dirty & D3D_DIRTY_LIGHTS)) return a->lights;
    g_d3d_snapshot_dirty &= ~D3D_DIRTY_LIGHTS;
    const RLights *previous = (const RLights *)(a->buf + a->lights);
    if (a->lights && !memcmp(previous->light, g_d3d.light, sizeof previous->light) &&
        !memcmp(previous->light_on, g_d3d.light_on, sizeof previous->light_on))
        return a->lights;
    ++s_light_records;
    a->lights = arena_reserve(CMD_DATA, sizeof(RLights)) + sizeof(CmdHdr);
    RLights *lights = (RLights *)(a->buf + a->lights);
    memcpy(lights->light, g_d3d.light, sizeof lights->light);
    memcpy(lights->light_on, g_d3d.light_on, sizeof lights->light_on);
    return a->lights;
}

/* World transforms can change every draw. Keep those snapshots small
 * and keep the rest of the state shared until it actually changes. */
static uint32_t rec_transforms(void) {
    Arena *a = &s_arena[s_rec];
    if (a->transforms && !(g_d3d_snapshot_dirty & D3D_DIRTY_TRANSFORMS)) return a->transforms;
    g_d3d_snapshot_dirty &= ~D3D_DIRTY_TRANSFORMS;
    const RTransforms *previous = (const RTransforms *)(a->buf + a->transforms);
    if (a->transforms && !memcmp(previous->world, g_d3d.xf[256], sizeof previous->world) &&
        !memcmp(previous->view, g_d3d.xf[2], sizeof previous->view) &&
        !memcmp(previous->proj, g_d3d.xf[3], sizeof previous->proj))
        return a->transforms;
    a->transforms = arena_reserve(CMD_DATA, sizeof(RTransforms)) + sizeof(CmdHdr);
    RTransforms *transforms = (RTransforms *)(a->buf + a->transforms);
    memcpy(transforms->world, g_d3d.xf[256], sizeof transforms->world);
    memcpy(transforms->view, g_d3d.xf[2], sizeof transforms->view);
    memcpy(transforms->proj, g_d3d.xf[3], sizeof transforms->proj);
    return a->transforms;
}

void d3d_gl_clear(uint32_t count, uint32_t rects, uint32_t flags, uint32_t color, float z, uint32_t stencil) {
    if (!s_ready || s_skip_rt) return;
    if (!ensure((uint32_t)(sizeof(CmdClear) + sizeof(RState) + 64u + (rects ? 16u * count : 0u)))) return;
    CmdClear c = {{CMD_CLEAR, 0}, rec_state(), rects ? count : 0, 0, flags, color, stencil, z};
    if (c.count) c.rects = rec_data(G2H(rects), 16u * c.count);
    uint32_t o = arena_reserve(CMD_CLEAR, sizeof c - sizeof(CmdHdr));
    c.h.size = ((CmdHdr *)(s_arena[s_rec].buf + o))->size;
    memcpy(s_arena[s_rec].buf + o, &c, sizeof c);
}
void d3d_gl_release_texture(int i) {
    s_tex_sent[i] = 0;
    if (s_threaded <= 0) { release_texture_now(i); return; }
    CmdRelTex c = {{CMD_RELTEX, 0}, i};
    uint32_t o = arena_reserve(CMD_RELTEX, sizeof c - sizeof(CmdHdr));
    c.h.size = ((CmdHdr *)(s_arena[s_rec].buf + o))->size;
    memcpy(s_arena[s_rec].buf + o, &c, sizeof c);
}

static void rec_texture(uint32_t idx1) {
    if (!idx1) return;
    int i = (int)idx1 - 1;
    const D3DRes *r = &g_d3d_res[i];
    if (r->kind != RES_TEXTURE && r->kind != RES_CUBE) return;
    if (r->obj && s_tex_obj[i] == r->obj && s_tex_sent[i] == r->version + 1u) return;
    uint32_t need = (uint32_t)sizeof(CmdTex) + 64u;
    int faces_ = r->kind == RES_CUBE ? 6 : 1;
    for (int f = 0; f < faces_; f++)
        for (uint32_t l = 0; l < tex_levels(r) && l < D3D_MAX_LEVELS; l++) need += r->lsize[l] + 16u;
    if (!ensure(need)) { host_log("[GPU-bound: texture] %ux%u texture too big for the command list, not drawn", r->w, r->h); return; }
    static CmdTex c;
    memset(&c, 0, sizeof c);
    c.i = i;
    c.r = *r;
    int faces = r->kind == RES_CUBE ? 6 : 1;
    for (int f = 0; f < faces; f++)
        for (uint32_t l = 0; l < tex_levels(r) && l < D3D_MAX_LEVELS; l++) {
            uint32_t m = r->mem[f * D3D_MAX_LEVELS + (int)l];
            if (m && r->lsize[l]) c.off[f * D3D_MAX_LEVELS + (int)l] = rec_data(G2H(m), r->lsize[l]);
        }
    uint32_t o = arena_reserve(CMD_TEX, sizeof c - sizeof(CmdHdr));
    c.h.type = CMD_TEX; c.h.size = ((CmdHdr *)(s_arena[s_rec].buf + o))->size;
    memcpy(s_arena[s_rec].buf + o, &c, sizeof c);
    s_tex_sent[i] = r->version + 1u;
    s_tex_obj[i] = r->obj;
    if (getenv("PMW2_TEXDBG")) { static uint32_t n; if (++n % 200 == 0) host_log("  texdbg: %u texture sends, last idx %d obj %x ver %u size %ux%u", n, i, r->obj, r->version, r->w, r->h); }
}
/* Opt-in shorter range for non-blended, depth-writing 3D triangles. This is a
 * draw-level test: the game has already prepared the vertices, but no
 * texture, state or vertex snapshot has been recorded yet. */
static float s_draw_distance;
static uint32_t s_distance_skips;

static int beyond_draw_distance(const CmdDraw *draw, uint32_t first, const uint32_t sbase[16]) {
    const Attr *position = &draw->L.a[A_POS];
    if (draw->L.rhw || position->type != 2 || !g_d3d.rs[7] || !g_d3d.rs[14] ||
        g_d3d.rs[27] ||
        (draw->mode != GL_TRIANGLES && draw->mode != GL_TRIANGLE_STRIP && draw->mode != GL_TRIANGLE_FAN))
        return 0;

    const float *projection = g_d3d.xf[3];
    /* Standard left-handed D3D perspective: clip W is view-space Z. */
    if (projection[3] != 0.f || projection[7] != 0.f || projection[11] != 1.f ||
        projection[15] != 0.f || projection[2] != 0.f || projection[6] != 0.f ||
        !(projection[10] > 1.f) || !(projection[14] < 0.f))
        return 0;
    const float limit = s_draw_distance;

    unsigned stream = (unsigned)position->stream;
    uint32_t stride = draw->sstride[stream], vb = g_d3d.stream[stream].vb;
    if (!vb || stride < 12 || position->offset > stride - 12) return 0;
    const D3DRes *resource = &g_d3d_res[vb - 1];
    if (resource->kind != RES_VB || resource->locked || sbase[stream] < resource->data) return 0;
    uint64_t start = (uint64_t)(sbase[stream] - resource->data) + (uint64_t)first * stride;
    if (start > resource->size || (uint64_t)draw->count * stride > resource->size - start) return 0;

    const float *world = g_d3d.xf[256], *view = g_d3d.xf[2];
    float depth[4];
    for (unsigned i = 0; i < 4; ++i) {
        const float *row = world + i * 4;
        depth[i] = row[0]*view[2] + row[1]*view[6] + row[2]*view[10] + row[3]*view[14];
    }
    const uint8_t *vertex = G2H(resource->data + (uint32_t)start + position->offset);
    for (uint32_t i = 0; i < draw->count; ++i, vertex += stride) {
        float p[3];
        memcpy(p, vertex, sizeof p);
        float z = p[0]*depth[0] + p[1]*depth[1] + p[2]*depth[2] + depth[3];
        if (!(z > limit) || !isfinite(z)) return 0;
    }
    return 1;
}

/* A second observation establishes that this exact generation/range is
 * reused. One-shot dynamic buffers stay on the original renderer path. */
static unsigned early_visibility(const CmdDraw *draw, uint32_t first, const uint32_t sbase[16]) {
    const Attr *position = &draw->L.a[A_POS];
    if (draw->L.rhw || draw->count < 4 || (position->type != 2 && position->type != 3))
        return 0;
    unsigned stream = position->stream;
    uint32_t slot = g_d3d.stream[stream].vb;
    if (!slot) return 0;
    const D3DRes *buffer = &g_d3d_res[slot - 1];
    uint32_t stride = draw->sstride[stream];
    if (buffer->kind != RES_VB || buffer->locked || !buffer->vertex_serial ||
        stride < 12 || position->offset > stride - 12) return 0;
    uint64_t address = (uint64_t)sbase[stream] + (uint64_t)first * stride + position->offset;
    uint64_t length = (uint64_t)(draw->count - 1) * stride + 12;
    if (address < buffer->data || address - buffer->data > buffer->size ||
        length > buffer->size - (address - buffer->data)) return 0;
    static struct {
        uint64_t serial;
        uint32_t address, stride, count;
        DrawBounds bounds;
        uint32_t transform_id;
        unsigned recheck;
        unsigned decision;
        int ready;
    } cache[1024];
    uint32_t hash = (uint32_t)buffer->vertex_serial * 2654435761u
        ^ (uint32_t)(address >> 2) * 2246822519u ^ draw->count * 3266489917u ^ stride;
    unsigned i = (hash ^ (hash >> 16)) & 1023u;
    if (cache[i].serial != buffer->vertex_serial || cache[i].address != address ||
        cache[i].stride != stride || cache[i].count != draw->count) {
        cache[i].serial = buffer->vertex_serial;
        cache[i].address = (uint32_t)address;
        cache[i].stride = stride;
        cache[i].count = draw->count;
        cache[i].ready = 0;
        cache[i].transform_id = 0;
        cache[i].recheck = 0;
        return 0;
    }
    /* Previously visible ranges get a short break from producer checks.
     * The renderer still tests each of these draws using its own cache. */
    if (cache[i].recheck) {
        --cache[i].recheck;
        return 0;
    }
    if (!cache[i].ready) {
        int padded = stride >= 16 && position->offset <= stride - 16 &&
                     length + 4 <= buffer->size - (address - buffer->data);
        scan_bounds(&cache[i].bounds, G2H((uint32_t)address), stride, draw->count, padded);
        cache[i].ready = 1;
    }
    const float *world = g_d3d.xf[256], *view = g_d3d.xf[2], *proj = g_d3d.xf[3];
    static uint32_t last_serial;
    static ClipPlanes planes;
    static uint32_t transform_id;
    if (!transform_id || last_serial != g_d3d_transform_serial) {
        float world_view[16], clip[16];
        mat_mul(world, view, world_view);
        mat_mul(world_view, proj, clip);
        clip_planes(&planes, clip);
        last_serial = g_d3d_transform_serial;
        if (++transform_id == 0) {
            /* Discard decisions before the counter reuses an identifier. */
            for (unsigned j = 0; j < 1024; ++j) cache[j].transform_id = 0;
            transform_id = 1;
        }
    }
    if (cache[i].transform_id != transform_id) {
        cache[i].decision = bounds_outside(&cache[i].bounds, &planes) ? 2 : 1;
        cache[i].transform_id = transform_id;
    }
    if (cache[i].decision == 2) {
        ++s_early_out;
        return 2;
    }
    cache[i].recheck = 7;
    ++s_early_keep;
    return 1;
}

static void rec_draw(uint32_t type, int32_t base_vertex, uint32_t min_index, uint32_t num_vertices, uint32_t start,
                 uint32_t prims, int indexed, uint32_t up_vdata, uint32_t up_stride, uint32_t up_idata, uint32_t up_ifmt) {
    if (!s_ready || !prims) return;
    if (s_skip_rt) { g_gl_dbg[1]++; return; }
    CmdDraw c = {0};
    uint32_t used = 1;
    if (g_d3d.decl) {
        layout_decl(g_d3d.decl, &c.L);
        used = 0;
        for (int k = 0; k < A_COUNT; ++k)
            if (c.L.a[k].present) {
                unsigned stream = (unsigned)c.L.a[k].stream;
                if (stream >= 16) { g_gl_dbg[3]++; return; }
                used |= 1u << stream;
            }
    } else {
        /* FVF layouts always use stream 0 and are determined entirely by the FVF word. */
        static Layout fvf_layout;
        static uint32_t previous_fvf;
        if (!fvf_layout.a[A_POS].present || previous_fvf != g_d3d.fvf) {
            layout_fvf(g_d3d.fvf, &fvf_layout);
            previous_fvf = g_d3d.fvf;
        }
        c.L = fvf_layout;
    }
    if (!c.L.a[A_POS].present) { g_gl_dbg[2]++; return; }
    c.mode = prim_mode(type, prims, &c.nv);
    if (!c.nv) return;
    uint32_t sbase[16];
    for (uint32_t streams = used; streams; streams &= streams - 1) {
        unsigned stream = (unsigned)__builtin_ctz(streams);
        if (up_vdata && stream == 0) {
            sbase[0] = up_vdata;
            c.sstride[0] = up_stride;
        } else {
            uint32_t vb = g_d3d.stream[stream].vb;
            if (!vb) { g_gl_dbg[3]++; return; }
            sbase[stream] = g_d3d_res[vb - 1].data + g_d3d.stream[stream].offset;
            c.sstride[stream] = g_d3d.stream[stream].stride;
            if (!sbase[stream]) { g_gl_dbg[3]++; return; }
        }
    }
    uint32_t first;
    if (indexed) { first = (uint32_t)((int32_t)min_index + base_vertex); c.count = num_vertices; }
    else { first = start; c.count = c.nv; }
    if (!c.count || c.count > 65536) return;
    c.indexed = (uint32_t)indexed;
    if (s_early_visibility && !up_vdata &&
        (c.mode == GL_TRIANGLES || c.mode == GL_TRIANGLE_STRIP || c.mode == GL_TRIANGLE_FAN)) {
        unsigned visibility = early_visibility(&c, first, sbase);
        if (s_early_visibility == 1 && visibility == 2) return;
        c.visibility_check = s_early_visibility == 2 && visibility == 1 ? 3 : visibility;
    }
    if (s_draw_distance && !up_vdata && beyond_draw_distance(&c, first, sbase)) {
        ++s_distance_skips;
        return;
    }
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
    const int position_stream = c.L.a[A_POS].stream;
    uint32_t vb = g_d3d.stream[position_stream].vb;
    if (!up_vdata && vb) {
        const D3DRes *buffer = &g_d3d_res[vb - 1];
        const uint32_t d3d_usage_dynamic = 0x200u;
        uint64_t stride = c.sstride[position_stream];
        uint64_t offset = g_d3d.stream[position_stream].offset + stride * first;
        if (buffer->kind == RES_VB && !(buffer->usage & d3d_usage_dynamic) && !buffer->locked &&
            offset <= buffer->size && stride * c.count <= buffer->size - offset) {
            c.vertex_serial = buffer->vertex_serial;
            c.vertex_offset = (uint32_t)offset;
        }
    }
#endif
    for (int s = 0; s < 2; s++) if (g_d3d.tss[s][1] > 1) rec_texture(g_d3d.tex[s]);
    {
        uint32_t need = (uint32_t)(sizeof(CmdDraw) + sizeof(RState) + sizeof(RMaterialTex) + sizeof(RTransforms) + sizeof(RLights)) + 64u + c.nv * 4u + 16u;
        for (uint32_t streams = used; streams; streams &= streams - 1) {
            unsigned s = (unsigned)__builtin_ctz(streams);
            need += (c.sstride[s] ? c.count * c.sstride[s] : 64u) + 16u;
        }
        if (!ensure(need)) { g_gl_dbg[3]++; return; }
    }
    if (s_submit_sample) {
        uint64_t before_state = host_os_perf_counter();
        c.state = rec_state();
        c.material = rec_material();
        c.transforms = rec_transforms();
        c.lights = rec_lights();
        s_submit_stats.state += host_os_perf_counter() - before_state;
    } else {
        c.state = rec_state();
        c.material = rec_material();
        c.transforms = rec_transforms();
        c.lights = rec_lights();
    }
    for (uint32_t streams = used; streams; streams &= streams - 1) {
        unsigned s = (unsigned)__builtin_ctz(streams);
        uint32_t n = c.sstride[s] ? c.count * c.sstride[s] : 64u;
        uint32_t vb = up_vdata && s == 0 ? 0 : g_d3d.stream[s].vb;
        c.soff[s] = rec_draw_buffer(&c, 1u << s, vb ? &g_d3d_res[vb - 1] : NULL,
                               sbase[s] + first * c.sstride[s], n);
        if (vb && (c.borrowed & (1u << s)) && s == (unsigned)c.L.a[A_POS].stream)
            c.bounds_serial = g_d3d_res[vb - 1].vertex_serial;
    }
    if (indexed) {
        uint32_t ib = up_idata, fmt = up_ifmt;
        D3DRes *buffer = NULL;
        if (!up_idata) {
            if (!g_d3d.ib) return;
            buffer = &g_d3d_res[g_d3d.ib - 1];
            fmt = buffer->fmt;
            ib = buffer->data + start * (fmt == 102 ? 4u : 2u);
        }
        c.ifmt = fmt;
        c.ioff = (up_idata ? 0 : base_vertex) - (int32_t)first;
        c.idata = rec_draw_buffer(&c, BORROWED_INDICES, buffer, ib,
                                  c.nv * (fmt == 102 ? 4u : 2u));
    }
    uint32_t o = arena_reserve(CMD_DRAW, sizeof c - sizeof(CmdHdr));
    c.h.type = CMD_DRAW; c.h.size = ((CmdHdr *)(s_arena[s_rec].buf + o))->size;
    memcpy(s_arena[s_rec].buf + o, &c, sizeof c);

}

void d3d_gl_draw(uint32_t type, int32_t base_vertex, uint32_t min_index, uint32_t num_vertices, uint32_t start,
                 uint32_t prims, int indexed, uint32_t up_vdata, uint32_t up_stride, uint32_t up_idata, uint32_t up_ifmt) {
    uint64_t begin = s_submit_sample ? host_os_perf_counter() : 0;
    uint64_t before_wait = g_gl_wait_ticks;
    rec_draw(type, base_vertex, min_index, num_vertices, start, prims, indexed,
             up_vdata, up_stride, up_idata, up_ifmt);
    if (begin) {
        s_submit_stats.draw += host_os_perf_counter() - begin;
        s_submit_stats.wait += g_gl_wait_ticks - before_wait;
        ++s_submit_stats.draws;
    }
}

static void exec_arena(Arena *a) {
    s_matrix_state = NULL;
    uint64_t list_start = host_os_perf_counter(), flips = 0;
    for (uint32_t o = 0; o < a->len;) {
        const CmdHdr *h = (const CmdHdr *)(a->buf + o);
        switch (h->type) {
        case CMD_DRAW: {
            const CmdDraw *c = (const CmdDraw *)h;
            R = (const RState *)(a->buf + c->state);
            M = (const RMaterialTex *)(a->buf + c->material);
            T = (const RTransforms *)(a->buf + c->transforms);
            RL = (const RLights *)(a->buf + c->lights);
            exec_draw(c, a->buf);
            break; }
        case CMD_CLEAR: {
            const CmdClear *c = (const CmdClear *)h;
            R = (const RState *)(a->buf + c->state);
            exec_clear(c->count, a->buf + c->rects, c->flags, c->color, c->z, c->stencil);
            break; }
        case CMD_FREE_VERTEX: host_free(((const CmdFreeVertex *)h)->address); break;
        case CMD_RELTEX: release_texture_now(((const CmdRelTex *)h)->i); break;
        case CMD_TEX: { const CmdTex *c = (const CmdTex *)h; exec_texture(c->i, &c->r, c->off, a->buf); break; }
        case CMD_PRESENT: {
            const CmdPresent *present = (const CmdPresent *)h;
            void d3d_gl_apply_gamma(void), d3d_gl_frame_check(uint32_t);
            uint64_t t0 = host_os_perf_counter();
            d3d_gl_apply_gamma();
            d3d_gl_frame_check(present->frame);
            if (present->frame % 120u == 0 && (s_bounds_hits || s_bounds_misses)) {
                host_log("  visibility bounds: %u reused, %u scanned, %llu vertex reads avoided",
                         s_bounds_hits, s_bounds_misses, (unsigned long long)s_bounds_vertices);
                host_log("  ready-made vertices: %u draws, %u stored, %u converted, half used %u KiB, %u switches",
                         s_cv_hits, s_cv_stores, s_cv_other, s_cv_used >> 10, s_cv_switches);
                s_cv_hits = s_cv_stores = s_cv_other = 0;
                s_bounds_hits = s_bounds_misses = 0;
                s_bounds_vertices = 0;
            }
            uint32_t input_to_submit = present->jump_sample ? host_os_ticks_ms() - present->jump_sample : 0;
            for (int i = 0; i < D3D_GL_TIMINGS; i++) {
                __atomic_fetch_add(&g_gl_t[i], s_gl_t[i], __ATOMIC_RELAXED);
                s_gl_t[i] = 0;
            }
            host_gfx_present();
            if (present->jump_sample)
                host_log("  input: Cross sample to swap submission, frame %u: %u ms", present->frame + 1u,
                         input_to_submit);
#ifdef __vita__
            s_rendered_frame = present->frame + 1u;
            if ((s_rendered_frame % 600u) == 0u) pmw2_cpu_report();
#endif
            uint64_t flip = host_os_perf_counter() - t0;
            g_gl_swap_ticks += flip;
            flips += flip;
            s_time_frame = (present->frame + 1u) % TIME_EVERY == 0;
            ++s_cv_frame;
            break; }
        default: break;
        }
        o += h->size;
    }
    g_gl_draw_ticks += host_os_perf_counter() - list_start - flips;
    a->len = 0;
    a->state = a->material = a->transforms = a->vertex_bytes = 0;
    __atomic_store_n(&s_completed_epoch, a->epoch, __ATOMIC_RELEASE);
    a->lights = 0;
    memset(a->copies, 0, sizeof a->copies);
}
/* Hands the recorded commands to the renderer (inline mode: runs them). Also done in the middle of a frame when
 * the list grows past 8 MB: while loading a level the game draws for seconds without a flip, and the list
 * grew until memory ran out (test 13 crash). */
static void handoff(void) {
    s_arena[s_rec].epoch = s_record_epoch++;
    if (!s_record_epoch) s_record_epoch = 1;
    if (s_threaded <= 0) { exec_arena(&s_arena[s_rec]); return; }
    uint64_t t0 = host_os_perf_counter();
    while (__atomic_load_n(&s_busy, __ATOMIC_ACQUIRE)) host_os_event_wait(s_done, 100);
    g_gl_wait_ticks += host_os_perf_counter() - t0;
    s_exec = s_rec;
    s_rec ^= 1;
    __atomic_store_n(&s_busy, 1, __ATOMIC_RELEASE);
    host_os_event_signal(s_go);
}
static void render_thread(void *arg) {
    (void)arg;
    host_gfx_thread_attach();
#ifdef __vita__
    void host_port_lectures(uint64_t *ticks, uint64_t *octets, uint32_t *n);
    uint64_t read_ticks, read_bytes;
    uint32_t reads;
    pmw2_cpu_register_current("render_gl", PMW2_ROLE_RENDER, PMW2_CORE_USER1);
    uint32_t last_present = host_os_ticks_ms();
    uint32_t displayed_frame = 0;
    int displayed = 0, loading_shown = 0;
    uint32_t loading_start_ms = 0, last_loading_ms = 0, last_act_ms = 0, anim_tick = 0;
    uint64_t last_act = 0;
    char path[128];
    int dir;
    int64_t size;
    host_os_data_path("no_loading_screen", path, sizeof path);
    int loading_enabled = host_os_stat(path, &dir, &size) != 0;
#endif
    for (;;) {
        while (!__atomic_load_n(&s_busy, __ATOMIC_ACQUIRE)) {
#ifdef __vita__
            if (loading_enabled && displayed) {
                uint32_t now_ms = host_os_ticks_ms();
                if (!loading_shown && now_ms - last_present >= 1000u) {
                    loading_shown = 1;
                    loading_start_ms = now_ms;
                    last_loading_ms = now_ms;
                    host_port_lectures(&read_ticks, &read_bytes, &reads);
                    last_act = reads + __atomic_load_n(&g_host_load_activity, __ATOMIC_RELAXED);
                    last_act_ms = now_ms;
                    anim_tick = 0;
                    host_gfx_update_loading(0, 0, 1, 1);
                } else if (loading_shown && now_ms - last_loading_ms >= 90u) {
                    host_port_lectures(&read_ticks, &read_bytes, &reads);
                    uint64_t cur_act = reads + __atomic_load_n(&g_host_load_activity, __ATOMIC_RELAXED);
                    if (cur_act != last_act) {
                        last_act = cur_act;
                        last_act_ms = now_ms;
                        anim_tick++;
                    }
                    int active = (now_ms - last_act_ms) < 4000u;
                    host_gfx_update_loading(anim_tick, now_ms - loading_start_ms, active, 0);
                    last_loading_ms = now_ms;
                }
            }
#endif
            #ifdef __vita__
            host_os_event_wait(s_go, loading_shown ? 50 : 100);
#else
            host_os_event_wait(s_go, 100);
#endif
        }
        exec_arena(&s_arena[s_exec]);
#ifdef __vita__
        if (s_rendered_frame != displayed_frame) {
            displayed_frame = s_rendered_frame;
            last_present = host_os_ticks_ms();
            displayed = 1;
            loading_shown = 0;
        }
#endif
        __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
        host_os_event_signal(s_done);
    }
}
void d3d_gl_present(uint32_t frame) {
    if (!s_ready) return;
    if (s_threaded < 0) {
        char path[512];
        int dir; int64_t sz;
        host_os_data_path("nothread", path, sizeof path);
        s_threaded = !getenv("PMW2_NOTHREAD") && host_os_stat(path, &dir, &sz) != 0;
        if (s_threaded) {
            s_go = host_os_event_create();
            s_done = host_os_event_create();
            host_gfx_thread_detach();
            if (!host_os_thread_create(render_thread, NULL, 256u * 1024u)) { s_threaded = 0; host_gfx_thread_attach(); }
        }
        host_os_data_path("draw_distance.txt", path, sizeof path);
        FILE *distance = fopen(path, "r");
        if (distance) {
            float range;
            if (fscanf(distance, "%f", &range) == 1 && isfinite(range) && range > 0.f) {
                s_draw_distance = range;
                host_log("  experimental draw distance: %.1f view units for non-blended 3D draws", range);
            }
            fclose(distance);
        }
        host_os_data_path("copy_vertices", path, sizeof path);
        s_borrow_vertices = s_threaded && !getenv("PMW2_COPY_VERTICES") && host_os_stat(path, &dir, &sz) != 0;
        host_os_data_path("late_visibility", path, sizeof path);
        if (s_borrow_vertices && host_os_stat(path, &dir, &sz) != 0 && !getenv("PMW2_LATE_VISIBILITY"))
            s_early_visibility = getenv("PMW2_VISIBILITY_SHADOW") ? 2 : 1;
        host_log("  early visibility: %s", s_early_visibility == 2 ? "shadow" : s_early_visibility ? "enabled" : "disabled");
        host_log("  direct vertex/index buffers: %s", s_borrow_vertices ? "enabled" : "disabled");
        g_gl_thread_on = s_threaded;
        host_log("  renderer: %s", s_threaded ? "own thread (second core), one frame behind the game" : "on the game thread");
    }
    if (s_early_visibility && frame % 120u == 0 && (s_early_out || s_early_keep)) {
        host_log("  early visibility: %u outside, %u kept", s_early_out, s_early_keep);
        s_early_out = s_early_keep = 0;
    }
    if (s_draw_distance && frame % 120u == 0) {
        host_log("  draw distance: %u submissions skipped in the last interval", s_distance_skips);
        s_distance_skips = 0;
    }
    if (s_submit_sample && s_submit_stats.draws)
        ++s_submit_stats.frames;
    if (frame % 120u == 0 && s_submit_stats.frames) {
        double ms = 1000.0 / (double)host_os_perf_frequency() / s_submit_stats.frames;
        uint64_t measured = s_submit_stats.geometry + s_submit_stats.state + s_submit_stats.wait;
        uint64_t other = s_submit_stats.draw > measured ? s_submit_stats.draw - measured : 0;
        host_log("  Draw submission sampled: %u frames, %u calls; geometry copies %.2f ms (%.1f KiB), state %.2f ms, handoff wait %.2f ms, other %.2f ms per sampled frame",
                 s_submit_stats.frames, s_submit_stats.draws, s_submit_stats.geometry * ms,
                 (double)s_submit_stats.bytes / (1024.0 * s_submit_stats.frames),
                 s_submit_stats.state * ms, s_submit_stats.wait * ms, other * ms);
        memset(&s_submit_stats, 0, sizeof s_submit_stats);
    }
    s_submit_sample = (frame % 17u == 0);
    if (frame % 120u == 0 && (s_state_records || s_light_records)) {
        host_log("  render snapshots: %u general, %u light records", s_state_records, s_light_records);
        s_state_records = s_light_records = 0;
    }
    if ((s_borrowed_bytes || g_d3d_vertex_rotations) && frame % 120u == 0) {
        host_log("  direct vertex/index buffers: %llu KiB referenced, %u rotations, %llu KiB copied at lock",
                 (unsigned long long)(s_borrowed_bytes >> 10), g_d3d_vertex_rotations,
                 (unsigned long long)(g_d3d_vertex_rotation_bytes >> 10));
        s_borrowed_bytes = g_d3d_vertex_rotation_bytes = 0;
        g_d3d_vertex_rotations = 0;
    }
    CmdPresent c = {{CMD_PRESENT, 0}, frame, pmw2_jump_sample(frame)};
    uint32_t o = arena_reserve(CMD_PRESENT, sizeof c - sizeof(CmdHdr));
    c.h.size = ((CmdHdr *)(s_arena[s_rec].buf + o))->size;
    memcpy(s_arena[s_rec].buf + o, &c, sizeof c);
    handoff();
}

uint64_t d3d_gl_upload_bytes(void) { uint64_t b = s_upload_bytes; s_upload_bytes = 0; return b; }
