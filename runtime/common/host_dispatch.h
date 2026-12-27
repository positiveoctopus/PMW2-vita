/* Table de dispatch : adresse x86 d'une fonction du jeu -> fonction C traduite.
 * Le tableau est généré par tools/pe2xrecomp/gen_tables.py (work/pes5/gen/dispatch_table.c),
 * trié par adresse croissante. */
#ifndef HOST_DISPATCH_H
#define HOST_DISPATCH_H

#include <stdint.h>

typedef void (*HostGuestFn)(void);

typedef struct {
    uint32_t va;
    HostGuestFn fn;
} HostDispatchEntry;

extern const HostDispatchEntry host_dispatch_table[];
extern const uint32_t host_dispatch_count;

#endif
