/* Native C / ARM NEON replacements for PMW2's hottest global 3D engine routines.
 *
 * These functions are shared across EVERY level in the game (hub, Forest, Snow,
 * Lava, Ocean, Ghost, B-Doing, bosses, menus):
 *   0x005493B0  mat4_mul(B, A, out)          [cdecl: out = A * B, aliasing-safe]
 *   0x005495F0  vec3_transform4(M, in3, out4)[cdecl: out4 = [in3,1] * M, aliasing-safe]
 *   0x0055F1A0  mesh_prepare_vb(grp, desc)   [cdecl: VB cache check + triangle expansion]
 *
 * Verified against *_guest() via automated differential test harness.
 */

#include "host.h"

/* Sampling build only: report this function by its own address, not as part of its caller. */
#ifdef PMW2_PROFILE
#define PROFILE_NATIVE(va) HOST_PROFILE_MARK(va)
#else
#define PROFILE_NATIVE(va) ((void)0)
#endif
#include <stdint.h>
#include <string.h>

#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

/* =========================================================================
 * 0x005493B0: 4x4 row-major matrix multiply: out = A * B
 *   ARG(0) = B (right-hand 4x4 float matrix)
 *   ARG(1) = A (left-hand  4x4 float matrix)
 *   ARG(2) = out (destination 4x4 float matrix; may alias A or B)
 *   CC: cdecl (esp += 4)
 * ========================================================================= */
void sub_005493B0(void)
{
    PROFILE_NATIVE(0x005493B0u);
    uint32_t b_va   = ARG(0);
    uint32_t a_va   = ARG(1);
    uint32_t out_va = ARG(2);

    const float *B = (const float *)XBOX_PTR(b_va);
    const float *A = (const float *)XBOX_PTR(a_va);
    float *O       = (float *)XBOX_PTR(out_va);

#if defined(__ARM_NEON)
    float32x4_t b0 = vld1q_f32(B + 0);
    float32x4_t b1 = vld1q_f32(B + 4);
    float32x4_t b2 = vld1q_f32(B + 8);
    float32x4_t b3 = vld1q_f32(B + 12);

    float32x4_t a0 = vld1q_f32(A + 0);
    float32x4_t a1 = vld1q_f32(A + 4);
    float32x4_t a2 = vld1q_f32(A + 8);
    float32x4_t a3 = vld1q_f32(A + 12);

    float32x4_t r0 = vmulq_lane_f32(b0, vget_low_f32(a0), 0);
    r0 = vmlaq_lane_f32(r0, b1, vget_low_f32(a0), 1);
    r0 = vmlaq_lane_f32(r0, b2, vget_high_f32(a0), 0);
    r0 = vmlaq_lane_f32(r0, b3, vget_high_f32(a0), 1);

    float32x4_t r1 = vmulq_lane_f32(b0, vget_low_f32(a1), 0);
    r1 = vmlaq_lane_f32(r1, b1, vget_low_f32(a1), 1);
    r1 = vmlaq_lane_f32(r1, b2, vget_high_f32(a1), 0);
    r1 = vmlaq_lane_f32(r1, b3, vget_high_f32(a1), 1);

    float32x4_t r2 = vmulq_lane_f32(b0, vget_low_f32(a2), 0);
    r2 = vmlaq_lane_f32(r2, b1, vget_low_f32(a2), 1);
    r2 = vmlaq_lane_f32(r2, b2, vget_high_f32(a2), 0);
    r2 = vmlaq_lane_f32(r2, b3, vget_high_f32(a2), 1);

    float32x4_t r3 = vmulq_lane_f32(b0, vget_low_f32(a3), 0);
    r3 = vmlaq_lane_f32(r3, b1, vget_low_f32(a3), 1);
    r3 = vmlaq_lane_f32(r3, b2, vget_high_f32(a3), 0);
    r3 = vmlaq_lane_f32(r3, b3, vget_high_f32(a3), 1);

    vst1q_f32(O + 0,  r0);
    vst1q_f32(O + 4,  r1);
    vst1q_f32(O + 8,  r2);
    vst1q_f32(O + 12, r3);
#else
    float tmp[16];
    for (int r = 0; r < 4; r++) {
        float a0 = A[r * 4 + 0];
        float a1 = A[r * 4 + 1];
        float a2 = A[r * 4 + 2];
        float a3 = A[r * 4 + 3];
        tmp[r * 4 + 0] = a0 * B[0] + a1 * B[4] + a2 * B[8]  + a3 * B[12];
        tmp[r * 4 + 1] = a0 * B[1] + a1 * B[5] + a2 * B[9]  + a3 * B[13];
        tmp[r * 4 + 2] = a0 * B[2] + a1 * B[6] + a2 * B[10] + a3 * B[14];
        tmp[r * 4 + 3] = a0 * B[3] + a1 * B[7] + a2 * B[11] + a3 * B[15];
    }
    memcpy(O, tmp, sizeof(tmp));
#endif

    g_esp += 4u;
}

/* =========================================================================
 * 0x005495F0: Transform 3D point by 4x4 row-major matrix -> 4D homogeneous vec
 *   ARG(0) = M (4x4 float matrix)
 *   ARG(1) = in  (3 floats: x, y, z)
 *   ARG(2) = out (4 floats: ox, oy, oz, ow; may alias in)
 *   CC: cdecl (esp += 4)
 * ========================================================================= */
void sub_005495F0(void)
{
    PROFILE_NATIVE(0x005495F0u);
    uint32_t m_va   = ARG(0);
    uint32_t in_va  = ARG(1);
    uint32_t out_va = ARG(2);

    const float *M  = (const float *)XBOX_PTR(m_va);
    const float *in = (const float *)XBOX_PTR(in_va);
    float *out      = (float *)XBOX_PTR(out_va);

    float x = in[0];
    float y = in[1];
    float z = in[2];

#if defined(__ARM_NEON)
    float32x4_t m0 = vld1q_f32(M + 0);
    float32x4_t m1 = vld1q_f32(M + 4);
    float32x4_t m2 = vld1q_f32(M + 8);
    float32x4_t m3 = vld1q_f32(M + 12);

    float32x4_t res = vmlaq_n_f32(m3, m0, x);
    res = vmlaq_n_f32(res, m1, y);
    res = vmlaq_n_f32(res, m2, z);
    vst1q_f32(out, res);
#else
    float o0 = x * M[0] + y * M[4] + z * M[8]  + M[12];
    float o1 = x * M[1] + y * M[5] + z * M[9]  + M[13];
    float o2 = x * M[2] + y * M[6] + z * M[10] + M[14];
    float o3 = x * M[3] + y * M[7] + z * M[11] + M[15];
    out[0] = o0;
    out[1] = o1;
    out[2] = o2;
    out[3] = o3;
#endif

    g_esp += 4u;
}

/* =========================================================================
 * 0x0055F1A0: Prepare/expand vertex buffer for a mesh group
 *   ARG(0) = mesh_group (edi)
 *   ARG(1) = mesh_desc
 *   CC: cdecl (esp += 4)
 * ========================================================================= */
void sub_0055F1A0(void)
{
    PROFILE_NATIVE(0x0055F1A0u);
    uint32_t edi       = ARG(0);
    uint32_t mesh_desc = ARG(1);

    uint32_t flag = MEM32(0x0088850Cu);
    uint32_t idx  = MEM32(edi + 0x18u);

    /* Fast path: already cached in VB table and not forced to rebuild */
    if (idx < 0x4000u && MEM32(0x007F8518u + idx * 36u) == edi && flag != 1u) {
        g_esp += 4u;
        return;
    }

    uint32_t ntris  = MEM32(edi + 0x0Cu);
    uint32_t nverts = ntris * 3u;
    if (nverts > MEM32(0x0088853Cu)) {
        MEM32(0x0088853Cu) = nverts;
    }

    uint32_t vb_idx;
    if (flag == 1u && idx < 0x4000u && MEM32(0x007F8518u + idx * 36u) == edi) {
        uint32_t a1[1] = { idx };
        vb_idx = host_call_guest_cdecl(0x0055DB00u, 1, a1);
    } else {
        uint32_t a4[4] = { nverts, 0u, 0x146u, edi };
        vb_idx = host_call_guest_cdecl(0x0055D9E0u, 4, a4);
    }

    PROFILE_NATIVE(0x0055F1A0u);   /* the calls above left their own address */
    if (ntris > 0u) {
        uint32_t tris_va = MEM32(edi + 0x10u);
        uint32_t pos_va  = MEM32(mesh_desc + 0x48u);
        uint32_t col_va  = MEM32(mesh_desc + 0x50u);
        uint32_t uv_va   = MEM32(mesh_desc + 0x54u);
        uint32_t dst_va  = MEM32(0x007F8310u);

        const uint16_t *tris = (const uint16_t *)XBOX_PTR(tris_va);
        const uint32_t *pos  = (const uint32_t *)XBOX_PTR(pos_va);
        const uint8_t  *col  = (const uint8_t  *)XBOX_PTR(col_va);
        const uint32_t *uv   = (const uint32_t *)XBOX_PTR(uv_va);
        uint32_t       *dst  = (uint32_t       *)XBOX_PTR(dst_va);

        for (uint32_t v = 0; v < nverts; v++) {
            uint32_t pi = tris[0];
            uint32_t ci = tris[1];
            uint32_t ui = tris[2];
            tris += 3;

            const uint32_t *p = pos + pi * 3u;
            const uint8_t  *c = col + ci * 4u;
            const uint32_t *u = uv  + ui * 2u;

            dst[0] = p[0];
            dst[1] = p[1];
            dst[2] = p[2];
            dst[3] = 0x42200000u; /* 40.0f */
            dst[4] = ((uint32_t)c[3] << 24) |
                     ((uint32_t)c[0] << 16) |
                     ((uint32_t)c[1] << 8)  |
                     (uint32_t)c[2];
            dst[5] = u[0];
            dst[6] = u[1];
            dst += 7;
        }
        MEM32(0x007F8310u) = dst_va + nverts * 28u;
    }

    MEM32(edi + 0x18u) = vb_idx;

    {
        uint32_t a1[1] = { vb_idx };
        host_call_guest_cdecl(0x0055DBA0u, 1, a1);
    }
    {
        uint32_t a2[2] = { vb_idx, MEM32(0x008885D0u) };
        host_call_guest_cdecl(0x0055D9C0u, 2, a2);
    }

    g_esp += 4u;
}
