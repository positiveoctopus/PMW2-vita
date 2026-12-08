/* Direct3D 9 for PMW2 (design after usm_vita's: a full state store, then a GL renderer on another core).
 * Step 1: Direct3DCreate9 is reached and logged, nothing more. */
#include "host_port.h"

static void w_Direct3DCreate9(void) {
    host_log("\n=== Direct3DCreate9(SDK %u): reached. The D3D9 device is the next step. ===", ARG(0));
    host_dump_state();
    host_os_exit(0);
}

const HostShim host_port_d3d9_shims[] = {
    {"Direct3DCreate9", w_Direct3DCreate9},
};
const size_t host_port_d3d9_shim_count = sizeof host_port_d3d9_shims / sizeof host_port_d3d9_shims[0];
