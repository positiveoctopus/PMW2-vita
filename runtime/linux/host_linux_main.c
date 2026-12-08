/* Linux test build: pad and display placeholders, then the portable layer's startup. */
#include "host_port.h"
#include "host_pad.h"

void host_pad_init(void) {}
int host_pad_connected(int i) { return i == 0; }
int host_pad_read(int i, HostPad *out) { if (i) return 0; memset(out, 0, sizeof *out); return 1; }

int host_os_gfx_init(int *w, int *h) { *w = 960; *h = 544; return 0; }
void host_os_gfx_swap(void) {}
void host_os_gfx_idle(void) {}

int main(void) { return host_port_main(); }
