/*
 * Runtime hôte (PC Windows 32 bits et PS Vita) pour le code de PES5.exe traduit en C
 * par xboxrecomp. Fichiers communs : runtime/common ; propres à chaque plateforme :
 * runtime/pc, runtime/vita.
 *
 * Modèle mémoire : toute la mémoire du jeu tient dans un bloc de GUEST_SPAN octets
 * réservé dans le processus hôte. Une adresse du jeu `va` correspond à l'adresse
 * hôte `va + g_xbox_mem_offset` (macro G2H). L'hôte étant lui aussi en 32 bits, les
 * structures Windows rangées dans la mémoire du jeu ont la disposition attendue par
 * les vraies fonctions Windows : on peut souvent leur passer G2H(adresse) tel quel.
 *
 * Convention d'appel des fonctions traduites : void f(void). Les arguments sont sur
 * la pile du jeu (g_esp), sous l'adresse de retour ; la valeur de retour va dans g_eax.
 */
#ifndef HOST_H
#define HOST_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp_types.h"
#include "host_dispatch.h"

/* ---- Plan de la mémoire du jeu (adresses du jeu) ----
 * Image de PES5.exe : 0x00400000..0x03C1B108 (56 Mo, dont 49 Mo de données non
 * initialisées). Mesuré sur un match complet : tas 41 Mo au plus, VirtualAlloc et
 * piles 5,2 Mo (docs/portage-vita.md). */
#define GUEST_NULL_GUARD  0x00010000u  /* 64 Ko non engagés : un déréférencement de NULL plante net */
#define GUEST_IMAGE_BASE  0x00400000u  /* ImageBase de PES5.exe (pas de relocations) */
#if 1
/* PMW2 (Vita and the Linux test build alike): flattened image 0x00400000..0x01108000 (13 MB, of which 9.8 MB
 * .brick zero-filled data; patch.dll at 0x01100000, see tools/pmw2/flatten.py). 148 MB in all. */
#define GUEST_SPAN        0x09400000u
#define GUEST_HEAP_LO     0x01200000u  /* heap: 110 MB (incl. the 25 MB pool patch.dll's init takes) */
#define GUEST_HEAP_HI     0x08000000u
#define GUEST_VMEM_LO     0x08000000u  /* VirtualAlloc and game thread stacks: 16 MB */
#define GUEST_VMEM_HI     0x09000000u
#define GUEST_STACK_LO    0x09000000u  /* main thread stack: 1 MB */
#define GUEST_STACK_HI    0x09100000u
#define GUEST_TEB         0x09200000u  /* fake TEB (fs:) */
#define GUEST_PEB         0x09201000u
#else
/* PC : 512 Mo réservés (large marge pour le développement) */
#define GUEST_SPAN        0x20000000u
#define GUEST_HEAP_LO     0x04000000u  /* tas : 320 Mo */
#define GUEST_HEAP_HI     0x18000000u
#define GUEST_VMEM_LO     0x18000000u  /* VirtualAlloc et piles des threads : 64 Mo */
#define GUEST_VMEM_HI     0x1C000000u
#define GUEST_STACK_LO    0x1C000000u  /* pile du thread principal : 1 Mo */
#define GUEST_STACK_HI    0x1C100000u
#define GUEST_TEB         0x1C200000u  /* faux TEB (fs:) */
#define GUEST_PEB         0x1C201000u
#endif
#define SYNTH_BASE        0xFE000000u  /* adresses synthétiques des fonctions importées */

/* ---- Conversions et accès ---- */
#define G2H(va)        ((void *)((uintptr_t)(uint32_t)(va) + (uintptr_t)g_xbox_mem_offset))
#define G2H_OR_NULL(va) ((va) ? G2H(va) : NULL)
#define H2G(p)         ((uint32_t)((uintptr_t)(p) - (uintptr_t)g_xbox_mem_offset))

/* n-ième argument (0 = premier) d'une fonction importée, lu sur la pile du jeu. */
#define ARG(n)         MEM32(g_esp + 4u + 4u * (uint32_t)(n))
/* Retour d'une fonction __stdcall : dépile l'adresse de retour et les arguments. */
#define STDCALL_RET(nargs, v) do { g_eax = (uint32_t)(v); g_esp += 4u + 4u * (uint32_t)(nargs); } while (0)
/* Retour d'une fonction __cdecl : l'appelant nettoie ses arguments. */
#define CDECL_RET(v)   do { g_eax = (uint32_t)(v); g_esp += 4u; } while (0)

/* ---- Journal ---- */
void host_log(const char *fmt, ...);
__attribute__((noreturn)) void host_fatal(const char *fmt, ...);
void host_dump_state(void);
/* Note une adresse de code sans fonction traduite (seeds_observed.txt, à côté de l'exe). */
void host_record_missing_code(uint32_t va);

/* ---- Tas et mémoire virtuelle du jeu (host_heap.c) ---- */
void     host_heap_init(void);
uint32_t host_alloc(uint32_t size, int zero);
uint32_t host_realloc(uint32_t p, uint32_t size, int zero);
void     host_free(uint32_t p);
uint32_t host_size(uint32_t p);
uint32_t host_strdup(const char *s);
uint32_t host_vmem_alloc(uint32_t addr, uint32_t size, uint32_t type);

/* ---- Imports Windows (host_win32.c, host_user32.c) ---- */
typedef struct { const char *name; HostGuestFn fn; } HostShim;
extern const HostShim host_user32_shims[];
extern const size_t host_user32_shim_count;
extern const HostShim host_files_shims[];
extern const size_t host_files_shim_count;
extern const HostShim host_d3d8_shims[];
extern const size_t host_d3d8_shim_count;
extern const HostShim host_dinput8_shims[];
extern const size_t host_dinput8_shim_count;
extern const HostShim host_net_shims[];
extern const size_t host_net_shim_count;
const char *host_ws2_ordinal_name(uint32_t ord);

/* Nom de la dernière fonction importée (ou méthode COM de l'hôte) appelée par le jeu. */
const char *host_current_import_name(void);

/* Enregistre une fonction de l'hôte appelable par le jeu et renvoie son adresse
 * synthétique (méthodes d'objets COM fabriqués par l'hôte, GetProcAddress…). */
uint32_t host_synth_register(const char *name, HostGuestFn fn);
/* Fabrique un objet COM dans la mémoire du jeu : [table de méthodes][données].
 * Renvoie l'adresse de l'objet ; `data_size` octets de données suivent le pointeur de table. */
uint32_t host_com_object(const char *iface, const HostShim *methods, int nmethods, uint32_t data_size);

void     host_files_init(void);
void     host_sandbox_path(const char *full, char *out);   /* + création des dossiers */
void     host_pes5_settings_prepare(void);                 /* host_pes5_settings.c */

/* Diagnostic des entrées (affiché périodiquement par Present). */
void     host_input_report(void);
void     host_user32_input_report(void);

/* Appelle une fonction du jeu (__stdcall) depuis l'hôte, en sauvegardant l'état du
 * thread x86 virtuel : sert aux rappels du système (procédure de fenêtre…). */
uint32_t host_call_guest(uint32_t fn_va, int nargs, const uint32_t *args);
uint32_t host_call_guest_cdecl(uint32_t fn_va, int nargs, const uint32_t *args);   /* the caller pops the arguments */
/* Dote le thread hôte courant d'un contexte x86 (pile, faux TEB) s'il n'en a pas. */
void host_ensure_guest_context(void);

void     host_imports_install(uint32_t image_base);
void     host_user32_init(void);
uint32_t host_synth_for_name(const char *name);
extern char g_host_exe_path[];
extern char g_host_game_dir[];

/* ---- Point d'arrivée du jalon : WinMain ---- */
#define PES5_WINMAIN_VA 0x005556C0u   /* PMW2 WinMain */
#define PMW2_PATCH_INIT 0x01101970u   /* patch.dll: the game's 25 MB memory pool (tools/pmw2/flatten.py) */
void host_winmain_hook(void);

#endif
