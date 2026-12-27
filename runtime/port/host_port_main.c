/* Démarrage commun de la couche portable (Vita et pes5_port.exe sur PC) : mémoire du
 * jeu, chargement de PES5.exe, imports, thread x86 virtuel, point d'entrée traduit.
 *
 * Le jeu entre dans WinMain, sauf si le fichier de travail « arret_winmain » existe
 * (ux0:data/pes5/arret_winmain sur la Vita, à côté de pes5_port.exe sur PC) : arrêt juste
 * avant, avec l'état des registres, pour le débogage du démarrage (étape 1 du portage).
 * Jusqu'au 30 novembre 2026, c'était l'inverse (arrêt sauf fichier « continuer » ou
 * variable PES5_RUN_WINMAIN) : une installation neuve s'arrêtait au démarrage. */
#include "host_port.h"
#include "host_pad.h"

void xbe_entry_point(void);
#ifdef GAME_WINMAIN
void GAME_WINMAIN(void);
#endif
#ifdef GAME_PMW2
void host_patch_imports_install(void);
#endif
void host_port_system_init(void);
void host_port_settings_prepare(void);
void host_dispatch_build(void);
void host_port_profile_start(void);

#if defined(__vita__)
#define PLATFORM "PS Vita"
#else
#define PLATFORM "PC (couche portable, plan mémoire de la Vita)"
#endif

static void load_image(void) {
    const char *path = host_os_exe_file();
    intptr_t f = host_os_open(path, HOST_OPEN_READ);
    if (f < 0) host_fatal("impossible d'ouvrir %s (y copier la copie de référence de PES5.exe)", path);
    int64_t size = host_os_seek(f, 0, SEEK_END);
    host_os_seek(f, 0, SEEK_SET);
    unsigned char *raw = malloc((size_t)size);
    if (!raw || host_os_read(f, raw, (uint32_t)size) != (int32_t)size) host_fatal("lecture de %s impossible", path);
    host_os_close(f);

#define RD16(o) ((uint32_t)raw[o] | (uint32_t)raw[(o) + 1] << 8)
#define RD32(o) (RD16(o) | RD16((o) + 2) << 16)
    uint32_t nt = RD32(0x3C);
    if (RD16(0) != 0x5A4D || RD32(nt) != 0x00004550u || RD16(nt + 4) != 0x14C)
        host_fatal("%s n'est pas un exe Windows x86 32 bits", path);
    uint32_t opt = nt + 24;
    if (RD32(opt + 28) != GUEST_IMAGE_BASE) host_fatal("ImageBase inattendue : 0x%08X", RD32(opt + 28));
    if (GUEST_IMAGE_BASE + RD32(opt + 56) > GUEST_HEAP_LO)
        host_fatal("l'image (%u octets) déborde sur le tas du jeu : revoir le plan mémoire de host.h", RD32(opt + 56));

    memcpy(G2H(GUEST_IMAGE_BASE), raw, RD32(opt + 60));
#ifndef GAME_PMW2
    int code_seen = 0;
#endif
    uint32_t nsec = RD16(nt + 6), sec = opt + RD16(nt + 20);
    for (uint32_t i = 0; i < nsec; i++, sec += 40) {
        uint32_t vsize = RD32(sec + 8), va = GUEST_IMAGE_BASE + RD32(sec + 12);
        uint32_t n = RD32(sec + 16), from = RD32(sec + 20);
        if (vsize && n > vsize) n = vsize;
        memcpy(G2H(va), raw + from, n);
#ifdef GAME_PMW2
        if (memcmp(raw + sec, ".text", 6) == 0) { g_xbox_code_lo = va; g_xbox_code_hi = va + vsize; }
#else
        if (RD32(sec + 36) & 0x20000000u) {                  /* executable: a game can have several code sections */
            if (!code_seen || va < g_xbox_code_lo) g_xbox_code_lo = va;
            if (!code_seen || va + vsize > g_xbox_code_hi) g_xbox_code_hi = va + vsize;
            code_seen = 1;
        }
#endif
        host_log("  section %-8.8s 0x%08X  %8u octets", (const char *)raw + sec, va, vsize);
    }
    host_log("Image chargée : %s (point d'entrée 0x%08X)", path, GUEST_IMAGE_BASE + RD32(opt + 16));
#undef RD16
#undef RD32
    free(raw);
}

static void setup_thread(void) {
    memset(G2H(GUEST_TEB), 0, 0x1000);
    MEM32(GUEST_TEB + 0x00) = 0xFFFFFFFFu;        /* chaîne SEH vide */
    MEM32(GUEST_TEB + 0x04) = GUEST_STACK_HI;
    MEM32(GUEST_TEB + 0x08) = GUEST_STACK_LO;
    MEM32(GUEST_TEB + 0x18) = GUEST_TEB;
    MEM32(GUEST_TEB + 0x20) = 0x1000u;
    MEM32(GUEST_TEB + 0x24) = host_os_thread_id();
    MEM32(GUEST_TEB + 0x30) = GUEST_PEB;
    memset(G2H(GUEST_PEB), 0, 0x1000);
    MEM32(GUEST_PEB + 0x08) = GUEST_IMAGE_BASE;
    g_fs_base = GUEST_TEB;
    g_esp = GUEST_STACK_HI - 64u;
    MEM32(g_esp) = 0;
}

#ifdef GAME_WINMAIN
void host_winmain_hook(void) {
    uint32_t hinst = ARG(0), prev = ARG(1), cmd = ARG(2), show = ARG(3);
    host_log("\n=== ÉTAPE 1 ATTEINTE : WinMain(hInstance=0x%08X, hPrev=%u, lpCmdLine=\"%s\", nShowCmd=%u) ===",
             hinst, prev, cmd ? (const char *)G2H(cmd) : "", show);
    host_log("Temps écoulé depuis le lancement : %u ms", host_os_ticks_ms());
    host_dump_state();
    char path[512];
    host_os_data_path("arret_winmain", path, sizeof path);
    if (host_os_stat(path, NULL, NULL) == 0) {
        host_log("(%s présent : arrêt avant d'entrer dans WinMain)", path);
        host_os_exit(0);
    }
    host_log("Entrée dans le vrai WinMain traduit...");
    GAME_WINMAIN();
}
#endif

static void game_main(void) {
    load_image();
    host_dispatch_build();
    host_heap_init();
    host_port_kernel32_init();
    host_port_files_init();
    host_port_system_init();
    host_imports_install(GUEST_IMAGE_BASE);
#ifdef GAME_PMW2
    host_patch_imports_install();
#endif
    host_port_user32_init();
    host_pad_init();
    setup_thread();
    host_port_thread_register(0);
    host_port_watchdog_start();
#ifdef GAME_PMW2
    {   /* settings.cfg (written by the PC game's setup tool): without it the game skips its [display] section.
         * Created with the graphics detail at its lowest (setup: "Dettaglio grafico" = low) for the Vita's CPU;
         * an existing file (copied from the PC, or edited) is kept as it is. */
        char path[600];
        snprintf(path, sizeof path, "%s/settings.cfg", host_os_game_dir());
        int dir; int64_t sz;
        if (host_os_stat(path, &dir, &sz) != 0) {
            intptr_t f = host_os_open(path, HOST_OPEN_WRITE | HOST_OPEN_CREATE | HOST_OPEN_TRUNC);
            if (f >= 0) { static const char cfg[] = "[display]\r\ndetail=0\r\n"; host_os_write(f, cfg, sizeof cfg - 1); host_os_close(f); }
            host_log("settings.cfg created: [display] detail=0 (lowest graphics detail)");
        }
    }
    host_log("patch.dll init (memory pool)...");
    host_call_guest(PMW2_PATCH_INIT, 0, NULL);
#endif
    host_log("Lancement du point d'entrée traduit...\n");
    xbe_entry_point();
    host_log("Le point d'entrée est revenu (eax=0x%08X)", g_eax);
}

/* Les registres x86 émulés sont des variables propres à chaque thread : on vérifie au
 * démarrage qu'un autre thread a bien sa propre copie (sinon les threads du jeu se
 * marcheraient dessus). */
static __thread int s_tls_probe;
static volatile int s_tls_seen = -1;
static void tls_probe_thread(void *arg) { (void)arg; s_tls_probe = 2; s_tls_seen = s_tls_probe; }
static void check_tls(void) {
    s_tls_probe = 1;
    if (!host_os_thread_create(tls_probe_thread, NULL, 64u << 10)) { host_log("Test TLS : thread impossible"); return; }
    for (int i = 0; i < 1000 && s_tls_seen < 0; i++) host_os_sleep_ms(1);
    int ok = s_tls_probe == 1 && s_tls_seen == 2;
    host_log("Variables propres à chaque thread : %s", ok ? "séparées (ok)" : "*** PARTAGÉES : les threads du jeu se gêneront");
}

/* Coût d'un accès à une variable propre au thread (les registres x86 émulés) comparé à
 * une variable ordinaire : une fonction non intégrée par accès, pour que le compilateur
 * ne sorte pas le calcul d'adresse de la boucle. */
static __thread volatile uint32_t s_bench_tls;
static volatile uint32_t s_bench_glob;
__attribute__((noinline)) static void bench_tls_inc(void) { s_bench_tls++; }
__attribute__((noinline)) static void bench_glob_inc(void) { s_bench_glob++; }
__attribute__((noinline)) static void bench_reg_inc(void) { g_ecx++; }
static void bench_tls(void) {
    const int n = 1000000;
    double f = (double)host_os_perf_frequency();
    uint64_t t0 = host_os_perf_counter();
    for (int i = 0; i < n; i++) bench_tls_inc();
    uint64_t t1 = host_os_perf_counter();
    for (int i = 0; i < n; i++) bench_glob_inc();
    uint64_t t2 = host_os_perf_counter();
    for (int i = 0; i < n; i++) bench_reg_inc();
    uint64_t t3 = host_os_perf_counter();
    host_log("Accès : registre x86 émulé %.1f ns, variable propre au thread %.1f ns, variable ordinaire %.1f ns",
             (double)(t3 - t2) * 1e9 / f / n, (double)(t1 - t0) * 1e9 / f / n, (double)(t2 - t1) * 1e9 / f / n);
    /* Coût d'une lecture de l'horloge (QueryPerformanceCounter du jeu, mesures du journal). */
    const int nc = 100000;
    volatile uint64_t sink = 0;
    uint64_t c0 = host_os_perf_counter();
    for (int i = 0; i < nc; i++) sink += host_os_perf_counter();
    uint64_t c1 = host_os_perf_counter();
    host_log("Horloge : %.0f ns par lecture", (double)(c1 - c0) * 1e9 / f / nc);
}

int host_port_main(void) {
    host_log("%s, couche portable sur %s : runtime du %s %s", GAME_TITLE, PLATFORM, __DATE__, __TIME__);
    check_tls();
    bench_tls();
    void *mem = host_os_alloc_guest(GUEST_SPAN);
    if (!mem) host_fatal("impossible d'allouer %u Mo pour la mémoire du jeu", GUEST_SPAN >> 20);
    g_xbox_mem_offset = (ptrdiff_t)(uintptr_t)mem;
    host_log("Mémoire du jeu : %u Mo à l'adresse %p", GUEST_SPAN >> 20, mem);
    host_os_run_big_thread(game_main, 32u << 20);
    host_os_exit(0);
}
