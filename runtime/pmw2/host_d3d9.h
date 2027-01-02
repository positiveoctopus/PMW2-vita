/* Direct3D 9 for PMW2: the state the game sets, kept for the renderer.
 *
 * Design (after usm_vita's, rewritten): the device methods only record state and resources here, in plain C
 * structures; a renderer (host_d3d9_gl.c, next step) draws from them. Without a renderer the game still runs its
 * whole frame, which on the Vita measures the game's own CPU cost ([CPU-bound] vs [GPU-bound]).
 *
 * Objects live in the game's memory: [vtable][refcount][resource index]. Locked resource memory is game memory too,
 * so the game writes vertices and texels straight into it. */
#ifndef HOST_D3D9_H
#define HOST_D3D9_H

#include "host_port.h"

enum { RES_FREE, RES_TEXTURE, RES_CUBE, RES_VOLUME, RES_SURFACE, RES_VB, RES_IB, RES_VS, RES_PS, RES_DECL,
       RES_STATEBLOCK, RES_QUERY, RES_SWAPCHAIN };

#define D3D_MAX_LEVELS 14
typedef struct {
    int kind;
    uint32_t obj;                     /* the game's object */
    uint32_t fmt, w, h, depth, levels, usage, pool;
    /* textures: memory per level (and per face for cube maps: [face * D3D_MAX_LEVELS + level]) */
    uint32_t mem[6 * D3D_MAX_LEVELS], pitch[D3D_MAX_LEVELS], lw[D3D_MAX_LEVELS], lh[D3D_MAX_LEVELS],
        lsize[D3D_MAX_LEVELS];
    uint32_t surf[6 * D3D_MAX_LEVELS]; /* surface objects handed out by GetSurfaceLevel / GetCubeMapSurface */
    /* surfaces: parent texture (resource index + 1, 0 = standalone), level, face; standalone: own memory */
    int parent, level, face;
    /* buffers, shaders, declarations: one block */
    uint32_t data, size;
    uint32_t fvf;
    uint32_t version;                 /* changed by every unlock (renderer re-uploads) */
    uint64_t vertex_serial;          /* unique per vertex-buffer allocation or unlock */
    int locked;
    uint32_t vertex_epoch;             /* game thread: last list borrowing this backing store */
} D3DRes;

#define D3D_MAX_RES 8192
extern D3DRes g_d3d_res[D3D_MAX_RES];

typedef struct {
    uint32_t rs[256];
    uint32_t ss[16][14];              /* sampler states */
    uint32_t tss[8][33];              /* texture stage states */
    uint32_t tex[16];                 /* resource index + 1 */
    struct { uint32_t vb, offset, stride, freq; } stream[16];
    uint32_t ib, decl, fvf, vs, ps;   /* resource index + 1 (fvf: the code) */
    float vsf[256][4], psf[32][4];
    int32_t vsi[16][4], psi[16][4];
    uint32_t vsb[16], psb[16];
    float xf[512][16];                /* transforms by D3DTRANSFORMSTATETYPE (world matrices at 256..511) */
    uint32_t viewport[6];             /* X, Y, Width, Height, MinZ, MaxZ (floats as bits) */
    float material[17];
    uint32_t light[8][26];
    uint32_t light_on[8];
    float clip[6][4];
    int32_t scissor[4];
    uint32_t rt[4], ds;               /* surface resource index + 1 */
} D3DState;
extern D3DState g_d3d;
extern uint64_t g_d3d_vertex_rotation_bytes;
extern uint32_t g_d3d_vertex_rotations;
/* Game thread only. Set whenever a field copied by rec_state is written. */
enum { D3D_DIRTY_STATE = 1, D3D_DIRTY_TRANSFORMS = 2, D3D_DIRTY_LIGHTS = 4, D3D_DIRTY_MATERIAL = 8, D3D_DIRTY_ALL = 15 };
extern unsigned g_d3d_snapshot_dirty;
extern uint32_t g_d3d_transform_serial;

/* frame statistics (host_d3d9.c) */
typedef struct { uint32_t draws, prims, clears, sets, locks; } D3DFrameStats;
extern D3DFrameStats g_d3d_frame;

#define D3D_STATE_KEY 96u
uint32_t d3d_state_key(uint32_t key[D3D_STATE_KEY]);
#endif
