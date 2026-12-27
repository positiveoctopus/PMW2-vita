/* Tas du jeu : allocateur à classes de tailles avec fusion des blocs libres.
 *
 * Bloc (dans la mémoire du jeu, adresses multiples de 16) :
 *   en-tête de 16 octets : [taille du bloc | bit 0 = occupé][taille du bloc précédent]
 *                          [taille demandée][signature]
 *   puis les données. Un bloc libre range dans ses données ses liens de liste
 *   (suivant, précédent).
 * Les blocs libres sont rangés par classe de taille (puissance de 2 découpée en 16), avec une
 * carte de bits des classes occupées : une recherche ne parcourt jamais une longue liste, chaque
 * maillon étant une lecture hors cache sur la Vita. À la libération,
 * un bloc est fusionné avec ses voisins libres, et rendu à la réserve s'il touche
 * la fin du tas. Plusieurs threads du jeu allouent en même temps : un verrou
 * protège l'ensemble. */
#include "host.h"

#define WIN32_LEAN_AND_MEAN
#include "host_os.h"

static HostLock *s_lock;
#define LOCK()   host_lock_enter(s_lock)
#define UNLOCK() host_lock_leave(s_lock)

#define HDR       16u
#define MIN_BLOCK 32u
#define MAGIC     0xB10CB10Cu
#define SUB_LOG   4
#define SUBS      (1u << SUB_LOG)
#define NBINS     (32u * SUBS)
#define NEAR_TRIES 8u              /* blocs examinés dans la classe même de la taille demandée */

#define B_SIZE(b)  (MEM32(b) & ~15u)
#define B_USED(b)  (MEM32(b) & 1u)
#define B_PREV(b)  MEM32((b) + 4)
#define B_REQ(b)   MEM32((b) + 8)
#define B_NEXTF(b) MEM32((b) + 16)   /* liens des blocs libres, dans les données */
#define B_PREVF(b) MEM32((b) + 20)

static uint32_t s_top;          /* début de la réserve non découpée */
static uint32_t s_last_size;    /* taille du dernier bloc avant la réserve */
static uint32_t s_bins[NBINS];
static uint32_t s_level_map, s_sub_map[32];   /* classes non vides */
static uint32_t s_used_bytes, s_peak_bytes;
static uint32_t s_vmem_top = GUEST_VMEM_LO;

/* Taille >= 32 : la puissance de 2, puis les 4 bits suivants. */
static uint32_t bin_of(uint32_t size) {
    uint32_t l = 31u - (uint32_t)__builtin_clz(size);
    return l << SUB_LOG | ((size >> (l - SUB_LOG)) & (SUBS - 1u));
}

static void bin_insert(uint32_t b) {
    uint32_t i = bin_of(B_SIZE(b));
    B_NEXTF(b) = s_bins[i];
    B_PREVF(b) = 0;
    if (s_bins[i]) B_PREVF(s_bins[i]) = b;
    s_bins[i] = b;
    s_sub_map[i >> SUB_LOG] |= 1u << (i & (SUBS - 1u));
    s_level_map |= 1u << (i >> SUB_LOG);
}

static void bin_remove(uint32_t b) {
    uint32_t i = bin_of(B_SIZE(b)), n = B_NEXTF(b), p = B_PREVF(b);
    if (p) B_NEXTF(p) = n; else s_bins[i] = n;
    if (n) B_PREVF(n) = p;
    if (!s_bins[i]) {
        uint32_t l = i >> SUB_LOG;
        s_sub_map[l] &= ~(1u << (i & (SUBS - 1u)));
        if (!s_sub_map[l]) s_level_map &= ~(1u << l);
    }
}

/* Un bloc libre d'au moins `need` octets, 0 s'il n'y en a pas à portée. */
static uint32_t find_free(uint32_t need) {
    uint32_t i = bin_of(need), tries = 0;
    for (uint32_t c = s_bins[i]; c && tries < NEAR_TRIES; c = B_NEXTF(c), tries++)
        if (B_SIZE(c) >= need) return c;
    /* Toute classe supérieure convient : son premier bloc suffit. */
    uint32_t l = i >> SUB_LOG, sub = i & (SUBS - 1u);
    uint32_t m = s_sub_map[l] & ~((2u << sub) - 1u);
    if (!m) {
        uint32_t up = l < 31u ? s_level_map & ~((2u << l) - 1u) : 0;
        if (!up) return 0;
        l = (uint32_t)__builtin_ctz(up);
        m = s_sub_map[l];
    }
    return s_bins[l << SUB_LOG | (uint32_t)__builtin_ctz(m)];
}

void host_heap_init(void) {
    if (!s_lock) s_lock = host_lock_create();
    s_top = GUEST_HEAP_LO;
    s_last_size = 0;
    memset(s_bins, 0, sizeof s_bins);
    memset(s_sub_map, 0, sizeof s_sub_map);
    s_level_map = 0;
    s_vmem_top = GUEST_VMEM_LO;
}

static uint32_t alloc_locked(uint32_t size, int zero) {
    uint32_t need = ((size ? size : 1u) + 15u) & ~15u;
    need += HDR;
    if (need < MIN_BLOCK) need = MIN_BLOCK;
    uint32_t b = find_free(need);
    if (b) {
        bin_remove(b);
        uint32_t have = B_SIZE(b);
        if (have - need >= MIN_BLOCK + HDR) {          /* découpe : le reste redevient libre */
            uint32_t rem = b + need, rsize = have - need;
            MEM32(rem) = rsize;
            B_PREV(rem) = need;
            MEM32(rem + 12) = MAGIC;
            uint32_t next = rem + rsize;
            if (next == s_top) s_last_size = rsize; else B_PREV(next) = rsize;
            bin_insert(rem);
            have = need;
        }
        MEM32(b) = have | 1u;
    } else {                                           /* découpe dans la réserve */
        if (s_top + need > GUEST_HEAP_HI)
            host_fatal("tas du jeu épuisé (%u octets demandés ; occupé %u Mo, pic %u Mo)",
                       size, s_used_bytes >> 20, s_peak_bytes >> 20);
        b = s_top;
        MEM32(b) = need | 1u;
        B_PREV(b) = s_last_size;
        s_top += need;
        s_last_size = need;
    }
    B_REQ(b) = size;
    MEM32(b + 12) = MAGIC;
    s_used_bytes += B_SIZE(b);
    if (s_used_bytes > s_peak_bytes) s_peak_bytes = s_used_bytes;
    uint32_t p = b + HDR;
    if (zero) memset(G2H(p), 0, B_SIZE(b) - HDR);
    return p;
}

static void free_locked(uint32_t p) {
    if (!p) return;
    uint32_t b = p - HDR;
    if (MEM32(b + 12) != MAGIC || !B_USED(b)) {
        host_log("  (libération ignorée : 0x%08X n'est pas un bloc occupé du tas)", p);
        return;
    }
    uint32_t size = B_SIZE(b);
    s_used_bytes -= size;
    uint32_t next = b + size;
    if (next != s_top && !B_USED(next)) {              /* fusion avec le suivant */
        bin_remove(next);
        size += B_SIZE(next);
    }
    if (B_PREV(b)) {                                   /* fusion avec le précédent */
        uint32_t prev = b - B_PREV(b);
        if (!B_USED(prev)) {
            bin_remove(prev);
            size += B_SIZE(prev);
            b = prev;
        }
    }
    if (b + size == s_top) {                           /* rendu à la réserve */
        s_top = b;
        s_last_size = B_PREV(b);
        return;
    }
    MEM32(b) = size;
    MEM32(b + 12) = MAGIC;
    B_PREV(b + size) = size;
    bin_insert(b);
}

uint32_t host_alloc(uint32_t size, int zero) {
    LOCK();
    uint32_t p = alloc_locked(size, zero);
    UNLOCK();
    return p;
}

void host_free(uint32_t p) {
    LOCK();
    free_locked(p);
    UNLOCK();
}

uint32_t host_size(uint32_t p) { return p ? B_REQ(p - HDR) : 0u; }

uint32_t host_realloc(uint32_t p, uint32_t size, int zero) {
    if (!p) return host_alloc(size, zero);
    LOCK();
    uint32_t b = p - HDR, old = B_REQ(b), cap = B_SIZE(b) - HDR, q = p;
    if (size <= cap) {
        if (zero && size > old) memset((char *)G2H(p) + old, 0, size - old);
        B_REQ(b) = size;
    } else {
        q = alloc_locked(size, zero);
        memcpy(G2H(q), G2H(p), old < size ? old : size);
        free_locked(p);
    }
    UNLOCK();
    return q;
}

uint32_t host_strdup(const char *s) {
    uint32_t n = (uint32_t)strlen(s) + 1u;
    uint32_t p = host_alloc(n, 0);
    memcpy(G2H(p), s, n);
    return p;
}

/* VirtualAlloc du jeu. Toute la fenêtre du jeu est déjà engagée côté hôte :
 * une réservation renvoie une nouvelle zone alignée sur 64 Ko ; un « commit » dans
 * une zone déjà réservée renvoie simplement l'adresse demandée. */
uint32_t host_vmem_alloc(uint32_t addr, uint32_t size, uint32_t type) {
    (void)type;
    if (addr && addr >= GUEST_VMEM_LO && addr < s_vmem_top) return addr & ~0xFFFu;
    if (addr && addr >= GUEST_HEAP_LO && addr < GUEST_HEAP_HI) return addr & ~0xFFFu;
    LOCK();
    uint32_t base = (s_vmem_top + 0xFFFFu) & ~0xFFFFu;
    uint32_t len = (size + 0xFFFu) & ~0xFFFu;
    if (base + len > GUEST_VMEM_HI) { UNLOCK(); return 0; }
    s_vmem_top = base + len;
    UNLOCK();
    memset(G2H(base), 0, len);
    return base;
}

/* Bilan mémoire (prépare le budget de la Vita) : occupé, pic, étendue du tas, zone VirtualAlloc. */
void host_heap_report(void) {
    LOCK();
    uint32_t used = s_used_bytes, peak = s_peak_bytes, span = s_top - GUEST_HEAP_LO, vmem = s_vmem_top - GUEST_VMEM_LO;
    UNLOCK();
    host_log("  [mémoire] tas : occupé %.1f Mo, pic %.1f Mo, étendue %.1f Mo | VirtualAlloc et piles : %.1f Mo",
             used / 1048576.0, peak / 1048576.0, span / 1048576.0, vmem / 1048576.0);
}
