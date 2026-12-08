/* Variables propres à chaque thread (__thread) sur la Vita : remplace l'« emutls » de
 * libgcc.
 *
 * Le chargeur de la Vita ne gère pas le TLS natif des ELF : GCC traduit chaque accès à
 * une variable __thread par un appel à __emutls_get_address(&objet). Or les registres
 * x86 émulés (eax, esp…) sont de telles variables, et le code traduit y accède sans
 * cesse. La version de libgcc fait, à chaque accès, cinq appels imbriqués
 * (__gthread_active_p, pthread_getspecific, pte_osTlsGetValue, vitasdk_get_tls_data,
 * __getreent_for_thread), une barrière mémoire et le parcours d'une liste chaînée.
 *
 * Ici, chaque thread a un tableau de pointeurs (un par variable __thread), rangé dans
 * une case de la zone TLS que la Vita donne à chaque thread. Le registre TPIDRURO du
 * processeur pointe sur cette zone : l'accès rapide se résume à lire ce registre, puis
 * la case, puis le pointeur. Le chemin lent (premier accès d'un thread à une variable)
 * attribue les numéros et alloue.
 *
 * Même interface que libgcc (objet { taille, alignement, numéro, modèle }) ; définir ces
 * deux fonctions empêche l'éditeur de liens de prendre celles de libgcc. Les tableaux
 * d'un thread qui se termine ne sont pas rendus (le jeu crée peu de threads). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <psp2/kernel/threadmgr.h>

void host_log(const char *fmt, ...);

typedef unsigned int emutls_word;
typedef struct {
    emutls_word size, align;
    union { uintptr_t offset; void *ptr; } loc;     /* numéro (à partir de 1), 0 : pas encore attribué */
    void *templ;                                     /* valeur initiale, NULL : zéros */
} EmutlsObject;

#define TLS_KEY 0xF0            /* newlib (vitasdk) utilise la case 0x89 ; rien d'autre n'est lié */
#define ARR_MAGIC 0x534C5445u   /* « ETLS » */
typedef struct { uint32_t magic; uintptr_t n; void *ptr[]; } TlsArray;

static volatile uintptr_t s_count;
static volatile intptr_t s_slot_off = -1;   /* case = TPIDRURO + s_slot_off ; -1 : passer par sceKernelGetTLSAddr */
static volatile int s_logged;

static inline uintptr_t read_tp(void) {
    uintptr_t tp;
    __asm__("mrc p15, 0, %0, c13, c0, 3" : "=r"(tp));
    return tp;
}
static inline TlsArray **tls_slot(void) {
    intptr_t off = s_slot_off;
    if (__builtin_expect(off >= 0, 1)) return (TlsArray **)(read_tp() + (uintptr_t)off);
    return (TlsArray **)sceKernelGetTLSAddr(TLS_KEY);
}

static void *emutls_slow(EmutlsObject *obj) {
    uintptr_t idx = obj->loc.offset;
    if (!idx) {
        uintptr_t mine = __atomic_add_fetch(&s_count, 1u, __ATOMIC_SEQ_CST), expected = 0;
        idx = __atomic_compare_exchange_n(&obj->loc.offset, &expected, mine, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)
            ? mine : expected;
    }

    /* Emplacement de la case pour ce thread, et vérification que le décalage par rapport
     * à TPIDRURO est le même que pour les autres threads (sinon : accès lent partout). */
    TlsArray **slot = (TlsArray **)sceKernelGetTLSAddr(TLS_KEY);
    if (!slot) { host_log("*** case TLS 0x%X indisponible", TLS_KEY); abort(); }
    intptr_t off = (intptr_t)((uintptr_t)slot - read_tp());
    if (s_slot_off == -1 && !s_logged) {
        s_logged = 1;
        s_slot_off = off;
        host_log("Variables propres aux threads : accès rapide (case TLS 0x%X, TPIDRURO + 0x%X)", TLS_KEY, (unsigned)off);
    } else if (s_slot_off >= 0 && off != s_slot_off) {
        s_slot_off = -2;
        host_log("*** case TLS à un autre décalage dans ce thread (0x%X) : accès lent", (unsigned)off);
    }

    TlsArray *a = *slot;
    if (a && a->magic != ARR_MAGIC) { host_log("*** case TLS 0x%X déjà occupée (0x%08X)", TLS_KEY, (unsigned)(uintptr_t)a); abort(); }
    if (!a || idx > a->n) {
        uintptr_t n = idx + 32;
        TlsArray *b = calloc(1, sizeof *b + n * sizeof(void *));
        if (!b) abort();
        b->magic = ARR_MAGIC;
        b->n = n;
        if (a) { memcpy(b->ptr, a->ptr, a->n * sizeof(void *)); free(a); }
        *slot = a = b;
    }
    void *p = a->ptr[idx - 1];
    if (!p) {
        size_t align = obj->align < sizeof(void *) ? sizeof(void *) : obj->align;
        p = memalign(align, obj->size ? obj->size : 1);
        if (!p) abort();
        if (obj->templ) memcpy(p, obj->templ, obj->size);
        else memset(p, 0, obj->size);
        a->ptr[idx - 1] = p;
    }
    return p;
}

void *__emutls_get_address(void *o) {
    EmutlsObject *obj = o;
    uintptr_t idx = obj->loc.offset;
    TlsArray *a = *tls_slot();
    if (__builtin_expect(idx != 0 && a != NULL && idx <= a->n, 1)) {
        void *p = a->ptr[idx - 1];
        if (__builtin_expect(p != NULL, 1)) return p;
    }
    return emutls_slow(obj);
}

void __emutls_register_common(void *o, unsigned int size, unsigned int align, void *templ) {
    EmutlsObject *obj = o;
    if (obj->size < size) { obj->size = size; obj->templ = NULL; }
    if (obj->align < align) obj->align = align;
    if (templ && size == obj->size) obj->templ = templ;
}
