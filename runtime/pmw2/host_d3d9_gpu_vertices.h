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
#define GPU_MISSING_ATTRIBUTE UINT32_MAX

typedef struct {
    uint32_t stride, position, normal, color0, color1, texcoord;
    int native_colors;
} GpuVertexLayout;

void d3d_gpu_vertices_bind(const float *world_view, const float *projection, const float *material,
                           const uint32_t *rs, const LightV *lights, int light_count,
                           const GpuVertexCombine *combine, const GpuVertexLayout *layout);
void d3d_gpu_vertex_arrays(const GpuVertexLayout *layout);

#endif
