"""
Test différentiel des passes de réécriture du C traduit (x87_regs.py, regs_locaux.py) :
chaque fonction feuille modifiée est compilée deux fois, avant et après la passe, puis
exécutée sur les mêmes registres, la même pile x87 et la même mémoire. Les résultats doivent
être identiques au bit près.

Usage (racine du projet, Git Bash), avec une copie du C prise juste avant la passe. Par
exemple, pour une nouvelle passe nouvelle_passe.py (essais : 20 par fonction par défaut) :
    cp -r work/pes5/c/split work/pes5/c/split_avant      # copie prise juste avant la passe
    python -I tools/pe2xrecomp/nouvelle_passe.py work/pes5/c/split
    python -I tools/pe2xrecomp/test_x87_regs.py work/pes5/c/split_avant work/pes5/c/split [essais]
La copie (environ 240 Mo) peut être supprimée ensuite : rebuild_all.sh refait tout le C.

- Fonctions testées : celles que la passe a modifiées et qui n'appellent rien (aucun appel,
  saut indirect ou boucle sur une ligne) : elles s'exécutent seules.
- Mémoire du jeu : 4 Go (et 64 Ko) réservés (programme 64 bits). Une page est créée au premier
  accès et remplie de façon déterministe (pointeurs vers une petite zone, flottants, petits
  entiers, valeurs quelconques) : n'importe quelle adresse calculée par le code est valide.
- Pile x87 : 2 valeurs au départ au plus (pile vide aux appels, sauf arguments des aides de
  la bibliothèque C ; davantage la ferait déborder dans les fonctions gourmandes).
- Sont comparés : registres, indicateurs et mot de contrôle x87, index et cases encore sur la
  pile, et toutes les pages mémoire touchées (deux NaN sont équivalents, voir plus bas).
- Une boucle trop longue (budget de sauts), une division par zéro ou trop de pages touchées
  arrêtent l'essai ; les deux versions doivent alors s'arrêter, et seul l'arrêt est comparé.
- Variables de diagnostic : X87_ONLY=<fonction>, X87_VERBOSE, X87_BUDGET=<sauts>,
  X87_DUMP (pages touchées dans pages_N.bin), X87_TRACE_EXC, X87_SELF (origine contre
  origine, pour contrôler le test lui-même), X87_NOINSTR, X87_NOAT.
Fichiers produits dans work/pes5/x87_test/ (jamais publiés).
"""
import os
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).parent))
from x87_regs import CALL, FUNC, is_pure  # noqa: E402

OUT = pathlib.Path('work/pes5/x87_test')
HEADER_DIR = 'tools/research/xboxrecomp/templates/runtime'
ZIG = [sys.executable, '-m', 'ziglang', 'cc']

RUNTIME = r'''
#define RECOMP_GENERATED_CODE
#include "recomp_types.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

ptrdiff_t g_xbox_mem_offset;
int g_force_return;
uint32_t g_xbox_code_lo, g_xbox_code_hi;
RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp, g_seh_ebp, g_fs_base;
RECOMP_TLS double g_fp_stack[8];
RECOMP_TLS int g_fp_top;
RECOMP_TLS int g_df;
RECOMP_TLS uint32_t g_eflags;
RECOMP_TLS uint16_t g_fp_control_word;
RECOMP_TLS int g_fp_cmp;
RECOMP_TLS uint16_t g_fp_cc;
RECOMP_TLS uint32_t g_mxcsr;
RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3, g_xmm4, g_xmm5, g_xmm6, g_xmm7;
RECOMP_TLS RecompMmx g_mm0, g_mm1, g_mm2, g_mm3, g_mm4, g_mm5, g_mm6, g_mm7;
volatile uint32_t g_icall_trace[ICALL_TRACE_SIZE];
volatile uint32_t g_icall_trace_idx;
volatile uint64_t g_icall_count;

static long g_budget;
/* Profondeur de la pile x87 dans la version d'origine (macros fp_push / fp_pop comptées). */
static int g_x87_depth, g_x87_peak, g_x87_low, g_x87_empty;
static int g_depth0;              /* valeurs sur la pile x87 au départ */
/* Case st(i) de la version d'origine ; note la lecture d'une case vide. */
static inline double *x87_at(int i) {
    if (i >= g_depth0 + g_x87_depth) g_x87_empty = 1;
    return &g_fp_stack[(g_fp_top + i) & 7];
}
/* Chaque essai tourne dans son propre thread : un essai arrêté termine son thread. */
#define X87T_GOTO(l) do { if (--g_budget < 0) ExitThread(3); goto l; } while (0)
'''

MAIN = r'''
typedef void (*fn_t)(void);
typedef struct { const char *name; fn_t a, b; int d0; } Test;
extern const Test g_tests[];
extern const int g_ntests;

#define NPAGES ((1u << 20) + 16u)   /* 4 Go + 64 Ko : un accès à 0xFFFFFFFF déborde de 3 octets */
static uint8_t *g_mem;
static uint8_t g_committed[NPAGES];
static uint32_t g_pages[1 << 16];
static uint32_t g_npages;
static uint32_t g_seed;

static uint32_t mix(uint32_t x) {
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return x;
}
/* Valeur déterministe d'un mot de la mémoire ou d'un registre. */
static uint32_t value(uint32_t key) {
    uint32_t r = mix(key ^ g_seed * 0x9E3779B9u);
    switch (r & 3u) {
    case 0: return 0x10000000u + ((r >> 4) & 0xFFFFCu);          /* pointeur vers la zone de données */
    case 1: { float f = (float)((int)((r >> 8) % 2001u) - 1000) / 7.0f; uint32_t u; memcpy(&u, &f, 4); return u; }
    case 2: return (r >> 8) & 15u;
    default: return mix(r);
    }
}

static void bail(void) { ExitThread(2); }

static LONG CALLBACK handler(EXCEPTION_POINTERS *e) {
    DWORD code = e->ExceptionRecord->ExceptionCode;
    static int trace = -1;
    if (trace < 0) trace = getenv("X87_TRACE_EXC") != NULL;
    if (trace) {
        printf("  exception 0x%lX à %p, adresse %p (mémoire du jeu %p)\n", code, e->ExceptionRecord->ExceptionAddress,
               (void *)e->ExceptionRecord->ExceptionInformation[1], (void *)g_mem);
        fflush(stdout);
    }
    if (code == EXCEPTION_ACCESS_VIOLATION) {
        uint8_t *a = (uint8_t *)e->ExceptionRecord->ExceptionInformation[1];
        if (a >= g_mem && a < g_mem + 4096ull * NPAGES) {
            uint32_t page = (uint32_t)((a - g_mem) >> 12);
            if (!g_committed[page] && g_npages >= (1u << 14)) {
                /* Trop de pages touchées (boucle sur des données aléatoires) : essai arrêté. */
                e->ContextRecord->Rsp = (e->ContextRecord->Rsp & ~15ull) - 8;
                e->ContextRecord->Rip = (DWORD64)(uintptr_t)bail;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            if (!g_committed[page]) {
                uint32_t *p = VirtualAlloc(g_mem + ((uint64_t)page << 12), 4096, MEM_COMMIT, PAGE_READWRITE);
                if (!p) { printf("VirtualAlloc impossible (page 0x%X)\n", page); return EXCEPTION_CONTINUE_SEARCH; }
                for (uint32_t i = 0; i < 1024; i++) p[i] = value((page << 10) + i);
                g_committed[page] = 1;
                g_pages[g_npages++] = page;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == EXCEPTION_INT_OVERFLOW) {
        e->ContextRecord->Rsp = (e->ContextRecord->Rsp & ~15ull) - 8;
        e->ContextRecord->Rip = (DWORD64)(uintptr_t)bail;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    printf("exception 0x%lX à %p (adresse %p)\n", code, e->ExceptionRecord->ExceptionAddress,
           (void *)e->ExceptionRecord->ExceptionInformation[1]);
    fflush(stdout);
    return EXCEPTION_CONTINUE_SEARCH;
}

typedef struct {
    int status;
    uint32_t regs[9];
    int top, live;
    uint64_t fp[8];
    uint16_t cc, cw;
    int cmp;
    uint32_t npages;
    uint64_t hash;
} State;

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static void reset_memory(void) {
    for (uint32_t i = 0; i < g_npages; i++) {
        VirtualFree(g_mem + ((uint64_t)g_pages[i] << 12), 4096, MEM_DECOMMIT);
        g_committed[g_pages[i]] = 0;
    }
    g_npages = 0;
}

typedef struct { fn_t fn; uint32_t seed; State *s; } Job;

/* Un essai, dans son propre thread (les registres du jeu sont propres à chaque thread). */
static DWORD WINAPI worker(void *arg) {
    Job *j = arg;
    fn_t fn = j->fn;
    uint32_t seed = j->seed;
    State *s = j->s;
    g_eax = value(0xFFFF0001u); g_ebx = value(0xFFFF0002u); g_ecx = value(0xFFFF0003u);
    g_edx = value(0xFFFF0004u); g_esi = value(0xFFFF0005u); g_edi = value(0xFFFF0006u);
    g_esp = 0x20000800u; g_ebp = g_seh_ebp = 0x20000900u;
    g_fp_top = (int)(seed & 7u);
    for (int i = 0; i < 8; i++) {
        uint32_t v = value(0xFFFF0100u + (uint32_t)i);
        float f; memcpy(&f, &v, 4);
        g_fp_stack[i] = (mix(v) & 1u) ? (double)f : (double)(int32_t)(mix(v) >> 20) / 3.0;
    }
    int top0 = g_fp_top;
    g_fp_control_word = 0x027F; g_fp_cc = 0; g_fp_cmp = 0; g_df = 0; g_mxcsr = 0x1F80; g_eflags = 0x202;
    g_budget = getenv("X87_BUDGET") ? atol(getenv("X87_BUDGET")) : 200000;
    fn();
    s->status = 0;
    uint32_t r[9] = { g_eax, g_ebx, g_ecx, g_edx, g_esi, g_edi, g_esp, g_ebp, g_seh_ebp };
    memcpy(s->regs, r, sizeof r);
    s->top = g_fp_top & 7;
    int pushed = (top0 - s->top) & 7;
    if (pushed >= 4) pushed -= 8;
    s->live = g_depth0 + pushed;    /* valeurs présentes au départ */
    for (int i = 0; i < 8; i++) {
        double d = (i < s->live) ? g_fp_stack[(s->top + i) & 7] : 0.0;
        memcpy(&s->fp[i], &d, 8);
    }
    s->cc = g_fp_cc; s->cw = g_fp_control_word; s->cmp = g_fp_cmp;
    return 0;
}

/* Deux NaN sont équivalents quelle que soit leur charge : sur x86, celle d'un résultat dont
 * les deux opérandes sont des NaN dépend de leur ordre, que le compilateur peut inverser
 * (a + b ou b + a). Elle ne dépend donc que du code produit, pas de la réécriture. */
static int nan32(uint32_t w) { return (w & 0x7F800000u) == 0x7F800000u && (w & 0x7FFFFFu); }
static int nan64(uint64_t d) { return ((d >> 52) & 0x7FFu) == 0x7FFu && (d & 0xFFFFFFFFFFFFFull); }
static int same64(uint64_t x, uint64_t y) { return x == y || (nan64(x) && nan64(y)); }

/* Pages de la version d'origine, gardées pour les comparer à celles de la version réécrite. */
static uint8_t *g_snap;
static uint32_t g_snap_pages[1 << 14], g_snap_n;

static int memory_differs(void) {
    if (g_npages != g_snap_n || memcmp(g_pages, g_snap_pages, g_npages * 4)) return 1;
    for (uint32_t i = 0; i < g_npages; i++) {
        const uint8_t *p = g_mem + ((uint64_t)g_pages[i] << 12), *q = g_snap + (uint64_t)i * 4096;
        if (!memcmp(p, q, 4096)) continue;
        for (int o = 0; o < 4096; o += 4) {
            uint32_t x, y;
            memcpy(&x, p + o, 4); memcpy(&y, q + o, 4);
            if (x == y || (nan32(x) && nan32(y))) continue;
            uint64_t dx, dy;
            memcpy(&dx, p + (o & ~7), 8); memcpy(&dy, q + (o & ~7), 8);
            if (nan64(dx) && nan64(dy)) continue;
            return 1;
        }
    }
    return 0;
}

static void run(fn_t fn, uint32_t seed, State *s, int keep) {
    reset_memory();
    g_seed = seed;
    memset(s, 0, sizeof *s);
    s->status = 1;                  /* reste à 1 si l'essai est arrêté */
    Job j = { fn, seed, s };
    HANDLE th = CreateThread(NULL, 1u << 20, worker, &j, 0, NULL);
    if (WaitForSingleObject(th, 10000) != WAIT_OBJECT_0) {
        printf("essai bloqué : abandon\n");
        TerminateThread(th, 4);
        exit(3);
    }
    DWORD code = 0;
    GetExitCodeThread(th, &code);
    CloseHandle(th);
    if (getenv("X87_VERBOSE")) printf("  fin du thread : %lu, %u pages\n", code, g_npages);
    if (s->status) {                /* arrêté : seul l'arrêt est comparé */
        memset(s, 0, sizeof *s);
        s->status = 1;
    }
    qsort(g_pages, g_npages, 4, cmp_u32);
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i = 0; i < g_npages; i++) {
        const uint8_t *p = g_mem + ((uint64_t)g_pages[i] << 12);
        h = (h ^ g_pages[i]) * 1099511628211ull;
        for (int j = 0; j < 4096; j++) h = (h ^ p[j]) * 1099511628211ull;
    }
    s->npages = g_npages;
    s->hash = h;
    if (keep) {
        if (!g_snap) g_snap = malloc((size_t)(1u << 14) * 4096);
        g_snap_n = g_npages;
        memcpy(g_snap_pages, g_pages, g_npages * 4);
        for (uint32_t i = 0; i < g_npages; i++)
            memcpy(g_snap + (uint64_t)i * 4096, g_mem + ((uint64_t)g_pages[i] << 12), 4096);
    } else {
        s->hash = memory_differs();   /* version réécrite : 1 si la mémoire diffère vraiment */
    }
    if (getenv("X87_DUMP")) {        /* pages touchées, pour chercher un écart de mémoire */
        static int n;
        char name[64];
        snprintf(name, sizeof name, "work/pes5/x87_test/pages_%d.bin", n++);
        FILE *f = fopen(name, "wb");
        for (uint32_t i = 0; f && i < g_npages; i++) {
            fwrite(&g_pages[i], 4, 1, f);
            fwrite(g_mem + ((uint64_t)g_pages[i] << 12), 1, 4096, f);
        }
        if (f) fclose(f);
    }
}

int main(int argc, char **argv) {
    int trials = argc > 1 ? atoi(argv[1]) : 20;
    g_mem = VirtualAlloc(NULL, 4096ull * NPAGES, MEM_RESERVE, PAGE_READWRITE);
    if (!g_mem) { printf("réservation de 4 Go impossible\n"); return 2; }
    g_xbox_mem_offset = (ptrdiff_t)g_mem;
    AddVectoredExceptionHandler(1, handler);
    int bad = 0, runs = 0, stopped = 0, overflow = 0;
    int verbose = getenv("X87_VERBOSE") != NULL;
    for (int t = 0; t < g_ntests; t++) {
        if (getenv("X87_ONLY") && strcmp(getenv("X87_ONLY"), g_tests[t].name)) continue;
        if (verbose) { printf("%s\n", g_tests[t].name); fflush(stdout); }
        for (int k = 0; k < trials; k++) {
            State a, b;
            uint32_t seed = mix((uint32_t)t * 7919u + (uint32_t)k);
            g_depth0 = g_tests[t].d0;
            g_x87_depth = g_x87_peak = g_x87_low = g_x87_empty = 0;
            run(g_tests[t].a, seed, &a, 1);
            int peak = g_x87_peak;
            if (verbose) printf("  profondeur : max %d, fin %d (départ %d)\n", peak, g_x87_depth, g_depth0);
            run(g_tests[t].b, seed, &b, 0);
            runs++;
            stopped += a.status;
            /* Chemin où la pile déborde ou se vide plus que vide : impossible sur un vrai x87
             * (les données aléatoires mènent parfois à des chemins que le jeu ne prend pas). */
            if (g_depth0 + peak > 8 || g_depth0 + g_x87_low < 0 || g_x87_empty) {
                overflow++;
                continue;
            }
            const char *what = NULL;
            if (a.status != b.status) what = "arrêt";
            /* Essai arrêté (boucle trop longue, division par zéro…) : seul l'arrêt est comparé.
             * Interrompu en plein calcul sur des données aléatoires, son état dépend du code
             * produit par le compilateur : deux compilations du même code d'origine, l'une avec
             * les compteurs de profondeur, divergent déjà sur quelques-uns de ces essais. */
            else if (a.status) what = NULL;
            else if (memcmp(a.regs, b.regs, sizeof a.regs)) what = "registres";
            else if (a.top != b.top) what = "index x87";
            else if (a.live != b.live) what = "pile x87";
            else if (a.cc != b.cc || a.cw != b.cw || a.cmp != b.cmp) what = "indicateurs x87";
            else if (b.hash) what = "mémoire";
            if (!what)
                for (int i = 0; i < 8; i++)
                    if (!same64(a.fp[i], b.fp[i])) what = "pile x87";
            if (what) {
                bad++;
                printf("ÉCART %s : %s (essai %d)\n", g_tests[t].name, what, k);
                if (verbose) {
                    printf("  avant : arrêt %d, index %d, %d valeurs :", a.status, a.top, a.live);
                    for (int i = 0; i < 8; i++) { double d; memcpy(&d, &a.fp[i], 8); printf(" %g", d); }
                    printf("\n  après : arrêt %d, index %d, %d valeurs :", b.status, b.top, b.live);
                    for (int i = 0; i < 8; i++) { double d; memcpy(&d, &b.fp[i], 8); printf(" %g", d); }
                    printf("\n");
                }
                break;
            }
        }
    }
    printf("%d fonctions, %d essais (%d arrêtés, %d écartés : pile x87 débordée, vidée ou case vide lue), %d écart(s)\n",
           g_ntests, runs, stopped, overflow, bad);
    return bad != 0;
}
'''


def functions(split_dir):
    out = {}
    for f in sorted(pathlib.Path(split_dir).glob('part_*.c')):
        for m in FUNC.finditer(f.read_text(encoding='utf-8')):
            out[m.group(1)] = m.group(2)
    return out


def leaf(body):
    code = re.sub(r'/\*.*?\*/', '', body)
    # Sans les macros fp_* (#define … while (0) sur plusieurs lignes).
    code = '\n'.join(l for l in code.split('\n')
                     if not l.lstrip().startswith('#') and not l.rstrip().endswith(chr(92))
                     and '_fp_value; } while' not in l)
    if re.search(r'\b(for|while)\s*\(', code):
        return False
    return all(is_pure(n) for n in CALL.findall(code))


def depth0(body):
    """Valeurs à placer sur la pile x87 au départ : 2 au plus (arguments des aides de la
    bibliothèque C), sans dépasser 8 avec la profondeur maximale de la fonction (estimée en
    suivant le texte : sinon la pile déborde, ce qu'un vrai x87 refuse)."""
    depth = peak = 0
    for m in re.finditer(r'fp_push\(|fp_pop\(\)', body.split('#define fp_st1() fp_st(1)')[-1]):
        depth += 1 if m.group(0) == 'fp_push(' else -1
        peak = max(peak, depth)
    return max(0, min(2, 8 - peak))


def main():
    before, after = functions(sys.argv[1]), functions(sys.argv[2])
    trials = sys.argv[3] if len(sys.argv) > 3 else '20'
    # Fonctions feuilles modifiées par la passe testée (x87_regs.py, regs_locaux.py…).
    names = sorted(n for n, b in after.items() if n in before and b != before[n] and leaf(before[n]))
    OUT.mkdir(parents=True, exist_ok=True)
    goto = re.compile(r'\bgoto (loc_[0-9A-F]{8});')
    parts = [RUNTIME]
    # Version d'origine : ses macros fp_push / fp_pop comptent la profondeur de la pile.
    count_push = ('        g_fp_top = (g_fp_top + 7u) & 7u; ' + chr(92),
                  '        g_fp_top = (g_fp_top + 7u) & 7u; '
                  'if (++g_x87_depth > g_x87_peak) g_x87_peak = g_x87_depth; ' + chr(92))
    count_pop = ('#define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)',
                 '#define fp_pop() ((--g_x87_depth < g_x87_low ? (g_x87_low = g_x87_depth) : 0), '
                 'g_fp_top = (g_fp_top + 1u) & 7u)')
    for n in names:
        a = before[n].replace(*count_push).replace(*count_pop)
        if not os.environ.get('X87_NOAT'):
            a = a.replace('    #define fp_top() g_fp_stack[g_fp_top]', '    #define fp_top() (*x87_at(0))')
            a = a.replace('    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]', '    #define fp_st(i) (*x87_at(i))')
            a = re.sub(r'g_fp_stack\[\(g_fp_top \+ (\d+)\) & 7\]', r'(*x87_at(\1))', a)
        if a == before[n] and '#define fp_push' in before[n]:
            sys.exit(f'{n} : macros fp_push / fp_pop inattendues')
        b = before[n] if os.environ.get('X87_SELF') else after[n]   # X87_SELF : origine contre origine
        if os.environ.get('X87_NOINSTR'):                          # X87_NOINSTR : origine sans compteurs
            a = before[n]
        for suffix, body in (('a', a), ('b', b)):
            parts.append(f'void {n}_{suffix}(void)\n{{\n{goto.sub(r"X87T_GOTO(\1);", body)}}}\n')
    parts.append('typedef void (*fn_t)(void);\ntypedef struct { const char *name; fn_t a, b; int d0; } Test;')
    parts.append('const Test g_tests[] = {')
    parts += [f'    {{ "{n}", {n}_a, {n}_b, {depth0(before[n])} }},' for n in names]
    parts.append('};')
    parts.append(f'const int g_ntests = {len(names)};')
    parts.append(MAIN.replace('typedef void (*fn_t)(void);\ntypedef struct { const char *name; fn_t a, b; int d0; } Test;', ''))
    src = OUT / 'test_x87.c'
    src.write_text('\n'.join(parts), encoding='utf-8', newline='\n')
    print(f'{len(names)} fonctions feuilles réécrites à tester -> {src}', flush=True)
    exe = OUT / 'test_x87.exe'
    r = subprocess.run(ZIG + ['-target', 'x86_64-windows-gnu', '-mcpu=baseline', '-O1', '-std=gnu11', '-w', '-fwrapv', '-fno-strict-aliasing',
                              '-I', HEADER_DIR, str(src), '-o', str(exe)])
    if r.returncode:
        sys.exit('compilation du test impossible')
    sys.exit(subprocess.run([str(exe), trials]).returncode)


if __name__ == '__main__':
    main()
