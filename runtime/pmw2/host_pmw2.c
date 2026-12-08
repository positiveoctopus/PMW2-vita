/* PMW2-specific imports and stubs for the portable layer (runtime/port).
 *   dsound.dll!DirectSoundCreate8 -> the emulated IDirectSound8 (runtime/common/host_dsound.c)
 *   binkw32.dll                   -> no movie yet: BinkOpen fails, so the game skips its videos
 *   patch.dll!#1 (dummy1)         -> never called (it only makes Windows load patch.dll)
 *   comctl32.dll!InitCommonControls
 * plus rc_bad_target (calls to junk addresses in the translation, see tools/pmw2/fix_c.py). */
#include "host_port.h"

uint32_t host_dsound_create(void);

static void w_DirectSoundCreate8(void) {
    uint32_t out = ARG(1);
    uint32_t obj = host_dsound_create();
    if (out) MEM32(out) = obj;
    host_log("  DirectSoundCreate8 -> emulated IDirectSound8");
    STDCALL_RET(3, 0);
}
static void w_InitCommonControls(void) { STDCALL_RET(0, 0); }
static void w_patch_dummy1(void) { CDECL_RET(0); }

/* Bink: movies are converted to H.264 + AAC for the Vita's hardware decoder (not done yet). Until then the
 * game is told the file can't be opened. */
static void w__BinkOpen_8(void) { host_log("  BinkOpen(\"%s\") -> no video yet", ARG(0) ? (const char *)G2H(ARG(0)) : ""); STDCALL_RET(2, 0); }
static void w__BinkClose_4(void) { STDCALL_RET(1, 0); }
static void w__BinkSetSoundSystem_8(void) { STDCALL_RET(2, 1); }
static void w__BinkOpenDirectSound_4(void) { STDCALL_RET(1, 0); }
static void w__BinkSetVolume_12(void) { STDCALL_RET(3, 0); }
static void w__BinkWait_4(void) { STDCALL_RET(1, 0); }
static void w__BinkDoFrame_4(void) { STDCALL_RET(1, 0); }
static void w__BinkNextFrame_4(void) { STDCALL_RET(1, 0); }
static void w__BinkCopyToBufferRect_44(void) { STDCALL_RET(11, 0); }

const HostShim host_port_pmw2_shims[] = {
    {"DirectSoundCreate8", w_DirectSoundCreate8},
    {"InitCommonControls", w_InitCommonControls},
    {"#1", w_patch_dummy1},
    {"_BinkOpen@8", w__BinkOpen_8}, {"_BinkClose@4", w__BinkClose_4},
    {"_BinkSetSoundSystem@8", w__BinkSetSoundSystem_8}, {"_BinkOpenDirectSound@4", w__BinkOpenDirectSound_4},
    {"_BinkSetVolume@12", w__BinkSetVolume_12}, {"_BinkWait@4", w__BinkWait_4},
    {"_BinkDoFrame@4", w__BinkDoFrame_4}, {"_BinkNextFrame@4", w__BinkNextFrame_4},
    {"_BinkCopyToBufferRect@44", w__BinkCopyToBufferRect_44},
};
const size_t host_port_pmw2_shim_count = sizeof host_port_pmw2_shims / sizeof host_port_pmw2_shims[0];

void rc_bad_target(unsigned va) {
    host_fatal("[CPU-bound: n/a] the game jumped to 0x%08X, which is no code (StarForce leftovers?)", va);
}

/* ---- IDirectSound3DBuffer: positions are accepted and ignored for now (the mixer plays buffers in 2D). ---- */
#define S_OK_ 0u
#define DS3D(name, nargs, body) static void b3_##name(void) { body; STDCALL_RET(nargs, S_OK_); }
DS3D(QueryInterface, 3, if (ARG(2)) MEM32(ARG(2)) = ARG(0))
static void b3_AddRef(void) { STDCALL_RET(1, 1); }
static void b3_Release(void) { STDCALL_RET(1, 0); }
DS3D(GetAllParameters, 2, if (ARG(1)) { memset((char *)G2H(ARG(1)) + 4, 0, 60); })
DS3D(GetConeAngles, 3, if (ARG(1)) MEM32(ARG(1)) = 360; if (ARG(2)) MEM32(ARG(2)) = 360)
DS3D(GetConeOrientation, 2, if (ARG(1)) memset(G2H(ARG(1)), 0, 12))
DS3D(GetConeOutsideVolume, 2, if (ARG(1)) MEM32(ARG(1)) = 0)
DS3D(GetMaxDistance, 2, if (ARG(1)) MEM32(ARG(1)) = 0x7F7FFFFFu)
DS3D(GetMinDistance, 2, if (ARG(1)) MEM32(ARG(1)) = 0x3F800000u)
DS3D(GetMode, 2, if (ARG(1)) MEM32(ARG(1)) = 0)
DS3D(GetPosition, 2, if (ARG(1)) memset(G2H(ARG(1)), 0, 12))
DS3D(GetVelocity, 2, if (ARG(1)) memset(G2H(ARG(1)), 0, 12))
DS3D(SetAllParameters, 3, )
DS3D(SetConeAngles, 4, )
DS3D(SetConeOrientation, 5, )
DS3D(SetConeOutsideVolume, 3, )
DS3D(SetMaxDistance, 3, )
DS3D(SetMinDistance, 3, )
DS3D(SetMode, 3, )
DS3D(SetPosition, 5, )
DS3D(SetVelocity, 5, )
#define M(n) {#n, b3_##n}
static const HostShim s_b3[] = {
    M(QueryInterface), M(AddRef), M(Release), M(GetAllParameters), M(GetConeAngles), M(GetConeOrientation),
    M(GetConeOutsideVolume), M(GetMaxDistance), M(GetMinDistance), M(GetMode), M(GetPosition), M(GetVelocity),
    M(SetAllParameters), M(SetConeAngles), M(SetConeOrientation), M(SetConeOutsideVolume), M(SetMaxDistance),
    M(SetMinDistance), M(SetMode), M(SetPosition), M(SetVelocity),
};
#undef M
uint32_t host_dsound_3dbuffer_object(void) { return host_com_object("IDirectSound3DBuffer", s_b3, 21, 0); }

/* Frames presented (Present of the D3D9 device; 0 until the device exists). */
volatile uint32_t g_host_frames;
uint32_t host_frame_count(void) { return g_host_frames; }

/* ---- IDirectSound3DListener: accepted and ignored (2D mix for now). ---- */
DS3D(GetDistanceFactor, 2, if (ARG(1)) MEM32(ARG(1)) = 0x3F800000u)
DS3D(GetDopplerFactor, 2, if (ARG(1)) MEM32(ARG(1)) = 0x3F800000u)
DS3D(GetOrientation, 3, if (ARG(1)) memset(G2H(ARG(1)), 0, 12); if (ARG(2)) memset(G2H(ARG(2)), 0, 12))
DS3D(GetRolloffFactor, 2, if (ARG(1)) MEM32(ARG(1)) = 0x3F800000u)
DS3D(SetDistanceFactor, 3, )
DS3D(SetDopplerFactor, 3, )
DS3D(SetOrientation, 8, )
DS3D(SetRolloffFactor, 3, )
DS3D(CommitDeferredSettings, 1, )
DS3D(GetAllParametersL, 2, )
DS3D(SetAllParametersL, 3, )
#define M(n) {#n, b3_##n}
static const HostShim s_l3[] = {
    M(QueryInterface), M(AddRef), M(Release), {"GetAllParameters", b3_GetAllParametersL}, M(GetDistanceFactor),
    M(GetDopplerFactor), M(GetOrientation), M(GetPosition), M(GetRolloffFactor), M(GetVelocity),
    {"SetAllParameters", b3_SetAllParametersL}, M(SetDistanceFactor), M(SetDopplerFactor), M(SetOrientation),
    M(SetPosition), M(SetRolloffFactor), M(SetVelocity), M(CommitDeferredSettings),
};
#undef M
uint32_t host_dsound_listener_object(void) { return host_com_object("IDirectSound3DListener", s_l3, 18, 0); }
