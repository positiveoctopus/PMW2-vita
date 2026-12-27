/* DirectMusic minimal, émulé.
 *
 * PES5 n'utilise DirectMusic que pour mettre en place sa sortie audio (sub_0040FE90) :
 *   CoCreateInstance(Loader), CoCreateInstance(Performance),
 *   Performance8::InitAudio -> crée le DirectSound du jeu (notre DirectSound émulé),
 *   Performance8::GetDefaultAudioPath -> AudioPath::GetObjectInPath(primaire, IDirectSound3DListener)
 *   -> Listener::GetAllParameters.
 * Toutes les autres méthodes viennent de gen_com_stubs.c (générées depuis dmusici.h /
 * dsound.h) : elles dépilent leurs arguments, se signalent dans le journal et renvoient
 * E_NOTIMPL. Les interfaces 3D (écouteur, tampon 3D) acceptent tout sans effet.
 * Commun au PC et à la Vita (C portable). */
#include "host.h"

#include <stdlib.h>
#include <string.h>

#define S_OK_ 0u
#define E_NOINTERFACE_ 0x80004002u

extern const HostShim gen_stubs_IDirectMusicLoader8[], gen_stubs_IDirectMusicPerformance8[],
    gen_stubs_IDirectMusicAudioPath[], gen_stubs_IDirectSound3DListener[], gen_stubs_IDirectSound3DBuffer[];
extern const int gen_stubs_IDirectMusicLoader8_count, gen_stubs_IDirectMusicPerformance8_count,
    gen_stubs_IDirectMusicAudioPath_count, gen_stubs_IDirectSound3DListener_count,
    gen_stubs_IDirectSound3DBuffer_count;
extern const int gen_stubs_IDirectSound3DListener_nargs[], gen_stubs_IDirectSound3DBuffer_nargs[];

uint32_t host_dsound_create(void);

/* Les méthodes non écrites (tables générées) appellent host_com_stub_hit, fourni par la
 * plateforme : runtime/pc/host_files.c ou runtime/port/host_port_system.c. */

/* Table = copie de la table générée, avec certaines méthodes remplacées par nom. */
static HostShim *make_table(const HostShim *gen, int count, const HostShim *over, int nover) {
    HostShim *t = malloc(sizeof(HostShim) * (size_t)count);
    memcpy(t, gen, sizeof(HostShim) * (size_t)count);
    for (int i = 0; i < nover; i++) {
        int found = 0;
        for (int k = 0; k < count; k++)
            if (strcmp(t[k].name, over[i].name) == 0) { t[k].fn = over[i].fn; found = 1; }
        if (!found) host_fatal("méthode COM inconnue dans une table : %s", over[i].name);
    }
    return t;
}

/* « Accepté sans effet » pour n arguments (n = paramètres hors `this`). */
#define OKN(n) static void ok_##n(void) { STDCALL_RET((n) + 1, S_OK_); }
OKN(0) OKN(1) OKN(2) OKN(3) OKN(4) OKN(5) OKN(6) OKN(7) OKN(8)
static HostGuestFn const s_ok[] = { ok_0, ok_1, ok_2, ok_3, ok_4, ok_5, ok_6, ok_7, ok_8 };

static void any_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, S_OK_); }

/* Table où tout est accepté sans effet (sauf QI / AddRef / Release générés). */
static HostShim *make_ok_table(const HostShim *gen, const int *nargs, int count) {
    HostShim *t = malloc(sizeof(HostShim) * (size_t)count);
    memcpy(t, gen, sizeof(HostShim) * (size_t)count);
    for (int k = 0; k < count; k++) {
        if (!strcmp(t[k].name, "AddRef") || !strcmp(t[k].name, "Release")) continue;
        if (!strcmp(t[k].name, "QueryInterface")) { t[k].fn = any_QueryInterface; continue; }
        if (nargs[k] <= 8) t[k].fn = s_ok[nargs[k]];
    }
    return t;
}

/* ===================== Écouteur 3D et tampon 3D ===================== */

static HostShim *s_listener_tbl, *s_buffer3d_tbl;

static void ls_GetAllParameters(void) {
    uint32_t p = ARG(1);
    memset((char *)G2H(p) + 4, 0, 60);
    MEM32(p) = 64;
    float one = 1.0f;
    uint32_t u;
    memcpy(&u, &one, 4);
    /* dwSize 0, vPosition 4, vVelocity 16, vOrientFront 28, vOrientTop 40, facteurs 52/56/60 */
    MEM32(p + 36) = u;                  /* vOrientFront.z = 1 */
    MEM32(p + 44) = u;                  /* vOrientTop.y = 1 */
    MEM32(p + 52) = u;                  /* flDistanceFactor */
    MEM32(p + 56) = u;                  /* flRolloffFactor */
    MEM32(p + 60) = u;                  /* flDopplerFactor */
    STDCALL_RET(2, S_OK_);
}

static uint32_t listener_object(void) {
    if (!s_listener_tbl) {
        s_listener_tbl = make_ok_table(gen_stubs_IDirectSound3DListener, gen_stubs_IDirectSound3DListener_nargs,
                                       gen_stubs_IDirectSound3DListener_count);
        for (int k = 0; k < gen_stubs_IDirectSound3DListener_count; k++)
            if (!strcmp(s_listener_tbl[k].name, "GetAllParameters")) s_listener_tbl[k].fn = ls_GetAllParameters;
    }
    return host_com_object("IDirectSound3DListener", s_listener_tbl, gen_stubs_IDirectSound3DListener_count, 0);
}

uint32_t host_dsound_3dbuffer_object(void) {
    if (!s_buffer3d_tbl)
        s_buffer3d_tbl = make_ok_table(gen_stubs_IDirectSound3DBuffer, gen_stubs_IDirectSound3DBuffer_nargs,
                                       gen_stubs_IDirectSound3DBuffer_count);
    return host_com_object("IDirectSound3DBuffer", s_buffer3d_tbl, gen_stubs_IDirectSound3DBuffer_count, 0);
}

/* ===================== Réverbération « Waves Reverb » (IDirectSoundFXWavesReverb8) =====================
 * Indispensable : si le jeu ne l'obtient pas (sub_0040EF40), il coupe tout son système d'effets
 * sonores (0xE95390 = 0). Les réglages sont conservés mais pas encore appliqués au mixage.
 * DSFXWavesReverb : fInGain, fReverbMix, fReverbTime (ms), fHighFreqRTRatio. */
static uint32_t s_reverb_params[4];

static void rv_SetAllParameters(void) { memcpy(s_reverb_params, G2H(ARG(1)), 16); STDCALL_RET(2, S_OK_); }
static void rv_GetAllParameters(void) {
    if (!s_reverb_params[2]) {
        float def[4] = { 0.0f, 0.0f, 1000.0f, 0.001f };       /* valeurs par défaut de DirectSound */
        memcpy(s_reverb_params, def, 16);
    }
    memcpy(G2H(ARG(1)), s_reverb_params, 16);
    STDCALL_RET(2, S_OK_);
}
static void rv_AddRef(void) { STDCALL_RET(1, 1); }
static void rv_Release(void) { STDCALL_RET(1, 0); }
static const HostShim s_reverb_methods[] = {
    {"QueryInterface", any_QueryInterface}, {"AddRef", rv_AddRef}, {"Release", rv_Release},
    {"SetAllParameters", rv_SetAllParameters}, {"GetAllParameters", rv_GetAllParameters},
};

/* ===================== Chemin audio ===================== */

static void ap_GetObjectInPath(void) {
    /* (this, dwPChannel, dwStage, dwBuffer, guidObject, dwIndex, iidInterface, ppObject) */
    uint32_t d1 = MEM32(ARG(6)), pp = ARG(7);
    if (d1 == 0x279AFA84u) {                                /* IID_IDirectSound3DListener */
        MEM32(pp) = listener_object();
        STDCALL_RET(8, S_OK_);
        return;
    }
    if (d1 == 0x46858C3Au) {                                /* IID_IDirectSoundFXWavesReverb8 */
        MEM32(pp) = host_com_object("IDirectSoundFXWavesReverb8", s_reverb_methods, 5, 0);
        host_log("  DirectMusic : réverbération Waves Reverb fournie (réglages acceptés, pas encore appliqués)");
        STDCALL_RET(8, S_OK_);
        return;
    }
    host_log("  DirectMusic AudioPath::GetObjectInPath(étape 0x%X, interface %08X…) -> introuvable", ARG(2), d1);
    if (pp) MEM32(pp) = 0;
    STDCALL_RET(8, 0x88781183u);                            /* DMUS_E_NOT_FOUND */
}

static HostShim *s_audiopath_tbl;
static uint32_t audiopath_object(void) {
    if (!s_audiopath_tbl) {
        static const HostShim over[] = {
            {"QueryInterface", any_QueryInterface}, {"GetObjectInPath", ap_GetObjectInPath},
            {"Activate", ok_1}, {"SetVolume", ok_2},
        };
        s_audiopath_tbl = make_table(gen_stubs_IDirectMusicAudioPath, gen_stubs_IDirectMusicAudioPath_count, over, 4);
    }
    return host_com_object("IDirectMusicAudioPath", s_audiopath_tbl, gen_stubs_IDirectMusicAudioPath_count, 0);
}

/* ===================== Performance et chargeur ===================== */

static void pf_InitAudio(void) {
    /* (this, ppDirectMusic, ppDirectSound, hWnd, dwDefaultPathType, dwPChannelCount, dwFlags, pParams) */
    if (ARG(1)) MEM32(ARG(1)) = 0;
    if (ARG(2)) {
        if (!MEM32(ARG(2))) MEM32(ARG(2)) = host_dsound_create();
    }
    host_log("  DirectMusic InitAudio(chemin %u, %u canaux, drapeaux 0x%X) -> DirectSound émulé", ARG(4), ARG(5), ARG(6));
    STDCALL_RET(8, S_OK_);
}
static void pf_GetDefaultAudioPath(void) { MEM32(ARG(1)) = audiopath_object(); STDCALL_RET(2, S_OK_); }

static HostShim *s_perf_tbl, *s_loader_tbl;

/* Synthétiseur (host_dmsynth.c) */
void host_pf_PChannelInfo(void);
void host_pf_AllocPMsg(void);
void host_pf_FreePMsg(void);
void host_pf_SendPMsg(void);
uint32_t host_dmusic_graph_object(void);

static void pf_QueryInterface(void) {
    if (MEM32(ARG(1)) == 0x2BEFC277u) { MEM32(ARG(2)) = host_dmusic_graph_object(); STDCALL_RET(3, S_OK_); return; }
    MEM32(ARG(2)) = ARG(0);
    STDCALL_RET(3, S_OK_);
}

uint32_t host_dmusic_performance(void) {
    if (!s_perf_tbl) {
        static const HostShim over[] = {
            {"QueryInterface", pf_QueryInterface}, {"InitAudio", pf_InitAudio},
            {"GetDefaultAudioPath", pf_GetDefaultAudioPath}, {"CloseDown", ok_0}, {"Stop", ok_4},
            {"PChannelInfo", host_pf_PChannelInfo}, {"AllocPMsg", host_pf_AllocPMsg},
            {"FreePMsg", host_pf_FreePMsg}, {"SendPMsg", host_pf_SendPMsg},
        };
        s_perf_tbl = make_table(gen_stubs_IDirectMusicPerformance8, gen_stubs_IDirectMusicPerformance8_count, over, 9);
    }
    return host_com_object("IDirectMusicPerformance8", s_perf_tbl, gen_stubs_IDirectMusicPerformance8_count, 0);
}

uint32_t host_dmusic_loader(void) {
    if (!s_loader_tbl) {
        static const HostShim over[] = { {"QueryInterface", any_QueryInterface} };
        s_loader_tbl = make_table(gen_stubs_IDirectMusicLoader8, gen_stubs_IDirectMusicLoader8_count, over, 1);
    }
    return host_com_object("IDirectMusicLoader8", s_loader_tbl, gen_stubs_IDirectMusicLoader8_count, 0);
}
