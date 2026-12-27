/* Linux test build: pad and display placeholders, then the portable layer's startup. */
#include "host_port.h"
#include "host_pad.h"
#include <stdio.h>
#include <stdlib.h>

void host_pad_init(void) {}
int host_pad_connected(int i) { return i == 0; }
int host_pad_read(int i, HostPad *out) { if (i) return 0; memset(out, 0, sizeof *out); return 1; }

/* PMW2_SIZE=240x136 draws a small picture: software rendering then hardly slows a measurement. */
int host_os_gfx_init(int *w, int *h) {
    const char *e = getenv("PMW2_SIZE");
    if (!e || sscanf(e, "%dx%d", w, h) != 2) { *w = 960; *h = 544; }
    return 0;
}
void host_os_gfx_swap(void) {}
void host_os_gfx_idle(void) {}

int main(void) { return host_port_main(); }
