/* DirectSound 8 émulé (pas relayé), commun au PC et à la Vita.
 *
 * Les tampons sonores vivent dans la mémoire du jeu : Lock renvoie directement leur
 * adresse, sans copie. Un mixeur portable (host_audio_mix, C pur) additionne les
 * tampons en lecture : volume et balance en centièmes de dB comme DirectSound,
 * changement de fréquence par interpolation linéaire, lecture en boucle ou unique,
 * positions de notification (IDirectSoundNotify). Seule la sortie audio dépend de la
 * plateforme (host_audio_start : runtime/pc/host_audio_pc.c, waveOut ; runtime/vita/host_audio_vita.c,
 * sceAudioOut), ainsi que le réveil des événements de notification du jeu (host_sound_signal).
 *
 * PES5_TRACE_SOUND=1 journalise la création des tampons. */
#include "host.h"
#include "host_os.h"

#include <math.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#define DS_OK                 0u
#define DSERR_INVALIDPARAM    0x80070057u
#define DSERR_CONTROLUNAVAIL  0x8878001Eu
#define DSERR_OUTOFMEMORY     0x8007000Eu
#define E_NOINTERFACE_        0x80004002u
#define DSBCAPS_PRIMARYBUFFER 0x00000001u
#define DSBLOCK_FROMWRITECURSOR 0x1u
#define DSBLOCK_ENTIREBUFFER    0x2u
#define DSBPLAY_LOOPING       0x1u
#define DSBSTATUS_PLAYING     0x1u
#define DSBSTATUS_LOOPING     0x4u
#define DSBPN_OFFSETSTOP      0xFFFFFFFFu

void host_audio_start(void);
/* Signale un événement du jeu (notification de position) depuis le thread du mixage. */
void host_sound_signal(uint32_t ev);

typedef struct {
    int used, primary;
    uint32_t data, size;          /* échantillons (mémoire du jeu), taille en octets */
    int *data_refs;               /* partagé avec les doublons (DuplicateSoundBuffer) */
    int channels, bits, align;
    uint32_t rate, freq;          /* fréquence d'origine, fréquence de lecture (0 = origine) */
    double pos;                   /* position de lecture, en trames */
    int playing, looping;
    uint32_t change;              /* bumped by Play, Stop, SetCurrentPosition and a reused slot */
    int32_t volume, pan;
    float gl, gr;
    int refs;
    int nnotify;
    struct { uint32_t off, ev; } notify[32];
    /* statistiques de diagnostic (PES5_TRACE_SOUND) */
    uint32_t n_play, n_stop, n_lock, n_getpos, n_setpos, n_notify_fired, n_mixed_blocks;
    uint32_t last_lock_off, last_lock_bytes, lock_flags_seen, play_flags_seen;
} DSBuf;

#define MAX_BUFS 512
static DSBuf s_buf[MAX_BUFS];
static HostLock *s_lock;
static int s_ready, s_trace, s_nbuf_created;

#define IDX(obj) MEM32((obj) + 4)
#define BUF(obj) (&s_buf[IDX(obj)])

static void update_gains(DSBuf *b) {
    float g = (float)pow(10.0, b->volume / 2000.0);
    float l = b->pan > 0 ? (float)pow(10.0, -b->pan / 2000.0) : 1.0f;
    float r = b->pan < 0 ? (float)pow(10.0, b->pan / 2000.0) : 1.0f;
    b->gl = g * l;
    b->gr = g * r;
}

/* ===================== Mixeur (portable) ===================== */

static inline void read_frame(const uint8_t *d, int bits, int channels, uint32_t align, uint32_t f, float *l, float *r) {
    const uint8_t *p = d + (size_t)f * align;
    if (bits == 16) {
        *l = (float)(int16_t)(p[0] | p[1] << 8);
        *r = channels > 1 ? (float)(int16_t)(p[2] | p[3] << 8) : *l;
    } else {
        *l = (float)(((int)p[0] - 128) << 8);
        *r = channels > 1 ? (float)(((int)p[1] - 128) << 8) : *l;
    }
}

/* Adds n frames read from d, all of them with a next frame to blend with. frac and step: 16.16. */
static void mix_run(float *acc, const uint8_t *d, int bits, int channels, uint32_t align,
                    uint32_t frac, uint32_t step, uint32_t n, float gl, float gr) {
    uint32_t pos = frac, k = 0;
#if defined(__ARM_NEON)
    /* The fraction is also followed in NEON: moving it from there to the ARM registers would stall. */
    const float32x4_t scale = vdupq_n_f32(1.0f / 65536.0f);
    const uint32x4_t low = vdupq_n_u32(0xFFFFu);
    if (bits == 16 && channels == 1 && align == 2) {
        const uint32_t first[4] = { frac, frac + step, frac + 2 * step, frac + 3 * step };
        uint32x4_t phase = vld1q_u32(first);
        const uint32x4_t advance = vdupq_n_u32(4 * step);
        const float32x4x2_t gain = { { vdupq_n_f32(gl), vdupq_n_f32(gr) } };
        for (; k + 4 <= n; k += 4, acc += 8) {
            int32x4_t w = vdupq_n_s32(0);                     /* this sample and the next, for four frames */
            w = vld1q_lane_s32((const int32_t *)(const void *)(d + (size_t)(pos >> 16) * 2u), w, 0); pos += step;
            w = vld1q_lane_s32((const int32_t *)(const void *)(d + (size_t)(pos >> 16) * 2u), w, 1); pos += step;
            w = vld1q_lane_s32((const int32_t *)(const void *)(d + (size_t)(pos >> 16) * 2u), w, 2); pos += step;
            w = vld1q_lane_s32((const int32_t *)(const void *)(d + (size_t)(pos >> 16) * 2u), w, 3); pos += step;
            float32x4_t a = vcvtq_f32_s32(vshrq_n_s32(vshlq_n_s32(w, 16), 16)), b = vcvtq_f32_s32(vshrq_n_s32(w, 16));
            float32x4_t t = vmulq_f32(vcvtq_f32_u32(vandq_u32(phase, low)), scale);
            float32x4_t v = vmlaq_f32(a, vsubq_f32(b, a), t);
            float32x4x2_t o = vld2q_f32(acc);
            o.val[0] = vmlaq_f32(o.val[0], v, gain.val[0]);
            o.val[1] = vmlaq_f32(o.val[1], v, gain.val[1]);
            vst2q_f32(acc, o);
            phase = vaddq_u32(phase, advance);
        }
    } else if (bits == 16 && channels == 2 && align == 4) {
        const uint32_t first[4] = { frac, frac, frac + step, frac + step };
        uint32x4_t phase = vld1q_u32(first);
        const uint32x4_t advance = vdupq_n_u32(2 * step);
        const float gains[4] = { gl, gr, gl, gr };
        const float32x4_t gain = vld1q_f32(gains);
        for (; k + 2 <= n; k += 2, acc += 4) {
            int16x4_t p = vld1_s16((const int16_t *)(const void *)(d + (size_t)(pos >> 16) * 4u)); pos += step;
            int16x4_t q = vld1_s16((const int16_t *)(const void *)(d + (size_t)(pos >> 16) * 4u)); pos += step;
            int32x2x2_t z = vtrn_s32(vreinterpret_s32_s16(p), vreinterpret_s32_s16(q));
            float32x4_t a = vcvtq_f32_s32(vmovl_s16(vreinterpret_s16_s32(z.val[0])));
            float32x4_t b = vcvtq_f32_s32(vmovl_s16(vreinterpret_s16_s32(z.val[1])));
            float32x4_t t = vmulq_f32(vcvtq_f32_u32(vandq_u32(phase, low)), scale);
            vst1q_f32(acc, vmlaq_f32(vld1q_f32(acc), vmlaq_f32(a, vsubq_f32(b, a), t), gain));
            phase = vaddq_u32(phase, advance);
        }
    }
#endif
    for (; k < n; k++, acc += 2, pos += step) {
        float l0, r0, l1, r1, t = (float)(pos & 0xFFFFu) * (1.0f / 65536.0f);
        read_frame(d, bits, channels, align, pos >> 16, &l0, &r0);
        read_frame(d, bits, channels, align, (pos >> 16) + 1u, &l1, &r1);
        acc[0] += (l0 + (l1 - l0) * t) * gl;
        acc[1] += (r0 + (r1 - r0) * t) * gr;
    }
}

static int crossed(uint32_t from, uint32_t to, uint32_t off, int wrapped) {
    return wrapped ? (off > from || off <= to) : (off > from && off <= to);
}

/* Remplit `out` (stéréo 16 bits entrelacé) avec `frames` trames à `out_rate` Hz. */
/* Optional extra source added to every mixed block (PMW2: the sound of its movies). */
void (*g_host_audio_extra)(float *acc, int frames, int out_rate);

/* What one block needs of a playing buffer, copied under the lock. */
typedef struct {
    int index, channels, bits, looping, stopped, wrapped;
    uint32_t data, nframes, align, change, from;
    int *data_refs;
    double pos, step;
    float gl, gr;
} Voice;

static void release_data(uint32_t data, int *refs) {
    if (refs && --*refs == 0) { host_free(data); free(refs); }
}

static void mix_voice(Voice *v, float *acc, int frames) {
    const uint8_t *d = (const uint8_t *)G2H(v->data);
    double pos = v->pos;
    int audible = v->gl > 2e-5f || v->gr > 2e-5f;        /* under -94 dB: less than one step of the output */
    uint32_t step = (uint32_t)(v->step * 65536.0 + 0.5);
    for (int k = 0; k < frames;) {
        uint32_t f0 = (uint32_t)pos, n = 0;
        if (f0 + 1 < v->nframes) {                       /* as far as there is a next frame to blend with */
            n = (uint32_t)(frames - k);
            double room = ((double)(v->nframes - 1) - pos) / v->step;
            if (room < (double)n) n = (uint32_t)room;
            if (n > 256u) n = 256u;                      /* keeps the 16.16 position within 0.002 frames */
        }
        if (n) {
            if (audible)
                mix_run(acc + 2 * k, d + (size_t)f0 * v->align, v->bits, v->channels, v->align,
                        (uint32_t)((pos - f0) * 65536.0), step, n, v->gl, v->gr);
            pos += v->step * n;
            k += (int)n;
        } else {                                         /* the last frame: blends with the first one, or with itself */
            if (audible) {
                uint32_t f1 = f0 + 1 < v->nframes ? f0 + 1 : v->looping ? 0 : f0;
                float t = (float)(pos - f0), l0, r0, l1, r1;
                read_frame(d, v->bits, v->channels, v->align, f0, &l0, &r0);
                read_frame(d, v->bits, v->channels, v->align, f1, &l1, &r1);
                acc[2 * k] += (l0 + (l1 - l0) * t) * v->gl;
                acc[2 * k + 1] += (r0 + (r1 - r0) * t) * v->gr;
            }
            pos += v->step;
            k++;
        }
        if (pos >= v->nframes) {
            if (!v->looping) { pos = 0; v->stopped = 1; break; }
            pos -= v->nframes;
            if (pos >= v->nframes) pos = fmod(pos, v->nframes);
            v->wrapped = 1;
        }
    }
    v->pos = pos;
}

/* The game waits for this lock in Play, Stop, Release and GetCurrentPosition: it is held only to copy the list of
 * playing buffers and to store their new positions, not while mixing (up to 14 ms on the Vita with 48 voices). */
void host_audio_mix(int16_t *out, int frames, int out_rate) {
    static float acc[8192 * 2];
    static Voice voices[MAX_BUFS];
    int n = 0;
    if (frames > 8192) frames = 8192;
    memset(acc, 0, (size_t)frames * 2 * sizeof(float));
    if (s_ready) {
        host_lock_enter(s_lock);
        for (int i = 0; i < MAX_BUFS; i++) {
            DSBuf *b = &s_buf[i];
            if (!b->used || b->primary || !b->playing || !b->data || !b->align) continue;
            uint32_t nframes = b->size / (uint32_t)b->align;
            if (!nframes) continue;
            voices[n++] = (Voice){ .index = i, .channels = b->channels, .bits = b->bits, .looping = b->looping,
                .data = b->data, .nframes = nframes, .align = (uint32_t)b->align, .change = b->change,
                .from = (uint32_t)b->pos * (uint32_t)b->align, .data_refs = b->data_refs, .pos = b->pos,
                .step = (double)(b->freq ? b->freq : b->rate) / (double)out_rate, .gl = b->gl, .gr = b->gr };
            if (b->data_refs) ++*b->data_refs;            /* Release cannot free what is being read */
        }
        host_lock_leave(s_lock);
        for (int i = 0; i < n; i++)
            if (voices[i].step > 0) mix_voice(&voices[i], acc, frames);
        host_lock_enter(s_lock);
        for (int i = 0; i < n; i++) {
            const Voice *v = &voices[i];
            DSBuf *b = &s_buf[v->index];
            if (b->used && b->change == v->change) {      /* not stopped, moved or restarted meanwhile */
                uint32_t to = (uint32_t)v->pos * v->align;
                b->pos = v->pos;
                if (v->stopped) b->playing = 0;
                b->n_mixed_blocks++;
                for (int k = 0; k < b->nnotify; k++) {
                    uint32_t off = b->notify[k].off;
                    if (off == DSBPN_OFFSETSTOP ? v->stopped : crossed(v->from, to, off, v->wrapped)) {
                        host_sound_signal(b->notify[k].ev);
                        b->n_notify_fired++;
                    }
                }
            }
            release_data(v->data, v->data_refs);
        }
        host_lock_leave(s_lock);
    }
    if (g_host_audio_extra) g_host_audio_extra(acc, frames, out_rate);
    for (int k = 0; k < frames * 2; k++) {
        float v = acc[k];
        out[k] = (int16_t)(v > 32767.f ? 32767 : v < -32768.f ? -32768 : (int)v);
    }
}

/* Rapport périodique (appelé par la sortie audio quand PES5_TRACE_SOUND est défini). */
void host_dsound_report(void) {
    if (!s_ready || !s_trace) return;
    host_lock_enter(s_lock);
    for (int i = 1; i < MAX_BUFS; i++) {
        DSBuf *b = &s_buf[i];
        if (!b->used || b->primary) continue;
        host_log("  [son] tampon %d : %u o, %s%s, vol %d, pan %d, fréq %u | Play %u (dr. 0x%X) Stop %u Lock %u "
                 "(dernier %u+%u, dr. 0x%X) GetPos %u SetPos %u | notif %d (déclenchées %u) | blocs mixés %u",
                 i, b->size, b->playing ? "EN LECTURE" : "arrêté", b->looping ? " en boucle" : "", b->volume, b->pan,
                 b->freq, b->n_play, b->play_flags_seen, b->n_stop, b->n_lock, b->last_lock_off, b->last_lock_bytes,
                 b->lock_flags_seen, b->n_getpos, b->n_setpos, b->nnotify, b->n_notify_fired, b->n_mixed_blocks);
    }
    host_lock_leave(s_lock);
}

/* ===================== IDirectSoundBuffer8 ===================== */

static void sb_QueryInterface(void);
static void sb_AddRef(void) { host_lock_enter(s_lock); int r = ++BUF(ARG(0))->refs; host_lock_leave(s_lock); STDCALL_RET(1, r); }
static void sb_Release(void) {
    host_lock_enter(s_lock);
    DSBuf *b = BUF(ARG(0));
    int r = --b->refs;
    if (r <= 0) {
        b->playing = 0;
        release_data(b->data, b->data_refs);
        uint32_t change = b->change + 1u;
        memset(b, 0, sizeof *b);
        b->change = change;
        r = 0;
    }
    host_lock_leave(s_lock);
    STDCALL_RET(1, r);
}
static void sb_GetCaps(void) {
    DSBuf *b = BUF(ARG(0));
    uint32_t p = ARG(1);
    MEM32(p + 4) = b->primary ? DSBCAPS_PRIMARYBUFFER : 0x000000E0u;   /* CTRLVOLUME|PAN|FREQUENCY */
    MEM32(p + 8) = b->size;
    MEM32(p + 12) = 0;
    MEM32(p + 16) = 0;
    STDCALL_RET(2, DS_OK);
}
static uint32_t write_lead(const DSBuf *b) {
    uint32_t f = (b->freq ? b->freq : b->rate) / 50u;                     /* ~20 ms */
    return f * (uint32_t)b->align;
}
static void sb_GetCurrentPosition(void) {
    host_lock_enter(s_lock);
    DSBuf *b = BUF(ARG(0));
    b->n_getpos++;
    uint32_t play = b->align ? (uint32_t)b->pos * (uint32_t)b->align : 0;
    uint32_t write = b->size ? (play + (b->playing ? write_lead(b) : 0)) % b->size : 0;
    host_lock_leave(s_lock);
    if (ARG(1)) MEM32(ARG(1)) = play;
    if (ARG(2)) MEM32(ARG(2)) = write;
    STDCALL_RET(3, DS_OK);
}
static void sb_GetFormat(void) {
    DSBuf *b = BUF(ARG(0));
    uint32_t p = ARG(1), size = ARG(2);
    if (p && size >= 16) {
        MEM16(p) = 1;
        MEM16(p + 2) = (uint16_t)b->channels;
        MEM32(p + 4) = b->rate;
        MEM32(p + 8) = b->rate * (uint32_t)b->align;
        MEM16(p + 12) = (uint16_t)b->align;
        MEM16(p + 14) = (uint16_t)b->bits;
        if (size >= 18) MEM16(p + 16) = 0;
    }
    if (ARG(3)) MEM32(ARG(3)) = 18;
    STDCALL_RET(4, DS_OK);
}
static void sb_GetVolume(void) { if (ARG(1)) MEM32(ARG(1)) = (uint32_t)BUF(ARG(0))->volume; STDCALL_RET(2, DS_OK); }
static void sb_GetPan(void) { if (ARG(1)) MEM32(ARG(1)) = (uint32_t)BUF(ARG(0))->pan; STDCALL_RET(2, DS_OK); }
static void sb_GetFrequency(void) {
    DSBuf *b = BUF(ARG(0));
    if (ARG(1)) MEM32(ARG(1)) = b->freq ? b->freq : b->rate;
    STDCALL_RET(2, DS_OK);
}
static void sb_GetStatus(void) {
    DSBuf *b = BUF(ARG(0));
    if (ARG(1)) MEM32(ARG(1)) = (b->playing ? DSBSTATUS_PLAYING : 0) | (b->playing && b->looping ? DSBSTATUS_LOOPING : 0);
    STDCALL_RET(2, DS_OK);
}
static void sb_Initialize(void) { STDCALL_RET(3, DS_OK); }
static void sb_Lock(void) {
    DSBuf *b = BUF(ARG(0));
    uint32_t off = ARG(1), bytes = ARG(2), flags = ARG(7);
    b->n_lock++; b->last_lock_off = off; b->last_lock_bytes = bytes; b->lock_flags_seen |= flags;
    if (!b->data || !b->size) { STDCALL_RET(8, DSERR_INVALIDPARAM); return; }
    if (flags & DSBLOCK_FROMWRITECURSOR) {
        host_lock_enter(s_lock);
        off = ((uint32_t)b->pos * (uint32_t)b->align + (b->playing ? write_lead(b) : 0)) % b->size;
        host_lock_leave(s_lock);
    }
    if (flags & DSBLOCK_ENTIREBUFFER) bytes = b->size;
    off %= b->size;
    if (bytes > b->size) bytes = b->size;
    uint32_t n1 = bytes < b->size - off ? bytes : b->size - off;
    uint32_t n2 = bytes - n1;
    if (ARG(3)) MEM32(ARG(3)) = b->data + off;
    if (ARG(4)) MEM32(ARG(4)) = n1;
    if (ARG(5)) MEM32(ARG(5)) = n2 ? b->data : 0;
    if (ARG(6)) MEM32(ARG(6)) = n2;
    STDCALL_RET(8, DS_OK);
}
static void sb_Play(void) {
    host_lock_enter(s_lock);
    DSBuf *b = BUF(ARG(0));
    b->playing = 1;
    b->change++;
    b->looping = (ARG(3) & DSBPLAY_LOOPING) != 0;
    b->n_play++; b->play_flags_seen |= ARG(3);
    host_lock_leave(s_lock);
    STDCALL_RET(4, DS_OK);
}
static void sb_SetCurrentPosition(void) {
    host_lock_enter(s_lock);
    DSBuf *b = BUF(ARG(0));
    b->n_setpos++;
    b->change++;
    if (b->align && b->size) b->pos = (double)((ARG(1) % b->size) / (uint32_t)b->align);
    host_lock_leave(s_lock);
    STDCALL_RET(2, DS_OK);
}
static void sb_SetFormat(void) { STDCALL_RET(2, DS_OK); }
static void sb_SetVolume(void) {
    DSBuf *b = BUF(ARG(0));
    int32_t volume = (int32_t)ARG(1);
    if (volume > 0) volume = 0;
    if (volume < -10000) volume = -10000;
    if (volume != b->volume) { b->volume = volume; update_gains(b); }   /* the game repeats it every frame */
    STDCALL_RET(2, DS_OK);
}
static void sb_SetPan(void) {
    DSBuf *b = BUF(ARG(0));
    b->pan = (int32_t)ARG(1);
    if (b->pan > 10000) b->pan = 10000;
    if (b->pan < -10000) b->pan = -10000;
    update_gains(b);
    STDCALL_RET(2, DS_OK);
}
static void sb_SetFrequency(void) { BUF(ARG(0))->freq = ARG(1); STDCALL_RET(2, DS_OK); }
static void sb_Stop(void) {
    host_lock_enter(s_lock);
    DSBuf *b = BUF(ARG(0));
    int was = b->playing;
    b->playing = 0;
    b->change++;
    b->n_stop++;
    if (was) for (int n = 0; n < b->nnotify; n++) if (b->notify[n].off == DSBPN_OFFSETSTOP) host_sound_signal(b->notify[n].ev);
    host_lock_leave(s_lock);
    STDCALL_RET(1, DS_OK);
}
static void sb_Unlock(void) { STDCALL_RET(5, DS_OK); }
static void sb_Restore(void) { STDCALL_RET(1, DS_OK); }
static void sb_SetFX(void) { STDCALL_RET(4, DSERR_CONTROLUNAVAIL); }
static void sb_AcquireResources(void) { STDCALL_RET(4, DS_OK); }
static void sb_GetObjectInPath(void) { if (ARG(4)) MEM32(ARG(4)) = 0; STDCALL_RET(5, E_NOINTERFACE_); }

#define M(n) { #n, sb_##n }
static const HostShim s_buffer_methods[] = {
    M(QueryInterface), M(AddRef), M(Release), M(GetCaps), M(GetCurrentPosition), M(GetFormat), M(GetVolume),
    M(GetPan), M(GetFrequency), M(GetStatus), M(Initialize), M(Lock), M(Play), M(SetCurrentPosition),
    M(SetFormat), M(SetVolume), M(SetPan), M(SetFrequency), M(Stop), M(Unlock), M(Restore), M(SetFX),
    M(AcquireResources), M(GetObjectInPath),
};
#undef M

/* ===================== IDirectSoundNotify ===================== */

static void nt_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, DS_OK); }
static void nt_AddRef(void) { STDCALL_RET(1, 1); }
static void nt_Release(void) { STDCALL_RET(1, 0); }
static void nt_SetNotificationPositions(void) {
    host_lock_enter(s_lock);
    DSBuf *b = BUF(ARG(0));
    uint32_t n = ARG(1), p = ARG(2);
    b->nnotify = 0;
    for (uint32_t i = 0; i < n && b->nnotify < 32; i++) {
        b->notify[b->nnotify].off = MEM32(p + 8 * i);
        b->notify[b->nnotify].ev = MEM32(p + 8 * i + 4);
        b->nnotify++;
    }
    host_lock_leave(s_lock);
    if (s_trace) host_log("  son : %u positions de notification sur le tampon %u", n, IDX(ARG(0)));
    STDCALL_RET(3, DS_OK);
}
static const HostShim s_notify_methods[] = {
    {"QueryInterface", nt_QueryInterface}, {"AddRef", nt_AddRef}, {"Release", nt_Release},
    {"SetNotificationPositions", nt_SetNotificationPositions},
};

/* IID : IDirectSoundNotify {B0210783-89CD-11D0-AF08-00A0C925CD16}, IDirectSound3DBuffer {279AFA86-…} */
static void sb_QueryInterface(void) {
    uint32_t d1 = MEM32(ARG(1));
    if (d1 == 0xB0210783u) {
        uint32_t n = host_com_object("IDirectSoundNotify", s_notify_methods, 4, 4);
        IDX(n) = IDX(ARG(0));
        MEM32(ARG(2)) = n;
        STDCALL_RET(3, DS_OK);
    } else if (d1 == 0x279AFA86u) {                         /* IDirectSound3DBuffer : accepté sans effet */
        uint32_t host_dsound_3dbuffer_object(void);
        MEM32(ARG(2)) = host_dsound_3dbuffer_object();
        STDCALL_RET(3, DS_OK);
    } else if (d1 == 0x279AFA84u) {                         /* IDirectSound3DListener: accepted, no effect */
        uint32_t host_dsound_listener_object(void);
        MEM32(ARG(2)) = host_dsound_listener_object();
        STDCALL_RET(3, DS_OK);
    } else {                                                /* IDirectSoundBuffer(8), IUnknown */
        host_lock_enter(s_lock); BUF(ARG(0))->refs++; host_lock_leave(s_lock);
        MEM32(ARG(2)) = ARG(0);
        STDCALL_RET(3, DS_OK);
    }
}

/* ===================== IDirectSound8 ===================== */

static int alloc_slot(void) {
    for (int i = 1; i < MAX_BUFS; i++) if (!s_buf[i].used) return i;
    return -1;
}

static uint32_t new_buffer_object(int idx) {
    uint32_t obj = host_com_object("IDirectSoundBuffer8", s_buffer_methods, 24, 4);
    IDX(obj) = (uint32_t)idx;
    return obj;
}

static void ds_QueryInterface(void) { MEM32(ARG(2)) = ARG(0); STDCALL_RET(3, DS_OK); }
static void ds_AddRef(void) { STDCALL_RET(1, 1); }
static void ds_Release(void) { STDCALL_RET(1, 0); }

static void ds_CreateSoundBuffer(void) {
    uint32_t desc = ARG(1), pp = ARG(2);
    uint32_t flags = MEM32(desc + 4), bytes = MEM32(desc + 8), fmt = MEM32(desc + 16);
    host_lock_enter(s_lock);
    int i = alloc_slot();
    if (i < 0) { host_lock_leave(s_lock); MEM32(pp) = 0; STDCALL_RET(4, DSERR_OUTOFMEMORY); return; }
    DSBuf *b = &s_buf[i];
    uint32_t change = b->change + 1u;
    memset(b, 0, sizeof *b);
    b->change = change;
    b->used = 1;
    b->refs = 1;
    b->primary = (flags & DSBCAPS_PRIMARYBUFFER) != 0;
    if (b->primary || !fmt) {
        b->channels = 2; b->bits = 16; b->align = 4; b->rate = 44100;
    } else {
        b->channels = MEM16(fmt + 2);
        b->rate = MEM32(fmt + 4);
        b->align = MEM16(fmt + 12);
        b->bits = MEM16(fmt + 14);
    }
    if (!b->primary && bytes) {
        b->size = bytes;
        b->data = host_alloc(bytes, 1);
        b->data_refs = malloc(sizeof(int));
        *b->data_refs = 1;
    }
    update_gains(b);
    host_lock_leave(s_lock);
    s_nbuf_created++;
    if (s_trace || s_nbuf_created <= 8)
        host_log("  son : tampon %d %s%u octets, %d Hz, %d bits, %d canal(aux), drapeaux 0x%X",
                 i, b->primary ? "PRIMAIRE " : "", b->size, b->rate, b->bits, b->channels, flags);
    MEM32(pp) = new_buffer_object(i);
    STDCALL_RET(4, DS_OK);
}

static void ds_GetCaps(void) {
    uint32_t p = ARG(1), size = MEM32(p);
    memset((char *)G2H(p) + 4, 0, size > 4 ? size - 4 : 0);
    MEM32(p + 4) = 0x00000F0Fu;          /* primaire/secondaire mono-stéréo 8-16 bits */
    MEM32(p + 8) = 100;                  /* dwMinSecondarySampleRate */
    MEM32(p + 12) = 200000;              /* dwMaxSecondarySampleRate */
    MEM32(p + 16) = 1;                   /* dwPrimaryBuffers */
    MEM32(p + 20) = 256; MEM32(p + 24) = 256; MEM32(p + 28) = 256;   /* MaxHwMixing… */
    STDCALL_RET(2, DS_OK);
}

static void ds_DuplicateSoundBuffer(void) {
    host_lock_enter(s_lock);
    DSBuf *src = BUF(ARG(1));
    int i = alloc_slot();
    if (i < 0) { host_lock_leave(s_lock); MEM32(ARG(2)) = 0; STDCALL_RET(3, DSERR_OUTOFMEMORY); return; }
    DSBuf *b = &s_buf[i];
    uint32_t change = b->change + 1u;
    *b = *src;
    b->change = change;
    b->refs = 1; b->playing = 0; b->pos = 0; b->nnotify = 0;
    if (b->data_refs) ++*b->data_refs;
    host_lock_leave(s_lock);
    MEM32(ARG(2)) = new_buffer_object(i);
    STDCALL_RET(3, DS_OK);
}
static void ds_SetCooperativeLevel(void) { STDCALL_RET(3, DS_OK); }
static void ds_Compact(void) { STDCALL_RET(1, DS_OK); }
static void ds_GetSpeakerConfig(void) { if (ARG(1)) MEM32(ARG(1)) = 4; STDCALL_RET(2, DS_OK); }  /* stéréo */
static void ds_SetSpeakerConfig(void) { STDCALL_RET(2, DS_OK); }
static void ds_Initialize(void) { STDCALL_RET(2, DS_OK); }
static void ds_VerifyCertification(void) { if (ARG(1)) MEM32(ARG(1)) = 0; STDCALL_RET(2, DS_OK); }

#define M(n) { #n, ds_##n }
static const HostShim s_ds_methods[] = {
    M(QueryInterface), M(AddRef), M(Release), M(CreateSoundBuffer), M(GetCaps), M(DuplicateSoundBuffer),
    M(SetCooperativeLevel), M(Compact), M(GetSpeakerConfig), M(SetSpeakerConfig), M(Initialize),
    M(VerifyCertification),
};
#undef M

/* Appelé par CoCreateInstance(CLSID_DirectSound8 / CLSID_DirectSound). */
uint32_t host_dsound_create(void) {
    if (!s_ready) {
        s_lock = host_lock_create();
        s_ready = 1;
        s_trace = getenv("PES5_TRACE_SOUND") != NULL;
        host_audio_start();
    }
    return host_com_object("IDirectSound8", s_ds_methods, 12, 0);
}
