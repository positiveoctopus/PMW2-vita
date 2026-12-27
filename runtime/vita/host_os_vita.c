/* host_os.h for the PS Vita (sceKernel, sceIo, sceRtc).
 *   app0:PMW2_flat.exe          : the flattened image the code was translated from (in the .vpk)
 *   ux0:data/pmw2/              : the game folder (PMW2-1..4.dat, netdata, music, Bink), copied from the PC
 *   ux0:data/pmw2/save/         : the game's "Documents" (settings, saves)
 *   ux0:data/pmw2/journal.txt   : runtime log */
#include "host_os.h"
#include "game.h"

#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/rtc.h>

#define DATA_DIR GAME_VITA_DIR

/* ---- Verrous ---- */
struct HostLock { SceKernelLwMutexWork work; };

HostLock *host_lock_create(void) {
    HostLock *l = memalign(8, sizeof *l);
    sceKernelCreateLwMutex(&l->work, "pmw2_lock", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
    return l;
}
void host_lock_enter(HostLock *l) { sceKernelLockLwMutex(&l->work, 1, NULL); }
int host_lock_try(HostLock *l) { return sceKernelTryLockLwMutex(&l->work, 1) == 0; }

static SceKernelLwMutexWork s_wake_mx __attribute__((aligned(8)));
static SceKernelLwCondWork s_wake_cv __attribute__((aligned(8)));
static volatile uint32_t s_wake_gen, s_wake_waiters;
void host_os_wake_init(void) {
    sceKernelCreateLwMutex(&s_wake_mx, "pmw2_wake", 0, 0, NULL);
    sceKernelCreateLwCond(&s_wake_cv, "pmw2_wake", 0, &s_wake_mx, NULL);
}
uint32_t host_os_wake_gen(void) { return __atomic_load_n(&s_wake_gen, __ATOMIC_ACQUIRE); }
void host_os_wake_all(void) {
    __atomic_add_fetch(&s_wake_gen, 1u, __ATOMIC_SEQ_CST);
    if (!__atomic_load_n(&s_wake_waiters, __ATOMIC_SEQ_CST)) return;   /* personne n'attend */
    sceKernelLockLwMutex(&s_wake_mx, 1, NULL);
    sceKernelSignalLwCondAll(&s_wake_cv);
    sceKernelUnlockLwMutex(&s_wake_mx, 1);
}
void host_os_wait_wake(uint32_t seen, uint32_t max_ms) {
    unsigned int us = max_ms * 1000u;
    sceKernelLockLwMutex(&s_wake_mx, 1, NULL);
    __atomic_add_fetch(&s_wake_waiters, 1u, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&s_wake_gen, __ATOMIC_SEQ_CST) == seen) sceKernelWaitLwCond(&s_wake_cv, &us);
    __atomic_sub_fetch(&s_wake_waiters, 1u, __ATOMIC_SEQ_CST);
    sceKernelUnlockLwMutex(&s_wake_mx, 1);
}
void host_lock_leave(HostLock *l) { sceKernelUnlockLwMutex(&l->work, 1); }

/* Signal : sémaphore plafonné à 1 (un signal de trop est sans effet). */
struct HostEvent { SceUID sema; };
HostEvent *host_os_event_create(void) {
    HostEvent *e = malloc(sizeof *e);
    e->sema = sceKernelCreateSema("pmw2_signal", 0, 0, 1, NULL);
    return e;
}
void host_os_event_signal(HostEvent *e) { sceKernelSignalSema(e->sema, 1); }
void host_os_event_wait(HostEvent *e, uint32_t max_ms) {
    SceUInt us = max_ms * 1000u;
    sceKernelWaitSema(e->sema, 1, &us);
}

/* ---- Temps ---- */
uint32_t host_os_thread_id(void) { return (uint32_t)sceKernelGetThreadId(); }
uint32_t host_os_ticks_ms(void) { return (uint32_t)(sceKernelGetProcessTimeWide() / 1000u); }
uint64_t host_os_perf_counter(void) { return sceKernelGetProcessTimeWide(); }   /* microsecondes */
uint64_t host_os_perf_frequency(void) { return 1000000u; }
void host_os_sleep_ms(uint32_t ms) { sceKernelDelayThread(ms * 1000u); }

/* Tick de la Vita : microsecondes depuis l'an 1 ; de l'an 1 à 1601 : 50 491 123 200 s. */
uint64_t host_os_filetime_now(void) {
    SceRtcTick t;
    sceRtcGetCurrentTick(&t);
    return (t.tick - 50491123200ull * 1000000ull) * 10ull;
}
void host_os_local_time(HostTime *t) {
    SceDateTime d;
    sceRtcGetCurrentClockLocalTime(&d);
    t->year = d.year; t->month = d.month; t->day = d.day;
    t->dow = (uint16_t)sceRtcGetDayOfWeek(d.year, d.month, d.day);
    t->hour = d.hour; t->minute = d.minute; t->second = d.second; t->ms = (uint16_t)(d.microsecond / 1000u);
}

/* ---- Journal, fichiers de travail, fin ---- */
/* Chaque écriture sur la carte mémoire coûte plusieurs millisecondes : les ~8 lignes de
 * mesures écrites toutes les 300 images bloquaient le thread du jeu 50 à 65 ms (un à-coup
 * toutes les 5 secondes, et des pas du match perdus). Les lignes sont donc copiées dans un
 * tampon en mémoire, qu'un thread d'écriture vide sur la carte toutes les 100 ms (tampon
 * plein : il est écrit tout de suite). host_os_exit écrit ce qui reste avant de quitter.
 * Un plantage brutal peut perdre les 100 dernières ms du journal : pour chercher un
 * plantage, le fichier ux0:data/pmw2/journal_immediat.txt (contenu sans importance)
 * rétablit l'écriture immédiate de chaque ligne. */
#define LOG_BUF (64u << 10)
static SceUID s_log_fd = -1;
static int s_log_direct;
static HostLock *s_log_io, *s_log_mem;   /* écriture sur la carte ; tampons */
static char s_log_buf[2][LOG_BUF];
static uint32_t s_log_len;               /* octets en attente dans s_log_buf[s_log_cur] */
static int s_log_cur;

static void log_io_write(const char *s, size_t n) {
    while (n && s_log_fd >= 0) {
        int w = sceIoWrite(s_log_fd, s, n);
        if (w <= 0) break;
        s += w;
        n -= (size_t)w;
    }
}
/* Écrit le tampon en cours sur la carte ; l'autre tampon reçoit les lignes suivantes. */
static void log_drain(void) {
    host_lock_enter(s_log_io);
    host_lock_enter(s_log_mem);
    int b = s_log_cur;
    uint32_t n = s_log_len;
    s_log_cur ^= 1;
    s_log_len = 0;
    host_lock_leave(s_log_mem);
    log_io_write(s_log_buf[b], n);
    host_lock_leave(s_log_io);
}
#include "cpu_placement.h"
static int log_writer(SceSize args, void *argp) {
    pmw2_cpu_pin_log_thread();
    (void)args;
    (void)argp;
    for (;;) {
        sceKernelDelayThread(100 * 1000);
        log_drain();
    }
    return 0;
}
static void log_open(void) {
    sceIoMkdir(DATA_DIR, 0777);
    s_log_fd = sceIoOpen(DATA_DIR "/journal.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    s_log_io = host_lock_create();
    s_log_mem = host_lock_create();
    SceIoStat st;
    s_log_direct = sceIoGetstat(DATA_DIR "/journal_immediat.txt", &st) >= 0;
    if (s_log_direct) return;
    SceUID th = sceKernelCreateThread("pmw2_log", log_writer, 0x10000100, 16 << 10, 0, 0, NULL);
    if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) s_log_direct = 1;
}
void host_os_log_write(const char *s, size_t n) {
    if (!s_log_io) log_open();      /* premier appel : thread de démarrage, seul */
    if (!s_log_direct && n <= LOG_BUF) {
        for (;;) {
            host_lock_enter(s_log_mem);
            if (s_log_len + n <= LOG_BUF) {
                memcpy(s_log_buf[s_log_cur] + s_log_len, s, n);
                s_log_len += (uint32_t)n;
                host_lock_leave(s_log_mem);
                return;
            }
            host_lock_leave(s_log_mem);
            log_drain();
        }
    }
    if (!s_log_direct) log_drain();
    host_lock_enter(s_log_io);
    log_io_write(s, n);
    host_lock_leave(s_log_io);
}

void host_os_data_path(const char *name, char *out, size_t size) {
    snprintf(out, size, DATA_DIR "/%s", name);
}

void host_os_exit(int code) {
    if (s_log_io && !s_log_direct) log_drain();
    sceKernelExitProcess(code);
    for (;;) sceKernelDelayThread(1000000);
}

/* ---- Démarrage ---- */
void *host_os_alloc_guest(uint32_t size) {
    SceUID blk = sceKernelAllocMemBlock("pmw2_guest_memory", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, size, NULL);
    if (blk < 0) return NULL;
    void *mem = NULL;
    sceKernelGetMemBlockBase(blk, &mem);
    memset(mem, 0, size);
    return mem;
}

/* Threads créés par pthread : les variables « propres à chaque thread » (__thread, où
 * vivent les registres x86 émulés) passent par les clés de pthread (emutls) et ne sont
 * vraiment séparées que pour des threads que pthread connaît. */
#include <pthread.h>

void host_log(const char *fmt, ...);

/* Mesure des piles : au départ, chaque thread remplit d'un motif le bas de sa pile
 * (64 Ko laissés au fond par prudence, 4 Ko sous le cadre courant). host_os_stack_report()
 * cherche jusqu'où le motif a été écrasé. Un débordement de pile sur la Vita tue le
 * programme sans laisser de trace : cette mesure dit si les piles sont assez grandes. */
#define STK_MAX 32
#define STK_PAT 0xA5A5A5A5u
typedef struct { uint32_t *lo; uint8_t *top; const uint32_t *mark; uint32_t size, reported; int id; } StackWatch;
static StackWatch s_stk[STK_MAX];
static pthread_mutex_t s_stk_mx = PTHREAD_MUTEX_INITIALIZER;

static int stack_watch_begin(uint32_t size) {
    uint8_t here;
    uint8_t *top = &here;
    if (size <= (128u << 10)) return -1;
    uint32_t *lo = (uint32_t *)(((uintptr_t)top - size + (64u << 10)) & ~(uintptr_t)3);
    uint32_t *hi = (uint32_t *)(((uintptr_t)top - (4u << 10)) & ~(uintptr_t)3);
    for (volatile uint32_t *p = lo; p < hi; p++) *p = STK_PAT;
    pthread_mutex_lock(&s_stk_mx);
    int slot = -1;
    for (int i = 0; i < STK_MAX && slot < 0; i++)
        if (!s_stk[i].lo) slot = i;
    if (slot >= 0) s_stk[slot] = (StackWatch){ lo, top, NULL, size, 0, sceKernelGetThreadId() };
    pthread_mutex_unlock(&s_stk_mx);
    return slot;
}
static void stack_watch_end(int slot) {
    if (slot < 0) return;
    pthread_mutex_lock(&s_stk_mx);
    s_stk[slot].lo = NULL;              /* la pile va être rendue : ne plus la lire */
    pthread_mutex_unlock(&s_stk_mx);
}
/* La pile ne fait que s'approfondir : on repart du point le plus bas déjà trouvé (mark) et
 * on descend jusqu'à 16 Ko de motif intact. Relire chaque fois toute la partie inutilisée
 * (32 Mo pour le thread du jeu, 48 Mo en tout) bloquait le thread du jeu environ 0,5 s
 * toutes les 300 images. */
#define STK_GAP_WORDS (4096u)
void host_os_stack_report(void) {
    pthread_mutex_lock(&s_stk_mx);
    for (int i = 0; i < STK_MAX; i++) {
        StackWatch *w = &s_stk[i];
        if (!w->lo) continue;
        const uint32_t *end = (const uint32_t *)(w->top - (4u << 10));
        const uint32_t *p = w->mark ? w->mark : end, *q = p;
        uint32_t run = 0;
        while (q > w->lo && run < STK_GAP_WORDS) {
            q--;
            if (*(volatile const uint32_t *)q != STK_PAT) { p = q; run = 0; } else run++;
        }
        w->mark = p;
        uint32_t used = (uint32_t)(w->top - (const uint8_t *)p);
        if (used < w->reported + (32u << 10)) continue;
        w->reported = used;
        host_log("  pile du thread hôte %d : %u Ko utilisés sur %u Ko%s", w->id, used >> 10, w->size >> 10,
                 p == w->lo ? " *** PLEINE : agrandir la pile" : "");
    }
    pthread_mutex_unlock(&s_stk_mx);
}

static void (*s_big_fn)(void);
static uint32_t s_big_size;
void host_profile_start(void *game_cpu);   /* host_profile_vita.c */
void host_profile_stop(void);
static void big_body(void *arg) {
    (void)arg;
    pmw2_cpu_register_current("game_main", PMW2_ROLE_MAIN, PMW2_CORE_USER0);
    int slot = stack_watch_begin(s_big_size);
    host_profile_start(recomp_cpu_base);   /* version de profil seulement (sinon : rien) */
    s_big_fn();
    host_profile_stop();
    stack_watch_end(slot);
}
static void *big_thread(void *arg) { host_cpu_thread_run(big_body, arg); return NULL; }
void host_os_run_big_thread(void (*fn)(void), uint32_t stack_bytes) {
    s_big_fn = fn;
    pthread_t th;
    int r = -1;
    for (uint32_t size = stack_bytes; size >= (4u << 20) && r != 0; size /= 2) {
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, size);
        s_big_size = size;
        r = pthread_create(&th, &a, big_thread, NULL);
        pthread_attr_destroy(&a);
        if (r == 0) host_log("Thread du jeu : pile hôte de %u Mo", (unsigned)(size >> 20));
    }
    if (r != 0) { host_log("*** impossible de créer le thread du jeu (%d)", r); host_os_exit(3); }
    pthread_join(th, NULL);
}

typedef struct { void (*fn)(void *); void *arg; uint32_t stack; } ThreadStart;
static void thread_body(void *p) {
    ThreadStart t = *(ThreadStart *)p;
    free(p);
    pmw2_cpu_uninherit_worker();
    int slot = stack_watch_begin(t.stack);
    t.fn(t.arg);
    stack_watch_end(slot);
}
static void *thread_tramp(void *p) { host_cpu_thread_run(thread_body, p); return NULL; }
int host_os_thread_create(void (*fn)(void *), void *arg, uint32_t stack_bytes) {
    ThreadStart *t = malloc(sizeof *t);
    t->fn = fn;
    t->arg = arg;
    t->stack = stack_bytes;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, stack_bytes);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_t th;
    int r = pthread_create(&th, &a, thread_tramp, t);
    pthread_attr_destroy(&a);
    if (r != 0) {
        free(t);
        SceKernelFreeMemorySizeInfo m = { .size = sizeof m };
        sceKernelGetFreeMemorySize(&m);
        host_log("*** pthread_create : erreur %d (pile de %u Ko ; mémoire libre : principale %u Ko, CDRAM %u Ko)",
                 r, stack_bytes >> 10, (unsigned)(m.size_user >> 10), (unsigned)(m.size_cdram >> 10));
        return 0;
    }
    return 1;
}
void host_os_thread_info(uint32_t tid, char *out, size_t size, uint64_t *cpu_us) {
    SceKernelThreadInfo i;
    memset(&i, 0, sizeof i);
    i.size = sizeof i;
    *cpu_us = 0;
    if (sceKernelGetThreadInfo((SceUID)tid, &i) < 0) { snprintf(out, size, "terminé"); return; }
    const char *st = i.status & 1 ? "en cours" : i.status & 2 ? "prêt mais sans cœur libre" : i.status & 4 ? "standby"
                   : i.status & 8 ? "en attente" : i.status & 16 ? "dormant" : i.status & 32 ? "tué" : "mort";
    snprintf(out, size, "%s, priorité %d, cœurs 0x%X, dernier cœur %d", st, (int)i.currentPriority,
             (unsigned)i.currentCpuAffinityMask, (int)i.lastExecutedCpuId);
    *cpu_us = (uint64_t)i.runClocks;
}

int host_os_has_focus(void) { return 1; }
int host_os_key_down(uint32_t dik) { (void)dik; return 0; }

const char *host_os_exe_file(void) {
    SceIoStat st;
    if (sceIoGetstat(DATA_DIR "/" GAME_IMAGE, &st) >= 0)
        return DATA_DIR "/" GAME_IMAGE;
    return "app0:" GAME_IMAGE;
}
const char *host_os_game_dir(void) { return DATA_DIR; }
const char *host_os_save_dir(void) {
    sceIoMkdir(DATA_DIR "/save", 0777);
    return DATA_DIR "/save";
}

/* ---- Affichage : vitaGL ---- */
#include <vitaGL.h>

int host_os_gfx_init(int *screen_w, int *screen_h) {
    /* vitaGL compile ses shaders (pipeline fixe compris) sur la console : il lui faut le
     * module libshacccg.suprx de Sony, que l'on extrait de sa propre Vita (ShaRKBR33D).
     * vitaGL ne le cherche qu'à ces deux endroits. */
    static const char *shacccg[] = { "ur0:data/libshacccg.suprx", "ur0:data/external/libshacccg.suprx" };
    int found = 0;
    for (unsigned i = 0; i < sizeof shacccg / sizeof shacccg[0]; i++) {
        SceIoStat st;
        if (sceIoGetstat(shacccg[i], &st) >= 0) {
            host_log("vitaGL : compilateur de shaders trouvé (%s)", shacccg[i]);
            found = 1;
            break;
        }
    }
    if (!found) {
        host_log("*** vitaGL : libshacccg.suprx introuvable : rien ne pourra s'afficher. "
                 "L'extraire avec ShaRKBR33D (ur0:data/libshacccg.suprx).");
        return -1;
    }
    SceKernelFreeMemorySizeInfo m = { .size = sizeof m };
    sceKernelGetFreeMemorySize(&m);
    host_log("Mémoire libre avant vitaGL : principale %u Ko, CDRAM %u Ko, phycont %u Ko",
             (unsigned)(m.size_user >> 10), (unsigned)(m.size_cdram >> 10), (unsigned)(m.size_phycont >> 10));
    /* vitaGL prend la mémoire principale restante moins une réserve : celle-ci doit
     * contenir les piles des threads du jeu créés ensuite (5 threads + les minuteurs,
     * HOST_THREAD_STACK chacun) et les besoins du système. La mémoire du jeu (160 Mo),
     * le tas de newlib et la pile du thread principal sont déjà pris.
     * Attention : vglInitExtended ne renvoie pas un succès. GL_TRUE veut dire que
     * l'écran demandé était trop grand et que vitaGL a pris une résolution plus petite. */
    if (vglInitExtended(0, 960, 544, 32 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE))
        host_log("vitaGL : 960x544 refusé, résolution réduite");
    host_log("vitaGL : prêt (mémoire libre : vidéo %u Ko, principale %u Ko)",
             (unsigned)(vglMemFree(VGL_MEM_VRAM) / 1024), (unsigned)(vglMemFree(VGL_MEM_RAM) / 1024));
    *screen_w = 960;
    *screen_h = 544;
    return 0;
}

void host_os_gfx_swap(void) { vglSwapBuffers(GL_FALSE); }
void host_os_gfx_idle(void) {}

/* ---- Fichiers ---- */
intptr_t host_os_open(const char *path, int flags) {
    int f = 0;
    if ((flags & HOST_OPEN_READ) && (flags & HOST_OPEN_WRITE)) f = SCE_O_RDWR;
    else if (flags & HOST_OPEN_WRITE) f = SCE_O_WRONLY;
    else f = SCE_O_RDONLY;
    if (flags & HOST_OPEN_CREATE) f |= SCE_O_CREAT;
    if (flags & HOST_OPEN_TRUNC) f |= SCE_O_TRUNC;
    SceUID fd = sceIoOpen(path, f, 0777);
    return fd < 0 ? -1 : (intptr_t)fd;
}
int32_t host_os_read(intptr_t f, void *buf, uint32_t n) { return sceIoRead((SceUID)f, buf, n); }
int32_t host_os_write(intptr_t f, const void *buf, uint32_t n) { return sceIoWrite((SceUID)f, buf, n); }
int64_t host_os_seek(intptr_t f, int64_t off, int whence) {
    int w = whence == SEEK_SET ? SCE_SEEK_SET : whence == SEEK_CUR ? SCE_SEEK_CUR : SCE_SEEK_END;
    return sceIoLseek((SceUID)f, off, w);
}
void host_os_close(intptr_t f) { sceIoClose((SceUID)f); }

int host_os_stat(const char *path, int *is_dir, int64_t *size) {
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return -1;
    if (is_dir) *is_dir = SCE_S_ISDIR(st.st_mode);
    if (size) *size = st.st_size;
    return 0;
}
int host_os_mkdir(const char *path) { return sceIoMkdir(path, 0777) < 0 ? -1 : 0; }
int host_os_remove(const char *path, int is_dir) { return (is_dir ? sceIoRmdir(path) : sceIoRemove(path)) < 0 ? -1 : 0; }

void *host_os_dir_open(const char *path) {
    SceUID d = sceIoDopen(path);
    return d < 0 ? NULL : (void *)(intptr_t)(d + 1);     /* + 1 : jamais NULL */
}
int host_os_dir_next(void *dv, char *name, size_t size, int *is_dir, int64_t *bytes) {
    SceIoDirent e;
    for (;;) {
        memset(&e, 0, sizeof e);
        if (sceIoDread((SceUID)((intptr_t)dv - 1), &e) <= 0) return 0;
        if (strcmp(e.d_name, ".") == 0 || strcmp(e.d_name, "..") == 0) continue;
        snprintf(name, size, "%s", e.d_name);
        if (is_dir) *is_dir = SCE_S_ISDIR(e.d_stat.st_mode);
        if (bytes) *bytes = e.d_stat.st_size;
        return 1;
    }
}
void host_os_dir_close(void *dv) { sceIoDclose((SceUID)((intptr_t)dv - 1)); }
