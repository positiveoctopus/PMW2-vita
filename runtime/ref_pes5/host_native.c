/* Versions écrites à la main de petites fonctions très utilisées par le jeu (Vita).
 *
 * Le profil d'un match place en tête des fonctions de la bibliothèque C de Microsoft qui
 * passent par la pile x87 émulée : ces opérations sont lentes une fois traduites. Le code
 * traduit les appelle sous le nom host_native_<adresse> (voir native_functions.txt et
 * gen_recomp_cpu.py). Chaque version native respecte le même contrat que l'originale :
 * mêmes résultats, retour par « ret » (l'adresse de retour est retirée de la pile).
 *
 * Sur PC, PES5_NATIVE_TEST=1 compare ces fonctions à leur traduction, sur des valeurs
 * particulières et aléatoires (host_native_selftest). */
#include "host.h"
#include "host_os.h"

#include <math.h>

#define FP_TOP() g_fp_stack[g_fp_top & 7]

static inline void fp_push_(double v) {
    g_fp_top = (g_fp_top + 7) & 7;
    g_fp_stack[g_fp_top] = v;
}

/* _ftol2 : retire st(0), renvoie sa valeur tronquée vers zéro dans edx:eax. Hors limites et
 * NaN : 0x8000000000000000, comme fistp. */
void host_native_0089F498(void) {
    double v = FP_TOP();
    g_fp_top = (g_fp_top + 1) & 7;
    if (v > -2147483648.0 && v < 2147483648.0) {
        int32_t i = (int32_t)v;
        g_eax = (uint32_t)i;
        g_edx = (uint32_t)(i >> 31);
    } else {
        int64_t r = v > -9223372036854775808.0 && v < 9223372036854775808.0 ? (int64_t)v : INT64_MIN;
        if (v == -9223372036854775808.0) r = INT64_MIN;
        g_eax = (uint32_t)r;
        g_edx = (uint32_t)((uint64_t)r >> 32);
    }
    g_esp += 4;
}

/* floor : plus grand entier inférieur ou égal, signe de zéro conservé. */
static double fast_floor(double x) {
    if (x > -2147483648.0 && x < 2147483647.0) {
        int32_t i = (int32_t)x;
        if ((double)i > x) i--;
        return i ? (double)i : copysign(0.0, x);
    }
    return floor(x);
}

/* floor de la bibliothèque C : double sur la pile (cdecl), résultat dans st(0). */
void host_native_008A6FBD(void) {
    uint32_t w[2] = {MEM32(g_esp + 4), MEM32(g_esp + 8)};
    double x;
    memcpy(&x, w, 8);
    fp_push_(isfinite(x) ? fast_floor(x) : x);
    g_esp += 4;
}


/* ---- D3DX (versions SSE de d3dx8, émulées lentement une fois traduites) ----
 * Mêmes opérations, dans le même ordre, en simple précision : résultats identiques au bit
 * près à la traduction. Convention stdcall : trois arguments retirés avec l'adresse de
 * retour, eax = pointeur de sortie. */
static inline float fsign(float f, uint32_t m) { uint32_t u; memcpy(&u, &f, 4); u ^= m; memcpy(&f, &u, 4); return f; }

/* Les opérandes sont copiés d'un bloc depuis la mémoire du jeu (et non mot à mot par des
 * accès volatile, qui empêchaient GCC de regrouper les lectures : au profil de la Vita, ces
 * fonctions prenaient 7 % du match). La sortie peut être l'une des entrées : elle n'est
 * écrite qu'à la fin. */
#define LOADF(dst, va, n) memcpy((dst), G2H(va), 4u * (n))
#define STOREF(va, src, n) memcpy(G2H(va), (src), 4u * (n))

static void mat_mul_scalar(float *r, const float *a, const float *b) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            float t = a[4 * i] * b[j];
            t = t + a[4 * i + 1] * b[4 + j];
            t = t + a[4 * i + 2] * b[8 + j];
            r[4 * i + j] = t + a[4 * i + 3] * b[12 + j];
        }
}

#if defined(__ARM_NEON__)
#include <arm_neon.h>
/* NEON : quatre colonnes à la fois. Sur le Cortex-A9, vmla.f32 arrondit le produit avant
 * l'addition (pas de multiplication-addition fusionnée) : mêmes opérations dans le même
 * ordre que la version scalaire. Seule différence possible : NEON remet à zéro les nombres
 * dénormalisés (moins de 1,2e-38). Vérifié au premier appel contre la version scalaire. */
static void mat_mul_neon(float *r, const float *a, const float *b) {
    float32x4_t b0 = vld1q_f32(b), b1 = vld1q_f32(b + 4), b2 = vld1q_f32(b + 8), b3 = vld1q_f32(b + 12);
    for (int i = 0; i < 4; i++) {
        float32x4_t t = vmulq_n_f32(b0, a[4 * i]);
        t = vmlaq_n_f32(t, b1, a[4 * i + 1]);
        t = vmlaq_n_f32(t, b2, a[4 * i + 2]);
        t = vmlaq_n_f32(t, b3, a[4 * i + 3]);
        vst1q_f32(r + 4 * i, t);
    }
}
static int s_neon = -1;              /* -1 : pas encore vérifié */
static void neon_check(void) {
    uint32_t s = 0x2468ACE1u;
    int bad = 0;
    for (int n = 0; n < 512 && !bad; n++) {
        float a[16], b[16], r1[16], r2[16];
        for (int i = 0; i < 16; i++) {
            s = s * 1664525u + 1013904223u; a[i] = (float)((int32_t)s >> 8) / 65536.0f;
            s = s * 1664525u + 1013904223u; b[i] = (float)((int32_t)s >> 8) / 1048576.0f;
        }
        mat_mul_scalar(r1, a, b);
        mat_mul_neon(r2, a, b);
        bad = memcmp(r1, r2, sizeof r1) != 0;
    }
    s_neon = !bad;
    host_log("D3DXMatrixMultiply : version NEON %s", bad ? "différente de la version scalaire : écartée" : "vérifiée");
}
#endif

/* D3DXMatrixMultiply(sortie, m1, m2) : ligne i = somme des m1[i][k] * ligne k de m2. */
void host_native_008C3CE0(void) {
    uint32_t out = MEM32(g_esp + 4), pa = MEM32(g_esp + 8), pb = MEM32(g_esp + 12);
    float a[16], b[16], r[16];
    LOADF(a, pa, 16);
    LOADF(b, pb, 16);
#if defined(__ARM_NEON__)
    if (s_neon < 0) neon_check();
    if (s_neon) mat_mul_neon(r, a, b);
    else
#endif
        mat_mul_scalar(r, a, b);
    STOREF(out, r, 16);
    g_eax = out;
    g_esp += 16;
}

/* D3DXVec3TransformNormal(sortie, v, m) : x, y, z seulement. */
void host_native_008C39E0(void) {
    uint32_t out = MEM32(g_esp + 4), pv = MEM32(g_esp + 8), pm = MEM32(g_esp + 12);
    float v[3], m[12], r[3];
    LOADF(v, pv, 3);
    LOADF(m, pm, 12);
    for (int j = 0; j < 3; j++) {
        float t = v[0] * m[j];
        t = t + v[1] * m[4 + j];
        r[j] = t + v[2] * m[8 + j];
    }
    STOREF(out, r, 3);
    g_eax = out;
    g_esp += 16;
}

/* Fonction SSE de d3dx8 en 0x8C3A90 (D3DXVec3Transform : vecteur à 3 composantes, sortie à 4) :
 * (x * ligne 0 + y * ligne 1) + (z * ligne 2 + ligne 3), dans cet ordre. */
void host_native_008C3A90(void) {
    uint32_t out = MEM32(g_esp + 4), pv = MEM32(g_esp + 8), pm = MEM32(g_esp + 12);
    float v[3], m[16], r[4];
    LOADF(v, pv, 3);
    LOADF(m, pm, 16);
    for (int j = 0; j < 4; j++) {
        float x = v[0] * m[j], y = v[1] * m[4 + j], z = v[2] * m[8 + j];
        r[j] = (x + y) + (z + m[12 + j]);
    }
    STOREF(out, r, 4);
    g_eax = out;
    g_esp += 16;
}

/* D3DXQuaternionMultiply(sortie, q1, q2) : masques de signe lus dans la mémoire du jeu,
 * comme le fait la version SSE. */
void host_native_008C4DF0(void) {
    uint32_t out = MEM32(g_esp + 4), pa = MEM32(g_esp + 8), pb = MEM32(g_esp + 12);
    float a[4], b[4], r[4];
    uint32_t mask[12];
    LOADF(a, pa, 4);
    LOADF(b, pb, 4);
    memcpy(mask, G2H(0x03C18100u), sizeof mask);   /* 0x03C18100, 0x03C18110, 0x03C18120 */
    static const int S1[4] = {3, 2, 1, 0}, S2[4] = {2, 3, 0, 1}, S3[4] = {1, 0, 3, 2};
    for (int i = 0; i < 4; i++) {
        float t = b[3] * a[i];
        t = t + fsign(b[0], mask[8 + i]) * a[S1[i]];
        t = t + fsign(b[1], mask[4 + i]) * a[S2[i]];
        r[i] = t + fsign(b[2], mask[i]) * a[S3[i]];
    }
    STOREF(out, r, 4);
    g_eax = out;
    g_esp += 16;
}

/* Relais de d3dx8 : la bibliothèque choisit au démarrage la version de chaque fonction selon
 * le processeur (SSE, 3DNow!, x87) et y saute par une table (0xC3F840…). Une fois traduit,
 * chaque passage cherchait la cible dans la table de répartition (0,3 % du match pour un seul
 * relais). Si la table désigne la version SSE remplacée ici, elle est appelée directement ;
 * sinon, saut habituel vers la cible. Même pile : le relais est un saut, pas un appel. */
recomp_func_t recomp_lookup(uint32_t va);
recomp_func_t recomp_lookup_kernel(uint32_t va);
void recomp_icall_fail_log(uint32_t va);
static void d3dx_jump(uint32_t slot) {
    uint32_t va = MEM32(slot);
    recomp_func_t f = recomp_lookup(va);
    if (!f) f = recomp_lookup_kernel(va);
    if (!f) recomp_icall_fail_log(va);
    else f();
}
#define D3DX_RELAY(relay, slot, target_va, target_fn) \
    void host_native_##relay(void) { if (MEM32(slot) == (target_va)) target_fn(); else d3dx_jump(slot); }
D3DX_RELAY(008B24C3, 0xC3F86Cu, 0x008C3CE0u, host_native_008C3CE0)   /* D3DXMatrixMultiply */
D3DX_RELAY(008B3757, 0xC3F8ACu, 0x008C4DF0u, host_native_008C4DF0)   /* D3DXQuaternionMultiply */
D3DX_RELAY(008B1ED7, 0xC3F878u, 0x008C39E0u, host_native_008C39E0)   /* D3DXVec3TransformNormal */
D3DX_RELAY(008B1EB1, 0xC3F864u, 0x008C3A90u, host_native_008C3A90)   /* D3DXVec3Transform */

/* ---- Conversions de textures au chargement (brefs arrêts du match) ----
 * Les textures du jeu sont stockées au format de la PS2 et converties par le thread du jeu
 * quand une scène change : ces deux fonctions faisaient 20 % du temps des images longues du
 * match (profil du 1er décembre 2026, docs/portage-vita.md). */

/* sub_0042F740 : remet en lignes une texture 8 bits stockée par blocs de 16 x 16.
 * Entrée : esi = largeur, ecx = hauteur ; pile (cdecl) : destination, source. Chaque bloc
 * est lu par groupes de 64 octets (2 lignes de 32 de la source) ; la table 0xB12FE8
 * (2 x 64 octets, selon la parité du groupe) donne la place de chaque octet dans le bloc :
 * ligne (4 bits hauts, parmi les 4 lignes du groupe) et colonne (4 bits bas).
 * Sortie comme l'original : eax = groupes par bloc, ecx = blocs par ligne, edx = lignes de
 * blocs (ecx et edx inchangés s'il n'y a aucune ligne de blocs) ; ebx, ebp, esi, edi conservés. */
/* Temps passé dans les deux conversions (journal, avec la mémoire : host_native_report). */
static uint64_t s_tex_ticks[2], s_tex_octets[2];
static uint32_t s_tex_appels[2];
void host_native_report(void) {
    double f = 1000.0 / (double)host_os_perf_frequency();
    host_log("  [textures] conversions natives depuis le lancement : blocs 16 x 16 %u appels, %.0f Ko, %.1f ms ; "
             "palette %u appels, %.0f Ko, %.1f ms", s_tex_appels[0], (double)s_tex_octets[0] / 1024.0,
             (double)s_tex_ticks[0] * f, s_tex_appels[1], (double)s_tex_octets[1] / 1024.0, (double)s_tex_ticks[1] * f);
}

void host_native_0042F740(void) {
    uint64_t t0 = host_os_perf_counter();
    int32_t W = (int32_t)g_esi, H = (int32_t)g_ecx;
    uint32_t dst = MEM32(g_esp + 4), src = MEM32(g_esp + 8);
    int32_t bw = (int32_t)((uint32_t)W + 15u) / 16, bh = (int32_t)((uint32_t)H + 15u) / 16;
    int32_t ng = H < 16 ? (int32_t)((uint32_t)H + 3u) / 4 : 4;
    /* Décalages des 64 octets d'un groupe, calculés une fois par appel : dans la source
     * (2 lignes de 32 octets, au pas 2 x largeur) et dans la destination (selon la table). */
    uint8_t T[128];
    uint32_t doff[2][64], soff[64];
    memcpy(T, G2H(0xB12FE8u), sizeof T);
    for (uint32_t i = 0; i < 64; i++) {
        soff[i] = (i & 31u) + 2u * (i >> 5) * (uint32_t)W;
        for (int p = 0; p < 2; p++) doff[p][i] = (uint32_t)(T[p * 64 + i] >> 4) * (uint32_t)W + (T[p * 64 + i] & 15u);
    }
    for (int32_t by = 0; by < bh; by++)
        for (int32_t bx = 0; bx < bw; bx++)
            for (int32_t j = 0; j < ng; j++) {
                uint32_t srow = (uint32_t)by * 8u + 2u * (uint32_t)j, y0 = (uint32_t)by * 16u + 4u * (uint32_t)j;
                uint32_t x0 = (uint32_t)bx * 16u;
                /* Hôte 32 bits : l'arithmétique des pointeurs boucle sur 4 Go comme les adresses du jeu. */
                const uint8_t *s = (const uint8_t *)G2H(src + 2u * (srow * (uint32_t)W + x0));
                uint8_t *d = (uint8_t *)G2H(dst + x0 + y0 * (uint32_t)W);
                const uint32_t *o = doff[j & 1];
                for (uint32_t i = 0; i < 64; i++) d[o[i]] = s[soff[i]];
            }
    g_eax = (uint32_t)ng;
    if (bh > 0) { g_edx = (uint32_t)bh; g_ecx = bw > 0 ? (uint32_t)bw : 0; }
    else g_edx = 0;
    /* Comme la traduction (fonction sans cadre de pile) : ebp repart de g_seh_ebp. */
    g_ebp = g_seh_ebp;
    g_esp += 4;
    s_tex_appels[0]++;
    if (bw > 0 && bh > 0 && ng > 0) s_tex_octets[0] += (uint64_t)bw * (uint64_t)bh * 64u * (uint64_t)ng;
    s_tex_ticks[0] += host_os_perf_counter() - t0;
}

/* sub_0042C360 : convertit une texture 8 bits à palette en 32 bits.
 * Pile (cdecl) : rectangle verrouillé {pas, pixels}, source, largeur, lignes, pas de la
 * source, palette d'origine. La palette de 256 couleurs est préparée par la fonction
 * traduite sub_0042B9A0 (ordre PS2 des couleurs, alpha doublé) dans la pile, comme le fait
 * l'original ; seule la boucle de conversion est écrite ici. Registres et pile laissés comme
 * par l'original. */
void sub_0042B9A0(void);
void host_native_0042C360(void) {
    uint64_t t0 = host_os_perf_counter();
    uint32_t e = g_esp, esi0 = g_esi, edi0 = g_edi;
    MEM32(e - 0x404u) = esi0;                 /* push esi */
    MEM32(e - 0x408u) = edi0;                 /* push edi */
    g_esi = MEM32(e + 0x18u);                 /* palette d'origine */
    g_edx = e - 0x400u;                       /* palette convertie, dans la pile */
    g_esp = e - 0x40Cu;
    MEM32(g_esp) = 0x0042C378u;               /* adresse de retour de l'appel */
    sub_0042B9A0();
    uint32_t lr = MEM32(e + 4u), src = MEM32(e + 8u), bits = MEM32(lr + 4u);
    int32_t w = (int32_t)MEM32(e + 0xCu), rows = (int32_t)MEM32(e + 0x10u);
    uint32_t eax = (uint32_t)rows;
    if (rows > 0) {
        MEM32(e - 0x40Cu) = g_ebx;            /* push ebx */
        MEM32(e - 0x410u) = g_ebp;            /* push ebp */
        uint32_t pal[256], spitch = MEM32(e + 0x14u);
        memcpy(pal, G2H(e - 0x400u), sizeof pal);
        for (int32_t r = 0; r < rows; r++) {
            const uint8_t *s = (const uint8_t *)G2H(src);
            uint8_t *d = (uint8_t *)G2H(bits);
            if (!((uintptr_t)d & 3u)) {
                uint32_t *d4 = (uint32_t *)d;
                for (int32_t x = 0; x < w; x++) d4[x] = pal[s[x]];
            } else {
                for (int32_t x = 0; x < w; x++) { uint32_t v = pal[s[x]]; memcpy(d + 4u * (uint32_t)x, &v, 4); }
            }
            src += spitch;
            bits += MEM32(lr);
        }
        eax = spitch;
        if (w > 0) s_tex_octets[1] += (uint64_t)w * (uint64_t)rows;
    }
    g_eax = eax; g_ecx = bits; g_edx = src;
    g_esi = esi0; g_edi = edi0;
    g_esp = e + 4u;
    s_tex_appels[1]++;
    s_tex_ticks[1] += host_os_perf_counter() - t0;
}

#if !defined(__vita__)
void sub_0089F498(void);
void sub_008A6FBD(void);
void sub_008C3CE0(void);
void sub_008C39E0(void);
void sub_008C3A90(void);
void sub_008C4DF0(void);

static uint32_t s_rnd = 0x12345678u;
static uint32_t rnd32(void) { s_rnd = s_rnd * 1664525u + 1013904223u; return s_rnd ^ (s_rnd >> 15); }

static double test_value(int i) {
    static const double E[] = {0.0, -0.0, 0.25, 0.5, 0.75, 1.0, 1.5, 2.5, 3.5, -0.25, -0.5, -0.75, -1.0, -1.5, -2.5, -3.5,
                               2147483647.0, 2147483647.5, 2147483648.0, -2147483648.0, -2147483648.5, -2147483649.0,
                               4294967296.5, 1e15, -1e15, 4503599627370495.5, 4503599627370496.0, 9.0e18, -9.0e18,
                               1e-300, -1e-300, 1e-45};
    int n = (int)(sizeof E / sizeof E[0]);
    if (i < n) return E[i];
    double m = (double)rnd32() / 4294967296.0;
    switch (rnd32() % 5) {
    case 0: return (m - 0.5) * 2.0;
    case 1: return (m - 0.5) * 2000.0;
    case 2: return (double)(int32_t)(rnd32() % 2001u) - 1000.0 + 0.5;
    case 3: return (m - 0.5) * 8.0e9;
    }
    return (m - 0.5) * 1.0e17;
}


/* Appelle une fonction stdcall à trois pointeurs (traduite ou native) sur des copies des
 * mêmes données ; renvoie 0 si les deux laissent la même mémoire et les mêmes registres. */
static int cmp_stdcall3(const char *name, void (*guest)(void), void (*native)(void), uint32_t base,
                        const uint32_t *init, uint32_t words, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t after[2][96], eax[2], esp[2];
    for (int k = 0; k < 2; k++) {
        for (uint32_t i = 0; i < words; i++) MEM32(base + 4u * i) = init[i];
        g_esp = base - 0x40u;
        MEM32(g_esp) = 0xFFFFFFF0u; MEM32(g_esp + 4) = a1; MEM32(g_esp + 8) = a2; MEM32(g_esp + 12) = a3;
        g_eax = 0x11111111u;
        (k ? native : guest)();
        for (uint32_t i = 0; i < words; i++) after[k][i] = MEM32(base + 4u * i);
        eax[k] = g_eax; esp[k] = g_esp;
    }
    if (!memcmp(after[0], after[1], 4u * words) && eax[0] == eax[1] && esp[0] == esp[1]) return 0;
    uint32_t i = 0;
    while (i < words && after[0][i] == after[1][i]) i++;
    host_log("  %s : écart au mot %u (traduit %08X, natif %08X), eax %08X/%08X, esp %08X/%08X", name, i,
             i < words ? after[0][i] : 0, i < words ? after[1][i] : 0, eax[0], eax[1], esp[0], esp[1]);
    return 1;
}

static uint32_t rnd_float_bits(void) {
    float f;
    switch (rnd32() % 4) {
    case 0: f = (float)((double)rnd32() / 4294967296.0 - 0.5) * 2.0f; break;
    case 1: f = (float)((double)rnd32() / 4294967296.0 - 0.5) * 2000.0f; break;
    case 2: f = (float)((int32_t)(rnd32() % 201u) - 100); break;
    default: f = (float)((double)rnd32() / 4294967296.0 - 0.5) * 1e-3f; break;
    }
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

static int test_d3dx(uint32_t base) {
    int bad = 0;
    uint32_t init[96];
    for (int it = 0; it < 20000 && bad < 12; it++) {
        for (int i = 0; i < 96; i++) init[i] = rnd_float_bits();
        /* zones : A = base, B = base + 0x40, C = base + 0x80 (alignées sur 16), D = base + 0x104 (non alignée) */
        uint32_t A = base, B = base + 0x40, C = base + 0x80, Dm = base + 0x104;
        bad += cmp_stdcall3("D3DXMatrixMultiply", sub_008C3CE0, host_native_008C3CE0, base, init, 96, C, A, B);
        bad += cmp_stdcall3("D3DXMatrixMultiply (sortie = m1)", sub_008C3CE0, host_native_008C3CE0, base, init, 96, A, A, B);
        bad += cmp_stdcall3("D3DXMatrixMultiply (sortie = m2)", sub_008C3CE0, host_native_008C3CE0, base, init, 96, B, A, B);
        bad += cmp_stdcall3("D3DXVec3TransformNormal", sub_008C39E0, host_native_008C39E0, base, init, 96, C, A, B);
        bad += cmp_stdcall3("D3DXVec3TransformNormal (non alignée)", sub_008C39E0, host_native_008C39E0, base, init, 96, C, A, Dm);
        bad += cmp_stdcall3("D3DXVec3TransformNormal (sortie = v)", sub_008C39E0, host_native_008C39E0, base, init, 96, A, A, B);
        bad += cmp_stdcall3("D3DXVec3Transform", sub_008C3A90, host_native_008C3A90, base, init, 96, C, A, B);
        bad += cmp_stdcall3("D3DXVec3Transform (non alignée)", sub_008C3A90, host_native_008C3A90, base, init, 96, C, A, Dm);
        bad += cmp_stdcall3("D3DXVec3Transform (sortie = v)", sub_008C3A90, host_native_008C3A90, base, init, 96, A, A, B);
        bad += cmp_stdcall3("D3DXQuaternionMultiply", sub_008C4DF0, host_native_008C4DF0, base, init, 96, C, A, B);
        bad += cmp_stdcall3("D3DXQuaternionMultiply (sortie = q2)", sub_008C4DF0, host_native_008C4DF0, base, init, 96, B, A, B);
    }
    return bad;
}

/* Conversions de textures : chaque version (traduite, native) part des mêmes registres et du
 * même contenu d'une zone de 48 Ko (pile, arguments, données) ; on compare ensuite toute la
 * zone et les registres. Zone : pile en +0x700, rectangle verrouillé en +0x1000, palette
 * d'origine en +0x1100, source en +0x2000, destination en +0x4000. Les octets de
 * [libre_de, libre_a) sont ignorés : variables temporaires que la traduction laisse sous la
 * pile, et que la version native n'écrit pas (personne ne les relit). */
void sub_0042F740(void);
void sub_0042C360(void);
#define TZ 0xC000u
static uint8_t s_tz_init[TZ], s_tz_after[2][TZ];
static int cmp_tex(const char *name, void (*guest)(void), void (*native)(void), uint32_t z, const uint32_t in[7],
                   uint32_t libre_de, uint32_t libre_a) {
    uint32_t out[2][8];
    for (int k = 0; k < 2; k++) {
        memcpy(G2H(z), s_tz_init, TZ);
        g_eax = in[0]; g_ecx = in[1]; g_edx = in[2]; g_ebx = in[3]; g_esi = in[4]; g_edi = in[5]; g_ebp = in[6];
        g_esp = z + 0x700u;
        (k ? native : guest)();
        memcpy(s_tz_after[k], G2H(z), TZ);
        memset(s_tz_after[k] + libre_de, 0, libre_a - libre_de);
        uint32_t r[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_esp };
        memcpy(out[k], r, sizeof r);
    }
    if (!memcmp(s_tz_after[0], s_tz_after[1], TZ) && !memcmp(out[0], out[1], sizeof out[0])) return 0;
    uint32_t i = 0;
    while (i < TZ && s_tz_after[0][i] == s_tz_after[1][i]) i++;
    host_log("  %s : écart à l'octet 0x%X de la zone (traduit %02X, natif %02X) ; registres eax ecx edx ebx esi edi ebp esp :"
             " traduit %08X %08X %08X %08X %08X %08X %08X %08X, natif %08X %08X %08X %08X %08X %08X %08X %08X", name, i,
             i < TZ ? s_tz_after[0][i] : 0, i < TZ ? s_tz_after[1][i] : 0,
             out[0][0], out[0][1], out[0][2], out[0][3], out[0][4], out[0][5], out[0][6], out[0][7],
             out[1][0], out[1][1], out[1][2], out[1][3], out[1][4], out[1][5], out[1][6], out[1][7]);
    return 1;
}
static int test_textures(uint32_t z, int *n) {
    int bad = 0;
    for (int it = 0; it < 3000 && bad < 12; it++) {
        for (uint32_t i = 0; i < TZ; i += 4) { uint32_t v = rnd32(); memcpy(s_tz_init + i, &v, 4); }
        uint32_t in[7];
        for (int k = 0; k < 7; k++) in[k] = rnd32();
        uint32_t *args = (uint32_t *)(s_tz_init + 0x700);
        args[0] = 0xFFFFFFF0u;                              /* adresse de retour */
        /* sub_0042F740 : largeur et hauteur de 1 à 64, souvent des multiples de 16 ;
         * parfois nulles ou négatives (aucun bloc). */
        uint32_t r = rnd32();
        int32_t W = (r & 3) ? (int32_t)(16u * (1u + (r >> 2) % 4u)) : (int32_t)(1u + (r >> 2) % 64u);
        int32_t H = (int32_t)(1u + (r >> 10) % 64u);
        if (it % 97 == 0) W = -(int32_t)(r % 20u);
        if (it % 89 == 0) H = -(int32_t)(r % 20u);
        in[4] = (uint32_t)W; in[1] = (uint32_t)H;
        args[1] = z + 0x4000u; args[2] = z + 0x2000u;
        bad += cmp_tex("sub_0042F740 (texture par blocs de 16 x 16)", sub_0042F740, host_native_0042F740, z, in,
                       0x700u - 0x40u, 0x700u);
        (*n)++;
        /* sub_0042C360 : largeur de 0 à 64, 0 à 16 lignes, pas de la destination >= 4 x largeur. */
        r = rnd32();
        int32_t w = (int32_t)(r % 65u), rows = (int32_t)((r >> 8) % 17u);
        if (it % 61 == 0) rows = -(int32_t)(r % 5u);
        uint32_t dpitch = 4u * (uint32_t)(w > 0 ? w : 0) + 4u * ((r >> 16) % 5u), spitch = (uint32_t)(w > 0 ? w : 0) + (r >> 20) % 9u;
        uint32_t *lr = (uint32_t *)(s_tz_init + 0x1000);
        lr[0] = dpitch; lr[1] = z + 0x4000u + (it % 7 == 0 ? 1u + (r >> 24) % 3u : 0u);   /* parfois non alignée */
        args[1] = z + 0x1000u; args[2] = z + 0x2000u; args[3] = (uint32_t)w; args[4] = (uint32_t)rows;
        args[5] = spitch; args[6] = z + 0x1100u;
        bad += cmp_tex("sub_0042C360 (texture à palette)", sub_0042C360, host_native_0042C360, z, in, 0u, 0u);
        (*n)++;
    }
    return bad;
}

void host_native_selftest(void) {
    uint32_t esp0 = g_esp, eax0 = g_eax, ecx0 = g_ecx, edx0 = g_edx, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    uint32_t ebp0 = g_ebp, seh0 = g_seh_ebp;
    int top0 = g_fp_top, bad = 0;
    double st0[8];
    memcpy(st0, g_fp_stack, sizeof st0);
    uint32_t base = (esp0 - 0x2000u) & ~15u;
    const int N = 400000;
    for (int i = 0; i < N && bad < 12; i++) {
        double v = test_value(i);
        /* _ftol2 */
        uint32_t ga, gd, na, nd;
        g_fp_top = 3; g_fp_stack[3] = v; g_esp = base - 4; MEM32(g_esp) = 0xFFFFFFF0u;
        sub_0089F498();
        ga = g_eax; gd = g_edx;
        int gtop = g_fp_top; uint32_t gesp = g_esp;
        g_fp_top = 3; g_fp_stack[3] = v; g_esp = base - 4;
        host_native_0089F498();
        na = g_eax; nd = g_edx;
        if (ga != na || gd != nd || gtop != g_fp_top || gesp != g_esp) {
            bad++;
            host_log("  _ftol2(%.17g) : traduit %08X%08X, natif %08X%08X (pile %d/%d, esp %08X/%08X)", v, gd, ga, nd, na,
                     gtop, (int)g_fp_top, gesp, g_esp);
        }
        /* floor */
        uint32_t w[2];
        memcpy(w, &v, 8);
        g_fp_top = 3; g_esp = base - 16;
        MEM32(g_esp) = 0xFFFFFFF0u; MEM32(g_esp + 4) = w[0]; MEM32(g_esp + 8) = w[1];
        sub_008A6FBD();
        double gr = FP_TOP();
        gtop = g_fp_top; gesp = g_esp;
        g_fp_top = 3; g_esp = base - 16;
        MEM32(g_esp) = 0xFFFFFFF0u; MEM32(g_esp + 4) = w[0]; MEM32(g_esp + 8) = w[1];
        host_native_008A6FBD();
        double nr = FP_TOP();
        if (memcmp(&gr, &nr, 8) || gtop != g_fp_top || gesp != g_esp) {
            bad++;
            host_log("  floor(%.17g) : traduit %.17g, natif %.17g (pile %d/%d, esp %08X/%08X)", v, gr, nr, gtop,
                     (int)g_fp_top, gesp, g_esp);
        }
    }
    int bad_d3dx = test_d3dx((esp0 - 0x6000u) & ~15u);
    int n_tex = 0, bad_tex = test_textures((esp0 - 0x14000u) & ~15u, &n_tex);
    host_log("Conversions de textures : %d appels comparés, %d écart(s)", n_tex, bad_tex);
    memcpy(g_fp_stack, st0, sizeof st0);
    g_fp_top = top0; g_esp = esp0; g_eax = eax0; g_ecx = ecx0; g_edx = edx0; g_ebx = ebx0; g_esi = esi0; g_edi = edi0;
    g_ebp = ebp0; g_seh_ebp = seh0;
    host_log("Fonctions natives : %d valeurs comparées, %d écart(s) ; D3DX : 220 000 appels comparés (11 cas x 20 000), %d écart(s)", N, bad, bad_d3dx);
}
#endif
