/* DirectInput 8 de la couche portable : copie de runtime/pc/host_dinput8.c où les accès
 * au système passent par host_os.h (clavier, premier plan) ; les manettes passent par
 * host_pad.h (XInput sur PC, sceCtrl sur la Vita). Généré par tools/scripts/port_dinput.py
 * — modifier la version PC puis relancer le script. */
/* DirectInput 8 émulé (pas relayé) : la Vita n'a pas DirectInput, cette émulation
 * servira aussi là-bas (boutons de la Vita -> clavier / manette virtuels).
 *
 * Sur PC : le clavier renvoie l'état réel des touches (seulement quand la fenêtre du
 * jeu est au premier plan), la souris ses boutons. Les manettes (host_pad.h : XInput sur
 * PC) sont présentées comme une manette Xbox 360 vue par DirectInput : axes X/Y (stick
 * gauche), Z (gâchettes), Rx/Ry (stick droit), 10 boutons (A B X Y LB RB Back Start LS RS),
 * un chapeau (croix). PES5 lit l'état complet (c_dfDIJoystick2, 272 octets) et numérote
 * lui-même les commandes (sub_00408970) ; l'association aux joueurs et aux boutons PS2
 * vient de settings.dat (host_pes5_settings.c).
 * PES5_TRACE_INPUT=1 journalise chaque méthode appelée par le jeu. */
#include "host_port.h"
#include "host_pad.h"

#include <strings.h>

#define DI_OK 0u
#define DIERR_UNSUPPORTED 0x80004001u
#define DIERR_DEVICENOTREG 0x80040154u
#define DIERR_INPUTLOST 0x8007001Eu
#define DIERR_UNPLUGGED 0x80040209u
#define DI_NOTATTACHED 1u
#define DIENUM_CONTINUE 1u

enum { DEV_KEYBOARD = 1, DEV_MOUSE = 2, DEV_PAD = 3 };

static int s_trace;
#define TRACE(...) do { if (s_trace) host_log(__VA_ARGS__); } while (0)

/* Compteurs de diagnostic : par quelle voie le jeu lit-il le clavier ? */
static volatile int32_t s_n_state, s_n_data, s_n_acquire, s_n_poll;
#define InterlockedIncrement(p) __atomic_add_fetch((p), 1, __ATOMIC_SEQ_CST)
static uint32_t s_state_size, s_data_flags, s_data_obj_size;

void host_input_report(void) {
    host_log("  [entrées] DirectInput : GetDeviceState %ld (taille %u), GetDeviceData %ld (objet %u, drapeaux 0x%X), "
             "Acquire %ld, Poll %ld", s_n_state, s_state_size, s_n_data, s_data_obj_size, s_data_flags,
             s_n_acquire, s_n_poll);
}

/* GUID_SysKeyboard / GUID_SysMouse : {6F1D2B61/60-D5A0-11CF-BFC7-444553540000} */
static const uint8_t GUID_KEYBOARD[16] = {0x61,0x2B,0x1D,0x6F,0xA0,0xD5,0xCF,0x11,0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00};
static const uint8_t GUID_MOUSE[16]    = {0x60,0x2B,0x1D,0x6F,0xA0,0xD5,0xCF,0x11,0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00};

static int game_has_focus(void) { return host_os_has_focus(); }

/* Manette Xbox 360 (VID 045E, PID 028E) : identifiant de produit au format « PIDVID » de DirectInput. */
static const uint8_t GUID_PAD_PRODUCT[16] = {0x5E,0x04,0x8E,0x02,0,0,0,0,0,0,0x50,0x49,0x44,0x56,0x49,0x44};
#define PAD_DEVTYPE 0x00010215u   /* DIDEVTYPE_HID | DI8DEVTYPE_GAMEPAD | DI8DEVTYPEGAMEPAD_STANDARD */

static void fill_instance(uint32_t p, int kind, int pad) {
    memset(G2H(p), 0, 580);
    MEM32(p) = 580;
    if (kind == DEV_PAD) {
        uint8_t g[16];
        host_pad_guid(pad, g);
        memcpy(G2H(p + 4), g, 16);
        memcpy(G2H(p + 20), GUID_PAD_PRODUCT, 16);
        MEM32(p + 36) = PAD_DEVTYPE;
        snprintf((char *)G2H(p + 40), 260, "Manette %d (PS2VITA)", pad + 1);
        strcpy((char *)G2H(p + 300), "Manette Xbox (XInput)");
        *(uint16_t *)G2H(p + 576) = 1;                            /* wUsagePage : Generic Desktop */
        *(uint16_t *)G2H(p + 578) = 5;                            /* wUsage : Game Pad */
        return;
    }
    memcpy(G2H(p + 4), kind == DEV_KEYBOARD ? GUID_KEYBOARD : GUID_MOUSE, 16);
    memcpy(G2H(p + 20), kind == DEV_KEYBOARD ? GUID_KEYBOARD : GUID_MOUSE, 16);
    MEM32(p + 36) = kind == DEV_KEYBOARD ? 0x0413u : 0x0112u;   /* DI8DEVTYPE_KEYBOARD / DI8DEVTYPE_MOUSE */
    const char *name = kind == DEV_KEYBOARD ? "Clavier" : "Souris";
    strcpy((char *)G2H(p + 40), name);
    strcpy((char *)G2H(p + 300), name);
}

/* ===================== IDirectInputDevice8A ===================== */

#define KIND(this) MEM32((this) + 4)
#define PADNO(this) ((int)MEM32((this) + 8))

/* Plage des axes de chaque manette (DIPROP_RANGE ; 0..65535 par défaut, comme DirectInput). */
static int32_t s_range_min[HOST_PAD_MAX], s_range_max[HOST_PAD_MAX] = {65535, 65535, 65535, 65535};

static void dv_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, DI_OK); }
static void dv_AddRef(void) { STDCALL_RET(1, 1); }
static void dv_Release(void) { TRACE("  dinput Device::Release"); STDCALL_RET(1, 0); }
static void dv_GetCapabilities(void) {
    uint32_t p = ARG(1), size = MEM32(p);
    memset((char *)G2H(p) + 4, 0, size > 4 ? size - 4 : 0);
    if (KIND(ARG(0)) == DEV_PAD) {
        MEM32(p + 4) = host_pad_connected(PADNO(ARG(0))) ? 1u : 0u;   /* DIDC_ATTACHED */
        MEM32(p + 8) = PAD_DEVTYPE;
        MEM32(p + 12) = 5;                                            /* axes */
        MEM32(p + 16) = 10;                                           /* boutons */
        MEM32(p + 20) = 1;                                            /* chapeaux */
        STDCALL_RET(2, DI_OK);
        return;
    }
    MEM32(p + 4) = 1;                                             /* DIDC_ATTACHED */
    MEM32(p + 8) = KIND(ARG(0)) == DEV_KEYBOARD ? 0x0413u : 0x0112u;
    MEM32(p + 12) = KIND(ARG(0)) == DEV_KEYBOARD ? 0 : 2;        /* axes */
    MEM32(p + 16) = KIND(ARG(0)) == DEV_KEYBOARD ? 128 : 3;      /* boutons */
    STDCALL_RET(2, DI_OK);
}
/* EnumObjects : le jeu en a besoin. Son rappel retient le plus grand code DIK vu et
 * ignore ensuite toute touche dont le code n'est pas inférieur : sans énumération,
 * aucune touche n'est jamais prise en compte. On énumère donc les touches d'un clavier
 * 105 touches, comme le vrai DirectInput (GUID_Key, dwOfs = code DIK, nom de la touche). */
static const uint8_t GUID_KEY[16] = {0x20,0x82,0x72,0x55,0x3C,0xD3,0xCF,0x11,0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00};
static const uint8_t EXTENDED_KEYS[] = {0x9C, 0x9D, 0xB5, 0xB7, 0xB8, 0xC5, 0xC7, 0xC8, 0xC9, 0xCB, 0xCD, 0xCF,
                                        0xD0, 0xD1, 0xD2, 0xD3, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE3};
#define DIDOI_SIZE 316u

/* Objets d'une manette : 5 axes, 1 chapeau, 10 boutons, aux décalages de DIJOYSTATE2.
 * GUID_XAxis..GUID_POV = {A36D02xx-C9F3-11CF-BFC7-444553540000}. */
static const uint8_t GUID_AXIS_BASE[16] = {0xE0,0x02,0x6D,0xA3,0xF3,0xC9,0xCF,0x11,0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00};

static void pad_enum_objects(uint32_t cb, uint32_t ref, uint32_t flags) {
    static const struct { uint8_t guid_lo; uint32_t ofs, type; uint16_t page, usage; const char *name; } obj[] = {
        {0xE0, 0, 0x002, 1, 0x30, "Axe X"}, {0xE1, 4, 0x102, 1, 0x31, "Axe Y"}, {0xE2, 8, 0x202, 1, 0x32, "Axe Z"},
        {0xF4, 12, 0x302, 1, 0x33, "Rotation X"}, {0xF5, 16, 0x402, 1, 0x34, "Rotation Y"},
        {0xF2, 32, 0x010, 1, 0x39, "Croix"},
    };
    static const char *bnames[10] = {"A", "B", "X", "Y", "LB", "RB", "Back", "Start", "Stick gauche", "Stick droit"};
    uint32_t want = flags & 0xFF;
    uint32_t inst = host_alloc(DIDOI_SIZE, 1);
    int count = 0, stop = 0;
    for (int i = 0; i < 6 + 10 && !stop; i++) {
        uint8_t guid[16];
        uint32_t ofs, type;
        uint16_t page, usage;
        const char *name;
        memcpy(guid, GUID_AXIS_BASE, 16);
        if (i < 6) {
            guid[0] = obj[i].guid_lo; ofs = obj[i].ofs; type = obj[i].type;
            page = obj[i].page; usage = obj[i].usage; name = obj[i].name;
        } else {
            int b = i - 6;
            guid[0] = 0xF0;                                         /* GUID_Button */
            ofs = 48u + (uint32_t)b; type = 0x004u | ((uint32_t)b << 8);
            page = 9; usage = (uint16_t)(b + 1); name = bnames[b];
        }
        if (want && !(type & want & 0x1F)) continue;
        memset(G2H(inst), 0, DIDOI_SIZE);
        MEM32(inst) = DIDOI_SIZE;
        memcpy(G2H(inst + 4), guid, 16);
        MEM32(inst + 20) = ofs;
        MEM32(inst + 24) = type;
        MEM32(inst + 28) = (type & 3) ? 0x100u : 0u;                /* DIDOI_ASPECTPOSITION */
        snprintf((char *)G2H(inst + 32), 260, "%s", name);
        *(uint16_t *)G2H(inst + 304) = page;
        *(uint16_t *)G2H(inst + 306) = usage;
        uint32_t args[2] = { inst, ref };
        count++;
        if (host_call_guest(cb, 2, args) != DIENUM_CONTINUE) stop = 1;
    }
    host_free(inst);
    host_log("  DirectInput EnumObjects(manette, drapeaux 0x%X) : %d objets", flags, count);
}

static void dv_EnumObjects(void) {
    uint32_t self = ARG(0), cb = ARG(1), ref = ARG(2);
    TRACE("  dinput Device::EnumObjects(drapeaux 0x%X)", ARG(3));
    if (KIND(self) == DEV_PAD) { pad_enum_objects(cb, ref, ARG(3)); STDCALL_RET(4, DI_OK); return; }
    if (KIND(self) != DEV_KEYBOARD) { STDCALL_RET(4, DI_OK); return; }
    uint32_t inst = host_alloc(DIDOI_SIZE, 1);
    int count = 0;
    for (uint32_t i = 1; i < 0x59 + sizeof EXTENDED_KEYS; i++) {
        uint32_t dik = i < 0x59 ? i : EXTENDED_KEYS[i - 0x59];
        char name[64];
        snprintf(name, sizeof name, "Touche 0x%02X", dik);
        memset(G2H(inst), 0, DIDOI_SIZE);
        MEM32(inst) = DIDOI_SIZE;
        memcpy(G2H(inst + 4), GUID_KEY, 16);
        MEM32(inst + 20) = dik;                         /* dwOfs */
        MEM32(inst + 24) = 0x0Cu | (dik << 8);          /* dwType : DIDFT_PSHBUTTON | instance */
        snprintf((char *)G2H(inst + 32), 260, "%s", name);
        uint32_t args[2] = { inst, ref };
        count++;
        if (host_call_guest(cb, 2, args) != DIENUM_CONTINUE) break;
    }
    host_free(inst);
    host_log("  DirectInput EnumObjects(clavier) : %d touches énumérées", count);
    STDCALL_RET(4, DI_OK);
}
/* Propriétés : rguidProp est un petit entier (MAKEDIPROP). DIPROPHEADER (16 octets) puis valeurs. */
static void dv_GetProperty(void) {
    uint32_t self = ARG(0), prop = ARG(1), p = ARG(2);
    TRACE("  dinput Device::GetProperty(%u)", prop);
    if (KIND(self) != DEV_PAD) { STDCALL_RET(3, DIERR_UNSUPPORTED); return; }
    int pad = PADNO(self);
    switch (prop) {
    case 4: MEM32(p + 16) = (uint32_t)s_range_min[pad]; MEM32(p + 20) = (uint32_t)s_range_max[pad]; break; /* RANGE */
    case 5: MEM32(p + 16) = 0; break;                                                                   /* DEADZONE */
    case 6: MEM32(p + 16) = 10000; break;                                                               /* SATURATION */
    default: STDCALL_RET(3, DIERR_UNSUPPORTED); return;
    }
    STDCALL_RET(3, DI_OK);
}
static void dv_SetProperty(void) {
    uint32_t self = ARG(0), prop = ARG(1), p = ARG(2);
    TRACE("  dinput Device::SetProperty(%u)", prop);
    if (KIND(self) == DEV_PAD && prop == 4) {
        int pad = PADNO(self);
        s_range_min[pad] = (int32_t)MEM32(p + 16);
        s_range_max[pad] = (int32_t)MEM32(p + 20);
        host_log("  manette %d : plage des axes %d..%d", pad, s_range_min[pad], s_range_max[pad]);
    }
    STDCALL_RET(3, DI_OK);
}
static void dv_Acquire(void) {
    InterlockedIncrement(&s_n_acquire);
    if (KIND(ARG(0)) == DEV_PAD && !host_pad_connected(PADNO(ARG(0)))) { STDCALL_RET(1, DIERR_UNPLUGGED); return; }
    STDCALL_RET(1, DI_OK);
}
static void dv_Unacquire(void) { STDCALL_RET(1, DI_OK); }

/* Touches scriptées pour les essais automatiques : PES5_KEYS="400:DOWN,500:RETURN:10,..."
 * (image de début : touche [: nombre d'images, 6 par défaut]). L'image = compteur de Present. */
typedef struct { uint32_t frame, dik, len; } ScriptKey;
static ScriptKey s_script[64];
static int s_nscript = -1;

static uint32_t dik_from_name(const char *n) {
    static const struct { const char *name; uint32_t dik; } k[] = {
        {"ESCAPE", 0x01}, {"RETURN", 0x1C}, {"ENTER", 0x1C}, {"SPACE", 0x39}, {"UP", 0xC8}, {"DOWN", 0xD0},
        {"LEFT", 0xCB}, {"RIGHT", 0xCD}, {"A", 0x1E}, {"C", 0x2E}, {"D", 0x20}, {"E", 0x12}, {"Q", 0x10},
        {"S", 0x1F}, {"W", 0x11}, {"X", 0x2D}, {"Z", 0x2C}, {"TAB", 0x0F}, {"BACK", 0x0E},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (strcasecmp(k[i].name, n) == 0) return k[i].dik;
    return (uint32_t)strtoul(n, NULL, 0);
}

static void load_script(void) {
    s_nscript = 0;
    const char *env = getenv("PES5_KEYS");
    if (!env) return;
    for (const char *p = env; *p && s_nscript < 64;) {
        char item[64];
        size_t n = strcspn(p, ",");
        snprintf(item, sizeof item, "%.*s", (int)(n < 63 ? n : 63), p);
        p += n + (p[n] == ',');
        char *c1 = strchr(item, ':');
        if (!c1) continue;
        *c1++ = 0;
        char *c2 = strchr(c1, ':');
        if (c2) *c2++ = 0;
        s_script[s_nscript].frame = (uint32_t)strtoul(item, NULL, 10);
        s_script[s_nscript].dik = dik_from_name(c1);
        s_script[s_nscript].len = c2 ? (uint32_t)strtoul(c2, NULL, 10) : 6;
        s_nscript++;
    }
    host_log("  touches scriptées : %d", s_nscript);
}

uint32_t host_frame_count(void);

/* Valeur d'axe DirectInput depuis -32768..32767, dans la plage demandée (0..65535 par défaut). */
static uint32_t pad_axis(int pad, int32_t v) {
    double n = ((double)v + 32768.0) / 65535.0;
    if (n < 0) n = 0;
    if (n > 1) n = 1;
    return (uint32_t)(int32_t)(s_range_min[pad] + n * (double)(s_range_max[pad] - s_range_min[pad]) + 0.5);
}

/* Croix -> chapeau en centièmes de degré (0 = haut, 9000 = droite ; 0xFFFFFFFF = centré). */
static uint32_t pad_pov(uint16_t b) {
    int up = (b & PAD_UP) != 0, down = (b & PAD_DOWN) != 0, left = (b & PAD_LEFT) != 0, right = (b & PAD_RIGHT) != 0;
    if (up && down) up = down = 0;
    if (left && right) left = right = 0;
    if (up) return right ? 4500u : left ? 31500u : 0u;
    if (down) return right ? 13500u : left ? 22500u : 18000u;
    if (right) return 9000u;
    if (left) return 27000u;
    return 0xFFFFFFFFu;
}

/* DIJOYSTATE(2) : lX lY lZ lRx lRy lRz, curseurs[2] (24), chapeaux[4] (32), boutons (48). */
static uint32_t pad_state(uint32_t self, uint32_t size, uint8_t *out) {
    int pad = PADNO(self);
    HostPad st;
    if (!host_pad_read(pad, &st)) return DIERR_INPUTLOST;
    if (!game_has_focus() && !getenv("PES5_PAD")) memset(&st, 0, sizeof st);
    memset(out, 0, size);
    if (size < 80) return DI_OK;
    uint32_t d[12];
    d[0] = pad_axis(pad, st.lx);
    d[1] = pad_axis(pad, -(int32_t)st.ly - 1);                       /* vers le haut = minimum */
    d[2] = pad_axis(pad, ((int32_t)st.lt - (int32_t)st.rt) * 128);   /* gâchette gauche = Z+, droite = Z- */
    d[3] = pad_axis(pad, st.rx);
    d[4] = pad_axis(pad, -(int32_t)st.ry - 1);
    d[5] = pad_axis(pad, 0);
    d[6] = d[7] = 0;
    d[8] = pad_pov(st.buttons);
    d[9] = d[10] = d[11] = 0xFFFFFFFFu;
    memcpy(out, d, sizeof d);
    static const uint16_t order[10] = {PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_BACK, PAD_START, PAD_LS, PAD_RS};
    for (int k = 0; k < 10; k++) if (st.buttons & order[k]) out[48 + k] = 0x80;
    return DI_OK;
}

static void dv_GetDeviceState(void) {
    uint32_t self = ARG(0), size = ARG(1), buf = ARG(2);
    uint8_t *out = (uint8_t *)G2H(buf);
    if (KIND(self) == DEV_PAD) { STDCALL_RET(3, pad_state(self, size, out)); return; }
    if (InterlockedIncrement(&s_n_state) == 1)
        host_log("  GetDeviceState(%s, %u octets, tampon 0x%08X) appelé depuis le thread hôte %lu, retour vers 0x%08X",
                 KIND(self) == DEV_KEYBOARD ? "clavier" : "souris", size, buf, host_os_thread_id(), MEM32(g_esp));
    s_state_size = size;
    memset(out, 0, size);
    int focus = game_has_focus();
    if (KIND(self) == DEV_KEYBOARD) {
        /* Codes DIK = codes de balayage ; au-delà de 0x80 : touches étendues (préfixe E0). */
        for (uint32_t dik = 1; dik < size && dik < 256 && focus; dik++) {
            uint32_t scan = dik < 0x80 ? dik : (0xE000u | (dik & 0x7Fu));
            (void)scan;
            if (host_os_key_down(dik)) out[dik] = 0x80;
        }
        if (s_nscript < 0) load_script();
        uint32_t frame = host_frame_count();
        for (int i = 0; i < s_nscript; i++)
            if (frame >= s_script[i].frame && frame < s_script[i].frame + s_script[i].len && s_script[i].dik < size) {
                out[s_script[i].dik] = 0x80;
                if (frame == s_script[i].frame) host_log("  touche scriptée 0x%02X enfoncée (image %u)", s_script[i].dik, frame);
            }
    } else if (focus && size >= 16) {
        /* pas de souris dans la couche portable */
    }
    STDCALL_RET(3, DI_OK);
}
/* Buffered reads (PMW2 reads every device this way): events = differences from the last state read.
 * DIDEVICEOBJECTDATA (DirectInput 8, 20 bytes): dwOfs, dwData, dwTimeStamp, dwSequence, uAppData. */
void pmw2_virtual_input(uint8_t keys[256], int32_t *dx, int32_t *dy, uint8_t buttons[4]);
static uint8_t s_prev_keys[256], s_prev_mb[4], s_k_now[256], s_mb_now[4];
static int32_t s_pend_dx, s_pend_dy;
static uint32_t s_seq, s_sample_frame = 0xFFFFFFFFu;
static void sample_input(void) {                   /* one sample per frame, shared by keyboard and mouse */
    uint32_t frame = host_frame_count();
    if (frame == s_sample_frame) return;
    s_sample_frame = frame;
    int32_t dx = 0, dy = 0;
    memset(s_k_now, 0, sizeof s_k_now); memset(s_mb_now, 0, sizeof s_mb_now);
    if (game_has_focus()) pmw2_virtual_input(s_k_now, &dx, &dy, s_mb_now);
    if (s_nscript < 0) load_script();
    for (int i = 0; i < s_nscript; i++)
        if (frame >= s_script[i].frame && frame < s_script[i].frame + s_script[i].len) {
            s_k_now[s_script[i].dik & 255] = 1;
            if (frame == s_script[i].frame) host_log("  scripted key 0x%02X down (frame %u)", s_script[i].dik, frame);
        }
    s_pend_dx += dx; s_pend_dy += dy;
}
static void dv_GetDeviceData(void) {
    InterlockedIncrement(&s_n_data);
    uint32_t self = ARG(0), cb = ARG(1), out = ARG(2), pn = ARG(3);
    s_data_obj_size = cb;
    s_data_flags = ARG(4);
    uint32_t max = pn ? MEM32(pn) : 0, n = 0;
    if (!out || !pn || KIND(self) == DEV_PAD) { if (pn) MEM32(pn) = 0; STDCALL_RET(5, DI_OK); return; }
    sample_input();
    uint32_t t = host_os_ticks_ms();
#define EMIT(ofs, data) do { uint32_t e = out + n * cb; MEM32(e) = (ofs); MEM32(e + 4) = (uint32_t)(data); \
        MEM32(e + 8) = t; MEM32(e + 12) = ++s_seq; if (cb >= 20) MEM32(e + 16) = 0; n++; } while (0)
    if (KIND(self) == DEV_KEYBOARD) {
        for (int k = 1; k < 256 && n < max; k++)
            if (s_k_now[k] != s_prev_keys[k]) { EMIT((uint32_t)k, s_k_now[k] ? 0x80u : 0u); s_prev_keys[k] = s_k_now[k]; }
    } else if (KIND(self) == DEV_MOUSE) {
        if (s_pend_dx && n < max) { EMIT(0u, s_pend_dx); s_pend_dx = 0; }
        if (s_pend_dy && n < max) { EMIT(4u, s_pend_dy); s_pend_dy = 0; }
        for (int b = 0; b < 4 && n < max; b++)
            if (s_mb_now[b] != s_prev_mb[b]) { EMIT(12u + (uint32_t)b, s_mb_now[b] ? 0x80u : 0u); s_prev_mb[b] = s_mb_now[b]; }
    }
#undef EMIT
    MEM32(pn) = n;
    STDCALL_RET(5, DI_OK);
}
static void dv_SetDataFormat(void) { TRACE("  dinput Device::SetDataFormat"); STDCALL_RET(2, DI_OK); }
static void dv_SetEventNotification(void) { STDCALL_RET(2, DI_OK); }
static void dv_SetCooperativeLevel(void) { TRACE("  dinput Device::SetCooperativeLevel(0x%X)", ARG(2)); STDCALL_RET(3, DI_OK); }
static void dv_GetObjectInfo(void) { STDCALL_RET(4, DIERR_UNSUPPORTED); }
static void dv_GetDeviceInfo(void) { fill_instance(ARG(1), (int)KIND(ARG(0)), PADNO(ARG(0))); STDCALL_RET(2, DI_OK); }
static void dv_RunControlPanel(void) { STDCALL_RET(3, DI_OK); }
static void dv_Initialize(void) { STDCALL_RET(4, DI_OK); }
static void dv_CreateEffect(void) { if (ARG(3)) MEM32(ARG(3)) = 0; STDCALL_RET(5, DIERR_UNSUPPORTED); }
static void dv_EnumEffects(void) { STDCALL_RET(4, DI_OK); }
static void dv_GetEffectInfo(void) { STDCALL_RET(3, DIERR_UNSUPPORTED); }
static void dv_GetForceFeedbackState(void) { STDCALL_RET(2, DIERR_UNSUPPORTED); }
static void dv_SendForceFeedbackCommand(void) { STDCALL_RET(2, DIERR_UNSUPPORTED); }
static void dv_EnumCreatedEffectObjects(void) { STDCALL_RET(4, DI_OK); }
static void dv_Escape(void) { STDCALL_RET(2, DIERR_UNSUPPORTED); }
static void dv_Poll(void) {
    InterlockedIncrement(&s_n_poll);
    if (KIND(ARG(0)) == DEV_PAD && !host_pad_connected(PADNO(ARG(0)))) { STDCALL_RET(1, DIERR_INPUTLOST); return; }
    STDCALL_RET(1, DI_OK);
}
static void dv_SendDeviceData(void) { STDCALL_RET(5, DIERR_UNSUPPORTED); }
static void dv_EnumEffectsInFile(void) { STDCALL_RET(5, DIERR_UNSUPPORTED); }
static void dv_WriteEffectToFile(void) { STDCALL_RET(5, DIERR_UNSUPPORTED); }
static void dv_BuildActionMap(void) { STDCALL_RET(4, DIERR_UNSUPPORTED); }
static void dv_SetActionMap(void) { STDCALL_RET(4, DIERR_UNSUPPORTED); }
static void dv_GetImageInfo(void) { STDCALL_RET(2, DIERR_UNSUPPORTED); }

#define M(n) { #n, dv_##n }
static const HostShim s_device[] = {
    M(QueryInterface), M(AddRef), M(Release), M(GetCapabilities), M(EnumObjects), M(GetProperty), M(SetProperty),
    M(Acquire), M(Unacquire), M(GetDeviceState), M(GetDeviceData), M(SetDataFormat), M(SetEventNotification),
    M(SetCooperativeLevel), M(GetObjectInfo), M(GetDeviceInfo), M(RunControlPanel), M(Initialize),
    M(CreateEffect), M(EnumEffects), M(GetEffectInfo), M(GetForceFeedbackState), M(SendForceFeedbackCommand),
    M(EnumCreatedEffectObjects), M(Escape), M(Poll), M(SendDeviceData), M(EnumEffectsInFile),
    M(WriteEffectToFile), M(BuildActionMap), M(SetActionMap), M(GetImageInfo),
};
#undef M

/* ===================== IDirectInput8A ===================== */

static void di_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, DI_OK); }
static void di_AddRef(void) { STDCALL_RET(1, 1); }
static void di_Release(void) { STDCALL_RET(1, 0); }

static int pad_from_guid(const uint8_t *guid) {
    for (int i = 0; i < HOST_PAD_MAX; i++) {
        uint8_t g[16];
        host_pad_guid(i, g);
        if (memcmp(guid, g, 16) == 0) return i;
    }
    return memcmp(guid, GUID_PAD_PRODUCT, 16) == 0 ? 0 : -1;
}

static void di_CreateDevice(void) {
    const uint8_t *guid = (const uint8_t *)G2H(ARG(1));
    int pad = pad_from_guid(guid);
    int kind = memcmp(guid, GUID_KEYBOARD, 16) == 0 ? DEV_KEYBOARD : memcmp(guid, GUID_MOUSE, 16) == 0 ? DEV_MOUSE
             : pad >= 0 ? DEV_PAD : 0;
    if (kind == DEV_PAD) host_log("  DirectInput CreateDevice(manette %d)", pad);
    else host_log("  DirectInput CreateDevice(%s)", kind == DEV_KEYBOARD ? "clavier" : kind == DEV_MOUSE ? "souris" : "inconnu");
    if (!kind) { MEM32(ARG(2)) = 0; STDCALL_RET(4, DIERR_DEVICENOTREG); return; }
    uint32_t dev = host_com_object("IDirectInputDevice8A", s_device, 32, 8);
    MEM32(dev + 4) = (uint32_t)kind;
    MEM32(dev + 8) = (uint32_t)(pad < 0 ? 0 : pad);
    MEM32(ARG(2)) = dev;
    STDCALL_RET(4, DI_OK);
}

static void di_EnumDevices(void) {
    uint32_t type = ARG(1), cb = ARG(2), ref = ARG(3);
    /* 0 = tout, 2 = pointeurs, 3 = claviers, 4 = manettes (DI8DEVCLASS_*). */
    int kinds[2 + HOST_PAD_MAX], pads[2 + HOST_PAD_MAX], n = 0;
    if (type == 0 || type == 3) { kinds[n] = DEV_KEYBOARD; pads[n++] = 0; }
    if (type == 0 || type == 2) { kinds[n] = DEV_MOUSE; pads[n++] = 0; }
    if (type == 0 || type == 4)
        for (int i = 0; i < HOST_PAD_MAX; i++)
            if (0 && host_pad_connected(i)) { kinds[n] = DEV_PAD; pads[n++] = i; }   /* PMW2: pad -> keyboard + mouse */
    static uint32_t last_type = 0xFFFFFFFFu;
    static int last_n = -1;
    if (type != last_type || n != last_n) host_log("  DirectInput EnumDevices(classe %u) : %d périphérique(s)", type, n);
    last_type = type;
    last_n = n;
    uint32_t inst = host_alloc(580, 1);
    for (int i = 0; i < n; i++) {
        fill_instance(inst, kinds[i], pads[i]);
        uint32_t args[2] = { inst, ref };
        if (host_call_guest(cb, 2, args) != DIENUM_CONTINUE) break;
    }
    host_free(inst);
    STDCALL_RET(5, DI_OK);
}
static void di_GetDeviceStatus(void) {
    int pad = pad_from_guid((const uint8_t *)G2H(ARG(1)));
    STDCALL_RET(2, pad >= 0 && !host_pad_connected(pad) ? DI_NOTATTACHED : DI_OK);
}
static void di_RunControlPanel(void) { STDCALL_RET(3, DI_OK); }
static void di_Initialize(void) { STDCALL_RET(3, DI_OK); }
static void di_FindDevice(void) { STDCALL_RET(4, DIERR_DEVICENOTREG); }
static void di_EnumDevicesBySemantics(void) { STDCALL_RET(6, DI_OK); }
static void di_ConfigureDevices(void) { STDCALL_RET(5, DIERR_UNSUPPORTED); }

#define M(n) { #n, di_##n }
static const HostShim s_dinput[] = {
    M(QueryInterface), M(AddRef), M(Release), M(CreateDevice), M(EnumDevices), M(GetDeviceStatus),
    M(RunControlPanel), M(Initialize), M(FindDevice), M(EnumDevicesBySemantics), M(ConfigureDevices),
};
#undef M

static void w_DirectInput8Create(void) {
    s_trace = getenv("PES5_TRACE_INPUT") != NULL;
    uint32_t obj = host_com_object("IDirectInput8A", s_dinput, 11, 0);
    host_log("  DirectInput8Create(version 0x%X) -> DirectInput émulé", ARG(1));
    MEM32(ARG(3)) = obj;
    STDCALL_RET(5, DI_OK);
}

const HostShim host_port_dinput8_shims[] = { {"DirectInput8Create", w_DirectInput8Create} };
const size_t host_port_dinput8_shim_count = 1;
