/* Table des imports de PES5.exe pour la couche portable (même principe que sur PC,
 * voir runtime/pc/host_win32.c) : chaque fonction Windows importée reçoit une adresse
 * synthétique SYNTH_BASE + 4*i écrite dans l'IAT ; le code traduit y arrive par
 * recomp_lookup_kernel. Un import sans implémentation arrête le programme en donnant
 * son nom (développement itératif). L'en-tête PE est lu directement dans la mémoire
 * du jeu (pas de windows.h sur la Vita). */
#include "host_port.h"

#include <strings.h>

static int s_trace;
const char *host_dsound_ordinal_name(uint32_t ord);   /* host_port_media.c */

static const HostShimTable s_tables[] = {
    {host_port_kernel32_shims, &host_port_kernel32_shim_count},
    {host_port_files_shims, &host_port_files_shim_count},
    {host_port_user32_shims, &host_port_user32_shim_count},
    {host_port_system_shims, &host_port_system_shim_count},
#ifdef GAME_RENDER_D3D8
    {host_port_d3d8_shims, &host_port_d3d8_shim_count},
#else
    {host_port_d3d9_shims, &host_port_d3d9_shim_count},
#endif
    {host_port_game_shims, &host_port_game_shim_count},
    {host_port_media_shims, &host_port_media_shim_count},
    {host_port_dinput8_shims, &host_port_dinput8_shim_count},
    {host_port_net_shims, &host_port_net_shim_count},
};

static HostGuestFn find_shim(const char *name) {
    for (size_t t = 0; t < sizeof s_tables / sizeof s_tables[0]; t++)
        for (size_t i = 0; i < *s_tables[t].count; i++)
            if (strcmp(s_tables[t].shims[i].name, name) == 0) return s_tables[t].shims[i].fn;
    return NULL;
}

#define MAX_IMPORTS 1024
static struct { char dll[32]; char name[64]; HostGuestFn fn; } s_imp[MAX_IMPORTS];
static uint32_t s_nimp;
static __thread uint32_t s_cur_import;

static uint32_t add_import(const char *dll, const char *name) {
    if (s_nimp == MAX_IMPORTS) host_fatal("trop d'imports");
    snprintf(s_imp[s_nimp].dll, sizeof s_imp[0].dll, "%s", dll);
    snprintf(s_imp[s_nimp].name, sizeof s_imp[0].name, "%s", name);
    s_imp[s_nimp].fn = find_shim(name);
    return s_nimp++;
}

static void unimplemented_import(void) {
    host_fatal("fonction Windows non implémentée sur la Vita : %s!%s  (arguments : %08X %08X %08X %08X)",
               s_imp[s_cur_import].dll, s_imp[s_cur_import].name, ARG(0), ARG(1), ARG(2), ARG(3));
}

recomp_func_t recomp_lookup_kernel(uint32_t va) {
    if (va < SYNTH_BASE) return NULL;
    uint32_t i = (va - SYNTH_BASE) / 4u;
    if (i >= s_nimp) return NULL;
    s_cur_import = i;
#ifdef PMW2_PROFILE
    HOST_PROFILE_MARK(va);
#endif
    if (s_trace) host_log("  -> %s!%s(%08X, %08X, %08X)", s_imp[i].dll, s_imp[i].name, ARG(0), ARG(1), ARG(2));
    return s_imp[i].fn ? s_imp[i].fn : unimplemented_import;
}

#ifdef GAME_PMW2
/* patch.dll's own imports (its IAT, relocated into the image): table generated from the user's patch.dll by
 * tools/pmw2/gen_patch_imports.py. */
typedef struct { uint32_t slot; const char *dll, *name; } PatchImport;
extern const PatchImport g_patch_imports[];
extern const unsigned g_patch_import_count;
void host_patch_imports_install(void) {
    uint32_t implemented = 0;
    for (unsigned k = 0; k < g_patch_import_count; k++) {
        uint32_t idx = add_import(g_patch_imports[k].dll, g_patch_imports[k].name);
        if (s_imp[idx].fn) implemented++;
        MEM32(g_patch_imports[k].slot) = SYNTH_BASE + 4u * idx;
    }
    host_log("patch.dll imports : %u, %u implemented", g_patch_import_count, implemented);
}

#endif

const char *host_current_import_name(void) { return s_imp[s_cur_import].name; }

/* Nom d'une fonction de la couche hôte d'après son adresse synthétique (profileur). */
const char *host_import_name_for(uint32_t va) {
    if (va < SYNTH_BASE || (va - SYNTH_BASE) / 4u >= s_nimp) return NULL;
    return s_imp[(va - SYNTH_BASE) / 4u].name;
}

uint32_t host_synth_register(const char *name, HostGuestFn fn) {
    uint32_t i = add_import("hôte", name);
    s_imp[i].fn = fn;
    return SYNTH_BASE + 4u * i;
}

uint32_t host_com_object(const char *iface, const HostShim *methods, int nmethods, uint32_t data_size) {
    static struct { const char *iface; uint32_t vtbl; } cache[64];
    static int ncache;
    uint32_t vtbl = 0;
    for (int i = 0; i < ncache; i++)
        if (cache[i].iface == iface || strcmp(cache[i].iface, iface) == 0) { vtbl = cache[i].vtbl; break; }
    if (!vtbl) {
        vtbl = host_alloc(4u * (uint32_t)nmethods, 1);
        for (int i = 0; i < nmethods; i++) {
            char name[64];
            snprintf(name, sizeof name, "%s::%s", iface, methods[i].name);
            MEM32(vtbl + 4u * (uint32_t)i) = host_synth_register(name, methods[i].fn);
        }
        if (ncache < 64) { cache[ncache].iface = iface; cache[ncache].vtbl = vtbl; ncache++; }
    }
    uint32_t obj = host_alloc(4u + data_size, 1);
    MEM32(obj) = vtbl;
    return obj;
}

uint32_t host_synth_for_name(const char *name) {
    for (uint32_t i = 0; i < s_nimp; i++)
        if (strcmp(s_imp[i].name, name) == 0) return SYNTH_BASE + 4u * i;
    if (!find_shim(name)) return 0;
    return SYNTH_BASE + 4u * add_import("dynamique", name);
}

/* En-tête PE (décalages fixes) : e_lfanew en 0x3C ; en-tête optionnel en +24 ; table
 * des répertoires en +96 de l'en-tête optionnel (n° 1 = imports). Descripteur d'import
 * (20 octets) : OriginalFirstThunk +0, Name +12, FirstThunk +16. */
void host_imports_install(uint32_t base) {
    s_trace = getenv("PES5_TRACE_IMPORTS") != NULL;
    uint32_t nt = base + MEM32(base + 0x3C);
    uint32_t dir = MEM32(nt + 24 + 104);
    uint32_t implemented = 0;
    for (uint32_t d = base + dir; MEM32(d + 12); d += 20) {
        const char *dll = (const char *)G2H(base + MEM32(d + 12));
        uint32_t names = MEM32(d + 0) ? MEM32(d + 0) : MEM32(d + 16);
        uint32_t iat = MEM32(d + 16);
        for (uint32_t j = 0;; j++) {
            uint32_t thunk = MEM32(base + names + 4u * j);
            if (!thunk) break;
            char ord[16];
            const char *name;
            if (thunk & 0x80000000u) {
                const char *known = NULL;
                if (strcasecmp(dll, "WS2_32.dll") == 0 || strcasecmp(dll, "WSOCK32.dll") == 0)
                    known = host_ws2_ordinal_name(thunk & 0xFFFFu);
                else if (strcasecmp(dll, "DSOUND.dll") == 0)
                    known = host_dsound_ordinal_name(thunk & 0xFFFFu);
                snprintf(ord, sizeof ord, "#%u", thunk & 0xFFFFu);
                name = known ? known : ord;
            } else {
                name = (const char *)G2H(base + thunk + 2u);
            }
            uint32_t idx = add_import(dll, name);
            if (s_imp[idx].fn) implemented++;
            MEM32(base + iat + 4u * j) = SYNTH_BASE + 4u * idx;
        }
    }
    host_log("Imports : %u fonctions Windows, %u implémentées par la couche portable", s_nimp, implemented);
}
