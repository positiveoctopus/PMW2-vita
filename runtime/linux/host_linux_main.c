/* Linux test build: pad and display placeholders, then the portable layer's startup. */
#include "host_port.h"
#include "host_pad.h"
#include <stdio.h>
#include <stdlib.h>

int host_gfx_begin(int w, int h);
void host_gfx_present(void);

void host_pad_init(void) {}
int host_pad_connected(int i) { return i == 0; }
int host_pad_read(int i, HostPad *out) { if (i) return 0; memset(out, 0, sizeof *out); return 1; }

/* PMW2_SIZE=240x136 draws a small picture: software rendering then hardly slows a measurement. */
int host_os_gfx_init(int *w, int *h) {
    const char *e = getenv("PMW2_SIZE");
    if (!e || sscanf(e, "%dx%d", w, h) != 2) { *w = 960; *h = 544; }
#ifdef GAME_RENDER_D3D8                /* its renderer (runtime/ref_pes5) expects the GL context from here */
    return host_gfx_begin(*w, *h);
#else
    return 0;
#endif
}
#ifdef GAME_RENDER_D3D8
void host_os_gfx_swap(void) { host_gfx_present(); }
#else
void host_os_gfx_swap(void) {}
#endif
void host_os_gfx_idle(void) {}

int main(void) { return host_port_main(); }
