/* kernel32 réécrit en C (couche portable ; sur pes5_pc.exe ces fonctions sont relayées
 * vers Windows : runtime/pc/host_win32.c). Tout ce que le démarrage du runtime C de
 * Visual C++ appelle avant WinMain (33 fonctions, mesuré sur PC), puis ce que WinMain
 * appelle : objets du noyau (mutex, événements, sémaphores), temps, chaînes, mémoire.
 * Les fichiers sont dans host_port_files.c.
 *
 * Page de code : Windows-1252 (celle du jeu sur un Windows d'Europe de l'Ouest). */
#include "host_port.h"

#include <strings.h>
#include <ctype.h>
static const char *port_strcasestr(const char *h, const char *n) {   /* not in newlib */
    size_t ln = strlen(n);
    for (; *h; h++) if (strncasecmp(h, n, ln) == 0) return h;
    return NULL;
}

char g_host_exe_path[260] = PORT_GAME_DIR "\\PMW2.exe";
char g_host_game_dir[260] = PORT_GAME_DIR;

#define S(p) ((char *)G2H(p))      /* adresse du jeu non nulle -> chaîne de l'hôte */

static uint32_t s_cmdline, s_env_a, s_env_w;
static __thread uint32_t s_last_error;

void host_port_set_last_error(uint32_t e) { s_last_error = e; }
uint32_t host_port_last_error(void) { return s_last_error; }

#define TRUE_ 1u
#define FALSE_ 0u
#define ERROR_INSUFFICIENT_BUFFER 122u
#define ERROR_INVALID_PARAMETER 87u

/* ===================== Windows-1252 ===================== */

static const uint16_t CP1252_80[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
};

static uint16_t cp_to_wide(uint8_t c) { return c >= 0x80 && c < 0xA0 ? CP1252_80[c - 0x80] : c; }

static int wide_to_cp(uint16_t w, uint8_t *out) {
    if (w < 0x80 || (w >= 0xA0 && w <= 0xFF)) { *out = (uint8_t)w; return 1; }
    for (int i = 0; i < 32; i++) if (CP1252_80[i] == w) { *out = (uint8_t)(0x80 + i); return 1; }
    return 0;
}

static uint16_t wide_lower(uint16_t w) {
    if ((w >= 'A' && w <= 'Z') || (w >= 0xC0 && w <= 0xDE && w != 0xD7)) return (uint16_t)(w + 0x20);
    switch (w) {
    case 0x152: return 0x153;
    case 0x160: return 0x161;
    case 0x17D: return 0x17E;
    case 0x178: return 0xFF;
    }
    return w;
}

static uint16_t wide_upper(uint16_t w) {
    if ((w >= 'a' && w <= 'z') || (w >= 0xE0 && w <= 0xFE && w != 0xF7)) return (uint16_t)(w - 0x20);
    switch (w) {
    case 0x153: return 0x152;
    case 0x161: return 0x160;
    case 0x17E: return 0x17D;
    case 0xFF: return 0x178;
    }
    return w;
}

/* Classes CT_CTYPE1 de GetStringType. */
enum { C1_UPPER = 1, C1_LOWER = 2, C1_DIGIT = 4, C1_SPACE = 8, C1_PUNCT = 0x10, C1_CNTRL = 0x20, C1_BLANK = 0x40,
       C1_XDIGIT = 0x80, C1_ALPHA = 0x100 };

static uint16_t ctype1(uint16_t w) {
    if (w == 0x20 || w == 0xA0) return C1_SPACE | C1_BLANK;
    if (w == 0x09) return C1_SPACE | C1_CNTRL | C1_BLANK;
    if (w >= 0x0A && w <= 0x0D) return C1_SPACE | C1_CNTRL;
    if (w < 0x20 || w == 0x7F || (w >= 0x80 && w < 0xA0)) return C1_CNTRL;
    if (w >= '0' && w <= '9') return C1_DIGIT | C1_XDIGIT;
    if (w >= 'A' && w <= 'Z') return C1_UPPER | C1_ALPHA | (w <= 'F' ? C1_XDIGIT : 0);
    if (w >= 'a' && w <= 'z') return C1_LOWER | C1_ALPHA | (w <= 'f' ? C1_XDIGIT : 0);
    if (w < 0x80) return C1_PUNCT;
    if (w == 0xAA || w == 0xB5 || w == 0xBA) return C1_LOWER | C1_ALPHA;
    if (w < 0xC0 || w == 0xD7 || w == 0xF7) return C1_PUNCT;
    if (w <= 0xDE) return C1_UPPER | C1_ALPHA;
    if (w <= 0xFF) return C1_LOWER | C1_ALPHA;
    if (w == 0x152 || w == 0x160 || w == 0x17D || w == 0x178) return C1_UPPER | C1_ALPHA;
    if (w == 0x153 || w == 0x161 || w == 0x17E || w == 0x192) return C1_LOWER | C1_ALPHA;
    return C1_PUNCT;
}

static uint32_t wlen(uint32_t p) { uint32_t n = 0; while (MEM16(p + 2u * n)) n++; return n; }

/* ===================== kernel32 : système ===================== */

static void w_GetVersionExA(void) {
    uint32_t p = ARG(0), size = MEM32(p);
    memset((char *)G2H(p) + 4, 0, size > 4 ? size - 4 : 0);
    MEM32(p + 4) = 5;                        /* Windows XP SP2 : l'époque du jeu */
    MEM32(p + 8) = 1;
    MEM32(p + 12) = 2600;
    MEM32(p + 16) = 2;                       /* VER_PLATFORM_WIN32_NT */
    strcpy((char *)G2H(p + 20), "Service Pack 2");
    if (size >= 156) { MEM16(p + 148) = 2; MEM8(p + 154) = 1; }
    STDCALL_RET(1, TRUE_);
}
static void w_GetVersion(void) { STDCALL_RET(0, 0x0A280105u); }   /* 5.1, build 2600 */

static void w_GetModuleHandleA(void) { STDCALL_RET(1, ARG(0) == 0 ? GUEST_IMAGE_BASE : 0x7E000000u); }

static void w_GetModuleFileNameA(void) {
    uint32_t buf = ARG(1), size = ARG(2);
    uint32_t n = (uint32_t)strlen(g_host_exe_path);
    if (size) {
        uint32_t c = n < size - 1 ? n : size - 1;
        memcpy(G2H(buf), g_host_exe_path, c);
        MEM8(buf + c) = 0;
        n = c;
    }
    STDCALL_RET(3, n);
}

static void w_GetCommandLineA(void) { STDCALL_RET(0, s_cmdline); }
static void w_GetEnvironmentStrings(void) { STDCALL_RET(0, s_env_a); }
static void w_GetEnvironmentStringsW(void) { STDCALL_RET(0, s_env_w); }
static void w_FreeEnvironmentStringsA(void) { STDCALL_RET(1, TRUE_); }
static void w_FreeEnvironmentStringsW(void) { STDCALL_RET(1, TRUE_); }
static void w_SetEnvironmentVariableA(void) { STDCALL_RET(2, TRUE_); }
static void w_GetEnvironmentVariableA(void) { STDCALL_RET(3, 0); }

static void w_GetStartupInfoA(void) {
    uint32_t p = ARG(0);
    memset(G2H(p), 0, 68);
    MEM32(p) = 68;
    STDCALL_RET(1, 0);
}

/* ===================== kernel32 : pages de code et régionalisation ===================== */

static void w_GetACP(void) { STDCALL_RET(0, 1252); }
static void w_GetOEMCP(void) { STDCALL_RET(0, 850); }
static void w_IsValidCodePage(void) { uint32_t c = ARG(0); STDCALL_RET(1, c == 1252 || c == 850 || c == 437 || c == 65001); }
static void w_GetCPInfo(void) {
    uint32_t p = ARG(1);
    memset(G2H(p), 0, 20);
    MEM32(p) = 1;                           /* MaxCharSize */
    MEM8(p + 4) = '?';                      /* DefaultChar */
    STDCALL_RET(2, TRUE_);
}

static void w_MultiByteToWideChar(void) {
    uint32_t src = ARG(2), dst = ARG(4);
    int32_t cb = (int32_t)ARG(3), cch = (int32_t)ARG(5);
    if (cb < 0) cb = (int32_t)strlen(S(src)) + 1;
    if (cch == 0) { STDCALL_RET(6, (uint32_t)cb); return; }
    if (cch < cb) { s_last_error = ERROR_INSUFFICIENT_BUFFER; STDCALL_RET(6, 0); return; }
    for (int32_t i = 0; i < cb; i++) MEM16(dst + 2u * (uint32_t)i) = cp_to_wide(MEM8(src + (uint32_t)i));
    STDCALL_RET(6, (uint32_t)cb);
}

static void w_WideCharToMultiByte(void) {
    uint32_t src = ARG(2), dst = ARG(4), defchar = ARG(6), useddef = ARG(7);
    int32_t cch = (int32_t)ARG(3), cb = (int32_t)ARG(5);
    if (cch < 0) cch = (int32_t)wlen(src) + 1;
    if (useddef) MEM32(useddef) = 0;
    if (cb == 0) { STDCALL_RET(8, (uint32_t)cch); return; }
    if (cb < cch) { s_last_error = ERROR_INSUFFICIENT_BUFFER; STDCALL_RET(8, 0); return; }
    for (int32_t i = 0; i < cch; i++) {
        uint8_t c;
        if (!wide_to_cp(MEM16(src + 2u * (uint32_t)i), &c)) {
            c = defchar ? MEM8(defchar) : '?';
            if (useddef) MEM32(useddef) = 1;
        }
        MEM8(dst + (uint32_t)i) = c;
    }
    STDCALL_RET(8, (uint32_t)cch);
}

static void w_GetStringTypeW(void) {
    uint32_t type = ARG(0), src = ARG(1), out = ARG(3);
    int32_t n = (int32_t)ARG(2);
    if (n < 0) n = (int32_t)wlen(src) + 1;
    for (int32_t i = 0; i < n; i++)
        MEM16(out + 2u * (uint32_t)i) = type == 1 ? ctype1(MEM16(src + 2u * (uint32_t)i)) : 0;
    STDCALL_RET(4, TRUE_);
}
static void w_GetStringTypeA(void) {
    uint32_t type = ARG(1), src = ARG(2), out = ARG(4);
    int32_t n = (int32_t)ARG(3);
    if (n < 0) n = (int32_t)strlen(S(src)) + 1;
    for (int32_t i = 0; i < n; i++)
        MEM16(out + 2u * (uint32_t)i) = type == 1 ? ctype1(cp_to_wide(MEM8(src + (uint32_t)i))) : 0;
    STDCALL_RET(5, TRUE_);
}

#define LCMAP_LOWERCASE 0x100u
#define LCMAP_UPPERCASE 0x200u
static uint16_t lcmap(uint32_t flags, uint16_t w) {
    if (flags & LCMAP_LOWERCASE) return wide_lower(w);
    if (flags & LCMAP_UPPERCASE) return wide_upper(w);
    return w;
}
static void w_LCMapStringW(void) {
    uint32_t flags = ARG(1), src = ARG(2), dst = ARG(4);
    int32_t n = (int32_t)ARG(3), cap = (int32_t)ARG(5);
    if (flags & 0x400u) { s_last_error = ERROR_INVALID_PARAMETER; STDCALL_RET(6, 0); return; }  /* LCMAP_SORTKEY */
    if (n < 0) n = (int32_t)wlen(src) + 1;
    if (cap == 0) { STDCALL_RET(6, (uint32_t)n); return; }
    if (cap < n) { s_last_error = ERROR_INSUFFICIENT_BUFFER; STDCALL_RET(6, 0); return; }
    for (int32_t i = 0; i < n; i++) MEM16(dst + 2u * (uint32_t)i) = lcmap(flags, MEM16(src + 2u * (uint32_t)i));
    STDCALL_RET(6, (uint32_t)n);
}
static void w_LCMapStringA(void) {
    uint32_t flags = ARG(1), src = ARG(2), dst = ARG(4);
    int32_t n = (int32_t)ARG(3), cap = (int32_t)ARG(5);
    if (flags & 0x400u) { s_last_error = ERROR_INVALID_PARAMETER; STDCALL_RET(6, 0); return; }
    if (n < 0) n = (int32_t)strlen(S(src)) + 1;
    if (cap == 0) { STDCALL_RET(6, (uint32_t)n); return; }
    if (cap < n) { s_last_error = ERROR_INSUFFICIENT_BUFFER; STDCALL_RET(6, 0); return; }
    for (int32_t i = 0; i < n; i++) {
        uint8_t c = MEM8(src + (uint32_t)i);
        if (!wide_to_cp(lcmap(flags, cp_to_wide(c)), &c)) c = MEM8(src + (uint32_t)i);
        MEM8(dst + (uint32_t)i) = c;
    }
    STDCALL_RET(6, (uint32_t)n);
}

static int compare_wide(uint32_t a, int32_t na, uint32_t b, int32_t nb, int wide, int nocase) {
    if (na < 0) na = (int32_t)(wide ? wlen(a) : strlen(S(a)));
    if (nb < 0) nb = (int32_t)(wide ? wlen(b) : strlen(S(b)));
    for (int32_t i = 0;; i++) {
        if (i == na || i == nb) return na == nb ? 2 : (na < nb ? 1 : 3);
        uint16_t x = wide ? MEM16(a + 2u * (uint32_t)i) : cp_to_wide(MEM8(a + (uint32_t)i));
        uint16_t y = wide ? MEM16(b + 2u * (uint32_t)i) : cp_to_wide(MEM8(b + (uint32_t)i));
        if (nocase) { x = wide_lower(x); y = wide_lower(y); }
        if (x != y) return x < y ? 1 : 3;
    }
}
static void w_CompareStringA(void) {
    STDCALL_RET(6, (uint32_t)compare_wide(ARG(2), (int32_t)ARG(3), ARG(4), (int32_t)ARG(5), 0, ARG(1) & 1u));
}
static void w_CompareStringW(void) {
    STDCALL_RET(6, (uint32_t)compare_wide(ARG(2), (int32_t)ARG(3), ARG(4), (int32_t)ARG(5), 1, ARG(1) & 1u));
}

static const char *locale_value(uint32_t type) {
    switch (type & 0xFFFFu) {
    /* Windows français (comme le PC de l'utilisateur : le jeu présélectionne sa langue) */
    case 0x0001: return "040c";            /* LOCALE_ILANGUAGE */
    case 0x0003: return "FRA";             /* LOCALE_SABBREVLANGNAME */
    case 0x0007: return "FRA";             /* LOCALE_SABBREVCTRYNAME */
    case 0x000B: return "850";             /* LOCALE_IDEFAULTCODEPAGE */
    case 0x000E: return ",";               /* LOCALE_SDECIMAL */
    case 0x000F: return " ";               /* LOCALE_STHOUSAND */
    case 0x1001: return "French";          /* LOCALE_SENGLANGUAGE */
    case 0x1002: return "France";          /* LOCALE_SENGCOUNTRY */
    case 0x1004: return "1252";            /* LOCALE_IDEFAULTANSICODEPAGE */
    }
    return NULL;
}
static void w_GetLocaleInfoA(void) {
    const char *v = locale_value(ARG(1));
    uint32_t buf = ARG(2), cap = ARG(3);
    if (!v) { s_last_error = ERROR_INVALID_PARAMETER; STDCALL_RET(4, 0); return; }
    uint32_t n = (uint32_t)strlen(v) + 1;
    if (cap) {
        if (cap < n) { s_last_error = ERROR_INSUFFICIENT_BUFFER; STDCALL_RET(4, 0); return; }
        memcpy(G2H(buf), v, n);
    }
    STDCALL_RET(4, n);
}
static void w_GetLocaleInfoW(void) {
    const char *v = locale_value(ARG(1));
    uint32_t buf = ARG(2), cap = ARG(3);
    if (!v) { s_last_error = ERROR_INVALID_PARAMETER; STDCALL_RET(4, 0); return; }
    uint32_t n = (uint32_t)strlen(v) + 1;
    if (cap) {
        if (cap < n) { s_last_error = ERROR_INSUFFICIENT_BUFFER; STDCALL_RET(4, 0); return; }
        for (uint32_t i = 0; i < n; i++) MEM16(buf + 2u * i) = (uint8_t)v[i];
    }
    STDCALL_RET(4, n);
}
static void w_GetUserDefaultLCID(void) { STDCALL_RET(0, 0x040Cu); }
static void w_GetSystemDefaultLCID(void) { STDCALL_RET(0, 0x040Cu); }
static void w_IsValidLocale(void) { STDCALL_RET(2, TRUE_); }
static void w_GetTimeZoneInformation(void) { memset(G2H(ARG(0)), 0, 172); STDCALL_RET(1, 0); }

/* ===================== kernel32 : mémoire ===================== */

#define HOST_HEAP_HANDLE 0x0F000000u
static void w_HeapCreate(void) { STDCALL_RET(3, HOST_HEAP_HANDLE); }
static void w_HeapDestroy(void) { STDCALL_RET(1, TRUE_); }
static void w_GetProcessHeap(void) { STDCALL_RET(0, HOST_HEAP_HANDLE); }
static void w_HeapAlloc(void) { STDCALL_RET(3, host_alloc(ARG(2), (ARG(1) & 0x8u) != 0)); }
static void w_HeapFree(void) { host_free(ARG(2)); STDCALL_RET(3, TRUE_); }
static void w_HeapSize(void) { STDCALL_RET(3, host_size(ARG(2))); }
static void w_HeapReAlloc(void) {
    uint32_t flags = ARG(1), p = ARG(2), size = ARG(3);
    if ((flags & 0x10u) && size > host_size(p)) { STDCALL_RET(4, 0); return; }   /* REALLOC_IN_PLACE_ONLY */
    STDCALL_RET(4, host_realloc(p, size, (flags & 0x8u) != 0));
}
static void w_VirtualAlloc(void) { STDCALL_RET(4, host_vmem_alloc(ARG(0), ARG(1), ARG(2))); }
static void w_VirtualFree(void) { STDCALL_RET(3, TRUE_); }
static void w_VirtualProtect(void) { if (ARG(3)) MEM32(ARG(3)) = 0x04; STDCALL_RET(4, TRUE_); }
static void w_VirtualQuery(void) {
    uint32_t a = ARG(0), buf = ARG(1);
    memset(G2H(buf), 0, 28);
    MEM32(buf + 0) = a & ~0xFFFu;
    MEM32(buf + 4) = a & ~0xFFFFu;
    MEM32(buf + 8) = 0x04;                  /* PAGE_READWRITE */
    MEM32(buf + 12) = 0x10000u;
    MEM32(buf + 16) = 0x1000u;              /* MEM_COMMIT */
    MEM32(buf + 20) = 0x04;
    MEM32(buf + 24) = 0x20000u;             /* MEM_PRIVATE */
    STDCALL_RET(3, 28);
}
static int guest_ptr_ok(uint32_t p) { return p >= GUEST_NULL_GUARD && p < GUEST_SPAN; }
static void w_IsBadReadPtr(void) { STDCALL_RET(2, !guest_ptr_ok(ARG(0))); }
static void w_IsBadWritePtr(void) { STDCALL_RET(2, !guest_ptr_ok(ARG(0))); }
static void w_IsBadCodePtr(void) { STDCALL_RET(1, !(ARG(0) >= g_xbox_code_lo && ARG(0) < g_xbox_code_hi)); }

/* ===================== kernel32 : threads et synchronisation ===================== */

#define TLS_SLOTS 64
static uint8_t s_tls_used[TLS_SLOTS];
static __thread uint32_t s_tls_val[TLS_SLOTS];
static HostLock *s_misc_lock;

static void w_TlsAlloc(void) {
    host_lock_enter(s_misc_lock);
    uint32_t r = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < TLS_SLOTS; i++) if (!s_tls_used[i]) { s_tls_used[i] = 1; r = i; break; }
    host_lock_leave(s_misc_lock);
    STDCALL_RET(0, r);
}
static void w_TlsFree(void) { if (ARG(0) < TLS_SLOTS) s_tls_used[ARG(0)] = 0; STDCALL_RET(1, TRUE_); }
static void w_TlsSetValue(void) {
    if (ARG(0) >= TLS_SLOTS) { STDCALL_RET(2, FALSE_); return; }
    s_tls_val[ARG(0)] = ARG(1);
    STDCALL_RET(2, TRUE_);
}
static void w_TlsGetValue(void) {
    if (ARG(0) >= TLS_SLOTS) { STDCALL_RET(1, 0); return; }
    s_last_error = 0;
    STDCALL_RET(1, s_tls_val[ARG(0)]);
}
static void w_GetLastError(void) { STDCALL_RET(0, s_last_error); }
static void w_SetLastError(void) { s_last_error = ARG(0); STDCALL_RET(1, 0); }
static void w_GetCurrentThreadId(void) { STDCALL_RET(0, host_os_thread_id()); }
static void w_GetCurrentProcessId(void) { STDCALL_RET(0, 0x1000u); }
static void w_GetCurrentProcess(void) { STDCALL_RET(0, 0xFFFFFFFFu); }
static void w_GetCurrentThread(void) { STDCALL_RET(0, 0xFFFFFFFEu); }

/* ===================== État des threads, pour le chien de garde =====================
 * Chaque thread qui exécute du code du jeu s'inscrit ici, et dit ce qu'il attend
 * (objet du noyau, section critique, Sleep, rappel de minuteur). Si plus aucune image
 * ne sort, le chien de garde (plus bas) l'écrit dans le journal. */
#define MAX_THR 32
typedef struct {
    uint32_t tid, start;
    const char *what;               /* NULL : exécute du code du jeu */
    uint32_t arg, since;            /* since : 0 si non mesuré */
    uint64_t cpu;                   /* temps de calcul au précédent passage du chien de garde */
} ThrState;
static ThrState s_thr[MAX_THR];
static volatile int s_nthr;
static __thread int s_thr_slot;     /* n° + 1 ; 0 : thread non inscrit */

void host_port_thread_register(uint32_t start) {
    int i = __atomic_fetch_add(&s_nthr, 1, __ATOMIC_SEQ_CST);
    if (i >= MAX_THR) return;
    s_thr[i].tid = host_os_thread_id();
    s_thr[i].start = start;
    s_thr[i].what = NULL;
    s_thr_slot = i + 1;
}
/* Temps passé à attendre par le thread principal (mesures par image, host_port_d3d8_dev.c). */
static uint64_t s_main_wait_ticks, s_main_wait_total;
static uint32_t s_main_waits;
/* Attente la plus longue depuis le dernier relevé (détail des images longues). */
static uint64_t s_wait_max;
static const char *s_wait_max_what;
static uint32_t s_wait_max_arg, s_wait_max_ret;
static void count_wait(uint64_t t0, const char *what, uint32_t arg) {
    if (s_thr_slot != 1) return;
    uint64_t d = host_os_perf_counter() - t0;
    s_main_wait_ticks += d;
    s_main_wait_total += d;
    s_main_waits++;
    if (d > s_wait_max) { s_wait_max = d; s_wait_max_what = what; s_wait_max_arg = arg; s_wait_max_ret = MEM32(g_esp); }
}
uint64_t host_port_wait_max(const char **what, uint32_t *arg, uint32_t *ret) {
    uint64_t m = s_wait_max;
    *what = s_wait_max_what ? s_wait_max_what : "-"; *arg = s_wait_max_arg; *ret = s_wait_max_ret;
    s_wait_max = 0;
    return m;
}
/* Diagnostic : PES5_TRACE_WAITS=<image>[,<image>…] (sur la Vita : le fichier attentes.txt du
 * dossier des données, mêmes nombres) journalise 40 attentes du thread principal à partir de
 * chaque image donnée : fonction, argument, durée réelle, adresse de retour dans le jeu. */
static uint32_t s_trace_from[8];
static int s_trace_n = -1, s_trace_i, s_trace_left;
static void trace_wait(const char *what, uint32_t a, uint32_t b, uint64_t t0) {
    if (s_thr_slot != 1) return;
    if (s_trace_n < 0) {
        char buf[128] = {0};
        const char *e = getenv("PES5_TRACE_WAITS");
        if (!e) {
            char path[512];
            host_os_data_path("attentes.txt", path, sizeof path);
            intptr_t f = host_os_open(path, HOST_OPEN_READ);
            if (f >= 0) { int32_t n = host_os_read(f, buf, sizeof buf - 1); host_os_close(f); if (n > 0) { buf[n] = 0; e = buf; } }
        }
        s_trace_n = 0;
        for (const char *q = e; q && *q && s_trace_n < 8;) {
            char *end;
            unsigned long v = strtoul(q, &end, 10);
            if (end == q) { q++; continue; }
            s_trace_from[s_trace_n++] = (uint32_t)v;
            q = end;
        }
    }
    uint32_t fr = host_frame_count();
    if (s_trace_left == 0 && s_trace_i < s_trace_n && fr >= s_trace_from[s_trace_i]) { s_trace_i++; s_trace_left = 40; }
    if (s_trace_left <= 0) return;
    s_trace_left--;
    host_log("  attente du thread principal (image %u) : %s(0x%X, %u) = %.2f ms, appelée depuis 0x%08X", fr, what, a, b,
             (double)(host_os_perf_counter() - t0) * 1000.0 / (double)host_os_perf_frequency(), MEM32(g_esp));
}
/* Total cumulé (non remis à zéro) : pour découper une image en phases. */
uint64_t host_port_wait_total(void) { return s_main_wait_total; }
void host_port_wait_stats(uint32_t *n, uint64_t *ticks) {
    *n = s_main_waits; *ticks = s_main_wait_ticks;
    s_main_waits = 0; s_main_wait_ticks = 0;
}

static void thr_state(const char *what, uint32_t arg, int timed) {
    int s = s_thr_slot;
    if (!s) return;
    ThrState *t = &s_thr[s - 1];
    t->arg = arg;
    t->since = timed ? host_os_ticks_ms() | 1u : 0;
    __atomic_store_n(&t->what, what, __ATOMIC_RELEASE);
}

/* Sections critiques du jeu (24 octets dans sa mémoire) : le champ DebugInfo contient
 * 0xC5000000 | n° d'un verrou récursif de l'hôte. */
#define MAX_CS 4096
static HostLock *s_cs[MAX_CS];
static uint32_t s_ncs;

static HostLock *cs_lock(uint32_t p, int create) {
    uint32_t v = MEM32(p);
    if ((v & 0xFF000000u) == 0xC5000000u && (v & 0xFFFFFFu) && (v & 0xFFFFFFu) <= s_ncs && !create)
        return s_cs[(v & 0xFFFFFFu) - 1];
    host_lock_enter(s_misc_lock);
    v = MEM32(p);
    if (create || (v & 0xFF000000u) != 0xC5000000u || !(v & 0xFFFFFFu) || (v & 0xFFFFFFu) > s_ncs) {
        if (s_ncs == MAX_CS) host_fatal("trop de sections critiques");
        s_cs[s_ncs++] = host_lock_create();
        memset(G2H(p), 0, 24);
        MEM32(p) = 0xC5000000u | s_ncs;
        MEM32(p + 4) = 0xFFFFFFFFu;         /* LockCount = -1 */
        v = MEM32(p);
    }
    HostLock *l = s_cs[(v & 0xFFFFFFu) - 1];
    host_lock_leave(s_misc_lock);
    return l;
}
static void w_InitializeCriticalSection(void) { cs_lock(ARG(0), 1); STDCALL_RET(1, 0); }
static void w_DeleteCriticalSection(void) { STDCALL_RET(1, 0); }
/* RecursionCount (+8) et OwningThread (+0x0C) sont tenus à jour comme sous Windows :
 * le chien de garde y lit qui tient une section critique attendue. */
static void w_EnterCriticalSection(void) {
    uint32_t p = ARG(0);
    HostLock *l = cs_lock(p, 0);
    if (!host_lock_try(l)) {                /* le plus souvent libre : pas de coût de suivi */
        thr_state("attend la section critique", p, 0);
        uint64_t t0 = host_os_perf_counter();
        host_lock_enter(l);
        count_wait(t0, "EnterCriticalSection", p);
        thr_state(NULL, 0, 0);
    }
    MEM32(p + 8) += 1;
    MEM32(p + 0x0C) = host_os_thread_id();
    STDCALL_RET(1, 0);
}
static void w_LeaveCriticalSection(void) {
    uint32_t p = ARG(0);
    HostLock *l = cs_lock(p, 0);
    if (MEM32(p + 8) && --MEM32(p + 8) == 0) MEM32(p + 0x0C) = 0;
    host_lock_leave(l);
    STDCALL_RET(1, 0);
}

static void w_InterlockedIncrement(void) {
    STDCALL_RET(1, __atomic_add_fetch((uint32_t *)G2H(ARG(0)), 1u, __ATOMIC_SEQ_CST));
}
static void w_InterlockedDecrement(void) {
    STDCALL_RET(1, __atomic_sub_fetch((uint32_t *)G2H(ARG(0)), 1u, __ATOMIC_SEQ_CST));
}
static void w_InterlockedExchange(void) {
    STDCALL_RET(2, __atomic_exchange_n((uint32_t *)G2H(ARG(0)), ARG(1), __ATOMIC_SEQ_CST));
}
static void w_Sleep(void) {
    thr_state("Sleep", ARG(0), ARG(0) != 0);
    uint64_t t0 = host_os_perf_counter();
    host_os_sleep_ms(ARG(0));
    if (ARG(0)) count_wait(t0, "Sleep", ARG(0));
    trace_wait("Sleep", ARG(0), 0, t0);
    thr_state(NULL, 0, 0);
    STDCALL_RET(1, 0);
}
static void w_SetPriorityClass(void) { STDCALL_RET(2, TRUE_); }
static void w_SetThreadPriority(void) { STDCALL_RET(2, TRUE_); }
static void w_GetThreadPriority(void) { STDCALL_RET(1, 0); }

/* ===================== kernel32 : objets du noyau =====================
 * Mutex, événements et sémaphores du jeu, dans une table de l'hôte. L'attente se fait
 * par sondage (1 ms) : simple et portable ; à affiner si le profilage le demande.
 * Poignées : 0x00200000 + n° d'objet * 4. */
enum { OBJ_FREE, OBJ_MUTEX, OBJ_EVENT, OBJ_SEMAPHORE, OBJ_THREAD };
#define MAX_OBJ 1024
/* Événements : `pulse` compte les PulseEvent, `waiters` les threads en attente ; pour
 * un événement à remise à zéro automatique, `tokens` dit combien de ces threads une
 * impulsion peut encore libérer (un seul, comme sous Windows). */
static struct {
    int type, manual;
    int32_t count, max;
    uint32_t owner, recursion;
    uint32_t pulse;
    int32_t waiters, tokens;
} s_obj[MAX_OBJ];
#define OBJ_BASE 0x00200000u
#define WAIT_OBJECT_0_ 0u
#define WAIT_TIMEOUT_ 0x102u
#define WAIT_FAILED_ 0xFFFFFFFFu
#define MAX_WAIT_OBJECTS 64

static uint32_t obj_new(int type, int manual, int32_t count, int32_t max) {
    host_lock_enter(s_misc_lock);
    for (uint32_t i = 1; i < MAX_OBJ; i++)
        if (s_obj[i].type == OBJ_FREE) {
            memset(&s_obj[i], 0, sizeof s_obj[i]);
            s_obj[i].type = type; s_obj[i].manual = manual; s_obj[i].count = count; s_obj[i].max = max;
            host_lock_leave(s_misc_lock);
            return OBJ_BASE + 4u * i;
        }
    host_lock_leave(s_misc_lock);
    host_fatal("trop d'objets du noyau");
}
static int obj_index(uint32_t h) {
    if (h < OBJ_BASE + 4u || h >= OBJ_BASE + 4u * MAX_OBJ || (h & 3u)) return -1;
    uint32_t i = (h - OBJ_BASE) / 4u;
    return s_obj[i].type == OBJ_FREE ? -1 : (int)i;
}
int host_port_is_kernel_object(uint32_t h) { return obj_index(h) >= 0; }
void host_port_signal_event(uint32_t h) {
    int i = obj_index(h);
    if (i >= 0 && s_obj[i].type == OBJ_EVENT) { s_obj[i].count = 1; host_os_wake_all(); }
}
/* PulseEvent : libère les threads qui attendent à cet instant (tous, ou un seul pour
 * un événement automatique), puis l'événement reste non signalé. Sans attente en
 * cours, il ne se passe rien. Le traiter comme SetEvent laissait un événement manuel
 * signalé pour toujours : les threads du son de PES5 tournaient alors à vide. */
void host_port_pulse_event(uint32_t h) {
    int i = obj_index(h);
    if (i < 0 || s_obj[i].type != OBJ_EVENT) return;
    host_lock_enter(s_misc_lock);
    s_obj[i].pulse++;
    s_obj[i].tokens = !s_obj[i].manual && s_obj[i].waiters > 0;
    s_obj[i].count = 0;
    host_lock_leave(s_misc_lock);
    host_os_wake_all();
}
void host_port_close_kernel_object(uint32_t h) {
    int i = obj_index(h);
    if (i >= 0) s_obj[i].type = OBJ_FREE;
}

/* L'objet peut-il être pris (verrou tenu) ? pulsed : une impulsion est arrivée depuis
 * le début de l'attente. */
static int obj_ready(int i, uint32_t tid, int pulsed) {
    switch (s_obj[i].type) {
    case OBJ_MUTEX: return !s_obj[i].recursion || s_obj[i].owner == tid;
    case OBJ_EVENT: return s_obj[i].count > 0 || (pulsed && (s_obj[i].manual || s_obj[i].tokens > 0));
    case OBJ_SEMAPHORE: return s_obj[i].count > 0;
    case OBJ_THREAD: return s_obj[i].count != 0;              /* signalé une fois le thread terminé */
    }
    return 0;
}
static void obj_take(int i, uint32_t tid, int pulsed) {
    switch (s_obj[i].type) {
    case OBJ_MUTEX: s_obj[i].owner = tid; s_obj[i].recursion++; break;
    case OBJ_EVENT:
        if (s_obj[i].count > 0) { if (!s_obj[i].manual) s_obj[i].count = 0; }
        else if (pulsed && !s_obj[i].manual) s_obj[i].tokens--;
        break;
    case OBJ_SEMAPHORE: s_obj[i].count--; break;
    }
}

#define WAIT_NOT_YET_ 0xFFFFFFFEu
/* Un essai de prise : WAIT_OBJECT_0_ + k, WAIT_FAILED_ ou WAIT_NOT_YET_. seen : n° des
 * impulsions de chaque objet au début de l'attente (NULL au premier essai). */
static uint32_t wait_try(uint32_t n, uint32_t handles, int all, uint32_t tid, const uint32_t *seen) {
    uint32_t r = WAIT_NOT_YET_;
    host_lock_enter(s_misc_lock);
    int ok = all;
    for (uint32_t k = 0; k < n && r == WAIT_NOT_YET_; k++) {
        int i = obj_index(MEM32(handles + 4u * k));
        if (i < 0) { r = WAIT_FAILED_; break; }
        int pulsed = seen && s_obj[i].type == OBJ_EVENT && s_obj[i].pulse != seen[k];
        int ready = obj_ready(i, tid, pulsed);
        if (all) ok = ok && ready;
        else if (ready) { obj_take(i, tid, pulsed); r = WAIT_OBJECT_0_ + k; }
    }
    if (all && ok && r == WAIT_NOT_YET_) {
        for (uint32_t k = 0; k < n; k++) {
            int i = obj_index(MEM32(handles + 4u * k));
            obj_take(i, tid, seen && s_obj[i].type == OBJ_EVENT && s_obj[i].pulse != seen[k]);
        }
        r = WAIT_OBJECT_0_;
    }
    host_lock_leave(s_misc_lock);
    return r;
}

/* Inscrit (+1) ou retire (-1) le thread comme attendant chacun des événements. */
static void wait_register(uint32_t n, uint32_t handles, uint32_t *seen, int delta) {
    host_lock_enter(s_misc_lock);
    for (uint32_t k = 0; k < n; k++) {
        int i = obj_index(MEM32(handles + 4u * k));
        if (i < 0 || s_obj[i].type != OBJ_EVENT) { if (delta > 0) seen[k] = 0; continue; }
        if (delta > 0) seen[k] = s_obj[i].pulse;
        s_obj[i].waiters += delta;
    }
    host_lock_leave(s_misc_lock);
}

static uint32_t wait_objects(uint32_t n, uint32_t handles, int all, uint32_t timeout) {
    uint32_t tid = host_os_thread_id();
    if (n > MAX_WAIT_OBJECTS) return WAIT_FAILED_;
    uint32_t r = wait_try(n, handles, all, tid, NULL);
    if (r != WAIT_NOT_YET_) return r;
    if (timeout == 0) return WAIT_TIMEOUT_;
    uint32_t start = host_os_ticks_ms(), seen[MAX_WAIT_OBJECTS];
    wait_register(n, handles, seen, 1);
    thr_state(n == 1 ? "attend l'objet" : all ? "attend tous les objets dont" : "attend un des objets dont",
              n ? MEM32(handles) : 0, 1);
    uint64_t t0 = host_os_perf_counter();
    for (;;) {
        uint32_t gen = host_os_wake_gen();
        r = wait_try(n, handles, all, tid, seen);
        if (r != WAIT_NOT_YET_) break;
        uint32_t spent = host_os_ticks_ms() - start;
        if (timeout != 0xFFFFFFFFu && spent >= timeout) { r = WAIT_TIMEOUT_; break; }
        uint32_t left = timeout == 0xFFFFFFFFu ? 50u : timeout - spent;
        host_os_wait_wake(gen, left > 50u ? 50u : left ? left : 1u);
    }
    count_wait(t0, n == 1 ? "WaitForSingleObject" : "WaitForMultipleObjects", n ? MEM32(handles) : 0);
    trace_wait(n == 1 ? "WaitForSingleObject" : "WaitForMultipleObjects", n ? MEM32(handles) : 0, timeout, t0);
    wait_register(n, handles, seen, -1);
    thr_state(NULL, 0, 0);
    return r;
}

/* Pour MsgWaitForMultipleObjects (host_port_user32.c). */
uint32_t host_port_wait(uint32_t n, uint32_t handles, int all, uint32_t timeout) {
    return wait_objects(n, handles, all, timeout);
}

static void w_CreateMutexA(void) {
    uint32_t h = obj_new(OBJ_MUTEX, 0, 0, 0);
    if (ARG(1)) { int i = obj_index(h); s_obj[i].owner = host_os_thread_id(); s_obj[i].recursion = 1; }
    s_last_error = 0;                       /* jamais ERROR_ALREADY_EXISTS : une seule instance */
    STDCALL_RET(3, h);
}
static void w_ReleaseMutex(void) {
    int i = obj_index(ARG(0));
    host_lock_enter(s_misc_lock);
    int ok = i >= 0 && s_obj[i].recursion && s_obj[i].owner == host_os_thread_id();
    if (ok && --s_obj[i].recursion == 0) s_obj[i].owner = 0;
    host_lock_leave(s_misc_lock);
    if (ok) host_os_wake_all();
    STDCALL_RET(1, ok ? TRUE_ : FALSE_);
}
static void w_CreateEventA(void) { STDCALL_RET(4, obj_new(OBJ_EVENT, (int)ARG(1), ARG(2) ? 1 : 0, 1)); }
static void w_SetEvent(void) {
    int i = obj_index(ARG(0));
    if (i >= 0) { s_obj[i].count = 1; host_os_wake_all(); }
    STDCALL_RET(1, i >= 0 ? TRUE_ : FALSE_);
}
static void w_ResetEvent(void) {
    int i = obj_index(ARG(0));
    if (i >= 0) s_obj[i].count = 0;
    STDCALL_RET(1, i >= 0 ? TRUE_ : FALSE_);
}
static void w_PulseEvent(void) {
    host_port_pulse_event(ARG(0));
    STDCALL_RET(1, obj_index(ARG(0)) >= 0 ? TRUE_ : FALSE_);
}
static void w_CreateSemaphoreA(void) { STDCALL_RET(4, obj_new(OBJ_SEMAPHORE, 0, (int32_t)ARG(1), (int32_t)ARG(2))); }
static void w_ReleaseSemaphore(void) {
    int i = obj_index(ARG(0));
    host_lock_enter(s_misc_lock);
    if (i >= 0 && ARG(2)) MEM32(ARG(2)) = (uint32_t)s_obj[i].count;
    int ok = i >= 0 && s_obj[i].count + (int32_t)ARG(1) <= s_obj[i].max;
    if (ok) s_obj[i].count += (int32_t)ARG(1);
    host_lock_leave(s_misc_lock);
    if (ok) host_os_wake_all();
    STDCALL_RET(3, ok ? TRUE_ : FALSE_);
}
static void w_WaitForSingleObject(void) {
    uint32_t h = ARG(0);
    if (h >= 0xFFFFFFF0u) { STDCALL_RET(2, WAIT_OBJECT_0_); return; }   /* pseudo-poignées */
    uint32_t tmp = host_alloc(4, 0);
    MEM32(tmp) = h;
    uint32_t r = wait_objects(1, tmp, 0, ARG(1));
    host_free(tmp);
    STDCALL_RET(2, r);
}
static void w_WaitForMultipleObjects(void) { STDCALL_RET(4, wait_objects(ARG(0), ARG(1), (int)ARG(2), ARG(3))); }

/* ===================== kernel32 : threads du jeu =====================
 * Un thread du jeu = un thread de l'hôte, avec une pile x86 et un faux TEB dans la
 * mémoire du jeu (les registres x86 sont des variables propres à chaque thread). La
 * poignée est un objet du noyau, signalé à la fin du thread. ExitThread revient au
 * début du thread par longjmp. */
#include <setjmp.h>

typedef struct { uint32_t start, param, stack_hi, teb, handle; } GuestThread;
static __thread jmp_buf *s_thread_exit;
static __thread int s_self_obj;     /* objet « thread » du thread courant (0 : thread principal) */
static volatile uint32_t s_thread_count;

static uint32_t new_teb(uint32_t lo, uint32_t hi) {
    uint32_t teb = host_alloc(0x1000, 1);
    MEM32(teb + 0x00) = 0xFFFFFFFFu;
    MEM32(teb + 0x04) = hi;
    MEM32(teb + 0x08) = lo;
    MEM32(teb + 0x18) = teb;
    MEM32(teb + 0x20) = 0x1000u;
    MEM32(teb + 0x24) = host_os_thread_id();
    MEM32(teb + 0x30) = GUEST_PEB;
    return teb;
}

static void reset_cpu(uint32_t teb, uint32_t esp) {
    MEM32(teb + 0x24) = host_os_thread_id();
    g_fs_base = teb;
    g_eax = g_ebx = g_ecx = g_edx = g_esi = g_edi = 0;
    g_ebp = g_seh_ebp = 0;
    g_df = 0; g_fp_top = 0; g_fp_control_word = 0x027F; g_mxcsr = 0x1F80; g_fp_cc = 0x4000;
    g_esp = esp;
}

static void guest_thread_main(void *arg) {
    GuestThread t = *(GuestThread *)arg;
    free(arg);
    int i = obj_index(t.handle);
    s_self_obj = i > 0 ? i : 0;
    host_port_thread_register(t.start);
    if (i >= 0 && s_obj[i].manual) {
        thr_state("créé suspendu, attend ResumeThread", t.handle, 1);
        for (uint32_t g = host_os_wake_gen(); s_obj[i].manual; g = host_os_wake_gen())
            if (s_obj[i].manual) host_os_wait_wake(g, 50);
        thr_state(NULL, 0, 0);
    }
    reset_cpu(t.teb, t.stack_hi - 64u);
    g_esp -= 4; MEM32(g_esp) = t.param;
    g_esp -= 4; MEM32(g_esp) = 0xFFFFFFF0u;                     /* adresse de retour sentinelle */
    recomp_func_t f = recomp_lookup(t.start);
    if (!f) { host_record_missing_code(t.start); host_fatal("thread du jeu : pas de fonction traduite à 0x%08X", t.start); }
    host_log("  thread du jeu démarré : fonction 0x%08X (thread hôte %u)", t.start, host_os_thread_id());
    jmp_buf exit_buf;
    s_thread_exit = &exit_buf;
    if (setjmp(exit_buf) == 0) f();
    host_log("  thread du jeu 0x%08X terminé (code %u)", t.start, g_eax);
    thr_state("terminé", 0, 0);
    if (i >= 0) { s_obj[i].max = (int32_t)g_eax; s_obj[i].count = 1; host_os_wake_all(); }
}

static void w_CreateThread(void) {
    uint32_t size = ARG(1) ? ARG(1) : 0x100000u;
    if (size < 0x40000u) size = 0x40000u;
    size = (size + 0xFFFFu) & ~0xFFFFu;
    GuestThread *t = malloc(sizeof *t);
    t->start = ARG(2);
    t->param = ARG(3);
    uint32_t lo = host_vmem_alloc(0, size, 0);
    if (!lo) host_fatal("plus de place pour la pile d'un thread du jeu");
    t->stack_hi = lo + size;
    t->teb = new_teb(lo, lo + size);
    t->handle = obj_new(OBJ_THREAD, (ARG(4) & 0x4u) != 0 /* CREATE_SUSPENDED : porte fermée */, 0, 0);
    uint32_t tid = 0x2000u + __atomic_add_fetch(&s_thread_count, 1u, __ATOMIC_SEQ_CST);
    if (ARG(5)) MEM32(ARG(5)) = tid;
    uint32_t h = t->handle;
    host_log("  CreateThread(fonction 0x%08X, paramètre 0x%08X%s)", ARG(2), ARG(3), (ARG(4) & 0x4u) ? ", suspendu" : "");
    if (!host_os_thread_create(guest_thread_main, t, HOST_THREAD_STACK)) host_fatal("impossible de créer un thread de l'hôte");
    STDCALL_RET(6, h);
}
static void w_ExitThread(void) {
    host_log("  ExitThread(%u)", ARG(0));
    g_eax = ARG(0);
    if (s_thread_exit) longjmp(*s_thread_exit, 1);
    host_fatal("ExitThread hors d'un thread du jeu");
}
/* Suspension : le champ `manual` d'un objet thread est son compteur de suspension
 * (1 à la création avec CREATE_SUSPENDED). Les threads du son de PES5 (sub_00872A60)
 * se suspendent eux-mêmes après chaque tour de travail et le minuteur multimédia les
 * relance par ResumeThread. Ignorer SuspendThread les faisait tourner à vide, un cœur
 * entier chacun : la Vita n'en a que trois. Suspendre un AUTRE thread (à n'importe quel
 * endroit de son code) n'est pas possible proprement : compté, mais sans effet. */
static int thread_obj(uint32_t h) {
    int i = h == 0xFFFFFFFEu ? s_self_obj : obj_index(h);
    return i > 0 && s_obj[i].type == OBJ_THREAD ? i : -1;
}
static void w_ResumeThread(void) {
    int i = thread_obj(ARG(0));
    if (i < 0) { STDCALL_RET(1, 0xFFFFFFFFu); return; }
    host_lock_enter(s_misc_lock);
    uint32_t was = (uint32_t)s_obj[i].manual;
    if (s_obj[i].manual > 0) s_obj[i].manual--;
    host_lock_leave(s_misc_lock);
    host_os_wake_all();
    STDCALL_RET(1, was);
}
static void w_SuspendThread(void) {
    uint32_t h = ARG(0);
    int i = thread_obj(h);
    if (i < 0) { STDCALL_RET(1, 0xFFFFFFFFu); return; }
    host_lock_enter(s_misc_lock);
    uint32_t was = (uint32_t)s_obj[i].manual;
    if (s_obj[i].manual < 127) s_obj[i].manual++;
    host_lock_leave(s_misc_lock);
    if (i == s_self_obj) {
        thr_state("suspendu, attend ResumeThread", OBJ_BASE + 4u * (uint32_t)i, 1);
        for (uint32_t g = host_os_wake_gen(); s_obj[i].manual > 0; g = host_os_wake_gen())
            if (s_obj[i].manual > 0) host_os_wait_wake(g, 50);
        thr_state(NULL, 0, 0);
    } else {
        static int warned;
        if (!warned++) host_log("  SuspendThread d'un autre thread : compté, mais le thread continue");
    }
    STDCALL_RET(1, was);
}
static void w_GetExitCodeThread(void) {
    int i = obj_index(ARG(0));
    if (i < 0 || s_obj[i].type != OBJ_THREAD) { STDCALL_RET(2, FALSE_); return; }
    MEM32(ARG(1)) = s_obj[i].count ? (uint32_t)s_obj[i].max : 259u;   /* STILL_ACTIVE */
    STDCALL_RET(2, TRUE_);
}
static void w_SetThreadAffinityMask(void) { STDCALL_RET(2, 1); }
static void w_SetThreadPriorityBoost(void) { STDCALL_RET(2, TRUE_); }

/* Thread de l'hôte qui rappelle du code du jeu (minuteur…) : contexte x86 au premier rappel. */
void host_ensure_guest_context(void) {
    if (g_fs_base) return;
    uint32_t size = 0x40000u;
    uint32_t lo = host_vmem_alloc(0, size, 0);
    if (!lo) host_fatal("plus de place pour la pile d'un thread de rappel");
    reset_cpu(new_teb(lo, lo + size), lo + size - 64u);
    host_log("  contexte x86 créé pour le thread hôte %u (rappel)", host_os_thread_id());
}

/* ===================== winmm : minuteurs multimédia =====================
 * Comme sous Windows, un seul thread de minuteurs exécute tous les rappels, l'un après
 * l'autre (le jeu enchaîne beaucoup de minuteurs « à un coup »). Identifiants :
 * 0x100 + n° d'emplacement + 0x10000 * génération (jamais deux fois le même). */
#define MAX_TIMERS 32
static struct { int used; uint32_t due, delay, proc, user, flags, id; } s_timer[MAX_TIMERS];
static int s_timer_service;
static uint32_t s_timer_gen;

static void timer_service(void *arg) {
    (void)arg;
    host_ensure_guest_context();
    host_port_thread_register(0xFFFFFFFFu);
    for (;;) {
        thr_state("attend le prochain minuteur", 0, 0);
        host_os_sleep_ms(1);
        thr_state(NULL, 0, 0);
        for (int k = 0; k < MAX_TIMERS; k++) {
            host_lock_enter(s_misc_lock);
            int fire = s_timer[k].used && (int32_t)(host_os_ticks_ms() - s_timer[k].due) >= 0;
            uint32_t proc = s_timer[k].proc, user = s_timer[k].user, flags = s_timer[k].flags, id = s_timer[k].id;
            if (fire) {
                if (flags & 1u) s_timer[k].due += s_timer[k].delay ? s_timer[k].delay : 1;   /* TIME_PERIODIC */
                else s_timer[k].used = 0;
            }
            host_lock_leave(s_misc_lock);
            if (!fire) continue;
            if (flags & 0x30u) {                                 /* TIME_CALLBACK_EVENT_SET / PULSE */
                if (flags & 0x20u) host_port_pulse_event(proc);
                else host_port_signal_event(proc);
            } else {
                uint32_t args[5] = { id, 0, user, 0, 0 };
                thr_state("exécute le rappel de minuteur", proc, 1);
                host_call_guest(proc, 5, args);
                thr_state(NULL, 0, 0);
            }
        }
    }
}
static void w_timeSetEvent(void) {
    host_lock_enter(s_misc_lock);
    int k = 0;
    while (k < MAX_TIMERS && s_timer[k].used) k++;
    if (k == MAX_TIMERS) host_fatal("trop de minuteurs multimédia");
    s_timer[k].used = 1;
    s_timer[k].delay = ARG(0); s_timer[k].proc = ARG(2); s_timer[k].user = ARG(3); s_timer[k].flags = ARG(4);
    s_timer[k].due = host_os_ticks_ms() + ARG(0);
    s_timer[k].id = 0x100u + (uint32_t)k + 0x10000u * (++s_timer_gen & 0x7FFFu);
    uint32_t id = s_timer[k].id;
    int start = !s_timer_service;
    s_timer_service = 1;
    host_lock_leave(s_misc_lock);
    static int logged;
    if (logged++ < 8) host_log("  timeSetEvent(%u ms, rappel 0x%08X, drapeaux 0x%X) -> minuteur 0x%X%s", ARG(0), ARG(2),
                               ARG(4), id, logged == 8 ? " (suivants non journalisés)" : "");
    if (start && !host_os_thread_create(timer_service, NULL, HOST_THREAD_STACK)) host_fatal("impossible de créer le thread des minuteurs");
    STDCALL_RET(5, id);
}
static void w_timeKillEvent(void) {
    uint32_t k = (ARG(0) & 0xFFFFu) - 0x100u;
    host_lock_enter(s_misc_lock);
    if (k < MAX_TIMERS && s_timer[k].id == ARG(0)) s_timer[k].used = 0;
    host_lock_leave(s_misc_lock);
    STDCALL_RET(1, 0);
}

/* ===================== kernel32 : temps ===================== */

static void w_GetSystemTimeAsFileTime(void) {
    uint64_t ft = host_os_filetime_now();
    MEM32(ARG(0)) = (uint32_t)ft;
    MEM32(ARG(0) + 4) = (uint32_t)(ft >> 32);
    STDCALL_RET(1, 0);
}
static void put_systemtime(uint32_t p) {
    HostTime t;
    host_os_local_time(&t);
    MEM16(p + 0) = t.year; MEM16(p + 2) = t.month; MEM16(p + 4) = t.dow; MEM16(p + 6) = t.day;
    MEM16(p + 8) = t.hour; MEM16(p + 10) = t.minute; MEM16(p + 12) = t.second; MEM16(p + 14) = t.ms;
}
static void w_GetLocalTime(void) { put_systemtime(ARG(0)); STDCALL_RET(1, 0); }
static void w_GetSystemTime(void) { put_systemtime(ARG(0)); STDCALL_RET(1, 0); }
static void w_FileTimeToSystemTime(void) {
    /* Jours depuis 1601 -> date grégorienne (algorithme civil). */
    uint64_t ft = (uint64_t)MEM32(ARG(0) + 4) << 32 | MEM32(ARG(0));
    uint64_t ms_total = ft / 10000u;
    uint32_t ms = (uint32_t)(ms_total % 1000u), secs_day = (uint32_t)((ms_total / 1000u) % 86400u);
    int64_t days = (int64_t)(ms_total / 86400000u) - 134774;        /* -> jours depuis 1970 */
    int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    uint32_t d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    int64_t y = (int64_t)yoe + era * 400 + (m <= 2);
    uint32_t p = ARG(1);
    MEM16(p + 0) = (uint16_t)y; MEM16(p + 2) = (uint16_t)m; MEM16(p + 4) = (uint16_t)((days % 7 + 11) % 7);
    MEM16(p + 6) = (uint16_t)d; MEM16(p + 8) = (uint16_t)(secs_day / 3600); MEM16(p + 10) = (uint16_t)(secs_day / 60 % 60);
    MEM16(p + 12) = (uint16_t)(secs_day % 60); MEM16(p + 14) = (uint16_t)ms;
    STDCALL_RET(2, TRUE_);
}
/* Test build: PMW2_STEP_US=16667 gives the game a clock that advances by that much per frame, so that two
 * runs with the same input show the same pictures. Each read adds 1 us: a wait on the clock still ends. */
uint32_t host_frame_count(void);
#if defined(__vita__) && !defined(PMW2_TEST)
#define guest_step_us() 0u
#else
static uint64_t guest_step_us(void) {
    static int step = -1;
    static volatile uint32_t reads;
    if (step < 0) { const char *e = getenv("PMW2_STEP_US"); step = e ? atoi(e) : 0; }
    if (!step) return 0;
    return 1000000u + (uint64_t)host_frame_count() * (uint32_t)step + __sync_add_and_fetch(&reads, 1);
}
#endif
static uint32_t guest_ticks_ms(void) {
    uint64_t us = guest_step_us();
    return us ? (uint32_t)(us / 1000u) : host_os_ticks_ms();
}
static void w_QueryPerformanceCounter(void) {
    uint64_t us = guest_step_us(), v = us ? us * host_os_perf_frequency() / 1000000u : host_os_perf_counter();
    MEM32(ARG(0)) = (uint32_t)v;
    MEM32(ARG(0) + 4) = (uint32_t)(v >> 32);
    STDCALL_RET(1, TRUE_);
}
static void w_QueryPerformanceFrequency(void) {
    uint64_t v = host_os_perf_frequency();
    MEM32(ARG(0)) = (uint32_t)v;
    MEM32(ARG(0) + 4) = (uint32_t)(v >> 32);
    STDCALL_RET(1, TRUE_);
}
static void w_GetTickCount(void) { STDCALL_RET(0, guest_ticks_ms()); }
static void w_timeGetTime(void) { STDCALL_RET(0, guest_ticks_ms()); }
static void w_timeBeginPeriod(void) { STDCALL_RET(1, 0); }
static void w_timeEndPeriod(void) { STDCALL_RET(1, 0); }

/* ===================== kernel32 : processeur ===================== */

static void w_IsProcessorFeaturePresent(void) {
    uint32_t f = ARG(0);
    /* Cohérent avec xbox_Cpuid : MMX (3) et SSE (6) oui, RDTSC (8) oui ; SSE2 et 3DNow! non. */
    STDCALL_RET(1, (f == 3 || f == 6 || f == 8) ? TRUE_ : FALSE_);
}
static void w_GetSystemInfo(void) {
    uint32_t p = ARG(0);
    memset(G2H(p), 0, 36);
    MEM32(p + 4) = 4096;
    MEM32(p + 8) = GUEST_NULL_GUARD;
    MEM32(p + 12) = GUEST_SPAN - 1;
    MEM32(p + 16) = 1;
    MEM32(p + 20) = 1;
    MEM32(p + 24) = 586;                    /* PROCESSOR_INTEL_PENTIUM */
    MEM32(p + 28) = 0x10000;
    MEM16(p + 32) = 6;
    STDCALL_RET(1, 0);
}

/* ===================== kernel32 : chaînes ===================== */

static void w_lstrlenA(void) { STDCALL_RET(1, ARG(0) ? strlen(S(ARG(0))) : 0); }
static void w_lstrcpyA(void) { strcpy(S(ARG(0)), S(ARG(1))); STDCALL_RET(2, ARG(0)); }
static void w_lstrcatA(void) { strcat(S(ARG(0)), S(ARG(1))); STDCALL_RET(2, ARG(0)); }
static void w_lstrcmpiA(void) { STDCALL_RET(2, (uint32_t)strcasecmp(S(ARG(0)), S(ARG(1)))); }
static void w_lstrcmpA(void) { STDCALL_RET(2, (uint32_t)strcmp(S(ARG(0)), S(ARG(1)))); }

/* ===================== kernel32 : modules et fin de programme ===================== */

static void w_LoadLibraryA(void) { host_log("  LoadLibraryA(\"%s\") -> poignée factice", S(ARG(0))); STDCALL_RET(1, 0x7E000000u); }
static void w_FreeLibrary(void) { STDCALL_RET(1, TRUE_); }
static void w_GetProcAddress(void) {
    uint32_t name = ARG(1);
    if (name < 0x10000u) { host_log("  GetProcAddress(ordinal %u) -> 0", name); STDCALL_RET(2, 0); return; }
    uint32_t synth = host_synth_for_name(S(name));
    host_log("  GetProcAddress(\"%s\") -> 0x%08X", S(name), synth);
    STDCALL_RET(2, synth);
}
static void w_ExitProcess(void) {
    host_log("ExitProcess(%u) appelé par le jeu", ARG(0));
    host_dump_state();
    host_os_exit((int)ARG(0));
}
static void w_TerminateProcess(void) { host_log("TerminateProcess(code %u)", ARG(1)); host_os_exit((int)ARG(1)); }
static void w_FatalAppExitA(void) { host_fatal("FatalAppExitA : %s", S(ARG(1))); }
static void w_DebugBreak(void) { host_fatal("DebugBreak appelé par le jeu"); }
static int s_guest_chatty_log;

static int routine_guest_message(const char *text) {
    return strncmp(text, "pos change", 10) == 0 ||
           strncmp(text, "PCommitSet", 10) == 0 ||
           strncmp(text, "play snd=", 9) == 0 ||
           strncmp(text, "Sound SND_", 10) == 0 ||
           strncmp(text, "active2DsoundCount-----", 22) == 0 ||
           strncmp(text, "active3DsoundCount-----", 22) == 0 ||
           strncmp(text, "PCommitdone", 11) == 0 ||
           strncmp(text, "playing on ", 11) == 0;
}
/* All 48 sound voices taken: the game says it for each sound it cannot play, about twice per frame in Tree Tops 1.
 * Counted instead, with what holds the voices. 0xE86260: 48 entries of 0xAC bytes. */
static int out_of_voices(const char *text) {
    static uint32_t count, last;
    if (strncmp(text, "Very bad - No sound", 19) != 0) return 0;
    count++;
    uint32_t now = host_os_ticks_ms();
    if (last && now - last < 30000u) return 1;
    last = now ? now : 1;
    host_log("  sound voices all taken: %u sounds not played so far; voices (flags sound loop position):", count);
    char line[460];      /* an entry takes at most 170 characters */
    size_t n = 0;
    for (uint32_t i = 0; i < 48; i++) {
        uint32_t v = 0xE86260u + i * 0xACu;
        if (!(MEM32(v) & 0xBu)) continue;
        n += (size_t)snprintf(line + n, sizeof line - n, " [%u] %X %X %X %.0f,%.0f,%.0f", i, MEM32(v), MEM32(v + 4),
                              MEM32(v + 0x94), MEMF(v + 0x3C), MEMF(v + 0x40), MEMF(v + 0x44));
        if (n > 260u) {
            host_log("   %s", line);
            n = 0;
        }
    }
    if (n) host_log("   %s", line);
    return 1;
}

static void w_OutputDebugStringA(void) {
    const char *text = S(ARG(0));
    if (s_guest_chatty_log || (!routine_guest_message(text) && !out_of_voices(text)))
        host_log("  [jeu] %s", text);
    STDCALL_RET(1, 0);
}
static void w_SetUnhandledExceptionFilter(void) { STDCALL_RET(1, 0); }
static void w_UnhandledExceptionFilter(void) { host_fatal("UnhandledExceptionFilter : exception non gérée dans le jeu"); }
static void w_RaiseException(void) { host_fatal("RaiseException(code 0x%08X)", ARG(0)); }
static void w_GetProfileIntA(void) { STDCALL_RET(3, ARG(2)); }

/* ===================== ole32 ===================== */

static void w_CoInitialize(void) { STDCALL_RET(1, 0); }
static void w_CoUninitialize(void) { STDCALL_RET(0, 0); }

/* ===================== Table ===================== */

#define E(n) { #n, w_##n }

/* ===================== PMW2 additions ===================== */
#include <strings.h>
/* Global memory: fixed blocks from the game heap (a GMEM_MOVEABLE handle is the pointer itself). */
static void w_GlobalAlloc(void) { STDCALL_RET(2, host_alloc(ARG(1) ? ARG(1) : 1u, (ARG(0) & 0x40u) != 0)); }
static void w_GlobalFree(void) { if (ARG(0)) host_free(ARG(0)); STDCALL_RET(1, 0); }
static void w_GlobalLock(void) { STDCALL_RET(1, ARG(0)); }
static void w_GlobalUnlock(void) { STDCALL_RET(1, PORT_TRUE); }

/* ANSI string helpers (kernel32 exports lstrcat etc. as aliases of the ...A versions). */
static void w_lstrlen(void) { STDCALL_RET(1, ARG(0) ? strlen(S(ARG(0))) : 0); }
static void w_lstrcpy(void) { strcpy(S(ARG(0)), S(ARG(1))); STDCALL_RET(2, ARG(0)); }
static void w_lstrcpyn(void) {
    int32_t n = (int32_t)ARG(2);
    if (n > 0) { strncpy(S(ARG(0)), S(ARG(1)), (size_t)n - 1u); S(ARG(0))[n - 1] = 0; }
    STDCALL_RET(3, ARG(0));
}
static void w_lstrcat(void) { strcat(S(ARG(0)), S(ARG(1))); STDCALL_RET(2, ARG(0)); }
static void w_lstrcmp(void) { int r = strcmp(S(ARG(0)), S(ARG(1))); STDCALL_RET(2, (uint32_t)(r < 0 ? -1 : r > 0)); }
static void w_lstrcmpi(void) { int r = strcasecmp(S(ARG(0)), S(ARG(1))); STDCALL_RET(2, (uint32_t)(r < 0 ? -1 : r > 0)); }

static void w_InterlockedCompareExchange(void) {
    uint32_t *p = (uint32_t *)G2H(ARG(0)), exch = ARG(1), comp = ARG(2);
    __atomic_compare_exchange_n(p, &comp, exch, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    STDCALL_RET(3, comp);                                   /* the initial value */
}
static void w_SetErrorMode(void) { STDCALL_RET(1, 0); }
static void w_SetConsoleCtrlHandler(void) { STDCALL_RET(2, PORT_TRUE); }
static void w_DisableThreadLibraryCalls(void) { STDCALL_RET(1, PORT_TRUE); }
static void w_FlushInstructionCache(void) { STDCALL_RET(3, PORT_TRUE); }
static void w_GetVolumeInformationA(void) {
    if (ARG(1) && ARG(2)) snprintf(S(ARG(1)), ARG(2), "PMW2");
    if (ARG(3)) MEM32(ARG(3)) = 0x20040316u;
    if (ARG(4)) MEM32(ARG(4)) = 255;
    if (ARG(5)) MEM32(ARG(5)) = 0;
    if (ARG(6) && ARG(7)) snprintf(S(ARG(6)), ARG(7), "FAT32");
    STDCALL_RET(8, PORT_TRUE);
}
static void w_GetDiskFreeSpaceExA(void) {
    for (int k = 1; k <= 3; k++) if (ARG(k)) { MEM32(ARG(k)) = 0; MEM32(ARG(k) + 4) = 1; }   /* 4 GB */
    STDCALL_RET(4, PORT_TRUE);
}
/* The C runtime's locale code enumerates installed locales: only US English. */
static void w_EnumSystemLocalesA(void) {
    uint32_t cb = ARG(0), str = host_strdup("00000409");
    uint32_t a[1] = { str };
    if (cb) host_call_guest(cb, 1, a);
    host_free(str);
    STDCALL_RET(2, PORT_TRUE);
}

/* RtlUnwind(TargetFrame, TargetIp, ExceptionRecord, ReturnValue): calls the SEH handlers of every frame above
 * TargetFrame with EXCEPTION_UNWINDING, unlinks them, and returns to the caller (TargetIp is the instruction
 * right after the call in the C runtime's __global_unwind2). */
static void w_RtlUnwind(void) {
    uint32_t target = ARG(0), rec = ARG(2), ret = ARG(3);
    uint32_t own = 0;
    if (!rec) {
        own = rec = host_alloc(80, 1);
        MEM32(rec + 0) = 0xC0000027u;                       /* STATUS_UNWIND */
    }
    MEM32(rec + 4) |= target ? 2u : 6u;                      /* EXCEPTION_UNWINDING (| EXIT_UNWIND) */
    uint32_t ctx = host_alloc(716, 1), disp = host_alloc(16, 1);
    uint32_t frame = MEM32(g_fs_base);
    while (frame != 0xFFFFFFFFu && frame != target && frame) {
        uint32_t handler = MEM32(frame + 4), next = MEM32(frame);
        uint32_t args[4] = { rec, frame, ctx, disp };
        host_call_guest(handler, 4, args);                   /* __cdecl _except_handler */
        MEM32(g_fs_base) = next;
        frame = next;
    }
    host_free(ctx); host_free(disp);
    if (own) host_free(own);
    STDCALL_RET(4, ret);
}

/* ---- Resources of the image (.rsrc, data directory 2): icons only in PMW2 ---- */
static uint32_t rsrc_find(uint32_t dir, uint32_t base, uint32_t id_or_name) {
    uint32_t nnamed = MEM16(dir + 12), nid = MEM16(dir + 14);
    for (uint32_t k = 0; k < nnamed + nid; k++) {
        uint32_t e = dir + 16u + 8u * k, name = MEM32(e), off = MEM32(e + 4);
        int match = 0;
        if (id_or_name < 0x10000u) match = !(name & 0x80000000u) && name == id_or_name;
        else {
            const char *want = S(id_or_name);
            if (want[0] == '#') match = !(name & 0x80000000u) && name == (uint32_t)atoi(want + 1);
            else if (name & 0x80000000u) {
                uint32_t str = base + (name & 0x7FFFFFFFu), len = MEM16(str);
                match = strlen(want) == len;
                for (uint32_t c = 0; match && c < len; c++)
                    match = tolower((unsigned char)want[c]) == tolower(MEM16(str + 2u + 2u * c) & 0xFF);
            }
        }
        if (match) return off;
    }
    return 0;
}
static uint32_t find_resource(uint32_t name, uint32_t type) {
    uint32_t nt = GUEST_IMAGE_BASE + MEM32(GUEST_IMAGE_BASE + 0x3C);
    uint32_t base = GUEST_IMAGE_BASE + MEM32(nt + 24 + 96 + 16);
    uint32_t t = rsrc_find(base, base, type);
    if (!(t & 0x80000000u)) return 0;
    uint32_t n = rsrc_find(base + (t & 0x7FFFFFFFu), base, name);
    if (!(n & 0x80000000u)) return 0;
    uint32_t lang = base + (n & 0x7FFFFFFFu);
    if (MEM16(lang + 12) + MEM16(lang + 14) == 0) return 0;
    uint32_t off = MEM32(lang + 16 + 4);
    return (off & 0x80000000u) ? 0 : base + off;              /* IMAGE_RESOURCE_DATA_ENTRY */
}
static void w_FindResourceA(void) {
    uint32_t r = find_resource(ARG(1), ARG(2));
    if (!r) host_log("  FindResourceA(0x%08X, type 0x%08X) -> not found", ARG(1), ARG(2));
    STDCALL_RET(3, r);
}
static void w_FindResourceW(void) {
    uint32_t name = ARG(1), type = ARG(2);
    if (name >= 0x10000u || type >= 0x10000u) { host_log("  FindResourceW with a string name: not supported"); STDCALL_RET(3, 0); return; }
    STDCALL_RET(3, find_resource(name, type));
}
static void w_LoadResource(void) { STDCALL_RET(2, ARG(1)); }
static void w_LockResource(void) { STDCALL_RET(1, ARG(0) ? GUEST_IMAGE_BASE + MEM32(ARG(0)) : 0); }
static void w_SizeofResource(void) { STDCALL_RET(2, ARG(1) ? MEM32(ARG(1) + 4) : 0); }

/* ---- INI files (Get/WritePrivateProfile): read and rewritten whole, on the host. ---- */
static char *ini_load(const char *win, char *host, size_t hsize) {
    if (!strchr(win, '\\') && !strchr(win, '/')) {            /* bare name: the Windows folder */
        char w[600];
        snprintf(w, sizeof w, "C:\\Windows\\%s", win);
        host_port_map_path(w, host, hsize);
    } else host_port_map_path(win, host, hsize);
    intptr_t f = host_os_open(host, HOST_OPEN_READ);
    if (f < 0) return NULL;
    int64_t n = host_os_seek(f, 0, SEEK_END);
    host_os_seek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)n + 1);
    host_os_read(f, buf, (uint32_t)n);
    host_os_close(f);
    buf[n] = 0;
    return buf;
}
/* Finds key in [app]; returns the value start (and its end), or NULL. */
static const char *ini_get(const char *buf, const char *app, const char *key, const char **end) {
    int in = 0;
    for (const char *l = buf; l && *l;) {
        const char *e = l + strcspn(l, "\r\n");
        while (*l == ' ' || *l == '\t') l++;
        if (*l == '[') {
            const char *c = strchr(l, ']');
            in = c && c < e && (size_t)(c - l - 1) == strlen(app) && strncasecmp(l + 1, app, (size_t)(c - l - 1)) == 0;
        } else if (in) {
            const char *eq = memchr(l, '=', (size_t)(e - l));
            if (eq) {
                const char *k = eq;
                while (k > l && (k[-1] == ' ' || k[-1] == '\t')) k--;
                if ((size_t)(k - l) == strlen(key) && strncasecmp(l, key, (size_t)(k - l)) == 0) {
                    eq++;
                    while (*eq == ' ' || *eq == '\t') eq++;
                    *end = e;
                    return eq;
                }
            }
        }
        l = *e ? e + 1 : e;
    }
    return NULL;
}
static void w_GetPrivateProfileStringA(void) {
    const char *app = ARG(0) ? S(ARG(0)) : NULL, *key = ARG(1) ? S(ARG(1)) : NULL, *def = ARG(2) ? S(ARG(2)) : "";
    char *out = S(ARG(3));
    uint32_t size = ARG(4);
    char host[600];
    char *buf = ini_load(S(ARG(5)), host, sizeof host);
    const char *v = NULL, *e = NULL;
    if (buf && app && key) v = ini_get(buf, app, key, &e);
    if (!app || !key) host_log("  GetPrivateProfileStringA: section/key enumeration not supported (%s)", S(ARG(5)));
    size_t n = v ? (size_t)(e - v) : strlen(def);
    if (size && n >= size) n = size - 1;
    memcpy(out, v ? v : def, n);
    if (size) out[n] = 0;
    host_log("  GetPrivateProfileStringA([%s] %s, \"%s\") -> \"%s\"%s", app ? app : "*", key ? key : "*", S(ARG(5)), out, v ? "" : " (default)");
    free(buf);
    STDCALL_RET(6, (uint32_t)n);
}
static void w_GetPrivateProfileIntA(void) {
    char host[600];
    char *buf = ini_load(S(ARG(3)), host, sizeof host);
    const char *v = NULL, *e = NULL;
    if (buf) v = ini_get(buf, S(ARG(0)), S(ARG(1)), &e);
    uint32_t r = v ? (uint32_t)strtol(v, NULL, 10) : ARG(2);
    host_log("  GetPrivateProfileIntA([%s] %s, \"%s\") -> %d%s", S(ARG(0)), S(ARG(1)), S(ARG(3)), (int)r, v ? "" : " (default)");
    free(buf);
    STDCALL_RET(4, r);
}
static void w_WritePrivateProfileStringA(void) {
    const char *app = S(ARG(0)), *key = ARG(1) ? S(ARG(1)) : NULL, *val = ARG(2) ? S(ARG(2)) : NULL;
    char host[600];
    char *buf = ini_load(S(ARG(3)), host, sizeof host);
    if (!buf) { buf = malloc(1); buf[0] = 0; }
    size_t cap = strlen(buf) + strlen(app) + (key ? strlen(key) : 0) + (val ? strlen(val) : 0) + 16;
    char *out = malloc(cap);
    const char *v = NULL, *e = NULL;
    if (key) v = ini_get(buf, app, key, &e);
    if (!key || !val) {
        host_log("  WritePrivateProfileStringA: deleting keys/sections not supported, ignored");
        free(out); free(buf); STDCALL_RET(4, PORT_TRUE); return;
    }
    if (v) snprintf(out, cap, "%.*s%s%s", (int)(v - buf), buf, val, e);
    else {
        /* append to the section if present, else a new section at the end */
        char hdr[300];
        snprintf(hdr, sizeof hdr, "[%s]", app);
        const char *sec = port_strcasestr(buf, hdr);
        if (sec) {
            const char *after = sec + strcspn(sec, "\r\n");
            if (*after == '\r') after++;
            if (*after == '\n') after++;
            snprintf(out, cap, "%.*s%s=%s\r\n%s", (int)(after - buf), buf, key, val, after);
        } else snprintf(out, cap, "%s%s[%s]\r\n%s=%s\r\n", buf, (*buf && buf[strlen(buf) - 1] != '\n') ? "\r\n" : "", app, key, val);
    }
    intptr_t f = host_os_open(host, HOST_OPEN_WRITE | HOST_OPEN_CREATE | HOST_OPEN_TRUNC);
    if (f >= 0) { host_os_write(f, out, (uint32_t)strlen(out)); host_os_close(f); }
    host_log("  WritePrivateProfileStringA([%s] %s=%s) -> %s", app, key, val, host);
    free(out); free(buf);
    STDCALL_RET(4, PORT_TRUE);
}

const HostShim host_port_kernel32_shims[] = {
    E(GlobalAlloc), E(GlobalFree), E(GlobalLock), E(GlobalUnlock),
    E(lstrlen), E(lstrcpy), E(lstrcpyn), E(lstrcat), E(lstrcmp), E(lstrcmpi),
    E(InterlockedCompareExchange), E(SetErrorMode), E(SetConsoleCtrlHandler), E(DisableThreadLibraryCalls),
    E(FlushInstructionCache), E(GetVolumeInformationA), E(GetDiskFreeSpaceExA), E(EnumSystemLocalesA), E(RtlUnwind),
    E(FindResourceA), E(FindResourceW), E(LoadResource), E(LockResource), E(SizeofResource),
    E(GetPrivateProfileStringA), E(GetPrivateProfileIntA), E(WritePrivateProfileStringA),
    E(GetVersionExA), E(GetVersion), E(GetModuleHandleA), E(GetModuleFileNameA), E(GetCommandLineA),
    E(GetEnvironmentStrings), E(GetEnvironmentStringsW), E(FreeEnvironmentStringsA), E(FreeEnvironmentStringsW),
    E(SetEnvironmentVariableA), E(GetEnvironmentVariableA), E(GetStartupInfoA),
    E(GetACP), E(GetOEMCP), E(IsValidCodePage), E(GetCPInfo), E(MultiByteToWideChar), E(WideCharToMultiByte),
    E(GetStringTypeW), E(GetStringTypeA), E(LCMapStringW), E(LCMapStringA), E(CompareStringA), E(CompareStringW),
    E(GetLocaleInfoA), E(GetLocaleInfoW), E(GetUserDefaultLCID), E(GetSystemDefaultLCID), E(IsValidLocale),
    E(GetTimeZoneInformation),
    E(HeapCreate), E(HeapDestroy), E(GetProcessHeap), E(HeapAlloc), E(HeapFree), E(HeapSize), E(HeapReAlloc),
    E(VirtualAlloc), E(VirtualFree), E(VirtualProtect), E(VirtualQuery), E(IsBadReadPtr), E(IsBadWritePtr),
    E(IsBadCodePtr),
    E(TlsAlloc), E(TlsFree), E(TlsSetValue), E(TlsGetValue), E(GetLastError), E(SetLastError),
    E(GetCurrentThreadId), E(GetCurrentProcessId), E(GetCurrentProcess), E(GetCurrentThread),
    E(InitializeCriticalSection), E(DeleteCriticalSection), E(EnterCriticalSection), E(LeaveCriticalSection),
    E(InterlockedIncrement), E(InterlockedDecrement), E(InterlockedExchange), E(Sleep), E(SetPriorityClass),
    E(SetThreadPriority), E(GetThreadPriority),
    E(CreateMutexA), E(ReleaseMutex), E(CreateEventA), E(SetEvent), E(ResetEvent), E(PulseEvent),
    E(CreateSemaphoreA), E(ReleaseSemaphore), E(WaitForSingleObject), E(WaitForMultipleObjects),
    E(CreateThread), E(ExitThread), E(ResumeThread), E(SuspendThread), E(GetExitCodeThread),
    E(SetThreadAffinityMask), E(SetThreadPriorityBoost), E(timeSetEvent), E(timeKillEvent),
    E(GetSystemTimeAsFileTime), E(GetLocalTime), E(GetSystemTime), E(FileTimeToSystemTime), E(QueryPerformanceCounter),
    E(QueryPerformanceFrequency), E(GetTickCount), E(timeGetTime), E(timeBeginPeriod), E(timeEndPeriod),
    E(IsProcessorFeaturePresent), E(GetSystemInfo),
    E(lstrlenA), E(lstrcpyA), E(lstrcatA), E(lstrcmpiA), E(lstrcmpA),
    E(LoadLibraryA), E(FreeLibrary), E(GetProcAddress), E(ExitProcess), E(TerminateProcess), E(FatalAppExitA),
    E(DebugBreak), E(OutputDebugStringA), E(SetUnhandledExceptionFilter), E(UnhandledExceptionFilter),
    E(RaiseException), E(GetProfileIntA),
    E(CoInitialize), E(CoUninitialize),
};
#undef E
const size_t host_port_kernel32_shim_count = sizeof host_port_kernel32_shims / sizeof host_port_kernel32_shims[0];

/* Appelé une fois le tas prêt : ligne de commande et environnement dans la mémoire du jeu. */
/* ===================== Chien de garde =====================
 * Toutes les 2 s : si aucune image n'est sortie depuis 4 s, écrit dans le journal ce
 * que fait chaque thread du jeu (5 rapports par arrêt, puis un toutes les 30 s). */
/* Le thread observé change son état pendant la lecture : on en prend une copie d'abord
 * (`what` est écrit en dernier par thr_state). */
static void describe_wait(const ThrState *t, char *out, size_t size, uint32_t now) {
    const char *what = __atomic_load_n(&t->what, __ATOMIC_ACQUIRE);
    uint32_t arg = t->arg, at = t->since;
    if (!what) { snprintf(out, size, "exécute du code du jeu"); return; }
    char extra[96] = "";
    static const char *names[] = { "libre", "mutex", "événement", "sémaphore", "thread" };
    int i = obj_index(arg);
    if (strncmp(what, "attend la section", 17) == 0 && arg)
        snprintf(extra, sizeof extra, " (tenue par le thread hôte %u, %u fois)", MEM32(arg + 0x0C), MEM32(arg + 8));
    else if (i >= 0 && (unsigned)s_obj[i].type < 5)
        snprintf(extra, sizeof extra, " (%s, compteur %d%s)", names[s_obj[i].type], (int)s_obj[i].count,
                 s_obj[i].type == OBJ_MUTEX && s_obj[i].recursion ? ", déjà pris" : "");
    char since[32] = "";
    if (at) snprintf(since, sizeof since, " depuis %.1f s", (int32_t)(now - at) < 0 ? 0.0 : (now - at) / 1000.0);
    if (strcmp(what, "Sleep") == 0) snprintf(out, size, "Sleep(%u)%s", arg, since);
    else if (arg) snprintf(out, size, "%s 0x%08X%s%s", what, arg, extra, since);
    else snprintf(out, size, "%s%s", what, since);
}

static void watchdog(void *arg) {
    (void)arg;
    uint32_t last_frames = host_frame_count(), still = 0, reports = 0;
    uint64_t last_calls = g_icall_count;
    int force = getenv("PES5_VEILLE") != NULL;      /* essai sur PC : un rapport toutes les 2 s */
    for (;;) {
        host_os_sleep_ms(2000);
        uint32_t frames = host_frame_count(), now = host_os_ticks_ms();
        uint64_t calls = g_icall_count;
        int report = 0;
        if (frames != last_frames) { last_frames = frames; still = reports = 0; }
        else {
            still += 2;
            report = still >= 4 && (reports < 5 || still % 30 == 0);
        }
        if (force && reports < 3) report = 1;
        char buf[4096];
        int len = 0;
        if (report) {
            reports++;
            len += snprintf(buf + len, sizeof buf - len,
                            "  [veille] aucune image depuis %u s (%u images en tout) ; appels indirects : %llu (+%llu en 2 s)\n"
                            "    derniers appels indirects :", still, frames, (unsigned long long)calls,
                            (unsigned long long)(calls - last_calls));
            for (uint32_t k = 0; k < ICALL_TRACE_SIZE; k++)
                len += snprintf(buf + len, sizeof buf - len, " %08X",
                                g_icall_trace[(g_icall_trace_idx + k) & (ICALL_TRACE_SIZE - 1)]);
        }
        int n = s_nthr < MAX_THR ? s_nthr : MAX_THR;
        for (int i = 0; i < n; i++) {
            ThrState *t = &s_thr[i];
            char sys[128], st[256], who[48];
            uint64_t cpu;
            host_os_thread_info(t->tid, sys, sizeof sys, &cpu);
            if (report && len < (int)sizeof buf - 400) {
                if (t->start == 0) snprintf(who, sizeof who, "principal");
                else if (t->start == 0xFFFFFFFFu) snprintf(who, sizeof who, "minuteurs");
                else snprintf(who, sizeof who, "0x%08X", t->start);
                describe_wait(t, st, sizeof st, now);
                len += snprintf(buf + len, sizeof buf - len, "\n    thread %s (hôte %u) : %s | %s%scalcul +%u ms",
                                who, t->tid, st, sys, sys[0] ? ", " : "", (unsigned)((cpu - t->cpu) / 1000u));
            }
            t->cpu = cpu;
        }
        if (report) {
            host_log("%s", buf);
            host_os_stack_report();
        }
        last_calls = calls;
    }
}
void host_port_watchdog_start(void) {
    if (!host_os_thread_create(watchdog, NULL, 256u << 10)) host_log("  (chien de garde : thread impossible)");
}

void host_port_kernel32_init(void) {
    char path[512];
    host_os_data_path("verbose_game_log", path, sizeof path);
    s_guest_chatty_log = host_os_stat(path, NULL, NULL) == 0;
    s_misc_lock = host_lock_create();
    host_os_wake_init();
    s_cmdline = host_strdup("\"PMW2.exe\"");
    s_env_a = host_alloc(2, 1);
    s_env_w = host_alloc(4, 1);
}
