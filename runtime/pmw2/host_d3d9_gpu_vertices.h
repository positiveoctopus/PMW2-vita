#ifndef HOST_D3D9_GPU_VERTICES_H
#define HOST_D3D9_GPU_VERTICES_H

typedef struct {
    int type;
    float pos[3], dir[3], dif[4], spe[4], amb[4];
    float range, falloff, a0, a1, a2, cos_th, cos_ph;
} LightV;

typedef struct {
    float texture_mask[4], diffuse_mask[4], factor[4];
} GpuVertexCombine;

int d3d_gpu_combine(GpuVertexCombine *out, const uint32_t *stage, uint32_t texture_factor);
int d3d_gpu_vertices_ready(void);
void d3d_gpu_vertices_bind(const float *world_view, const float *projection, const float *material,
                           const uint32_t *rs, const LightV *lights, int light_count,
                           const GpuVertexCombine *combine, int has_c0, int has_c1);
void d3d_gpu_vertex_arrays(unsigned stride, unsigned pos, unsigned color,
                          unsigned texcoord, unsigned normals, unsigned color1);

#endif
