/* The first GPU path covers the fixed-function draws whose stage is a
 * product of texture, vertex color and a constant. Others use the existing
 * vitaGL fixed-function renderer. */
#if defined(__vita__) && defined(PMW2_GPU_VERTICES)
#include "host.h"
#include "host_os.h"
#include "host_d3d9_gl.h"
#include "host_d3d9_gpu_vertices.h"
#include "host_d3d9_gpu_shaders.h"

#include <string.h>

enum {
    GPU_POSITION, GPU_NORMAL, GPU_COLOR0, GPU_COLOR1, GPU_TEXCOORD,
};

static struct {
    GLuint program;
    int checked;
    GLint world_view, projection, material, sources, ambient, light_params, lights;
    GLint texture, texture_mask, diffuse_mask, factor, fog, fog_color, alpha;
} s_gpu;

static struct {
    int valid;
    float world_view[16], projection[16], material[16];
    float sources[4], ambient[4], light_params[4];
    int light_count;
    float lights[8][7][4];
    float texture_mask[4], diffuse_mask[4], factor[4];
    float fog[4], fog_color[4], alpha[4];
} s_gpu_u;

static void unpack_color(uint32_t color, float out[4]) {
    out[0] = ((color >> 16) & 255) / 255.0f;
    out[1] = ((color >> 8) & 255) / 255.0f;
    out[2] = (color & 255) / 255.0f;
    out[3] = (color >> 24) / 255.0f;
}

static int combine_arg(uint32_t arg, unsigned channel, const float *constant, GpuVertexCombine *out) {
    switch (arg) {
    case 0: case 1:                       /* DIFFUSE or CURRENT on the first stage */
        if (out->diffuse_mask[channel] != 0.0f) return 0;
        out->diffuse_mask[channel] = 1.0f;
        return 1;
    case 2:                               /* TEXTURE */
        if (out->texture_mask[channel] != 0.0f) return 0;
        out->texture_mask[channel] = 1.0f;
        return 1;
    case 3:                               /* TFACTOR */
        out->factor[channel] *= constant[channel];
        return 1;
    default:
        return 0;
    }
}

int d3d_gpu_combine(GpuVertexCombine *out, const uint32_t *stage, uint32_t texture_factor) {
    memset(out, 0, sizeof *out);
    float constant[4];
    unpack_color(texture_factor, constant);
    for (unsigned i = 0; i < 4; i++) {
        unsigned offset = i == 3 ? 4 : 1;
        uint32_t op = stage[1] <= 1 ? 0 : stage[offset];
        if (op > 6) return 0;
        out->factor[i] = op >= 5 ? (float)(1u << (op - 4)) : 1.0f;
        if (op <= 1) out->diffuse_mask[i] = 1.0f;
        if ((op == 2 || op >= 4) && !combine_arg(stage[offset + 1], i, constant, out)) return 0;
        if (op >= 3 && !combine_arg(stage[offset + 2], i, constant, out)) return 0;
    }
    return 1;
}

static GLuint compile_shader(GLenum type, const char *source) {
    GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char log[256] = "";
    glGetShaderInfoLog(shader, sizeof log, NULL, log);
    host_log("[GPU vertex lighting] shader compilation failed: %.220s", log);
    glDeleteShader(shader);
    return 0;
}

int d3d_gpu_vertices_ready(void) {
    if (s_gpu.checked) return s_gpu.program != 0;
    s_gpu.checked = 1;
    char path[512];
    int is_dir;
    int64_t size;
    host_os_data_path("cpu_vertices", path, sizeof path);
    if (host_os_stat(path, &is_dir, &size) == 0) {
        host_log("[GPU vertex lighting] CPU path selected by cpu_vertices");
        return 0;
    }
    GLuint vertex = compile_shader(GL_VERTEX_SHADER, s_vertex_shader);
    if (!vertex) return 0;
    GLuint fragment = compile_shader(GL_FRAGMENT_SHADER, s_fragment_shader);
    if (!fragment) {
        glDeleteShader(vertex);
        return 0;
    }
    GLuint program = glCreateProgram();
    if (program) {
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glBindAttribLocation(program, GPU_POSITION, "aPosition");
        glBindAttribLocation(program, GPU_NORMAL, "aNormal");
        glBindAttribLocation(program, GPU_COLOR0, "aColor0");
        glBindAttribLocation(program, GPU_COLOR1, "aColor1");
        glBindAttribLocation(program, GPU_TEXCOORD, "aTexcoord");
        glLinkProgram(program);
    }
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    if (!program) return 0;
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[256] = "";
        glGetProgramInfoLog(program, sizeof log, NULL, log);
        host_log("[GPU vertex lighting] shader link failed: %.220s", log);
        glDeleteProgram(program);
        return 0;
    }
    s_gpu.world_view = glGetUniformLocation(program, "uWorldView");
    s_gpu.projection = glGetUniformLocation(program, "uProjection");
    s_gpu.material = glGetUniformLocation(program, "uMaterial");
    s_gpu.sources = glGetUniformLocation(program, "uMaterialSources");
    s_gpu.ambient = glGetUniformLocation(program, "uAmbient");
    s_gpu.light_params = glGetUniformLocation(program, "uLightParams");
    s_gpu.lights = glGetUniformLocation(program, "uLights");
    s_gpu.texture = glGetUniformLocation(program, "uTexture");
    s_gpu.texture_mask = glGetUniformLocation(program, "uTextureMask");
    s_gpu.diffuse_mask = glGetUniformLocation(program, "uDiffuseMask");
    s_gpu.factor = glGetUniformLocation(program, "uFactor");
    s_gpu.fog = glGetUniformLocation(program, "uFog");
    s_gpu.fog_color = glGetUniformLocation(program, "uFogColor");
    s_gpu.alpha = glGetUniformLocation(program, "uAlphaTest");
    if (s_gpu.world_view < 0 || s_gpu.projection < 0 || s_gpu.material < 0 ||
        s_gpu.sources < 0 || s_gpu.ambient < 0 || s_gpu.light_params < 0 || s_gpu.lights < 0 ||
        s_gpu.texture < 0 || s_gpu.texture_mask < 0 || s_gpu.diffuse_mask < 0 ||
        s_gpu.factor < 0 || s_gpu.fog < 0 || s_gpu.fog_color < 0 || s_gpu.alpha < 0) {
        host_log("[GPU vertex lighting] shader uniforms unavailable, continuing on CPU");
        glDeleteProgram(program);
        return 0;
    }
    s_gpu.program = program;
    host_log("[GPU vertex lighting] shader ready for compatible draws");
    return 1;
}

static float material_source(uint32_t source, int color_material, int has_c0, int has_c1) {
    if (color_material && ((source == 1 && has_c0) || (source == 2 && has_c1))) return (float)source;
    return 0.0f;
}

void d3d_gpu_vertices_bind(const float *world_view, const float *projection, const float *material,
                           const uint32_t *rs, const LightV *lights, int light_count,
                           const GpuVertexCombine *combine, const GpuVertexLayout *layout) {
    int has_c0 = layout->color0 != GPU_MISSING_ATTRIBUTE;
    int has_c1 = layout->color1 != GPU_MISSING_ATTRIBUTE;
    glUseProgram(s_gpu.program);
    int v = s_gpu_u.valid;
    if (!v || memcmp(s_gpu_u.world_view, world_view, 64) != 0) {
        memcpy(s_gpu_u.world_view, world_view, 64);
        glUniformMatrix4fv(s_gpu.world_view, 1, GL_FALSE, world_view);
    }
    if (!v || memcmp(s_gpu_u.projection, projection, 64) != 0) {
        memcpy(s_gpu_u.projection, projection, 64);
        glUniformMatrix4fv(s_gpu.projection, 1, GL_FALSE, projection);
    }
    if (!v || memcmp(s_gpu_u.material, material, 64) != 0) {
        memcpy(s_gpu_u.material, material, 64);
        glUniform4fv(s_gpu.material, 4, material);
    }
    float sources[4] = {
        material_source(rs[145], rs[141], has_c0, has_c1),
        material_source(rs[147], rs[141], has_c0, has_c1),
        material_source(rs[146], rs[141], has_c0, has_c1),
        material_source(rs[148], rs[141], has_c0, has_c1)
    };
    if (!v || memcmp(s_gpu_u.sources, sources, 16) != 0) {
        memcpy(s_gpu_u.sources, sources, 16);
        glUniform4fv(s_gpu.sources, 1, sources);
    }
    float ambient[4], fog_color[4];
    unpack_color(rs[139], ambient);
    unpack_color(rs[34], fog_color);
    if (!v || memcmp(s_gpu_u.ambient, ambient, 16) != 0) {
        memcpy(s_gpu_u.ambient, ambient, 16);
        glUniform4fv(s_gpu.ambient, 1, ambient);
    }
    float lp[4] = { (float)light_count, material[16], (float)(rs[29] != 0), (float)layout->native_colors };
    if (!v || memcmp(s_gpu_u.light_params, lp, 16) != 0) {
        memcpy(s_gpu_u.light_params, lp, 16);
        glUniform4fv(s_gpu.light_params, 1, lp);
    }
    if (light_count) {
        float packed[8][7][4];
        for (int i = 0; i < light_count; i++) {
            const LightV *l = &lights[i];
            memcpy(packed[i][0], l->pos, sizeof l->pos);
            packed[i][0][3] = (float)l->type;
            memcpy(packed[i][1], l->dir, sizeof l->dir);
            packed[i][1][3] = l->range;
            memcpy(packed[i][2], (const float[4]){l->a0, l->a1, l->a2, 0}, sizeof packed[i][2]);
            memcpy(packed[i][3], (const float[4]){l->falloff, l->cos_th, l->cos_ph, 0}, sizeof packed[i][3]);
            memcpy(packed[i][4], l->amb, sizeof l->amb);
            memcpy(packed[i][5], l->dif, sizeof l->dif);
            memcpy(packed[i][6], l->spe, sizeof l->spe);
        }
        size_t lbytes = (size_t)light_count * sizeof packed[0];
        if (!v || s_gpu_u.light_count != light_count || memcmp(s_gpu_u.lights, packed, lbytes) != 0) {
            memcpy(s_gpu_u.lights, packed, lbytes);
            s_gpu_u.light_count = light_count;
            glUniform4fv(s_gpu.lights, 7 * light_count, &packed[0][0][0]);
        }
    } else {
        s_gpu_u.light_count = 0;
    }
    if (!v) glUniform1i(s_gpu.texture, 0);
    if (!v || memcmp(s_gpu_u.texture_mask, combine->texture_mask, 16) != 0) {
        memcpy(s_gpu_u.texture_mask, combine->texture_mask, 16);
        glUniform4fv(s_gpu.texture_mask, 1, combine->texture_mask);
    }
    if (!v || memcmp(s_gpu_u.diffuse_mask, combine->diffuse_mask, 16) != 0) {
        memcpy(s_gpu_u.diffuse_mask, combine->diffuse_mask, 16);
        glUniform4fv(s_gpu.diffuse_mask, 1, combine->diffuse_mask);
    }
    if (!v || memcmp(s_gpu_u.factor, combine->factor, 16) != 0) {
        memcpy(s_gpu_u.factor, combine->factor, 16);
        glUniform4fv(s_gpu.factor, 1, combine->factor);
    }
    uint32_t fog_mode = rs[35] ? rs[35] : rs[140];
    fog_mode = fog_mode == 0 || fog_mode == 3 ? 3 : fog_mode == 1 ? 1 : 2;
    float near, far, density;
    memcpy(&near, &rs[36], sizeof near);
    memcpy(&far, &rs[37], sizeof far);
    memcpy(&density, &rs[38], sizeof density);
    float fog[4] = { rs[28] ? (float)fog_mode : 0.0f, density, far, far - near };
    if (!v || memcmp(s_gpu_u.fog, fog, 16) != 0) {
        memcpy(s_gpu_u.fog, fog, 16);
        glUniform4fv(s_gpu.fog, 1, fog);
    }
    if (!v || memcmp(s_gpu_u.fog_color, fog_color, 16) != 0) {
        memcpy(s_gpu_u.fog_color, fog_color, 16);
        glUniform4fv(s_gpu.fog_color, 1, fog_color);
    }
    float alpha[4] = { rs[15] && rs[25] <= 8 ? (float)rs[25] : 0.0f,
                       (rs[24] & 255) / 255.0f, 0.0f, 0.0f };
    if (!v || memcmp(s_gpu_u.alpha, alpha, 16) != 0) {
        memcpy(s_gpu_u.alpha, alpha, 16);
        glUniform4fv(s_gpu.alpha, 1, alpha);
    }
    s_gpu_u.valid = 1;
}

static void vertex_array(GLuint slot, GLint size, GLenum type, GLboolean normalized, unsigned stride, unsigned offset) {
    glEnableVertexAttribArray(slot);
    glVertexAttribPointer(slot, size, type, normalized, stride, (const void *)(uintptr_t)offset);
}

void d3d_gpu_vertex_arrays(const GpuVertexLayout *layout) {
    unsigned stride = layout->stride;
    vertex_array(GPU_POSITION, 3, GL_FLOAT, GL_FALSE, stride, layout->position);
    vertex_array(GPU_NORMAL, 3, GL_FLOAT, GL_FALSE,
                 layout->native_colors ? stride : 12, layout->normal);

    if (layout->texcoord != GPU_MISSING_ATTRIBUTE)
        vertex_array(GPU_TEXCOORD, 2, GL_FLOAT, GL_FALSE, stride, layout->texcoord);
    else {
        glDisableVertexAttribArray(GPU_TEXCOORD);
        glVertexAttrib4f(GPU_TEXCOORD, 0, 0, 0, 1);
    }

    if (layout->color0 != GPU_MISSING_ATTRIBUTE)
        vertex_array(GPU_COLOR0, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, layout->color0);
    else {
        glDisableVertexAttribArray(GPU_COLOR0);
        glVertexAttrib4f(GPU_COLOR0, 1, 1, 1, 1);
    }

    if (layout->color1 != GPU_MISSING_ATTRIBUTE)
        vertex_array(GPU_COLOR1, 4, GL_UNSIGNED_BYTE, GL_TRUE,
                     layout->native_colors ? stride : 4, layout->color1);
    else {
        glDisableVertexAttribArray(GPU_COLOR1);
        glVertexAttrib4f(GPU_COLOR1, 0, 0, 0, 0);
    }
}
#endif
