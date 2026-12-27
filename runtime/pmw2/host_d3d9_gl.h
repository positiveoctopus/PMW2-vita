/* OpenGL headers for the D3D9 renderer: vitaGL on the Vita, Mesa (OSMesa) on the Linux test build. */
#ifndef HOST_D3D9_GL_H
#define HOST_D3D9_GL_H
#ifdef __vita__
#include <vitaGL.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif
enum { D3D_GL_VERTICES, D3D_GL_STATE, D3D_GL_SUBMIT, D3D_GL_VISIBILITY, D3D_GL_TIMINGS };
extern uint64_t g_gl_t[D3D_GL_TIMINGS];
void d3d_gl_init(int w, int h);
void d3d_gl_set_targets(void);
void d3d_gl_clear(uint32_t count, uint32_t rects, uint32_t flags, uint32_t color, float z, uint32_t stencil);
void d3d_gl_draw(uint32_t type, int32_t base_vertex, uint32_t min_index, uint32_t num_vertices, uint32_t start,
                 uint32_t prims, int indexed, uint32_t up_vdata, uint32_t up_stride, uint32_t up_idata, uint32_t up_ifmt);
void d3d_gl_release_texture(int i);
int d3d_gl_vertex_in_use(uint32_t epoch);
void d3d_gl_retire_vertex(uint32_t address);
void d3d_gl_present(uint32_t frame);   /* gamma pass, checks, flip: on the render thread when there is one */
uint64_t d3d_gl_upload_bytes(void);
/* platform side: create the context (once), show the frame */
int host_gfx_begin(int w, int h);
void host_gfx_present(void);
extern volatile uint64_t g_host_load_activity;
#ifdef __vita__
void host_gfx_show_loading(void);
void host_gfx_update_loading(uint32_t anim_tick, uint32_t elapsed_ms, int active, int first_show);
#endif
/* the render thread takes the GL context (Linux: OSMesa is per thread; Vita: nothing to do) */
void host_gfx_thread_attach(void);
void host_gfx_thread_detach(void);
#endif
