/* Direct3D 8 de la couche portable : l'objet IDirect3D8 (adaptateur, modes d'affichage,
 * formats, capacités). CreateDevice crée le périphérique sur OpenGL / vitaGL
 * (host_port_d3d8_dev.c).
 *
 * Capacités annoncées : celles relevées sur le PC de développement avec le vrai
 * d3d8.dll (vertex shaders 1.1, pixel shaders 1.4, 8 étages de texture…), pour que le
 * jeu prenne les mêmes chemins que la version PC vérifiée, sauf la taille maximale
 * des textures (4096, limite de la Vita). Choix à revoir à l'étape graphique. */
#include "host_port.h"

#define D3D_OK_ 0u
#define D3DERR_NOTAVAILABLE_ 0x8876086Au
#define D3DERR_INVALIDCALL_ 0x8876086Cu

enum { FMT_R8G8B8 = 20, FMT_A8R8G8B8 = 21, FMT_X8R8G8B8 = 22, FMT_R5G6B5 = 23, FMT_X1R5G5B5 = 24, FMT_A1R5G5B5 = 25,
       FMT_A4R4G4B4 = 26, FMT_A8 = 28, FMT_L8 = 50, FMT_A8L8 = 51, FMT_D24S8 = 75, FMT_D24X8 = 77, FMT_D16 = 80 };
#define FOURCC(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

static const uint16_t RES[][2] = { {640, 480}, {800, 600}, {960, 544}, {1024, 768} };
static const uint32_t DISPLAY_FMTS[] = { FMT_X8R8G8B8, FMT_R5G6B5 };
#define NRES (sizeof RES / sizeof RES[0])
#define NMODES (NRES * 2)

static void fill_mode(uint32_t p, uint32_t i) {
    MEM32(p + 0) = RES[i / 2][0];
    MEM32(p + 4) = RES[i / 2][1];
    MEM32(p + 8) = 60;
    MEM32(p + 12) = DISPLAY_FMTS[i % 2];
}

static int is_display_fmt(uint32_t f) { return f == FMT_X8R8G8B8 || f == FMT_R5G6B5 || f == FMT_A8R8G8B8; }

static int texture_fmt_ok(uint32_t f) {
    switch (f) {
    case FMT_A8R8G8B8: case FMT_X8R8G8B8: case FMT_R5G6B5: case FMT_X1R5G5B5: case FMT_A1R5G5B5: case FMT_A4R4G4B4:
    case FMT_A8: case FMT_L8: case FMT_A8L8: return 1;
    }
    return f == FOURCC('D', 'X', 'T', '1') || f == FOURCC('D', 'X', 'T', '3') || f == FOURCC('D', 'X', 'T', '5');
}

/* ===================== IDirect3D8 ===================== */

static void d3_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, D3D_OK_); }
static void d3_AddRef(void) { STDCALL_RET(1, 1); }
static void d3_Release(void) { STDCALL_RET(1, 0); }
static void d3_RegisterSoftwareDevice(void) { STDCALL_RET(2, D3DERR_INVALIDCALL_); }
static void d3_GetAdapterCount(void) { STDCALL_RET(1, 1); }

/* D3DADAPTER_IDENTIFIER8 : Driver[512], Description[512], DriverVersion (8), VendorId,
 * DeviceId, SubSysId, Revision, DeviceIdentifier (GUID), WHQLLevel. */
static void d3_GetAdapterIdentifier(void) {
    uint32_t p = ARG(3);
    memset(G2H(p), 0, 1068);
    strcpy((char *)G2H(p), "vitagl.dll");
    strcpy((char *)G2H(p + 512), "PS Vita (vitaGL) - portage PS2VITA");
    MEM32(p + 1024) = 0x00010000u;
    MEM32(p + 1032) = 0x1010u;                                  /* VendorId : Imagination Technologies */
    MEM32(p + 1036) = 0x0543u;
    MEM32(p + 1064) = 1;
    STDCALL_RET(4, D3D_OK_);
}
static void d3_GetAdapterModeCount(void) { STDCALL_RET(2, ARG(1) == 0 ? (uint32_t)NMODES : 0u); }
static void d3_EnumAdapterModes(void) {
    if (ARG(1) != 0 || ARG(2) >= NMODES) { STDCALL_RET(4, D3DERR_INVALIDCALL_); return; }
    fill_mode(ARG(3), ARG(2));
    STDCALL_RET(4, D3D_OK_);
}
static void d3_GetAdapterDisplayMode(void) {
    fill_mode(ARG(2), 4);                                       /* 960x544, X8R8G8B8 */
    STDCALL_RET(3, D3D_OK_);
}
static void d3_CheckDeviceType(void) {
    uint32_t type = ARG(2), disp = ARG(3), bb = ARG(4);
    int ok = type == 1 /* HAL */ && is_display_fmt(disp) && is_display_fmt(bb);
    STDCALL_RET(6, ok ? D3D_OK_ : D3DERR_NOTAVAILABLE_);
}
static void d3_CheckDeviceFormat(void) {
    uint32_t usage = ARG(4), rtype = ARG(5), fmt = ARG(6);
    int ok;
    if (usage & 0x2u) ok = fmt == FMT_D16 || fmt == FMT_D24S8 || fmt == FMT_D24X8;           /* DEPTHSTENCIL */
    else if (usage & 0x1u) ok = fmt == FMT_A8R8G8B8 || fmt == FMT_X8R8G8B8 || fmt == FMT_R5G6B5; /* RENDERTARGET */
    else if (rtype == 4 /* VOLUMETEXTURE */) ok = 0;
    else ok = texture_fmt_ok(fmt);
    STDCALL_RET(7, ok ? D3D_OK_ : D3DERR_NOTAVAILABLE_);
}
static void d3_CheckDeviceMultiSampleType(void) { STDCALL_RET(6, ARG(5) == 0 ? D3D_OK_ : D3DERR_NOTAVAILABLE_); }
static void d3_CheckDepthStencilMatch(void) { STDCALL_RET(6, D3D_OK_); }

/* D3DCAPS8 : 53 champs de 4 octets (212 octets), valeurs relevées sur le PC de
 * développement (voir docs/portage-vita.md), textures limitées à 4096. */
static const uint32_t CAPS8[53] = {
    0x00000001, 0x00000000, 0x00020000, 0x200A0000, 0x000000A0, 0x8000000F,
    0x00000001, 0x001BBEF0, 0x003F8CF2, 0x0C736193, 0x000000FF, 0x00001FFF,
    0x00001FFF, 0x000000FF, 0x00084208, 0x0001EC45, 0x0703073F, 0x03030300,
    0x07030700, 0x0000003F, 0x0000003F, 0x0000001F, 0x00001000, 0x00001000,
    0x00000000, 0x00002000, 0x00002000, 0x00000001, 0x501502F9, 0xC7000000,
    0xC7000000, 0x47000000, 0x47000000, 0x00000000, 0x000000FF, 0x00100008,
    0x03FFFFFF, 0x00000008, 0x00000008, 0x0000007B, 0x00000008, 0x00000006,
    0x00000004, 0x00000000, 0x43800000, 0x00555555, 0x00FFFFFF, 0x00000010,
    0x000001FC, 0xFFFE0101, 0x00000100, 0xFFFF0104, 0x7F7FFFFF,
};
void host_port_d3d8_fill_caps(uint32_t p, uint32_t adapter) {
    for (int i = 0; i < 53; i++) MEM32(p + 4u * (uint32_t)i) = CAPS8[i];
    MEM32(p + 4) = adapter;                                     /* AdapterOrdinal */
}
static void d3_GetDeviceCaps(void) {
    host_port_d3d8_fill_caps(ARG(3), ARG(1));
    STDCALL_RET(4, D3D_OK_);
}
static void d3_GetAdapterMonitor(void) { STDCALL_RET(2, 0x00050001u); }

/* D3DPRESENT_PARAMETERS : largeur, hauteur, format, nombre de tampons, multi-échantillonnage,
 * effet d'échange, fenêtre, fenêtré, profondeur auto, format de profondeur, drapeaux,
 * fréquence, intervalle. */
uint32_t host_port_d3d8_create_device(uint32_t pp);

static void d3_CreateDevice(void) {
    uint32_t pp = ARG(5);
    host_log("  IDirect3D8::CreateDevice : tampon arrière %ux%u, format %u, %s, profondeur %s (format %u)",
             MEM32(pp), MEM32(pp + 4), MEM32(pp + 8), MEM32(pp + 28) ? "fenêtré" : "plein écran",
             MEM32(pp + 32) ? "auto" : "non", MEM32(pp + 36));
    uint32_t dev = host_port_d3d8_create_device(pp);
    MEM32(ARG(6)) = dev;
    STDCALL_RET(7, dev ? D3D_OK_ : D3DERR_NOTAVAILABLE_);
}

static const HostShim s_d3d8[] = {
    {"QueryInterface", d3_QueryInterface}, {"AddRef", d3_AddRef}, {"Release", d3_Release},
    {"RegisterSoftwareDevice", d3_RegisterSoftwareDevice}, {"GetAdapterCount", d3_GetAdapterCount},
    {"GetAdapterIdentifier", d3_GetAdapterIdentifier}, {"GetAdapterModeCount", d3_GetAdapterModeCount},
    {"EnumAdapterModes", d3_EnumAdapterModes}, {"GetAdapterDisplayMode", d3_GetAdapterDisplayMode},
    {"CheckDeviceType", d3_CheckDeviceType}, {"CheckDeviceFormat", d3_CheckDeviceFormat},
    {"CheckDeviceMultiSampleType", d3_CheckDeviceMultiSampleType}, {"CheckDepthStencilMatch", d3_CheckDepthStencilMatch},
    {"GetDeviceCaps", d3_GetDeviceCaps}, {"GetAdapterMonitor", d3_GetAdapterMonitor}, {"CreateDevice", d3_CreateDevice},
};

static uint32_t s_d3d;
uint32_t host_port_d3d8_object(void) { return s_d3d; }

static void w_Direct3DCreate8(void) {
    uint32_t obj = s_d3d ? s_d3d : host_com_object("IDirect3D8", s_d3d8, 16, 0);
    s_d3d = obj;
    host_log("  Direct3DCreate8(%u) -> Direct3D 8 de la couche portable", ARG(0));
    STDCALL_RET(1, obj);
}

const HostShim host_port_d3d8_shims[] = { {"Direct3DCreate8", w_Direct3DCreate8} };
const size_t host_port_d3d8_shim_count = 1;
