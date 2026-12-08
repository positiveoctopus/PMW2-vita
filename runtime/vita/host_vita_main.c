/* Point d'entrée sur la PS Vita : tout le démarrage est dans la couche portable
 * (runtime/port/host_port_main.c), au-dessus de host_os_vita.c. */
#include "host_port.h"
#include <psp2/power.h>

/* Tas de la bibliothèque C (newlib) : petits objets de l'hôte seulement, la mémoire du
 * jeu étant un bloc à part (host_os_alloc_guest). Le plus gros : la lecture de PES5.exe
 * au démarrage (10 Mo, rendus aussitôt) et la conversion d'une texture 1024x1024 (4 Mo). */
int _newlib_heap_size_user = 24 * 1024 * 1024;

/* Fréquences maximales prévues par la console (par défaut : 333 MHz). Elles ne valent
 * que pour cette application et disparaissent à sa fermeture. */
int main(void) {
    host_cpu_enter();
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(166);           /* the clocks chosen for this port: 444 MHz CPU, 166 MHz GPU */
    scePowerSetGpuXbarClockFrequency(111);
    host_log("Fréquences : processeur %d MHz, bus %d MHz, processeur graphique %d MHz",
             scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());
    return host_port_main();
}
