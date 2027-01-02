/* Runtime hôte (commun PC / Vita) : état du processeur x86, dispatch des appels
 * indirects, cpuid, et arrêts « bruyants » sur tout ce qui ne devrait pas arriver.
 * Les services du système passent par host_os.h. */
/* RecompMmx n'est défini que pour le code généré : on active cette partie de
 * recomp_types.h, puis on retire ses alias de registres (eax -> g_eax, ...). */
#define RECOMP_GENERATED_CODE 1
#include "host.h"
#undef eax
#undef ecx
#undef edx
#undef esp
#undef ebx
#undef esi
#undef edi

#include "host_os.h"
#include <setjmp.h>
#include <stdarg.h>

/* ---- Registres et état du processeur (attendus par le code traduit) ----
 * Sur la Vita, ils vivent dans un bloc par thread pointé par r10 (gen_recomp_cpu.py). */
#ifdef HOST_CPU_IN_REG
#include <malloc.h>
void host_cpu_enter(void) {
    char *cpu = memalign(64, RECOMP_CPU_SIZE);
    if (!cpu) abort();
    memset(cpu, 0, RECOMP_CPU_SIZE);
    recomp_cpu_base = cpu;
    recomp_mem_base = (char *)g_xbox_mem_offset;
    g_fp_control_word = 0x027F;
    g_mxcsr = 0x1F80;
    g_fp_cc = 0x4000;
}
/* r9 et r10 sont préservés pour l'appelant (pthread attend qu'ils le soient). */
void host_cpu_thread_run(void (*fn)(void *), void *arg) {
    char *saved_cpu = recomp_cpu_base, *saved_mem = recomp_mem_base;
    host_cpu_enter();
    char *mine = recomp_cpu_base;
    fn(arg);
    free(mine);
    recomp_cpu_base = saved_cpu;
    recomp_mem_base = saved_mem;
}
#else
RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi;
RECOMP_TLS uint32_t g_seh_ebp, g_ebp;
RECOMP_TLS int g_df;
RECOMP_TLS uint32_t g_eflags;
RECOMP_TLS double g_fp_stack[8];
RECOMP_TLS int g_fp_top;
RECOMP_TLS uint16_t g_fp_control_word = 0x027F;
RECOMP_TLS uint32_t g_mxcsr = 0x1F80;
RECOMP_TLS int g_fp_cmp;
RECOMP_TLS uint16_t g_fp_cc = 0x4000;
RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3, g_xmm4, g_xmm5, g_xmm6, g_xmm7;
RECOMP_TLS RecompMmx g_mm0, g_mm1, g_mm2, g_mm3, g_mm4, g_mm5, g_mm6, g_mm7;
RECOMP_TLS uint32_t g_fs_base;
#endif

volatile uint32_t g_icall_trace[ICALL_TRACE_SIZE];
volatile uint32_t g_icall_trace_idx;
volatile uint64_t g_icall_count;
/* Tours de la boucle du jeu PES5 (un pas du match, affiché ou non) : compteur ajouté au C
 * traduit par tools/pe2xrecomp/patch_c.py ; 60 par seconde = vitesse normale. */
volatile uint32_t g_pes5_tours;

ptrdiff_t g_xbox_mem_offset;
uint32_t g_xbox_code_lo, g_xbox_code_hi;

/* ---- Journal ---- */
/* Un verrou (récursif) par ligne : sur la Vita, le FILE de newlib ne protège pas les
 * écritures concurrentes et les lignes des threads du jeu s'entremêlaient. Le premier
 * appel vient du thread de démarrage, avant tout autre thread. */
static HostLock *s_log_lock;
static void log_lock(void) {
    if (!s_log_lock) s_log_lock = host_lock_create();
    host_lock_enter(s_log_lock);
}

/* Une même ligne n'est écrite que trois fois. Le jeu répète certains appels des centaines
 * de fois pendant les chargements (LoadLibrary de d3d8.dll à chaque texture…), et chaque
 * ligne écrite sur la carte mémoire de la Vita coûte plusieurs millisecondes. */
#define LOG_SEEN 1024u
#define LOG_REPEAT_MAX 3
static uint32_t s_log_hash[LOG_SEEN];
static uint8_t s_log_count[LOG_SEEN];
static char s_log_line[8192];

void host_log(const char *fmt, ...) {
    log_lock();
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_log_line, sizeof s_log_line, fmt, ap);
    va_end(ap);
    uint32_t h = 2166136261u;
    for (const char *c = s_log_line; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    if (!h) h = 1;
    const char *tail = "";
    for (uint32_t k = 0; k < 16; k++) {
        uint32_t i = (h + k) & (LOG_SEEN - 1);
        if (!s_log_hash[i]) { s_log_hash[i] = h; s_log_count[i] = 1; break; }
        if (s_log_hash[i] != h) continue;
        if (s_log_count[i] >= LOG_REPEAT_MAX) { host_lock_leave(s_log_lock); return; }
        if (++s_log_count[i] == LOG_REPEAT_MAX) tail = "  (ligne répétée : les suivantes sont omises)";
        break;
    }
    size_t n = strlen(s_log_line);
    if (n > sizeof s_log_line - 64) n = sizeof s_log_line - 64;     /* place pour tail et '\n' */
    n += (size_t)snprintf(s_log_line + n, sizeof s_log_line - n, "%s\n", tail);
    host_os_log_write(s_log_line, n);
    host_lock_leave(s_log_lock);
}

const char *host_import_name_for(uint32_t va);
void host_dump_state(void) {
    log_lock();
    static char buf[256 + ICALL_TRACE_SIZE * 80];
    size_t n = (size_t)snprintf(buf, sizeof buf,
            "  eax=%08X ebx=%08X ecx=%08X edx=%08X esi=%08X edi=%08X esp=%08X ebp=%08X\n"
            "  derniers appels indirects :",
            g_eax, g_ebx, g_ecx, g_edx, g_esi, g_edi, g_esp, g_ebp);
    for (uint32_t i = 0; i < ICALL_TRACE_SIZE && n < sizeof buf; i++) {
        uint32_t k = (g_icall_trace_idx - ICALL_TRACE_SIZE + i) & (ICALL_TRACE_SIZE - 1);
        if (g_icall_trace_idx >= ICALL_TRACE_SIZE - i)
        { const char *nm = host_import_name_for(g_icall_trace[k]);
            n += (size_t)snprintf(buf + n, sizeof buf - n, nm ? " %08X(%s)" : " %08X", g_icall_trace[k], nm); }
    }
    if (n < sizeof buf)
        n += (size_t)snprintf(buf + n, sizeof buf - n, "\n  appels indirects au total : %llu\n",
                              (unsigned long long)g_icall_count);
    host_os_log_write(buf, n < sizeof buf ? n : sizeof buf - 1);
    host_lock_leave(s_log_lock);
}

void host_fatal(const char *fmt, ...) {
    log_lock();                     /* gardé jusqu'à la fin du programme */
    va_list ap;
    va_start(ap, fmt);
    size_t n = (size_t)snprintf(s_log_line, sizeof s_log_line, "\n*** ARRÊT : ");
    n += (size_t)vsnprintf(s_log_line + n, sizeof s_log_line - n - 1, fmt, ap);
    va_end(ap);
    if (n > sizeof s_log_line - 2) n = sizeof s_log_line - 2;
    s_log_line[n++] = '\n';
    host_os_log_write(s_log_line, n);
    host_dump_state();
    host_os_exit(3);
}

/* ---- Dispatch : adresse x86 -> fonction traduite ---- */
/* Table de hachage construite au démarrage, puis seulement lue (donc sûre entre threads).
 * La recherche dichotomique coûtait une quinzaine de lectures par appel indirect. */
#define DISPATCH_HASH_SIZE 65536u
typedef struct { uint32_t va; recomp_func_t fn; } DispatchSlot;
DispatchSlot g_icall_tab[DISPATCH_HASH_SIZE];            /* probed inline by the translated code (RECOMP_LEAN_ICALL) */
#define s_dhash g_icall_tab
static int s_dhash_ready;
#define DISPATCH_SLOT(va) (((va) * 2654435761u) >> 16)

void host_dispatch_build(void) {
    for (uint32_t i = 0; i < host_dispatch_count; i++) {
        uint32_t va = host_dispatch_table[i].va, k = DISPATCH_SLOT(va);
        while (s_dhash[k].fn) k = (k + 1) & (DISPATCH_HASH_SIZE - 1);
        s_dhash[k].va = va;
        s_dhash[k].fn = host_dispatch_table[i].fn;
    }
    s_dhash_ready = 1;
}

recomp_func_t recomp_lookup(uint32_t va) {
    if (va >= 0xFE000000u) return NULL;                 /* fonctions de la couche hôte */
    if (s_dhash_ready) {
        for (uint32_t k = DISPATCH_SLOT(va); s_dhash[k].fn; k = (k + 1) & (DISPATCH_HASH_SIZE - 1))
            if (s_dhash[k].va == va) return s_dhash[k].fn;
        return NULL;
    }
    uint32_t lo = 0, hi = host_dispatch_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        uint32_t v = host_dispatch_table[mid].va;
        if (v == va) return host_dispatch_table[mid].fn;
        if (v < va) lo = mid + 1; else hi = mid;
    }
    return NULL;
}

/* Not in its first slot: a collision, one of our own functions (added to the table on its first call: the function
 * is written before its address, so another thread never sees half an entry), or an error. */
int host_imports_traced(void);
recomp_func_t recomp_icall_slow(uint32_t va) {
    if (!RECOMP_ICALL_IS_CODE(va)) { recomp_icall_not_code_log(va); return NULL; }
    recomp_func_t f = recomp_lookup_manual(va);
    if (!f) f = recomp_lookup(va);
    if (f) return f;
    for (uint32_t k = DISPATCH_SLOT(va); s_dhash[k].fn; k = (k + 1) & (DISPATCH_HASH_SIZE - 1))
        if (__atomic_load_n(&s_dhash[k].va, __ATOMIC_ACQUIRE) == va) return s_dhash[k].fn;
    f = recomp_lookup_kernel(va);
    if (!f) { recomp_icall_fail_log(va); return NULL; }
    if (s_dhash_ready && !host_imports_traced()) {
        static int busy;
        if (!__atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE)) {
            uint32_t k = DISPATCH_SLOT(va);
            while (s_dhash[k].fn) k = (k + 1) & (DISPATCH_HASH_SIZE - 1);
            __atomic_store_n(&s_dhash[k].fn, f, __ATOMIC_RELEASE);
            __atomic_store_n(&s_dhash[k].va, va, __ATOMIC_RELEASE);
            __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
        }
    }
    return f;
}

recomp_func_t recomp_lookup_manual(uint32_t va) {
    if (va == PES5_WINMAIN_VA) return host_winmain_hook;
    return NULL;
}

/* Adresse de code atteinte sans fonction traduite : on la note dans
 * <dossier de l'exe>\seeds_observed.txt pour la déclarer comme point d'entrée au
 * prochain passage de la chaîne (tools/pe2xrecomp/rebuild_all.sh). */
void host_record_missing_code(uint32_t va) {
    char path[512];
    host_os_data_path("seeds_observed.txt", path, sizeof path);
    FILE *f = fopen(path, "a");
    if (f) { fprintf(f, "0x%08X\n", va); fclose(f); }
    host_log("  (adresse 0x%08X notée dans seeds_observed.txt pour la prochaine traduction)", va);
}

uint32_t g_icall_fail_site;
void recomp_icall_fail_log(uint32_t va) {
    host_record_missing_code(va);
    host_fatal("appel indirect vers 0x%08X depuis 0x%08X : aucune fonction traduite à cette adresse", va, g_icall_fail_site);
}

void recomp_icall_not_code_log(uint32_t va) {
    host_fatal("appel indirect vers 0x%08X : ce n'est pas une adresse de code", va);
}

void host_missing_function(uint32_t va) {
    host_record_missing_code(va);
    host_fatal("saut vers 0x%08X : pas un début de fonction connu (bouchon généré)", va);
}

void recomp_unimpl(const char *text, uint32_t va) {
    host_fatal("instruction non traduite atteinte à 0x%08X : %s", va, text);
}

uint32_t xbox_PortIn(uint32_t port, int width) {
    host_fatal("instruction IN (port 0x%X, %d octets) : impossible dans un programme Windows", port, width);
}

void xbox_PortOut(uint32_t port, uint32_t value, int width) {
    (void)value;
    host_fatal("instruction OUT (port 0x%X, %d octets) : impossible dans un programme Windows", port, width);
}

/* ---- cpuid : on annonce un Pentium III (MMX + SSE, sans SSE2 ni 3DNow!) ----
 * Ainsi le jeu, D3DX et le décodeur ADX choisissent des versions de code que le
 * traducteur sait gérer (voir docs/adaptation-xboxrecomp.md). */
void xbox_Cpuid(uint32_t leaf, uint32_t subleaf, uint32_t out[4]) {
    (void)subleaf;
    memset(out, 0, 4 * sizeof(uint32_t));
    switch (leaf) {
    case 0:
        out[0] = 1;                                    /* feuille maximale */
        memcpy(&out[1], "Genu", 4);                    /* ebx */
        memcpy(&out[3], "ineI", 4);                    /* edx */
        memcpy(&out[2], "ntel", 4);                    /* ecx */
        break;
    case 1:
        out[0] = 0x00000683;                           /* famille 6, modèle 8 : Pentium III */
        out[3] = (1u << 0) | (1u << 4) | (1u << 8) | (1u << 15) /* FPU, TSC, CX8, CMOV */
               | (1u << 23) | (1u << 24) | (1u << 25);           /* MMX, FXSR, SSE */
        break;
    case 0x80000000u:
        out[0] = 0x80000000u;                          /* pas de feuilles étendues : pas de 3DNow! */
        break;
    default:
        break;
    }
}

/* ---- Rappels de l'hôte vers le jeu ----
 * Windows appelle la procédure de fenêtre du jeu pendant un appel à une fonction
 * Windows (DispatchMessageA, CreateWindowExA…) : le thread x86 virtuel est alors en
 * plein milieu d'un appel. On empile les arguments sous la pile courante du jeu,
 * on exécute la fonction traduite, puis on restaure l'état d'avant. */
#define CALLBACK_RET_SENTINEL 0xFFFFFFF0u

static uint32_t call_guest(uint32_t fn_va, int nargs, const uint32_t *args, int callee_pops);
uint32_t host_call_guest(uint32_t fn_va, int nargs, const uint32_t *args) { return call_guest(fn_va, nargs, args, 1); }
uint32_t host_call_guest_cdecl(uint32_t fn_va, int nargs, const uint32_t *args) { return call_guest(fn_va, nargs, args, 0); }
static uint32_t call_guest(uint32_t fn_va, int nargs, const uint32_t *args, int callee_pops) {
    recomp_func_t f = recomp_lookup(fn_va);
    if (!f && fn_va >= 0xFE000000u) f = recomp_lookup_kernel(fn_va);   /* one of our own Direct3D methods */
    if (!f) {
        host_record_missing_code(fn_va);
        host_fatal("rappel vers 0x%08X : aucune fonction traduite à cette adresse", fn_va);
    }

    uint32_t s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi, s_edi = g_edi;
    uint32_t s_esp = g_esp, s_ebp = g_ebp, s_seh = g_seh_ebp, s_efl = g_eflags;
    int s_df = g_df, s_top = g_fp_top;

    uint32_t sp = (g_esp - 64u) & ~3u;
    for (int i = nargs - 1; i >= 0; i--) { sp -= 4u; MEM32(sp) = args[i]; }
    sp -= 4u;
    MEM32(sp) = CALLBACK_RET_SENTINEL;
    g_esp = sp;
    g_df = 0;

    f();
    uint32_t result = g_eax;
    uint32_t want = sp + 4u + (callee_pops ? 4u * (uint32_t)nargs : 0u);
    if (g_esp != want)
        host_log("  (rappel 0x%08X : pile du jeu décalée de %d octets au retour)", fn_va, (int)(g_esp - want));

    g_eax = s_eax; g_ebx = s_ebx; g_ecx = s_ecx; g_edx = s_edx; g_esi = s_esi; g_edi = s_edi;
    g_esp = s_esp; g_ebp = s_ebp; g_seh_ebp = s_seh; g_eflags = s_efl; g_df = s_df; g_fp_top = s_top;
    return result;
}

/* ---- setjmp / longjmp du runtime C du jeu ---- */
#define MAX_JMP_SLOTS 64
static struct { uint32_t va; jmp_buf buf; } s_jmp[MAX_JMP_SLOTS];
static int s_jmp_count;

jmp_buf *recomp_setjmp_slot(uint32_t buf_va) {
    for (int i = 0; i < s_jmp_count; i++)
        if (s_jmp[i].va == buf_va) return &s_jmp[i].buf;
    if (s_jmp_count == MAX_JMP_SLOTS) host_fatal("trop de tampons setjmp");
    s_jmp[s_jmp_count].va = buf_va;
    return &s_jmp[s_jmp_count++].buf;
}

int recomp_guest_longjmp(uint32_t buf_va, uint32_t value) {
    for (int i = 0; i < s_jmp_count; i++)
        if (s_jmp[i].va == buf_va) longjmp(s_jmp[i].buf, value ? (int)value : 1);
    return 0; /* inconnu : le code traduit utilise le longjmp du jeu */
}
