/* Couche Windows portable (runtime/port) : les fonctions de Windows dont PES5 a besoin,
 * réécrites en C au-dessus de host_os.h. Elle tourne telle quelle sur la Vita et sur
 * PC (pes5_port.exe, pour tester sans la console).
 *
 *   host_port_imports.c  : table des imports, adresses synthétiques, objets COM
 *   host_port_kernel32.c : système, mémoire, threads et synchronisation, temps, chaînes
 *   host_port_files.c    : chemins Windows -> hôte, fichiers, recherche, dossiers
 *   host_port_user32.c   : fenêtre virtuelle, messages, GDI minimal
 *   host_port_system.c   : registre (advapi32), shell32, ole32
 *   host_port_d3d8.c     : Direct3D 8 (pour l'instant : l'objet IDirect3D8)
 *   host_port_main.c     : chargement de PES5.exe et démarrage */
#ifndef HOST_PORT_H
#define HOST_PORT_H

#include "host.h"
#include "host_os.h"

typedef struct { const HostShim *shims; const size_t *count; } HostShimTable;

extern const HostShim host_port_kernel32_shims[], host_port_files_shims[], host_port_user32_shims[],
    host_port_system_shims[], host_port_d3d9_shims[], host_port_d3d8_shims[], host_port_game_shims[], host_port_media_shims[], host_port_dinput8_shims[],
    host_port_net_shims[];
extern const size_t host_port_kernel32_shim_count, host_port_files_shim_count, host_port_user32_shim_count,
    host_port_system_shim_count, host_port_d3d9_shim_count, host_port_d3d8_shim_count, host_port_game_shim_count, host_port_media_shim_count,
    host_port_dinput8_shim_count, host_port_net_shim_count;

void     host_port_set_last_error(uint32_t e);
uint32_t host_port_last_error(void);

void host_port_kernel32_init(void);
void host_port_signal_event(uint32_t h);
int  host_port_is_kernel_object(uint32_t h);
void host_port_close_kernel_object(uint32_t h);
uint32_t host_frame_count(void);
/* Chien de garde (host_port_kernel32.c) : inscription d'un thread qui exécute du code
 * du jeu (start : sa fonction ; 0 pour le thread principal), et démarrage. */
void host_port_thread_register(uint32_t start);
void host_port_watchdog_start(void);
void host_port_files_init(void);
/* Cumulative ReadFile calls, successful bytes and time spent across guest threads. */
void host_port_lectures(uint64_t *ticks, uint64_t *octets, uint32_t *n);
void host_port_user32_init(void);

/* Fichiers : CloseHandle délègue aux fichiers ; renvoie 1 si la poignée était un fichier. */
int  host_port_files_close(uint32_t h);
/* Chemin Windows vu par le jeu ("C:\PES5\dat\x.afs", relatif au dossier courant…) ->
 * chemin de l'hôte. */
void host_port_map_path(const char *win, char *host, size_t size);
/* Dossiers Windows vus par le jeu. */
/* PORT_GAME_DIR: runtime/common/game.h */
#define PORT_DOCS_DIR "C:\\Documents"

/* Pile hôte des threads du jeu et du thread des minuteurs (le thread principal du jeu
 * a la sienne, 32 Mo). Sur la Vita, chaque pile est prise dans la mémoire principale,
 * déjà occupée par la mémoire du jeu et vitaGL : 2 Mo par thread. La mesure
 * host_os_stack_report() dit s'il en faut plus. */
#define HOST_THREAD_STACK (2u << 20)

int  host_port_main(void);

#define PORT_TRUE  1u
#define PORT_FALSE 0u
#define ERROR_FILE_NOT_FOUND_ 2u
#define ERROR_PATH_NOT_FOUND_ 3u
#define ERROR_ACCESS_DENIED_ 5u
#define ERROR_INVALID_HANDLE_ 6u
#define ERROR_NO_MORE_FILES_ 18u
#define ERROR_ALREADY_EXISTS_ 183u
#define ERROR_INVALID_PARAMETER_ 87u
#define ERROR_INSUFFICIENT_BUFFER_ 122u

#endif
