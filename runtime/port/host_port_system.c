/* advapi32 (registre), shell32 (dossier « Documents ») et ole32, sans Windows.
 *
 * Registre : la clé HKLM\SOFTWARE\KONAMIPES5\PES5 de l'installation, simulée :
 *   installdir = C:\PES5\ (dossier virtuel des données, voir host_port_files.c)
 *   installfrom = C:\PES5\ ; lang_e, lang_f, lang_g, lang_i, lang_s = 1
 * Un fichier facultatif <dossier du jeu>/registre.txt peut ajouter ou remplacer des
 * valeurs, une par ligne : « nom=texte » ou « nom=dword:123 ». Les écritures du jeu
 * sont ignorées (journalisées). Toute valeur inconnue demandée est journalisée. */
#include "host_port.h"

#include <ctype.h>
#include <strings.h>

#define S(p) ((char *)G2H(p))

/* ===================== Registre ===================== */

#define KEY_PES5   0x00300001u
#define KEY_PES5_V 0x00300002u     /* sous-clé « 1.0 » : vide */
#define REG_SZ_ 1u
#define REG_DWORD_ 4u
#define ERROR_MORE_DATA_ 234u

#define MAX_VALUES 32
static struct { char name[64]; uint32_t type; char text[260]; uint32_t dword; } s_val[MAX_VALUES];
static int s_nval;

static void set_value(const char *name, uint32_t type, const char *text, uint32_t dword) {
    int i = 0;
    while (i < s_nval && strcasecmp(s_val[i].name, name) != 0) i++;
    if (i == s_nval) { if (s_nval == MAX_VALUES) return; s_nval++; }
    snprintf(s_val[i].name, sizeof s_val[i].name, "%s", name);
    s_val[i].type = type;
    snprintf(s_val[i].text, sizeof s_val[i].text, "%s", text ? text : "");
    s_val[i].dword = dword;
}

static void load_registry_file(void) {
    char path[600];
    snprintf(path, sizeof path, "%s/registre.txt", host_os_game_dir());
    intptr_t f = host_os_open(path, HOST_OPEN_READ);
    if (f < 0) return;
    char buf[4096];
    int32_t n = host_os_read(f, buf, sizeof buf - 1);
    host_os_close(f);
    if (n <= 0) return;
    buf[n] = 0;
    int count = 0;
    for (char *line = strtok(buf, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        const char *v = eq + 1;
        if (strncasecmp(v, "dword:", 6) == 0) set_value(line, REG_DWORD_, NULL, (uint32_t)strtoul(v + 6, NULL, 0));
        else set_value(line, REG_SZ_, v, 0);
        count++;
    }
    host_log("Registre : %d valeur(s) lue(s) dans %s (contenu non journalisé)", count, path);
}

static uint32_t open_key(uint32_t root, const char *sub) {
    if (root == KEY_PES5) return strcasecmp(sub, "1.0") == 0 ? KEY_PES5_V : (*sub ? 0 : KEY_PES5);
    if (strcasecmp(sub, "SOFTWARE\\KONAMIPES5\\PES5") == 0) return KEY_PES5;
    if (strcasecmp(sub, "SOFTWARE\\KONAMIPES5\\PES5\\1.0") == 0) return KEY_PES5_V;
    return 0;
}

static void w_RegOpenKeyExA(void) {
    const char *sub = ARG(1) ? S(ARG(1)) : "";
    uint32_t k = open_key(ARG(0), sub);
    host_log("  RegOpenKeyExA(\"%s\") -> %s", sub, k ? "ok" : "absente");
    if (k) MEM32(ARG(4)) = k;
    STDCALL_RET(5, k ? 0u : ERROR_FILE_NOT_FOUND_);
}
static void w_RegOpenKeyA(void) {
    const char *sub = ARG(1) ? S(ARG(1)) : "";
    uint32_t k = open_key(ARG(0), sub);
    if (k) MEM32(ARG(2)) = k;
    STDCALL_RET(3, k ? 0u : ERROR_FILE_NOT_FOUND_);
}
static void w_RegCreateKeyExA(void) {
    const char *sub = ARG(1) ? S(ARG(1)) : "";
    uint32_t k = open_key(ARG(0), sub);
    if (!k) k = KEY_PES5_V;                                     /* clé inconnue : une clé vide */
    MEM32(ARG(7)) = k;
    if (ARG(8)) MEM32(ARG(8)) = 2;                              /* REG_OPENED_EXISTING_KEY */
    host_log("  RegCreateKeyExA(\"%s\") -> clé simulée", sub);
    STDCALL_RET(9, 0);
}
static void w_RegQueryValueExA(void) {
    uint32_t key = ARG(0), ptype = ARG(3), data = ARG(4), psize = ARG(5);
    const char *name = ARG(1) ? S(ARG(1)) : "";
    int i = -1;
    if (key == KEY_PES5)
        for (int k = 0; k < s_nval; k++) if (strcasecmp(s_val[k].name, name) == 0) { i = k; break; }
    if (i < 0) {
        host_log("  RegQueryValueExA(\"%s\") -> absente", name);
        STDCALL_RET(6, ERROR_FILE_NOT_FOUND_);
        return;
    }
    uint32_t need = s_val[i].type == REG_DWORD_ ? 4u : (uint32_t)strlen(s_val[i].text) + 1u;
    if (ptype) MEM32(ptype) = s_val[i].type;
    uint32_t have = psize ? MEM32(psize) : 0;
    if (psize) MEM32(psize) = need;
    if (!data) { STDCALL_RET(6, 0); return; }
    if (have < need) { STDCALL_RET(6, ERROR_MORE_DATA_); return; }
    if (s_val[i].type == REG_DWORD_) MEM32(data) = s_val[i].dword;
    else memcpy(G2H(data), s_val[i].text, need);
    host_log("  RegQueryValueExA(\"%s\") -> lue", name);
    STDCALL_RET(6, 0);
}
static void w_RegSetValueExA(void) {
    host_log("  RegSetValueExA(\"%s\") -> écriture ignorée", ARG(1) ? S(ARG(1)) : "(défaut)");
    STDCALL_RET(6, 0);
}
static void w_RegCloseKey(void) { STDCALL_RET(1, 0); }

/* ===================== shell32 : dossier « Documents » ===================== */
/* IMalloc du shell : QueryInterface, AddRef, Release, Alloc, Realloc, Free, GetSize,
 * DidAlloc, HeapMinimize — sur le tas du jeu. */

static void im_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, 0); }
static void im_AddRef(void) { STDCALL_RET(1, 1); }
static void im_Release(void) { STDCALL_RET(1, 0); }
static void im_Alloc(void) { STDCALL_RET(2, host_alloc(ARG(1), 0)); }
static void im_Realloc(void) { STDCALL_RET(3, host_realloc(ARG(1), ARG(2), 0)); }
static void im_Free(void) { if (ARG(1)) host_free(ARG(1)); STDCALL_RET(2, 0); }
static void im_GetSize(void) { STDCALL_RET(2, host_size(ARG(1))); }
static void im_DidAlloc(void) { STDCALL_RET(2, 1); }
static void im_HeapMinimize(void) { STDCALL_RET(1, 0); }
static const HostShim s_imalloc[] = {
    {"QueryInterface", im_QueryInterface}, {"AddRef", im_AddRef}, {"Release", im_Release}, {"Alloc", im_Alloc},
    {"Realloc", im_Realloc}, {"Free", im_Free}, {"GetSize", im_GetSize}, {"DidAlloc", im_DidAlloc},
    {"HeapMinimize", im_HeapMinimize},
};

static void w_SHGetMalloc(void) {
    static uint32_t obj;
    if (!obj) obj = host_com_object("IMalloc", s_imalloc, 9, 0);
    MEM32(ARG(0)) = obj;
    STDCALL_RET(1, 0);
}
static void w_SHGetSpecialFolderLocation(void) {
    uint32_t pidl = host_alloc(8, 1);                           /* « liste d'identifiants » factice */
    MEM32(pidl) = ARG(1);
    MEM32(ARG(2)) = pidl;
    host_log("  SHGetSpecialFolderLocation(CSIDL 0x%X) -> %s", ARG(1), PORT_DOCS_DIR);
    STDCALL_RET(3, 0);
}
static void w_SHGetPathFromIDListA(void) {
    strcpy(S(ARG(1)), PORT_DOCS_DIR);
    STDCALL_RET(2, PORT_TRUE);
}

/* ===================== ole32 ===================== */

static void w_CoTaskMemAlloc(void) { STDCALL_RET(1, host_alloc(ARG(0), 0)); }
static void w_CoTaskMemFree(void) { if (ARG(0)) host_free(ARG(0)); STDCALL_RET(1, 0); }
static void w_CoFreeUnusedLibraries(void) { STDCALL_RET(0, 0); }
/* Son : DirectSound et DirectMusic émulés (runtime/common/host_dsound.c, host_dmusic.c,
 * host_dmsynth.c), communs avec pes5_pc.exe. */
uint32_t host_dsound_create(void);

/* Notification de position d'un tampon sonore : événement émulé du jeu. */
void host_sound_signal(uint32_t ev) { host_port_signal_event(ev); }

/* Méthodes COM non écrites (tables générées : Direct3D, DirectMusic) : signalées une
 * fois chacune. */
void host_com_stub_hit(const char *name, int nargs) {
    static const char *seen[512];
    static int n;
    for (int i = 0; i < n; i++) if (seen[i] == name) return;
    if (n < 512) seen[n++] = name;
    host_log("  COM : méthode pas encore prise en charge : %s (%d argument(s))", name, nargs);
}

static void w_CoCreateInstance(void) {
    uint32_t d1 = MEM32(ARG(0)), obj = 0;
    const char *what = NULL;
    if (d1 == 0x3901CC3Fu || d1 == 0x47D4D946u) { obj = host_dsound_create(); what = "DirectSound"; }
    if (obj) {
        host_log("  CoCreateInstance(%s) -> émulé", what);
        if (ARG(4)) MEM32(ARG(4)) = obj;
        STDCALL_RET(5, 0);
        return;
    }
    host_log("  CoCreateInstance({%08X-…}) -> pas pris en charge par la couche portable", d1);
    if (ARG(4)) MEM32(ARG(4)) = 0;
    STDCALL_RET(5, 0x80040154u);                                /* REGDB_E_CLASSNOTREG */
}

/* ===================== Table ===================== */

#define E(n) { #n, w_##n }
const HostShim host_port_system_shims[] = {
    E(RegOpenKeyExA), E(RegOpenKeyA), E(RegCreateKeyExA), E(RegQueryValueExA), E(RegSetValueExA), E(RegCloseKey),
    E(SHGetMalloc), E(SHGetSpecialFolderLocation), E(SHGetPathFromIDListA),
    E(CoTaskMemAlloc), E(CoTaskMemFree), E(CoFreeUnusedLibraries), E(CoCreateInstance),
};
#undef E
const size_t host_port_system_shim_count = sizeof host_port_system_shims / sizeof host_port_system_shims[0];

void host_port_system_init(void) {
    load_registry_file();
}
