/* Point d'entrée sur la PS Vita : tout le démarrage est dans la couche portable
 * (runtime/port/host_port_main.c), au-dessus de host_os_vita.c. */
#include "host_port.h"
#include "cpu_placement.h"
#include <psp2/power.h>
#include <psp2/kernel/sysmem.h>

extern int sceAppMgrGrowMemory(unsigned int size, unsigned int flags);

/* Tas de la bibliothèque C (newlib) : petits objets de l'hôte seulement, la mémoire du
 * jeu étant un bloc à part (host_os_alloc_guest). Do NOT inflate sceLibcHeapSize or
 * sceUserMainThreadStackSize here: main() immediately spawns big_thread with its own stack. */
int _newlib_heap_size_user = 24 * 1024 * 1024;

static void try_dmr_grow_memory(void) {
    int rc = sceAppMgrGrowMemory(16u << 20, 0);
    if (rc < 0) rc = sceAppMgrGrowMemory(125u << 20, 0);
    SceKernelFreeMemorySizeInfo info;
    info.size = sizeof info;
    sceKernelGetFreeMemorySize(&info);
    host_log("[RAM-init] DMR sceAppMgrGrowMemory rc=0x%08X free_user=%u MiB free_cdram=%u MiB",
             (unsigned)rc, (unsigned)(info.size_user >> 20), (unsigned)(info.size_cdram >> 20));
}

int main(void) {
    host_cpu_enter();
    try_dmr_grow_memory();
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(166);
    scePowerSetGpuXbarClockFrequency(166);
    host_log("[clocks] CPU=%d MHz Bus=%d MHz GPU=%d MHz XBAR=%d MHz",
             scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
             scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
#ifdef PMW2_TEST
    void host_test_start(void);
    host_test_start();
#endif
    pmw2_cpu_init();
    return host_port_main();
}
