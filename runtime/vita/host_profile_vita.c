/* Profileur par échantillonnage du thread du jeu, sur la Vita.
 *
 * Seulement dans la version de profil : PROFIL=1 bash runtime/vita/build_vita.sh, qui compile
 * le C traduit marqué par tools/pe2xrecomp/prof_marks.py (chaque fonction écrit son adresse
 * dans la case 376 du bloc de registres de son thread) et définit PES5_PROFIL.
 *
 * Un thread lit la case du thread du jeu toutes les 0,5 à 1,5 ms (durée irrégulière, pour ne
 * pas se caler sur le rythme du jeu) et compte les adresses. Les fonctions de la couche hôte
 * appelées par le jeu (Direct3D, fichiers…) apparaissent sous leur adresse 0xFE…… avec leur nom.
 * Les échantillons « match » sont ceux des fenêtres de 300 images où le jeu dessine plus de
 * 100 fois par shader par image ; les échantillons « image longue » sont ceux du match pris
 * alors que l'image en cours dure déjà depuis plus de 40 ms (brefs arrêts). Le classement,
 * par échantillons d'images longues puis de match, est réécrit toutes les 10 s dans
 * ux0:data/pes5/profil.txt. */
#include "host.h"
#include "host_os.h"

void host_profile_start(void *game_cpu);

#ifdef PES5_PROFIL
#include <stdio.h>
#include <string.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>

extern volatile uint32_t g_pes5_vs_draws;          /* host_port_d3d8_dev.c */
extern volatile uint64_t g_pes5_present_t;         /* idem : horloge au dernier Present */
const char *host_import_name_for(uint32_t va);     /* host_port_imports.c */

#define NSLOT 16384u
typedef struct { uint32_t va, all, match, longue; } Entry;
static Entry s_tab[NSLOT];
static Entry s_sorted[NSLOT];
static volatile const char *s_cpu;
static uint32_t s_all, s_match, s_longue, s_none;
static char s_buf[96 << 10];

static void count(uint32_t va, int match, int longue) {
    uint32_t k = (va * 2654435761u) >> 18;
    for (uint32_t n = 0; n < NSLOT; n++, k = (k + 1) & (NSLOT - 1)) {
        if (s_tab[k].va == va || !s_tab[k].va) {
            s_tab[k].va = va;
            s_tab[k].all++;
            if (match) s_tab[k].match++;
            if (longue) s_tab[k].longue++;
            return;
        }
    }
}

static int by_match(const void *a, const void *b) {
    const Entry *x = a, *y = b;
    if (x->longue != y->longue) return x->longue > y->longue ? -1 : 1;
    if (x->match != y->match) return x->match > y->match ? -1 : 1;
    return x->all > y->all ? -1 : x->all < y->all;
}

static void dump(void) {
    uint32_t n = 0;
    for (uint32_t k = 0; k < NSLOT; k++)
        if (s_tab[k].va) s_sorted[n++] = s_tab[k];
    qsort(s_sorted, n, sizeof(Entry), by_match);
    size_t len = (size_t)snprintf(s_buf, sizeof s_buf,
        "# %u échantillons, dont %u en match et %u pendant des images longues du match ; %u hors du code traduit\n"
        "# adresse, échantillons d'images longues, %% des images longues, %% cumulé, échantillons en match, "
        "%% du match, échantillons au total, nom (couche hôte)\n",
        s_all, s_match, s_longue, s_none);
    uint32_t cum = 0;
    for (uint32_t i = 0; i < n && i < 600 && len < sizeof s_buf - 200; i++) {
        cum += s_sorted[i].longue;
        const char *name = s_sorted[i].va >= 0xFE000000u ? host_import_name_for(s_sorted[i].va) : NULL;
        len += (size_t)snprintf(s_buf + len, sizeof s_buf - len, "%08X %u %.2f %.2f %u %.2f %u %s\n", s_sorted[i].va,
                                s_sorted[i].longue, s_longue ? 100.0 * s_sorted[i].longue / s_longue : 0.0,
                                s_longue ? 100.0 * cum / s_longue : 0.0, s_sorted[i].match,
                                s_match ? 100.0 * s_sorted[i].match / s_match : 0.0, s_sorted[i].all, name ? name : "");
    }
    SceUID fd = sceIoOpen("ux0:data/pes5/profil.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, s_buf, len);
        sceIoClose(fd);
    }
}

static int sampler(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    uint32_t rnd = 12345;
    SceUInt64 next = sceKernelGetProcessTimeWide() + 10000000u;
    for (;;) {
        rnd = rnd * 1664525u + 1013904223u;
        sceKernelDelayThread(500u + (rnd >> 22) % 1000u);
        uint32_t va = *(volatile const uint32_t *)(s_cpu + 376);
        int match = g_pes5_vs_draws > 100;
        uint64_t t0 = g_pes5_present_t;
        int longue = match && t0 && sceKernelGetProcessTimeWide() - t0 > 40000u;
        s_all++;
        if (match) s_match++;
        if (longue) s_longue++;
        if (va) count(va, match, longue);
        else s_none++;
        if (sceKernelGetProcessTimeWide() >= next) {
            dump();
            next += 10000000u;
        }
    }
    return 0;
}

void host_profile_start(void *game_cpu) {
    s_cpu = game_cpu;
    /* Plus prioritaire que le jeu (159) : l'échantillon tombe à l'heure prévue. */
    SceUID th = sceKernelCreateThread("pes5_profil", sampler, 64, 16 << 10, 0, 0, NULL);
    if (th >= 0 && sceKernelStartThread(th, 0, NULL) >= 0)
        host_log("Profileur : échantillonnage du thread du jeu (profil.txt toutes les 10 s)");
    else
        host_log("*** Profileur : thread impossible à créer");
}
#else
void host_profile_start(void *game_cpu) { (void)game_cpu; }
#endif
