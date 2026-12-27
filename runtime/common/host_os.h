/* Interface système minimale, commune au PC et à la Vita.
 *
 * Le cœur du runtime (runtime/common) et la couche Windows portable (runtime/port)
 * n'appellent que ces fonctions ; chaque plateforme les fournit :
 *   PC   : runtime/pc/host_os_win.c    (Windows)
 *   Vita : runtime/vita/host_os_vita.c (sceKernel, sceIo, sceRtc)
 * Les chemins passés ici sont des chemins de l'hôte (ux0:data/pes5/... sur la Vita). */
#ifndef HOST_OS_H
#define HOST_OS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* ---- Verrous ---- */
/* Verrou récursif (comme une section critique de Windows). */
typedef struct HostLock HostLock;
HostLock *host_lock_create(void);
void      host_lock_enter(HostLock *l);
int       host_lock_try(HostLock *l);    /* 1 : verrou pris */
/* Réveil des attentes du jeu (objets du noyau) : un compteur de générations et un réveil
 * général. Une attente lit la génération, teste ses objets, puis dort jusqu'au prochain
 * réveil ou au délai. host_os_wake_init : une fois, avant tout autre thread. */
void      host_os_wake_init(void);
uint32_t  host_os_wake_gen(void);
void      host_os_wake_all(void);
void      host_os_wait_wake(uint32_t seen_gen, uint32_t max_ms);
void      host_lock_leave(HostLock *l);
/* Signal entre deux threads de l'hôte (comme un événement de Windows à remise à zéro
 * automatique) : un signal donné quand personne n'attend réveille la prochaine attente. */
typedef struct HostEvent HostEvent;
HostEvent *host_os_event_create(void);
void      host_os_event_signal(HostEvent *e);
void      host_os_event_wait(HostEvent *e, uint32_t max_ms);

/* ---- Temps ---- */
uint32_t host_os_thread_id(void);
uint32_t host_os_ticks_ms(void);          /* millisecondes depuis le démarrage */
uint64_t host_os_perf_counter(void);      /* compteur haute résolution… */
uint64_t host_os_perf_frequency(void);    /* …et sa fréquence (Hz) */
void     host_os_sleep_ms(uint32_t ms);
uint64_t host_os_filetime_now(void);      /* FILETIME : centaines de ns depuis 1601 (UTC) */
typedef struct { uint16_t year, month, dow, day, hour, minute, second, ms; } HostTime;
void     host_os_local_time(HostTime *t);

/* ---- Journal, fichiers de travail, fin ---- */
/* Écrit des lignes complètes du journal ; appelée sous le verrou du journal (host_log).
 * PC : stdout, aussitôt. Vita : fichier sur la carte mémoire, écrit par un thread à part
 * (voir host_os_vita.c) ; host_os_exit écrit ce qui reste avant de quitter. */
void     host_os_log_write(const char *s, size_t n);
/* Chemin d'un fichier de travail du runtime (seeds_observed.txt, journal…). */
void     host_os_data_path(const char *name, char *out, size_t size);
__attribute__((noreturn)) void host_os_exit(int code);

/* ---- Threads ---- */
/* Crée et démarre un thread de l'hôte exécutant fn(arg). 0 si impossible. */
int      host_os_thread_create(void (*fn)(void *), void *arg, uint32_t stack_bytes);
/* La fenêtre du jeu a-t-elle le premier plan ? (toujours vrai sur la Vita) */
int      host_os_has_focus(void);
/* Touche du clavier enfoncée (code DIK de DirectInput) ; toujours 0 sur la Vita. */
int      host_os_key_down(uint32_t dik);
/* Journalise la profondeur maximale atteinte dans la pile de chaque thread de l'hôte,
 * quand elle a augmenté (Vita ; rien sur PC). */
void     host_os_stack_report(void);
/* Pour le chien de garde : état d'un thread de l'hôte (identifiant host_os_thread_id)
 * vu par le système (Vita : en cours, prêt, en attente ; priorité, cœur) et temps de
 * calcul qu'il a consommé, en microsecondes. Chaîne vide si inconnu. */
void     host_os_thread_info(uint32_t tid, char *out, size_t size, uint64_t *cpu_us);

/* Vita seulement : crée le bloc des registres x86 du thread courant ; exécute fn(arg)
 * avec un bloc neuf, en préservant les registres réservés pour l'appelant. */
void     host_cpu_enter(void);
void     host_cpu_thread_run(void (*fn)(void *), void *arg);

/* ---- Démarrage (couche portable, runtime/port) ---- */
/* Bloc de `size` octets pour la mémoire du jeu, mis à zéro. NULL si impossible. */
void    *host_os_alloc_guest(uint32_t size);
/* Exécute fn dans un thread doté d'une grande pile hôte et attend sa fin. */
void     host_os_run_big_thread(void (*fn)(void), uint32_t stack_bytes);
/* Où se trouvent PES5.exe et les données du jeu (dossier dat\), et où écrire les
 * sauvegardes et réglages (le « Documents » du jeu). */
const char *host_os_exe_file(void);
const char *host_os_game_dir(void);
const char *host_os_save_dir(void);

/* ---- Affichage (périphérique Direct3D 8 de la couche portable) ---- */
/* Crée le contexte OpenGL (vitaGL sur la Vita, une fenêtre OpenGL sur PC) dans le
 * thread appelant et donne la taille de l'écran. 0 si tout va bien. Ensuite, OpenGL
 * n'est appelé que depuis ce thread. */
int      host_os_gfx_init(int *screen_w, int *screen_h);
/* Affiche l'image terminée (échange des tampons). */
void     host_os_gfx_swap(void);
/* Appelé par le thread d'OpenGL quand il attend du travail (PC : traite les messages de
 * la fenêtre, qui appartient à ce thread ; Vita : rien). */
void     host_os_gfx_idle(void);

/* ---- Fichiers (décalages 64 bits : les archives AFS du jeu sont grandes) ---- */
enum { HOST_OPEN_READ = 1, HOST_OPEN_WRITE = 2, HOST_OPEN_CREATE = 4, HOST_OPEN_TRUNC = 8 };
intptr_t host_os_open(const char *path, int flags);        /* < 0 : échec */
int32_t  host_os_read(intptr_t f, void *buf, uint32_t n);  /* octets lus, < 0 : erreur */
int32_t  host_os_write(intptr_t f, const void *buf, uint32_t n);
int64_t  host_os_seek(intptr_t f, int64_t off, int whence); /* SEEK_SET/CUR/END ; renvoie la position */
void     host_os_close(intptr_t f);
/* 0 si le chemin existe ; *is_dir et *size renseignés. */
int      host_os_stat(const char *path, int *is_dir, int64_t *size);
int      host_os_mkdir(const char *path);                  /* 0 : créé */
int      host_os_remove(const char *path, int is_dir);     /* 0 : supprimé */
/* Parcours d'un dossier : NULL si impossible ; next renvoie 0 à la fin. */
void    *host_os_dir_open(const char *path);
int      host_os_dir_next(void *d, char *name, size_t size, int *is_dir, int64_t *bytes);
void     host_os_dir_close(void *d);

#endif
