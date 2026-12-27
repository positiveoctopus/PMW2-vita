/* Native C / ARM NEON replacements for PMW2's D3DX9 DXT texture loading hotspots.
 *
 * Profiling on Linux & real PS Vita hardware (Build 4 journal) showed that 99.9% of the
 * 27-30 s level load time is CPU-bound inside D3DX9's software DXT decode/encode pipeline
 * (ReadFile is only ~24 ms). Replacing these hot routines with native C/NEON eliminates
 * x87 stack emulation and indirect-call overhead while staying verified against *_guest().
 *
 * Overridden functions (runtime/pmw2/overrides.txt):
 *   0x00593481  Decode565(ecx=c565, eax=out_rgba4)
 *   0x00594805  DecodeDXT1(out_va, src_va)              [__stdcall, ret 8]
 *   0x00594945  DecodeDXT3(out_va, src_va)              [__stdcall, ret 8]
 *   0x005949C8  DecodeDXT5(out_va, src_va)              [__stdcall, ret 8]
 *   0x00593A0D  OptimizeRGB(outA, outB, rgb16, nsteps)  [__stdcall, ret 16]
 *   0x00593F84  EncodeDXT1Color(eax=src, dst, a, dith)  [__stdcall + eax, ret 12]
 *   0x00594B04  EncodeDXT1(dst_va, src_va, dither)      [__stdcall, ret 12]
 *   0x00589542  CD3DXCodec_DXT::DecodeRow(ecx=this,...) [__thiscall, ret 12]
 */
#include "host.h"

/* Sampling build only: report this function by its own address, not as part of its caller. */
#ifdef PMW2_PROFILE
#define PROFILE_NATIVE(va) HOST_PROFILE_MARK(va)
#else
#define PROFILE_NATIVE(va) ((void)0)
#endif
extern volatile uint64_t g_host_load_activity;
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

/* Exact IEEE-754 float constants copied from PMW2_flat.exe .rdata */
static const float K_INV31  = 0.032258063554763794f;  /* 0x3D042108 (0x6483A4) */
static const float K_INV63  = 0.015873016789555550f;  /* 0x3C820821 (0x64B9B4) */
static const float K_1_3    = 0.333333343267440796f;  /* 0x3EAAAAAB (0x64752C) */
static const float K_2_3    = 0.666666686534881592f;  /* 0x3F2AAAAB (0x647890) */
static const float K_INV15  = 0.066666670143604279f;  /* 0x3D888889 (0x648498) */
static const float K_INV255 = 0.003921568859368563f;  /* 0x3B808081 (0x647B20) */
static const float K_INV7   = 0.142857149243354797f;  /* 0x3E124925 (0x647B2C) */
static const float K_INV5   = 0.200000002980232239f;  /* 0x3E4CCCCD (0x647508) */

static const float K_LUM_R  = 0.297036647796630859f;  /* 0x6BA848 */
static const float K_LUM_G  = 1.0f;                   /* 0x6BA84C */
static const float K_LUM_B  = 0.100782781839370728f;  /* 0x6BA850 */
static const float K_ILUM_R = 3.366588115692138672f;  /* 0x6BA858 */
static const float K_ILUM_G = 1.0f;                   /* 0x6BA85C */
static const float K_ILUM_B = 9.922329902648925781f;  /* 0x6BA860 */

static inline int trunc_i32(float v) {
    /* x87 fldcw |= 0xC00 (truncate toward zero) followed by fistp */
    return (int)(int32_t)v;
}

static inline void decode_565_native(uint16_t c, float out[4]) {
    out[0] = (float)((c >> 11) & 31u) * K_INV31;
    out[1] = (float)((c >> 5)  & 63u) * K_INV63;
    out[2] = (float)( c        & 31u) * K_INV31;
    out[3] = 1.0f;
}

static inline uint16_t encode_565_native(float r, float g, float b) {
    if (r < 0.0f) r = 0.0f; else if (r > 1.0f) r = 1.0f;
    if (g < 0.0f) g = 0.0f; else if (g > 1.0f) g = 1.0f;
    if (b < 0.0f) b = 0.0f; else if (b > 1.0f) b = 1.0f;
    uint32_t ri = (uint32_t)trunc_i32(r * 31.0f + 0.5f);
    uint32_t gi = (uint32_t)trunc_i32(g * 63.0f + 0.5f);
    uint32_t bi = (uint32_t)trunc_i32(b * 31.0f + 0.5f);
    return (uint16_t)((ri << 11) | (gi << 5) | bi);
}

static void dxt1_decode_native(float *dst, const uint8_t *src) {
    uint16_t c0 = (uint16_t)(src[0] | ((uint16_t)src[1] << 8));
    uint16_t c1 = (uint16_t)(src[2] | ((uint16_t)src[3] << 8));
    uint32_t bits = (uint32_t)src[4] | ((uint32_t)src[5] << 8) |
                    ((uint32_t)src[6] << 16) | ((uint32_t)src[7] << 24);

    float pal[4][4];
    decode_565_native(c0, pal[0]);
    decode_565_native(c1, pal[1]);

    if (c0 <= c1) {
        pal[2][0] = (pal[1][0] - pal[0][0]) * 0.5f + pal[0][0];
        pal[2][1] = (pal[1][1] - pal[0][1]) * 0.5f + pal[0][1];
        pal[2][2] = (pal[1][2] - pal[0][2]) * 0.5f + pal[0][2];
        pal[2][3] = (pal[1][3] - pal[0][3]) * 0.5f + pal[0][3];
        pal[3][0] = 0.0f; pal[3][1] = 0.0f; pal[3][2] = 0.0f; pal[3][3] = 0.0f;
    } else {
        float dr = pal[1][0] - pal[0][0];
        float dg = pal[1][1] - pal[0][1];
        float db = pal[1][2] - pal[0][2];
        float da = pal[1][3] - pal[0][3];
        pal[2][0] = dr * K_1_3 + pal[0][0];
        pal[2][1] = dg * K_1_3 + pal[0][1];
        pal[2][2] = db * K_1_3 + pal[0][2];
        pal[2][3] = da * K_1_3 + pal[0][3];
        pal[3][0] = dr * K_2_3 + pal[0][0];
        pal[3][1] = dg * K_2_3 + pal[0][1];
        pal[3][2] = db * K_2_3 + pal[0][2];
        pal[3][3] = da * K_2_3 + pal[0][3];
    }

#if defined(__ARM_NEON)
    float32x4_t p0 = vld1q_f32(pal[0]);
    float32x4_t p1 = vld1q_f32(pal[1]);
    float32x4_t p2 = vld1q_f32(pal[2]);
    float32x4_t p3 = vld1q_f32(pal[3]);
    float32x4_t pv[4] = {p0, p1, p2, p3};
    for (int i = 0; i < 16; ++i) {
        vst1q_f32(dst + i * 4, pv[bits & 3u]);
        bits >>= 2;
    }
#else
    for (int i = 0; i < 16; ++i) {
        memcpy(dst + i * 4, pal[bits & 3u], 16);
        bits >>= 2;
    }
#endif
}

static void dxt3_decode_native(float *dst, const uint8_t *src) {
    dxt1_decode_native(dst, src + 8);
    uint32_t lo = (uint32_t)src[0] | ((uint32_t)src[1] << 8) |
                  ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
    uint32_t hi = (uint32_t)src[4] | ((uint32_t)src[5] << 8) |
                  ((uint32_t)src[6] << 16) | ((uint32_t)src[7] << 24);
    for (int i = 0; i < 8; ++i) {
        dst[i * 4 + 3] = (float)(lo & 0xFu) * K_INV15;
        lo >>= 4;
    }
    for (int i = 8; i < 16; ++i) {
        dst[i * 4 + 3] = (float)(hi & 0xFu) * K_INV15;
        hi >>= 4;
    }
}

static void dxt5_decode_native(float *dst, const uint8_t *src) {
    dxt1_decode_native(dst, src + 8);
    uint8_t a0_b = src[0], a1_b = src[1];
    float ap[8];
    ap[0] = (float)a0_b * K_INV255;
    ap[1] = (float)a1_b * K_INV255;
    if (a0_b > a1_b) {
        for (int k = 1; k < 7; ++k)
            ap[k + 1] = ((float)(7 - k) * ap[0] + (float)k * ap[1]) * K_INV7;
    } else {
        for (int k = 1; k < 5; ++k)
            ap[k + 1] = ((float)(5 - k) * ap[0] + (float)k * ap[1]) * K_INV5;
        ap[6] = 0.0f;
        ap[7] = 1.0f;
    }
    uint32_t bits0 = (uint32_t)src[2] | ((uint32_t)src[3] << 8) | ((uint32_t)src[4] << 16);
    for (int i = 0; i < 8; ++i) {
        dst[i * 4 + 3] = ap[bits0 & 7u];
        bits0 >>= 3;
    }
    uint32_t bits1 = (uint32_t)src[5] | ((uint32_t)src[6] << 8) | ((uint32_t)src[7] << 16);
    for (int i = 8; i < 16; ++i) {
        dst[i * 4 + 3] = ap[bits1 & 7u];
        bits1 >>= 3;
    }
}

/* Native port of D3DX9 OptimizeRGB (sub_00593A0D). */
static void optimize_rgb_native(float outA[3], float outB[3], const float rgb16[64], uint32_t nsteps) {
    static const float pC3[3] = {1.0f, 0.5f, 0.0f};
    static const float pD3[3] = {0.0f, 0.5f, 1.0f};
    static const float pC4[4] = {1.0f, 0.666666686534881592f, 0.333333343267440796f, 0.0f};
    static const float pD4[4] = {0.0f, 0.333333343267440796f, 0.666666686534881592f, 1.0f};

    const float *pC = (nsteps == 3u) ? pC3 : pC4;
    const float *pD = (nsteps == 3u) ? pD3 : pD4;

    float minR = K_LUM_R, minG = K_LUM_G, minB = K_LUM_B;
    float maxR = 0.0f, maxG = 0.0f, maxB = 0.0f;

    for (int i = 0; i < 16; ++i) {
        float r = rgb16[i * 4 + 0];
        float g = rgb16[i * 4 + 1];
        float b = rgb16[i * 4 + 2];
        if (r < minR) minR = r;
        if (g < minG) minG = g;
        if (b < minB) minB = b;
        if (r > maxR) maxR = r;
        if (g > maxG) maxG = g;
        if (b > maxB) maxB = b;
    }

    float dr = maxR - minR;
    float dg = maxG - minG;
    float db = maxB - minB;
    float diag_len2 = dr * dr + dg * dg + db * db;
    if (diag_len2 < 1.175494351e-38f) {
        outA[0] = minR; outA[1] = minG; outA[2] = minB;
        outB[0] = maxR; outB[1] = maxG; outB[2] = maxB;
        return;
    }

    float inv_len2 = 1.0f / diag_len2;
    float dirR = dr * inv_len2;
    float dirG = dg * inv_len2;
    float dirB = db * inv_len2;
    float midR = (maxR + minR) * 0.5f;
    float midG = (maxG + minG) * 0.5f;
    float midB = (maxB + minB) * 0.5f;

    float fDir[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 16; ++i) {
        float cr = (rgb16[i * 4 + 0] - midR) * dirR;
        float cg = (rgb16[i * 4 + 1] - midG) * dirG;
        float cb = (rgb16[i * 4 + 2] - midB) * dirB;
        float t0 = cr + cg + cb;
        float t1 = cr + cg - cb;
        float t2 = cr - cg + cb;
        float t3 = cr - cg - cb;
        fDir[0] += t0 * t0;
        fDir[1] += t1 * t1;
        fDir[2] += t2 * t2;
        fDir[3] += t3 * t3;
    }

    float best_dir = fDir[0];
    int best_idx = 0;
    for (int k = 1; k < 4; ++k) {
        if (fDir[k] > best_dir) {
            best_dir = fDir[k];
            best_idx = k;
        }
    }
    if (best_idx & 2) { float t = minG; minG = maxG; maxG = t; }
    if (best_idx & 1) { float t = minB; minB = maxB; maxB = t; }

    if (diag_len2 < 0.000244140625f) { /* 1/4096 */
        outA[0] = minR; outA[1] = minG; outA[2] = minB;
        outB[0] = maxR; outB[1] = maxG; outB[2] = maxB;
        return;
    }

    float fSteps = (float)(nsteps - 1u);
    const float eps_stop = 1.52587890625e-5f; /* 1/65536 */

    for (int iter = 0; iter < 8; ++iter) {
        float pal[4][3];
        for (uint32_t s = 0; s < nsteps; ++s) {
            pal[s][0] = minR * pC[s] + maxR * pD[s];
            pal[s][1] = minG * pC[s] + maxG * pD[s];
            pal[s][2] = minB * pC[s] + maxB * pD[s];
        }
        float vx = maxR - minR;
        float vy = maxG - minG;
        float vz = maxB - minB;
        float vlen2 = vx * vx + vy * vy + vz * vz;
        if (vlen2 < 0.000244140625f) break;

        float scale = fSteps / vlen2;
        float sx = vx * scale, sy = vy * scale, sz = vz * scale;

        float d2X = 0.0f, d2Y = 0.0f;
        float dXr = 0.0f, dXg = 0.0f, dXb = 0.0f;
        float dYr = 0.0f, dYg = 0.0f, dYb = 0.0f;

        for (int i = 0; i < 16; ++i) {
            float pr = rgb16[i * 4 + 0];
            float pg = rgb16[i * 4 + 1];
            float pb = rgb16[i * 4 + 2];
            float dot = (pr - minR) * sx + (pg - minG) * sy + (pb - minB) * sz;
            uint32_t step;
            if (dot <= 0.0f) step = 0;
            else if (dot >= fSteps) step = nsteps - 1u;
            else step = (uint32_t)trunc_i32(dot + 0.5f);

            float er = pal[step][0] - pr;
            float eg = pal[step][1] - pg;
            float eb = pal[step][2] - pb;

            float fX = pC[step] * 0.125f;
            float fY = pD[step] * 0.125f;
            d2X += fX * pC[step];
            dXr += fX * er;
            dXg += fX * eg;
            dXb += fX * eb;
            d2Y += fY * pD[step];
            dYr += fY * er;
            dYg += fY * eg;
            dYb += fY * eb;
        }

        if (d2X > 0.0f) {
            float f = -1.0f / d2X;
            minR += dXr * f;
            minG += dXg * f;
            minB += dXb * f;
        }
        if (d2Y > 0.0f) {
            float f = -1.0f / d2Y;
            maxR += dYr * f;
            maxG += dYg * f;
            maxB += dYb * f;
        }

        if ((dXr * dXr < eps_stop) && (dXg * dXg < eps_stop) && (dXb * dXb < eps_stop) &&
            (dYr * dYr < eps_stop) && (dYg * dYg < eps_stop) && (dYb * dYb < eps_stop)) {
            break;
        }
    }

    outA[0] = minR; outA[1] = minG; outA[2] = minB;
    outB[0] = maxR; outB[1] = maxG; outB[2] = maxB;
}

/* Native port of D3DX9 EncodeDXT1Color (sub_00593F84). */
static void dxt1_encode_color_native(uint8_t out_block[8], const float src[64], int allow_alpha, int dither) {
    uint32_t nsteps = 4u;
    if (allow_alpha) {
        int ntrans = 0;
        for (int i = 0; i < 16; ++i) {
            if (src[i * 4 + 3] < 0.5f) ntrans++;
        }
        if (ntrans == 16) {
            /* Fully transparent block: c0=0, c1=0xFFFF, bits=0xFFFFFFFF */
            out_block[0] = 0; out_block[1] = 0;
            out_block[2] = 0xFF; out_block[3] = 0xFF;
            out_block[4] = 0xFF; out_block[5] = 0xFF;
            out_block[6] = 0xFF; out_block[7] = 0xFF;
            return;
        }
        if (ntrans > 0) nsteps = 3u;
    }

    float err[16][3];
    if (dither) memset(err, 0, sizeof err);

    float lum_block[64];
    for (int i = 0; i < 16; ++i) {
        float r = src[i * 4 + 0];
        float g = src[i * 4 + 1];
        float b = src[i * 4 + 2];
        if (dither) {
            r += err[i][0];
            g += err[i][1];
            b += err[i][2];
        }
        float cr = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
        float cg = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
        float cb = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);

        float qr = (float)trunc_i32(cr * 31.0f + 0.5f) * K_INV31;
        float qg = (float)trunc_i32(cg * 63.0f + 0.5f) * K_INV63;
        float qb = (float)trunc_i32(cb * 31.0f + 0.5f) * K_INV31;

        if (dither) {
            float er = r - qr, eg = g - qg, eb = b - qb;
            int x = i & 3;
            if (x != 3) {
                err[i + 1][0] += er * 0.4375f;
                err[i + 1][1] += eg * 0.4375f;
                err[i + 1][2] += eb * 0.4375f;
            }
            if (i < 12) {
                if (x != 0) {
                    err[i + 3][0] += er * 0.1875f;
                    err[i + 3][1] += eg * 0.1875f;
                    err[i + 3][2] += eb * 0.1875f;
                }
                err[i + 4][0] += er * 0.3125f;
                err[i + 4][1] += eg * 0.3125f;
                err[i + 4][2] += eb * 0.3125f;
                if (x != 3) {
                    err[i + 5][0] += er * 0.0625f;
                    err[i + 5][1] += eg * 0.0625f;
                    err[i + 5][2] += eb * 0.0625f;
                }
            }
        }

        lum_block[i * 4 + 0] = qr * K_LUM_R;
        lum_block[i * 4 + 1] = qg * K_LUM_G;
        lum_block[i * 4 + 2] = qb * K_LUM_B;
        lum_block[i * 4 + 3] = 1.0f;
    }

    float optA[3], optB[3];
    optimize_rgb_native(optA, optB, lum_block, nsteps);

    uint16_t wA = encode_565_native(optA[0] * K_ILUM_R, optA[1] * K_ILUM_G, optA[2] * K_ILUM_B);
    uint16_t wB = encode_565_native(optB[0] * K_ILUM_R, optB[1] * K_ILUM_G, optB[2] * K_ILUM_B);

    float cA4[4], cB4[4];
    decode_565_native(wA, cA4);
    decode_565_native(wB, cB4);
    float lA[3] = { cA4[0] * K_LUM_R, cA4[1] * K_LUM_G, cA4[2] * K_LUM_B };
    float lB[3] = { cB4[0] * K_LUM_R, cB4[1] * K_LUM_G, cB4[2] * K_LUM_B };

    /* D3DX ordering: 3-step requires c0 <= c1; 4-step requires c0 > c1 (or c0 == c1) */
    uint16_t c0, c1;
    float pal[4][3];
    int want_3 = (nsteps == 3u);
    int is_le = (wA <= wB);
    if (want_3 == is_le) {
        c0 = wA; c1 = wB;
        pal[0][0] = lA[0]; pal[0][1] = lA[1]; pal[0][2] = lA[2];
        pal[1][0] = lB[0]; pal[1][1] = lB[1]; pal[1][2] = lB[2];
    } else {
        c0 = wB; c1 = wA;
        pal[0][0] = lB[0]; pal[0][1] = lB[1]; pal[0][2] = lB[2];
        pal[1][0] = lA[0]; pal[1][1] = lA[1]; pal[1][2] = lA[2];
    }

    out_block[0] = (uint8_t)(c0 & 0xFFu);
    out_block[1] = (uint8_t)(c0 >> 8);
    out_block[2] = (uint8_t)(c1 & 0xFFu);
    out_block[3] = (uint8_t)(c1 >> 8);

    float dr = pal[1][0] - pal[0][0];
    float dg = pal[1][1] - pal[0][1];
    float db = pal[1][2] - pal[0][2];

    static const uint32_t map3[3] = {0u, 2u, 1u};
    static const uint32_t map4[4] = {0u, 2u, 3u, 1u};
    const uint32_t *imap;

    if (nsteps == 3u) {
        imap = map3;
        pal[2][0] = dr * 0.5f + pal[0][0];
        pal[2][1] = dg * 0.5f + pal[0][1];
        pal[2][2] = db * 0.5f + pal[0][2];
        pal[3][0] = 0.0f; pal[3][1] = 0.0f; pal[3][2] = 0.0f;
    } else {
        imap = map4;
        pal[2][0] = dr * K_1_3 + pal[0][0];
        pal[2][1] = dg * K_1_3 + pal[0][1];
        pal[2][2] = db * K_1_3 + pal[0][2];
        pal[3][0] = dr * K_2_3 + pal[0][0];
        pal[3][1] = dg * K_2_3 + pal[0][1];
        pal[3][2] = db * K_2_3 + pal[0][2];
    }

    float fSteps = (float)(nsteps - 1u);
    float scale = 0.0f;
    if (c0 != c1) {
        float len2 = dr * dr + dg * dg + db * db;
        if (len2 > 0.0f) scale = fSteps / len2;
    }
    float sx = dr * scale, sy = dg * scale, sz = db * scale;

    if (dither) memset(err, 0, sizeof err);
    uint32_t bits = 0;

    for (int i = 0; i < 16; ++i) {
        if (nsteps == 3u && src[i * 4 + 3] < 0.5f) {
            bits = (bits >> 2) | 0xC0000000u;
            continue;
        }
        float r = src[i * 4 + 0] * K_LUM_R;
        float g = src[i * 4 + 1] * K_LUM_G;
        float b = src[i * 4 + 2] * K_LUM_B;
        if (dither) {
            r += err[i][0];
            g += err[i][1];
            b += err[i][2];
        }
        float dot = (r - pal[0][0]) * sx + (g - pal[0][1]) * sy + (b - pal[0][2]) * sz;
        uint32_t code;
        if (dot <= 0.0f) code = 0u;
        else if (dot >= fSteps) code = 1u;
        else code = imap[(uint32_t)trunc_i32(dot + 0.5f)];

        bits = (bits >> 2) | (code << 30);

        if (dither) {
            /* In D3DX, error is scaled by lum_block[i].a (always 1.0f) */
            float er = r - pal[code][0];
            float eg = g - pal[code][1];
            float eb = b - pal[code][2];
            int x = i & 3;
            if (x != 3) {
                err[i + 1][0] += er * 0.4375f;
                err[i + 1][1] += eg * 0.4375f;
                err[i + 1][2] += eb * 0.4375f;
            }
            if (i < 12) {
                if (x != 0) {
                    err[i + 3][0] += er * 0.1875f;
                    err[i + 3][1] += eg * 0.1875f;
                    err[i + 3][2] += eb * 0.1875f;
                }
                err[i + 4][0] += er * 0.3125f;
                err[i + 4][1] += eg * 0.3125f;
                err[i + 4][2] += eb * 0.3125f;
                if (x != 3) {
                    err[i + 5][0] += er * 0.0625f;
                    err[i + 5][1] += eg * 0.0625f;
                    err[i + 5][2] += eb * 0.0625f;
                }
            }
        }
    }

    out_block[4] = (uint8_t)(bits & 0xFFu);
    out_block[5] = (uint8_t)((bits >> 8) & 0xFFu);
    out_block[6] = (uint8_t)((bits >> 16) & 0xFFu);
    out_block[7] = (uint8_t)((bits >> 24) & 0xFFu);
}

/* ---- Guest ABI entry points ---- */

/* 0x00593481: Decode565(ecx = uint16 c565, eax = float out[4]) -> cdecl/reg, ret */
void sub_00593481(void) {
    PROFILE_NATIVE(0x00593481u);
    float *out = (float *)G2H(g_eax);
    decode_565_native((uint16_t)(g_ecx & 0xFFFFu), out);
    g_esp += 4u;
}

/* 0x00594805: DecodeDXT1(float out[64], const uint8_t src[8]) -> stdcall ret 8, eax=0 */
void sub_00594805(void) {
    PROFILE_NATIVE(0x00594805u);
    uint32_t out_va = ARG(0);
    uint32_t src_va = ARG(1);
    dxt1_decode_native((float *)G2H(out_va), (const uint8_t *)G2H(src_va));
    g_host_load_activity++;
    STDCALL_RET(2, 0u);
}

/* 0x00594945: DecodeDXT3(float out[64], const uint8_t src[16]) -> stdcall ret 8, eax=0 */
void sub_00594945(void) {
    PROFILE_NATIVE(0x00594945u);
    uint32_t out_va = ARG(0);
    uint32_t src_va = ARG(1);
    dxt3_decode_native((float *)G2H(out_va), (const uint8_t *)G2H(src_va));
    g_host_load_activity++;
    STDCALL_RET(2, 0u);
}

/* 0x005949C8: DecodeDXT5(float out[64], const uint8_t src[16]) -> stdcall ret 8, eax=0 */
void sub_005949C8(void) {
    PROFILE_NATIVE(0x005949C8u);
    uint32_t out_va = ARG(0);
    uint32_t src_va = ARG(1);
    dxt5_decode_native((float *)G2H(out_va), (const uint8_t *)G2H(src_va));
    g_host_load_activity++;
    STDCALL_RET(2, 0u);
}

/* 0x00593A0D: OptimizeRGB(float outA[3], float outB[3], const float rgb16[64], uint32_t nsteps) -> stdcall ret 16 */
void sub_00593A0D(void) {
    PROFILE_NATIVE(0x00593A0Du);
    uint32_t outA_va = ARG(0);
    uint32_t outB_va = ARG(1);
    uint32_t rgb_va  = ARG(2);
    uint32_t nsteps  = ARG(3);
    optimize_rgb_native((float *)G2H(outA_va), (float *)G2H(outB_va), (const float *)G2H(rgb_va), nsteps);
    g_host_load_activity++;
    STDCALL_RET(4, 0u);
}

/* 0x00593F84: EncodeDXT1Color(eax = const float src[64], dst_va, allow_alpha, dither) -> stdcall ret 12, eax=0 */
void sub_00593F84(void) {
    PROFILE_NATIVE(0x00593F84u);
    uint32_t src_va      = g_eax;
    uint32_t dst_va      = ARG(0);
    uint32_t allow_alpha = ARG(1);
    uint32_t dither      = ARG(2);
    dxt1_encode_color_native((uint8_t *)G2H(dst_va), (const float *)G2H(src_va),
                             allow_alpha != 0u, dither != 0u);
    g_host_load_activity++;
    STDCALL_RET(3, 0u);
}

/* 0x00594B04: EncodeDXT1(dst_va, src_va, dither) -> stdcall ret 12, eax=0 */
void sub_00594B04(void) {
    PROFILE_NATIVE(0x00594B04u);
    uint32_t dst_va = ARG(0);
    uint32_t src_va = ARG(1);
    uint32_t dither = ARG(2);
    const float *src = (const float *)G2H(src_va);
    float dithered[64];

    if (dither != 0u) {
        float aerr[16];
        memset(aerr, 0, sizeof aerr);
        for (int i = 0; i < 16; ++i) {
            dithered[i * 4 + 0] = src[i * 4 + 0];
            dithered[i * 4 + 1] = src[i * 4 + 1];
            dithered[i * 4 + 2] = src[i * 4 + 2];
            float a = src[i * 4 + 3] + aerr[i];
            float q = (float)trunc_i32(a + 0.5f);
            dithered[i * 4 + 3] = q;
            float e = a - q;
            int x = i & 3;
            if (x != 3) aerr[i + 1] += e * 0.4375f;
            if (i < 12) {
                if (x != 0) aerr[i + 3] += e * 0.1875f;
                aerr[i + 4] += e * 0.3125f;
                if (x != 3) aerr[i + 5] += e * 0.0625f;
            }
        }
        src = dithered;
    }

    dxt1_encode_color_native((uint8_t *)G2H(dst_va), src, 1, dither != 0u);
    g_host_load_activity++;
    STDCALL_RET(3, 0u);
}

/* 0x00589542: CD3DXCodec_DXT::DecodeRow(ecx=this, row, slice, out_va) -> thiscall ret 12.
 * Falls back to sub_00589542_guest() for the first call (cache allocation) and the post filter (this+0x10). */
void sub_00589542_guest(void);

void sub_00589542(void) {
    PROFILE_NATIVE(0x00589542u);
    uint32_t self = g_ecx;
    uint32_t cache_va = MEM32(self + 0xF0u);
    uint32_t has_colorkey = MEM32(self + 0x18u);
    uint32_t has_post = MEM32(self + 0x10u);
    uint32_t dec_fn = MEM32(self + 0x8Cu);

    if (!cache_va || has_post ||
        (dec_fn != 0x00594805u && dec_fn != 0x00594945u && dec_fn != 0x005949C8u)) {
        sub_00589542_guest();
        return;
    }

    uint32_t row   = ARG(0) + MEM32(self + 0x40u);
    uint32_t slice = ARG(1) + MEM32(self + 0x4Cu);
    uint32_t out_va = ARG(2);

    uint32_t row_blk = row & ~3u;
    if (row_blk != MEM32(self + 0xE8u) || slice != MEM32(self + 0xECu)) {
        MEM32(self + 0xE8u) = row_blk;
        MEM32(self + 0xECu) = slice;

        uint32_t x_start = MEM32(self + 0xC4u);
        uint32_t x_end   = MEM32(self + 0xCCu);
        uint32_t blk_bytes = MEM32(self + 0x88u);
        uint32_t src_va = MEM32(self + 0x20u)
                        + (row_blk >> 2) * MEM32(self + 0x60u)
                        + (x_start >> 2) * blk_bytes
                        + slice * MEM32(self + 0x64u);

        const uint8_t *src_p = (const uint8_t *)G2H(src_va);
        float *dst_p = (float *)G2H(cache_va);

        for (uint32_t x = x_start; x < x_end; x += 4u) {
            if (dec_fn == 0x00594805u)      dxt1_decode_native(dst_p, src_p);
            else if (dec_fn == 0x00594945u) dxt3_decode_native(dst_p, src_p);
            else                            dxt5_decode_native(dst_p, src_p);
            src_p += blk_bytes;
            dst_p += 64;
        }
        g_host_load_activity++;
    }

    uint32_t sub_y = (row - MEM32(self + 0xC8u)) & 3u;
    uint32_t x0 = MEM32(self + 0x3Cu) - MEM32(self + 0xC4u);
    uint32_t width = MEM32(self + 0x68u);
    const uint8_t *cache_p = (const uint8_t *)G2H(cache_va);
    uint8_t *out_p = (uint8_t *)G2H(out_va);

    /* Fast contiguous block-row copy: 4 pixels per block share the same sub_y row (64 bytes). */
    uint32_t x = x0;
    uint32_t x_end = x0 + width;
    while (x < x_end && (x & 3u) != 0u) {
        uint32_t idx = (((x & ~3u) | sub_y) << 2) | (x & 3u);
        memcpy(out_p, cache_p + (idx << 4), 16);
        out_p += 16;
        x++;
    }
    while (x + 4u <= x_end) {
        uint32_t idx = ((x | sub_y) << 2);
        memcpy(out_p, cache_p + (idx << 4), 64);
        out_p += 64;
        x += 4u;
    }
    while (x < x_end) {
        uint32_t idx = (((x & ~3u) | sub_y) << 2) | (x & 3u);
        memcpy(out_p, cache_p + (idx << 4), 16);
        out_p += 16;
        x++;
    }

    if (has_colorkey) {
        /* A pixel equal to the key once rounded to the 5:6:5:alpha grid becomes transparent black. */
        const float *key = (const float *)G2H(self + 0x24u);
        float a_scale = MEMF(self + 0x80u), a_inv = MEMF(self + 0x84u);
        float *p = (float *)G2H(out_va), *end = p + 4u * width;
        for (; p < end; p += 4) {
            if ((float)trunc_i32(p[0] * 31.0f + 0.5f) * K_INV31 == key[0] &&
                (float)trunc_i32(p[1] * 63.0f + 0.5f) * K_INV63 == key[1] &&
                (float)trunc_i32(p[2] * 31.0f + 0.5f) * K_INV31 == key[2] &&
                (float)trunc_i32(a_scale * p[3] + 0.5f) * a_inv == key[3])
                p[0] = p[1] = p[2] = p[3] = 0.0f;
        }
    }

    STDCALL_RET(3, 0u);
}

/* 0x0057D97C: D3DX triangle filter, one slice (ecx = this: [0] source codec, [4] destination codec,
 * [8] filter flags). It makes the smaller texture levels while a level loads.
 * The original adds every source pixel to every destination row it touches; the filter is separable, so
 * each source row is first reduced to the destination width, then added to those rows. */
typedef struct { uint32_t buf, left; } FilterRow;

static uint32_t call_codec(uint32_t codec, uint32_t slot, uint32_t row, uint32_t pixels) {
    uint32_t a[3] = { row, 0u, pixels };
    g_ecx = codec;
    return host_call_guest(MEM32(MEM32(codec) + slot), 3, a);
}

static void row_add(float *dst, const float *src, float w, uint32_t pixels) {
    for (uint32_t i = 0; i < pixels; i++, dst += 4, src += 4) {
#if defined(__ARM_NEON)
        vst1q_f32(dst, vmlaq_n_f32(vld1q_f32(dst), vld1q_f32(src), w));
#else
        for (int k = 0; k < 4; k++) dst[k] += src[k] * w;
#endif
    }
}

static void row_clamp(float *p, uint32_t pixels, float rgb_low, float a_low) {
#if defined(__ARM_NEON)
    float32x4_t lo = vsetq_lane_f32(a_low, vdupq_n_f32(rgb_low), 3), hi = vdupq_n_f32(1.0f);
    for (; pixels; pixels--, p += 4) vst1q_f32(p, vminq_f32(vmaxq_f32(vld1q_f32(p), lo), hi));
#else
    for (; pixels; pixels--, p += 4)
        for (int k = 0; k < 4; k++) {
            float lo = k == 3 ? a_low : rgb_low;
            p[k] = p[k] < lo ? lo : p[k] < 1.0f ? p[k] : 1.0f;
        }
#endif
}

/* Source row -> destination width. tab: for each source pixel, its [length][(pixel, weight)...] entry. */
static void row_reduce(float *out, uint32_t out_pixels, const float *in, const uint32_t *tab, const uint32_t *tab_end) {
    memset(out, 0, out_pixels * 16u);
    for (; tab < tab_end; in += 4) {
        const uint32_t *next = tab + tab[0] / 4u;
        for (tab++; tab < next; tab += 2) {
            float *o = out + 4u * tab[0], w;
            memcpy(&w, tab + 1, 4);
#if defined(__ARM_NEON)
            vst1q_f32(o, vmlaq_n_f32(vld1q_f32(o), vld1q_f32(in), w));
#else
            for (int k = 0; k < 4; k++) o[k] += in[k] * w;
#endif
        }
    }
}

void sub_0057D97C(void) {
    PROFILE_NATIVE(0x0057D97Cu);
    uint32_t self = g_ecx, src = MEM32(self), dst = MEM32(self + 4u), flags = MEM32(self + 8u);
    if (MEM32(dst + 0x70u) != 1u || MEM32(src + 0x70u) != 1u) { g_eax = 0x80004005u; g_esp += 4u; return; }
    uint32_t sw = MEM32(src + 0x68u), sh = MEM32(src + 0x6Cu), dw = MEM32(dst + 0x68u), dh = MEM32(dst + 0x6Cu);
    uint32_t kind = MEM32(src + 8u);

    uint32_t ax[3] = { sw, dw, ~(flags >> 16) & 1u }, ay[3] = { sh, dh, ~(flags >> 17) & 1u };
    uint32_t tx = host_call_guest(0x0057A6F4u, 3, ax);
    uint32_t ty = tx ? host_call_guest(0x0057A6F4u, 3, ay) : 0u;
    uint32_t result = 0x80004005u;
    if (tx && ty) {
        const uint32_t *x_tab = (const uint32_t *)G2H(tx), *x_end = x_tab + x_tab[0] / 4u;
        const uint32_t *y_tab = (const uint32_t *)G2H(ty), *y_end = y_tab + y_tab[0] / 4u;
        FilterRow *rows = calloc(dh ? dh : 1u, sizeof *rows);
        uint32_t *spare = malloc((dh ? dh : 1u) * sizeof *spare), nspare = 0;
        if (!rows || !spare) host_fatal("texture filter: out of memory");
        uint32_t in_va = host_alloc(sw * 16u, 1), mid_va = host_alloc(dw * 16u, 0);
        float *mid = (float *)G2H(mid_va);

        for (const uint32_t *t = y_tab + 1; t < y_end; ) {
            const uint32_t *next = t + t[0] / 4u;
            for (t++; t < next; t += 2) rows[t[0]].left++;
        }
        uint32_t y = 0;
        for (const uint32_t *t = y_tab + 1; t < y_end; y++) {
            const uint32_t *next = t + t[0] / 4u;
            t++;
            for (const uint32_t *e = t; e < next; e += 2) {
                FilterRow *r = &rows[e[0]];
                if (r->buf) continue;
                r->buf = nspare ? spare[--nspare] : host_alloc(dw * 16u, 0);
                memset(G2H(r->buf), 0, dw * 16u);
            }
            call_codec(src, 4u, y, in_va);
            PROFILE_NATIVE(0x0057D97Cu);
            row_reduce(mid, dw, (const float *)G2H(in_va), x_tab + 1, x_end);
            for (const uint32_t *e = t; e < next; e += 2) {
                float w;
                memcpy(&w, e + 1, 4);
                row_add((float *)G2H(rows[e[0]].buf), mid, w, dw);
            }
            for (; t < next; t += 2) {
                FilterRow *r = &rows[t[0]];
                if (--r->left) continue;
                float *p = (float *)G2H(r->buf);
                if (kind == 1u) row_clamp(p, dw, 0.0f, 0.0f);
                else if (kind == 2u) row_clamp(p, dw, -1.0f, 0.0f);
                else if (kind == 3u) row_clamp(p, dw, -1.0f, -1.0f);
                call_codec(dst, 8u, t[0], r->buf);
                spare[nspare++] = r->buf;
                r->buf = 0;
            }
        }
        while (nspare) host_free(spare[--nspare]);
        for (uint32_t i = 0; i < dh; i++) if (rows[i].buf) host_free(rows[i].buf);
        host_free(mid_va);
        host_free(in_va);
        free(spare);
        free(rows);
        result = 0u;
    }
    if (ty) host_call_guest_cdecl(0x006208ABu, 1, &ty);
    if (tx) host_call_guest_cdecl(0x006208ABu, 1, &tx);
    g_eax = result;
    g_esp += 4u;
}
